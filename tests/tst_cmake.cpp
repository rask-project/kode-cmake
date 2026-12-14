#include "BuildOutput.h"
#include "Cache.h"
#include "CacheSettings.h"
#include "CodeModel.h"
#include "Commands.h"
#include "OutputLines.h"
#include "Presets.h"
#include "Project.h"
#include "Projects.h"
#include "Running.h"
#include "Terminal.h"
#include "TestList.h"
#include "Testing.h"
#include "UserPresets.h"

#include <Kode/Sdk/Host.h>

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>

using namespace Qt::StringLiterals;
using kode::cmake::Issue;
using kode::cmake::LineKind;
using kode::cmake::OutputParser;

namespace
{

// The character ranges of visual rows, as "from-to" each.
QStringList spansOf(const QVariantList &rows)
{
    QStringList shown;
    for (const QVariant &row : rows) {
        const QVariantMap map{row.toMap()};
        shown.append(
            QString::number(map.value(u"from"_s).toLongLong()) + u"-" + QString::number(map.value(u"to"_s).toLongLong())
        );
    }
    return shown;
}

} // namespace

class TestCMake : public QObject
{
    Q_OBJECT

private slots:
    void readsCompilersOutput();
    void readsCMakesMessages();
    void readsPresets();
    void addsABuildFolderPreset();
    void readsBuildTools();
    void readsTheCodemodel();
    void readsTheCache();
    void readsTheCachesProject();
    void editsTheCache();
    void editsTheInitialConfiguration();
    void writesTheOutput();
    void readsTerminalStyles();
    void selectsCharacters();
    void slicesAndCopiesSelection();
    void readsKodesVendorMap();
    void readsBuildPresets();
    void readsDevices();
    void splitsArguments();
    void runsHereWithSettings();
    void deploysToAnSshDevice();
    void configuresARealProject();
    void configuresARealPreset();
    void readsTestLists();
    void readsTestRuns();
    void readsTestFailures();
    void findsTheTestAtTheCursor();
    void keepsTestResults();
    void findsTestSources();
    void runsRealTests();
    void configuresWithNinja();
    void appliesTheSettingsThatArriveLate();
    void buildsInAContainer();
    void stagesWhereTheBuildWasMade();
    void readsPresetsAgainWhenTheyChange();
};

void TestCMake::readsCompilersOutput()
{
    OutputParser parser{u"/src/app"_s, u"/src/app/build"_s};
    LineKind kind{LineKind::Plain};

    QList<Issue> issues{parser.add(u"../main.cpp:12:5: error: use of undeclared identifier 'x'"_s, kind)};
    QCOMPARE(kind, LineKind::Error);
    QCOMPARE(issues.size(), 1);
    QCOMPARE(issues.first().file, u"/src/app/main.cpp"_s);
    QCOMPARE(issues.first().line, 11);
    QCOMPARE(issues.first().column, 4);
    QCOMPARE(issues.first().message, u"use of undeclared identifier 'x'"_s);

    issues = parser.add(u"/abs/a.h:3:1: warning: unused variable 'y' [-Werror,-Wunused-variable]"_s, kind);
    QCOMPARE(kind, LineKind::Warning);
    QCOMPARE(issues.first().severity, Issue::Warning);
    QCOMPARE(issues.first().code, u"-Wunused-variable"_s);
    QCOMPARE(issues.first().message, u"unused variable 'y'"_s);

    issues = parser.add(u"/abs/a.h:9: note: candidate here"_s, kind);
    QCOMPARE(kind, LineKind::Note);
    QCOMPARE(issues.first().column, -1);

    issues = parser.add(u"C:\\src\\a.cpp(7,3): error C2065: 'z': undeclared identifier"_s, kind);
    QCOMPARE(issues.first().code, u"C2065"_s);
    QCOMPARE(issues.first().line, 6);
    QCOMPARE(issues.first().column, 2);

    issues = parser.add(u"Warning: /src/app/Main.qml:4:9: Unqualified access [unqualified]"_s, kind);
    QCOMPARE(kind, LineKind::Warning);
    QCOMPARE(issues.first().code, u"unqualified"_s);
    QCOMPARE(issues.first().file, u"/src/app/Main.qml"_s);

    issues = parser.add(u"FAILED: CMakeFiles/app.dir/main.cpp.o"_s, kind);
    QVERIFY(issues.isEmpty());
    QCOMPARE(kind, LineKind::Error);
    issues = parser.add(u"[3/10] Building CXX object main.cpp.o"_s, kind);
    QVERIFY(issues.isEmpty());
    QCOMPARE(kind, LineKind::Plain);
    QCOMPARE(kode::cmake::withoutColors(u"\x1b[1m\x1b[31merror\x1b[0m"_s), u"error"_s);
}

void TestCMake::readsCMakesMessages()
{
    OutputParser parser{u"/src/app"_s, u"/src/app/build"_s};
    LineKind kind{LineKind::Plain};
    QVERIFY(parser.add(u"CMake Error at src/CMakeLists.txt:12 (find_package):"_s, kind).isEmpty());
    QCOMPARE(kind, LineKind::Error);
    QVERIFY(parser.add(u"  Could not find a package configuration file"_s, kind).isEmpty());
    QVERIFY(parser.add(u""_s, kind).isEmpty());
    QVERIFY(parser.add(u"  provided by \"Qt6\"."_s, kind).isEmpty());
    QVERIFY(parser.add(u"Call Stack (most recent call first):"_s, kind).isEmpty());
    QVERIFY(parser.add(u"  CMakeLists.txt:3 (include)"_s, kind).isEmpty());
    // The next message ends it.
    const QList<Issue> issues{parser.add(u"CMake Warning (dev) at CMakeLists.txt:1 (project):"_s, kind)};
    QCOMPARE(kind, LineKind::Warning);
    QCOMPARE(issues.size(), 1);
    QCOMPARE(issues.first().file, u"/src/app/src/CMakeLists.txt"_s);
    QCOMPARE(issues.first().line, 11);
    QCOMPARE(issues.first().code, u"find_package"_s);
    QCOMPARE(issues.first().message, u"Could not find a package configuration file provided by \"Qt6\"."_s);
    const std::optional<Issue> open{parser.finish()};
    QVERIFY(open.has_value());
    QCOMPARE(open->severity, Issue::Warning);
    QVERIFY(!parser.finish().has_value());
}

void TestCMake::addsABuildFolderPreset()
{
    QCOMPARE(kode::cmake::presetName(u"build/Release"_s), u"release"_s);
    QCOMPARE(kode::cmake::presetName(u"/tmp/My Build/"_s), u"my-build"_s);
    QCOMPARE(kode::cmake::presetName(u"!!"_s), u"build"_s);
    const kode::cmake::BuildFolderChoice choice{
        .binaryDir = u"${sourceDir}/build/Release"_s,
        .displayName = u"build/Release (Release)"_s,
        .buildType = u"Release"_s,
        .generator = u"Ninja"_s,
        .cCompiler = u"/usr/bin/clang"_s,
        .cxxCompiler = {},
        .toolchainFile = u"/opt/tc.cmake"_s,
        .prefixPaths = {u"/opt/a"_s, u"/opt/b"_s},
        .searchFolders = {u"/opt/llvm/bin"_s},
        .cacheVariables = {u"BUILD_TESTING=OFF"_s, u"OPT:BOOL=ON"_s, u"=x"_s, u"NOVALUE"_s},
    };
    const QByteArray user{R"({"version": 6, "configurePresets": [{"name": "release", "binaryDir": "/tmp/r"}]})"};
    const auto added{kode::cmake::withUserPreset({}, user, u"release"_s, kode::cmake::buildFolderPreset(choice))};
    QVERIFY(added.has_value());
    QCOMPARE(added->name, u"release-2"_s);
    const QList<kode::cmake::ConfigurePreset> presets{
        kode::cmake::configurePresets({}, added->userPresets, u"/src/app"_s, u"Darwin"_s)
    };
    QCOMPARE(presets.size(), 2);
    QCOMPARE(presets.at(1).name, u"release-2"_s);
    QCOMPARE(presets.at(1).title, u"build/Release (Release)"_s);
    QCOMPARE(presets.at(1).binaryDir, u"/src/app/build/Release"_s);
    // $penv{PATH} is CMake's to expand: not in the environment the tasks get.
    QVERIFY(!presets.at(1).environment.contains(u"PATH"_s));
    const QJsonArray configure(QJsonDocument::fromJson(added->userPresets).object()[u"configurePresets"_s].toArray());
    const QJsonObject written{configure.at(1).toObject()};
    QCOMPARE(written[u"generator"_s].toString(), u"Ninja"_s);
    QCOMPARE(written[u"environment"_s].toObject()[u"PATH"_s].toString(), u"/opt/llvm/bin:$penv{PATH}"_s);
    const QJsonObject cache{written[u"cacheVariables"_s].toObject()};
    QCOMPARE(cache[u"CMAKE_PREFIX_PATH"_s].toString(), u"/opt/a;/opt/b"_s);
    QCOMPARE(cache[u"CMAKE_BUILD_TYPE"_s].toString(), u"Release"_s);
    QCOMPARE(cache[u"CMAKE_C_COMPILER"_s].toString(), u"/usr/bin/clang"_s);
    QVERIFY(!cache.contains(u"CMAKE_CXX_COMPILER"_s));
    QCOMPARE(cache[u"CMAKE_TOOLCHAIN_FILE"_s].toString(), u"/opt/tc.cmake"_s);
    QCOMPARE(cache[u"BUILD_TESTING"_s].toString(), u"OFF"_s);
    QCOMPARE(cache[u"OPT"_s].toObject()[u"type"_s].toString(), u"BOOL"_s);
    QCOMPARE(cache[u"OPT"_s].toObject()[u"value"_s].toString(), u"ON"_s);
    QCOMPARE(cache.size(), 7);
    QCOMPARE(
        kode::cmake::buildPresets({}, added->userPresets, u"/src/app"_s, u"Darwin"_s).at(0).configurePreset,
        u"release-2"_s
    );
    // Nothing chosen: CMake's choices, nothing written for them.
    const QJsonObject plain{kode::cmake::buildFolderPreset({.binaryDir = u"/b"_s})};
    QVERIFY(!plain.contains(u"generator"_s));
    QVERIFY(!plain.contains(u"environment"_s));
    QCOMPARE(plain[u"cacheVariables"_s].toObject().size(), 1);
}

