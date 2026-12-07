#pragma once

#include "Testing.h"

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <array>

namespace kode::cmake
{

// A project's tests (the Tests page): as ctest lists them, each with how it
// went in the last run; filtered by name and by failing. A failed test keeps
// its message, what it wrote and where it failed (its output's first issue).
// Rows: each group's title (collapsed until opened; open while filtering),
// then its tests; tests without a group first.
class TestList : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("A Project's")
    Q_PROPERTY(qint32 total READ total NOTIFY summaryChanged)
    Q_PROPERTY(qint32 passed READ passed NOTIFY summaryChanged)
    Q_PROPERTY(qint32 failed READ failed NOTIFY summaryChanged)
    Q_PROPERTY(qint32 skipped READ skipped NOTIFY summaryChanged)
    // Queued in a run, still to finish.
    Q_PROPERTY(qint32 queued READ queued NOTIFY summaryChanged)
    // Ctest's list is being read.
    Q_PROPERTY(bool listing READ listing NOTIFY listingChanged)
    // Shown: names holding it (case ignored), and only the failed ones.
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool failedOnly READ failedOnly WRITE setFailedOnly NOTIFY filterChanged)
public:
    enum Role : quint16 {
        NameRole = Qt::UserRole + 1,
        // The name past its group ("Case" of "Suite.Case").
        CaseRole,
        GroupRole,
        // TestStatus's value.
        StatusRole,
        SecondsRole,
        MessageRole,
        // A group's title: its tests' count, the failed ones', whether it is open.
        IsGroupRole,
        CountRole,
        FailedCountRole,
        ExpandedRole
    };
    Q_ENUM(Role)
    // TestStatus, for QML.
    enum Status : quint8 {
        NotRun = static_cast<quint8>(TestStatus::Unknown),
        Queued = static_cast<quint8>(TestStatus::Queued),
        Passed = static_cast<quint8>(TestStatus::Passed),
        Failed = static_cast<quint8>(TestStatus::Failed),
        Skipped = static_cast<quint8>(TestStatus::Skipped)
    };
    Q_ENUM(Status)

    // A failure's place, on the build's machine.
    struct Place {
        QString file;
        qint64 line{-1};
    };

    explicit TestList(QObject *parent = nullptr);

    [[nodiscard]] qint32 rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, qint32 role) const override;
    [[nodiscard]] QHash<qint32, QByteArray> roleNames() const override;

    [[nodiscard]] qint32 total() const noexcept { return static_cast<qint32>(m_entries.size()); }
    [[nodiscard]] qint32 passed() const noexcept { return m_counts.at(statusIndex(TestStatus::Passed)); }
    [[nodiscard]] qint32 failed() const noexcept { return m_counts.at(statusIndex(TestStatus::Failed)); }
    [[nodiscard]] qint32 skipped() const noexcept { return m_counts.at(statusIndex(TestStatus::Skipped)); }
    [[nodiscard]] qint32 queued() const noexcept { return m_counts.at(statusIndex(TestStatus::Queued)); }
    [[nodiscard]] bool listing() const noexcept { return m_listing; }
    void setListing(bool listing);
    [[nodiscard]] QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    [[nodiscard]] bool failedOnly() const noexcept { return m_failedOnly; }
    void setFailedOnly(bool failedOnly);

    // A new list: the results of the tests still in it kept.
    void setCases(QList<TestCase> cases);
    void clear();
    // A run starts: these (a -R pattern; empty: all) queued.
    void queue(const QString &pattern);
    void progress(const TestProgress &progress);
    void results(const QList<TestResult> &results, const QHash<QString, Place> &failures);
    // A run ended: what stayed queued (stopped, filtered out) back to unknown.
    void finishRun();
    [[nodiscard]] QStringList failedNames() const;
    [[nodiscard]] QStringList namesIn(const QString &group) const;
    // Where the tests are: each GoogleTest case's (by "Suite.Case"), each program's first source.
    [[nodiscard]] QStringList gtestPrograms() const;
    void setGTestPlaces(const QHash<QString, SourcePlace> &places);
    void setSources(QHash<QString, QString> sources);

    // The row's test name; where it failed; where it is defined (its case, else
    // its program's source, else its add_test()): {file, line} (empty: none).
    Q_INVOKABLE [[nodiscard]] QString nameAt(qint32 row) const;
    Q_INVOKABLE [[nodiscard]] QVariantMap failureAt(qint32 row) const;
    Q_INVOKABLE [[nodiscard]] QVariantMap definitionAt(qint32 row) const;
    // Its message and output, for reading.
    Q_INVOKABLE [[nodiscard]] QString outputAt(qint32 row) const;
    Q_INVOKABLE void copyName(qint32 row) const;
    // The row showing a test (-1: none shown).
    Q_INVOKABLE [[nodiscard]] qint32 rowNamed(const QString &name) const;
    // A group's title row opened or closed; every group's.
    Q_INVOKABLE void toggle(qint32 row);
    Q_INVOKABLE void expandAll();
    Q_INVOKABLE void collapseAll();

signals:
    void summaryChanged();
    void listingChanged();
    void filterChanged();

private:
    struct Entry {
        TestCase test;
        QString message;
        QString output;
        Place failure;
        double seconds{0.0};
        // Its index in m_groups; -1: none.
        qint32 group{-1};
        TestStatus status{TestStatus::Unknown};
    };
    using Counts = std::array<qint32, 5>;

    static constexpr qsizetype statusIndex(TestStatus status) noexcept { return static_cast<qsizetype>(status); }
    [[nodiscard]] const Entry *entryAt(qint32 row) const;
    [[nodiscard]] bool shown(const Entry &entry) const;
    void setStatus(qsizetype index, TestStatus status, double seconds);
    void refilter();
    // m_rows from the entries, filter and open groups (no model signals).
    void rebuildRows();
    [[nodiscard]] bool filtering() const { return m_failedOnly || !m_filter.isEmpty(); }
    [[nodiscard]] qint32 groupAt(qint32 row) const;
    [[nodiscard]] QVariant groupData(qint32 group, qint32 role) const;
    // The group's entries shown under its title when open.
    [[nodiscard]] qint32 shownIn(qint32 group) const;
    void recount();
    void summarize();

    QList<Entry> m_entries;
    // The rows, in order: an entry's index, or -1 - a group's; each entry's and group's row (-1: hidden).
    QList<qsizetype> m_rows;
    QList<qint32> m_rowOf;
    QStringList m_groups;
    QList<Counts> m_groupCounts;
    QList<qint32> m_groupRows;
    QSet<QString> m_expanded;
    QHash<QString, qsizetype> m_byName;
    QHash<QString, SourcePlace> m_gtestPlaces;
    QHash<QString, QString> m_sources;
    QString m_filter;
    QTimer m_summary;
    Counts m_counts{};
    bool m_failedOnly{false};
    bool m_listing{false};
};

} // namespace kode::cmake
