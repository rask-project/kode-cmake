// Project's tests: ctest's list, its runs and their results.

#include "Commands.h"
#include "Project.h"
#include "Projects.h"

#include <Kode/Sdk/Files.h>

using namespace Qt::StringLiterals;

namespace kode::cmake
{

namespace
{

// The JUnit file a run writes, in the build folder.
QString junitOf(const QString &build)
{
    return build + u"/.kode-tests.xml"_s;
}

} // namespace

QString Project::testPreset() const
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || configuration->preset.isEmpty()) {
        return {};
    }
    const auto found{std::ranges::find(m_testPresets, configuration->preset, &TestPreset::configurePreset)};
    return found != m_testPresets.cend() ? found->name : QString{};
}

// ctest's arguments for the configuration: its test preset (its environment
// and filters), else its build folder.
QStringList Project::ctestWhere() const
{
    if (const QString preset{testPreset()}; !preset.isEmpty()) {
        return {u"--preset"_s, preset};
    }
    const Configuration *const configuration{chosen()};
    return {u"--test-dir"_s, configuration != nullptr ? configuration->build : root()};
}

void Project::listTests()
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr || !configuration->configured || m_testLister.isRunning()) {
        return;
    }
    m_testLister.setFolder(m_folder);
    m_testLister.setEnvironment(processEnvironment());
    if (!prepare(
            m_testLister,
            listShell() + QStringList{u"ctest"_s} + ctestWhere() + QStringList{u"--show-only=json-v1"_s},
            false
        )) {
        return;
    }
    m_tests.setListing(true);
    m_testLister.start();
}

void Project::testsListed()
{
    m_tests.setListing(false);
    if (m_testLister.exitCode() != 0) {
        return;
    }
    m_tests.setCases(testCases(m_testLister.readAll()));
    const bool idle{m_gtestPrograms.isEmpty()};
    m_gtestPrograms = m_tests.gtestPrograms();
    if (idle && !m_gtestLister.isRunning()) {
        listNextGTest();
    }
}

void Project::listNextGTest()
{
    if (m_gtestPrograms.isEmpty()) {
        return;
    }
    m_gtestLister.setFolder(m_folder);
    m_gtestLister.setEnvironment(processEnvironment());
    if (!prepare(m_gtestLister, gtestListShell() + QStringList{m_gtestPrograms.takeFirst()}, false)) {
        return;
    }
    m_gtestLister.start();
}

void Project::runGroup(const QString &group)
{
    if (const QStringList names{m_tests.namesIn(group)}; !names.isEmpty()) {
        runTestsMatching(exactPattern(names));
    }
}

void Project::runTests()
{
    runTestsMatching({});
}

void Project::runFailedTests()
{
    const QStringList failed{m_tests.failedNames()};
    if (failed.isEmpty()) {
        m_output.append(tr("No test failed in the last run."), LineKind::Note);
        return;
    }
    runTestsMatching(exactPattern(failed));
}

void Project::runTestAt(const QString &text, qint64 line)
{
    const std::optional<QString> pattern{testPatternAt(text, line)};
    if (!pattern.has_value()) {
        m_output.append(tr("No GoogleTest test (TEST, TEST_F, TEST_P…) at the cursor."), LineKind::Note);
        emit started();
        return;
    }
    runTestsMatching(*pattern);
}

void Project::runTestsMatching(const QString &pattern)
{
    if (!m_task.isEmpty() || chosen() == nullptr) {
        return;
    }
    if (!m_projects->buildBeforeTest()) {
        startTests(pattern);
        return;
    }
    buildThen([this, pattern](bool built) {
        if (built) {
            startTests(pattern);
        }
    });
}

void Project::startTests(const QString &pattern)
{
    const Configuration *const configuration{chosen()};
    if (configuration == nullptr) {
        return;
    }
    QStringList arguments{testCommand() + ctestWhere()};
    arguments << u"--output-on-failure"_s << u"--output-junit"_s << junitOf(configuration->build);
    if (!pattern.isEmpty()) {
        arguments << u"-R"_s << pattern;
    }
    m_tests.queue(pattern);
    startTask(u"test"_s, arguments, {});
}

void Project::readTestResults(const QString &build)
{
    sdk::Files::read(urlOf(junitOf(build)), this, [this, build](const std::expected<QByteArray, QString> &read) {
        const QList<TestResult> results{read.has_value() ? junitResults(*read) : QList<TestResult>{}};
        // Where each failed: the first issue in what it wrote.
        QHash<QString, TestList::Place> failures;
        for (const TestResult &result : results) {
            if (result.status != TestStatus::Failed) {
                continue;
            }
            OutputParser parser{root(), build};
            QList<Issue> issues;
            for (const QStringView line : QStringView{result.output}.tokenize(u'\n')) {
                LineKind kind{LineKind::Plain};
                issues.append(parser.add(line, kind));
                if (!issues.isEmpty()) {
                    break;
                }
            }
            if (const std::optional<Issue> open{parser.finish()}; issues.isEmpty() && open.has_value()) {
                issues.append(*open);
            }
            if (!issues.isEmpty()) {
                failures.insert(result.name, {.file = issues.constFirst().file, .line = issues.constFirst().line});
            }
        }
        m_tests.results(results, failures);
        m_tests.finishRun();
    });
}

} // namespace kode::cmake
