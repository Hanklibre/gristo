#include "TestFramework.h"

#include <algorithm>
#include <cstdlib>

// With `part parts` it runs every parts-th test: the suite in parallel pieces.
int main(int argc, char** argv)
{
    const int part = argc > 2 ? std::atoi(argv[1]) : 0, parts = argc > 2 ? std::max(1, std::atoi(argv[2])) : 1;
    int index = 0, ran = 0;
    int failedTests = 0;
    for (const auto& t : gt::registry())
    {
        if (index++ % parts != part)
            continue;
        ++ran;
        const int before = gt::failures();
        t.fn();
        const bool ok = gt::failures() == before;
        failedTests += ok ? 0 : 1;
        std::cout << (ok ? "[ ok ] " : "[FAIL] ") << t.name << "\n";
    }
    std::cout << "\n" << ran - failedTests << "/" << ran
              << " tests passed\n";
    return failedTests == 0 ? 0 : 1;
}
