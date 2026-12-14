#include "Project.h"

#include "CodeModel.h"
#include "Commands.h"
#include "Projects.h"

#include <Kode/Sdk/Diagnostics.h>
#include <Kode/Sdk/Files.h>
#include <Kode/Sdk/Workspace.h>

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

sdk::PlatformDevice sdkDevice(const Device &device)
{
    return {.id = device.id, .name = device.name, .serial = device.serial};
}

// Folders under a project never its build: its own and the tools'.
bool skippedFolder(const QString &name)
{
    static const QSet<QString> skipped{
        u"src"_s,
        u"include"_s,
        u"tests"_s,
        u"test"_s,
        u"docs"_s,
        u"cmake"_s,
        u"external"_s,
        u"node_modules"_s,
    };
    return name.startsWith(u'.') || skipped.contains(name);
}

// A line of the program's output: a device's terminal ends it with \r.
// A line without its end (ssh -tt's "\r\n" too), as a terminal styles it.
StyledLine terminalLine(QStringView text, TerminalStyle &style)
{
    while (text.endsWith(u'\n') || text.endsWith(u'\r')) {
        text.chop(1);
    }
    return styled(text, style);
}

QString shown(const QStringList &arguments)
{
    QStringList quoted;
    std::ranges::for_each(arguments, [&quoted](const QString &argument) {
        quoted.append(argument.contains(u' ') ? u"'%1'"_s.arg(argument) : argument);
    });
    return u"$ "_s + quoted.join(u' ');
}

} // namespace

Project::Project(const QUrl &folder, const Projects &projects, QObject *parent)
    : BuildProject{parent}
    , m_projects{&projects}
    , m_folder{folder.adjusted(QUrl::StripTrailingSlash)}
{
    m_problemTimer.setSingleShot(true);
    m_problemTimer.setInterval(200);
    connect(&m_problemTimer, &QTimer::timeout, this, &Project::sendProblems);
    m_presetsTimer.setSingleShot(true);
    m_presetsTimer.setInterval(300);
    connect(&m_presetsTimer, &QTimer::timeout, this, &Project::presetsTouched);
    connect(&m_presetsWatch, &sdk::FileWatch::changed, &m_presetsTimer, qOverload<>(&QTimer::start));
    connect(&m_process, &sdk::Process::readyRead, this, &Project::readTask);
    connect(&m_testLister, &sdk::Process::finished, this, &Project::testsListed);
    connect(&m_gtestLister, &sdk::Process::finished, this, [this] {
        m_tests.setGTestPlaces(gtestPlaces(m_gtestLister.readAll()));
        listNextGTest();
    });
    connect(&m_process, &sdk::Process::finished, this, &Project::taskFinished);
    connect(&m_program, &sdk::Process::readyRead, this, [this] {
        while (m_program.canReadLine()) {
            programLine(QString::fromUtf8(m_program.readLine()));
        }
    });
    connect(&m_buildToolsProbe, &sdk::Process::finished, this, [this] {
        m_buildTools = buildToolsFrom(QString::fromUtf8(m_buildToolsProbe.readAll()));
        emit buildToolsChanged();
    });
    connect(&sdk::BuildExtensions::instance(), &sdk::BuildExtensions::devicesChanged, this, [this] {
        emit devicesChanged();
        emit deviceChanged();
    });
    // An extension's platform may claim the build: its targets read again.
    connect(&sdk::BuildExtensions::instance(), &sdk::BuildExtensions::changed, this, [this] {
        if (const Configuration *const configuration{chosen()}; configuration != nullptr && configuration->configured) {
            shareToolCommand();
            readTargets();
        }
    });
    connect(&projects, &Projects::devicesChanged, this, [this] {
        emit devicesChanged();
        emit deviceChanged();
    });
    connect(&projects, &Projects::savedChanged, this, &Project::applySaved);
    connect(&m_program, &sdk::Process::runningChanged, this, &Project::runningChanged);
    connect(&m_settings, &CacheSettings::initialEdited, this, [this] {
        if (const Configuration *const configuration{chosen()}; configuration != nullptr) {
            m_initial.insert(configuration->build, m_settings.initialEntries());
            emit selectionChanged(selection());
        }
    });
    connect(&m_program, &sdk::Process::finished, this, [this] {
        if (const QByteArray rest{m_program.readAll()}; !rest.isEmpty()) {
            std::ranges::for_each(
                QString::fromUtf8(rest).split(u'\n', Qt::SkipEmptyParts),
                [this](const QString &line) { programLine(line); }
            );
        }
        const QString name{m_runName};
        m_output.append(
            m_program.error().isEmpty() ? tr("%1 exited with code %2").arg(name).arg(m_program.exitCode())
                                        : tr("%1: %2").arg(name, m_program.error()),
            m_program.exitCode() == 0 ? LineKind::Note : LineKind::Error
        );
    });
    applySaved();
    refresh();
}

Project::~Project()
{
    clearProblems();
}

QString Project::root() const
{
    return m_folder.path(QUrl::FullyDecoded);
}

QUrl Project::urlOf(const QString &path) const
{
    QUrl url{m_folder};
    url.setPath(path, QUrl::DecodedMode);
    return url;
}

const Project::Configuration *Project::chosen() const
{
    return m_current >= 0 && m_current < m_configurations.size() ? &m_configurations.at(m_current) : nullptr;
}

QVariantList Project::configurations() const
{
    QVariantList list;
    std::ranges::for_each(m_configurations, [this, &list](const Configuration &configuration) {
        list.append(QVariantMap{
            {u"title"_s, configuration.title},
            {u"folder"_s, urlOf(configuration.build)},
            {u"preset"_s, configuration.preset},
            {u"configured"_s, configuration.configured},
        });
    });
    return list;
}

QString Project::currentTitle() const
{
    const Configuration *const configuration{chosen()};
    return configuration != nullptr ? configuration->title : QString{};
}

QUrl Project::currentFolder() const
{
    const Configuration *const configuration{chosen()};
    return configuration != nullptr ? urlOf(configuration->build) : QUrl{};
}

bool Project::currentConfigured() const
{
    const Configuration *const configuration{chosen()};
    return configuration != nullptr && configuration->configured;
}

QStringList Project::targets() const
{
    QStringList names;
    std::ranges::for_each(m_executables, [&names](const Executable &executable) { names.append(executable.name); });
    return names;
}

