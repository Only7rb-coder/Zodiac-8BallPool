#include "test.h"

#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

std::vector<TestCase>& g_tests() {
    static std::vector<TestCase> tests;
    return tests;
}

int main() {
    auto& tests = g_tests();
    int passed = 0;
    int failed = 0;

    std::printf("Zodiac 8 Ball Pool — native unit tests (%zu cases)\n", tests.size());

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