void TestCMake::readsBuildTools()
{
    const QVariantMap tools{kode::cmake::buildToolsFrom(
        u"generator\tNinja\ngenerator\tUnix Makefiles\nc\t/usr/bin/clang\nc\t/usr/bin/clang\n"
        "cxx\t/usr/bin/clang++\nnoise\n"_s
    )};
    QCOMPARE(tools[u"generators"_s].toStringList(), (QStringList{u"Ninja"_s, u"Unix Makefiles"_s}));
    QCOMPARE(tools[u"cCompilers"_s].toStringList(), QStringList{u"/usr/bin/clang"_s});
    QCOMPARE(tools[u"cxxCompilers"_s].toStringList(), QStringList{u"/usr/bin/clang++"_s});
    // The real script, here: this Mac has a C compiler.
    QProcess probe;
    const QStringList command{kode::cmake::buildToolsCommand()};
    probe.start(u"sh"_s, command);
    QVERIFY(probe.waitForFinished(20000));
    QCOMPARE(probe.exitCode(), 0);
    const QVariantMap found{kode::cmake::buildToolsFrom(QString::fromUtf8(probe.readAllStandardOutput()))};
    QVERIFY(!found[u"cCompilers"_s].toStringList().isEmpty());
    // The user's search folders go before the PATH in every task.
    QProcess task;
    QProcessEnvironment environment{QProcessEnvironment::systemEnvironment()};
    environment.insert(kode::cmake::searchPathVariable.toString(), u"/opt/first:/opt/second"_s);
    task.setProcessEnvironment(environment);
    task.start(u"sh"_s, kode::cmake::taskShell() + QStringList{u"sh"_s, u"-c"_s, u"echo $PATH"_s});
    QVERIFY(task.waitForFinished(20000));
    QVERIFY(task.readAllStandardOutput().startsWith("/opt/first:/opt/second:"));
}

void TestCMake::readsPresets()
{
    const QByteArray presets{R"({
        "version": 6,
        "configurePresets": [
            {"name": "base", "hidden": true, "generator": "Ninja", "binaryDir": "${sourceDir}/build/${presetName}",
             "environment": {"JAVA_HOME": "/jdk", "TOOLS": "${sourceDir}/tools", "PATH": "/x:$penv{PATH}", "GONE": null}},
            {"name": "debug", "displayName": "Debug", "inherits": "base", "environment": {"JAVA_HOME": "/jdk17"}},
            {"name": "windows", "inherits": "base",
             "condition": {"type": "equals", "lhs": "${hostSystemName}", "rhs": "Windows"}},
            {"name": "mac", "inherits": ["base"], "binaryDir": "out/${generator}",
             "condition": {"type": "anyOf", "conditions": [
                 {"type": "inList", "string": "${hostSystemName}", "list": ["Darwin", "Linux"]},
                 {"type": "const", "value": false}]}},
            {"name": "never", "condition": {"type": "not", "condition": {"type": "const", "value": true}}}
        ]
    })"};
    const QByteArray user{R"({"configurePresets": [{"name": "mine", "binaryDir": "/tmp/mine"}]})"};
    const QList<kode::cmake::ConfigurePreset> found{
        kode::cmake::configurePresets(presets, user, u"/src/app"_s, u"Darwin"_s)
    };
    QCOMPARE(found.size(), 3);
    QCOMPARE(found.at(0).name, u"debug"_s);
    QCOMPARE(found.at(0).title, u"Debug"_s);
    QCOMPARE(found.at(0).binaryDir, u"/src/app/build/debug"_s);
    QCOMPARE(found.at(1).title, u"mac"_s);
    QCOMPARE(found.at(1).binaryDir, u"/src/app/out/Ninja"_s);
    QCOMPARE(found.at(2).binaryDir, u"/tmp/mine"_s);
    // Inherited, the preset's own first; one reading another variable left to CMake.
    QCOMPARE(found.at(0).environment, (QJsonObject{{u"JAVA_HOME"_s, u"/jdk17"_s}, {u"TOOLS"_s, u"/src/app/tools"_s}}));
    QVERIFY(found.at(2).environment.isEmpty());
    QVERIFY(kode::cmake::configurePresets("not json", {}, u"/src"_s, u"Darwin"_s).isEmpty());
}

void TestCMake::readsTheCodemodel()
{
    QCOMPARE(
        kode::cmake::newestIndex({u"codemodel-v2-1.json"_s, u"index-2026-01.json"_s, u"index-2026-03.json"_s}),
        u"index-2026-03.json"_s
    );
    QCOMPARE(
        kode::cmake::codemodelFile(R"({"reply": {"codemodel-v2": {"jsonFile": "codemodel-v2-ab.json"}}})"),
        u"codemodel-v2-ab.json"_s
    );
    const QList<kode::cmake::TargetFile> files{kode::cmake::targetFiles(R"({"configurations": [{"name": "Debug",
        "targets": [{"name": "app", "jsonFile": "target-app.json"}, {"name": "lib", "jsonFile": "target-lib.json"}]}]})"
    )};
    QCOMPARE(files.size(), 2);
    QCOMPARE(files.at(1).file, u"target-lib.json"_s);

    const auto app{kode::cmake::target(
        R"({"name": "app", "type": "EXECUTABLE", "artifacts": [{"path": "App.app/Contents/MacOS/App"}]})",
        u"/src/build"_s
    )};
    QVERIFY(app.has_value());
    QCOMPARE(app->program, u"/src/build/App.app/Contents/MacOS/App"_s);
    const auto lib{
        kode::cmake::target(R"({"name": "lib", "type": "STATIC_LIBRARY", "artifacts": [{"path": "liblib.a"}]})", {})
    };
    QVERIFY(lib.has_value());
    QVERIFY(lib->program.isEmpty());
    QVERIFY(!kode::cmake::target("{}", {}).has_value());
}

namespace
{

const QByteArray cacheReply{R"({"entries": [
    {"name": "CMAKE_BUILD_TYPE", "type": "STRING", "value": "Debug",
     "properties": [{"name": "HELPSTRING", "value": "Choose the type of build"},
                    {"name": "STRINGS", "value": "Debug;Release;RelWithDebInfo"}]},
    {"name": "CMAKE_AR", "type": "FILEPATH", "value": "/usr/bin/ar",
     "properties": [{"name": "ADVANCED", "value": "1"}]},
    {"name": "BUILD_TESTS", "type": "BOOL", "value": "ON", "properties": []},
    {"name": "CMAKE_HOME_DIRECTORY", "type": "INTERNAL", "value": "/src"},
    {"name": "CMAKE_ROOT", "type": "STATIC", "value": "/cmake"}
]})"};

QStringList names(const kode::cmake::CacheSettings &settings)
{
    QStringList found;
    for (qint32 row{0}; row < settings.rowCount(); ++row) {
        found.append(settings.data(settings.index(row), kode::cmake::CacheSettings::NameRole).toString());
    }
    return found;
}

QVariant field(const kode::cmake::CacheSettings &settings, const QString &name, qint32 role)
{
    const qsizetype row{names(settings).indexOf(name)};
    return row < 0 ? QVariant{} : settings.data(settings.index(static_cast<qint32>(row)), role);
}

} // namespace

void TestCMake::readsTheCache()
{
    QCOMPARE(
        kode::cmake::cacheFile(R"({"reply": {"cache-v2": {"jsonFile": "cache-v2-cd.json"}}})"),
        u"cache-v2-cd.json"_s
    );
    const QList<kode::cmake::CacheEntry> entries{kode::cmake::cacheEntries(cacheReply)};
    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries.at(0).name, u"BUILD_TESTS"_s);
    QCOMPARE(entries.at(1).name, u"CMAKE_AR"_s);
    QVERIFY(entries.at(1).advanced);
    QCOMPARE(entries.at(2).help, u"Choose the type of build"_s);
    QCOMPARE(entries.at(2).options, (QStringList{u"Debug"_s, u"Release"_s, u"RelWithDebInfo"_s}));
    QVERIFY(kode::cmake::cacheEntries("not json").isEmpty());

    QCOMPARE(
        kode::cmake::cacheArguments({
            {.name = u"A"_s, .type = u"BOOL"_s, .value = u"OFF"_s, .unset = false},
            {.name = u"B"_s, .type = u"UNINITIALIZED"_s, .value = u"x y"_s, .unset = false},
            {.name = u"C"_s, .type = {}, .value = {}, .unset = true},
        }),
        (QStringList{u"-DA:BOOL=OFF"_s, u"-DB=x y"_s, u"-UC"_s})
    );
}

void TestCMake::readsTheCachesProject()
{
    const QByteArray cache{"# For build in directory: /work/other/build\n"
                           "CMAKE_BUILD_TYPE:STRING=Debug\n"
                           "CMAKE_HOME_DIRECTORY:INTERNAL=/work/other\n"
                           "CMAKE_ROOT:INTERNAL=/opt/cmake\n"};
    QCOMPARE(kode::cmake::cacheSourceFolder(cache), u"/work/other"_s);
    QVERIFY(kode::cmake::cacheSourceFolder("CMAKE_BUILD_TYPE:STRING=Debug\n").isEmpty());
}

void TestCMake::editsTheCache()
{
    using kode::cmake::CacheSettings;
    CacheSettings settings;
    QSignalSpy changes{&settings, &CacheSettings::changesChanged};
    settings.setCache(kode::cmake::cacheEntries(cacheReply));
    QVERIFY(settings.isRead());
    QVERIFY(!settings.initial());
    // Advanced ones on request.
    QCOMPARE(names(settings), (QStringList{u"BUILD_TESTS"_s, u"CMAKE_BUILD_TYPE"_s}));
    settings.setShowAdvanced(true);
    QCOMPARE(names(settings).size(), 3);
    settings.setFilter(u"build"_s);
    QCOMPARE(names(settings), (QStringList{u"BUILD_TESTS"_s, u"CMAKE_BUILD_TYPE"_s}));
    settings.setFilter({});
    settings.setShowAdvanced(false);

    settings.setValue(u"CMAKE_BUILD_TYPE"_s, u"Release"_s);
    settings.setValue(u"CMAKE_AR"_s, u"/opt/ar"_s);
    settings.unset(u"BUILD_TESTS"_s);
    settings.add(u"EXTRA_DIR"_s, u"PATH"_s, u"/opt/extra"_s);
    QCOMPARE(settings.changes(), 4);
    // A changed advanced one stays shown; one added comes last.
    QCOMPARE(names(settings), (QStringList{u"BUILD_TESTS"_s, u"CMAKE_AR"_s, u"CMAKE_BUILD_TYPE"_s, u"EXTRA_DIR"_s}));
    QCOMPARE(field(settings, u"CMAKE_BUILD_TYPE"_s, CacheSettings::ValueRole).toString(), u"Release"_s);
    QVERIFY(field(settings, u"BUILD_TESTS"_s, CacheSettings::UnsetRole).toBool());
    QVERIFY(field(settings, u"EXTRA_DIR"_s, CacheSettings::AddedRole).toBool());
    QCOMPARE(
        kode::cmake::cacheArguments(settings.edits()),
        (QStringList{
            u"-UBUILD_TESTS"_s,
            u"-DCMAKE_AR:FILEPATH=/opt/ar"_s,
            u"-DCMAKE_BUILD_TYPE:STRING=Release"_s,
            u"-DEXTRA_DIR:PATH=/opt/extra"_s
        })
    );

    // Back to the cache's value: no edit; one added and unset: gone; reset.
    settings.setValue(u"CMAKE_AR"_s, u"/usr/bin/ar"_s);
    settings.unset(u"EXTRA_DIR"_s);
    settings.reset(u"BUILD_TESTS"_s);
    QCOMPARE(settings.changes(), 1);
    QCOMPARE(names(settings), (QStringList{u"BUILD_TESTS"_s, u"CMAKE_BUILD_TYPE"_s}));

    // A new cache keeps the edits; Reset drops them.
    settings.setCache(kode::cmake::cacheEntries(cacheReply));
    QCOMPARE(settings.changes(), 1);
    settings.resetAll();
    QCOMPARE(settings.changes(), 0);
    QVERIFY(changes.count() > 0);
}

