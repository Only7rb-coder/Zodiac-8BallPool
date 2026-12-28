#pragma once
// ============================================================================
// tests/native/test.h — Minimal host test framework for Zodiac 8 Ball Pool.
//
// Compiles with host clang++ on Linux (no Android NDK required) so CI can run
// pure-C++ logic tests for memory safety, diagnostics, and math utilities.
// ============================================================================

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

struct TestCase {
    const char* name;
    std::function<bool()> fn;
};

std::vector<TestCase>& g_tests();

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
