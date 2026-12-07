#include "BuildOutput.h"

#include <QDir>
#include <QRegularExpression>

#include <utility>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

qint64 severityOf(QStringView word)
{
    if (word.contains(u"error"_s) || word == u"Error"_s) {
        return Issue::Error;
    }
    if (word.startsWith(u"warning"_s) || word.contains(u"Warning"_s)) {
        return Issue::Warning;
    }
    return Issue::Information;
}

LineKind kindOf(qint64 severity)
{
    switch (severity) {
    case Issue::Error:
        return LineKind::Error;
    case Issue::Warning:
        return LineKind::Warning;
    default:
        return LineKind::Note;
    }
}

// A message's trailing "[-Wflag]" (Clang's, GCC's: the last of "[-Werror,-Wflag]") or
// "[check]" (qmllint's) taken out as its code.
void takeCode(Issue &issue)
{
    static const QRegularExpression trailing{u"\\s*\\[([^\\[\\]\\s]+)\\]$"_s};
    const QRegularExpressionMatch match{trailing.match(issue.message)};
    if (!match.hasMatch()) {
        return;
    }
    issue.code = match.captured(1).split(u',').constLast();
    issue.message.truncate(match.capturedStart());
}

// A line of output that tells a failure without a place: ninja's FAILED, a linker's error.
bool failureLine(QStringView line)
{
    return line.startsWith(u"FAILED: "_s) || line.startsWith(u"ninja: build stopped"_s) ||
           line.startsWith(u"error: "_s) || line.contains(u": error: "_s) || line.startsWith(u"ld: "_s) ||
           line.startsWith(u"Undefined symbols"_s) || line.startsWith(u"make: *** "_s) ||
           line.startsWith(u"gmake: *** "_s) || line.startsWith(u"CMake Error"_s) ||
           line.startsWith(u"[  FAILED  ]"_s) || line.contains(u"***Failed"_s) || line.contains(u"***Exception"_s) ||
           line.contains(u"***Timeout"_s);
}

} // namespace

OutputParser::OutputParser(QString sourceFolder, QString buildFolder)
    : m_sourceFolder{std::move(sourceFolder)}
    , m_buildFolder{std::move(buildFolder)}
{}

QString OutputParser::resolve(QStringView path, bool fromSources) const
{
    const QString name{path.trimmed().toString()};
    if (name.startsWith(u'/')) {
        return QDir::cleanPath(name);
    }
    return QDir::cleanPath((fromSources ? m_sourceFolder : m_buildFolder) + u'/' + name);
}

std::optional<Issue> OutputParser::compilerIssue(QStringView line) const
{
    // Qt's tools (qmllint, qmlcachegen, moc): "Warning: file:line:col: message".
    static const QRegularExpression qt{u"^(Warning|Error|Info): (.+?):(\\d+):(?:(\\d+):)? (.*)$"_s};
    static const QRegularExpression compiler{
        u"^(.+?):(\\d+):(?:(\\d+):)? (fatal error|error|warning|note|remark): (.*)$"_s
    };
    if (const QRegularExpressionMatch match{qt.matchView(line)}; match.hasMatch()) {
        Issue issue{
            .file = resolve(match.capturedView(2), false),
            .message = match.captured(5),
            .code = {},
            .line = match.capturedView(3).toLongLong() - 1,
            .column = match.capturedView(4).isEmpty() ? -1 : match.capturedView(4).toLongLong() - 1,
            .severity = severityOf(match.capturedView(1)),
        };
        takeCode(issue);
        return issue;
    }
    const QRegularExpressionMatch match{compiler.matchView(line)};
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    Issue issue{
        .file = resolve(match.capturedView(1), false),
        .message = match.captured(5),
        .code = {},
        .line = match.capturedView(2).toLongLong() - 1,
        .column = match.capturedView(3).isEmpty() ? -1 : match.capturedView(3).toLongLong() - 1,
        .severity = severityOf(match.capturedView(4)),
    };
    takeCode(issue);
    return issue;
}

std::optional<Issue> OutputParser::msvcIssue(QStringView line) const
{
    static const QRegularExpression msvc{
        u"^(.+?)\\((\\d+)(?:,(\\d+))?\\)\\s*: (fatal error|error|warning|note) ([A-Z]+\\d+): (.*)$"_s
    };
    const QRegularExpressionMatch match{msvc.matchView(line)};
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return Issue{
        .file = resolve(match.capturedView(1), false),
        .message = match.captured(6),
        .code = match.captured(5),
        .line = match.capturedView(2).toLongLong() - 1,
        .column = match.capturedView(3).isEmpty() ? -1 : match.capturedView(3).toLongLong() - 1,
        .severity = severityOf(match.capturedView(4)),
    };
}