void TestCMake::editsTheInitialConfiguration()
{
    using kode::cmake::CacheSettings;
    CacheSettings settings;
    QSignalSpy edited{&settings, &CacheSettings::initialEdited};
    settings.setInitial({{.name = u"CMAKE_BUILD_TYPE"_s, .type = u"STRING"_s, .value = u"Debug"_s, .unset = false}});
    QVERIFY(settings.initial());
    settings.add(u"HELLO_NAME"_s, u"STRING"_s, u"Kode"_s);
    settings.setValue(u"CMAKE_BUILD_TYPE"_s, u"Release"_s);
    // Edited in place: nothing pending.
    QCOMPARE(settings.changes(), 0);
    QCOMPARE(edited.count(), 2);
    QCOMPARE(
        kode::cmake::cacheArguments(settings.initialEntries()),
        (QStringList{u"-DCMAKE_BUILD_TYPE:STRING=Release"_s, u"-DHELLO_NAME:STRING=Kode"_s})
    );
    settings.unset(u"CMAKE_BUILD_TYPE"_s);
    QCOMPARE(names(settings), QStringList{u"HELLO_NAME"_s});
    QCOMPARE(edited.count(), 3);
}

namespace
{

struct Run {
    QList<Issue> issues;
    QString output;
    int exitCode{-1};
};

// As the plugin runs a task (`environment` added), each line through the parser.
Run run(
    const QString &folder,
    const QString &build,
    const QStringList &arguments,
    const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment()
)
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.setProcessEnvironment(environment);
    process.start(u"sh"_s, kode::cmake::taskShell() + arguments);
    process.waitForFinished(300000);
    Run done;
    done.output = QString::fromUtf8(process.readAll());
    done.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    OutputParser parser{folder, build};
    LineKind kind{LineKind::Plain};
    for (const QString &line : done.output.split(u'\n')) {
        done.issues.append(parser.add(kode::cmake::withoutColors(line), kind));
    }
    if (const std::optional<Issue> open{parser.finish()}; open.has_value()) {
        done.issues.append(*open);
    }
    return done;
}

