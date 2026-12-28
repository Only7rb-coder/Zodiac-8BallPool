#include "test.h"

#include <chrono>
#include <mutex>
#include <thread>

#include "zodiac/diagnostic.h"

REGISTER_TEST(diagnostic_state_names) {
    TEST_ASSERT(std::strcmp(zodiac::DiagnosticStateName(zodiac::DiagnosticState::kActive),
                            "ACTIVE") == 0);
    TEST_ASSERT(std::strcmp(zodiac::DiagnosticStateName(zodiac::DiagnosticState::kFailed),
                            "FAILED") == 0);
    TEST_ASSERT(std::strcmp(zodiac::DiagnosticStateName(zodiac::DiagnosticState::kNotCompiled),
                            "NOT_COMPILED") == 0);
    return true;
}

REGISTER_TEST(diagnostic_register_and_snapshot) {
    auto& registry = zodiac::DiagnosticRegistry::Instance();
    std::size_t id = registry.RegisterComponent("test_component",
                                                zodiac::DiagnosticState::kActive,
                                                "1.0");
    auto snap = registry.Snapshot(id);
    TEST_ASSERT(snap.name == "test_component");
    TEST_ASSERT(snap.compilation == zodiac::DiagnosticState::kActive);
    TEST_ASSERT(snap.version == "1.0");
    TEST_ASSERT(snap.initialization == zodiac::DiagnosticState::kNotInitialized);
    TEST_ASSERT(snap.runtime == zodiac::DiagnosticState::kNotInitialized);
    return true;
}

REGISTER_TEST(diagnostic_initialization_transition) {
    auto& registry = zodiac::DiagnosticRegistry::Instance();
    std::size_t id = registry.RegisterComponent("init_component",
                                                zodiac::DiagnosticState::kActive);
    registry.SetInitialization(id, zodiac::DiagnosticState::kInitializing,
                               std::chrono::steady_clock::duration::zero());
    auto s1 = registry.Snapshot(id);
    TEST_ASSERT(s1.initialization == zodiac::DiagnosticState::kInitializing);

    registry.SetInitialization(id, zodiac::DiagnosticState::kActive,
                               std::chrono::milliseconds(25));
    auto s2 = registry.Snapshot(id);
    TEST_ASSERT(s2.initialization == zodiac::DiagnosticState::kActive);
    TEST_ASSERT(s2.init_duration.count() != 0);
    return true;
}

REGISTER_TEST(diagnostic_runtime_transition_and_error) {
    auto& registry = zodiac::DiagnosticRegistry::Instance();
    std::size_t id = registry.RegisterComponent("runtime_component",
                                                zodiac::DiagnosticState::kActive);
    registry.SetRuntime(id, zodiac::DiagnosticState::kActive, true,
                        "first frame rendered", {});
    auto s1 = registry.Snapshot(id);
    TEST_ASSERT(s1.runtime == zodiac::DiagnosticState::kActive);
    TEST_ASSERT(s1.runtime_healthy);
    TEST_ASSERT(s1.last_successful_operation == "first frame rendered");
    TEST_ASSERT(s1.last_error.empty());

    registry.RecordError(id, "xhook refresh failed");
    auto s2 = registry.Snapshot(id);
    TEST_ASSERT(s2.runtime == zodiac::DiagnosticState::kFailed);
    TEST_ASSERT(!s2.runtime_healthy);
    TEST_ASSERT(s2.last_error == "xhook refresh failed");

    registry.RecordSuccess(id, "recovered");
    auto s3 = registry.Snapshot(id);
    TEST_ASSERT(s3.last_successful_operation == "recovered");
    return true;
}

REGISTER_TEST(diagnostic_invalid_id) {
    auto& registry = zodiac::DiagnosticRegistry::Instance();
    auto snap = registry.Snapshot(999999);
    TEST_ASSERT(snap.name.empty());
    TEST_ASSERT(registry.OverallHealth() == false);
    registry.SetOverallHealth(true);
    TEST_ASSERT(registry.OverallHealth() == true);
    return true;
}

REGISTER_TEST(diagnostic_thread_safety) {
    auto& registry = zodiac::DiagnosticRegistry::Instance();
    std::size_t id = registry.RegisterComponent("ts_component",
                                                zodiac::DiagnosticState::kActive);

    std::mutex print_mutex;
    bool ok = true;
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&registry, id, &ok, &print_mutex]() {
            for (int i = 0; i < 50; ++i) {
                registry.SetRuntime(id, zodiac::DiagnosticState::kActive, true,
                                    "heartbeat", {});
                auto s = registry.Snapshot(id);
                if (s.runtime != zodiac::DiagnosticState::kActive) {
                    std::lock_guard<std::mutex> lock(print_mutex);
                    ok = false;
                }
            }
        });
    }
    for (auto& th : threads) th.join();
    TEST_ASSERT(ok);
    return true;
}

REGISTER_TEST(diagnostic_render_text_nonempty) {
    auto& registry = zodiac::DiagnosticRegistry::Instance();
    registry.RegisterComponent("render_component",
                               zodiac::DiagnosticState::kActive);
    std::string compact = registry.RenderCompactText();
    std::string full = registry.RenderFullText();
    TEST_ASSERT(!compact.empty());
    TEST_ASSERT(!full.empty());
    TEST_ASSERT(compact.find("render_component") != std::string::npos);
    TEST_ASSERT(full.find("render_component") != std::string::npos);
    return true;
}
