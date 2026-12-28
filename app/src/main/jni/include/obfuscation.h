#pragma once
// ============================================================================
// include/obfuscation.h — Symbol obfuscation macros
//
// Provides EXPORT and GET_N(n) used by And64InlineHook.hpp and dlfcn.hpp
// to rename exported symbols at the assembly level via asm() labels.
// ============================================================================

#ifndef QP_OBFUSCATION_H
#define QP_OBFUSCATION_H

#define EXPORT extern "C" __attribute__((visibility("default")))

// GET_N(n) produces an obfuscated asm label string for symbol renaming.
// GET_N(6) -> "__zodiac_native_6"
#define GET_N(n) "__zodiac_native_" #n

#endif // QP_OBFUSCATION_H
