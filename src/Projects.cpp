#include "Projects.h"

#include "Project.h"

#include <QHash>
#include <QQmlEngine>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

QString keyOf(const QUrl &folder)
{
    return folder.adjusted(QUrl::StripTrailingSlash).toString();
}

} // namespace

Projects::Projects(QObject *parent) : QObject{parent} {}

Projects::~Projects() = default;

void Projects::setSaved(const QVariantMap &saved)
{
    if (saved == m_saved) {
        return;
    }
    m_saved = saved;
    emit savedChanged();
}

QVariantMap Projects::saved(const QUrl &folder) const
{
    return m_saved.value(keyOf(folder)).toMap();
}

void Projects::setBuildBeforeRun(bool build)
{
    if (build == m_buildBeforeRun) {
        return;
    }
    m_buildBeforeRun = build;
    emit buildBeforeRunChanged();
}

void Projects::setBuildBeforeTest(bool build)
{
    if (build == m_buildBeforeTest) {
        return;
    }
    m_buildBeforeTest = build;
    emit buildBeforeTestChanged();
}

void Projects::setDevices(const QVariantList &devices)
{
    if (devices == m_devices) {
        return;
    }
    m_devices = devices;
    emit devicesChanged();
}

void Projects::setSearchFolders(const QStringList &folders)
{
    if (folders == m_searchFolders) {
        return;
    }
    m_searchFolders = folders;
    emit searchFoldersChanged();
}

QStringList Projects::working() const
{
    const QHash<QString, QString> tasks{
        {u"configure"_s, tr("Configuring “%1”")},
        {u"build"_s, tr("Building “%1”")},
        {u"clean"_s, tr("Cleaning “%1”")},
        {u"deploy"_s, tr("Deploying “%1”")},
        {u"test"_s, tr("Testing “%1”")},
    };
    QStringList lines;
    for (const std::unique_ptr<Project> &project : m_projects) {
        const QString name{project->folder().fileName()};
        if (!project->task().isEmpty()) {
            lines.emplace_back(tasks.value(project->task(), tr("Working in “%1”")).arg(name));
        }
        if (project->running()) {
            lines.emplace_back(tr("“%1” is running").arg(project->target()));
        }
    }
    return lines;
}

Project *Projects::at(const QUrl &folder)
{
    if (folder.isEmpty()) {
        return nullptr;
    }
    const QUrl clean{folder.adjusted(QUrl::StripTrailingSlash)};
    const auto found{std::ranges::find_if(m_projects, [&clean](const std::unique_ptr<Project> &project) {
        return project->folder() == clean;
    })};
    if (found != m_projects.cend()) {
        return found->get();
    }
    auto made{std::make_unique<Project>(clean, *this)};
    Project *const project{made.get()};
    QQmlEngine::setObjectOwnership(project, QQmlEngine::CppOwnership);
    connect(project, &Project::selectionChanged, this, [this, clean](const QVariantMap &selection) {
        QVariantMap saved{m_saved};
        saved.insert(keyOf(clean), selection);
        setSaved(saved);
    });
    connect(project, &Project::started, this, [this, clean] { emit started(clean); });
    connect(project, &Project::taskChanged, this, &Projects::workingChanged);
    connect(project, &Project::runningChanged, this, &Projects::workingChanged);
    m_projects.emplace_back(std::move(made));
    return project;
}

} // namespace kode::cmake
