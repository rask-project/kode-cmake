#include "Cache.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

QList<CacheEntry> cacheEntries(const QByteArray &json)
{
    // Not braces: they would make an array holding the array.
    const QJsonArray entries = QJsonDocument::fromJson(json)[u"entries"_s].toArray();
    QList<CacheEntry> found;
    std::ranges::for_each(entries, [&found](const QJsonValue &value) {
        const QString type{value[u"type"_s].toString()};
        if (type == u"INTERNAL"_s || type == u"STATIC"_s) {
            return;
        }
        CacheEntry entry{
            .name = value[u"name"_s].toString(),
            .value = value[u"value"_s].toString(),
            .type = type,
            .help = {},
            .options = {},
            .advanced = false,
        };
        // Not braces: they would make an array holding the array.
        const QJsonArray properties = value[u"properties"_s].toArray();
        std::ranges::for_each(properties, [&entry](const QJsonValue &property) {
            const QString name{property[u"name"_s].toString()};
            const QString text{property[u"value"_s].toString()};
            if (name == u"HELPSTRING"_s) {
                entry.help = text;
            } else if (name == u"ADVANCED"_s) {
                entry.advanced = text == u"1"_s || text.compare(u"ON"_s, Qt::CaseInsensitive) == 0;
            } else if (name == u"STRINGS"_s) {
                entry.options = text.split(u';', Qt::SkipEmptyParts);
            }
        });
        found.append(std::move(entry));
    });
    std::ranges::sort(found, {}, &CacheEntry::name);
    return found;
}

QStringList cacheArguments(const QList<CacheEdit> &edits)
{
    QStringList arguments;
    std::ranges::for_each(edits, [&arguments](const CacheEdit &edit) {
        if (edit.unset) {
            arguments.append(u"-U"_s + edit.name);
            return;
        }
        const QString type{edit.type.isEmpty() || edit.type == u"UNINITIALIZED"_s ? QString{} : u':' + edit.type};
        arguments.append(u"-D"_s + edit.name + type + u'=' + edit.value);
    });
    return arguments;
}

QString cacheSourceFolder(QByteArrayView cache)
{
    static constexpr QByteArrayView key{"\nCMAKE_HOME_DIRECTORY:INTERNAL="};
    const qsizetype at{cache.indexOf(key)};
    if (at < 0) {
        return {};
    }
    const QByteArrayView rest{cache.sliced(at + key.size())};
    const qsizetype end{rest.indexOf('\n')};
    return QString::fromUtf8(end < 0 ? rest : rest.first(end)).trimmed();
}

} // namespace kode::cmake
