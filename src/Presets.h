#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace kode::cmake
{

// A configure preset that applies on `hostSystem`, with the folder it builds in.
struct ConfigurePreset {
    QString name;
    // Its displayName, else its name.
    QString title;
    // Absolute, on the project's machine; empty: the preset names none (CMake asks for -B).
    QString binaryDir;
    // Its vendor map for Kode (`kodeVendor`): "run", "device", "deploy", "container", each
    // merged key by key down its inheritance (run's "environment" too), the
    // preset's own keys first; strings with their macros expanded.
    QJsonObject kode;
    // Its `environment`, merged down its inheritance, macros expanded; a
    // variable reading another ($env{…}, $penv{…}) or null left out: CMake
    // alone resolves those, under --preset.
    QJsonObject environment;
};

// The key of Kode's map in a preset's `vendor`.
inline constexpr QStringView kodeVendor{u"rask-project.github.io/Kode/1.0"};

// A build preset that applies on `hostSystem`.
struct BuildPreset {
    QString name;
    QString title;
    // The configure preset it builds.
    QString configurePreset;
    QStringList targets;
    QString configuration;
    qint32 jobs{0};
    bool cleanFirst{false};
};

struct TestPreset {
    QString name;
    QString title;
    // The configure preset it tests.
    QString configurePreset;
};

// The configure presets of CMakePresets.json and CMakeUserPresets.json (the
// user's after, as CMake lists them), hidden ones left out, `inherits` followed
// for binaryDir, generator and condition; macros expanded as CMake does
// (${sourceDir}, ${sourceParentDir}, ${sourceDirName}, ${presetName},
// ${generator}, ${hostSystemName}, ${fileDir}, ${dollar}, ${pathListSep}; $env{…}
// and $penv{…} from `environment` — none given: left empty); a condition
// (`equals`, `notEquals`, `inList`, `notInList`, `const`, `allOf`, `anyOf`,
// `not`) that does not hold leaves it out. Bytes that are not JSON: none.
[[nodiscard]] QList<ConfigurePreset> configurePresets(
    const QByteArray &presets,
    const QByteArray &userPresets,
    const QString &sourceDir,
    const QString &hostSystem
);

// The build presets of both files, as configurePresets() reads the configure ones.
[[nodiscard]] QList<BuildPreset> buildPresets(
    const QByteArray &presets,
    const QByteArray &userPresets,
    const QString &sourceDir,
    const QString &hostSystem
);
// The test presets whose condition holds, as buildPresets().
[[nodiscard]] QList<TestPreset> testPresets(
    const QByteArray &presets,
    const QByteArray &userPresets,
    const QString &sourceDir,
    const QString &hostSystem
);

} // namespace kode::cmake
