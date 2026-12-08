#include "OutputLines.h"

#include <QClipboard>
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

constexpr qsizetype maxLines{10000};

QColor tintOf(LineKind kind)
{
    switch (kind) {
    case LineKind::Error:
        return QColor{0xe5, 0x53, 0x4b};
    case LineKind::Warning:
        return QColor{0xe0, 0x90, 0x3a};
    case LineKind::Command:
    case LineKind::Plain:
    case LineKind::Note:
        return {};
    }
    return {};
}

QString cssColor(quint32 rgba, double alpha = 1.0)
{
    const QColor color{QColor::fromRgba(rgba)};
    return u"rgba(%1,%2,%3,%4)"_s.arg(color.red()).arg(color.green()).arg(color.blue()).arg(alpha);
}

// A terminal style as CSS.
QString cssOf(const TerminalStyle &style)
{
    quint32 foreground{style.foreground};
    quint32 background{style.background};
    if ((style.flags & style::inverse) != 0u) {
        // The defaults unknown here: a gray behind, white on it.
        std::swap(foreground, background);
        background = background != 0u ? background : 0xff808080u;
        foreground = foreground != 0u ? foreground : 0xffffffffu;
    }
    QString css;
    if ((style.flags & style::faint) != 0u) {
        css += u"color:"_s + cssColor(foreground != 0u ? foreground : 0xff808080u, 0.6) + u';';
    } else if (foreground != 0u) {
        css += u"color:"_s + cssColor(foreground) + u';';
    }
    if (background != 0u) {
        css += u"background-color:"_s + cssColor(background) + u';';
    }
    if ((style.flags & style::bold) != 0u) {
        css += u"font-weight:bold;"_s;
    }
    if ((style.flags & style::italic) != 0u) {
        css += u"font-style:italic;"_s;
    }
    const bool underline{(style.flags & style::underline) != 0u};
    const bool strikeout{(style.flags & style::strikeout) != 0u};
    if (underline || strikeout) {
        css += u"text-decoration:"_s + (underline ? u"underline "_s : QString{}) +
               (strikeout ? u"line-through"_s : QString{}) + u';';
    }
    return css;
}

// The text over [from, to) with the runs over it, as rich text; the spaces kept
// (a visual row is laid out without wrapping) and the rest escaped.
QString richSlice(const QString &text, const QList<StyleRun> &runs, qsizetype from, qsizetype to)
{
    QString rich{u"<span style=\"white-space:pre\">"_s};
    qsizetype done{from};
    for (const StyleRun &run : runs) {
        const qsizetype runStart{run.start};
        const qsizetype runEnd{runStart + run.length};
        if (runEnd <= from || runStart >= to) {
            continue;
        }
        const qsizetype start{std::max(runStart, from)};
        const qsizetype end{std::min(runEnd, to)};
        if (start > done) {
            rich += text.sliced(done, start - done).toHtmlEscaped();
        }
        rich += u"<span style=\""_s + cssOf(run.style) + u"\">"_s + text.sliced(start, end - start).toHtmlEscaped() +
                u"</span>"_s;
        done = end;
    }
    if (done < to) {
        rich += text.sliced(done, to - done).toHtmlEscaped();
    }
    return rich + u"</span>"_s;
}

} // namespace

OutputLines::OutputLines(QObject *parent) : QAbstractListModel{parent}
{
    QFont font{fontFamily()};
    font.setPixelSize(fontPixelSize());
    const QFontMetricsF metrics{font};
    m_charWidth = metrics.horizontalAdvance(u'x');
    m_lineHeight = metrics.lineSpacing();
    m_flush.setSingleShot(true);
    m_flush.setInterval(50);
    connect(&m_flush, &QTimer::timeout, this, &OutputLines::flush);
}

qint32 OutputLines::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QString OutputLines::richText(const Line &line)
{
    if (line.runs.isEmpty()) {
        return {};
    }
    return richSlice(line.text, line.runs, 0, line.text.size());
}

QVariant OutputLines::data(const QModelIndex &index, qint32 role) const
{
    if (index.row() < 0 || index.row() >= m_lines.size()) {
        return {};
    }
    const Line &line{m_lines.at(index.row())};
    switch (role) {
    case TextRole:
        return line.text;
    case RichRole:
        return richText(line);
    case TintRole:
        return tintOf(line.kind);
    case BoldRole:
        return line.kind == LineKind::Command;
    case HasPlaceRole:
        return !line.file.isEmpty();
    default:
        return {};
    }
}

QHash<qint32, QByteArray> OutputLines::roleNames() const
{
    return {
        {TextRole, "plain"},
        {RichRole, "rich"},
        {TintRole, "tint"},
        {BoldRole, "bold"},
        {HasPlaceRole, "hasPlace"},
    };
}

