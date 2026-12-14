#pragma once

#include "BuildOutput.h"
#include "CacheSettings.h"
#include "OutputLines.h"
#include "Presets.h"
#include "Running.h"
#include "Terminal.h"
#include "TestList.h"
#include "UserPresets.h"

#include <Kode/Sdk/FileWatch.h>
#include <Kode/Sdk/Process.h>
#include <Kode/Sdk/Types.h>

#include <Kode/Sdk/Builds.h>

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>
#include <functional>
#include <optional>

namespace kode::cmake
{

class Projects;

// A window's folder as a CMake project (its CMakeLists.txt): its
// configurations (the presets, then the build folders found under it or its
// build/ holding a CMakeCache.txt; none: a new build/), the one chosen, the
// executables it builds (CMake's File API), and what runs: Configure, Build,
// Run, Clean, Stop, their output (`output`) and the problems they told
// (Diagnostics, source "cmake"). The build folder chosen is Kode's
// (Workspace.setBuildFolder()): clangd, qmlls and the linters read it.
class Project : public kode::sdk::BuildProject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Projects.at()'s")
    // The folder holds a CMakeLists.txt.
    Q_PROPERTY(bool available READ available NOTIFY configurationsChanged)
    // Each {title, folder (url), preset, configured}.
    Q_PROPERTY(QVariantList configurations READ configurations NOTIFY configurationsChanged)
    Q_PROPERTY(qint32 current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChanged)
    // The chosen configuration's build folder, and whether it was configured.
    Q_PROPERTY(QUrl currentFolder READ currentFolder NOTIFY currentChanged)
    Q_PROPERTY(bool currentConfigured READ currentConfigured NOTIFY configurationsChanged)
    // The executables, by name (a platform's build: its apps too, run without a program here).
    Q_PROPERTY(QStringList targets READ targets NOTIFY targetsChanged)
    Q_PROPERTY(QString target READ target WRITE setTarget NOTIFY targetChanged)
    // The platform whose build it is (a build extension's: "android"); empty: none.
    Q_PROPERTY(QString platform READ platform NOTIFY targetsChanged)
    // Every target, for Build Target; the one Build builds (empty: all).
    Q_PROPERTY(QStringList buildTargets READ buildTargets NOTIFY targetsChanged)
    Q_PROPERTY(QString buildTarget READ buildTarget WRITE setBuildTarget NOTIFY buildChoiceChanged)
    // The configuration's build presets, each {name, title}; the one Build runs (empty: none, cmake --build).
    Q_PROPERTY(QVariantList buildPresets READ buildPresets NOTIFY currentChanged)
    Q_PROPERTY(QString buildPreset READ buildPreset WRITE setBuildPreset NOTIFY buildChoiceChanged)
    // Where Run runs: each {id, name, kind ("local", "ssh", "platform"), environment (an app there gets
    // the run settings' environment)}; the chosen one's id.
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY deviceChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceChanged)
    Q_PROPERTY(bool deviceLocal READ deviceLocal NOTIFY deviceChanged)
    // The target's run settings on this build: the user's, else the preset's.
    Q_PROPERTY(QString runArguments READ runArguments WRITE setRunArguments NOTIFY runSettingsChanged)
    // One "NAME=value" a line; "NAME" alone: unset.
    Q_PROPERTY(QString runEnvironment READ runEnvironment WRITE setRunEnvironment NOTIFY runSettingsChanged)
    Q_PROPERTY(QString runWorkingDirectory READ runWorkingDirectory WRITE setRunWorkingDirectory NOTIFY
                   runSettingsChanged)
    Q_PROPERTY(bool deployInstallRules READ deployInstallRules WRITE setDeployInstallRules NOTIFY runSettingsChanged)
    Q_PROPERTY(bool deployKill READ deployKill WRITE setDeployKill NOTIFY runSettingsChanged)
    // Commands on the device before and after copying, one a line.
    Q_PROPERTY(QString deployBefore READ deployBefore WRITE setDeployBefore NOTIFY runSettingsChanged)
    Q_PROPERTY(QString deployAfter READ deployAfter WRITE setDeployAfter NOTIFY runSettingsChanged)
    // The user changed them (Reset goes back to the preset's).
    Q_PROPERTY(bool runSettingsEdited READ runSettingsEdited NOTIFY runSettingsChanged)
    // What runs: "configure", "build", "clean", "deploy"; empty: nothing.
    Q_PROPERTY(QString task READ task NOTIFY taskChanged)
    // How the last one ended ("Build failed"); empty while it runs.
    Q_PROPERTY(QString result READ result NOTIFY taskChanged)
    Q_PROPERTY(bool succeeded READ succeeded NOTIFY taskChanged)
    // The target's program runs.
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(qint32 errors READ errors NOTIFY problemsChanged)
    Q_PROPERTY(qint32 warnings READ warnings NOTIFY problemsChanged)
    Q_PROPERTY(kode::cmake::OutputLines *output READ output CONSTANT)
    // The configuration's CMake settings: its cache, or its initial configuration.
    Q_PROPERTY(kode::cmake::CacheSettings *settings READ settings CONSTANT)
    // Its tests, as ctest lists them; the test preset ctest runs (its first; empty: none).
    Q_PROPERTY(kode::cmake::TestList *tests READ tests CONSTANT)
    Q_PROPERTY(QString testPreset READ testPreset NOTIFY currentChanged)
    // What New Build Folder offers: {searching, generators, cCompilers, cxxCompilers}.
    Q_PROPERTY(QVariantMap buildTools READ buildTools NOTIFY buildToolsChanged)
