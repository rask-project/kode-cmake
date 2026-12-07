#include "UserPresets.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QList>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

// The names of both files' configure and build presets.
QSet<QString> presetNames(const QList<QJsonObject> &files)
{
    QSet<QString> names;
    std::ranges::for_each(files, [&names](const QJsonObject &file) {
        for (const QString &kind : {u"configurePresets"_s, u"buildPresets"_s}) {
            std::ranges::for_each(file[kind].toArray(), [&names](const QJsonValue &preset) {
                names.insert(preset[u"name"_s].toString());
            });
        }
    });
    return names;
}

} // namespace

std::expected<AddedPreset, QString>
withUserPreset(const QByteArray &presets, const QByteArray &userPresets, const QString &base, QJsonObject preset)
{
    QJsonObject user{{u"version"_s, 3}};
    if (!userPresets.trimmed().isEmpty()) {
        QJsonParseError error{};
        const QJsonDocument document{QJsonDocument::fromJson(userPresets, &error)};
        if (!document.isObject()) {
            return std::unexpected{
                QStringLiteral("CMakeUserPresets.json is not a JSON object: %1.").arg(error.errorString())
            };
        }
        user = document.object();
    }
    const QSet<QString> taken{presetNames({QJsonDocument::fromJson(presets).object(), user})};
    QString name{base};
    for (qint32 serial{2}; taken.contains(name); ++serial) {
        name = base + u'-' + QString::number(serial);
    }
    preset.insert(u"name"_s, name);
    // Parentheses: braces would nest it, an initializer list.
    QJsonArray configure(user[u"configurePresets"_s].toArray());
    configure.append(preset);
    user.insert(u"configurePresets"_s, configure);
    QJsonArray build(user[u"buildPresets"_s].toArray());
    build.append(QJsonObject{{u"name"_s, name}, {u"configurePreset"_s, name}});
    user.insert(u"buildPresets"_s, build);
    return AddedPreset{.userPresets = QJsonDocument{user}.toJson(QJsonDocument::Indented), .name = name};
}

QString presetName(const QString &text)
{
    static const QRegularExpression other{u"[^a-z0-9_.-]+"_s};
    const QString last{text.section(u'/', -1, -1, QString::SectionSkipEmpty)};
    QString name{last.toLower().replace(other, u"-"_s)};
    while (name.startsWith(u'-')) {
        name.removeFirst();
    }
    while (name.endsWith(u'-')) {
        name.removeLast();
    }
    return name.isEmpty() ? u"build"_s : name;
}

QJsonObject buildFolderPreset(const BuildFolderChoice &choice)
{
    QJsonObject cache{{u"CMAKE_EXPORT_COMPILE_COMMANDS"_s, u"ON"_s}};
    const auto set{[&cache](const QString &name, const QString &value) {
        if (!value.isEmpty()) {
            cache.insert(name, value);
        }
    }};
    set(u"CMAKE_BUILD_TYPE"_s, choice.buildType);
    set(u"CMAKE_C_COMPILER"_s, choice.cCompiler);
    set(u"CMAKE_CXX_COMPILER"_s, choice.cxxCompiler);
    set(u"CMAKE_TOOLCHAIN_FILE"_s, choice.toolchainFile);
    set(u"CMAKE_PREFIX_PATH"_s, choice.prefixPaths.join(u';'));
    std::ranges::for_each(choice.cacheVariables, [&cache](const QString &variable) {
        const qsizetype equals{variable.indexOf(u'=')};
        const QString name{variable.left(equals).trimmed()};
        if (equals <= 0 || name.isEmpty()) {
            return;
        }
        const QString value{variable.sliced(equals + 1)};
        const qsizetype colon{name.indexOf(u':')};
        if (colon < 0) {
            cache.insert(name, value);
            return;
        }
        cache.insert(name.left(colon), QJsonObject{{u"type"_s, name.sliced(colon + 1)}, {u"value"_s, value}});
    });
    QJsonObject preset{
        {u"displayName"_s, choice.displayName},
        {u"binaryDir"_s, choice.binaryDir},
        {u"cacheVariables"_s, cache},
    };
    if (!choice.generator.isEmpty()) {
        preset.insert(u"generator"_s, choice.generator);
    }
    if (!choice.searchFolders.isEmpty()) {
        // CMake expands $penv{PATH}: the folders before what it was given.
        preset.insert(u"environment"_s, QJsonObject{{u"PATH"_s, choice.searchFolders.join(u':') + u":$penv{PATH}"_s}});
    }
    return preset;
}

} // namespace kode::cmake
