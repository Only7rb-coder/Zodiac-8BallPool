#pragma once
// ============================================================================
// zodiac/types.h — Core type aliases and fundamental types
// ============================================================================

#include <cstdint>
#include <cstddef>

// Fundamental aliases used throughout the codebase
using ptr   = uintptr_t;
using DWORD = uintptr_t;
using ulong = uint64_t;
using dword = uint32_t;
using qword = uint64_t;

// Vector / math types (re-exported from Vector/Vectors.h)
#include "Vector/Vectors.h"

using Point2D = Vec2d;
using Vector2D = Vec2d;
using Vector3D = Vec3d;