void OutputLines::append(
    const QString &text,
    LineKind kind,
    const QUrl &file,
    qint64 line,
    qint64 column,
    QList<StyleRun> runs
)
{
    if (m_incoming.size() >= maxLines) {
        m_incoming.removeFirst();
    }
    // One line a row.
    QString shown{text};
    shown.replace(u'\n', u' ');
    m_incoming.append(Line{
        .text = std::move(shown),
        .runs = std::move(runs),
        .file = file,
        .line = line,
        .column = column,
        .kind = kind,
    });
    if (!m_flush.isActive()) {
        m_flush.start();
    }
}

void OutputLines::flush()
{
    m_flush.stop();
    if (m_incoming.isEmpty()) {
        return;
    }
    // The oldest leave for the newest.
    if (const qsizetype excess{m_lines.size() + m_incoming.size() - maxLines}; excess > 0) {
        const qsizetype gone{std::min(excess, m_lines.size())};
        beginRemoveRows({}, 0, static_cast<qint32>(gone - 1));
        m_lines.remove(0, gone);
        endRemoveRows();
    }
    const qint32 first{count()};
    beginInsertRows({}, first, first + static_cast<qint32>(m_incoming.size()) - 1);
    m_lines.append(std::move(m_incoming));
    m_incoming = {};
    endInsertRows();
    emit countChanged();
    emit appended();
}

void OutputLines::clear()
{
    m_flush.stop();
    m_incoming.clear();
    beginResetModel();
    m_lines.clear();
    endResetModel();
    emit countChanged();
}

QVariantMap OutputLines::placeAt(qint32 row) const
{
    if (row < 0 || row >= m_lines.size() || m_lines.at(row).file.isEmpty()) {
        return {};
    }
    const Line &line{m_lines.at(row)};
    return {{u"file"_s, line.file}, {u"line"_s, line.line}, {u"column"_s, line.column}};
}

QString OutputLines::text(qint32 first, qint32 last) const
{
    const qint32 from{std::clamp(std::min(first, last), 0, count())};
    const qint32 to{std::clamp(std::max(first, last), -1, count() - 1)};
    QStringList lines;
    for (qint32 row{from}; row <= to; ++row) {
        lines.append(m_lines.at(row).text);
    }
    return lines.join(u'\n');
}

void OutputLines::copyRange(qint32 first, qint32 firstCol, qint32 last, qint32 lastCol) const
{
    const qint32 from{std::clamp(std::min(first, last), 0, count())};
    const qint32 to{std::clamp(std::max(first, last), -1, count() - 1)};
    QStringList lines;
    for (qint32 row{from}; row <= to; ++row) {
        const QString &text{m_lines.at(row).text};
        const qsizetype start{row == from ? std::clamp<qsizetype>(firstCol, 0, text.size()) : 0};
        const qsizetype end{row == to ? std::clamp<qsizetype>(lastCol, start, text.size()) : text.size()};
        lines.append(text.sliced(start, end - start));
    }
    if (const QString copied{lines.join(u'\n')}; !copied.isEmpty()) {
        QGuiApplication::clipboard()->setText(copied);
    }
}

QVariantList OutputLines::visualRows(qint32 row, qreal width) const
{
    if (row < 0 || row >= m_lines.size()) {
        return {};
    }
    const QString &text{m_lines.at(row).text};
    const qsizetype size{text.size()};
    const qsizetype maxChars{std::max<qsizetype>(1, static_cast<qsizetype>(width / m_charWidth))};
    QVariantList rows;
    qsizetype start{0};
    while (start < size) {
        qsizetype end{std::min(start + maxChars, size)};
        if (end < size) {
            // Broken at the last space before the limit; a word over the limit
            // alone is split where the row runs out.
            qsizetype space{-1};
            for (qsizetype k{end - 1}; k > start; --k) {
                if (text.at(k) == u' ') {
                    space = k;
                    break;
                }
            }
            if (space > start) {
                end = space;
            }
        }
        rows.append(QVariantMap{{u"from"_s, start}, {u"to"_s, end}});
        start = end;
        if (start < size && text.at(start) == u' ') {
            ++start;
        }
    }
    if (rows.isEmpty()) {
        rows.append(QVariantMap{{u"from"_s, 0}, {u"to"_s, 0}});
    }
    return rows;
}

QString OutputLines::richFor(qint32 row, qsizetype from, qsizetype to) const
{
    if (row < 0 || row >= m_lines.size()) {
        return {};
    }
    const Line &line{m_lines.at(row)};
    if (line.runs.isEmpty()) {
        return {};
    }
    const qsizetype start{std::clamp(from, qsizetype{0}, line.text.size())};
    const qsizetype end{std::clamp(to, start, line.text.size())};
    return richSlice(line.text, line.runs, start, end);
}

} // namespace kode::cmake