QVariantMap Project::selection() const
{
    const Configuration *const configuration{chosen()};
    QVariantMap initial;
    for (auto build{m_initial.cbegin()}; build != m_initial.cend(); ++build) {
        QVariantList entries;
        std::ranges::for_each(build.value(), [&entries](const CacheEdit &entry) {
            entries.append(QVariantMap{{u"name"_s, entry.name}, {u"type"_s, entry.type}, {u"value"_s, entry.value}});
        });
        initial.insert(build.key(), entries);
    }
    return {
        {u"build"_s, configuration != nullptr ? configuration->build : QString{}},
        {u"preset"_s, configuration != nullptr ? configuration->preset : QString{}},
        {u"target"_s, m_target},
        {u"initial"_s, initial},
        // Empty maps, never invalid QVariants: the settings could not keep those.
        {u"run"_s, m_choices.value(u"run"_s).toMap()},
        {u"device"_s, m_choices.value(u"device"_s).toMap()},
        {u"buildPreset"_s, m_choices.value(u"buildPreset"_s).toMap()},
        {u"buildTarget"_s, m_choices.value(u"buildTarget"_s).toMap()},
    };
}

void Project::applySaved()
{
    if (!m_task.isEmpty()) {
        return;
    }
    const QVariantMap kept{m_projects->saved(m_folder)};
    if (kept == m_appliedSaved) {
        return;
    }
    m_appliedSaved = kept;
    for (const QString &kind : {u"run"_s, u"device"_s, u"buildPreset"_s, u"buildTarget"_s}) {
        const QVariant value{kept.value(kind)};
        if (value.isValid()) {
            m_choices.insert(kind, value);
        }
    }
    const QVariantMap initial{kept.value(u"initial"_s).toMap()};
    m_initial.clear();
    for (auto build{initial.cbegin()}; build != initial.cend(); ++build) {
        QList<CacheEdit> entries;
        std::ranges::for_each(build.value().toList(), [&entries](const QVariant &item) {
            const QVariantMap entry{item.toMap()};
            if (entry.isEmpty()) {
                return;
            }
            entries.append(CacheEdit{
                .name = entry.value(u"name"_s).toString(),
                .type = entry.value(u"type"_s).toString(),
                .value = entry.value(u"value"_s).toString(),
                .unset = false,
            });
        });
        m_initial.insert(build.key(), entries);
    }
    // A preset a New … Configuration added is chosen once the presets are read again.
    if (m_addedPreset.isEmpty()) {
        selectKept(false);
    }
}

QList<CacheEdit> Project::initialFor(const Configuration &configuration) const
{
    if (const auto kept{m_initial.constFind(configuration.build)}; kept != m_initial.cend()) {
        return *kept;
    }
    if (!configuration.preset.isEmpty()) {
        return {};
    }
    return {CacheEdit{.name = u"CMAKE_BUILD_TYPE"_s, .type = u"STRING"_s, .value = u"Debug"_s, .unset = false}};
}

void Project::setCurrent(qint32 current)
{
    if (current == m_current || current < 0 || current >= m_configurations.size() || !m_task.isEmpty()) {
        return;
    }
    choose(current);
    emit selectionChanged(selection());
}

void Project::setTarget(const QString &target)
{
    if (target == m_target) {
        return;
    }
    m_target = target;
    emit targetChanged();
    emit runSettingsChanged();
    emit selectionChanged(selection());
}

void Project::refresh()
{
    const quint64 generation{++m_generation};
    const QString folder{root()};
    m_presetsWatch.setUrls(
        {urlOf(folder), urlOf(folder + u"/CMakePresets.json"_s), urlOf(folder + u"/CMakeUserPresets.json"_s)}
    );
    sdk::Files::stat(urlOf(folder + u"/CMakeLists.txt"_s), this, [this, generation, folder](const auto &entry) {
        if (generation != m_generation) {
            return;
        }
        m_available = entry.has_value() && entry->exists();
        sdk::Files::read(urlOf(folder + u"/CMakePresets.json"_s), this, [this, generation, folder](auto presets) {
            if (generation != m_generation) {
                return;
            }
            sdk::Files::read(
                urlOf(folder + u"/CMakeUserPresets.json"_s),
                this,
                [this, generation, presets = presets.value_or(QByteArray{})](auto user) {
                    if (generation == m_generation) {
                        presetsRead(generation, presets, user.value_or(QByteArray{}));
                    }
                }
            );
        });
    });
}

void Project::presetsTouched()
{
    const QString folder{root()};
    const quint64 generation{m_generation};
    sdk::Files::read(urlOf(folder + u"/CMakePresets.json"_s), this, [this, generation, folder](auto presets) {
        sdk::Files::read(
            urlOf(folder + u"/CMakeUserPresets.json"_s),
            this,
            [this, generation, presets = presets.value_or(QByteArray{})](auto user) {
                if (generation == m_generation &&
                    (presets != m_presetsText || user.value_or(QByteArray{}) != m_userPresetsText)) {
                    refresh();
                }
            }
        );
    });
}

void Project::askHostSystem(quint64 generation, const QByteArray &presets, const QByteArray &userPresets)
{
    connect(
        &m_probe,
        &sdk::Process::finished,
        this,
        [this, generation, presets, userPresets] {
            if (m_hostSystem.isEmpty()) {
                const QString name{QString::fromUtf8(m_probe.readAll()).trimmed()};
                m_hostSystem = name.isEmpty() || name.contains(u' ') ? u"Linux"_s : name;
            }
            if (generation == m_generation) {
                presetsRead(generation, presets, userPresets);
            }
        },
        Qt::SingleShotConnection
    );
    if (m_probe.isRunning()) {
        return;
    }
    m_probe.setFolder(m_folder);
    m_probe.setProgram(u"uname"_s);
    m_probe.setArguments({u"-s"_s});
    m_probe.start();
}

void Project::presetsRead(quint64 generation, const QByteArray &presets, const QByteArray &userPresets)
{
    if (m_folder.scheme() == u"ssh"_s && m_hostSystem.isEmpty()) {
        askHostSystem(generation, presets, userPresets);
        return;
    }
    const QString folder{root()};
    const QString host{m_hostSystem.isEmpty() ? u"Darwin"_s : m_hostSystem};
    m_presetsText = presets;
    m_userPresetsText = userPresets;
    m_presets = configurePresets(presets, userPresets, folder, host);
    m_buildPresets = kode::cmake::buildPresets(presets, userPresets, folder, host);
    m_testPresets = kode::cmake::testPresets(presets, userPresets, folder, host);
    // The build folders: the root's and build/'s folders.
    sdk::Files::list(urlOf(folder), this, [this, generation, folder](const auto &top) {
        if (generation != m_generation) {
            return;
        }
        sdk::Files::list(urlOf(folder + u"/build"_s), this, [this, generation, folder, top](const auto &below) {
            if (generation != m_generation) {
                return;
            }
            QStringList candidates;
            std::ranges::for_each(m_presets, [&candidates](const ConfigurePreset &preset) {
                candidates.append(preset.binaryDir);
            });
            for (const auto &[entries, parent] : {std::pair{&top, folder}, std::pair{&below, folder + u"/build"_s}}) {
                std::ranges::for_each(entries->value_or(QList<sdk::FileEntry>{}), [&](const sdk::FileEntry &entry) {
                    if (entry.folder() && !skippedFolder(entry.name)) {
                        candidates.append(parent + u'/' + entry.name);
                    }
                });
            }
            candidates.append(folder + u"/build"_s);
            candidates.removeAll(QString{});
            candidates.removeDuplicates();
            listed(generation, candidates);
        });
    });
}

