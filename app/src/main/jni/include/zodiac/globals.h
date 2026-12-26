#pragma once
// ============================================================================
// zodiac/globals.h — Process-wide global state (declared here, defined in main.cpp)
// ============================================================================

#include <string>
#include <atomic>
#include <cstdint>
#include <map>

#include "zodiac/types.h"

// The package name of the target process (set at runtime from /proc/self/cmdline)
extern std::string PACKAGE_NAME;

// Base address of libmain.so (8 Ball Pool's main library)
extern uintptr_t libmain;

// Base address of libanogs.so
extern uintptr_t libanogs;

// Base address of libintl.so
extern uintptr_t libintl;

// Screen dimensions
extern int Width;
extern int Height;
extern int Orientation;

// Screen center
extern Point2D screenCenter;

// Input / ImGui state
extern bool bOnInputEvent;
extern bool bImguiSetup;

// Login gate — set once keylogin succeeds; gates whether the real menu renders
extern bool logged_in;

// XOR key used to obscure offsets in transit (client-side obfuscation only)
constexpr uint64_t XOR_KEY = 0x9E3779B97F4A7C15ULL;

// Expiry time from license server (read by menu for live timer)
extern std::atomic<long long> g_ExpiryTime;

// Scrambled offset vault (populated by keylogin after successful auth)
struct ScrambledVault {
    uint64_t v[16] = {0};
    bool is_loaded = false;
};
extern ScrambledVault g_Vault;

// Persistent feature flags (runtime-toggleable via remote panel / UI)
// Defined as inline to avoid ODR violations across translation units.
inline std::map<std::string, bool>   persistent_bool;
inline std::map<std::string, float>  persistent_float;
inline std::map<std::string, int>    persistent_int;
