#include "greeter.h"

#include <QTest>

class GreeterTest : public QObject
{
    Q_OBJECT

private slots:
    void greetsByName_data();
    void greetsByName();
    void greetsNobody();
    void shouts();
};

void GreeterTest::greetsByName_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("expected");
    QTest::newRow("ada") << QStringLiteral("Ada") << QStringLiteral("Hello, Ada!");
    QTest::newRow("grace") << QStringLiteral("Grace") << QStringLiteral("Hello, Grace!");
}

void GreeterTest::greetsByName()
{
    QFETCH(QString, name);
    QFETCH(QString, expected);
    QCOMPARE(greeter::greet(name), expected);
}

void GreeterTest::greetsNobody()
{
    QCOMPARE(greeter::greet({}), QStringLiteral("Hello!"));
}

// Fails on purpose: QtTest's FAIL! and Loc: in Build Output and in the document.
void GreeterTest::shouts()
{
    QCOMPARE(greeter::greet(QStringLiteral("Linus")), QStringLiteral("HELLO, LINUS!"));
}

QTEST_GUILESS_MAIN(GreeterTest)
#include "greeter_test.moc"
