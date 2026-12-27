#include "menu/staged_inspection.h"

#include "zodiac/globals.h"
#include "zodiac/memory.h"

#include <android/log.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <elf.h>
#include <link.h>
#include <sys/mman.h>

#ifndef ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_DIAGNOSTIC_LOGGING 0
#endif
#if ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_INSPECTION_DIAG(...) \
    __android_log_print(ANDROID_LOG_INFO, "ZodiacInspect", __VA_ARGS__)
#else
#define ZODIAC_INSPECTION_DIAG(...) ((void)0)
#endif

namespace {

constexpr std::size_t kFeatureCount =
    static_cast<std::size_t>(ZodiacInspectionFeature::Count);
constexpr std::size_t kMinimumRuntimeMapping = 1024 * 1024;

std::array<bool, kFeatureCount> g_requested{};
std::array<ZodiacInspectionSnapshot, kFeatureCount> g_snapshots{};
std::atomic<std::uintptr_t> g_runtimeElfBase{0};
std::atomic<std::size_t> g_runtimeElfMappingSize{0};
std::atomic<bool> g_forceUpdate{true};

bool IsValidFeature(ZodiacInspectionFeature feature) {
    return static_cast<std::size_t>(feature) < kFeatureCount;
}

std::size_t IndexOf(ZodiacInspectionFeature feature) {
    return static_cast<std::size_t>(feature);
}

const char* FeatureName(ZodiacInspectionFeature feature) {
    switch (feature) {
        case ZodiacInspectionFeature::Base: return "base";
        case ZodiacInspectionFeature::GameManager: return "game_manager";
        case ZodiacInspectionFeature::Table: return "table";
        case ZodiacInspectionFeature::Balls: return "balls";
        case ZodiacInspectionFeature::VisualCue: return "visual_cue";
        case ZodiacInspectionFeature::Count: break;
    }
    return "invalid";
}

bool IsCompiled(ZodiacInspectionFeature feature) {
    switch (feature) {
        case ZodiacInspectionFeature::Base:
            return ZODIAC_ENABLE_INSPECTION_BASE != 0;
        case ZodiacInspectionFeature::GameManager:
            return ZODIAC_ENABLE_INSPECTION_GAME_MANAGER != 0;
        case ZodiacInspectionFeature::Table:
            return ZODIAC_ENABLE_INSPECTION_TABLE != 0;
        case ZodiacInspectionFeature::Balls:
            return ZODIAC_ENABLE_INSPECTION_BALLS != 0;
        case ZodiacInspectionFeature::VisualCue:
            return ZODIAC_ENABLE_INSPECTION_VISUAL_CUE != 0;
        case ZodiacInspectionFeature::Count:
            break;
    }
    return false;
}

void SetDetail(ZodiacInspectionSnapshot& snapshot, const char* detail) {
    if (!detail) detail = "Unknown inspection state";
    std::snprintf(snapshot.detail, sizeof(snapshot.detail), "%s", detail);
}

bool HasElfAbi(const ElfW(Ehdr)& header) {
#if defined(__aarch64__)
    return header.e_ident[EI_CLASS] == ELFCLASS64 && header.e_machine == EM_AARCH64;
#elif defined(__arm__)
    return header.e_ident[EI_CLASS] == ELFCLASS32 && header.e_machine == EM_ARM;
#else
    (void)header;
    return false;
#endif
}

void UpdateBase(ZodiacInspectionSnapshot& snapshot) {
    const std::uintptr_t base = g_runtimeElfBase.load(std::memory_order_acquire);
    const std::size_t mappingSize =
        g_runtimeElfMappingSize.load(std::memory_order_acquire);
    if (!base) {
        SetDetail(snapshot, "Skipped: validated runtime game ELF is not available yet");
        return;
    }
    if (mappingSize < kMinimumRuntimeMapping ||
        base < 4096 || (base % alignof(std::uintptr_t)) != 0) {
        SetDetail(snapshot, "Skipped: published runtime ELF base/size is invalid");
        return;
    }

    ElfW(Ehdr) header{};
    if (!read_checked_memory(base, &header, sizeof(header))) {
        SetDetail(snapshot, "Skipped: checked ELF-header read failed; no retry inside frame");
        return;
    }
    if (std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
        header.e_ident[EI_DATA] != ELFDATA2LSB ||
        header.e_ident[EI_VERSION] != EV_CURRENT ||
        header.e_type != ET_DYN || header.e_version != EV_CURRENT ||
        header.e_ehsize != sizeof(ElfW(Ehdr)) || !HasElfAbi(header)) {
        SetDetail(snapshot, "Skipped: runtime ELF identity/ABI recheck failed");
        return;
    }

    snapshot.address = base;
    snapshot.mappingSize = mappingSize;
    snapshot.active = true;
    SetDetail(snapshot, g_renderHookReady.load(std::memory_order_acquire)
        ? "PASS: checked ELF read; PLT renderer ready; no game objects read"
        : "ELF readable; waiting for PLT renderer; no game objects read");
}

void UpdateGameManager(ZodiacInspectionSnapshot& snapshot) {
#if ZODIAC_ENABLE_INSPECTION_GAME_MANAGER
    const std::uintptr_t manager =
        g_gameManagerInstance.load(std::memory_order_acquire);
    if (!manager) {
        SetDetail(snapshot,
                  "Skipped: no independent validated GameManager pointer provider");
        return;
    }
    if (manager < 4096 || (manager % alignof(std::uintptr_t)) != 0) {
        SetDetail(snapshot, "Skipped: GameManager pointer is null, low, or misaligned");
        return;
    }

    // This is only an address/readability probe. The value is deliberately not
    // interpreted as metadata, a class, a field, or a native function.
    std::uintptr_t unreadInterpretedValue = 0;
    if (!read_checked_memory(manager, &unreadInterpretedValue,
                             sizeof(unreadInterpretedValue))) {
        SetDetail(snapshot, "Skipped: checked GameManager pointer-range read failed");
        return;
    }
    snapshot.address = manager;
    snapshot.active = true;
    SetDetail(snapshot,
              "Pointer readable only; layout unvalidated; no fields or methods used");
#else
    SetDetail(snapshot, "Not compiled");
#endif
}

void UpdateUnavailableObjectGate(ZodiacInspectionSnapshot& snapshot,
                                 const char* objectName) {
    // No current 56.36.3 profile supplies independently validated field offsets
    // or parent pointers. Do not copy values from the dormant legacy classes.
    char detail[192];
    std::snprintf(detail, sizeof(detail),
                  "Skipped: %s has no validated 56.36.3 profile; zero fields read",
                  objectName);
    SetDetail(snapshot, detail);
}

void UpdateOne(ZodiacInspectionFeature feature) {
    ZodiacInspectionSnapshot& snapshot = g_snapshots[IndexOf(feature)];
    const ZodiacInspectionSnapshot previous = snapshot;
    snapshot.compiled = IsCompiled(feature);
    snapshot.requested = snapshot.compiled && g_requested[IndexOf(feature)];
    snapshot.active = false;
    snapshot.address = 0;
    snapshot.mappingSize = 0;

    if (!snapshot.compiled) {
        SetDetail(snapshot, "Not compiled; runtime switch locked");
    } else if (!snapshot.requested) {
        SetDetail(snapshot, "Off; runtime switch defaults to off");
    } else {
        switch (feature) {
            case ZodiacInspectionFeature::Base:
                UpdateBase(snapshot);
                break;
            case ZodiacInspectionFeature::GameManager:
                UpdateGameManager(snapshot);
                break;
            case ZodiacInspectionFeature::Table:
                UpdateUnavailableObjectGate(snapshot, "Table");
                break;
            case ZodiacInspectionFeature::Balls:
                UpdateUnavailableObjectGate(snapshot, "Ball list");
                break;
            case ZodiacInspectionFeature::VisualCue:
                UpdateUnavailableObjectGate(snapshot, "VisualCue");
                break;
            case ZodiacInspectionFeature::Count:
                SetDetail(snapshot, "Invalid feature");
                break;
        }
    }

#if ZODIAC_DIAGNOSTIC_LOGGING
    if ((snapshot.requested || previous.requested || snapshot.active || previous.active) &&
        (snapshot.requested != previous.requested ||
         snapshot.active != previous.active ||
         snapshot.address != previous.address ||
         std::strncmp(snapshot.detail, previous.detail,
                      sizeof(snapshot.detail)) != 0)) {
        ZODIAC_INSPECTION_DIAG(
            "feature=%s requested=%d active=%d address=%p: %s",
            FeatureName(feature), snapshot.requested, snapshot.active,
            reinterpret_cast<void*>(snapshot.address), snapshot.detail);
    }
#endif
}

} // namespace

