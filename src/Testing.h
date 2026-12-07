#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>

namespace kode::cmake
{

enum class TestStatus : quint8 {
    // Not run since listed.
    Unknown,
    Queued,
    Passed,
    Failed,
    // Skipped, disabled or not run (a missing executable, a fixture's failure).
    Skipped
};

// A test as `ctest --show-only=json-v1` lists it.
struct TestCase {
    // As ctest names it ("Suite.Case", "Prefix/Suite.Case/0", "my-test").
    QString name;
    // What comes before its first '.' (GoogleTest's suite), else its first label, else empty.
    QString group;
    QStringList labels;
    // Where add_test() named it (gtest_discover_tests()' cases tell none).
    QString file;
    // Its program (the command's first word); GoogleTest's case in it (--gtest_filter's).
    QString program;
    QString gtestCase;
    qint64 line{-1};
};

[[nodiscard]] QList<TestCase> testCases(const QByteArray &json);

// A place in a source, on the build's machine.
struct SourcePlace {
    QString file;
    qint64 line{-1};
};

// Where each case of a GoogleTest program is ("Suite.Case"), from its
// `--gtest_list_tests --gtest_output=json:…`.
[[nodiscard]] QHash<QString, SourcePlace> gtestPlaces(const QByteArray &json);
// What prints that JSON for a program: `sh` with these, then the program.
[[nodiscard]] QStringList gtestListShell();

// A line of a run's progress: "12/40 Test #12: name ....   Passed    0.01 sec".
struct TestProgress {
    QString name;
    double seconds{0.0};
    TestStatus status{TestStatus::Unknown};
};

[[nodiscard]] std::optional<TestProgress> testProgress(QStringView line);

// A test's result in the JUnit file a run writes (--output-junit).
struct TestResult {
    QString name;
    // A failure's message, then what the test wrote (ctest keeps only so much).
    QString message;
    QString output;
    double seconds{0.0};
    TestStatus status{TestStatus::Unknown};
};

[[nodiscard]] QList<TestResult> junitResults(const QByteArray &xml);

// A regular expression for ctest's -R matching exactly these names.
[[nodiscard]] QString exactPattern(const QStringList &names);

// The GoogleTest case around `line` of a source's text (TEST, TEST_F, TEST_P,
// TYPED_TEST…): a -R pattern for its tests, the parameterized ones included.
[[nodiscard]] std::optional<QString> testPatternAt(QStringView text, qint64 line);

} // namespace kode::cmake
