#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace kode::cmake
{

// A variable of a build's CMake cache, as Settings shows it.
struct CacheEntry {
    QString name;
    QString value;
    // BOOL, PATH, FILEPATH, STRING (UNINITIALIZED: given on the command line, untyped).
    QString type;
    // Its HELPSTRING.
    QString help;
    // Its STRINGS: the values a STRING takes (CMAKE_BUILD_TYPE's); empty: any.
    QStringList options;
    bool advanced{false};
};

// The entries of CMake's File API cache reply (cache-v2), by name; INTERNAL and
// STATIC ones (CMake's own) left out. Bytes that are not JSON: none.
[[nodiscard]] QList<CacheEntry> cacheEntries(const QByteArray &json);

// An edit of the cache: set (`name`, `type`, `value`) or, `unset`, removed.
struct CacheEdit {
    QString name;
    QString type;
    QString value;
    bool unset{false};
};

// What configure is given for `edits`: -DNAME:TYPE=value, -UNAME.
[[nodiscard]] QStringList cacheArguments(const QList<CacheEdit> &edits);

// The source folder a CMakeCache.txt was made for (CMAKE_HOME_DIRECTORY); empty: none said.
[[nodiscard]] QString cacheSourceFolder(QByteArrayView cache);

} // namespace kode::cmake
