#include "Terminal.h"

#include <algorithm>
#include <array>

namespace kode::cmake
{

namespace
{

constexpr QChar escape{u'\x1b'};
constexpr quint32 opaque{0xff000000u};

// Readable on a light and a dark background alike (VS Code's terminal's, the yellows darker).
constexpr std::array<quint32, 16> palette{
    0x5c5c5cu,
    0xcd3131u,
    0x0dbc79u,
    0xb8a000u,
    0x2472c8u,
    0xbc3fbcu,
    0x11a8cdu,
    0xa5a5a5u,
    0x808080u,
    0xf14c4cu,
    0x23d18bu,
    0xd5b500u,
    0x3b8eeau,
    0xd670d6u,
    0x29b8dbu,
    0xe5e5e5u,
};

quint32 color256(qint32 index)
{
    if (index < 0 || index > 255) {
        return 0;
    }
    if (index < 16) {
        return opaque | palette.at(static_cast<qsizetype>(index));
    }
    if (index >= 232) {
        const auto gray{static_cast<quint32>(8 + ((index - 232) * 10))};
        return opaque | (gray << 16u) | (gray << 8u) | gray;
    }
    constexpr std::array<quint32, 6> levels{0u, 95u, 135u, 175u, 215u, 255u};
    const qint32 cube{index - 16};
    const auto level{[&levels](qint32 step) { return levels.at(static_cast<qsizetype>(step)); }};
    return opaque | (level(cube / 36) << 16u) | (level((cube / 6) % 6) << 8u) | level(cube % 6);
}

// 38/48's color at `codes[index]` on ("5;n" or "2;r;g;b"); the codes it took.
qsizetype extendedColor(const QList<qint32> &codes, qsizetype index, quint32 &color)
{
    const qint32 kind{codes.value(index, -1)};
    if (kind == 5) {
        color = color256(codes.value(index + 1, -1));
        return 2;
    }
    if (kind == 2) {
        const auto channel{[&codes, index](qsizetype offset) {
            return static_cast<quint32>(std::clamp(codes.value(index + offset, 0), 0, 255));
        }};
        color = opaque | (channel(1) << 16u) | (channel(2) << 8u) | channel(3);
        return 4;
    }
    return 0;
}

void setFlag(TerminalStyle &style, unsigned int flag, bool on)
{
    style.flags = on ? (style.flags | flag) : (style.flags & ~flag);
}

// One SGR code but 38/48's.
void apply(TerminalStyle &style, qint32 code)
{
    if (code >= 30 && code <= 37) {
        style.foreground = color256(code - 30);
    } else if (code >= 90 && code <= 97) {
        style.foreground = color256(code - 90 + 8);
    } else if (code >= 40 && code <= 47) {
        style.background = color256(code - 40);
    } else if (code >= 100 && code <= 107) {
        style.background = color256(code - 100 + 8);
    }
    switch (code) {
    case 0:
        style = {};
        break;
    case 1:
        setFlag(style, style::bold, true);
        break;
    case 2:
        setFlag(style, style::faint, true);
        break;
    case 3:
        setFlag(style, style::italic, true);
        break;
    case 4:
        setFlag(style, style::underline, true);
        break;
    case 7:
        setFlag(style, style::inverse, true);
        break;
    case 9:
        setFlag(style, style::strikeout, true);
        break;
    case 22:
        setFlag(style, style::bold | style::faint, false);
        break;
    case 23:
        setFlag(style, style::italic, false);
        break;
    case 24:
        setFlag(style, style::underline, false);
        break;
    case 27:
        setFlag(style, style::inverse, false);
        break;
    case 29:
        setFlag(style, style::strikeout, false);
        break;
    case 39:
        style.foreground = 0;
        break;
    case 49:
        style.background = 0;
        break;
    default:
        break;
    }
}

void applySgr(TerminalStyle &style, QStringView parameters)
{
    QList<qint32> codes;
    for (const QStringView code : parameters.tokenize(u';')) {
        // A colon's sub-parameters (38:2:r:g:b) read as the semicolon's.
        for (const QStringView part : code.tokenize(u':')) {
            codes.append(part.isEmpty() ? 0 : part.toInt());
        }
    }
    if (codes.isEmpty()) {
        codes.append(0);
    }
    for (qsizetype index{0}; index < codes.size(); ++index) {
        const qint32 code{codes.at(index)};
        if (code == 38 || code == 48) {
            index += extendedColor(codes, index + 1, code == 38 ? style.foreground : style.background);
            continue;
        }
        apply(style, code);
    }
}

QChar at(QStringView text, qsizetype index)
{
    return index < text.size() ? text.at(index) : QChar{};
}

// Where the escape sequence at `start` ends (past it), and SGR's parameters.
qsizetype sequenceEnd(QStringView text, qsizetype start, QStringView &sgr)
{
    const QChar kind{at(text, start + 1)};
    if (kind == u'[') {
        qsizetype end{start + 2};
        while (end < text.size() && (text.at(end).unicode() < 0x40 || text.at(end).unicode() > 0x7e)) {
            ++end;
        }
        if (end < text.size() && text.at(end) == u'm') {
            sgr = text.sliced(start + 2, end - start - 2);
        }
        return std::min(end + 1, text.size());
    }
    if (kind == u']') {
        // Up to BEL or ESC backslash.
        qsizetype end{start + 2};
        while (end < text.size() && text.at(end) != u'\a' && !(text.at(end) == escape && at(text, end + 1) == u'\\')) {
            ++end;
        }
        return std::min(end + (at(text, end) == escape ? 2 : 1), text.size());
    }
    return std::min(start + 2, text.size());
}

class Builder
{
public:
    explicit Builder(TerminalStyle &style) : m_style{&style} {}

    void character(QChar character) { m_line.text.append(character); }
    void restyle(QStringView parameters)
    {
        close();
        applySgr(*m_style, parameters);
    }
    void startOver()
    {
        m_line = {};
        m_start = 0;
    }
    StyledLine finish()
    {
        close();
        return std::move(m_line);
    }

private:
    void close()
    {
        const auto end{static_cast<qint32>(m_line.text.size())};
        if (!m_style->plain() && end > m_start) {
            m_line.runs.append(StyleRun{.style = *m_style, .start = m_start, .length = end - m_start});
        }
        m_start = end;
    }

    StyledLine m_line;
    TerminalStyle *m_style;
    qint32 m_start{0};
};

} // namespace

StyledLine styled(QStringView text, TerminalStyle &style)
{
    Builder line{style};
    for (qsizetype index{0}; index < text.size();) {
        const QChar character{text.at(index)};
        if (character == escape) {
            QStringView sgr;
            const qsizetype end{sequenceEnd(text, index, sgr)};
            if (sgr.data() != nullptr) {
                line.restyle(sgr);
            }
            index = end;
            continue;
        }
        // A carriage return before more text: the line drawn again.
        if (character == u'\r' && index + 1 < text.size() && text.at(index + 1) != u'\n') {
            line.startOver();
        } else if (character == u'\t' || character.unicode() >= 0x20) {
            line.character(character);
        }
        ++index;
    }
    return line.finish();
}

} // namespace kode::cmake
