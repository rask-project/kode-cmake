#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <expected>

namespace kode::cmake
{

struct AddedPreset {
    QByteArray userPresets;
    // The configure and build presets' name.
    QString name;
};

// CMakeUserPresets.json with `preset` added as a configure preset and a build
// preset of it, named `base` (-2, -3… when taken in either file); a new file
// when `userPresets` is empty. Not JSON: why.
[[nodiscard]] std::expected<AddedPreset, QString>
withUserPreset(const QByteArray &presets, const QByteArray &userPresets, const QString &base, QJsonObject preset);

// A preset's name from what it is named after ("build/Release": "release").
[[nodiscard]] QString presetName(const QString &text);

// A build folder's configure preset: what CMake is told, each empty part left to it.
struct BuildFolderChoice {
    // As a preset says it: "${sourceDir}/build/Release" inside the project, else absolute.
    QString binaryDir;
    QString displayName;
    QString buildType;
    QString generator;
    QString cCompiler;
    QString cxxCompiler;
    QString toolchainFile;
    // CMAKE_PREFIX_PATH: where find_package() looks first.
    QStringList prefixPaths;
    // Before the PATH, in its environment (CMake's, the build's).
    QStringList searchFolders;
    // "NAME=value" or "NAME:TYPE=value".
    QStringList cacheVariables;
};

[[nodiscard]] QJsonObject buildFolderPreset(const BuildFolderChoice &choice);

} // namespace kode::cmake