QByteArray readFile(const QString &path)
{
    QFile file{path};
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

void writeQueries(const QString &build)
{
    for (const QStringView query : {kode::cmake::codemodelQuery, kode::cmake::cacheQuery}) {
        const QString path{build + u'/' + query.toString()};
        QDir{}.mkpath(QFileInfo{path}.path());
        QFile file{path};
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
}

// The project copied into `into`.
QString copyProject(const QString &name, const QTemporaryDir &into)
{
    const QDir source{QStringLiteral(PROJECTS_DIR) + u'/' + name};
    const QString target{into.path() + u'/' + name};
    QDir{}.mkpath(target);
    for (const QString &file : source.entryList(QDir::Files)) {
        QFile::copy(source.filePath(file), target + u'/' + file);
    }
    return target;
}

// The build's reply: its executables by name, its cache.
struct Reply {
    QList<kode::cmake::Target> executables;
    QList<kode::cmake::CacheEntry> cache;
};

Reply readReply(const QString &build)
{
    const QString folder{build + u'/' + kode::cmake::replyFolder.toString()};
    const QByteArray index{readFile(folder + u'/' + kode::cmake::newestIndex(QDir{folder}.entryList(QDir::Files)))};
    Reply reply;
    const QByteArray codemodel{readFile(folder + u'/' + kode::cmake::codemodelFile(index))};
    for (const kode::cmake::TargetFile &file : kode::cmake::targetFiles(codemodel)) {
        const auto found{kode::cmake::target(readFile(folder + u'/' + file.file), build)};
        if (found.has_value() && !found->program.isEmpty()) {
            reply.executables.append(*found);
        }
    }
    reply.cache = kode::cmake::cacheEntries(readFile(folder + u'/' + kode::cmake::cacheFile(index)));
    return reply;
}

const kode::cmake::CacheEntry *entryNamed(const QList<kode::cmake::CacheEntry> &entries, const QString &name)
{
    const auto found{std::ranges::find(entries, name, &kode::cmake::CacheEntry::name)};
    return found != entries.cend() ? &*found : nullptr;
}

} // namespace

void TestCMake::configuresARealProject()
{
    if (QStandardPaths::findExecutable(u"cmake"_s).isEmpty()) {
        QSKIP("No cmake to configure with.");
    }
    const QTemporaryDir temporary;
    const QString folder{copyProject(u"hello-qt"_s, temporary)};
    const QString build{folder + u"/build"_s};
    writeQueries(build);

    // The first time, as the plugin configures a new build/ with its initial configuration:
    // nothing says where Qt is, told at find_package().
    const QList<kode::cmake::CacheEdit> initial{
        {.name = u"CMAKE_BUILD_TYPE"_s, .type = u"STRING"_s, .value = u"Debug"_s, .unset = false},
    };
    const QStringList configure{
        u"cmake"_s,
        u"-S"_s,
        folder,
        u"-B"_s,
        build,
        u"-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"_s,
    };
    // Even with a Qt on the PATH (Kode's language servers' folders) and in Qt6_DIR: not inherited.
    QProcessEnvironment environment{QProcessEnvironment::systemEnvironment()};
    const QString qt{u"/opt/Qt/6.12.0/macos"_s};
    if (QFileInfo::exists(qt + u"/lib/cmake/Qt6"_s)) {
        environment.insert(u"PATH"_s, qt + u"/bin:"_s + environment.value(u"PATH"_s));
        environment.insert(u"Qt6_DIR"_s, qt + u"/lib/cmake/Qt6"_s);
    }
    const Run done{run(folder, build, configure + kode::cmake::cacheArguments(initial), environment)};
    if (done.exitCode == 0) {
        QSKIP("This machine finds Qt by itself (not through the PATH).");
    }
    const auto atFindPackage{std::ranges::find_if(done.issues, [&folder](const Issue &issue) {
        return issue.file == folder + u"/CMakeLists.txt"_s && issue.line == 8 && issue.severity == Issue::Error;
    })};
    QVERIFY2(atFindPackage != done.issues.cend(), qPrintable(done.output));
    QCOMPARE(atFindPackage->code, u"find_package"_s);
    QVERIFY(atFindPackage->message.contains(u"Qt6"_s));
}

void TestCMake::configuresARealPreset()
{
    if (QStandardPaths::findExecutable(u"cmake"_s).isEmpty() || QStandardPaths::findExecutable(u"ninja"_s).isEmpty()) {
        QSKIP("No cmake or ninja to configure with.");
    }
    const QTemporaryDir temporary;
    const QString folder{copyProject(u"hello-qt-presets"_s, temporary)};
    const QList<kode::cmake::ConfigurePreset> presets{kode::cmake::configurePresets(
        readFile(folder + u"/CMakePresets.json"_s),
        readFile(folder + u"/CMakeUserPresets.json"_s),
        folder,
        u"Darwin"_s
    )};
    QStringList names;
    std::ranges::for_each(presets, [&names](const kode::cmake::ConfigurePreset &preset) { names.append(preset.name); });
    // The project's are hidden bases; the user's for this platform only, Qt where each says.
    QCOMPARE(names, (QStringList{u"mac-debug"_s, u"mac-release"_s}));
    QCOMPARE(presets.at(0).title, u"Debug (macOS)"_s);
    QCOMPARE(presets.at(0).binaryDir, folder + u"/build/mac-debug"_s);
    QStringList onLinux;
    std::ranges::for_each(
        kode::cmake::configurePresets(
            readFile(folder + u"/CMakePresets.json"_s),
            readFile(folder + u"/CMakeUserPresets.json"_s),
            folder,
            u"Linux"_s
        ),
        [&onLinux](const kode::cmake::ConfigurePreset &preset) { onLinux.append(preset.title); }
    );
    QCOMPARE(onLinux, (QStringList{u"Debug (Linux)"_s, u"Release (Linux)"_s}));

    // As Configure runs a preset: in the project's folder, its binaryDir the build.
    const QString build{presets.at(0).binaryDir};
    writeQueries(build);
    const QStringList configure{u"cmake"_s, u"--preset"_s, u"mac-debug"_s, u"-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"_s};
    Run done{run(folder, build, configure)};
    if (done.output.contains(u"Could not find a package configuration file provided by \"Qt6\""_s)) {
        QSKIP("No Qt where mac-debug says (/opt/Qt/6.12.0/macos).");
    }
    QVERIFY2(done.exitCode == 0, qPrintable(done.output));
    QVERIFY(QFile::exists(build + u"/build.ninja"_s));
    QVERIFY(QFile::exists(build + u"/compile_commands.json"_s));

    Reply reply{readReply(build)};
    names.clear();
    std::ranges::for_each(reply.executables, [&names](const kode::cmake::Target &target) {
        names.append(target.name);
    });
    names.sort();
    QCOMPARE(names, (QStringList{u"hello-cli"_s, u"hello-qt"_s}));
    const QString app{std::ranges::find(reply.executables, u"hello-qt"_s, &kode::cmake::Target::name)->program};
    const QString cli{std::ranges::find(reply.executables, u"hello-cli"_s, &kode::cmake::Target::name)->program};
    QCOMPARE(app, build + u"/hello-qt.app/Contents/MacOS/hello-qt"_s);
    QCOMPARE(entryNamed(reply.cache, u"CMAKE_BUILD_TYPE"_s)->value, u"Debug"_s);
    const kode::cmake::CacheEntry *const style{entryNamed(reply.cache, u"HELLO_STYLE"_s)};
    QVERIFY(style != nullptr);
    QCOMPARE(style->options, (QStringList{u"Plain"_s, u"Bold"_s, u"Italic"_s}));
    QCOMPARE(style->help, u"How the greeting looks"_s);
    QCOMPARE(entryNamed(reply.cache, u"HELLO_GREETING_LOUD"_s)->type, u"BOOL"_s);
    QVERIFY(entryNamed(reply.cache, u"CMAKE_AR"_s)->advanced);

    // A setting applied: configured again with it, the cache changed.
    kode::cmake::CacheSettings settings;
    settings.setCache(reply.cache);
    settings.setValue(u"HELLO_STYLE"_s, u"Bold"_s);
    settings.setValue(u"HELLO_GREETING_LOUD"_s, u"ON"_s);
    done = run(folder, build, configure + kode::cmake::cacheArguments(settings.edits()));
    QVERIFY2(done.exitCode == 0, qPrintable(done.output));
    reply = readReply(build);
    QCOMPARE(entryNamed(reply.cache, u"HELLO_STYLE"_s)->value, u"Bold"_s);
    QCOMPARE(entryNamed(reply.cache, u"HELLO_GREETING_LOUD"_s)->value, u"ON"_s);

    // Built and run.
    done = run(folder, build, {u"cmake"_s, u"--build"_s, build, u"--parallel"_s});
    QVERIFY2(done.exitCode == 0, qPrintable(done.output));
    QVERIFY(QFile::exists(app));
    done = run(build, build, {cli});
    QVERIFY(done.output.startsWith(u"Hello from Qt "_s));

    // A compiler's error in its document, at its place (ninja runs it from the build folder).
    QFile source{folder + u"/cli.cpp"_s};
    QVERIFY(source.open(QIODevice::Append));
    source.write("int broken() { return undeclared; }\n");
    source.close();
    done = run(folder, build, {u"cmake"_s, u"--build"_s, build, u"--parallel"_s});
    QVERIFY(done.exitCode != 0);
    const auto error{std::ranges::find_if(done.issues, [](const Issue &issue) {
        return issue.severity == Issue::Error && issue.file.endsWith(u"/cli.cpp"_s);
    })};
    QVERIFY2(error != done.issues.cend(), qPrintable(done.output));
    QCOMPARE(QFileInfo{error->file}.canonicalFilePath(), QFileInfo{folder + u"/cli.cpp"_s}.canonicalFilePath());
    QCOMPARE(error->line, 13);
    QVERIFY(error->message.contains(u"undeclared"_s));
}

void TestCMake::writesTheOutput()
{
    using Role = kode::cmake::OutputLines::Role;
    kode::cmake::OutputLines output;
    QSignalSpy appended{&output, &kode::cmake::OutputLines::appended};
    QSignalSpy inserted{&output, &QAbstractItemModel::rowsInserted};
    output.append(u"cmake --build build"_s, LineKind::Command);
    output.append(u"main.cpp:3:1: error: oops"_s, LineKind::Error, QUrl::fromLocalFile(u"/src/main.cpp"_s), 2, 0);
    output.append(u"two\nlines"_s, LineKind::Plain);
    // Added together, a moment later.
    QCOMPARE(output.rowCount(), 0);
    QTRY_COMPARE(output.rowCount(), 3);
    QCOMPARE(appended.count(), 1);
    QCOMPARE(inserted.count(), 1);
    QCOMPARE(output.text(0, 2), u"cmake --build build\nmain.cpp:3:1: error: oops\ntwo lines"_s);
    QVERIFY(output.data(output.index(0), Role::BoldRole).toBool());
    QCOMPARE(output.data(output.index(1), Role::TintRole).value<QColor>(), QColor(0xe5, 0x53, 0x4b));
    QVERIFY(!output.data(output.index(2), Role::TintRole).value<QColor>().isValid());
    QVERIFY(output.data(output.index(2), Role::RichRole).toString().isEmpty());
    QCOMPARE(output.text(2, 1), u"main.cpp:3:1: error: oops\ntwo lines"_s);

    const QVariantMap place{output.placeAt(1)};
    QCOMPARE(place.value(u"file"_s).toUrl(), QUrl::fromLocalFile(u"/src/main.cpp"_s));
    QCOMPARE(place.value(u"line"_s).toLongLong(), 2);
    QVERIFY(output.data(output.index(1), Role::HasPlaceRole).toBool());
    QVERIFY(output.placeAt(0).isEmpty());
    QVERIFY(output.placeAt(7).isEmpty());

    output.clear();
    QCOMPARE(output.rowCount(), 0);
    output.append(u"again"_s, LineKind::Note);
    output.flush();
    QCOMPARE(output.text(0, 0), u"again"_s);

    // The newest 10 000: the oldest leave, added or not.
    output.clear();
    for (qint32 index{0}; index < 10003; ++index) {
        output.append(QString::number(index), LineKind::Plain);
    }
    QTRY_COMPARE(output.rowCount(), 10000);
    QCOMPARE(output.text(0, 0), u"3"_s);
    QSignalSpy removed{&output, &QAbstractItemModel::rowsRemoved};
    for (qint32 index{10003}; index < 10010; ++index) {
        output.append(QString::number(index), LineKind::Plain);
    }
    QTRY_COMPARE(output.text(9999, 9999), u"10009"_s);
    QCOMPARE(removed.count(), 1);
    QCOMPARE(output.rowCount(), 10000);
    QCOMPARE(output.text(0, 0), u"10"_s);
}

void TestCMake::readsTerminalStyles()
{
    using kode::cmake::StyleRun;
    using kode::cmake::TerminalStyle;
    namespace style = kode::cmake::style;
    TerminalStyle state;
    // Qt's logging as an app colors it: bold red, then plain.
    kode::cmake::StyledLine line{kode::cmake::styled(u"\x1b[1;31mcritical\x1b[0m: no device"_s, state)};
    QCOMPARE(line.text, u"critical: no device"_s);
    QCOMPARE(line.runs.size(), 1);
    QCOMPARE(line.runs.first().start, 0);
    QCOMPARE(line.runs.first().length, 8);
    QCOMPARE(line.runs.first().style.foreground, 0xffcd3131u);
    QCOMPARE(line.runs.first().style.flags, style::bold);
    QVERIFY(state.plain());

    // A style left open goes on to the next line, until reset.
    line = kode::cmake::styled(u"\x1b[33mwarning starts"_s, state);
    QCOMPARE(line.runs.size(), 1);
    line = kode::cmake::styled(u"and goes on\x1b[39m here"_s, state);
    QCOMPARE(line.text, u"and goes on here"_s);
    QCOMPARE(line.runs.size(), 1);
    QCOMPARE(line.runs.first().length, 11);
    QVERIFY(state.plain());

    // 256 colors, RGB (both separators), backgrounds, italic and underline.
    line = kode::cmake::styled(u"\x1b[38;5;196ma\x1b[38;2;1;2;3mb\x1b[38:2:4:5:6;48;5;232;3;4mc\x1b[m"_s, state);
    QCOMPARE(line.text, u"abc"_s);
    QCOMPARE(line.runs.size(), 3);
    QCOMPARE(line.runs.at(0).style.foreground, 0xffff0000u);
    QCOMPARE(line.runs.at(1).style.foreground, 0xff010203u);
    QCOMPARE(line.runs.at(2).style.foreground, 0xff040506u);
    QCOMPARE(line.runs.at(2).style.background, 0xff080808u);
    QCOMPARE(line.runs.at(2).style.flags, style::italic | style::underline);

    // Other sequences left out; a line redrawn after a carriage return.
    line = kode::cmake::styled(u"\x1b]0;title\x07\x1b[2K\x1b[1Gloading 10%\rloading 100%"_s, state);
    QCOMPARE(line.text, u"loading 100%"_s);
    QVERIFY(line.runs.isEmpty());

    // In the page: the terminal's styles over the line's, as rich text; plain text escaped.
    kode::cmake::OutputLines output;
    state = {};
    line = kode::cmake::styled(u"[\x1b[1;32mok\x1b[0m] \x1b[2mfaint\x1b[22m \x1b[7mshown\x1b[27m <b>"_s, state);
    output.append(line.text, LineKind::Plain, {}, -1, -1, line.runs);
    output.flush();
    QCOMPARE(output.text(0, 0), u"[ok] faint shown <b>"_s);
    const QString rich{output.data(output.index(0), kode::cmake::OutputLines::RichRole).toString()};
    QVERIFY2(rich.contains(u"color:rgba(13,188,121,1);font-weight:bold;\">ok</span>"_s), qPrintable(rich));
    QVERIFY(rich.contains(u"rgba(128,128,128,0.6)"_s));
    QVERIFY(rich.contains(u"background-color:rgba(128,128,128,1)"_s));
    QVERIFY(rich.contains(u" &lt;b&gt;"_s));
    QVERIFY(rich.startsWith(u"<span style=\"white-space:pre\">["_s));
}

void TestCMake::selectsCharacters()
{
    kode::cmake::OutputLines output;
    output.append(u"the quick brown fox"_s, LineKind::Plain);
    output.append(u""_s, LineKind::Plain);
    output.append(u"supercalifragilisticexpialidocious"_s, LineKind::Plain);
    output.flush();
    QCOMPARE(output.rowCount(), 3);

    // The wrap at a width: at the last space before it, else where it runs out.
    const qreal width{(10 * output.charWidth()) + 1};
    QCOMPARE(spansOf(output.visualRows(0, width)), (QStringList{u"0-9"_s, u"10-19"_s}));
    QCOMPARE(
        spansOf(output.visualRows(0, (5 * output.charWidth()) + 1)),
        (QStringList{u"0-3"_s, u"4-9"_s, u"10-15"_s, u"16-19"_s})
    );
    // An empty row is one row of no characters; a word over the width is split.
    QCOMPARE(spansOf(output.visualRows(1, width)), (QStringList{u"0-0"_s}));
    QCOMPARE(spansOf(output.visualRows(2, width)), (QStringList{u"0-10"_s, u"10-20"_s, u"20-30"_s, u"30-34"_s}));
}

void TestCMake::slicesAndCopiesSelection()
{
    // The styles over a slice of the line, the rest plain.
    kode::cmake::OutputLines styled;
    styled.append(
        u"speak the word"_s,
        LineKind::Plain,
        {},
        -1,
        -1,
        {kode::cmake::StyleRun{.style = kode::cmake::TerminalStyle{}, .start = 10, .length = 4}}
    );
    styled.flush();
    QVERIFY(styled.richFor(0, 0, 14).contains(u"\">word</span>"_s));
    const QString head{styled.richFor(0, 0, 5)};
    QVERIFY(!head.contains(u"<span style=\"color"_s));
    QVERIFY(head.contains(u"speak</span>"_s));

    // The selection on the clipboard: the edge rows sliced to their columns.
    kode::cmake::OutputLines output;
    output.append(u"the quick brown fox"_s, LineKind::Plain);
    output.append(u""_s, LineKind::Plain);
    output.append(u"supercalifragilisticexpialidocious"_s, LineKind::Plain);
    output.flush();
    output.copyRange(0, 4, 2, 3);
    QCOMPARE(QGuiApplication::clipboard()->text(), u"quick brown fox\n\nsup"_s);
    output.copyRange(2, 34, 2, 34);
    QCOMPARE(QGuiApplication::clipboard()->text(), u"quick brown fox\n\nsup"_s);
}

void TestCMake::readsKodesVendorMap()
{
    const QByteArray presets{R"({"version": 6, "configurePresets": [
        {"name": "base", "hidden": true, "binaryDir": "${sourceDir}/build/${presetName}",
         "vendor": {"rask-project.github.io/Kode/1.0": {
             "run": {"arguments": ["--verbose", "two words"], "environment": {"A": "1", "B": "base"}},
             "deploy": {"files": "install", "before": ["su -c 'systemctl stop app'", "true"],
                        "after": ["su -c 'chmod 4755 /opt/app/helper'", "true"]}}}},
        {"name": "device", "inherits": "base",
         "vendor": {"rask-project.github.io/Kode/1.0": {
             "run": {"environment": {"B": "${presetName}", "C": null}, "workingDirectory": "${sourceDir}/run"},
             "device": {"type": "ssh", "destination": "root@board", "port": 2222, "folder": "/opt/app"}}}},
        {"name": "plain", "inherits": "base"}
    ]})"};
    const QList<kode::cmake::ConfigurePreset> found{kode::cmake::configurePresets(presets, {}, u"/src"_s, u"Darwin"_s)};
    QCOMPARE(found.size(), 2);
    const kode::cmake::RunSettings device{kode::cmake::runSettingsFrom(found.at(0).kode)};
    QCOMPARE(device.arguments, u"--verbose 'two words'"_s);
    QCOMPARE(device.environment, (QStringList{u"A=1"_s, u"B=device"_s, u"C"_s}));
    QCOMPARE(device.workingDirectory, u"/src/run"_s);
    QVERIFY(device.installRules);
    QVERIFY(device.kill);
    QCOMPARE(device.before, u"su -c 'systemctl stop app'\ntrue"_s);
    QCOMPARE(device.after, u"su -c 'chmod 4755 /opt/app/helper'\ntrue"_s);
    const std::optional<kode::cmake::Device> board{kode::cmake::presetDevice(found.at(0).kode)};
    QVERIFY(board.has_value());
    QCOMPARE(board->destination, u"root@board"_s);
    QCOMPARE(board->port, 2222);
    QCOMPARE(board->folder, u"/opt/app"_s);
    QVERIFY(!kode::cmake::presetDevice(found.at(1).kode).has_value());
    QCOMPARE(kode::cmake::runSettingsFrom(found.at(1).kode).environment, (QStringList{u"A=1"_s, u"B=base"_s}));

    // Kept as the user's, and back.
    const kode::cmake::RunSettings again{kode::cmake::runSettingsFrom(kode::cmake::toVariant(device))};
    QVERIFY(again == device);
}

