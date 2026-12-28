#include "zodiac/synthetic_test.h"

#include "billiards_math.h"

#include "zodiac/diagnostic.h"
#include "zodiac/memory.h"

#include <android/log.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#ifndef ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_DIAGNOSTIC_LOGGING 0
#endif
#if ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_SYNTH_DIAG(...) \
    __android_log_print(ANDROID_LOG_INFO, "ZodiacSynth", __VA_ARGS__)
#else
#define ZODIAC_SYNTH_DIAG(...) ((void)0)
#endif

namespace zodiac {

namespace {

using namespace zodiac::synthetic;

// Stable component indices captured at registration.
std::size_t g_comp_base = 0;
std::size_t g_comp_game_manager = 0;
std::size_t g_comp_table = 0;
std::size_t g_comp_ball = 0;
std::size_t g_comp_visual_cue = 0;
std::atomic<bool> g_registered{false};
std::atomic<bool> g_tests_passed{false};

// ---------------------------------------------------------------------------
// Individual fixture test runners. Each validates its own inputs, runs
// synthetic billiards math, and reports pass/fail without touching game memory.
// ---------------------------------------------------------------------------

bool RunBaseFixtureTests() {
    // Synthetic ELF / base validation: verify that checked-read guards reject
    // invalid addresses and accept valid synthetic ones.
    int probe = 12345;
    const ptr addr = reinterpret_cast<ptr>(&probe);

    // Valid read succeeds.
    const int value = mem_read_checked<int>(addr, -1);
    if (value != 12345) return false;

    // Invalid (null) read fails closed.
    const int bad = mem_read_checked<int>(0, -7);
    if (bad != -7) return false;

    // Alignment check.
    if (!IsAligned<int>(addr)) return false;
    if (IsAligned<int>(addr + 1)) return false;

    // Overflow-safe address arithmetic rejects overflow.
    ptr result = 0;
    if (CheckedAddressAdd(UINTPTR_MAX, 1, &result)) return false;
    if (!CheckedAddressAdd(addr, 0, &result)) return false;

    ZODIAC_SYNTH_DIAG("base fixture: checked-read / alignment / overflow guards pass");
    return true;
}

bool RunGameManagerFixtureTests() {
    // Synthetic pointer readability: validate that a synthetic pointer is
    // non-null, aligned, and within a readable range — mirroring the real
    // GameManager pointer probe but against synthetic data.
    int synthetic_manager = 42;
    const ptr manager_addr = reinterpret_cast<ptr>(&synthetic_manager);

    if (manager_addr < 4096) return false;
    if ((manager_addr % alignof(ptr)) != 0) return false;

    ptr read_value = 0;
    const bool readable = read_checked_memory(
        manager_addr, &read_value, sizeof(read_value));
    if (!readable) return false;
    if (read_value != 42) return false;

    ZODIAC_SYNTH_DIAG("game_manager fixture: synthetic pointer readability passes");
    return true;
}

bool RunTableFixtureTests() {
    // Synthetic table collision math: ball vs cushion sweep.
    const Vec2 cushion_p0(0.0, 0.0);
    const Vec2 cushion_p1(200.0, 0.0);
    const Vec2 ball_pos(100.0, 30.0);
    const Vec2 ball_vel(0.0, -10.0);

    const CushionCollision col =
        SweptBallCushion(ball_pos, ball_vel, cushion_p0, cushion_p1);
    if (!col.colliding) return false;
    if (col.time_of_impact < 0.0) return false;
    if (!IsFinite(col.normal)) return false;
    if (!IsFinite(col.point)) return false;

    // Ball moving away must not collide.
    const CushionCollision no_col =
        SweptBallCushion(ball_pos, Vec2(0.0, 10.0), cushion_p0, cushion_p1);
    if (no_col.colliding) return false;

    ZODIAC_SYNTH_DIAG("table fixture: synthetic cushion collision math passes");
    return true;
}

bool RunBallFixtureTests() {
    // Synthetic ball collection math: swept ball-ball collision.
    const Vec2 posA(0.0, 0.0);
    const Vec2 velA(10.0, 0.0);
    const Vec2 posB(100.0, 0.0);
    const Vec2 velB(-10.0, 0.0);

    const BallCollision col = SweptBallBall(posA, velA, posB, velB);
    if (!col.colliding) return false;
    if (col.time_of_impact < 0.0) return false;
    if (!IsFinite(col.normal)) return false;

    // Equal-mass elastic resolution.
    Vec2 vA = velA;
    Vec2 vB = velB;
    ResolveBallCollision(vA, vB, col.normal);
    // After head-on equal-mass collision, A stops and B takes A's velocity.
    if (!ApproxEqual(vA.x, 0.0, kEpsilon)) return false;
    if (!ApproxEqual(vB.x, 10.0, kEpsilon)) return false;

    // NaN input fails closed.
    const BallCollision bad = SweptBallBall(
        Vec2(NAN, 0.0), Vec2(1.0, 0.0), Vec2(100.0, 0.0), Vec2(0.0, 0.0));
    if (bad.colliding) return false;

    ZODIAC_SYNTH_DIAG("ball fixture: synthetic ball collision math passes");
    return true;
}

bool RunVisualCueFixtureTests() {
    // Synthetic cue / aim math: compute aim direction and projected endpoint.
    const Vec2 cue_pos(0.0, 0.0);
    const Vec2 target_pos(100.0, 0.0);

    const AimResult aim = ComputeAim(cue_pos, target_pos, 50.0);
    if (!aim.valid) return false;
    if (!ApproxEqual(aim.direction.x, 1.0, kEpsilon)) return false;
    if (!ApproxEqual(aim.endpoint.x, 50.0, kEpsilon)) return false;

    // Coincident cue/target must be rejected.
    const AimResult degenerate = ComputeAim(
        Vec2(50.0, 50.0), Vec2(50.0, 50.0), 100.0);
    if (degenerate.valid) return false;

    // Position prediction under friction decays but stays positive.
    const Vec2 predicted = PredictPosition(
        Vec2(0.0, 0.0), Vec2(100.0, 0.0), 1.0);
    if (predicted.x <= 0.0 || predicted.x >= 100.0) return false;
    if (predicted.y != 0.0) return false;

    ZODIAC_SYNTH_DIAG("visual_cue fixture: synthetic aim / prediction math passes");
    return true;
}

} // namespace

bool RunSyntheticBilliardsTests() {
    const bool base = RunBaseFixtureTests();
    const bool game_manager = RunGameManagerFixtureTests();
    const bool table = RunTableFixtureTests();
    const bool ball = RunBallFixtureTests();
    const bool visual_cue = RunVisualCueFixtureTests();
    return base && game_manager && table && ball && visual_cue;
}

std::size_t RegisterSyntheticTestComponents() {
    auto& registry = DiagnosticRegistry::Instance();
    if (g_registered.exchange(true)) {
        // Already registered; return cached indices.
        return g_comp_base;
    }

    g_comp_base = registry.RegisterComponent(
        "synthetic_base_test", DiagnosticState::kNotCompiled, "synthetic");
    g_comp_game_manager = registry.RegisterComponent(
        "synthetic_game_manager_test", DiagnosticState::kNotCompiled, "synthetic");
    g_comp_table = registry.RegisterComponent(
        "synthetic_table_test", DiagnosticState::kNotCompiled, "synthetic");
    g_comp_ball = registry.RegisterComponent(
        "synthetic_ball_test", DiagnosticState::kNotCompiled, "synthetic");
    g_comp_visual_cue = registry.RegisterComponent(
        "synthetic_visual_cue_test", DiagnosticState::kNotCompiled, "synthetic");

    ZODIAC_SYNTH_DIAG("synthetic test components registered (compilation pending)");
    return g_comp_base;
}

std::size_t SyntheticTestComponentIndex(SyntheticTestComponentId id) {
    switch (id) {
        case SyntheticTestComponentId::kBaseTestFixture:      return g_comp_base;
        case SyntheticTestComponentId::kGameManagerTestFixture: return g_comp_game_manager;
        case SyntheticTestComponentId::kTableTestFixture:     return g_comp_table;
        case SyntheticTestComponentId::kBallTestFixture:      return g_comp_ball;
        case SyntheticTestComponentId::kVisualCueTestFixture: return g_comp_visual_cue;
        case SyntheticTestComponentId::kCount:                break;
    }
    return g_comp_base;
}

// Initialize + run all synthetic test fixtures and report TEST_PASSED / FAILED.
// Called once after the module is loaded into the target process.
void InitializeSyntheticTestFixtures() {
    if (!g_registered.load()) return;

    auto& registry = DiagnosticRegistry::Instance();

    const bool all_passed = RunSyntheticBilliardsTests();

    auto report = [&](std::size_t id, bool passed) {
        if (passed) {
            registry.SetRuntime(id, DiagnosticState::kTestPassed, true,
                                "synthetic test suite passed", {});
        } else {
            registry.SetRuntime(id, DiagnosticState::kFailed, false,
                                {}, "synthetic test suite failed");
        }
    };

    report(g_comp_base, RunBaseFixtureTests());
    report(g_comp_game_manager, RunGameManagerFixtureTests());
    report(g_comp_table, RunTableFixtureTests());
    report(g_comp_ball, RunBallFixtureTests());
    report(g_comp_visual_cue, RunVisualCueFixtureTests());

    g_tests_passed.store(all_passed);
    // Synthetic test fixtures are self-checks; their pass/fail status is
    // reported per-component (TEST_PASSED / FAILED) but does not affect the
    // overall module health. Overall health is driven by core components
    // (zygisk_module, render_hook, menu_input, native_logging, memory_safety).
    ZODIAC_SYNTH_DIAG("synthetic test fixtures: %s",
                      all_passed ? "ALL PASSED" : "SOME FAILED");
}

} // namespace zodiac
