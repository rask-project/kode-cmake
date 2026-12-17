#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>
#include <vector>

namespace kode::cmake
{

class Project;

// The projects of the windows' folders, one per folder, made when first asked.
class Projects : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Each folder's choice ({build, target}) by folder: the plugin's setting, kept by Service.qml.
    Q_PROPERTY(QVariantMap saved READ saved WRITE setSaved NOTIFY savedChanged)
    Q_PROPERTY(bool buildBeforeRun READ buildBeforeRun WRITE setBuildBeforeRun NOTIFY buildBeforeRunChanged)
    Q_PROPERTY(bool buildBeforeTest READ buildBeforeTest WRITE setBuildBeforeTest NOTIFY buildBeforeTestChanged)
    // The SSH devices of the plugin's settings, each {name, destination, port, folder}.
    Q_PROPERTY(QVariantList devices READ devices WRITE setDevices NOTIFY devicesChanged)
    // Folders before the PATH for every task (the plugin's setting "searchFolders").
    Q_PROPERTY(QStringList searchFolders READ searchFolders WRITE setSearchFolders NOTIFY searchFoldersChanged)
    // The tasks and programs under way, a line each: what quitting Kode would end.
    Q_PROPERTY(QStringList working READ working NOTIFY workingChanged)
public:
    explicit Projects(QObject *parent = nullptr);
    ~Projects() override;
    Q_DISABLE_COPY_MOVE(Projects)

    [[nodiscard]] QVariantMap saved() const { return m_saved; }
    void setSaved(const QVariantMap &saved);
    // `folder`'s choice.
    [[nodiscard]] QVariantMap saved(const QUrl &folder) const;
    [[nodiscard]] bool buildBeforeRun() const noexcept { return m_buildBeforeRun; }
    void setBuildBeforeRun(bool build);
    [[nodiscard]] bool buildBeforeTest() const noexcept { return m_buildBeforeTest; }
    void setBuildBeforeTest(bool build);
    [[nodiscard]] QVariantList devices() const { return m_devices; }
    void setDevices(const QVariantList &devices);
    [[nodiscard]] QStringList searchFolders() const { return m_searchFolders; }
    void setSearchFolders(const QStringList &folders);
    [[nodiscard]] QStringList working() const;

    // The project of `folder`; null for an empty folder.
    Q_INVOKABLE kode::cmake::Project *at(const QUrl &folder);

signals:
    void savedChanged();
    void buildBeforeRunChanged();
    void buildBeforeTestChanged();
    void devicesChanged();
    void searchFoldersChanged();
    void workingChanged();
    // One of the projects started a task or its program.
    void started(const QUrl &folder);

private:
    std::vector<std::unique_ptr<Project>> m_projects;
    QVariantMap m_saved;
    QVariantList m_devices;
    QStringList m_searchFolders;
    bool m_buildBeforeRun{true};
    bool m_buildBeforeTest{true};
};

} // namespace kode::cmake