std::optional<Issue> OutputParser::cmakeStart(QStringView line) const
{
    static const QRegularExpression cmake{
        u"^CMake (Error|Warning|Deprecation Warning)(?: \\(dev\\))? at (.+?):(\\d+) \\((.*)\\):?$"_s
    };
    const QRegularExpressionMatch match{cmake.matchView(line)};
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return Issue{
        .file = resolve(match.capturedView(2), true),
        .message = {},
        .code = match.captured(4),
        .line = match.capturedView(3).toLongLong() - 1,
        .column = -1,
        .severity = severityOf(match.capturedView(1)),
    };
}

bool OutputParser::testLine(QStringView line, LineKind &kind, QList<Issue> &found)
{
    static const QRegularExpression gtest{u"^(.+?):(\\d+): Failure$"_s};
    static const QRegularExpression location{u"^\\s+Loc: \\[(.+)\\((\\d+)\\)\\]$"_s};
    if (m_testFailure.has_value()) {
        if (!line.trimmed().isEmpty() && !line.startsWith(u'[')) {
            m_testFailure->message += u' ' + line.trimmed().toString();
            return true;
        }
        if (std::optional<Issue> done{std::exchange(m_testFailure, std::nullopt)}; done.has_value()) {
            found.append(std::move(*done));
        }
    }
    if (const QRegularExpressionMatch match{gtest.matchView(line)}; match.hasMatch()) {
        m_testFailure = Issue{
            .file = resolve(match.capturedView(1), false),
            .message = u"Failure:"_s,
            .code = {},
            .line = match.capturedView(2).toLongLong() - 1,
            .column = -1,
            .severity = Issue::Error,
        };
        kind = LineKind::Error;
        return true;
    }
    if (line.startsWith(u"FAIL!  : "_s)) {
        m_qtFail = line.sliced(9).trimmed().toString();
        kind = LineKind::Error;
        return true;
    }
    const QRegularExpressionMatch match{location.matchView(line)};
    if (!match.hasMatch() || m_qtFail.isEmpty()) {
        return false;
    }
    found.append(Issue{
        .file = resolve(match.capturedView(1), false),
        .message = std::exchange(m_qtFail, {}),
        .code = {},
        .line = match.capturedView(2).toLongLong() - 1,
        .column = -1,
        .severity = Issue::Error,
    });
    kind = LineKind::Error;
    return true;
}

QList<Issue> OutputParser::add(QStringView line, LineKind &kind)
{
    kind = LineKind::Plain;
    QList<Issue> found;
    if (!m_open.has_value() && testLine(line, kind, found)) {
        return found;
    }
    if (m_open.has_value()) {
        // Its message: the indented lines, blank ones between its paragraphs.
        if (line.isEmpty() || line.startsWith(u' ')) {
            if (!m_inStack && !line.trimmed().isEmpty()) {
                m_open->message += (m_open->message.isEmpty() ? QString{} : u" "_s) + line.trimmed().toString();
            }
            return found;
        }
        if (line.startsWith(u"Call Stack"_s)) {
            m_inStack = true;
            return found;
        }
        if (std::optional<Issue> open{finish()}; open.has_value()) {
            found.append(std::move(*open));
        }
    }
    if (std::optional<Issue> start{cmakeStart(line)}; start.has_value()) {
        kind = kindOf(start->severity);
        m_open = std::move(start);
        m_inStack = false;
        return found;
    }
    std::optional<Issue> issue{compilerIssue(line)};
    if (!issue.has_value()) {
        issue = msvcIssue(line);
    }
    if (issue.has_value()) {
        kind = kindOf(issue->severity);
        found.append(std::move(*issue));
        return found;
    }
    if (failureLine(line)) {
        kind = LineKind::Error;
    }
    return found;
}

std::optional<Issue> OutputParser::finish()
{
    if (!m_open.has_value()) {
        return std::exchange(m_testFailure, std::nullopt);
    }
    std::optional<Issue> open{std::exchange(m_open, std::nullopt)};
    m_inStack = false;
    return open;
}

QString withoutColors(QStringView text)
{
    static const QRegularExpression colors{u"\\x1b\\[[0-9;]*[A-Za-z]"_s};
    QString plain{text.toString()};
    plain.remove(colors);
    return plain;
}

} // namespace kode::cmake
