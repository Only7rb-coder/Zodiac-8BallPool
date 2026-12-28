#pragma once
// ============================================================================
// zodiac/synthetic_test.h — Synthetic billiards test fixtures for diagnostics.
//
// These components exercise the same validation logic as the Stage B
// inspection gates (base ELF checks, pointer readability, table/ball/cue
// probes) but against synthetic billiards data — never against the protected
// game's memory. Each component:
//
//   1. Compiles standalone (no game-memory dependency).
//   2. Initializes (runs one-time setup).
//   3. Runs synthetic unit tests with input validation.
//   4. Reports TEST_PASSED when all tests pass, FAILED otherwise.
//   5. Provides shutdown / cleanup.
//
// These are kept entirely separate from legacy game offsets, object layouts,
// input hooks, prediction, automation, and memory writes.
// ============================================================================

#include "zodiac/diagnostic.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace zodiac {

// Run the full synthetic billiards test suite. Returns true when every test
// passes. Safe to call repeatedly; results are cached.
bool RunSyntheticBilliardsTests();

// Register synthetic test fixture components with the diagnostic registry.
// Called once from ZodiacModule::onLoad. Returns the number of components
// registered.
std::size_t RegisterSyntheticTestComponents();

// Component IDs for synthetic test fixtures (appended after the built-in IDs).
enum class SyntheticTestComponentId : std::size_t {
    kBaseTestFixture = 0,        // synthetic ELF / base validation logic
    kGameManagerTestFixture,     // synthetic pointer readability logic
    kTableTestFixture,           // synthetic table collision math
    kBallTestFixture,            // synthetic ball collection math
    kVisualCueTestFixture,       // synthetic cue / aim math
    kCount
};

// Get the diagnostic component index for a synthetic test fixture.
std::size_t SyntheticTestComponentIndex(SyntheticTestComponentId id);

// Initialize + run all synthetic test fixtures and report TEST_PASSED / FAILED.
// Called once after the module is loaded into the target process.
void InitializeSyntheticTestFixtures();

} // namespace zodiac