namespace
{

// A cache that names no source folder is taken as this project's.
bool sameFolder(const QString &source, const QString &root)
{
    if (source.isEmpty() || QDir::cleanPath(source) == QDir::cleanPath(root)) {
        return true;
    }
    const QString canonical{QFileInfo{source}.canonicalFilePath()};
    return !canonical.isEmpty() && canonical == QFileInfo{root}.canonicalFilePath();
}

} // namespace

void Project::listed(quint64 generation, const QStringList &candidates)
{
    m_candidates = candidates;
    m_cached.clear();
    m_left = candidates.size();
    if (m_left == 0) {
        scanned(generation);
        return;
    }
    for (const QString &candidate : candidates) {
        sdk::Files::read(urlOf(candidate + u"/CMakeCache.txt"_s), this, [this, generation, candidate](auto cache) {
            if (generation != m_generation) {
                return;
            }
            // Not another project's build (a folder copied from it).
            if (cache.has_value() && sameFolder(cacheSourceFolder(*cache), root())) {
                m_cached.insert(candidate);
            }
            if (--m_left == 0) {
                scanned(generation);
            }
        });
    }
}

void Project::scanned(quint64 generation)
{
    if (generation != m_generation) {
        return;
    }
    const QString folder{root()};
    QList<Configuration> found;
    QSet<QString> taken;
    for (const ConfigurePreset &preset : std::as_const(m_presets)) {
        const QString build{preset.binaryDir.isEmpty() ? folder + u"/build/"_s + preset.name : preset.binaryDir};
        taken.insert(build);
        found.append(Configuration{
            .title = preset.title,
            .preset = preset.name,
            .build = build,
            .configured = m_cached.contains(build),
            .kode = preset.kode,
            .environment = preset.environment,
            .presetWithoutFolder = preset.binaryDir.isEmpty(),
        });
    }
    std::ranges::for_each(m_candidates, [&](const QString &candidate) {
        const bool cached{m_cached.contains(candidate)};
        if (cached && !taken.contains(candidate)) {
            const QString relative{QDir{folder}.relativeFilePath(candidate)};
            found.append(Configuration{
                .title = relative.startsWith(u"../"_s) ? candidate : relative,
                .preset = {},
                .build = candidate,
                .configured = cached,
                .kode = {},
                .environment = {},
                .presetWithoutFolder = false,
            });
        }
    });
    if (found.isEmpty()) {
        found.append(Configuration{
            .title = u"build"_s,
            .preset = {},
            .build = folder + u"/build"_s,
            .configured = false,
            .kode = {},
            .environment = {},
            .presetWithoutFolder = false,
        });
    }
    m_configurations = std::move(found);
    emit configurationsChanged();
    // A refresh chooses again even when the same one stands: its targets are read again.
    selectKept(true);
}

void Project::selectKept(bool again)
{
    if (m_configurations.isEmpty()) {
        return;
    }
    // The one chosen before, else the first configured.
    const QVariantMap saved{m_projects->saved(m_folder)};
    const QString savedPreset{
        m_addedPreset.isEmpty() ? saved.value(u"preset"_s).toString() : std::exchange(m_addedPreset, {})
    };
    auto index{
        savedPreset.isEmpty() ? std::ranges::find(
                                    std::as_const(m_configurations),
                                    saved.value(u"build"_s).toString(),
                                    &Configuration::build
                                )
                              : std::ranges::find(std::as_const(m_configurations), savedPreset, &Configuration::preset)
    };
    if (index == m_configurations.cend()) {
        index = std::ranges::find(std::as_const(m_configurations), true, &Configuration::configured);
    }
    const qint32 kept{index != m_configurations.cend() ? static_cast<qint32>(index - m_configurations.cbegin()) : 0};
    // The one already chosen: nothing re-chosen (applySaved()'s, with its re-readings).
    if (!again && kept == m_current) {
        return;
    }
    m_current = -1;
    choose(kept);
}

void Project::choose(qint32 index)
{
    m_current = index;
    emit currentChanged();
    emit buildChoiceChanged();
    emit devicesChanged();
    emit deviceChanged();
    emit runSettingsChanged();
    setTargetNames({});
    setExecutables({});
    m_tests.clear();
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr) {
        return;
    }
    if (!configuration->configured) {
        m_settings.setInitial(initialFor(*configuration));
        return;
    }
    m_settings.clearCache();
    shareToolCommand();
    if (sdk::Workspace *const workspace{sdk::Workspace::shared()}; workspace != nullptr) {
        workspace->setBuildFolder(m_folder, urlOf(configuration->build));
    }
    readTargets();
    listTests();
}

void Project::shareToolCommand()
{
    if (sdk::Workspace *const workspace{sdk::Workspace::shared()}; workspace != nullptr) {
        workspace->setToolCommand(m_folder, inEnvironment({}, false).value_or(QStringList{}));
    }
}

void Project::readTargets()
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr) {
        return;
    }
    const quint64 generation{++m_targetGeneration};
    const QString reply{configuration->build + u'/' + replyFolder.toString()};
    sdk::Files::list(urlOf(reply), this, [this, generation, reply](const auto &entries) {
        if (generation != m_targetGeneration) {
            return;
        }
        QStringList names;
        std::ranges::for_each(entries.value_or(QList<sdk::FileEntry>{}), [&names](const sdk::FileEntry &entry) {
            names.append(entry.name);
        });
        const QString index{newestIndex(names)};
        if (index.isEmpty()) {
            configureForReply();
            return;
        }
        sdk::Files::read(urlOf(reply + u'/' + index), this, [this, generation, reply](const auto &bytes) {
            if (generation == m_targetGeneration && bytes.has_value()) {
                readCache(generation, reply, *bytes);
            }
            const QString codemodel{bytes.has_value() ? codemodelFile(*bytes) : QString{}};
            if (generation != m_targetGeneration || codemodel.isEmpty()) {
                return;
            }
            sdk::Files::read(urlOf(reply + u'/' + codemodel), this, [this, generation, reply](const auto &model) {
                if (generation == m_targetGeneration && model.has_value()) {
                    codemodelRead(generation, reply, *model);
                }
            });
        });
    });
}

void Project::configureForReply()
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || !m_task.isEmpty() || m_askedReply.contains(configuration->build)) {
        return;
    }
    m_askedReply.insert(configuration->build);
    m_output.append(
        tr("%1 was configured outside Kode: configuring it again to read its targets.").arg(configuration->build),
        LineKind::Note
    );
    emit started();
    configure();
}

