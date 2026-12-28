#pragma once
// ============================================================================
// tests/synthetic/test_fixture.h — Minimal test fixture harness for synthetic
// billiards tests. Pure C++20, no Android/NDK/game dependencies.
// ============================================================================

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace zodiac {
namespace synthetic {

struct TestCase {
    const char* name;
    std::function<bool()> fn;
};

inline std::vector<TestCase>& g_tests() {
    static std::vector<TestCase> tests;
    return tests;
}

#define REGISTER_TEST(name)                                          \
    bool name();                                                     \
    struct name##_registrar {                                        \
        name##_registrar() { g_tests().push_back({#name, name}); }   \
    };                                                               \
    static name##_registrar name##_registrar_instance;               \
    bool name()

#define TEST_ASSERT(cond)                                            \
    do {                                                             \
        if (!(cond)) {                                               \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__,       \
                         __LINE__, #cond);                           \
            return false;                                            \
        }                                                            \
    } while (0)

#define TEST_ASSERT_EQ(a, b)                                         \
    do {                                                             \
        if (!((a) == (b))) {                                         \
            std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, \
                         __LINE__, #a, #b);                          \
            return false;                                            \
        }                                                            \
    } while (0)

#define TEST_ASSERT_NEAR(a, b, tol)                                  \
    do {                                                             \
        if (!ApproxEqual((a), (b), (tol))) {                         \
            std::fprintf(stderr, "FAIL %s:%d: %s near %s (tol=%g)\n",\
                         __FILE__, __LINE__, #a, #b, (tol));         \
            return false;                                            \
        }                                                            \
    } while (0)

inline int RunAllTests() {
    auto& tests = g_tests();
    int passed = 0;
    int failed = 0;

    std::printf("Zodiac synthetic billiards tests (%zu cases)\n", tests.size());

    for (auto& tc : tests) {
        bool ok = false;
        try {
            ok = tc.fn();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "EXCEPTION in %s: %s\n", tc.name, e.what());
            ok = false;
        } catch (...) {
            std::fprintf(stderr, "UNKNOWN EXCEPTION in %s\n", tc.name);
            ok = false;
        }
        if (ok) {
            std::printf("PASS %s\n", tc.name);
            ++passed;
        } else {
            std::printf("FAIL %s\n", tc.name);
            ++failed;
        }
    }

    std::printf("\nResults: %d passed, %d failed, %d total\n", passed, failed,
                passed + failed);
    return failed == 0 ? 0 : 1;
}

} // namespace synthetic
} // namespace zodiac
