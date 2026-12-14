#include "Presets.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <array>
#include <optional>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

// What a preset's macros expand to.
struct Macros {
    QString sourceDir;
    QString hostSystem;
    QString presetName;
    QString generator;
    QString fileDir;
};

QString expand(const QString &text, const Macros &macros)
{
    static const QRegularExpression environment{u"\\$(?:env|penv|vendor)\\{[^}]*\\}"_s};
    QString expanded{text};
    expanded.remove(environment);
    const QString sourceParent{QFileInfo{macros.sourceDir}.path()};
    const std::array<std::pair<QString, QString>, 9> pairs{{
        {u"${sourceDir}"_s, macros.sourceDir},
        {u"${sourceParentDir}"_s, sourceParent},
        {u"${sourceDirName}"_s, QFileInfo{macros.sourceDir}.fileName()},
        {u"${presetName}"_s, macros.presetName},
        {u"${generator}"_s, macros.generator},
        {u"${hostSystemName}"_s, macros.hostSystem},
        {u"${fileDir}"_s, macros.fileDir},
        {u"${pathListSep}"_s, u":"_s},
        {u"${dollar}"_s, u"$"_s},
    }};
    std::ranges::for_each(pairs, [&expanded](const auto &pair) { expanded.replace(pair.first, pair.second); });
    return expanded;
}

// A leaf condition (not allOf, anyOf or not).
bool leafHolds(const QJsonObject &condition, const Macros &macros)
{
    const QString type{condition[u"type"_s].toString()};
    if (type == u"const"_s) {
        return condition[u"value"_s].toBool();
    }
    const QString lhs{expand(condition[u"lhs"_s].toString(), macros)};
    const QString rhs{expand(condition[u"rhs"_s].toString(), macros)};
    if (type == u"equals"_s || type == u"notEquals"_s) {
        return (lhs == rhs) == (type == u"equals"_s);
    }
    if (type == u"inList"_s || type == u"notInList"_s) {
        const QString string{expand(condition[u"string"_s].toString(), macros)};
        // Not braces: they would make an array holding the array.
        const QJsonArray list = condition[u"list"_s].toArray();
        const bool in{std::ranges::any_of(list, [&](const QJsonValue &item) {
            return expand(item.toString(), macros) == string;
        })};
        return in == (type == u"inList"_s);
    }
    if (type == u"matches"_s || type == u"notMatches"_s) {
        const QString string{expand(condition[u"string"_s].toString(), macros)};
        const QRegularExpression regex{expand(condition[u"regex"_s].toString(), macros)};
        return regex.match(string).hasMatch() == (type == u"matches"_s);
    }
    return true;
}

bool isGroup(const QJsonValue &condition)
{
    const QString type{condition[u"type"_s].toString()};
    return type == u"allOf"_s || type == u"anyOf"_s || type == u"not"_s;
}

QJsonArray childrenOf(const QJsonObject &group)
{
    return group[u"type"_s].toString() == u"not"_s ? QJsonArray{group[u"condition"_s]}
                                                   : group[u"conditions"_s].toArray();
}

// A condition, groups walked with a stack of their own.
bool holds(const QJsonValue &condition, const Macros &macros)
{
    struct Frame {
        QJsonObject group;
        QList<bool> results;
    };
    QList<Frame> stack;
    const auto visit{[&stack, &macros](const QJsonValue &value) -> std::optional<bool> {
        if (value.isNull() || value.isUndefined()) {
            return true;
        }
        if (value.isBool()) {
            return value.toBool();
        }
        if (isGroup(value)) {
            stack.append(Frame{.group = value.toObject(), .results = {}});
            return std::nullopt;
        }
        return leafHolds(value.toObject(), macros);
    }};
    std::optional<bool> last{visit(condition)};
    while (!stack.isEmpty()) {
        if (last.has_value()) {
            stack.last().results.append(*last);
            last.reset();
        }
        // Not braces: they would make an array holding the array.
        const QJsonArray children = childrenOf(stack.last().group);
        const QList<bool> results{stack.last().results};
        if (results.size() < children.size()) {
            last = visit(children.at(results.size()));
            continue;
        }
        const QString type{stack.last().group[u"type"_s].toString()};
        stack.removeLast();
        if (type == u"not"_s) {
            last = results.isEmpty() || !results.first();
        } else if (type == u"anyOf"_s) {
            last = std::ranges::any_of(results, [](bool value) { return value; });
        } else {
            last = std::ranges::all_of(results, [](bool value) { return value; });
        }
    }
    return last.value_or(true);
}

