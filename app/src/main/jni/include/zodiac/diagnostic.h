#pragma once
// ============================================================================
// zodiac/diagnostic.h — Centralized, thread-safe component diagnostics.
//
// Every component exposes:
//   name, compilation status, initialization status, runtime status,
//   last successful operation, last error, initialization duration,
//   runtime health.
//
// States: NOT_COMPILED, NOT_INITIALIZED, WAITING, INITIALIZING, ACTIVE,
//         DEGRADED, FAILED, DISABLED, TEST_PASSED
//
// TEST_PASSED means the component's synthetic test suite executed and passed.
// It is distinct from ACTIVE (currently operational in a live process).
//
// All mutation and snapshot operations are guarded by an internal mutex so the
// render thread (floating interface) and worker threads can coexist safely.
// ============================================================================

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace zodiac {

enum class DiagnosticState : uint8_t {
    kNotCompiled = 0,      // Source exists but was not compiled for this ABI/build
    kNotInitialized,       // Compiled but initialization has not run
    kWaiting,              // Initialization started; blocked on a dependency
    kInitializing,         // Initialization is in progress
    kActive,               // Initialized and operating normally
    kDegraded,             // Operating with reduced functionality
    kFailed,               // Initialization or runtime operation failed
    kDisabled,             // Intentionally disabled (compile-time or runtime)
    kTestPassed,           // Synthetic test suite compiled, initialized, and passed
};

const char* DiagnosticStateName(DiagnosticState state);

struct DiagnosticComponent {
    std::string name;
    DiagnosticState compilation = DiagnosticState::kNotCompiled;
    DiagnosticState initialization = DiagnosticState::kNotInitialized;
    DiagnosticState runtime = DiagnosticState::kNotInitialized;
    std::string last_successful_operation;
    std::string last_error;
    std::chrono::steady_clock::duration init_duration{};
    std::chrono::steady_clock::time_point init_timestamp{};
    bool runtime_healthy = false;
    std::string version;
};

class DiagnosticRegistry {
public:
    static DiagnosticRegistry& Instance();

    // Register a component and return its stable index. Thread-safe.
    std::size_t RegisterComponent(std::string name,
                                  DiagnosticState compilation,
                                  std::string version = {});

    void SetCompilation(std::size_t id, DiagnosticState state);
    void SetInitialization(std::size_t id, DiagnosticState state,
                           std::chrono::steady_clock::duration duration);
    // Records a runtime status transition. last_error may be empty to clear it.
    void SetRuntime(std::size_t id, DiagnosticState state, bool healthy,
                    std::string last_operation = {},
                    std::string last_error = {});
    void RecordError(std::size_t id, std::string error);
    void RecordSuccess(std::size_t id, std::string operation);

    DiagnosticComponent Snapshot(std::size_t id) const;
    std::vector<DiagnosticComponent> SnapshotAll() const;

    void SetOverallHealth(bool healthy);
    bool OverallHealth() const;

    // Single-lock text rendering for the floating interface (compact status).
    std::string RenderCompactText() const;
    std::string RenderFullText() const;

private:
    DiagnosticRegistry() = default;
    mutable std::mutex mutex_;
    std::vector<DiagnosticComponent> components_;
    bool overall_healthy_ = false;
    bool overall_healthy_explicitly_set_ = false;
};

// RAII helper: measures an initialization window and reports the result.
class InitTimer {
public:
    explicit InitTimer(std::size_t id);
    ~InitTimer();
    void Complete(DiagnosticState state);

private:
    DiagnosticRegistry& registry_;
    std::size_t id_;
    std::chrono::steady_clock::time_point start_;
    bool completed_ = false;
};

// Component IDs registered by the Zodiac module at startup.
enum class DiagnosticComponentId : std::size_t {
    kZygiskModule = 0,
    kRenderHook,
    kMenuInput,
    kStagedInspection,
    kRemotePanel,
    kNativeLogging,
    kMemorySafety,
    kCount
};

} // namespace zodiac
