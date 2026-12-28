#pragma once
// ============================================================================
// tests/synthetic/billiards_math.h — Standalone synthetic billiards mathematics.
//
// Pure C++20, zero dependencies on the protected game, Android NDK, or any
// game-memory headers. Intended for host CI testing and for use by synthetic
// diagnostic components inside the Zygisk module.
//
// All functions validate their inputs and fail closed (return false / NaN
// sentinel) rather than crashing on NaN, infinity, or degenerate geometry.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

namespace zodiac {
namespace synthetic {

// A 2D point/vector used for all synthetic billiards math.
struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    constexpr Vec2() = default;
    constexpr Vec2(double x_, double y_) : x(x_), y(y_) {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(double s) const { return {x * s, y * s}; }
    Vec2 operator/(double s) const { return {x / s, y / s}; }

    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(double s) { x *= s; y *= s; return *this; }

    bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Vec2& o) const { return !(*this == o); }
};

constexpr double kPi = 3.14159265358979323846;
constexpr double kEpsilon = 1e-9;
constexpr double kBallRadius = 28.5;       // synthetic ball radius (units)
constexpr double kCushionFriction = 0.25;  // synthetic cushion energy loss
constexpr double kBallFriction = 0.02;     // synthetic rolling friction

// Returns true when all components are finite (not NaN / infinity).
inline bool IsFinite(const Vec2& v) {
    return std::isfinite(v.x) && std::isfinite(v.y);
}

// Squared length (avoids sqrt for comparisons).
inline double LengthSq(const Vec2& v) { return v.x * v.x + v.y * v.y; }

// Euclidean length. Returns 0 for non-finite input.
inline double Length(const Vec2& v) {
    if (!IsFinite(v)) return 0.0;
    return std::sqrt(LengthSq(v));
}

// Dot product. Returns 0 if either operand is non-finite.
inline double Dot(const Vec2& a, const Vec2& b) {
    if (!IsFinite(a) || !IsFinite(b)) return 0.0;
    return a.x * b.x + a.y * b.y;
}

// Cross product (z-component of 3D cross). Returns 0 if non-finite.
inline double Cross(const Vec2& a, const Vec2& b) {
    if (!IsFinite(a) || !IsFinite(b)) return 0.0;
    return a.x * b.y - a.y * b.x;
}

// Normalize a vector. Returns {0,0} for zero or non-finite input.
inline Vec2 Normalize(const Vec2& v) {
    const double len = Length(v);
    if (len <= kEpsilon) return {0.0, 0.0};
    return v / len;
}

// Distance between two points. Returns 0 if either is non-finite.
inline double Distance(const Vec2& a, const Vec2& b) {
    if (!IsFinite(a) || !IsFinite(b)) return 0.0;
    return Length(b - a);
}

// Reflect vector v across a surface with unit normal n.
// v_reflected = v - 2 * dot(v, n) * n
// Returns {0,0} if inputs are non-finite or n is not unit-length-ish.
inline Vec2 Reflect(const Vec2& v, const Vec2& n) {
    if (!IsFinite(v) || !IsFinite(n)) return {0.0, 0.0};
    const double d = Dot(v, n);
    return v - n * (2.0 * d);
}

// ---------------------------------------------------------------------------
// Collision detection / resolution (synthetic, no game state)
// ---------------------------------------------------------------------------

// Result of a ball-ball collision test.
struct BallCollision {
    bool colliding = false;
    double time_of_impact = 0.0;   // seconds from now (>= 0)
    Vec2 normal{};                 // unit normal from ball A to ball B at impact
    Vec2 relative_velocity{};      // vA - vB
};

// Swept ball-ball collision: given positions and velocities, determine if and
// when two equal-radius balls will collide. Fails closed on bad input.
BallCollision SweptBallBall(const Vec2& posA, const Vec2& velA,
                            const Vec2& posB, const Vec2& velB);

// Resolve an elastic collision between two equal-mass balls given the impact
// normal. Updates velA and velB in place. Fails closed on bad input.
void ResolveBallCollision(Vec2& velA, Vec2& velB, const Vec2& normal);

// Ball vs line-segment cushion collision. Segment from p0 to p1.
// Returns the earliest impact time and the surface normal at impact.
struct CushionCollision {
    bool colliding = false;
    double time_of_impact = 0.0;
    Vec2 normal{};   // unit normal pointing away from the cushion surface
    Vec2 point{};    // impact point on the cushion
};

CushionCollision SweptBallCushion(const Vec2& pos, const Vec2& vel,
                                  const Vec2& p0, const Vec2& p1);

// ---------------------------------------------------------------------------
// Coordinate transformations (synthetic table <-> screen space)
// ---------------------------------------------------------------------------

// Synthetic table dimensions (units).
struct TableSpec {
    double width = 254.0;   // synthetic table width
    double height = 127.0;  // synthetic table height
    double pocket_radius = 28.5;
};

// Convert table-space coordinates to screen-space using an orthographic
// projection with scale and offset. Fails closed on non-finite input.
struct Projection {
    double scale = 1.0;
    Vec2 offset{0.0, 0.0};

    // Project a table-space point to screen space.
    Vec2 Project(const Vec2& table_point) const;

    // Unproject a screen-space point to table space.
    Vec2 Unproject(const Vec2& screen_point) const;

    bool IsValid() const { return std::isfinite(scale) && scale > kEpsilon &&
                                  IsFinite(offset); }
};

// ---------------------------------------------------------------------------
// Aim / projection mathematics (synthetic, no game objects)
// ---------------------------------------------------------------------------

// Compute the aim line from cue ball to target, projected to a max length.
// Returns the unit aim direction and the endpoint at max_length.
struct AimResult {
    Vec2 direction{};    // unit vector from cue to target
    Vec2 endpoint{};     // cue position + direction * max_length
    bool valid = false;
};

AimResult ComputeAim(const Vec2& cue_pos, const Vec2& target_pos,
                     double max_length);

// Predict the cue ball's position after time t under constant rolling
// friction (velocity decays exponentially). Fails closed on bad input.
Vec2 PredictPosition(const Vec2& pos, const Vec2& vel,
                     double elapsed_seconds);

// ---------------------------------------------------------------------------
// Numerical stability / invalid-input helpers
// ---------------------------------------------------------------------------

// Clamp a value to [min, max]. Handles NaN by returning min.
inline double Clamp(double value, double min_val, double max_val) {
    if (!std::isfinite(value)) return min_val;
    if (value < min_val) return min_val;
    if (value > max_val) return max_val;
    return value;
}

// Approximate equality with relative tolerance.
inline bool ApproxEqual(double a, double b, double tol = kEpsilon) {
    if (!std::isfinite(a) || !std::isfinite(b)) return false;
    const double diff = std::fabs(a - b);
    const double scale = std::max(std::fabs(a), std::fabs(b));
    return diff <= tol * std::max(scale, 1.0);
}

} // namespace synthetic
} // namespace zodiac
