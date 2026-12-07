#pragma once

#include "Cache.h"

#include <QAbstractListModel>
#include <QHash>
#include <QtQmlIntegration/qqmlintegration.h>

namespace kode::cmake
{

// The CMake Settings page's list, as Qt Creator's: a configured build's
// cache (its edits pending until Apply configures with them), or, for a
// build not configured yet, its initial configuration (the -D of its first
// configure, edited in place). Filtered by name or value; advanced
// variables only on request, changed ones always.
class CacheSettings : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("A Project's")
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool showAdvanced READ showAdvanced WRITE setShowAdvanced NOTIFY filterChanged)
    // The initial configuration of a build not configured yet.
    Q_PROPERTY(bool initial READ initial NOTIFY entriesChanged)
    // The cache's entries were read (a configured build's).
    Q_PROPERTY(bool read READ isRead NOTIFY entriesChanged)
    // The edits waiting for Apply.
    Q_PROPERTY(qint32 changes READ changes NOTIFY changesChanged)
public:
    enum Role : quint16 {
        NameRole = Qt::UserRole + 1,
        ValueRole,
        TypeRole,
        HelpRole,
        OptionsRole,
        AdvancedRole,
        ChangedRole,
        UnsetRole,
        AddedRole
    };

    using QAbstractListModel::QAbstractListModel;

    [[nodiscard]] qint32 rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, qint32 role) const override;
    [[nodiscard]] QHash<qint32, QByteArray> roleNames() const override;

    [[nodiscard]] QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    [[nodiscard]] bool showAdvanced() const noexcept { return m_showAdvanced; }
    void setShowAdvanced(bool show);
    [[nodiscard]] bool initial() const noexcept { return m_initial; }
    [[nodiscard]] bool isRead() const noexcept { return m_read; }
    [[nodiscard]] qint32 changes() const { return static_cast<qint32>(m_edits.size()); }

    // A configured build's cache (its edits kept where their names still are or were added).
    void setCache(QList<CacheEntry> entries);
    // A configured build's, not read yet: nothing.
    void clearCache();
    // A build not configured yet: its initial configuration.
    void setInitial(const QList<CacheEdit> &entries);
    // The initial configuration as edited.
    [[nodiscard]] QList<CacheEdit> initialEntries() const;
    // The edits waiting for Apply, in name order.
    [[nodiscard]] QList<CacheEdit> edits() const;
    void clearEdits();

    Q_INVOKABLE void setValue(const QString &name, const QString &value);
    // A new variable (`type`: BOOL, STRING, PATH, FILEPATH); one of that name: its value set.
    Q_INVOKABLE void add(const QString &name, const QString &type, const QString &value);
    // Removed from the cache on Apply (from the initial configuration at once).
    Q_INVOKABLE void unset(const QString &name);
    // Its edit dropped.
    Q_INVOKABLE void reset(const QString &name);
    Q_INVOKABLE void resetAll();

signals:
    void filterChanged();
    void entriesChanged();
    void changesChanged();
    // The initial configuration was edited (to keep).
    void initialEdited();

private:
    struct Row {
        CacheEntry entry;
        bool changed{false};
        bool unset{false};
        bool added{false};
    };

    [[nodiscard]] bool shown(const Row &row) const;
    // The rows again: a reset when the names shown change, else their data.
    void rebuild();
    void editsChanged();

    QList<CacheEntry> m_entries;
    QHash<QString, CacheEdit> m_edits;
    QList<Row> m_rows;
    QString m_filter;
    bool m_showAdvanced{false};
    bool m_initial{false};
    bool m_read{false};
};

} // namespace kode::cmake