void TestCMake::readsBuildPresets()
{
    const QByteArray presets{R"({"version": 6,
        "configurePresets": [{"name": "debug", "binaryDir": "${sourceDir}/build"}],
        "buildPresets": [
            {"name": "base", "hidden": true, "configurePreset": "debug", "jobs": 8},
            {"name": "app", "displayName": "App only", "inherits": "base", "targets": ["app", "tests"]},
            {"name": "deploy", "inherits": "base", "targets": "deploy", "cleanFirst": true},
            {"name": "win", "inherits": "base",
             "condition": {"type": "equals", "lhs": "${hostSystemName}", "rhs": "Windows"}}
        ]})"};
    const QList<kode::cmake::BuildPreset> found{kode::cmake::buildPresets(presets, {}, u"/src"_s, u"Darwin"_s)};
    QCOMPARE(found.size(), 2);
    QCOMPARE(found.at(0).title, u"App only"_s);
    QCOMPARE(found.at(0).configurePreset, u"debug"_s);
    QCOMPARE(found.at(0).targets, (QStringList{u"app"_s, u"tests"_s}));
    QCOMPARE(found.at(0).jobs, 8);
    QCOMPARE(found.at(1).targets, QStringList{u"deploy"_s});
    QVERIFY(found.at(1).cleanFirst);
}

void TestCMake::readsDevices()
{
    const std::optional<kode::cmake::Device> board{kode::cmake::sshDevice(
        {{u"name"_s, u"Board"_s}, {u"destination"_s, u"root@board"_s}, {u"port"_s, 0}, {u"folder"_s, u"/opt"_s}}
    )};
    QVERIFY(board.has_value());
    QCOMPARE(board->id, u"ssh:Board"_s);
    QVERIFY(!kode::cmake::sshDevice({{u"name"_s, u"Empty"_s}}).has_value());
    QVERIFY(!kode::cmake::sshOptions(*board).contains(u"-p"_s));
}

void TestCMake::splitsArguments()
{
    QCOMPARE(
        kode::cmake::splitArguments(uR"(--name 'two words' "and \"quoted\"" a\ b  -x)"),
        (QStringList{u"--name"_s, u"two words"_s, u"and \"quoted\""_s, u"a b"_s, u"-x"_s})
    );
    QCOMPARE(kode::cmake::splitArguments(u"''"_s), QStringList{QString{}});
    QCOMPARE(kode::cmake::shellQuoted(u"it's"_s), uR"('it'\''s')"_s);
    QCOMPARE(
        kode::cmake::environmentCommands({u"QT_QPA_PLATFORM=offscreen"_s, u"GONE"_s, u"bad name=x"_s, u"V=a b"_s}),
        u"export QT_QPA_PLATFORM='offscreen'; unset GONE; export V='a b'; "_s
    );
}

void TestCMake::runsHereWithSettings()
{
    const QTemporaryDir temporary;
    const QString program{temporary.path() + u"/show"_s};
    QFile script{program};
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("#!/bin/sh\necho \"pwd=$(pwd)\"\necho \"platform=$QT_QPA_PLATFORM home=${HOME:-none}\"\n"
                 "for a in \"$@\"; do echo \"arg=$a\"; done\n");
    script.close();
    script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
    QDir{}.mkpath(temporary.path() + u"/work"_s);
    const kode::cmake::RunSettings settings{
        .arguments = u"one 'two words'"_s,
        .environment = {u"QT_QPA_PLATFORM=offscreen"_s, u"HOME"_s},
        .workingDirectory = {},
        .installRules = false,
        .kill = true,
    };
    QProcess process;
    process.start(
        u"sh"_s,
        kode::cmake::programShell() + kode::cmake::localRun(program, temporary.path() + u"/work"_s, settings)
    );
    QVERIFY(process.waitForFinished());
    const QString output{QString::fromUtf8(process.readAll())};
    QVERIFY2(output.contains(u"pwd="_s + temporary.path() + u"/work\n"_s), qPrintable(output));
    QVERIFY(output.contains(u"platform=offscreen home=none"_s));
    QVERIFY(output.contains(u"arg=one\narg=two words\n"_s));
}

// KODE_CMAKE_TEST_DEVICE=user@host: a Linux host as an SSH device (keys, no password).
void TestCMake::deploysToAnSshDevice()
{
    const QString destination{qEnvironmentVariable("KODE_CMAKE_TEST_DEVICE")};
    if (destination.isEmpty()) {
        QSKIP("No KODE_CMAKE_TEST_DEVICE.");
    }
    const QTemporaryDir temporary;
    const QString build{temporary.path()};
    const QString program{build + u"/kode-cmake-hello"_s};
    QFile script{program};
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("#!/bin/sh\necho \"on $(uname -s) in $(pwd) platform=$QT_QPA_PLATFORM\"\n"
                 "for a in \"$@\"; do echo \"arg=$a\"; done\n");
    script.close();
    script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
    const QString folder{u"/tmp/kode-cmake-test-device"_s};
    const kode::cmake::Device device{
        .id = u"ssh:test"_s,
        .name = u"test"_s,
        .destination = destination,
        .folder = folder,
        .serial = {},
        .platform = {},
        .port = 0,
        .kind = kode::cmake::DeviceKind::Ssh,
    };
    // Before copying: with a terminal, as su wants; each line in turn.
    const kode::cmake::Deployment deployment{
        .build = build,
        .program = program,
        .staging = {},
        .before = u"test -t 0 && echo \"before with a terminal\"\necho second-line"_s,
        .after = u"test -t 0 && echo \"after with a terminal\"\necho second-after"_s,
        .installRules = false,
        .kill = true,
    };
    const Run done{run(build, build, kode::cmake::sshDeploy(device, deployment))};
    QVERIFY2(done.exitCode == 0, qPrintable(done.output));
    QVERIFY(done.output.contains(u"Deployed to test"_s));
    QVERIFY2(done.output.contains(u"before with a terminal"_s), qPrintable(done.output));
    QVERIFY(done.output.contains(u"second-line"_s));
    // After the copy, with a terminal, before the deploy's end.
    QVERIFY2(done.output.contains(u"after with a terminal"_s), qPrintable(done.output));
    QVERIFY(done.output.contains(u"second-after"_s));
    QVERIFY(done.output.indexOf(u"second-after") < done.output.indexOf(u"Deployed to test"));
    const kode::cmake::RunSettings settings{
        .arguments = u"one 'two words'"_s,
        .environment = {u"QT_QPA_PLATFORM=offscreen"_s},
        .workingDirectory = {},
        .installRules = false,
        .kill = true,
    };
    QProcess process;
    process.start(
        u"sh"_s,
        kode::cmake::programShell() + kode::cmake::sshRun(device, folder + u"/kode-cmake-hello"_s, settings)
    );
    QVERIFY(process.waitForFinished(30000));
    const QString output{QString::fromUtf8(process.readAll()).remove(u'\r')};
    QVERIFY2(output.contains(u"on Linux in "_s + folder + u" platform=offscreen"_s), qPrintable(output));
    QVERIFY(output.contains(u"arg=one\narg=two words\n"_s));

    // What the install rules name, to their places (the prefix's, under /tmp here).
    const QString project{build + u"/project"_s};
    QDir{}.mkpath(project);
    QFile lists{project + u"/CMakeLists.txt"_s};
    QVERIFY(lists.open(QIODevice::WriteOnly));
    // A staging prefix, as a Yocto SDK's toolchain sets it: the device's prefix still wins.
    lists.write("cmake_minimum_required(VERSION 3.21)\nset(CMAKE_STAGING_PREFIX /tmp/kode-cmake-sysroot/usr)\n"
                "project(installs NONE)\n"
                "install(PROGRAMS ${CMAKE_CURRENT_LIST_DIR}/../kode-cmake-hello DESTINATION bin)\n");
    lists.close();
    const QString prefix{u"/tmp/kode-cmake-test-install"_s};
    const Run configured{
        run(project,
            project + u"/build"_s,
            {u"cmake"_s, u"-S"_s, project, u"-B"_s, project + u"/build"_s, u"-DCMAKE_INSTALL_PREFIX="_s + prefix})
    };
    QVERIFY2(configured.exitCode == 0, qPrintable(configured.output));
    const kode::cmake::Deployment installing{
        .build = project + u"/build"_s,
        .program = program,
        .staging = project + u"/build/.kode-deploy"_s,
        .installRules = true,
        .kill = true,
    };
    const Run installed{run(project, project + u"/build"_s, kode::cmake::sshDeploy(device, installing))};
    QVERIFY2(installed.exitCode == 0, qPrintable(installed.output));
    QProcess installedRun;
    installedRun.start(
        u"sh"_s,
        kode::cmake::programShell() + kode::cmake::sshRun(device, prefix + u"/bin/kode-cmake-hello"_s, settings)
    );
    QVERIFY(installedRun.waitForFinished(30000));
    const QString installedOutput{QString::fromUtf8(installedRun.readAll()).remove(u'\r')};
    QVERIFY2(installedOutput.contains(u"in "_s + prefix + u"/bin platform=offscreen"_s), qPrintable(installedOutput));
}

