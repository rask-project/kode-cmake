#include "TestList.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QRegularExpression>

#include <algorithm>
#include <functional>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

QVariantMap placeMap(const QString &file, qint64 line)
{
    if (file.isEmpty()) {
        return {};
    }
    return {{u"file"_s, file}, {u"line"_s, line}};
}

} // namespace

TestList::TestList(QObject *parent) : QAbstractListModel{parent}
{
    m_summary.setSingleShot(true);
    m_summary.setInterval(100);
    connect(&m_summary, &QTimer::timeout, this, &TestList::summaryChanged);
}

qint32 TestList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<qint32>(m_rows.size());
}

const TestList::Entry *TestList::entryAt(qint32 row) const
{
    if (row < 0 || row >= m_rows.size() || m_rows.at(row) < 0) {
        return nullptr;
    }
    return &m_entries.at(m_rows.at(row));
}

qint32 TestList::groupAt(qint32 row) const
{
    return row >= 0 && row < m_rows.size() && m_rows.at(row) < 0 ? static_cast<qint32>(-1 - m_rows.at(row)) : -1;
}

namespace
{

// A group's state from its tests' counts.
TestStatus groupStatus(const std::array<qint32, 5> &counts)
{
    const auto count{[&counts](TestStatus status) { return counts.at(static_cast<qsizetype>(status)); }};
    const qint32 total{std::ranges::fold_left(counts, 0, std::plus{})};
    if (count(TestStatus::Failed) > 0) {
        return TestStatus::Failed;
    }
    if (count(TestStatus::Queued) > 0) {
        return TestStatus::Queued;
    }
    if (count(TestStatus::Passed) > 0 && count(TestStatus::Passed) + count(TestStatus::Skipped) == total) {
        return TestStatus::Passed;
    }
    return count(TestStatus::Skipped) == total ? TestStatus::Skipped : TestStatus::Unknown;
}

} // namespace

QVariant TestList::groupData(qint32 group, qint32 role) const
{
    switch (role) {
    case NameRole:
    case CaseRole:
    case GroupRole:
        return m_groups.at(group);
    case StatusRole:
        return static_cast<qint32>(groupStatus(m_groupCounts.at(group)));
    case IsGroupRole:
        return true;
    case CountRole:
        return shownIn(group);
    case FailedCountRole:
        return m_groupCounts.at(group).at(statusIndex(TestStatus::Failed));
    case ExpandedRole:
        return filtering() || m_expanded.contains(m_groups.at(group));
    case SecondsRole:
        return 0.0;
    default:
        return QString{};
    }
}

qint32 TestList::shownIn(qint32 group) const
{
    return static_cast<qint32>(std::ranges::count_if(m_entries, [this, group](const Entry &entry) {
        return entry.group == group && shown(entry);
    }));
}

QVariant TestList::data(const QModelIndex &index, qint32 role) const
{
    if (const qint32 group{groupAt(index.row())}; group >= 0) {
        return groupData(group, role);
    }
    const Entry *const entry{entryAt(index.row())};
    if (entry == nullptr) {
        return {};
    }
    switch (role) {
    case IsGroupRole:
    case ExpandedRole:
        return false;
    case CountRole:
    case FailedCountRole:
        return 0;
    case NameRole:
        return entry->test.name;
    case CaseRole: {
        const QString &name{entry->test.name};
        const qsizetype group{entry->test.group.size()};
        return group > 0 && name.startsWith(entry->test.group) && name.size() > group ? name.sliced(group + 1) : name;
    }
    case GroupRole:
        return entry->test.group;
    case StatusRole:
        return static_cast<qint32>(entry->status);
    case SecondsRole:
        return entry->seconds;
    case MessageRole:
        return entry->message;
    default:
        return {};
    }
}

QHash<qint32, QByteArray> TestList::roleNames() const
{
    return {
        {NameRole, "name"},
        {CaseRole, "caseName"},
        {GroupRole, "group"},
        {StatusRole, "status"},
        {SecondsRole, "seconds"},
        {MessageRole, "message"},
        {IsGroupRole, "isGroup"},
        {CountRole, "count"},
        {FailedCountRole, "failedCount"},
        {ExpandedRole, "expanded"},
    };
}

void TestList::setListing(bool listing)
{
    if (listing == m_listing) {
        return;
    }
    m_listing = listing;
    emit listingChanged();
}

void TestList::setFilter(const QString &filter)
{
    if (filter == m_filter) {
        return;
    }
    m_filter = filter;
    refilter();
    emit filterChanged();
}

void TestList::setFailedOnly(bool failedOnly)
{
    if (failedOnly == m_failedOnly) {
        return;
    }
    m_failedOnly = failedOnly;
    refilter();
    emit filterChanged();
}

