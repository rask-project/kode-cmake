#include "Testing.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

QStringList labelsOf(const QJsonObject &test)
{
    QStringList labels;
    // Not braces: they would make an array holding the array.
    const QJsonArray properties = test[u"properties"_s].toArray();
    for (const auto &property : properties) {
        if (property[u"name"_s].toString() != u"LABELS"_s) {
            continue;
        }
        const QJsonArray values = property[u"value"_s].toArray();
        std::ranges::for_each(values, [&labels](const QJsonValue &value) { labels.append(value.toString()); });
    }
    return labels;
}

TestStatus statusNamed(QStringView word)
{
    if (word.startsWith(u"Passed")) {
        return TestStatus::Passed;
    }
    if (word.startsWith(u"Skipped") || word.startsWith(u"Not Run") || word.startsWith(u"Disabled")) {
        return TestStatus::Skipped;
    }
    return TestStatus::Failed;
}

// JUnit's <testcase status="run|fail|disabled|notrun"> and its children.
TestStatus junitStatus(QStringView status, bool failure, bool skipped)
{
    if (failure || status == u"fail") {
        return TestStatus::Failed;
    }
    if (skipped || status == u"disabled" || status == u"notrun") {
        return TestStatus::Skipped;
    }
    return TestStatus::Passed;
}

void readCase(QXmlStreamReader &reader, TestResult &result)
{
    bool failure{false};
    bool skipped{false};
    const QString status{reader.attributes().value(u"status"_s).toString()};
    while (reader.readNextStartElement()) {
        const QStringView element{reader.name()};
        if (element == u"failure" || element == u"error") {
            failure = true;
            result.message = reader.attributes().value(u"message"_s).toString();
            reader.skipCurrentElement();
        } else if (element == u"skipped") {
            skipped = true;
            reader.skipCurrentElement();
        } else if (element == u"system-out") {
            result.output = reader.readElementText();
        } else {
            reader.skipCurrentElement();
        }
    }
    result.status = junitStatus(status, failure, skipped);
}

QString withoutDisabled(const QString &name)
{
    return name.startsWith(u"DISABLED_"_s) ? name.sliced(9) : name;
}

} // namespace

QList<TestCase> testCases(const QByteArray &json)
{
    const QJsonObject root{QJsonDocument::fromJson(json).object()};
    const QJsonObject graph{root[u"backtraceGraph"_s].toObject()};
    const QJsonArray files = graph[u"files"_s].toArray();
    const QJsonArray nodes = graph[u"nodes"_s].toArray();
    const QJsonArray tests = root[u"tests"_s].toArray();
    QList<TestCase> found;
    found.reserve(tests.size());
    for (const auto &value : tests) {
        const QJsonObject test{value.toObject()};
        TestCase each{
            .name = test[u"name"_s].toString(),
            .group = {},
            .labels = labelsOf(test),
            .file = {},
            .program = {},
            .gtestCase = {},
            .line = -1,
        };
        if (each.name.isEmpty()) {
            continue;
        }
        const QJsonArray command = test[u"command"_s].toArray();
        each.program = command.at(0).toString();
        for (const auto &word : command) {
            if (const QString text{word.toString()}; text.startsWith(u"--gtest_filter="_s)) {
                each.gtestCase = text.sliced(15);
            }
        }
        if (const qint32 node{test[u"backtrace"_s].toInt(-1)}; node >= 0 && node < nodes.size()) {
            const QJsonObject at{nodes.at(node).toObject()};
            each.file = files.at(at[u"file"_s].toInt(-1)).toString();
            each.line = at[u"line"_s].toInteger(0) - 1;
        }
        const qsizetype dot{each.name.indexOf(u'.')};
        each.group = dot > 0 ? each.name.left(dot) : each.labels.value(0);
        found.emplace_back(std::move(each));
    }
    return found;
}

QHash<QString, SourcePlace> gtestPlaces(const QByteArray &json)
{
    QHash<QString, SourcePlace> places;
    const QJsonArray suites = QJsonDocument::fromJson(json)[u"testsuites"_s].toArray();
    for (const auto &suite : suites) {
        const QString name{suite[u"name"_s].toString()};
        const QJsonArray cases = suite[u"testsuite"_s].toArray();
        for (const auto &each : cases) {
            places.insert(
                name + u'.' + each[u"name"_s].toString(),
                {.file = each[u"file"_s].toString(), .line = each[u"line"_s].toInteger(0) - 1}
            );
        }
    }
    return places;
}

QStringList gtestListShell()
{
    return {
        u"-c"_s,
        u"f=$(mktemp) || exit 1; \"$0\" --gtest_list_tests --gtest_output=json:\"$f\" >/dev/null 2>&1; "
        "cat \"$f\"; rm -f \"$f\""_s,
    };
}

std::optional<TestProgress> testProgress(QStringView line)
{
    static const QRegularExpression progress{
        u"^\\s*\\d+/\\d+\\s+Test\\s+#\\d+:\\s+(.+?)\\s+\\.+\\s*(?:\\*{3})?(.+?)\\s+([0-9.]+)\\s+sec\\s*$"_s
    };
    const QRegularExpressionMatch match{progress.matchView(line)};
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return TestProgress{
        .name = match.captured(1),
        .seconds = match.capturedView(3).toDouble(),
        .status = statusNamed(match.capturedView(2)),
    };
}

QList<TestResult> junitResults(const QByteArray &xml)
{
    QList<TestResult> results;
    QXmlStreamReader reader{xml};
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement || reader.name() != u"testcase") {
            continue;
        }
        TestResult result{
            .name = reader.attributes().value(u"name"_s).toString(),
            .message = {},
            .output = {},
            .seconds = reader.attributes().value(u"time"_s).toDouble(),
            .status = TestStatus::Unknown,
        };
        readCase(reader, result);
        results.emplace_back(std::move(result));
    }
    return results;
}

QString exactPattern(const QStringList &names)
{
    QStringList escaped;
    std::ranges::transform(names, std::back_inserter(escaped), [](const QString &name) {
        return QRegularExpression::escape(name);
    });
    return u"^("_s + escaped.join(u'|') + u")$"_s;
}

std::optional<QString> testPatternAt(QStringView text, qint64 line)
{
    static const QRegularExpression test{
        u"^\\s*(?:TYPED_TEST_P|TYPED_TEST|TEST_P|TEST_F|TEST|GTEST_TEST)\\s*\\(\\s*(\\w+)\\s*,\\s*(\\w+)\\s*\\)"_s,
        QRegularExpression::MultilineOption
    };
    // The last case starting at or above the line's end.
    qsizetype end{-1};
    for (qint64 counted{0}; counted <= line; ++counted) {
        end = text.indexOf(u'\n', end + 1);
        if (end < 0) {
            break;
        }
    }
    const QStringView above{end < 0 ? text : text.first(end)};
    std::optional<QString> found;
    QRegularExpressionMatchIterator matches{test.globalMatchView(above)};
    while (matches.hasNext()) {
        const QRegularExpressionMatch match{matches.next()};
        // Parameterized and typed ones: "Prefix/Suite.Case/param", "Suite/0.Case"; a disabled
        // one is listed without its DISABLED_.
        found = u"(^|/)(DISABLED_)?"_s + QRegularExpression::escape(withoutDisabled(match.captured(1))) +
                u"(/\\w+)?\\.(DISABLED_)?"_s + QRegularExpression::escape(withoutDisabled(match.captured(2))) +
                u"(/|$)"_s;
    }
    return found;
}

} // namespace kode::cmake
