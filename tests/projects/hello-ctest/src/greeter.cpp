#include "greeter.h"

namespace greeter
{

QString greet(const QString &name)
{
    return name.isEmpty() ? QStringLiteral("Hello!") : QStringLiteral("Hello, %1!").arg(name);
}

} // namespace greeter
