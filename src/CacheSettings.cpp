#include "CacheSettings.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

qint32 CacheSettings::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<qint32>(m_rows.size());
}

QVariant CacheSettings::data(const QModelIndex &index, qint32 role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return {};
    }
    const Row &row{m_rows.at(index.row())};
    switch (role) {
    case NameRole:
        return row.entry.name;
    case ValueRole:
        return row.entry.value;
    case TypeRole:
        return row.entry.type;
    case HelpRole:
        return row.entry.help;
    case OptionsRole:
        return row.entry.options;
    case AdvancedRole:
        return row.entry.advanced;
    case ChangedRole:
        return row.changed;
    case UnsetRole:
        return row.unset;
    case AddedRole:
        return row.added;
    default:
        return {};
    }
}

QHash<qint32, QByteArray> CacheSettings::roleNames() const
{
    return {
        {NameRole, "name"},
        {ValueRole, "value"},
        {TypeRole, "type"},
        {HelpRole, "help"},
        {OptionsRole, "options"},
        {AdvancedRole, "advanced"},
        {ChangedRole, "changed"},
        {UnsetRole, "unset"},
        {AddedRole, "added"},
    };
}

void CacheSettings::setFilter(const QString &filter)
{
    if (filter == m_filter) {
        return;
    }
    m_filter = filter;
    emit filterChanged();
    rebuild();
}

void CacheSettings::setShowAdvanced(bool show)
{
    if (show == m_showAdvanced) {
        return;
    }
    m_showAdvanced = show;
    emit filterChanged();
    rebuild();
}

void CacheSettings::setCache(QList<CacheEntry> entries)
{
    m_entries = std::move(entries);
    m_initial = false;
    m_read = true;
    emit entriesChanged();
    rebuild();
}

void CacheSettings::clearCache()
{
    m_entries.clear();
    m_initial = false;
    m_read = false;
    emit entriesChanged();
    clearEdits();
    rebuild();
}

void CacheSettings::setInitial(const QList<CacheEdit> &entries)
{
    m_entries.clear();
    std::ranges::for_each(entries, [this](const CacheEdit &edit) {
        m_entries.append(CacheEntry{
            .name = edit.name,
            .value = edit.value,
            .type = edit.type,
            .help = {},
            .options = {},
            .advanced = false,
        });
    });
    m_initial = true;
    m_read = false;
    emit entriesChanged();
    clearEdits();
    rebuild();
}

QList<CacheEdit> CacheSettings::initialEntries() const
{
    QList<CacheEdit> entries;
    std::ranges::for_each(m_entries, [&entries](const CacheEntry &entry) {
        entries.append(CacheEdit{.name = entry.name, .type = entry.type, .value = entry.value, .unset = false});
    });
    return entries;
}

QList<CacheEdit> CacheSettings::edits() const
{
    QList<CacheEdit> edits{m_edits.values()};
    std::ranges::sort(edits, {}, &CacheEdit::name);
    return edits;
}

void CacheSettings::clearEdits()
{
    if (m_edits.isEmpty()) {
        return;
    }
    m_edits.clear();
    editsChanged();
}

void CacheSettings::setValue(const QString &name, const QString &value)
{
    const auto entry{std::ranges::find(m_entries, name, &CacheEntry::name)};
    if (m_initial) {
        if (entry != m_entries.end() && entry->value != value) {
            entry->value = value;
            rebuild();
            emit initialEdited();
        }
        return;
    }
    const auto edit{m_edits.constFind(name)};
    const QString type{edit != m_edits.cend() ? edit->type : (entry != m_entries.end() ? entry->type : u"STRING"_s)};
    // Back to the cache's value: no edit left (one added stays).
    if (entry != m_entries.end() && entry->value == value) {
        m_edits.remove(name);
    } else {
        m_edits.insert(name, CacheEdit{.name = name, .type = type, .value = value, .unset = false});
    }
    editsChanged();
}

void CacheSettings::add(const QString &name, const QString &type, const QString &value)
{
    const QString trimmed{name.trimmed()};
    if (trimmed.isEmpty()) {
        return;
    }
    const bool known{std::ranges::contains(m_entries, trimmed, &CacheEntry::name)};
    if (known || m_edits.contains(trimmed)) {
        setValue(trimmed, value);
        return;
    }
    if (m_initial) {
        m_entries.append(CacheEntry{
            .name = trimmed,
            .value = value,
            .type = type,
            .help = {},
            .options = {},
            .advanced = false,
        });
        rebuild();
        emit initialEdited();
        return;
    }
    m_edits.insert(trimmed, CacheEdit{.name = trimmed, .type = type, .value = value, .unset = false});
    editsChanged();
}

void CacheSettings::unset(const QString &name)
{
    if (m_initial) {
        if (m_entries.removeIf([&name](const CacheEntry &entry) { return entry.name == name; }) > 0) {
            rebuild();
            emit initialEdited();
        }
        return;
    }
    // One added and never applied: simply gone.
    if (!std::ranges::contains(m_entries, name, &CacheEntry::name)) {
        m_edits.remove(name);
    } else {
        m_edits.insert(name, CacheEdit{.name = name, .type = {}, .value = {}, .unset = true});
    }
    editsChanged();
}

void CacheSettings::reset(const QString &name)
{
    if (m_edits.remove(name)) {
        editsChanged();
    }
}

void CacheSettings::resetAll()
{
    clearEdits();
}

void CacheSettings::editsChanged()
{
    emit changesChanged();
    rebuild();
}

bool CacheSettings::shown(const Row &row) const
{
    const bool matches{
        m_filter.isEmpty() || row.entry.name.contains(m_filter, Qt::CaseInsensitive) ||
        row.entry.value.contains(m_filter, Qt::CaseInsensitive)
    };
    return matches && (!row.entry.advanced || m_showAdvanced || row.changed);
}

void CacheSettings::rebuild()
{
    QList<Row> rows;
    std::ranges::for_each(m_entries, [this, &rows](const CacheEntry &entry) {
        Row row{.entry = entry, .changed = false, .unset = false, .added = false};
        if (const auto edit{m_edits.constFind(entry.name)}; edit != m_edits.cend()) {
            row.changed = true;
            row.unset = edit->unset;
            if (!edit->unset) {
                row.entry.value = edit->value;
            }
        }
        if (shown(row)) {
            rows.append(std::move(row));
        }
    });
    std::ranges::for_each(edits(), [this, &rows](const CacheEdit &edit) {
        if (std::ranges::contains(m_entries, edit.name, &CacheEntry::name)) {
            return;
        }
        Row row{
            .entry =
                {.name = edit.name, .value = edit.value, .type = edit.type, .help = {}, .options = {}, .advanced = false
                },
            .changed = true,
            .unset = false,
            .added = true,
        };
        if (shown(row)) {
            rows.append(std::move(row));
        }
    });
    const bool sameNames{std::ranges::equal(
        rows,
        m_rows,
        {},
        [](const Row &row) { return row.entry.name; },
        [](const Row &row) { return row.entry.name; }
    )};
    if (!sameNames) {
        beginResetModel();
        m_rows = std::move(rows);
        endResetModel();
        return;
    }
    m_rows = std::move(rows);
    if (!m_rows.isEmpty()) {
        emit dataChanged(index(0), index(static_cast<qint32>(m_rows.size()) - 1));
    }
}

} // namespace kode::cmake
