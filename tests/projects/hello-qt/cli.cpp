#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char *argv[])
{
    QCoreApplication app{argc, argv};
    QTextStream out{stdout};
    out << "Hello from Qt " << qVersion() << '\n';
    for (int line{1}; line <= 3; ++line) {
        out << "line " << line << '\n';
    }
    return 0;
}