void Project::readCache(quint64 generation, const QString &reply, const QByteArray &index)
{
    const QString cache{cacheFile(index)};
    if (cache.isEmpty()) {
        return;
    }
    sdk::Files::read(urlOf(reply + u'/' + cache), this, [this, generation](const auto &bytes) {
        if (generation == m_targetGeneration && bytes.has_value()) {
            m_settings.setCache(cacheEntries(*bytes));
        }
    });
}

void Project::codemodelRead(quint64 generation, const QString &reply, const QByteArray &codemodel)
{
    const QList<TargetFile> files{targetFiles(codemodel)};
    m_reading.clear();
    m_readingNames.clear();
    std::ranges::for_each(files, [this](const TargetFile &file) { m_readingNames.append(file.name); });
    m_left = files.size();
    if (files.isEmpty()) {
        targetsRead(generation);
        return;
    }
    const QString build{chosen()->build};
    for (const TargetFile &file : files) {
        sdk::Files::read(urlOf(reply + u'/' + file.file), this, [this, generation, build](const auto &bytes) {
            if (generation != m_targetGeneration) {
                return;
            }
            if (const std::optional<Target> found{
                    bytes.has_value() ? kode::cmake::target(*bytes, build, root()) : std::nullopt
                };
                found.has_value() && !found->program.isEmpty()) {
                m_reading.append(Executable{
                    .name = found->name,
                    .program = found->program,
                    .installed = found->installed,
                    .source = found->source,
                });
            }
            if (--m_left == 0) {
                targetsRead(generation);
            }
        });
    }
}

void Project::targetsRead(quint64 generation)
{
    if (generation != m_targetGeneration) {
        return;
    }
    QList<Executable> executables{std::exchange(m_reading, {})};
    const QStringList names{std::exchange(m_readingNames, {})};
    // A platform's build (an extension's: Qt for Android): its apps run without a program here.
    sdk::Platform *claimed{nullptr};
    for (sdk::Platform *const platform : sdk::BuildExtensions::instance().platforms()) {
        const QStringList apps{platform->apps(names)};
        if (apps.isEmpty()) {
            continue;
        }
        claimed = platform;
        std::ranges::for_each(apps, [&executables](const QString &app) {
            if (!std::ranges::contains(executables, app, &Executable::name)) {
                executables.append(Executable{.name = app, .program = {}, .installed = {}, .source = {}});
            }
        });
        break;
    }
    std::ranges::sort(executables, {}, &Executable::name);
    QHash<QString, QString> sources;
    std::ranges::for_each(executables, [&sources](const Executable &executable) {
        sources.insert(executable.program, executable.source);
    });
    m_tests.setSources(std::move(sources));
    if (claimed != m_platform) {
        m_platform = claimed;
        emit devicesChanged();
        emit deviceChanged();
    }
    setTargetNames(names);
    setExecutables(std::move(executables));
    findDevices();
}

void Project::setExecutables(QList<Executable> executables)
{
    m_executables = std::move(executables);
    emit targetsChanged();
    const QString saved{m_projects->saved(m_folder).value(u"target"_s).toString()};
    const QStringList names{targets()};
    // The project's own name first: CMake's first target is often a helper.
    const QString target{
        names.contains(saved)                          ? saved
        : names.contains(QFileInfo{root()}.fileName()) ? QFileInfo{root()}.fileName()
                                                       : names.value(0)
    };
    if (target != m_target) {
        m_target = target;
        emit targetChanged();
    }
}

void Project::configure()
{
    configureThen({});
}

void Project::build()
{
    buildThen({});
}

void Project::run()
{
    if (!m_task.isEmpty()) {
        return;
    }
    const auto deployAndRun{[this](bool built) {
        if (!built) {
            return;
        }
        deployThen([this](bool deployed) {
            if (deployed) {
                startProgram();
            }
        });
    }};
    if (!m_projects->buildBeforeRun()) {
        deployAndRun(true);
        return;
    }
    buildThen(deployAndRun);
}

void Project::deploy()
{
    if (!m_task.isEmpty()) {
        return;
    }
    buildThen([this](bool built) {
        if (built) {
            deployThen({});
        }
    });
}

void Project::deployThen(std::function<void(bool)> then)
{
    const Device device{chosenDevice()};
    if (device.kind == DeviceKind::Local) {
        if (then) {
            then(true);
        }
        return;
    }
    const Executable *const target{executable()};
    const Configuration *const configuration{chosen()};
    const sdk::Platform *const platform{platformOf(device)};
    if (target == nullptr || configuration == nullptr || (platform == nullptr && target->program.isEmpty())) {
        m_output.append(tr("No target to deploy: configure to list the executables."), LineKind::Error);
        emit started();
        return;
    }
    if (platform != nullptr) {
        startTask(u"deploy"_s, platform->deploy(sdkDevice(device), platformRun(target->name)), std::move(then));
        return;
    }
    const RunSettings settings{runSettings()};
    const QString staging{configuration->build + u"/.kode-deploy"_s};
    // Staged where the build was made (its container: the install rules may copy the SDK's files);
    // copied to the device from here.
    const std::optional<QStringList> stage{
        settings.installRules ? inEnvironment(stagingCommand(configuration->build, staging), true) : QStringList{}
    };
    if (!stage.has_value()) {
        return;
    }
    startTask(
        u"deploy"_s,
        sshDeploy(
            device,
            Deployment{
                .build = configuration->build,
                .program = target->program,
                .staging = staging,
                .before = settings.before,
                .after = settings.after,
                .stage = *stage,
                .installRules = settings.installRules,
                .kill = settings.kill,
            }
        ),
        std::move(then)
    );
}

void Project::findDevices()
{
    if (m_platform != nullptr) {
        m_platform->findDevices(m_folder);
    }
}

QString Project::platform() const
{
    return m_platform != nullptr ? m_platform->id() : QString{};
}

sdk::Platform *Project::platformOf(const Device &device) const
{
    if (device.kind != DeviceKind::Platform) {
        return nullptr;
    }
    const QList<sdk::Platform *> platforms{sdk::BuildExtensions::instance().platforms()};
    const auto found{std::ranges::find_if(platforms, [&device](const sdk::Platform *platform) {
        return platform->id() == device.platform;
    })};
    return found != platforms.cend() ? *found : nullptr;
}

sdk::PlatformRun Project::platformRun(const QString &target) const
{
    const Configuration *const configuration{chosen()};
    const RunSettings settings{runSettings()};
    return {
        .build = configuration != nullptr ? configuration->build : QString{},
        .buildPreset = buildPreset(),
        .target = target,
        .arguments = settings.arguments,
        .environment = settings.environment,
    };
}

QVariantMap Project::buildFolder(const QString &typed)
{
    const std::optional<BuildFolder> folder{buildFolderFor(typed)};
    if (!folder.has_value()) {
        return {};
    }
    return {{u"binaryDir"_s, folder->binaryDir}, {u"shown"_s, folder->shown}};
}

