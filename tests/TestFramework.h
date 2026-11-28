#ifndef METEORSHIP_TESTFRAMEWORK_H
#define METEORSHIP_TESTFRAMEWORK_H

// A very small test runner, so the tests need no extra dependency.
//   TEST(name) { CHECK(condition); }
// Every TEST in every file runs; the program returns 1 if any check failed.

#include <cstdio>
#include <functional>
#include <vector>

namespace ms::test {
    struct Case {
        const char* name;
        std::function<void()> body;
    };

    inline std::vector<Case>& cases() {
        static std::vector<Case> list;
        return list;
    }

    inline int& failures() {
        static int count = 0;
        return count;
    }

    struct Registrar {
        Registrar(const char* name, std::function<void()> body) { cases().push_back({name, std::move(body)}); }
    };

    inline void fail(const char* file, const int line, const char* expression) {
        ++failures();
        std::printf("  FAILED %s:%d: %s\n", file, line, expression);
    }
}

#define MS_TEST_CONCAT_INNER(a, b) a##b
#define MS_TEST_CONCAT(a, b) MS_TEST_CONCAT_INNER(a, b)

#define TEST(name)                                                                     \
    static void name();                                                                \
    static ::ms::test::Registrar MS_TEST_CONCAT(name, _registrar){#name, name};        \
    static void name()

#define CHECK(condition)                                                               \
    do {                                                                               \
        if (!(condition)) ::ms::test::fail(__FILE__, __LINE__, #condition);            \
    } while (false)

#define CHECK_THROWS(expression)                                                       \
    do {                                                                               \
        bool threw = false;                                                            \
        try { (void)(expression); } catch (...) { threw = true; }                      \
        if (!threw) ::ms::test::fail(__FILE__, __LINE__, "expected a throw: " #expression); \
    } while (false)

#endif //METEORSHIP_TESTFRAMEWORK_H