void TestCMake::readsTestLists()
{
    const QByteArray json{R"json({"kind": "ctestInfo", "version": {"major": 1, "minor": 0},
        "backtraceGraph": {"commands": ["add_test"], "files": ["/p/tests/CMakeLists.txt"],
            "nodes": [{"file": 0}, {"command": 0, "file": 0, "line": 7, "parent": 0}]},
        "tests": [
            {"name": "Math.Adds", "backtrace": 1, "command": ["/p/build/math"]},
            {"name": "NL/Param.Case/(true, false)", "command": ["/p/build/p"]},
            {"name": "greeting", "backtrace": 1,
             "properties": [{"name": "LABELS", "value": ["qt", "slow"]}, {"name": "WORKING_DIRECTORY", "value": "/p"}]},
            {"name": "plain"}
        ]})json"};
    const QList<kode::cmake::TestCase> tests{kode::cmake::testCases(json)};
    QCOMPARE(tests.size(), 4);
    QCOMPARE(tests.at(0).group, u"Math"_s);
    QCOMPARE(tests.at(0).file, u"/p/tests/CMakeLists.txt"_s);
    QCOMPARE(tests.at(0).line, 6);
    QCOMPARE(tests.at(1).group, u"NL/Param"_s);
    QCOMPARE(tests.at(1).line, -1);
    QCOMPARE(tests.at(2).labels, (QStringList{u"qt"_s, u"slow"_s}));
    QCOMPARE(tests.at(2).group, u"qt"_s);
    QVERIFY(tests.at(3).group.isEmpty());
    QVERIFY(kode::cmake::testCases("not json").isEmpty());

    const QList<kode::cmake::TestPreset> presets{kode::cmake::testPresets(
        readFile(QStringLiteral(PROJECTS_DIR) + u"/hello-tests/CMakePresets.json"_s),
        {},
        u"/p"_s,
        u"Darwin"_s
    )};
    QCOMPARE(presets.size(), 1);
    QCOMPARE(presets.at(0).name, u"dev"_s);
    QCOMPARE(presets.at(0).title, u"Development Tests"_s);
    QCOMPARE(presets.at(0).configurePreset, u"dev"_s);
}

void TestCMake::readsTestRuns()
{
    using kode::cmake::TestStatus;
    const auto progress{[](QStringView line) { return kode::cmake::testProgress(line); }};
    QCOMPARE(
        progress(u"1/4 Test #1: Math.Adds ........................   Passed    0.25 sec")->status,
        TestStatus::Passed
    );
    QCOMPARE(progress(u"1/4 Test #1: Math.Adds ........................   Passed    0.25 sec")->seconds, 0.25);
    const std::optional<kode::cmake::TestProgress> failed{
        progress(u"  2/40 Test #12: NL/P.C/(true, false) .....***Failed    0.00 sec")
    };
    QVERIFY(failed.has_value());
    QCOMPARE(failed->name, u"NL/P.C/(true, false)"_s);
    QCOMPARE(failed->status, TestStatus::Failed);
    QCOMPARE(progress(u"4/4 Test #4: skipped ...***Not Run (Disabled)   0.00 sec")->status, TestStatus::Skipped);
    QCOMPARE(progress(u"3/4 Test #3: slow .......***Timeout  10.01 sec")->status, TestStatus::Failed);
    QCOMPARE(progress(u"5/9 Test #5: t ....***Exception: SegFault  0.01 sec")->status, TestStatus::Failed);
    QVERIFY(!progress(u"    Start 1: Math.Adds").has_value());

    const QByteArray xml{R"xml(<?xml version="1.0" encoding="UTF-8"?>
<testsuite name="(empty)" tests="3">
  <testcase name="a" classname="a" time="0.5" status="run"><properties/><system-out>ok</system-out></testcase>
  <testcase name="b" classname="b" time="0.25" status="fail"><failure message="Failed"/><properties/>
    <system-out>x.cpp:3: Failure&#10;boom</system-out></testcase>
  <testcase name="c" classname="c" time="0" status="disabled"><properties/><system-out>Disabled</system-out></testcase>
</testsuite>)xml"};
    const QList<kode::cmake::TestResult> results{kode::cmake::junitResults(xml)};
    QCOMPARE(results.size(), 3);
    QCOMPARE(results.at(0).status, TestStatus::Passed);
    QCOMPARE(results.at(0).seconds, 0.5);
    QCOMPARE(results.at(1).status, TestStatus::Failed);
    QCOMPARE(results.at(1).message, u"Failed"_s);
    QCOMPARE(results.at(1).output, u"x.cpp:3: Failure\nboom"_s);
    QCOMPARE(results.at(2).status, TestStatus::Skipped);

    const QString exact{kode::cmake::exactPattern({u"Math.Adds"_s, u"NL/P.C/(true, false)"_s})};
    const QRegularExpression pattern{exact};
    QVERIFY(pattern.match(u"Math.Adds"_s).hasMatch());
    QVERIFY(pattern.match(u"NL/P.C/(true, false)"_s).hasMatch());
    QVERIFY(!pattern.match(u"Math.AddsMore"_s).hasMatch());
    QVERIFY(!pattern.match(u"MathXAdds"_s).hasMatch());
}

void TestCMake::readsTestFailures()
{
    OutputParser parser{u"/src"_s, u"/src/build"_s};
    const QStringList lines{
        u"2/4 Test #2: Math.Divides .....................***Failed    0.00 sec"_s,
        u"[ RUN      ] Math.Divides"_s,
        u"/src/math_test.cpp:12: Failure"_s,
        u"Expected equality of these values:"_s,
        u"  divide(4, 2)"_s,
        u"[  FAILED  ] Math.Divides (0 ms)"_s,
        u"FAIL!  : Greeting::says() Compared values are not the same"_s,
        u"   Loc: [/src/greeting.cpp(7)]"_s,
        u"tests/other_test.cpp:3: Failure"_s,
    };
    QList<Issue> issues;
    QList<LineKind> kinds;
    for (const QString &line : lines) {
        LineKind kind{LineKind::Plain};
        issues.append(parser.add(line, kind));
        kinds.append(kind);
    }
    if (std::optional<Issue> last{parser.finish()}; last.has_value()) {
        issues.append(*last);
    }
    QCOMPARE(kinds.at(0), LineKind::Error);
    QCOMPARE(kinds.at(2), LineKind::Error);
    QCOMPARE(kinds.at(5), LineKind::Error);
    QCOMPARE(issues.size(), 3);
    QCOMPARE(issues.at(0).file, u"/src/math_test.cpp"_s);
    QCOMPARE(issues.at(0).line, 11);
    QCOMPARE(issues.at(0).message, u"Failure: Expected equality of these values: divide(4, 2)"_s);
    QCOMPARE(issues.at(1).file, u"/src/greeting.cpp"_s);
    QCOMPARE(issues.at(1).line, 6);
    QCOMPARE(issues.at(1).message, u"Greeting::says() Compared values are not the same"_s);
    QCOMPARE(issues.at(2).file, u"/src/build/tests/other_test.cpp"_s);
}

void TestCMake::findsTheTestAtTheCursor()
{
    const QString source{u"#include <gtest/gtest.h>\n"
                         "\n"
                         "TEST(Math, Adds) {\n"
                         "    EXPECT_EQ(1 + 1, 2);\n"
                         "}\n"
                         "\n"
                         "TEST_P(Export, Writes)\n"
                         "{\n"
                         "}\n"
                         "TEST(Math, DISABLED_Overflows) {}\n"_s};
    QVERIFY(!kode::cmake::testPatternAt(source, 1).has_value());
    const std::optional<QString> adds{kode::cmake::testPatternAt(source, 3)};
    QVERIFY(adds.has_value());
    const QRegularExpression math{*adds};
    QVERIFY(math.match(u"Math.Adds"_s).hasMatch());
    QVERIFY(!math.match(u"Math.AddsMore"_s).hasMatch());
    QVERIFY(!math.match(u"OtherMath.Adds"_s).hasMatch());
    const QRegularExpression writes{*kode::cmake::testPatternAt(source, 6)};
    QVERIFY(writes.match(u"NL/Export.Writes/(true, false)"_s).hasMatch());
    QVERIFY(writes.match(u"Export.Writes/0"_s).hasMatch());
    QVERIFY(writes.match(u"Export/1.Writes"_s).hasMatch());
    QVERIFY(!writes.match(u"Math.Adds"_s).hasMatch());
    const QRegularExpression disabled{*kode::cmake::testPatternAt(source, 100)};
    QVERIFY(disabled.match(u"Math.Overflows"_s).hasMatch());
    QVERIFY(disabled.match(u"Math.DISABLED_Overflows"_s).hasMatch());
}

void TestCMake::keepsTestResults()
{
    using kode::cmake::TestStatus;
    kode::cmake::TestList list;
    const auto cases{[](const QStringList &names) {
        QList<kode::cmake::TestCase> found;
        for (const QString &name : names) {
            found.append(
                {.name = name,
                 .group = name.contains(u'.') ? name.section(u'.', 0, 0) : QString{},
                 .labels = {},
                 .file = {},
                 .line = -1}
            );
        }
        return found;
    }};
    using Role = kode::cmake::TestList::Role;
    list.setCases(cases({u"A.one"_s, u"B.three"_s, u"A.two"_s, u"plain"_s}));
    // Ungrouped first, then each group's title, collapsed.
    QCOMPARE(list.rowCount(), 3);
    QCOMPARE(list.nameAt(0), u"plain"_s);
    QVERIFY(list.data(list.index(1), Role::IsGroupRole).toBool());
    QCOMPARE(list.data(list.index(1), Role::NameRole).toString(), u"A"_s);
    QCOMPARE(list.data(list.index(1), Role::CountRole).toInt(), 2);
    QVERIFY(!list.data(list.index(1), Role::ExpandedRole).toBool());
    QCOMPARE(list.rowNamed(u"A.one"_s), -1);
    QSignalSpy inserted{&list, &QAbstractItemModel::rowsInserted};
    list.toggle(1);
    QCOMPARE(inserted.size(), 1);
    QCOMPARE(list.rowCount(), 5);
    QCOMPARE(list.data(list.index(2), Role::CaseRole).toString(), u"one"_s);
    QCOMPARE(list.rowNamed(u"A.two"_s), 3);
    list.toggle(1);
    QCOMPARE(list.rowCount(), 3);
    list.expandAll();
    QCOMPARE(list.rowCount(), 6);

    list.queue(kode::cmake::exactPattern({u"A.one"_s, u"A.two"_s}));
    QCOMPARE(list.queued(), 2);
    list.progress({.name = u"A.one"_s, .seconds = 0.1, .status = TestStatus::Passed});
    list.results(
        {{.name = u"A.one"_s, .message = {}, .output = u"fine"_s, .seconds = 0.1, .status = TestStatus::Passed},
         {.name = u"A.two"_s,
          .message = u"Failed"_s,
          .output = u"x.cpp:1: Failure"_s,
          .seconds = 0.2,
          .status = TestStatus::Failed}},
        {{u"A.two"_s, {.file = u"/x.cpp"_s, .line = 0}}}
    );
    list.finishRun();
    QCOMPARE(list.passed(), 1);
    QCOMPARE(list.failed(), 1);
    QCOMPARE(list.queued(), 0);
    QCOMPARE(list.failedNames(), QStringList{u"A.two"_s});
    const qint32 two{list.rowNamed(u"A.two"_s)};
    QCOMPARE(list.outputAt(two), u"Failed\n\nx.cpp:1: Failure"_s);
    QVERIFY(list.outputAt(list.rowNamed(u"A.one"_s)).isEmpty());
    QCOMPARE(list.failureAt(two).value(u"file"_s).toString(), u"/x.cpp"_s);
    QCOMPARE(list.data(list.index(1), Role::FailedCountRole).toInt(), 1);
    QCOMPARE(list.data(list.index(1), Role::StatusRole).toInt(), qint32(TestStatus::Failed));
    list.collapseAll();
    QCOMPARE(list.rowCount(), 3);

    // Listed again (after a build): the results of those still there kept.
    list.setCases(cases({u"A.two"_s, u"C.four"_s}));
    QCOMPARE(list.failed(), 1);
    QCOMPARE(list.passed(), 0);
    // Filtering: the groups with matches open.
    list.setFailedOnly(true);
    QCOMPARE(list.rowCount(), 2);
    QCOMPARE(list.nameAt(1), u"A.two"_s);
    list.setFailedOnly(false);
    list.setFilter(u"four"_s);
    QCOMPARE(list.rowCount(), 2);
    QCOMPARE(list.nameAt(1), u"C.four"_s);
}

