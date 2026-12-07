#include "Projects.h"

#include "Project.h"

#include <QQmlEngine>

#include <algorithm>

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
    m_projects.emplace_back(std::move(made));
    return project;
}

} // namespace kode::cmake
