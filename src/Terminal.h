#pragma once

#include <QList>
#include <QString>
#include <QStringView>

namespace kode::cmake
{

namespace style
{
inline constexpr unsigned int bold{1u};
inline constexpr unsigned int faint{2u};
inline constexpr unsigned int italic{4u};
inline constexpr unsigned int underline{8u};
inline constexpr unsigned int strikeout{16u};
inline constexpr unsigned int inverse{32u};
} // namespace style

// How a terminal shows what comes next, as SGR (ESC [ … m) left it: colors as
// 0xAARRGGBB, alpha 0 the default one.
struct TerminalStyle {
    quint32 foreground{0};
    quint32 background{0};
    quint32 flags{0};

    [[nodiscard]] bool plain() const noexcept { return foreground == 0 && background == 0 && flags == 0; }
    bool operator==(const TerminalStyle &) const = default;
};

// A part of a line in a style other than the default.
struct StyleRun {
    TerminalStyle style;
    qint32 start{0};
    qint32 length{0};

    bool operator==(const StyleRun &) const = default;
};

struct StyledLine {
    QString text;
    QList<StyleRun> runs;
};

// `text` as a terminal shows it: its SGR sequences into runs, starting from
// `style` and leaving it as the line ends (it carries on to the next line);
// other control sequences (cursor moves, erasing, titles) left out; a carriage
// return inside starts the line over, as a progress line redrawn.
[[nodiscard]] StyledLine styled(QStringView text, TerminalStyle &style);

} // namespace kode::cmake