void Project::addConfiguration(const QString &name, const QVariantMap &preset)
{
    addUserPreset([base = presetName(name),
                   configure = QJsonObject::fromVariantMap(preset)](const QByteArray &presets, const QByteArray &user) {
        return withUserPreset(presets, user, base, configure);
    });
}

void Project::findBuildTools()
{
    if (m_buildToolsProbe.isRunning()) {
        return;
    }
    const QStringList command{buildToolsCommand()};
    m_buildToolsProbe.setFolder(m_folder);
    m_buildToolsProbe.setEnvironment(processEnvironment());
    m_buildToolsProbe.setProgram(u"sh"_s);
    m_buildToolsProbe.setArguments(command);
    m_buildToolsProbe.start();
    m_buildTools.insert(u"searching"_s, true);
    emit buildToolsChanged();
}

QVariantMap Project::processEnvironment(const QJsonObject &preset) const
{
    QVariantMap environment{preset.toVariantMap()};
    if (const QStringList folders{m_projects->searchFolders()}; !folders.isEmpty()) {
        environment.insert(searchPathVariable.toString(), folders.join(u':'));
    }
    return environment;
}

std::optional<Project::BuildFolder> Project::buildFolderFor(const QString &typed)
{
    QString build{typed.trimmed()};
    if (build.isEmpty()) {
        return std::nullopt;
    }
    if (build == u"~"_s || build.startsWith(u"~/"_s)) {
        build = (m_folder.isLocalFile() ? QDir::homePath() : QString{}) + build.sliced(1);
    }
    const QString folder{QDir::cleanPath(root())};
    build = QDir::cleanPath(build.startsWith(u'/') ? build : folder + u'/' + build);
    if (build == folder) {
        m_output.append(tr("The build folder must not be the project's folder."), LineKind::Error);
        emit started();
        return std::nullopt;
    }
    const QString relative{QDir{folder}.relativeFilePath(build)};
    if (relative.startsWith(u"../"_s)) {
        return BuildFolder{.binaryDir = build, .shown = build};
    }
    return BuildFolder{.binaryDir = u"${sourceDir}/"_s + relative, .shown = relative};
}

void Project::addBuildConfiguration(const QVariantMap &choice)
{
    const std::optional<BuildFolder> folder{buildFolderFor(choice.value(u"folder"_s).toString())};
    if (!folder.has_value()) {
        return;
    }
    const QString buildType{choice.value(u"buildType"_s).toString()};
    const auto list{[&choice](const QString &key) {
        QStringList items{choice.value(key).toStringList()};
        items.removeAll(QString{});
        return items;
    }};
    const BuildFolderChoice preset{
        .binaryDir = folder->binaryDir,
        .displayName = buildType.isEmpty() ? folder->shown : u"%1 (%2)"_s.arg(folder->shown, buildType),
        .buildType = buildType,
        .generator = choice.value(u"generator"_s).toString(),
        .cCompiler = choice.value(u"cCompiler"_s).toString(),
        .cxxCompiler = choice.value(u"cxxCompiler"_s).toString(),
        .toolchainFile = choice.value(u"toolchainFile"_s).toString().trimmed(),
        .prefixPaths = list(u"prefixPaths"_s),
        .searchFolders = list(u"searchFolders"_s),
        .cacheVariables = list(u"cacheVariables"_s),
    };
    addUserPreset([preset, base = presetName(folder->shown)](const QByteArray &presets, const QByteArray &user) {
        return withUserPreset(presets, user, base, buildFolderPreset(preset));
    });
}

void Project::addUserPreset(
    const std::function<std::expected<AddedPreset, QString>(const QByteArray &, const QByteArray &)> &add
)
{
    const QString folder{root()};
    const QUrl userFile{urlOf(folder + u"/CMakeUserPresets.json"_s)};
    const auto failed{[this](const QString &error) {
        m_output.append(tr("CMakeUserPresets.json: %1").arg(error), LineKind::Error);
        emit started();
    }};
    const auto write{[=, this](const QByteArray &presets, const QByteArray &user) {
        const auto added{add(presets, user)};
        if (!added.has_value()) {
            failed(added.error());
            return;
        }
        sdk::Files::write(userFile, added->userPresets, this, [=, this, name = added->name](auto written) {
            if (!written.has_value()) {
                failed(written.error());
                return;
            }
            m_output.append(
                tr("%1 added to CMakeUserPresets.json: Configure (⇧⌘C) makes its build folder.").arg(name),
                LineKind::Note
            );
            emit started();
            m_addedPreset = name;
            refresh();
        });
    }};
    sdk::Files::read(urlOf(folder + u"/CMakePresets.json"_s), this, [=, this](auto presets) {
        sdk::Files::stat(userFile, this, [=, this](const auto &entry) {
            if (!entry.has_value()) {
                failed(entry.error());
                return;
            }
            if (!entry->exists()) {
                write(presets.value_or(QByteArray{}), {});
                return;
            }
            // Read whole before it is written over: a failed read writes nothing.
            sdk::Files::read(userFile, this, [=](auto user) {
                if (!user.has_value()) {
                    failed(user.error());
                    return;
                }
                write(presets.value_or(QByteArray{}), *user);
            });
        });
    });
}

void Project::clean()
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || !configuration->configured || !m_task.isEmpty()) {
        return;
    }
    startTask(u"clean"_s, {u"cmake"_s, u"--build"_s, configuration->build, u"--target"_s, u"clean"_s}, {});
}

void Project::stop()
{
    if (m_process.isRunning()) {
        m_then = {};
        m_process.terminate();
        return;
    }
    if (m_program.isRunning()) {
        m_program.terminate();
    }
}

void Project::removeBuild()
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || !m_task.isEmpty()) {
        return;
    }
    if (m_program.isRunning()) {
        m_program.terminate();
    }
    const QString build{configuration->build};
    m_output.append(tr("Moving %1 to the Trash").arg(build), LineKind::Command);
    emit started();
    sdk::Files::trash(urlOf(build), this, [this, build](const auto &trashed) {
        if (!trashed.has_value()) {
            m_output.append(tr("%1 was not moved to the Trash: %2").arg(build, trashed.error()), LineKind::Error);
            return;
        }
        m_output.append(tr("%1 moved to the Trash").arg(build), LineKind::Note);
        clearProblems();
        m_settings.clearCache();
        if (sdk::Workspace *const workspace{sdk::Workspace::shared()}; workspace != nullptr) {
            workspace->setBuildFolder(m_folder, {});
        }
        refresh();
    });
}

