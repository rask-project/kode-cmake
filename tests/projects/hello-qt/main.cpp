#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app{argc, argv};
    QQmlApplicationEngine engine;
    QString greeting{QStringLiteral("Hello, %1!").arg(QStringLiteral(HELLO_NAME))};
#ifdef HELLO_LOUD
    greeting = greeting.toUpper();
#endif
    engine.setInitialProperties({{QStringLiteral("greeting"), greeting}, {QStringLiteral("style"), QStringLiteral(HELLO_STYLE)}});
    engine.loadFromModule("Hello", "Main");
    return engine.rootObjects().isEmpty() ? 1 : app.exec();
}