void ZodiacInspectionPublishRuntimeElf(std::uintptr_t base,
                                       std::size_t firstMappingSize) {
    if (!base || firstMappingSize < kMinimumRuntimeMapping) {
        g_runtimeElfMappingSize.store(0, std::memory_order_release);
        g_runtimeElfBase.store(0, std::memory_order_release);
    } else {
        g_runtimeElfMappingSize.store(firstMappingSize, std::memory_order_release);
        g_runtimeElfBase.store(base, std::memory_order_release);
    }
    g_forceUpdate.store(true, std::memory_order_release);
}

bool ZodiacInspectionSetRequested(ZodiacInspectionFeature feature, bool enabled) {
    if (!IsValidFeature(feature) || !IsCompiled(feature)) return false;
    const std::size_t index = IndexOf(feature);
    enabled = enabled && !ZODIAC_ENABLE_LEGACY_GAME_CODE;
    if (g_requested[index] == enabled) return true;
    g_requested[index] = enabled;
    if (!enabled) {
        g_snapshots[index].active = false;
        g_snapshots[index].address = 0;
        g_snapshots[index].mappingSize = 0;
    }
    g_forceUpdate.store(true, std::memory_order_release);
    ZODIAC_INSPECTION_DIAG("runtime request: feature=%s enabled=%d",
                           FeatureName(feature), enabled);
    return true;
}

ZodiacInspectionSnapshot ZodiacInspectionGetSnapshot(
    ZodiacInspectionFeature feature) {
    if (!IsValidFeature(feature)) return ZodiacInspectionSnapshot{};
    return g_snapshots[IndexOf(feature)];
}

void ZodiacInspectionUpdate() {
    static auto nextUpdate = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    const bool forced = g_forceUpdate.exchange(false, std::memory_order_acq_rel);
    if (!forced && now < nextUpdate) return;
    nextUpdate = now + std::chrono::milliseconds(750);

    for (std::size_t index = 0; index < kFeatureCount; ++index) {
        UpdateOne(static_cast<ZodiacInspectionFeature>(index));
    }
}