public:
    Project(const QUrl &folder, const Projects &projects, QObject *parent = nullptr);
    ~Project() override;
    Q_DISABLE_COPY_MOVE(Project)

    [[nodiscard]] QUrl folder() const override { return m_folder; }
    [[nodiscard]] bool available() const noexcept { return m_available; }
    [[nodiscard]] QVariantList configurations() const;
    [[nodiscard]] qint32 current() const noexcept { return m_current; }
    void setCurrent(qint32 current);
    [[nodiscard]] QString currentTitle() const;
    [[nodiscard]] QUrl currentFolder() const;
    [[nodiscard]] bool currentConfigured() const;
    [[nodiscard]] QStringList targets() const;
    [[nodiscard]] QString target() const { return m_target; }
    void setTarget(const QString &target);
    [[nodiscard]] QString task() const { return m_task; }
    [[nodiscard]] QString result() const { return m_result; }
    [[nodiscard]] bool succeeded() const noexcept { return m_succeeded; }
    [[nodiscard]] bool running() const { return m_program.isRunning(); }
    [[nodiscard]] qint32 errors() const noexcept { return m_errors; }
    [[nodiscard]] qint32 warnings() const noexcept { return m_warnings; }
    [[nodiscard]] QString platform() const;
    [[nodiscard]] QStringList buildTargets() const { return m_buildTargets; }
    [[nodiscard]] QString buildTarget() const;
    void setBuildTarget(const QString &target);
    [[nodiscard]] QVariantList buildPresets() const;
    [[nodiscard]] QString buildPreset() const;
    void setBuildPreset(const QString &preset);
    [[nodiscard]] QVariantList devices() const;
    [[nodiscard]] QString device() const { return chosenDevice().id; }
    void setDevice(const QString &id);
    [[nodiscard]] QString deviceName() const { return chosenDevice().name; }
    [[nodiscard]] bool deviceLocal() const { return chosenDevice().kind == DeviceKind::Local; }
    [[nodiscard]] QString runArguments() const { return runSettings().arguments; }
    void setRunArguments(const QString &arguments);
    [[nodiscard]] QString runEnvironment() const { return runSettings().environment.join(u'\n'); }
    void setRunEnvironment(const QString &environment);
    [[nodiscard]] QString runWorkingDirectory() const { return runSettings().workingDirectory; }
    void setRunWorkingDirectory(const QString &folder);
    [[nodiscard]] bool deployInstallRules() const { return runSettings().installRules; }
    void setDeployInstallRules(bool install);
    [[nodiscard]] bool deployKill() const { return runSettings().kill; }
    void setDeployKill(bool kill);
    [[nodiscard]] QString deployBefore() const { return runSettings().before; }
    void setDeployBefore(const QString &before);
    [[nodiscard]] QString deployAfter() const { return runSettings().after; }
    void setDeployAfter(const QString &after);
    [[nodiscard]] bool runSettingsEdited() const;
    [[nodiscard]] OutputLines *output() { return &m_output; }
    [[nodiscard]] CacheSettings *settings() { return &m_settings; }
    [[nodiscard]] TestList *tests() { return &m_tests; }
    [[nodiscard]] QString testPreset() const;

    // Looks for the configurations again (the presets, the build folders).
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void configure();
    // Configures first when the configuration never was.
    Q_INVOKABLE void build();
    // Builds first (Projects.buildBeforeRun), deploys to the device, then runs the target there.
    Q_INVOKABLE void run();
    // Builds, then copies the target to the device (an Android one: its APK installed).
    Q_INVOKABLE void deploy();
    // The platform's devices (adb's…), looked for again.
    Q_INVOKABLE void findDevices();
    // The run settings back to the preset's.
    Q_INVOKABLE void resetRunSettings();
    Q_INVOKABLE void clean();
    // What runs stopped: the task, else the program.
    Q_INVOKABLE void stop();
    // The configuration's build folder to the Trash (a host's to its own), the
    // program stopped first; then the configurations looked for again.
    Q_INVOKABLE void removeBuild();
    // A build folder as a configure preset in CMakeUserPresets.json, then
    // chosen: {folder (relative to the project, or absolute), buildType,
    // generator, cCompiler, cxxCompiler, toolchainFile, prefixPaths,
    // searchFolders, cacheVariables ("NAME=value")}, empty ones left to CMake.
    Q_INVOKABLE void addBuildConfiguration(const QVariantMap &choice);
    // The generators and compilers installed, looked for again.
    Q_INVOKABLE void findBuildTools();
    [[nodiscard]] QVariantMap buildTools() const { return m_buildTools; }

    // BuildProject's: a build extension's sheet (New Qt Configuration).
    QVariantMap buildFolder(const QString &typed) override;
    void addConfiguration(const QString &name, const QVariantMap &preset) override;
    // Where its processes run, and what they are given: the search folders.
    [[nodiscard]] QVariantMap processEnvironment(const QJsonObject &preset = {}) const;
    // ctest's list read again.
    Q_INVOKABLE void listTests();
    // Built first (unless the settings say not): every test, the failed ones,
    // those a -R pattern matches, the GoogleTest case around a source's line.
    Q_INVOKABLE void runTests();
    Q_INVOKABLE void runFailedTests();
    Q_INVOKABLE void runTestsMatching(const QString &pattern);
    Q_INVOKABLE void runTestAt(const QString &text, qint64 line);
    Q_INVOKABLE void runTest(const QString &name) { runTestsMatching(exactPattern({name})); }
    Q_INVOKABLE void runGroup(const QString &group);
    // A path on the project's machine as a URL (a test's place).
    Q_INVOKABLE [[nodiscard]] QUrl fileUrl(const QString &path) const { return urlOf(path); }

