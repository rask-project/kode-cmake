#include <QTest>

class SlowTest : public QObject
{
    Q_OBJECT

private slots:
    void waits();
};

// Takes a moment: the Tests page shows it queued, then its time.
void SlowTest::waits()
{
    QTest::qWait(1500);
    QVERIFY(true);
}

QTEST_GUILESS_MAIN(SlowTest)
#include "slow_test.moc"