bool TestList::shown(const Entry &entry) const
{
    if (m_failedOnly && entry.status != TestStatus::Failed) {
        return false;
    }
    return m_filter.isEmpty() || entry.test.name.contains(m_filter, Qt::CaseInsensitive);
}

void TestList::rebuildRows()
{
    QList<QList<qsizetype>> byGroup(m_groups.size());
    m_rows.clear();
    m_rowOf.fill(-1, m_entries.size());
    m_groupRows.fill(-1, m_groups.size());
    for (qsizetype index{0}; index < m_entries.size(); ++index) {
        const Entry &entry{m_entries.at(index)};
        if (!shown(entry)) {
            continue;
        }
        if (entry.group >= 0) {
            byGroup[entry.group].append(index);
            continue;
        }
        m_rowOf[index] = static_cast<qint32>(m_rows.size());
        m_rows.append(index);
    }
    for (qsizetype group{0}; group < byGroup.size(); ++group) {
        if (byGroup.at(group).isEmpty()) {
            continue;
        }
        m_groupRows[group] = static_cast<qint32>(m_rows.size());
        m_rows.append(-1 - group);
        if (!filtering() && !m_expanded.contains(m_groups.at(group))) {
            continue;
        }
        for (const qsizetype index : byGroup.at(group)) {
            m_rowOf[index] = static_cast<qint32>(m_rows.size());
            m_rows.append(index);
        }
    }
}

void TestList::refilter()
{
    beginResetModel();
    rebuildRows();
    endResetModel();
}

void TestList::toggle(qint32 row)
{
    const qint32 group{groupAt(row)};
    if (group < 0 || filtering()) {
        return;
    }
    const QString &name{m_groups.at(group)};
    const qint32 count{shownIn(group)};
    const bool opening{!m_expanded.contains(name)};
    if (count > 0 && opening) {
        beginInsertRows({}, row + 1, row + count);
    } else if (count > 0) {
        beginRemoveRows({}, row + 1, row + count);
    }
    if (opening) {
        m_expanded.insert(name);
    } else {
        m_expanded.remove(name);
    }
    rebuildRows();
    if (count > 0 && opening) {
        endInsertRows();
    } else if (count > 0) {
        endRemoveRows();
    }
    const QModelIndex title{index(row)};
    emit dataChanged(title, title, {ExpandedRole});
}

void TestList::expandAll()
{
    m_expanded = QSet<QString>{m_groups.cbegin(), m_groups.cend()};
    refilter();
}

void TestList::collapseAll()
{
    m_expanded.clear();
    refilter();
}

void TestList::recount()
{
    m_counts.fill(0);
    m_groupCounts.fill(Counts{}, m_groups.size());
    std::ranges::for_each(m_entries, [this](const Entry &entry) {
        ++m_counts.at(statusIndex(entry.status));
        if (entry.group >= 0) {
            ++m_groupCounts[entry.group].at(statusIndex(entry.status));
        }
    });
    summarize();
}

void TestList::summarize()
{
    if (!m_summary.isActive()) {
        m_summary.start();
    }
}

void TestList::setCases(QList<TestCase> cases)
{
    QList<Entry> entries;
    entries.reserve(cases.size());
    QHash<QString, qsizetype> byName;
    byName.reserve(cases.size());
    QStringList groups;
    QHash<QString, qint32> groupIndex;
    for (TestCase &test : cases) {
        Entry entry{
            .test = std::move(test),
            .message = {},
            .output = {},
            .failure = {},
            .seconds = 0.0,
            .group = -1,
            .status = TestStatus::Unknown
        };
        if (!entry.test.group.isEmpty()) {
            const auto found{groupIndex.constFind(entry.test.group)};
            entry.group = found != groupIndex.cend() ? *found : static_cast<qint32>(groups.size());
            if (found == groupIndex.cend()) {
                groupIndex.insert(entry.test.group, entry.group);
                groups.append(entry.test.group);
            }
        }
        if (const auto kept{m_byName.constFind(entry.test.name)}; kept != m_byName.cend()) {
            const Entry &before{m_entries.at(*kept)};
            entry.message = before.message;
            entry.output = before.output;
            entry.failure = before.failure;
            entry.seconds = before.seconds;
            entry.status = before.status;
        }
        byName.insert(entry.test.name, entries.size());
        entries.emplace_back(std::move(entry));
    }
    m_entries = std::move(entries);
    m_byName = std::move(byName);
    m_groups = std::move(groups);
    recount();
    refilter();
}

void TestList::clear()
{
    setCases({});
}

