#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>

namespace kode::cmake
{

// CMake's File API (cmake-file-api(7)): a build folder's targets, as CMake
// wrote them after configuring for the query the plugin left there.

// Where the query goes, under the build folder: CMake answers it in every configure.
inline constexpr QStringView codemodelQuery{u".cmake/api/v1/query/codemodel-v2"};
inline constexpr QStringView cacheQuery{u".cmake/api/v1/query/cache-v2"};
// Where CMake answers, under the build folder.
inline constexpr QStringView replyFolder{u".cmake/api/v1/reply"};

// The newest reply index among a reply folder's file names ("index-<time>.json"); empty: none.
[[nodiscard]] QString newestIndex(const QStringList &names);
// The codemodel's file named by a reply index; empty: none.
[[nodiscard]] QString codemodelFile(const QByteArray &index);
// The cache's file named by a reply index; empty: none.
[[nodiscard]] QString cacheFile(const QByteArray &index);
// The target files (each target's JSON) of the codemodel's first configuration
// (a single-configuration generator has one): by target name, in order.
struct TargetFile {
    QString name;
    QString file;
};
[[nodiscard]] QList<TargetFile> targetFiles(const QByteArray &codemodel);

// A target as Run needs it.
struct Target {
    QString name;
    // Its program, absolute; empty: not an executable.
    QString program;
    // Where its install rule puts the program (the install prefix's), absolute; empty: none.
    QString installed;
    // Its first C or C++ source not generated, absolute (a test's).
    QString source;
};
// A target's JSON; `buildFolder` makes its artifact's path absolute, `sourceFolder` its sources'.
[[nodiscard]] std::optional<Target>
target(const QByteArray &json, const QString &buildFolder, const QString &sourceFolder = {});

} // namespace kode::cmake
