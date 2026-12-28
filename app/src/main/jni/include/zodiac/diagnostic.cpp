#include "zodiac/diagnostic.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace zodiac {

const char* DiagnosticStateName(DiagnosticState state) {
    switch (state) {
        case DiagnosticState::kNotCompiled:  return "NOT_COMPILED";
        case DiagnosticState::kNotInitialized: return "NOT_INITIALIZED";
        case DiagnosticState::kWaiting:      return "WAITING";
        case DiagnosticState::kInitializing: return "INITIALIZING";
        case DiagnosticState::kActive:       return "ACTIVE";
        case DiagnosticState::kDegraded:     return "DEGRADED";
        case DiagnosticState::kFailed:       return "FAILED";
        case DiagnosticState::kDisabled:     return "DISABLED";
        case DiagnosticState::kTestPassed:   return "TEST_PASSED";
    }
    return "UNKNOWN";
}

DiagnosticRegistry& DiagnosticRegistry::Instance() {
    static DiagnosticRegistry registry;
    return registry;
}

std::size_t DiagnosticRegistry::RegisterComponent(std::string name,
                                                  DiagnosticState compilation,
                                                  std::string version) {
    std::lock_guard<std::mutex> lock(mutex_);
    DiagnosticComponent comp;
    comp.name = std::move(name);
    comp.compilation = compilation;
    comp.runtime = DiagnosticState::kNotInitialized;
    comp.version = std::move(version);
    components_.push_back(std::move(comp));
    return components_.size() - 1;
}

void DiagnosticRegistry::SetCompilation(std::size_t id, DiagnosticState state) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id >= components_.size()) return;
    components_[id].compilation = state;
}

void DiagnosticRegistry::SetInitialization(std::size_t id, DiagnosticState state,
                                           std::chrono::steady_clock::duration duration) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id >= components_.size()) return;
    auto& comp = components_[id];
    comp.initialization = state;
    comp.init_duration = duration;
    comp.init_timestamp = std::chrono::steady_clock::now();
}

void DiagnosticRegistry::SetRuntime(std::size_t id, DiagnosticState state, bool healthy,
                                    std::string last_operation, std::string last_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id >= components_.size()) return;
    auto& comp = components_[id];
    comp.runtime = state;
    comp.runtime_healthy = healthy;
    if (!last_operation.empty()) comp.last_successful_operation = std::move(last_operation);
    if (!last_error.empty()) comp.last_error = std::move(last_error);
}

void DiagnosticRegistry::RecordError(std::size_t id, std::string error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id >= components_.size()) return;
    components_[id].last_error = std::move(error);
    components_[id].runtime = DiagnosticState::kFailed;
    components_[id].runtime_healthy = false;
}

void DiagnosticRegistry::RecordSuccess(std::size_t id, std::string operation) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id >= components_.size()) return;
    components_[id].last_successful_operation = std::move(operation);
}

DiagnosticComponent DiagnosticRegistry::Snapshot(std::size_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id >= components_.size()) return DiagnosticComponent{};
    return components_[id];
}

std::vector<DiagnosticComponent> DiagnosticRegistry::SnapshotAll() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return components_;
}

void DiagnosticRegistry::SetOverallHealth(bool healthy) {
    std::lock_guard<std::mutex> lock(mutex_);
    overall_healthy_ = healthy;
    overall_healthy_explicitly_set_ = true;
}

bool DiagnosticRegistry::OverallHealth() const {
    std::lock_guard<std::mutex> lock(mutex_);
    // If overall health was explicitly set (e.g. by synthetic tests), respect it.
    if (overall_healthy_explicitly_set_) return overall_healthy_;

    // Otherwise compute dynamically from component states. The system is
    // unhealthy only when a core component has failed initialization or
    // runtime. Optional components (kNotCompiled, kDisabled) and components
    // still waiting on a dependency (kWaiting) do not make it unhealthy.
    for (const auto& comp : components_) {
        if (comp.initialization == DiagnosticState::kFailed) return false;
        if (comp.runtime == DiagnosticState::kFailed) return false;
        if (comp.compilation == DiagnosticState::kFailed) return false;
    }
    return true;
}

static std::string FormatDuration(std::chrono::steady_clock::duration d) {
    using namespace std::chrono;
    const auto ms = duration_cast<milliseconds>(d).count();
    if (ms == 0) return "<1 ms";
    std::ostringstream out;
    out << ms << " ms";
    return out.str();
}

std::string DiagnosticRegistry::RenderCompactText() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream out;
    out << "ZODIAC DIAGNOSTICS\n";
    out << " overall: " << (overall_healthy_ ? "HEALTHY" : "UNHEALTHY") << "\n";
    for (const auto& comp : components_) {
        out << "  " << comp.name << ": comp=" << DiagnosticStateName(comp.compilation)
            << " init=" << DiagnosticStateName(comp.initialization)
            << " runtime=" << DiagnosticStateName(comp.runtime);
        if (!comp.version.empty()) out << " v=" << comp.version;
        if (!comp.last_error.empty()) out << " err=" << comp.last_error;
        out << "\n";
    }
    return out.str();
}

std::string DiagnosticRegistry::RenderFullText() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream out;
    out << "ZODIAC FULL DIAGNOSTICS\n";
    out << " overall: " << (overall_healthy_ ? "HEALTHY" : "UNHEALTHY") << "\n\n";
    for (const auto& comp : components_) {
        out << " [" << comp.name << "]\n";
        out << "   compilation : " << DiagnosticStateName(comp.compilation) << "\n";
        out << "   initialization: " << DiagnosticStateName(comp.initialization);
        if (comp.init_duration.count() != 0)
            out << " (" << FormatDuration(comp.init_duration) << ")";
        out << "\n";
        out << "   runtime     : " << DiagnosticStateName(comp.runtime)
            << " healthy=" << (comp.runtime_healthy ? "yes" : "no") << "\n";
        if (!comp.last_successful_operation.empty())
            out << "   last success: " << comp.last_successful_operation << "\n";
        if (!comp.last_error.empty())
            out << "   last error  : " << comp.last_error << "\n";
        out << "\n";
    }
    return out.str();
}

InitTimer::InitTimer(std::size_t id)
    : registry_(DiagnosticRegistry::Instance()), id_(id), start_(std::chrono::steady_clock::now()) {
    registry_.SetInitialization(id_, DiagnosticState::kInitializing, std::chrono::steady_clock::duration{});
}

InitTimer::~InitTimer() {
    if (!completed_) {
        // Initialization never reported a result: treat as failed/abandoned.
        registry_.SetInitialization(id_, DiagnosticState::kFailed,
                                    std::chrono::steady_clock::now() - start_);
        registry_.RecordError(id_, "initialization did not complete");
    }
}

void InitTimer::Complete(DiagnosticState state) {
    completed_ = true;
    registry_.SetInitialization(id_, state,
                                std::chrono::steady_clock::now() - start_);
}

} // namespace zodiac
