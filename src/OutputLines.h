#pragma once

#include "BuildOutput.h"
#include "Terminal.h"

#include <QAbstractListModel>
#include <QList>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

namespace kode::cmake
{

// A project's output (the Output page): what it ran, then each line the
// program wrote; a line telling an issue has its place. The newest 10 000, a
// row each: the page lays out only the rows in view (a TextEdit lays out
// every line, ~9 KB each). What came in the last 50 ms is added at once.
class OutputLines : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("A Project's")
    Q_PROPERTY(qint32 count READ count NOTIFY countChanged)
    // The page's font and its metrics: the rows are monospaced, so a character
    // sits at a multiple of charWidth and a line at a multiple of lineHeight.
    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)
    Q_PROPERTY(qint32 fontPixelSize READ fontPixelSize CONSTANT)
    Q_PROPERTY(qreal charWidth READ charWidth CONSTANT)
    Q_PROPERTY(qreal lineHeight READ lineHeight CONSTANT)
public:
    enum Role : quint16 {
        TextRole = Qt::UserRole + 1,
        // The line with its terminal styles as rich text; empty: none (the text, plain).
        RichRole,
        // The kind's color (an error's, a warning's; invalid: the page's), a command's bold.
        TintRole,
        BoldRole,
        HasPlaceRole
    };
    Q_ENUM(Role)

    explicit OutputLines(QObject *parent = nullptr);

    [[nodiscard]] qint32 rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, qint32 role) const override;
    [[nodiscard]] QHash<qint32, QByteArray> roleNames() const override;
    [[nodiscard]] qint32 count() const noexcept { return static_cast<qint32>(m_lines.size()); }

    // `file` empty: no place; `runs`: the terminal's styles over the kind's.
    void append(
        const QString &text,
        LineKind kind,
        const QUrl &file = {},
        qint64 line = -1,
        qint64 column = -1,
        QList<StyleRun> runs = {}
    );
    Q_INVOKABLE void clear();
    // The lines come in added now (the page asks before reading them).
    Q_INVOKABLE void flush();

    [[nodiscard]] QString fontFamily() const noexcept { return QStringLiteral("Menlo"); }
    [[nodiscard]] qint32 fontPixelSize() const noexcept { return 11; }
    [[nodiscard]] qreal charWidth() const noexcept { return m_charWidth; }
    [[nodiscard]] qreal lineHeight() const noexcept { return m_lineHeight; }

    // A row's place: {file, line, column}, else empty.
    Q_INVOKABLE [[nodiscard]] QVariantMap placeAt(qint32 row) const;
    // The selection from (first, firstCol) to (last, lastCol) on the clipboard,
    // a line each, the edge rows sliced to their columns.
    Q_INVOKABLE void copyRange(qint32 first, qint32 firstCol, qint32 last, qint32 lastCol) const;
    Q_INVOKABLE [[nodiscard]] QString text(qint32 first, qint32 last) const;

    // The visual rows of a row at a width, as {from, to} character ranges: the
    // word wrap the page lays out its rows by, a word over the width split.
    // One row of one character when the row is empty.
    Q_INVOKABLE [[nodiscard]] QVariantList visualRows(qint32 row, qreal width) const;
    // The line's styles over [from, to) as rich text; empty: none (the text, plain).
    Q_INVOKABLE [[nodiscard]] QString richFor(qint32 row, qsizetype from, qsizetype to) const;

signals:
    void countChanged();
    // Lines were added at the end (the page follows them).
    void appended();

private:
    struct Line {
        QString text;
        QList<StyleRun> runs;
        QUrl file;
        qint64 line{-1};
        qint64 column{-1};
        LineKind kind{LineKind::Plain};
    };

    [[nodiscard]] static QString richText(const Line &line);

    QList<Line> m_lines;
    // Not in the model yet.
    QList<Line> m_incoming;
    qreal m_charWidth{0};
    qreal m_lineHeight{0};
    QTimer m_flush;
};

} // namespace kode::cmake
