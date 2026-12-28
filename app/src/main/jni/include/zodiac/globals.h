#pragma once
// Process-wide global state declared here and defined in main.cpp.

#include <string>
#include <atomic>
#include <cstdint>
#include <map>

#include "zodiac/types.h"

// The legacy game offsets and object layouts in this tree are not verified
// against the installed game. Keep every legacy game-memory, automation, and
// inline-hook path disabled unless a maintainer deliberately supplies and
// validates a version-specific profile. Rendering injection does not depend on
// this switch and remains available for diagnostics.
#ifndef ZODIAC_ENABLE_LEGACY_GAME_CODE
#define ZODIAC_ENABLE_LEGACY_GAME_CODE 0
#endif
#include "zodiac/staged_features.h"

extern std::string PACKAGE_NAME;
extern uintptr_t libmain;
extern uintptr_t libanogs;
extern uintptr_t libintl;

extern int Width;
extern int Height;
extern int Orientation;
extern Point2D screenCenter;
extern bool bOnInputEvent;
extern bool bImguiSetup;
extern bool logged_in;

// Written by the legacy setActiveVisualCue hook and read only when the legacy
// profile is explicitly enabled. The hook must never write GameManager itself
// while the render thread is reading it.
extern std::atomic<uintptr_t> g_gameManagerInstance;
extern std::atomic<bool> g_renderHookReady;

constexpr uint64_t XOR_KEY = 0x9E3779B97F4A7C15ULL;
extern std::atomic<long long> g_ExpiryTime;

struct ScrambledVault {
    uint64_t v[16] = {0};
    bool is_loaded = false;
};
extern ScrambledVault g_Vault;