void Project::configureThen(std::function<void(bool)> then)
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || !m_task.isEmpty()) {
        return;
    }
    QStringList arguments{u"cmake"_s};
    if (!configuration->preset.isEmpty()) {
        arguments << u"--preset"_s << configuration->preset;
        if (configuration->presetWithoutFolder) {
            arguments << u"-B"_s << configuration->build;
        }
    } else {
        arguments << u"-S"_s << root() << u"-B"_s << configuration->build;
    }
    arguments << u"-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"_s;
    // Its first: the initial configuration; then: the settings' edits.
    arguments << cacheArguments(configuration->configured ? m_settings.edits() : initialFor(*configuration));
    // A new folder without a preset: Ninja, as a preset would usually say.
    if (configuration->preset.isEmpty() && !configuration->configured) {
        arguments = withNinjaWhenFound(arguments);
    }
    const qint32 index{m_current};
    // The File API's queries first: CMake answers them with the targets and the cache.
    const QUrl codemodel{urlOf(configuration->build + u'/' + codemodelQuery.toString())};
    const QUrl cache{urlOf(configuration->build + u'/' + cacheQuery.toString())};
    m_afterConfigure = std::move(then);
    sdk::Files::write(codemodel, {}, this, [this, cache, arguments, index](const auto & /*written*/) {
        sdk::Files::write(cache, {}, this, [this, arguments, index](const auto & /*written*/) {
            startTask(u"configure"_s, arguments, [this, index](bool configured) {
                configureFinished(index, configured);
            });
        });
    });
}

void Project::configureFinished(qint32 index, bool configured)
{
    if (configured && index == m_current && index < m_configurations.size()) {
        m_settings.clearEdits();
        m_configurations[index].configured = true;
        emit configurationsChanged();
        choose(index);
    }
    if (const std::function<void(bool)> then{std::exchange(m_afterConfigure, {})}; then) {
        then(configured);
    }
}

void Project::buildThen(std::function<void(bool)> then)
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || !m_task.isEmpty()) {
        return;
    }
    if (!configuration->configured) {
        configureThen([this, then = std::move(then)](bool configured) {
            if (configured) {
                buildThen(then);
            } else if (then) {
                then(false);
            }
        });
        return;
    }
    QStringList arguments{u"cmake"_s, u"--build"_s};
    if (const QString preset{buildPreset()}; !preset.isEmpty()) {
        arguments << u"--preset"_s << preset;
    } else {
        arguments << configuration->build << u"--parallel"_s;
        if (const QString target{buildTarget()}; !target.isEmpty()) {
            arguments << u"--target"_s << target;
        }
    }
    startTask(u"build"_s, arguments, std::move(then));
}

void Project::startProgram()
{
    const Executable *const target{executable()};
    const Configuration *const configuration{chosen()};
    if (target == nullptr || configuration == nullptr) {
        m_output.append(tr("No target to run: configure to list the executables."), LineKind::Error);
        emit started();
        return;
    }
    const Device device{chosenDevice()};
    const RunSettings settings{runSettings()};
    QStringList command;
    QStringList summary;
    const sdk::Platform *const platform{platformOf(device)};
    if (platform != nullptr) {
        const sdk::PlatformRun run{platformRun(target->name)};
        command = platform->run(sdkDevice(device), run);
        summary = platform->shownRun(sdkDevice(device), run);
        if (!settings.environment.isEmpty() && !platform->takesEnvironment()) {
            m_output.append(
                tr("An app on %1 does not get the environment set: only its arguments.").arg(device.name),
                LineKind::Note
            );
        }
    } else if (target->program.isEmpty()) {
        m_output.append(
            tr("%1 runs on a device of its platform: choose one under Device.").arg(target->name),
            LineKind::Error
        );
        emit started();
        return;
    } else if (device.kind == DeviceKind::Ssh) {
        const QString folder{device.folder.isEmpty() ? u"/tmp"_s : device.folder};
        const QString program{
            settings.installRules ? target->installed : folder + u'/' + QFileInfo{target->program}.fileName()
        };
        if (program.isEmpty()) {
            m_output.append(
                tr("%1 has no install rule: deploy it alone (Deploy the program only).").arg(target->name),
                LineKind::Error
            );
            emit started();
            return;
        }
        command = sshRun(device, program, settings);
        summary = QStringList{u"ssh"_s, device.destination, program} + splitArguments(settings.arguments);
    } else {
        const QString folder{
            settings.workingDirectory.isEmpty()          ? configuration->build
            : settings.workingDirectory.startsWith(u'/') ? settings.workingDirectory
                                                         : configuration->build + u'/' + settings.workingDirectory
        };
        command = localRun(target->program, folder, settings);
        summary = QStringList{target->program} + splitArguments(settings.arguments);
    }
    if (m_program.isRunning()) {
        m_program.terminate();
    }
    if (!prepareProgram(platform == nullptr && device.kind != DeviceKind::Ssh, command)) {
        return;
    }
    if (!settings.environment.isEmpty() && platform == nullptr) {
        m_output.append(environmentCommands(settings.environment).trimmed(), LineKind::Command);
    }
    m_output.append(shown(summary), LineKind::Command);
    m_runName = target->name;
    m_program.setFolder(urlOf(configuration->build));
    m_program.setEnvironment(processEnvironment());
    m_programStyle = {};
    m_program.start();
    emit started();
}

const Project::Executable *Project::executable() const
{
    const auto found{std::ranges::find(m_executables, m_target, &Executable::name)};
    return found != m_executables.cend() ? &*found : nullptr;
}

void Project::setTargetNames(const QStringList &names)
{
    QStringList sorted{names};
    sorted.sort();
    if (sorted == m_buildTargets) {
        return;
    }
    m_buildTargets = sorted;
    emit targetsChanged();
    emit buildChoiceChanged();
}

QVariant Project::choice(const QString &kind) const
{
    const Configuration *const configuration{chosen()};
    return configuration != nullptr ? m_choices.value(kind).toMap().value(configuration->key()) : QVariant{};
}

void Project::setChoice(const QString &kind, const QVariant &value)
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr) {
        return;
    }
    QVariantMap byBuild{m_choices.value(kind).toMap()};
    if (value.isValid()) {
        byBuild.insert(configuration->key(), value);
    } else {
        byBuild.remove(configuration->key());
    }
    m_choices.insert(kind, byBuild);
    emit selectionChanged(selection());
}

QString Project::buildTarget() const
{
    const QString target{choice(u"buildTarget"_s).toString()};
    return m_buildTargets.contains(target) ? target : QString{};
}

void Project::setBuildTarget(const QString &target)
{
    if (target == buildTarget()) {
        return;
    }
    setChoice(u"buildTarget"_s, target.isEmpty() ? QVariant{} : QVariant{target});
    emit buildChoiceChanged();
}

QVariantList Project::buildPresets() const
{
    const Configuration *const configuration{chosen()};
    QVariantList presets;
    if (configuration == nullptr || configuration->preset.isEmpty()) {
        return presets;
    }
    std::ranges::for_each(m_buildPresets, [&](const BuildPreset &preset) {
        if (preset.configurePreset == configuration->preset) {
            presets.append(QVariantMap{{u"name"_s, preset.name}, {u"title"_s, preset.title}});
        }
    });
    return presets;
}

