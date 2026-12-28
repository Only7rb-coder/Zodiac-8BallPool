#include "billiards_math.h"

#include <algorithm>

namespace zodiac {
namespace synthetic {

BallCollision SweptBallBall(const Vec2& posA, const Vec2& velA,
                            const Vec2& posB, const Vec2& velB) {
    BallCollision result;

    if (!IsFinite(posA) || !IsFinite(velA) ||
        !IsFinite(posB) || !IsFinite(velB)) {
        return result; // fail closed
    }

    const Vec2 r = posB - posA;          // relative position of B wrt A
    const Vec2 v_rel = velB - velA;      // relative velocity of B wrt A
    const double combined_radius = 2.0 * kBallRadius;

    const double a = Dot(v_rel, v_rel);
    const double b = 2.0 * Dot(r, v_rel);
    const double c = Dot(r, r) - combined_radius * combined_radius;

    // Already overlapping (t <= 0). Treat as colliding now.
    if (c <= 0.0) {
        result.colliding = true;
        result.time_of_impact = 0.0;
        const Vec2 n = Normalize(r);
        result.normal = n;
        result.relative_velocity = v_rel;
        return result;
    }

    // No relative motion -> no future collision.
    if (a < kEpsilon) {
        return result;
    }

    const double discriminant = b * b - 4.0 * a * c;
    if (discriminant < 0.0) {
        return result; // no real roots, no collision
    }

    const double sqrt_disc = std::sqrt(discriminant);
    double t1 = (-b - sqrt_disc) / (2.0 * a);
    double t2 = (-b + sqrt_disc) / (2.0 * a);

    // We want the earliest non-negative impact time.
    double t_impact = 0.0;
    if (t1 >= 0.0) {
        t_impact = t1;
    } else if (t2 >= 0.0) {
        t_impact = t2;
    } else {
        return result; // both roots negative, no future collision
    }

    result.colliding = true;
    result.time_of_impact = t_impact;

    // Position of B relative to A at impact: r + v * t
    const Vec2 r_impact = r + v_rel * t_impact;
    result.normal = Normalize(r_impact);
    result.relative_velocity = v_rel;
    return result;
}

void ResolveBallCollision(Vec2& velA, Vec2& velB, const Vec2& normal) {
    if (!IsFinite(velA) || !IsFinite(velB) || !IsFinite(normal)) {
        return; // fail closed, leave velocities unchanged
    }

    const Vec2 n = Normalize(normal);
    if (n.x == 0.0 && n.y == 0.0) {
        return; // degenerate normal, nothing to resolve
    }

    const Vec2 v_rel = velA - velB;
    const double vel_along_normal = Dot(v_rel, n);

    // Separating already: A moving away from B along n (n points A->B).
    if (vel_along_normal < 0.0) {
        return;
    }

    // Equal mass, perfectly elastic: impulse along normal.
    const double j = 2.0 * vel_along_normal / 2.0; // (1+e)/2 * v_rel·n, e=1
    const Vec2 impulse = n * j;

    velA = velA - impulse;
    velB = velB + impulse;
}

CushionCollision SweptBallCushion(const Vec2& pos, const Vec2& vel,
                                  const Vec2& p0, const Vec2& p1) {
    CushionCollision result;

    if (!IsFinite(pos) || !IsFinite(vel) ||
        !IsFinite(p0) || !IsFinite(p1)) {
        return result;
    }

    const Vec2 seg = p1 - p0;
    const double seg_len_sq = LengthSq(seg);
    if (seg_len_sq < kEpsilon) {
        return result; // degenerate segment
    }

    // Segment normal (perpendicular, pointing "outward" — orientation-agnostic
    // here; caller decides which side is the cushion).
    const Vec2 normal = Normalize(Vec2{-seg.y, seg.x});

    // Signed distance from ball center to the infinite line through p0->p1.
    const double dist = Dot(pos - p0, normal);

    // Ball collides when its center comes within kBallRadius of the line.
    const double margin = kBallRadius;

    // Relative velocity along the normal.
    const double vel_normal = Dot(vel, normal);

    // Time when center reaches margin distance from line:
    // |dist + t * vel_normal| = margin
    double t_impact = 0.0;

    // We want the ball moving toward the line (vel_normal sign opposes dist).
    // Solve: dist + t * vel_normal = +/- margin
    // Pick the solution with smallest t >= 0 where the ball moves toward line.
    const double target1 = margin - dist;
    const double target2 = -margin - dist;

    double best_t = -1.0;
    for (double target : {target1, target2}) {
        if (std::fabs(vel_normal) < kEpsilon) continue; // parallel, no crossing
        double t = target / vel_normal;
        if (t >= -kEpsilon && (best_t < 0.0 || t < best_t)) {
            best_t = t;
        }
    }

    if (best_t < 0.0) {
        return result; // no future impact with the line
    }

    t_impact = best_t;

    // Impact point = closest point on segment to ball center at impact time.
    const Vec2 pos_at = pos + vel * t_impact;

    // Project pos_at onto segment: p0 + seg * t_param
    const double t_param = Dot(pos_at - p0, seg) / seg_len_sq;
    const double t_clamped = Clamp(t_param, 0.0, 1.0);
    const Vec2 closest = p0 + seg * t_clamped;

    // Only count as cushion hit if impact point is within the segment
    // (allowing small epsilon beyond corners).
    if (Distance(pos_at, closest) > kBallRadius + kEpsilon &&
        (t_clamped <= 0.0 || t_clamped >= 1.0)) {
        // Impact beyond segment endpoints: corner case, treat as miss for now.
        return result;
    }

    result.colliding = true;
    result.time_of_impact = t_impact;
    result.point = closest;
    // Normal points away from the surface the ball hit.
    result.normal = (dist > 0.0) ? normal : Vec2{-normal.x, -normal.y};
    return result;
}

Vec2 Projection::Project(const Vec2& table_point) const {
    if (!IsValid() || !IsFinite(table_point)) return {0.0, 0.0};
    return offset + table_point * scale;
}

Vec2 Projection::Unproject(const Vec2& screen_point) const {
    if (!IsValid() || !IsFinite(screen_point)) return {0.0, 0.0};
    return (screen_point - offset) / scale;
}

AimResult ComputeAim(const Vec2& cue_pos, const Vec2& target_pos,
                     double max_length) {
    AimResult result;

    if (!IsFinite(cue_pos) || !IsFinite(target_pos) ||
        !std::isfinite(max_length) || max_length <= 0.0) {
        return result;
    }

    const Vec2 diff = target_pos - cue_pos;
    const double dist = Length(diff);
    if (dist <= kEpsilon) {
        return result; // cue and target coincident, no direction
    }

    result.direction = Normalize(diff);
    result.endpoint = cue_pos + result.direction * max_length;
    result.valid = true;
    return result;
}

Vec2 PredictPosition(const Vec2& pos, const Vec2& vel,
                     double elapsed_seconds) {
    if (!IsFinite(pos) || !IsFinite(vel) ||
        !std::isfinite(elapsed_seconds) || elapsed_seconds < 0.0) {
        return {0.0, 0.0};
    }

    // Exponential decay: v(t) = v0 * exp(-friction * t)
    // Position: p(t) = p0 + v0 * (1 - exp(-friction * t)) / friction
    const double decay = std::exp(-kBallFriction * elapsed_seconds);
    const Vec2 displacement = vel * ((1.0 - decay) / kBallFriction);
    return pos + displacement;
}

} // namespace synthetic
} // namespace zodiac