signals:
    void configurationsChanged();
    void currentChanged();
    void targetsChanged();
    void targetChanged();
    void taskChanged();
    void runningChanged();
    void problemsChanged();
    void buildChoiceChanged();
    void devicesChanged();
    void deviceChanged();
    void buildToolsChanged();
    void runSettingsChanged();
    // A task or the program started (the Output page shown).
    void started();
    // What is chosen and kept: {build, target, initial, run, device, buildPreset, buildTarget}.
    void selectionChanged(const QVariantMap &selection);

private:
    struct BuildFolder {
        // As a preset says it: "${sourceDir}/…" inside the project, else absolute.
        QString binaryDir;
        // Relative to the project, else absolute.
        QString shown;
    };
    // A folder as typed (relative to the project, absolute, ~/…); none (told
    // in the output) for the project's own folder.
    [[nodiscard]] std::optional<BuildFolder> buildFolderFor(const QString &typed);
    // `add`'s CMakeUserPresets.json (given CMakePresets.json's and its bytes) written, its preset then chosen.
    void
    addUserPreset(const std::function<std::expected<AddedPreset, QString>(const QByteArray &, const QByteArray &)> &add
    );

    struct Configuration {
        QString title;
        QString preset;
        // Its path, on the project's machine.
        QString build;
        bool configured{false};
        // Its preset's vendor map for Kode.
        QJsonObject kode;
        // Its preset's environment: every task's (a build without a build preset, Deploy, Clean).
        QJsonObject environment;
        // A preset naming no binaryDir: given -B.
        bool presetWithoutFolder{false};

        // What its choices are kept by: presets may share a build folder.
        [[nodiscard]] QString key() const { return preset.isEmpty() ? build : QStringLiteral("preset:") + preset; }
    };
    struct Executable {
        QString name;
        QString program;
        // Where its install rule puts it.
        QString installed;
        // Its first source (a test's place).
        QString source;
    };

    [[nodiscard]] QString root() const;
    [[nodiscard]] QUrl urlOf(const QString &path) const;
    [[nodiscard]] const Configuration *chosen() const;
    [[nodiscard]] QVariantMap selection() const;
    // The -D of a configuration's first configure: the user's, else CMAKE_BUILD_TYPE=Debug (a preset: its own).
    [[nodiscard]] QList<CacheEdit> initialFor(const Configuration &configuration) const;
    void readCache(quint64 generation, const QString &reply, const QByteArray &index);

    void presetsRead(quint64 generation, const QByteArray &presets, const QByteArray &userPresets);
    // The presets read again after a change on disk: refreshed when their bytes differ from those last read.
    void presetsTouched();
    void askHostSystem(quint64 generation, const QByteArray &presets, const QByteArray &userPresets);
    void listed(quint64 generation, const QStringList &candidates);
    void scanned(quint64 generation);
    void choose(qint32 index);
    // The configuration kept in the settings: its preset or build folder's,
    // else the first configured, else the first; `again`: chosen even when
    // the same one stands (a refresh reads the targets again).
    void selectKept(bool again);
    // The settings' choices and kept configuration applied again when they
    // change (they may arrive after the project was made).
    void applySaved();
    void readTargets();
    // A build configured outside Kode has no answer from CMake's File API: configured again, once.
    void configureForReply();
    void codemodelRead(quint64 generation, const QString &reply, const QByteArray &codemodel);
    void targetsRead(quint64 generation);
    void setExecutables(QList<Executable> executables);
    void setTargetNames(const QStringList &names);

    [[nodiscard]] QList<Device> deviceList() const;
    [[nodiscard]] Device chosenDevice() const;
    // The platform a device is of (none: here, SSH).
    [[nodiscard]] sdk::Platform *platformOf(const Device &device) const;
    [[nodiscard]] sdk::PlatformRun platformRun(const QString &target) const;
    [[nodiscard]] RunSettings runSettings() const;
    void setRunSettings(const RunSettings &settings);
    // A choice kept per build folder (`kind`: "device", "buildPreset", "buildTarget").
    [[nodiscard]] QVariant choice(const QString &kind) const;
    void setChoice(const QString &kind, const QVariant &value);
    [[nodiscard]] const Executable *executable() const;
    void deployThen(std::function<void(bool)> then);

    // Runs `arguments` in the project's folder, stderr with stdout; `then`
    // with whether it succeeded.
    void startTask(const QString &task, const QStringList &arguments, std::function<void(bool)> then);
    // `process` set to run sh with `arguments` as the chosen configuration runs
    // its commands: in its container when its preset names one (an extension's
    // environment). False: that environment missing or refusing it, told when `tell`.
    [[nodiscard]] bool prepare(sdk::Process &process, const QStringList &arguments, bool tell);
    // `command` (a program and its arguments) as the chosen configuration runs it: in its
    // container, if any. None: that environment missing or refusing it, told when `tell`.
    [[nodiscard]] std::optional<QStringList> inEnvironment(const QStringList &command, bool tell);
    // Kode's tools for the folder (clangd) told to run in the chosen configuration's container, if any.
    void shareToolCommand();
    // The program's process set to run `command`, `here` or toward a device.
    [[nodiscard]] bool prepareProgram(bool here, const QStringList &command);
    void configureThen(std::function<void(bool)> then);
    void configureFinished(qint32 index, bool configured);
    void buildThen(std::function<void(bool)> then);
    void startProgram();
    void readTask();
    void taskLine(QStringView line);
    void startTests(const QString &pattern);
    [[nodiscard]] static QString resultOf(const QString &task, bool succeeded);
    void readTestResults(const QString &build);
    void testsListed();
    // Each GoogleTest program asked where its cases are, one at a time.
    void listNextGTest();
    [[nodiscard]] QStringList ctestWhere() const;
    void programLine(const QString &line);
    void taskFinished();
    void addIssue(const Issue &issue);
    void sendProblems();
    void clearProblems();

    sdk::Process m_process;
    sdk::Process m_program;
    // A host's system (`uname -s`), for its presets' conditions.
    sdk::Process m_probe;
    sdk::Process m_buildToolsProbe;
    QVariantMap m_buildTools;
    // The platform whose build it is.
    QPointer<sdk::Platform> m_platform;
    // Chosen once the presets are read again: the one a New … Configuration added.
    QString m_addedPreset;
    // ctest's list.
    sdk::Process m_testLister;
    sdk::Process m_gtestLister;
    QStringList m_gtestPrograms;
    OutputLines m_output;
    TestList m_tests;
    CacheSettings m_settings;
    std::optional<OutputParser> m_parser;
    std::function<void(bool)> m_then;
    // What follows configureThen()'s configure.
    std::function<void(bool)> m_afterConfigure;
    const Projects *m_projects;
    QUrl m_folder;
    QList<Configuration> m_configurations;
    QList<Executable> m_executables;
    QList<BuildPreset> m_buildPresets;
    QList<TestPreset> m_testPresets;
    QStringList m_buildTargets;
    QStringList m_readingNames;
    // The choices kept by build folder: "run" (then by target), "device", "buildPreset", "buildTarget".
    QVariantMap m_choices;
    // The settings' map for this folder as last applied.
    QVariantMap m_appliedSaved;
    // The program running's name.
    QString m_runName;
    QString m_target;
    QString m_task;
    // Darwin here; a host's as it answered (Linux until then, or when it does not).
    QString m_hostSystem;
    QString m_result;
    // refresh()'s, readTargets()' and what each read so far.
    QList<ConfigurePreset> m_presets;
    QStringList m_candidates;
    // The build folders the user added, kept with the folder's choice.
    QSet<QString> m_askedReply;
    QSet<QString> m_cached;
    QList<Executable> m_reading;
    // Each build folder's initial configuration, as edited.
    QHash<QString, QList<CacheEdit>> m_initial;
    // The problems told, by file; those not sent to Kode yet (a file's list goes at once).
    QHash<QString, QList<sdk::Problem>> m_problems;
    QSet<QString> m_unsent;
    QTimer m_problemTimer;
    // The presets' files and the folder (a file created), as last read.
    sdk::FileWatch m_presetsWatch;
    QTimer m_presetsTimer;
    QByteArray m_presetsText;
    QByteArray m_userPresetsText;
    quint64 m_generation{0};
    quint64 m_targetGeneration{0};
    qsizetype m_left{0};
    // Where each output's terminal styles are, line to line.
    TerminalStyle m_taskStyle;
    TerminalStyle m_programStyle;
    qint32 m_current{-1};
    qint32 m_errors{0};
    qint32 m_warnings{0};
    bool m_available{false};
    bool m_succeeded{false};
};

} // namespace kode::cmake
