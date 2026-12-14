#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVariantMap>

#include <optional>

namespace kode::cmake
{

// How a target runs and deploys: the user's for a build and target, else its
// preset's (the vendor map's "run" and "deploy").
struct RunSettings {
    // As typed: split as a shell would.
    QString arguments;
    // Each "NAME=value" set, "NAME" alone unset.
    QStringList environment;
    // Empty: the program's folder (here: the build folder).
    QString workingDirectory;
    // Run on the device before copying, with a terminal (su asks for one): one command a line.
    QString before;
    // Run on the device after copying, with a terminal (su asks for one): one command a line.
    QString after;
    // Deploying copies what the install rules name (else the program alone).
    bool installRules{false};
    // Deploying stops the app still running on the device first.
    bool kill{true};

    bool operator==(const RunSettings &) const = default;
};

[[nodiscard]] RunSettings runSettingsFrom(const QJsonObject &kode);
[[nodiscard]] QVariantMap toVariant(const RunSettings &settings);
[[nodiscard]] RunSettings runSettingsFrom(const QVariantMap &variant);

enum class DeviceKind : quint8 {
    // Where the folder is: this Mac or its host.
    Local,
    Ssh,
    // A platform's device (an extension's: Android…): it deploys and runs on it.
    Platform
};

// Where Run runs.
struct Device {
    // "local", "preset", "ssh:<name>", "<platform>:<serial>".
    QString id;
    QString name;
    // ssh: user@host; its folder for a program deployed alone.
    QString destination;
    QString folder;
    // A platform's: its own id for it (adb's serial…), and the platform's.
    QString serial;
    QString platform;
    qint32 port{0};
    DeviceKind kind{DeviceKind::Local};
};

// The preset's device (its vendor map's "device": {"type": "ssh", "destination",
// "port", "folder"} or {"type": "<platform>", "serial"}), id "preset" (or
// "<platform>:<serial>").
[[nodiscard]] std::optional<Device> presetDevice(const QJsonObject &kode);
// An SSH device of the plugin's settings ({name, destination, port, folder}).
[[nodiscard]] std::optional<Device> sshDevice(const QVariantMap &settings);

// Split as a POSIX shell would: spaces, '…', "…" and backslashes; no expansion.
[[nodiscard]] QStringList splitArguments(QStringView text);
// For a POSIX shell: in single quotes.
[[nodiscard]] QString shellQuoted(const QString &text);
// Each word shellQuoted(), joined by spaces.
[[nodiscard]] QString joinedQuoted(const QStringList &words);
// "unset A; export B='x'; " for the settings' environment.
[[nodiscard]] QString environmentCommands(const QStringList &environment);
[[nodiscard]] QStringList sshOptions(const Device &device);

// What runs (the arguments of `sh` after programShell() or taskShell()).

// The program here (or on the folder's host) with the settings, in `folder`.
[[nodiscard]] QStringList localRun(const QString &program, const QString &folder, const RunSettings &settings);

struct Deployment {
    QString build;
    // The program built, its absolute path where the build is.
    QString program;
    // Under the build folder: what the install rules put, copied over.
    QString staging;
    QString before;
    QString after;
    // With installRules: what stages them (stagingCommand(), run where the build was made); empty: here.
    QStringList stage;
    bool installRules{false};
    bool kill{true};
};
// The install rules' files staged: a program and its arguments that install
// `build` into `staging` (DESTDIR), the prefix the argument added after them.
[[nodiscard]] QStringList stagingCommand(const QString &build, const QString &staging);
// To an SSH device: the app stopped, its files copied (tar through ssh,
// without their owner), the program alone into the device's folder or the
// install rules' files to their places.
[[nodiscard]] QStringList sshDeploy(const Device &device, const Deployment &deployment);
// On an SSH device: `program` there, with a terminal (Stop's hang-up ends it).
[[nodiscard]] QStringList sshRun(const Device &device, const QString &program, const RunSettings &settings);

} // namespace kode::cmake