QString Project::buildPreset() const
{
    const QVariantList presets{buildPresets()};
    const QVariant kept{choice(u"buildPreset"_s)};
    // None kept: the first; "" kept: none.
    if (!kept.isValid()) {
        return presets.isEmpty() ? QString{} : presets.first().toMap().value(u"name"_s).toString();
    }
    const QString name{kept.toString()};
    const bool listed{std::ranges::any_of(presets, [&name](const QVariant &preset) {
        return preset.toMap().value(u"name"_s).toString() == name;
    })};
    return listed ? name : QString{};
}

void Project::setBuildPreset(const QString &preset)
{
    if (preset == buildPreset()) {
        return;
    }
    setChoice(u"buildPreset"_s, preset);
    emit buildChoiceChanged();
}

QList<Device> Project::deviceList() const
{
    const bool remote{m_folder.scheme() == u"ssh"_s};
    QList<Device> devices{Device{
        .id = u"local"_s,
        .name = remote ? m_folder.host() : tr("This Mac"),
        .destination = {},
        .folder = {},
        .serial = {},
        .port = 0,
        .kind = DeviceKind::Local,
    }};
    if (const Configuration *const configuration{chosen()}; configuration != nullptr) {
        if (const std::optional<Device> preset{presetDevice(configuration->kode)}; preset.has_value()) {
            devices.append(*preset);
        }
    }
    std::ranges::for_each(m_projects->devices(), [&devices](const QVariant &settings) {
        if (const std::optional<Device> device{sshDevice(settings.toMap())}; device.has_value()) {
            devices.append(*device);
        }
    });
    if (m_platform != nullptr) {
        std::ranges::for_each(m_platform->devices(), [this, &devices](const sdk::PlatformDevice &device) {
            if (!std::ranges::contains(devices, device.id, &Device::id)) {
                devices.append(Device{
                    .id = device.id,
                    .name = device.name,
                    .destination = {},
                    .folder = {},
                    .serial = device.serial,
                    .platform = m_platform->id(),
                    .port = 0,
                    .kind = DeviceKind::Platform,
                });
            }
        });
    }
    return devices;
}

QVariantList Project::devices() const
{
    QVariantList list;
    std::ranges::for_each(deviceList(), [this, &list](const Device &device) {
        const sdk::Platform *const platform{platformOf(device)};
        const QString kind{
            device.kind == DeviceKind::Ssh        ? u"ssh"_s
            : device.kind == DeviceKind::Platform ? u"platform"_s
                                                  : u"local"_s
        };
        list.append(QVariantMap{
            {u"id"_s, device.id},
            {u"name"_s, device.name},
            {u"kind"_s, kind},
            {u"environment"_s, platform == nullptr || platform->takesEnvironment()},
        });
    });
    return list;
}

Device Project::chosenDevice() const
{
    const QList<Device> devices{deviceList()};
    const QString kept{choice(u"device"_s).toString()};
    if (const auto found{std::ranges::find(devices, kept, &Device::id)}; found != devices.cend()) {
        return *found;
    }
    // The preset's, else the first of the build's platform, else here.
    const QString platform{this->platform()};
    const auto preferred{std::ranges::find_if(devices, [&platform](const Device &device) {
        return device.id == u"preset"_s || (!platform.isEmpty() && device.platform == platform);
    })};
    return preferred != devices.cend() ? *preferred : devices.first();
}

void Project::setDevice(const QString &id)
{
    if (id == device()) {
        return;
    }
    setChoice(u"device"_s, id);
    emit deviceChanged();
}

RunSettings Project::runSettings() const
{
    const QVariantMap kept{choice(u"run"_s).toMap().value(m_target).toMap()};
    if (!kept.isEmpty()) {
        return runSettingsFrom(kept);
    }
    const Configuration *const configuration{chosen()};
    return configuration != nullptr ? runSettingsFrom(configuration->kode) : RunSettings{};
}

void Project::setRunSettings(const RunSettings &settings)
{
    if (settings == runSettings()) {
        return;
    }
    QVariantMap byTarget{choice(u"run"_s).toMap()};
    byTarget.insert(m_target, toVariant(settings));
    setChoice(u"run"_s, byTarget);
    emit runSettingsChanged();
}

bool Project::runSettingsEdited() const
{
    return choice(u"run"_s).toMap().contains(m_target);
}

void Project::resetRunSettings()
{
    QVariantMap byTarget{choice(u"run"_s).toMap()};
    if (byTarget.remove(m_target) == 0) {
        return;
    }
    setChoice(u"run"_s, byTarget.isEmpty() ? QVariant{} : QVariant{byTarget});
    emit runSettingsChanged();
}

void Project::setRunArguments(const QString &arguments)
{
    RunSettings settings{runSettings()};
    settings.arguments = arguments;
    setRunSettings(settings);
}

void Project::setRunEnvironment(const QString &environment)
{
    RunSettings settings{runSettings()};
    settings.environment = environment.split(u'\n', Qt::SkipEmptyParts);
    std::ranges::for_each(settings.environment, [](QString &entry) { entry = entry.trimmed(); });
    settings.environment.removeAll(QString{});
    setRunSettings(settings);
}

void Project::setRunWorkingDirectory(const QString &folder)
{
    RunSettings settings{runSettings()};
    settings.workingDirectory = folder.trimmed();
    setRunSettings(settings);
}

void Project::setDeployInstallRules(bool install)
{
    RunSettings settings{runSettings()};
    settings.installRules = install;
    setRunSettings(settings);
}

void Project::setDeployBefore(const QString &before)
{
    RunSettings settings{runSettings()};
    settings.before = before.trimmed();
    setRunSettings(settings);
}

void Project::setDeployAfter(const QString &after)
{
    RunSettings settings{runSettings()};
    settings.after = after.trimmed();
    setRunSettings(settings);
}

void Project::setDeployKill(bool kill)
{
    RunSettings settings{runSettings()};
    settings.kill = kill;
    setRunSettings(settings);
}

std::optional<QStringList> Project::inEnvironment(const QStringList &command, bool tell)
{
    const Configuration *const configuration{chosen()};
    const QJsonObject container{
        configuration != nullptr ? configuration->kode[u"container"_s].toObject() : QJsonObject{}
    };
    if (container.isEmpty()) {
        return command;
    }
    const QString type{container[u"type"_s].toString()};
    const sdk::BuildEnvironment *const environment{sdk::BuildExtensions::instance().environment(type)};
    QStringList wrapped{
        environment != nullptr ? environment->wrap(
                                     sdk::EnvironmentRun{
                                         .folder = m_folder,
                                         .root = root(),
                                         .build = configuration->build,
                                         .settings = container.toVariantMap(),
                                         .environment = configuration->environment.toVariantMap(),
                                     },
                                     command
                                 )
                               : QStringList{}
    };
    if (!wrapped.isEmpty()) {
        return wrapped;
    }
    if (tell) {
        m_output.append(
            environment == nullptr
                ? tr("%1 builds in a \"%2\" container, which no plugin gives: install or turn on its plugin.")
                      .arg(configuration->title, type)
                : tr("%1's container is not complete: its preset's \"container\" needs more.")
                      .arg(configuration->title),
            LineKind::Error
        );
        emit started();
    }
    return std::nullopt;
}

