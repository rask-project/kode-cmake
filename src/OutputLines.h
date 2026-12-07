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

    // A row's place: {file, line, column}, else empty.
    Q_INVOKABLE [[nodiscard]] QVariantMap placeAt(qint32 row) const;
    // The rows from `first` to `last` (either order) on the clipboard, a line each.
    Q_INVOKABLE void copy(qint32 first, qint32 last) const;
    [[nodiscard]] QString text(qint32 first, qint32 last) const;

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
    QTimer m_flush;
};

} // namespace kode::cmake