// `name`'s preset, then those it inherits, depth first, the first parent first.
QStringList lineage(const QHash<QString, QJsonObject> &presets, const QString &name)
{
    QStringList order;
    QStringList stack{name};
    QSet<QString> seen;
    while (!stack.isEmpty()) {
        const QString current{stack.takeLast()};
        if (seen.contains(current) || !presets.contains(current)) {
            continue;
        }
        seen.insert(current);
        order.append(current);
        const QJsonValue parents{presets.value(current)[u"inherits"_s]};
        QStringList names{parents.isString() ? QStringList{parents.toString()} : QStringList{}};
        std::ranges::for_each(parents.toArray(), [&names](const QJsonValue &parent) {
            names.append(parent.toString());
        });
        // The first parent is looked at first.
        std::ranges::reverse(names);
        stack.append(names);
    }
    return order;
}

// The first of `key` in `name`'s preset, then in those it inherits.
QJsonValue inherited(const QHash<QString, QJsonObject> &presets, const QString &name, const QString &key)
{
    const QStringList order{lineage(presets, name)};
    const auto found{std::ranges::find_if(order, [&](const QString &preset) {
        return presets.value(preset).contains(key);
    })};
    return found != order.cend() ? presets.value(*found).value(key) : QJsonValue{};
}

// `into`'s keys kept, `from`'s others added.
void addMissing(QJsonObject &into, const QJsonObject &from)
{
    for (auto entry{from.constBegin()}; entry != from.constEnd(); ++entry) {
        if (!into.contains(entry.key())) {
            into.insert(entry.key(), entry.value());
        }
    }
}

QJsonValue expanded(const QJsonValue &value, const Macros &macros)
{
    if (value.isString()) {
        return expand(value.toString(), macros);
    }
    if (value.isArray()) {
        QJsonArray items;
        std::ranges::for_each(value.toArray(), [&](const QJsonValue &item) {
            items.append(item.isString() ? QJsonValue{expand(item.toString(), macros)} : item);
        });
        return items;
    }
    return value;
}

// Kode's vendor map of `name`'s preset, merged down its lineage.
QJsonObject kodeOf(const QHash<QString, QJsonObject> &presets, const QString &name, const Macros &macros)
{
    const QStringList order{lineage(presets, name)};
    QJsonObject kode;
    for (const QString &section : {u"run"_s, u"device"_s, u"deploy"_s, u"container"_s}) {
        QJsonObject merged;
        QJsonObject environment;
        std::ranges::for_each(order, [&](const QString &preset) {
            const QJsonObject own{presets.value(preset)[u"vendor"_s][kodeVendor.toString()][section].toObject()};
            addMissing(merged, own);
            addMissing(environment, own[u"environment"_s].toObject());
        });
        QJsonObject result;
        for (auto entry{merged.constBegin()}; entry != merged.constEnd(); ++entry) {
            result.insert(entry.key(), expanded(entry.value(), macros));
        }
        if (!environment.isEmpty()) {
            QJsonObject variables;
            for (auto entry{environment.constBegin()}; entry != environment.constEnd(); ++entry) {
                variables.insert(entry.key(), expanded(entry.value(), macros));
            }
            result.insert(u"environment"_s, variables);
        }
        if (!result.isEmpty()) {
            kode.insert(section, result);
        }
    }
    return kode;
}

// `name`'s preset's environment, merged down its lineage.
QJsonObject environmentOf(const QHash<QString, QJsonObject> &presets, const QString &name, const Macros &macros)
{
    QJsonObject merged;
    std::ranges::for_each(lineage(presets, name), [&](const QString &preset) {
        addMissing(merged, presets.value(preset)[u"environment"_s].toObject());
    });
    static const QRegularExpression reference{u"\\$p?env\\{"_s};
    QJsonObject environment;
    for (auto entry{merged.constBegin()}; entry != merged.constEnd(); ++entry) {
        if (entry.value().isString() && !entry.value().toString().contains(reference)) {
            environment.insert(entry.key(), expand(entry.value().toString(), macros));
        }
    }
    return environment;
}

// The presets of `kind` ("configurePresets", "buildPresets") in both files, by name, in their order.
struct Loaded {
    QHash<QString, QJsonObject> byName;
    QStringList order;
};

Loaded load(const QByteArray &presets, const QByteArray &userPresets, const QString &kind)
{
    Loaded loaded;
    for (const QByteArray *const bytes : {&presets, &userPresets}) {
        // Not braces: they would make an array holding the array.
        const QJsonArray list = QJsonDocument::fromJson(*bytes)[kind].toArray();
        std::ranges::for_each(list, [&loaded](const QJsonValue &value) {
            const QString name{value[u"name"_s].toString()};
            if (!name.isEmpty() && !loaded.byName.contains(name)) {
                loaded.byName.insert(name, value.toObject());
                loaded.order.append(name);
            }
        });
    }
    return loaded;
}

} // namespace