bool Project::prepare(sdk::Process &process, const QStringList &arguments, bool tell)
{
    const std::optional<QStringList> command{inEnvironment(QStringList{u"sh"_s} + arguments, tell)};
    if (!command.has_value()) {
        return false;
    }
    process.setProgram(command->first());
    process.setArguments(command->sliced(1));
    return true;
}

bool Project::prepareProgram(bool here, const QStringList &command)
{
    // Here, the program runs where it was built (its configuration's container).
    if (here) {
        return prepare(m_program, programShell() + command, true);
    }
    m_program.setProgram(u"sh"_s);
    m_program.setArguments(programShell() + command);
    return true;
}

void Project::startTask(const QString &task, const QStringList &arguments, std::function<void(bool)> then)
{
    const Configuration *const configuration{chosen()};
    // A deploy runs here, toward its device; the rest where the configuration builds.
    if (task == u"deploy"_s) {
        m_process.setProgram(u"sh"_s);
        m_process.setArguments(taskShell() + arguments);
    } else if (!prepare(m_process, taskShell() + arguments, true)) {
        return;
    }
    clearProblems();
    m_parser.emplace(root(), configuration != nullptr ? configuration->build : root());
    m_then = std::move(then);
    m_task = task;
    m_result.clear();
    emit taskChanged();
    m_output.append(shown(arguments), LineKind::Command);
    m_process.setFolder(m_folder);
    m_process.setEnvironment(processEnvironment(configuration != nullptr ? configuration->environment : QJsonObject{}));
    m_taskStyle = {};
    m_process.start();
    emit started();
}

void Project::readTask()
{
    while (m_process.canReadLine()) {
        taskLine(QString::fromUtf8(m_process.readLine()));
    }
}

void Project::programLine(const QString &line)
{
    StyledLine shown{terminalLine(line, m_programStyle)};
    m_output.append(shown.text, LineKind::Plain, {}, -1, -1, std::move(shown.runs));
}

void Project::taskLine(QStringView line)
{
    StyledLine shown{terminalLine(line, m_taskStyle)};
    const QString &text{shown.text};
    if (m_task == u"test"_s) {
        if (const std::optional<TestProgress> progress{testProgress(text)}; progress.has_value()) {
            m_tests.progress(*progress);
        }
    }
    LineKind kind{LineKind::Plain};
    const QList<Issue> issues{m_parser.has_value() ? m_parser->add(text, kind) : QList<Issue>{}};
    std::ranges::for_each(issues, [this](const Issue &issue) { addIssue(issue); });
    // The line's own place: the issue it tells (a CMake message's comes later).
    const bool placed{!issues.isEmpty() && kind != LineKind::Plain};
    m_output.append(
        text,
        kind,
        placed ? urlOf(issues.constLast().file) : QUrl{},
        placed ? issues.constLast().line : -1,
        placed ? issues.constLast().column : -1,
        std::move(shown.runs)
    );
}

QString Project::resultOf(const QString &task, bool succeeded)
{
    if (task == u"configure"_s) {
        return succeeded ? tr("Configured") : tr("Configure failed");
    }
    if (task == u"clean"_s) {
        return succeeded ? tr("Cleaned") : tr("Clean failed");
    }
    if (task == u"deploy"_s) {
        return succeeded ? tr("Deployed") : tr("Deploy failed");
    }
    if (task == u"test"_s) {
        return succeeded ? tr("Tests passed") : tr("Tests failed");
    }
    return succeeded ? tr("Build succeeded") : tr("Build failed");
}

void Project::taskFinished()
{
    if (const QByteArray rest{m_process.readAll()}; !rest.isEmpty()) {
        std::ranges::for_each(QString::fromUtf8(rest).split(u'\n'), [this](const QString &line) { taskLine(line); });
    }
    if (m_parser.has_value()) {
        if (const std::optional<Issue> open{m_parser->finish()}; open.has_value()) {
            addIssue(*open);
        }
    }
    sendProblems();
    m_succeeded = m_process.exitCode() == 0 && m_process.error().isEmpty();
    const QString task{std::exchange(m_task, {})};
    m_result = resultOf(task, m_succeeded);
    if (!m_process.error().isEmpty()) {
        m_output.append(m_process.error(), LineKind::Error);
    }
    m_output.append(m_result, m_succeeded ? LineKind::Note : LineKind::Error);
    if (const Configuration *const configuration{chosen()}; configuration != nullptr && task == u"test"_s) {
        readTestResults(configuration->build);
    } else if (task == u"build"_s && m_succeeded) {
        // GoogleTest's cases are found after a build (gtest_discover_tests()).
        listTests();
    }
    emit taskChanged();
    if (const std::function<void(bool)> then{std::exchange(m_then, {})}; then) {
        then(m_succeeded);
    }
}

void Project::addIssue(const Issue &issue)
{
    // Notes go with the error before them: the output has them.
    if (issue.severity > Issue::Warning) {
        return;
    }
    QList<sdk::Problem> &problems{m_problems[issue.file]};
    problems.append(sdk::Problem{
        .message = issue.message,
        .code = issue.code,
        .link = {},
        .line = issue.line,
        .column = std::max(issue.column, qint64{0}),
        .endLine = -1,
        .endColumn = -1,
        .severity = issue.severity,
    });
    m_unsent.insert(issue.file);
    (issue.severity == Issue::Error ? m_errors : m_warnings) += 1;
    if (!m_problemTimer.isActive()) {
        m_problemTimer.start();
    }
}

void Project::sendProblems()
{
    m_problemTimer.stop();
    if (m_unsent.isEmpty()) {
        return;
    }
    std::ranges::for_each(std::exchange(m_unsent, {}), [this](const QString &file) {
        sdk::Diagnostics::set(u"cmake"_s, urlOf(file), m_problems.value(file));
    });
    emit problemsChanged();
}

void Project::clearProblems()
{
    m_problemTimer.stop();
    m_unsent.clear();
    for (auto file{m_problems.cbegin()}; file != m_problems.cend(); ++file) {
        sdk::Diagnostics::set(u"cmake"_s, urlOf(file.key()), {});
    }
    m_problems.clear();
    if (m_errors != 0 || m_warnings != 0) {
        m_errors = 0;
        m_warnings = 0;
        emit problemsChanged();
    }
}

} // namespace kode::cmake