void TestCMake::findsTestSources()
{
    const QByteArray listed{R"json({"backtraceGraph": {"commands": [], "files": ["/p/CMakeLists.txt"],
            "nodes": [{"file": 0}, {"command": 0, "file": 0, "line": 4, "parent": 0}]},
        "tests": [
            {"name": "Math.Adds", "command": ["/b/math_test", "--gtest_filter=Math.Adds", "--gtest_also_run_disabled_tests"]},
            {"name": "Math.Overflows", "command": ["/b/math_test", "--gtest_filter=Math.DISABLED_Overflows"]},
            {"name": "Small/Primes.AreFound/7", "command": ["/b/math_test", "--gtest_filter=Small/Primes.AreFound/3"]},
            {"name": "greeter_test", "backtrace": 1, "command": ["/b/greeter_test"]},
            {"name": "script", "backtrace": 1, "command": ["sh", "-c", "true"]}
        ]})json"};
    const QList<kode::cmake::TestCase> cases{kode::cmake::testCases(listed)};
    QCOMPARE(cases.at(0).program, u"/b/math_test"_s);
    QCOMPARE(cases.at(1).gtestCase, u"Math.DISABLED_Overflows"_s);
    QVERIFY(cases.at(3).gtestCase.isEmpty());

    const QByteArray places{R"json({"testsuites": [
        {"name": "Math", "testsuite": [{"name": "Adds", "file": "/p/math.cpp", "line": 5},
                                        {"name": "DISABLED_Overflows", "file": "/p/math.cpp", "line": 22}]},
        {"name": "Small/Primes", "testsuite": [{"name": "AreFound/3", "file": "/p/math.cpp", "line": 30}]}]})json"};
    kode::cmake::TestList list;
    list.setCases(cases);
    QCOMPARE(list.gtestPrograms(), QStringList{u"/b/math_test"_s});
    list.setGTestPlaces(kode::cmake::gtestPlaces(places));
    list.setSources({{u"/b/greeter_test"_s, u"/p/greeter_test.cpp"_s}});
    list.expandAll();
    const auto definition{[&list, &cases](qint32 index) {
        const QVariantMap place{list.definitionAt(list.rowNamed(cases.at(index).name))};
        return place.value(u"file"_s).toString() + u':' + QString::number(place.value(u"line"_s).toLongLong());
    }};
    QCOMPARE(definition(0), u"/p/math.cpp:4"_s);
    QCOMPARE(definition(1), u"/p/math.cpp:21"_s);
    QCOMPARE(definition(2), u"/p/math.cpp:29"_s);
    QCOMPARE(definition(3), u"/p/greeter_test.cpp:0"_s);
    QCOMPARE(definition(4), u"/p/CMakeLists.txt:3"_s);
    QCOMPARE(list.namesIn(u"Math"_s), (QStringList{u"Math.Adds"_s, u"Math.Overflows"_s}));
}

void TestCMake::runsRealTests()
{
    if (QStandardPaths::findExecutable(u"cmake"_s).isEmpty() || QStandardPaths::findExecutable(u"ctest"_s).isEmpty()) {
        QSKIP("No cmake or ctest.");
    }
    const QTemporaryDir temporary;
    const QString folder{copyProject(u"hello-tests"_s, temporary)};
    const QString build{folder + u"/build/dev"_s};
    const auto shell{[&folder](const QStringList &arguments) {
        QProcess process;
        process.setWorkingDirectory(folder);
        process.start(u"sh"_s, arguments);
        process.waitForFinished(60000);
        return process.readAllStandardOutput();
    }};
    shell(kode::cmake::taskShell() + QStringList{u"cmake"_s, u"--preset"_s, u"dev"_s});

    // As the plugin lists them: its stderr left out, the JSON alone.
    const QList<kode::cmake::TestCase> tests{kode::cmake::testCases(
        shell(kode::cmake::listShell() + QStringList{u"ctest"_s, u"--preset"_s, u"dev"_s, u"--show-only=json-v1"_s})
    )};
    QStringList names;
    std::ranges::for_each(tests, [&names](const kode::cmake::TestCase &test) { names.append(test.name); });
    QCOMPARE(names, (QStringList{u"Math.Adds"_s, u"Math.Divides"_s, u"greeting"_s, u"skipped"_s}));
    QVERIFY(tests.at(0).file.endsWith(u"/hello-tests/CMakeLists.txt"_s));
    QCOMPARE(tests.at(0).line, 7);
    QCOMPARE(tests.at(2).labels, QStringList{u"qt"_s});

    // As it runs them: the progress lines, then the JUnit file.
    const QString junit{build + u"/.kode-tests.xml"_s};
    const QStringList command{
        kode::cmake::testCommand().mid(1) +
        QStringList{u"--preset"_s, u"dev"_s, u"--output-on-failure"_s, u"--output-junit"_s, junit}
    };
    const QByteArray output{shell(command)};
    QList<kode::cmake::TestStatus> statuses;
    for (const QByteArray &line : output.split(QChar::LineFeed)) {
        if (const auto progress{kode::cmake::testProgress(QString::fromUtf8(line))}; progress.has_value()) {
            statuses.append(progress->status);
        }
    }
    using kode::cmake::TestStatus;
    QCOMPARE(statuses.size(), 4);
    QVERIFY(statuses.count(TestStatus::Failed) == 2);
    const QList<kode::cmake::TestResult> results{kode::cmake::junitResults(readFile(junit))};
    QCOMPARE(results.size(), 4);
    const auto byName{[&results](const QString &name) {
        return *std::ranges::find(results, name, &kode::cmake::TestResult::name);
    }};
    QCOMPARE(byName(u"Math.Adds"_s).status, TestStatus::Passed);
    QCOMPARE(byName(u"Math.Divides"_s).status, TestStatus::Failed);
    QVERIFY(byName(u"Math.Divides"_s).output.contains(u"math_test.cpp:12: Failure"_s));
    QCOMPARE(byName(u"greeting"_s).status, TestStatus::Failed);
    QCOMPARE(byName(u"skipped"_s).status, TestStatus::Skipped);
}

void TestCMake::configuresWithNinja()
{
    if (QStandardPaths::findExecutable(u"cmake"_s).isEmpty() || QStandardPaths::findExecutable(u"ninja"_s).isEmpty()) {
        QSKIP("No cmake or ninja.");
    }
    const QTemporaryDir temporary;
    const QString folder{copyProject(u"hello-tests"_s, temporary)};
    const QString build{folder + u"/out/plain"_s};
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start(
        u"sh"_s,
        kode::cmake::taskShell() + kode::cmake::withNinjaWhenFound({u"cmake"_s, u"-S"_s, folder, u"-B"_s, build})
    );
    QVERIFY(process.waitForFinished(60000));
    QCOMPARE(process.exitCode(), 0);
    QVERIFY(readFile(build + u"/CMakeCache.txt"_s).contains("CMAKE_GENERATOR:INTERNAL=Ninja\n"));
    QVERIFY(QFile::exists(build + u"/build.ninja"_s));
}

namespace
{

using namespace kode::sdk;

// A Host over this machine's files, for the plugin's own tests (no Kode):
// every callback runs at once, and nothing but the files is answered.
class FakeHost : public Host
{
public:
    void readFile(const QUrl &file, const QObject *, BytesRead done) override
    {
        QFile reader{file.toLocalFile()};
        if (!reader.open(QIODevice::ReadOnly)) {
            done(std::unexpected{u"not readable"_s});
            return;
        }
        done(reader.readAll());
    }
    void writeFile(const QUrl &file, const QByteArray &bytes, const QObject *, Written done) override
    {
        QFile writer{file.toLocalFile()};
        if (!writer.open(QIODevice::WriteOnly)) {
            done(std::unexpected{u"not writable"_s});
            return;
        }
        writer.write(bytes);
        done({});
    }
    void stat(const QUrl &url, const QObject *, Stated done) override { done(entryOf(url)); }
    void list(const QUrl &folder, const QObject *, Listed done) override
    {
        QDir dir{folder.toLocalFile()};
        if (!dir.exists()) {
            done(std::unexpected{u"no such folder"_s});
            return;
        }
        QList<kode::sdk::FileEntry> entries;
        std::ranges::for_each(dir.entryList(QDir::NoDotAndDotDot), [this, &dir, &entries](const QString &name) {
            entries.append(entryOf(QUrl::fromLocalFile(dir.filePath(name))));
        });
        done(entries);
    }
    void trash(const QUrl &, const QObject *, Written done) override { done(std::unexpected{u"not implemented"_s}); }
    void
    diffLines(const QString &, const QString &, const QObject *, std::function<void(QList<LineChange>)> done) override
    {
        done({});
    }
    void setBuildFolder(const QUrl &, const QUrl &) override {}
    void setToolCommand(const QUrl &folder, const QStringList &prefix) override { toolCommands.insert(folder, prefix); }
    [[nodiscard]] QUrl buildFolder(const QUrl &) const override { return {}; }
    // Records what it was asked to run; runs nothing.
    [[nodiscard]] std::unique_ptr<ProcessRun> startProcess(Process &process) override
    {
        started.append(QStringList{process.program()} + process.arguments());
        return nullptr;
    }
    [[nodiscard]] QUrl activeFolder() const override { return {}; }
    [[nodiscard]] QVariant setting(const QString &, const QString &) const override { return {}; }
    void setSetting(const QString &, const QString &, const QVariant &) override {}

