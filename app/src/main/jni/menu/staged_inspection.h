#pragma once

// Independent, read-only staged inspection. This interface deliberately uses
// no game class, game offset, native game function, or Android touch types.

#include "zodiac/staged_features.h"

#include <cstddef>
#include <cstdint>

enum class ZodiacInspectionFeature : std::size_t {
    Base = 0,
    GameManager,
    Table,
    Balls,
    VisualCue,
    Count
};

struct ZodiacInspectionSnapshot {
    bool compiled = false;
    bool requested = false;
    bool active = false;
    std::uintptr_t address = 0;
    std::size_t mappingSize = 0;
    char detail[192] = "Not initialized";
};

// Called by the runtime worker only after the existing checked runtime-ELF
// discovery succeeds. Publication itself performs no object access.
void ZodiacInspectionPublishRuntimeElf(std::uintptr_t base,
                                       std::size_t firstMappingSize);

// Menu entry points. All runtime requests default to false. SetRequested
// returns false and stays off when the requested feature was not compiled.
bool ZodiacInspectionSetRequested(ZodiacInspectionFeature feature, bool enabled);
ZodiacInspectionSnapshot ZodiacInspectionGetSnapshot(
    ZodiacInspectionFeature feature);

// Called from the render thread. Work is throttled and all memory reads use
// checked, non-writing helpers. Object gates fail closed without a validated
// pointer/profile and never call prediction or automation code.
void ZodiacInspectionUpdate();
