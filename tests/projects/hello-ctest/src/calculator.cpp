#include "calculator.h"

namespace calculator
{

int add(int a, int b)
{
    return a + b;
}

int divide(int a, int b)
{
    return b == 0 ? 0 : a / b;
}

bool isPrime(int n)
{
    if (n < 2) {
        return false;
    }
    for (int d{2}; d * d <= n; ++d) {
        if (n % d == 0) {
            return false;
        }
    }
    return true;
}

} // namespace calculator
