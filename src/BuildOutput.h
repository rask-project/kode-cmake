#pragma once

#include <QList>
#include <QString>
#include <QStringView>

#include <optional>

namespace kode::cmake
{

// A problem a build told, in a file: the Language Server Protocol's severities.
struct Issue {
    static constexpr qint64 Error{1};
    static constexpr qint64 Warning{2};
    static constexpr qint64 Information{3};

    // Its path on the build's machine, absolute.
    QString file;
    QString message;
    // The compiler's flag or code ("-Wunused-variable", "C2065"); empty: none.
    QString code;
    // 0-based; column -1: none told.
    qint64 line{0};
    qint64 column{-1};
    qint64 severity{Error};
};

// A line of a build's output, as shown; Command: what the plugin ran.
enum class LineKind : quint8 {
    Plain,
    Error,
    Warning,
    Note,
    Command
};

// Reads a configure's or a build's output line by line into issues: GCC's and
// Clang's (`file:line:col: error: …`), MSVC's (`file(line,col): error C2065:
// …`), CMake's (`CMake Error at file:line (command):` and the indented lines
// under it), Qt's tools' (`Warning: file:line:col: …`) and tests' failures:
// GoogleTest's (`file:line: Failure` and the lines under it) and QtTest's
// (`FAIL!  : …`, then `Loc: [file(line)]`). Relative paths are the build
// folder's (the compiler runs there), CMake's the sources'.
class OutputParser
{
public:
    OutputParser(QString sourceFolder, QString buildFolder);

    // The issues `line` completes (a CMake message completes at the first
    // line not under it); `kind` how to show the line.
    [[nodiscard]] QList<Issue> add(QStringView line, LineKind &kind);
    // At the output's end: the CMake message still open.
    [[nodiscard]] std::optional<Issue> finish();

private:
    [[nodiscard]] QString resolve(QStringView path, bool fromSources) const;
    [[nodiscard]] std::optional<Issue> compilerIssue(QStringView line) const;
    [[nodiscard]] std::optional<Issue> msvcIssue(QStringView line) const;
    [[nodiscard]] std::optional<Issue> cmakeStart(QStringView line) const;
    // A test's failure the line starts or ends (GoogleTest's ends at a blank or "[…]" line).
    [[nodiscard]] bool testLine(QStringView line, LineKind &kind, QList<Issue> &found);

    QString m_sourceFolder;
    QString m_buildFolder;
    // A CMake message being read: its lines follow, indented (its call stack
    // after them, left out).
    std::optional<Issue> m_open;
    // A GoogleTest failure being read; QtTest's last FAIL!'s message, until its Loc.
    std::optional<Issue> m_testFailure;
    QString m_qtFail;
    bool m_inStack{false};
};

// `text` without terminal colors (ESC [ … m).
[[nodiscard]] QString withoutColors(QStringView text);

} // namespace kode::cmake
