#include <cstdio>

#include "TestFramework.h"

int main() {
    int failedCases = 0;
    for (const auto& testCase : ms::test::cases()) {
        const int before = ms::test::failures();
        std::printf("%s\n", testCase.name);
        try {
            testCase.body();
        } catch (const std::exception& error) {
            ms::test::fail(__FILE__, __LINE__, error.what());
        }
        if (ms::test::failures() != before) ++failedCases;
    }
    std::printf("%zu tests, %d failed\n", ms::test::cases().size(), failedCases);
    return failedCases == 0 ? 0 : 1;
}