void TestList::setStatus(qsizetype index, TestStatus status, double seconds)
{
    Entry &entry{m_entries[index]};
    --m_counts.at(statusIndex(entry.status));
    ++m_counts.at(statusIndex(status));
    if (entry.group >= 0) {
        --m_groupCounts[entry.group].at(statusIndex(entry.status));
        ++m_groupCounts[entry.group].at(statusIndex(status));
        if (const qint32 title{m_groupRows.value(entry.group, -1)}; title >= 0) {
            const QModelIndex changed{this->index(title)};
            emit dataChanged(changed, changed, {StatusRole, FailedCountRole});
        }
    }
    entry.status = status;
    entry.seconds = seconds;
    if (const qint32 row{m_rowOf.value(index, -1)}; row >= 0) {
        const QModelIndex changed{this->index(row)};
        emit dataChanged(changed, changed, {StatusRole, SecondsRole, MessageRole});
    }
    summarize();
}

void TestList::queue(const QString &pattern)
{
    const QRegularExpression matching{pattern};
    for (qsizetype index{0}; index < m_entries.size(); ++index) {
        Entry &entry{m_entries[index]};
        if (!pattern.isEmpty() && !matching.match(entry.test.name).hasMatch()) {
            continue;
        }
        entry.message.clear();
        entry.output.clear();
        entry.failure = {};
        setStatus(index, TestStatus::Queued, 0.0);
    }
}

void TestList::progress(const TestProgress &progress)
{
    if (const auto found{m_byName.constFind(progress.name)}; found != m_byName.cend()) {
        setStatus(*found, progress.status, progress.seconds);
    }
}

void TestList::results(const QList<TestResult> &results, const QHash<QString, Place> &failures)
{
    for (const TestResult &result : results) {
        const auto found{m_byName.constFind(result.name)};
        if (found == m_byName.cend()) {
            continue;
        }
        Entry &entry{m_entries[*found]};
        // What a passing test wrote is not kept.
        const bool failed{result.status == TestStatus::Failed};
        entry.message = failed ? result.message : QString{};
        entry.output = failed ? result.output : QString{};
        entry.failure = failures.value(result.name);
        setStatus(*found, result.status, result.seconds);
    }
}

void TestList::finishRun()
{
    for (qsizetype index{0}; index < m_entries.size(); ++index) {
        if (m_entries.at(index).status == TestStatus::Queued) {
            setStatus(index, TestStatus::Unknown, 0.0);
        }
    }
    if (m_failedOnly) {
        refilter();
    }
}

QStringList TestList::failedNames() const
{
    QStringList names;
    std::ranges::for_each(m_entries, [&names](const Entry &entry) {
        if (entry.status == TestStatus::Failed) {
            names.append(entry.test.name);
        }
    });
    return names;
}

QString TestList::nameAt(qint32 row) const
{
    const Entry *const entry{entryAt(row)};
    return entry != nullptr ? entry->test.name : QString{};
}

QVariantMap TestList::failureAt(qint32 row) const
{
    const Entry *const entry{entryAt(row)};
    return entry != nullptr ? placeMap(entry->failure.file, entry->failure.line) : QVariantMap{};
}

QVariantMap TestList::definitionAt(qint32 row) const
{
    const Entry *const entry{entryAt(row)};
    if (entry == nullptr) {
        return {};
    }
    if (const auto found{m_gtestPlaces.constFind(entry->test.gtestCase)}; found != m_gtestPlaces.cend()) {
        return placeMap(found->file, found->line);
    }
    if (const QString source{m_sources.value(entry->test.program)}; !source.isEmpty()) {
        return placeMap(source, 0);
    }
    return placeMap(entry->test.file, entry->test.line);
}

QStringList TestList::namesIn(const QString &group) const
{
    QStringList names;
    std::ranges::for_each(m_entries, [&names, &group](const Entry &entry) {
        if (entry.test.group == group) {
            names.append(entry.test.name);
        }
    });
    return names;
}

QStringList TestList::gtestPrograms() const
{
    QStringList programs;
    std::ranges::for_each(m_entries, [&programs](const Entry &entry) {
        if (!entry.test.gtestCase.isEmpty() && !programs.contains(entry.test.program)) {
            programs.append(entry.test.program);
        }
    });
    return programs;
}

void TestList::setGTestPlaces(const QHash<QString, SourcePlace> &places)
{
    m_gtestPlaces.insert(places);
}

void TestList::setSources(QHash<QString, QString> sources)
{
    m_sources = std::move(sources);
}

qint32 TestList::rowNamed(const QString &name) const
{
    const auto found{m_byName.constFind(name)};
    return found != m_byName.cend() ? m_rowOf.value(*found, -1) : -1;
}

void TestList::copyName(qint32 row) const
{
    if (const Entry *const entry{entryAt(row)}; entry != nullptr) {
        QGuiApplication::clipboard()->setText(entry->test.name);
    }
}

QString TestList::outputAt(qint32 row) const
{
    const Entry *const entry{entryAt(row)};
    if (entry == nullptr) {
        return {};
    }
    return entry->message.isEmpty() ? entry->output : entry->message + u"\n\n"_s + entry->output;
}

} // namespace kode::cmake