    // The rest of the host: nothing for these tests to answer.
    [[nodiscard]] QList<quint64> documents() const override { return {}; }
    [[nodiscard]] quint64 activeDocument() const override { return 0; }
    [[nodiscard]] ViewRef *activeView() const override { return nullptr; }
    [[nodiscard]] DocumentState documentState(quint64) const override { return {}; }
    [[nodiscard]] qint64 length(quint64) const override { return 0; }
    [[nodiscard]] qint64 lineCount(quint64) const override { return 0; }
    [[nodiscard]] QString text(quint64, qint64, qint64) const override { return {}; }
    [[nodiscard]] QString line(quint64, qint64) const override { return {}; }
    [[nodiscard]] qint64 lineAt(quint64, qint64) const override { return 0; }
    [[nodiscard]] qint64 lineStart(quint64, qint64) const override { return 0; }
    bool applyEdits(quint64, const QList<Edit> &) override { return false; }
    bool save(quint64) override { return false; }
    void setMarks(quint64, const QList<LineMark> &, QObject *) override {}
    void setLabels(quint64, const QList<LineLabel> &, const QList<LabelRun> &, qint64, QObject *) override {}
    void setBands(quint64, const QList<LineBand> &) override {}
    void setActions(quint64, const QList<LineAction> &) override {}
    [[nodiscard]] bool labelColumn(quint64) const override { return false; }
    void setLabelColumn(quint64, bool) override {}
    void open(const QUrl &, qint32, qint32) override {}
    void compare(const QUrl &, const QString &, const QString &, const QStringList &) override {}
    void openText(const QUrl &, const QString &, const QString &) override {}
    void merge(const QUrl &, const QString &) override {}
    void openFolder(const QUrl &, bool) override {}
    void closeFolder(const QUrl &) override {}
    void followMove(const QUrl &, const QUrl &) override {}
    void watch(const QUrl &) override {}
    void unwatch(const QUrl &) override {}
    void decorateFiles(const QUrl &, const QList<FileDecoration> &) override {}
    void setProblems(const QString &, const QUrl &, const QList<Problem> &) override {}
    void clearProblems(const QString &) override {}
    [[nodiscard]] PluginInfo pluginFor(const QUrl &) const override { return {}; }
    [[nodiscard]] QObject *service(const QString &) const override { return nullptr; }
    void setBadge(const QString &, const QUrl &, const QString &) override {}
    void setContext(const QString &, const QString &) override {}
    void showPage(const QString &) override {}
    void registerCommand(Command &) override {}

    QList<QStringList> started;
    QHash<QUrl, QStringList> toolCommands;

private:
    [[nodiscard]] static kode::sdk::FileEntry entryOf(const QUrl &url)
    {
        const QFileInfo info{url.toLocalFile()};
        quint64 flags{info.exists() ? kode::sdk::FileEntry::Exists : 0};
        if (info.isDir()) {
            flags |= kode::sdk::FileEntry::Folder;
        }
        return kode::sdk::FileEntry{
            .name = info.fileName(),
            .size = info.isDir() ? -1 : info.size(),
            .flags = flags,
        };
    }
};

// A container that only names what it runs: its image, the project and the build, then the command.
class StandInEnvironment : public BuildEnvironment
{
public:
    [[nodiscard]] QString id() const override { return u"stand-in"_s; }
    [[nodiscard]] QStringList wrap(const EnvironmentRun &run, const QStringList &command) const override
    {
        const QString image{run.settings.value(u"image"_s).toString()};
        if (image.isEmpty()) {
            return {};
        }
        return QStringList{u"stand-in"_s, image, run.root, run.build, run.environment.value(u"SDK"_s).toString()} +
               command;
    }
};

void writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file{path};
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

} // namespace

void TestCMake::appliesTheSettingsThatArriveLate()
{
    FakeHost host;
    const QTemporaryDir temporary;
    const QString folder{copyProject(u"hello-qt-presets"_s, temporary)};
    const QUrl url{QUrl::fromLocalFile(folder)};
    kode::cmake::Projects projects;
    // The project is made before the settings load (as the plugin's service does).
    const kode::cmake::Project *const project{projects.at(url)};
    QVERIFY(project->available());
    QCOMPARE(project->configurations().size(), 2);
    QCOMPARE(project->currentTitle(), u"Debug (macOS)"_s);

    // The settings' map for the folder, arriving late: its kept configuration is chosen.
    QVariantMap kept{
        {u"build"_s, folder + u"/build/mac-release"_s},
        {u"preset"_s, QString{}},
        {u"target"_s, QString{}},
        {u"initial"_s, QVariantMap{}},
        {u"device"_s, QVariant{}}, // one the settings could not keep: left out
    };
    projects.setSaved({{url.adjusted(QUrl::StripTrailingSlash).toString(), kept}});
    QCOMPARE(project->currentTitle(), u"Release (macOS)"_s);
    QCOMPARE(project->device(), u"local"_s);

    // Another folder: its own project, its own kept choices; the first is left alone.
    const QString other{copyProject(u"hello-qt"_s, temporary)};
    const QUrl otherUrl{QUrl::fromLocalFile(other)};
    projects.setSaved({
        {url.adjusted(QUrl::StripTrailingSlash).toString(), kept},
        {otherUrl.adjusted(QUrl::StripTrailingSlash).toString(), QVariantMap{{u"target"_s, u"hello-cli"_s}}},
    });
    const kode::cmake::Project *const second{projects.at(otherUrl)};
    QCOMPARE(second->currentTitle(), u"build"_s);
    QCOMPARE(project->currentTitle(), u"Release (macOS)"_s);
    // The same folder again: the same project.
    QVERIFY(projects.at(url) == project);
}

void TestCMake::buildsInAContainer()
{
    FakeHost host;
    const QTemporaryDir temporary;
    const QString folder{temporary.path() + u"/boxed"_s};
    QVERIFY(QDir{}.mkpath(folder));
    writeFile(folder + u"/CMakeLists.txt"_s, "cmake_minimum_required(VERSION 3.21)\nproject(boxed)\n");
    writeFile(
        folder + u"/CMakePresets.json"_s,
        R"({"version": 3, "configurePresets": [{
            "name": "linux", "binaryDir": "${sourceDir}/build/linux", "environment": {"SDK": "/opt/sdk"},
            "vendor": {"rask-project.github.io/Kode/1.0": {"container": {"type": "stand-in", "image": "sdk:1"}}}
        }]})"
    );
    kode::cmake::Projects projects;
    kode::cmake::Project *const project{projects.at(QUrl::fromLocalFile(folder))};
    QCOMPARE(project->currentTitle(), u"linux"_s);
    const auto configures{[&host] {
        return std::ranges::count_if(host.started, [](const QStringList &command) {
            return command.contains(u"--preset"_s);
        });
    }};

    // No plugin gives its container: told, nothing runs.
    project->configure();
    QCOMPARE(configures(), 0);
    const kode::cmake::OutputLines *const output{project->output()};
    QTRY_VERIFY(output->text(0, output->rowCount() - 1).contains(u"no plugin gives"_s));
    QCOMPARE(configures(), 0);

    // Given: Configure runs through it, with the project, the build and the preset's environment.
    StandInEnvironment environment;
    BuildExtensions::instance().addEnvironment(&environment);
    project->configure();
    QTRY_COMPARE(configures(), 1);
    const QStringList &configure{host.started.last()};
    QCOMPARE(
        configure.first(5),
        (QStringList{u"stand-in"_s, u"sdk:1"_s, folder, folder + u"/build/linux"_s, u"/opt/sdk"_s})
    );
    QCOMPARE(configure.at(5), u"sh"_s);
    QVERIFY(configure.contains(u"cmake"_s));

    // Configured: Kode's tools for the folder run through it, with nothing after the prefix.
    QVERIFY(QDir{}.mkpath(folder + u"/build/linux"_s));
    writeFile(folder + u"/build/linux/CMakeCache.txt"_s, "\nCMAKE_HOME_DIRECTORY:INTERNAL=" + folder.toUtf8() + "\n");
    project->refresh();
    const QUrl url{QUrl::fromLocalFile(folder)};
    QTRY_COMPARE(
        host.toolCommands.value(url),
        (QStringList{u"stand-in"_s, u"sdk:1"_s, folder, folder + u"/build/linux"_s, u"/opt/sdk"_s})
    );
    // Its environment gone: here again.
    BuildExtensions::instance().removeEnvironment(&environment);
    QTRY_VERIFY(host.toolCommands.contains(url) && host.toolCommands.value(url).isEmpty());
}

void TestCMake::stagesWhereTheBuildWasMade()
{
    const kode::cmake::Device device{
        .id = u"ssh:test"_s,
        .name = u"test"_s,
        .destination = u"nobody@nowhere"_s,
        .folder = {},
        .serial = {},
        .platform = {},
        .port = 0,
        .kind = kode::cmake::DeviceKind::Ssh,
    };
    // The staging command given (a container's) runs with the prefix after it; the rest stays here.
    const QStringList deploy{kode::cmake::sshDeploy(
        device,
        {
            .build = u"/p/build"_s,
            .program = u"/p/build/app"_s,
            .staging = u"/p/build/.kode-deploy"_s,
            .stage = {u"in-container"_s, u"stage it"_s},
            .installRules = true,
        }
    )};
    QVERIFY2(deploy.at(2).contains(u"'in-container' 'stage it' \"$PREFIX\";"_s), qPrintable(deploy.at(2)));
    QVERIFY(deploy.at(2).contains(u"rm -rf '/p/build/.kode-deploy';"_s));

    if (QStandardPaths::findExecutable(u"cmake"_s).isEmpty()) {
        QSKIP("No cmake to install with.");
    }
    // The staging command itself: the install rules' files under DESTDIR, at the prefix given.
    const QTemporaryDir temporary;
    const QString project{temporary.path()};
    writeFile(
        project + u"/CMakeLists.txt"_s,
        "cmake_minimum_required(VERSION 3.21)\nproject(staged NONE)\ninstall(FILES a.txt DESTINATION share)\n"
    );
    writeFile(project + u"/a.txt"_s, "staged\n");
    QProcess configure;
    configure.start(u"cmake"_s, {u"-S"_s, project, u"-B"_s, project + u"/build"_s});
    QVERIFY(configure.waitForFinished(60000));
    QCOMPARE(configure.exitCode(), 0);
    const QStringList stage{kode::cmake::stagingCommand(project + u"/build"_s, project + u"/staging"_s)};
    QProcess staging;
    staging.start(stage.first(), stage.sliced(1) + QStringList{u"/opt/app"_s});
    QVERIFY(staging.waitForFinished(60000));
    QCOMPARE(staging.exitCode(), 0);
    QVERIFY(QFile::exists(project + u"/staging/opt/app/share/a.txt"_s));
}

void TestCMake::readsPresetsAgainWhenTheyChange()
{
    FakeHost host;
    const QTemporaryDir temporary;
    const QString folder{temporary.path() + u"/watched"_s};
    QVERIFY(QDir{}.mkpath(folder));
    writeFile(folder + u"/CMakeLists.txt"_s, "cmake_minimum_required(VERSION 3.21)\nproject(watched)\n");
    writeFile(folder + u"/CMakePresets.json"_s, R"({"version": 3, "configurePresets": [{"name": "one"}]})");
    kode::cmake::Projects projects;
    const kode::cmake::Project *const project{projects.at(QUrl::fromLocalFile(folder))};
    QCOMPARE(project->configurations().size(), 1);

    // A change that leaves the bytes as they were: nothing read again.
    const QSignalSpy refreshed{project, &kode::cmake::Project::configurationsChanged};
    emit host.fileChanged(QUrl::fromLocalFile(folder + u"/CMakePresets.json"_s));
    QTest::qWait(500);
    QCOMPARE(refreshed.count(), 0);

    // A user presets file created: its preset listed.
    writeFile(
        folder + u"/CMakeUserPresets.json"_s,
        R"({"version": 3, "configurePresets": [{"name": "two", "inherits": "one"}]})"
    );
    emit host.fileChanged(QUrl::fromLocalFile(folder));
    QTRY_COMPARE(project->configurations().size(), 2);
}

QTEST_MAIN(TestCMake)
#include "tst_cmake.moc"
