#pragma once

// Minimal dependency-free test harness.
//
// Rationale: the project targets a ₹0 budget and must not quietly add
// dependencies. A ~100 line registrar gives us everything Phase 0 needs:
// named tests, per-check failure output, and a non-zero exit code on failure.
//
// Usage:
//   LD_TEST(my_thing_works) {
//       CHECK(1 + 1 == 2);
//   }

#include <cstdio>
#include <string>
#include <vector>

namespace ldtest {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& checkCount() {
    static int n = 0;
    return n;
}

inline int& failureCount() {
    static int n = 0;
    return n;
}

inline const char*& currentTest() {
    static const char* name = "";
    return name;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline void reportFailure(const char* expr, const char* file, int line) {
    ++failureCount();
    std::printf("  FAIL  %s:%d  [%s]  %s\n", file, line, currentTest(), expr);
}

inline void checkImpl(bool condition, const char* expr, const char* file, int line) {
    ++checkCount();
    if (!condition) {
        reportFailure(expr, file, line);
    }
}

inline int runAll() {
    std::printf("running %zu test cases\n\n", registry().size());
    for (const TestCase& tc : registry()) {
        currentTest() = tc.name;
        std::printf("TEST  %s\n", tc.name);
        tc.fn();
    }
    std::printf("\n%d checks, %d failures\n", checkCount(), failureCount());
    if (failureCount() != 0) {
        std::printf("RESULT: FAIL\n");
        return 1;
    }
    std::printf("RESULT: PASS\n");
    return 0;
}

}  // namespace ldtest

#define LD_TEST(name)                                                        \
    static void name();                                                      \
    static ::ldtest::Registrar name##_registrar(#name, &name);               \
    static void name()

#define CHECK(expr) ::ldtest::checkImpl(static_cast<bool>(expr), #expr, __FILE__, __LINE__)

#define CHECK_EQ(a, b) \
    ::ldtest::checkImpl((a) == (b), #a " == " #b, __FILE__, __LINE__)
