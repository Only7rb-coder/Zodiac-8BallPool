#pragma once
// Compile-time gates for controlled feature testing.
//
// SAFE MENU is baseline functionality and has no game-memory dependency.
// Every inspection gate defaults OFF. Gradle/CMake must explicitly compile a
// gate in, and its runtime menu switch still defaults OFF after injection.
//
// No flag in this header validates a game offset or object layout. In
// particular, object inspection must not be used as a reason to enable the
// legacy profile, native game hooks, prediction, automation, or memory writes.

#ifndef ZODIAC_ENABLE_LEGACY_GAME_CODE
#define ZODIAC_ENABLE_LEGACY_GAME_CODE 0
#endif

#ifndef ZODIAC_ENABLE_INSPECTION_BASE
#define ZODIAC_ENABLE_INSPECTION_BASE 0
#endif
#ifndef ZODIAC_ENABLE_INSPECTION_GAME_MANAGER
#define ZODIAC_ENABLE_INSPECTION_GAME_MANAGER 0
#endif
#ifndef ZODIAC_ENABLE_INSPECTION_TABLE
#define ZODIAC_ENABLE_INSPECTION_TABLE 0
#endif
#ifndef ZODIAC_ENABLE_INSPECTION_BALLS
#define ZODIAC_ENABLE_INSPECTION_BALLS 0
#endif
#ifndef ZODIAC_ENABLE_INSPECTION_VISUAL_CUE
#define ZODIAC_ENABLE_INSPECTION_VISUAL_CUE 0
#endif

#define ZODIAC_ANY_STAGED_INSPECTION \
    (ZODIAC_ENABLE_INSPECTION_BASE || \
     ZODIAC_ENABLE_INSPECTION_GAME_MANAGER || \
     ZODIAC_ENABLE_INSPECTION_TABLE || \
     ZODIAC_ENABLE_INSPECTION_BALLS || \
     ZODIAC_ENABLE_INSPECTION_VISUAL_CUE)

// Staged inspection is deliberately incompatible with the legacy profile.
// This prevents a convenient test flag from silently activating old input
// hooks, hard-coded addresses, prediction, AutoPlay, HumanScan, or writes.
#if ZODIAC_ENABLE_LEGACY_GAME_CODE && ZODIAC_ANY_STAGED_INSPECTION
#error "Staged inspection cannot be combined with ZODIAC_ENABLE_LEGACY_GAME_CODE"
#endif

#if (ZODIAC_ENABLE_INSPECTION_GAME_MANAGER || \
     ZODIAC_ENABLE_INSPECTION_TABLE || \
     ZODIAC_ENABLE_INSPECTION_BALLS || \
     ZODIAC_ENABLE_INSPECTION_VISUAL_CUE) && !ZODIAC_ENABLE_INSPECTION_BASE
#error "Object inspection gates require ZODIAC_ENABLE_INSPECTION_BASE=1"
#endif