QList<ConfigurePreset> configurePresets(
    const QByteArray &presets,
    const QByteArray &userPresets,
    const QString &sourceDir,
    const QString &hostSystem
)
{
    const Loaded loaded{load(presets, userPresets, u"configurePresets"_s)};
    const QHash<QString, QJsonObject> &byName{loaded.byName};
    const QStringList &order{loaded.order};
    QList<ConfigurePreset> found;
    for (const QString &name : std::as_const(order)) {
        const QJsonObject preset{byName.value(name)};
        if (preset[u"hidden"_s].toBool()) {
            continue;
        }
        const Macros macros{
            .sourceDir = sourceDir,
            .hostSystem = hostSystem,
            .presetName = name,
            .generator = inherited(byName, name, u"generator"_s).toString(),
            .fileDir = sourceDir,
        };
        if (!holds(inherited(byName, name, u"condition"_s), macros)) {
            continue;
        }
        QString binaryDir{expand(inherited(byName, name, u"binaryDir"_s).toString(), macros)};
        if (!binaryDir.isEmpty() && !binaryDir.startsWith(u'/')) {
            binaryDir = sourceDir + u'/' + binaryDir;
        }
        const QString title{preset[u"displayName"_s].toString()};
        found.append(ConfigurePreset{
            .name = name,
            .title = title.isEmpty() ? name : title,
            .binaryDir = binaryDir.isEmpty() ? QString{} : QDir::cleanPath(binaryDir),
            .kode = kodeOf(byName, name, macros),
            .environment = environmentOf(byName, name, macros),
        });
    }
    return found;
}

QList<BuildPreset> buildPresets(
    const QByteArray &presets,
    const QByteArray &userPresets,
    const QString &sourceDir,
    const QString &hostSystem
)
{
    const Loaded loaded{load(presets, userPresets, u"buildPresets"_s)};
    QList<BuildPreset> found;
    for (const QString &name : std::as_const(loaded.order)) {
        const QJsonObject preset{loaded.byName.value(name)};
        const Macros macros{
            .sourceDir = sourceDir,
            .hostSystem = hostSystem,
            .presetName = name,
            .generator = {},
            .fileDir = sourceDir,
        };
        if (preset[u"hidden"_s].toBool() || !holds(inherited(loaded.byName, name, u"condition"_s), macros)) {
            continue;
        }
        const QJsonValue targets{inherited(loaded.byName, name, u"targets"_s)};
        QStringList names{targets.isString() ? QStringList{targets.toString()} : QStringList{}};
        std::ranges::for_each(targets.toArray(), [&](const QJsonValue &target) {
            names.append(expand(target.toString(), macros));
        });
        const QString title{preset[u"displayName"_s].toString()};
        found.append(BuildPreset{
            .name = name,
            .title = title.isEmpty() ? name : title,
            .configurePreset = inherited(loaded.byName, name, u"configurePreset"_s).toString(),
            .targets = names,
            .configuration = inherited(loaded.byName, name, u"configuration"_s).toString(),
            .jobs = inherited(loaded.byName, name, u"jobs"_s).toInt(),
            .cleanFirst = inherited(loaded.byName, name, u"cleanFirst"_s).toBool(),
        });
    }
    return found;
}

QList<TestPreset> testPresets(
    const QByteArray &presets,
    const QByteArray &userPresets,
    const QString &sourceDir,
    const QString &hostSystem
)
{
    const Loaded loaded{load(presets, userPresets, u"testPresets"_s)};
    QList<TestPreset> found;
    for (const QString &name : std::as_const(loaded.order)) {
        const QJsonObject preset{loaded.byName.value(name)};
        const Macros macros{
            .sourceDir = sourceDir,
            .hostSystem = hostSystem,
            .presetName = name,
            .generator = {},
            .fileDir = sourceDir,
        };
        if (preset[u"hidden"_s].toBool() || !holds(inherited(loaded.byName, name, u"condition"_s), macros)) {
            continue;
        }
        const QString title{preset[u"displayName"_s].toString()};
        found.append(TestPreset{
            .name = name,
            .title = title.isEmpty() ? name : title,
            .configurePreset = inherited(loaded.byName, name, u"configurePreset"_s).toString(),
        });
    }
    return found;
}

} // namespace kode::cmake
