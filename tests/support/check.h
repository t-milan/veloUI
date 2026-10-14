#pragma once

// Minimal zero-dependency test harness: TEST_CASE registers, CHECK/CHECK_EQ
// record failures without aborting, runAll() returns a process exit code.

#include <iostream>
#include <vector>

namespace check {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline int runAll() {
    int failedTests = 0;
    for (const auto& test : registry()) {
        int before = failures();
        test.fn();
        bool ok = failures() == before;
        if (!ok) ++failedTests;
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << test.name << "\n";
    }
    std::cout << (registry().size() - failedTests) << "/" << registry().size() << " tests passed\n";
    return failedTests == 0 ? 0 : 1;
}

} // namespace check

#define TEST_CASE(name)                                          \
    static void name();                                          \
    static const check::Registrar name##_registrar(#name, name); \
    static void name()

#define CHECK(expr)                                                                   \
    do {                                                                              \
        if (!(expr)) {                                                                \
            ++check::failures();                                                      \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #expr ") failed\n"; \
        }                                                                             \
    } while (0)

#define CHECK_EQ(actual, expected)                                                      \
    do {                                                                                \
        const auto& a_ = (actual);                                                      \
        const auto& e_ = (expected);                                                    \
        if (!(a_ == e_)) {                                                              \
            ++check::failures();                                                        \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_EQ(" #actual ", " #expected \
                      << ") failed: got '" << a_ << "', expected '" << e_ << "'\n";     \
        }                                                                               \
    } while (0)
