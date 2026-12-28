#include "test_fixture.h"
#include "billiards_math.h"

#include <cmath>
#include <cstdio>

using namespace zodiac::synthetic;

// ---------------------------------------------------------------------------
// Vector math tests
// ---------------------------------------------------------------------------

REGISTER_TEST(vec_construction_and_defaults) {
    Vec2 v;
    TEST_ASSERT_EQ(v.x, 0.0);
    TEST_ASSERT_EQ(v.y, 0.0);

    Vec2 w(3.0, 4.0);
    TEST_ASSERT_EQ(w.x, 3.0);
    TEST_ASSERT_EQ(w.y, 4.0);
    return true;
}

REGISTER_TEST(vec_operators) {
    Vec2 a(1.0, 2.0);
    Vec2 b(3.0, 4.0);

    Vec2 c = a + b;
    TEST_ASSERT_EQ(c.x, 4.0);
    TEST_ASSERT_EQ(c.y, 6.0);

    Vec2 d = a - b;
    TEST_ASSERT_EQ(d.x, -2.0);
    TEST_ASSERT_EQ(d.y, -2.0);

    Vec2 e = a * 2.0;
    TEST_ASSERT_EQ(e.x, 2.0);
    TEST_ASSERT_EQ(e.y, 4.0);

    Vec2 f = a / 2.0;
    TEST_ASSERT_EQ(f.x, 0.5);
    TEST_ASSERT_EQ(f.y, 1.0);

    a += b;
    TEST_ASSERT_EQ(a.x, 4.0);
    TEST_ASSERT_EQ(a.y, 6.0);

    a -= b;
    TEST_ASSERT_EQ(a.x, 1.0);
    TEST_ASSERT_EQ(a.y, 2.0);

    a *= 3.0;
    TEST_ASSERT_EQ(a.x, 3.0);
    TEST_ASSERT_EQ(a.y, 6.0);

    return true;
}

REGISTER_TEST(vec_length_and_dot) {
    Vec2 v(3.0, 4.0);
    TEST_ASSERT_NEAR(Length(v), 5.0, kEpsilon);
    TEST_ASSERT_NEAR(LengthSq(v), 25.0, kEpsilon);

    Vec2 a(1.0, 0.0);
    Vec2 b(0.0, 1.0);
    TEST_ASSERT_EQ(Dot(a, b), 0.0);

    Vec2 c(1.0, 2.0);
    Vec2 d(3.0, 4.0);
    TEST_ASSERT_EQ(Dot(c, d), 11.0);

    TEST_ASSERT_EQ(Cross(a, b), 1.0);
    TEST_ASSERT_EQ(Cross(b, a), -1.0);
    return true;
}

REGISTER_TEST(vec_normalize_and_reflect) {
    Vec2 v(3.0, 4.0);
    Vec2 n = Normalize(v);
    TEST_ASSERT_NEAR(Length(n), 1.0, kEpsilon);
    TEST_ASSERT_NEAR(n.x, 0.6, kEpsilon);
    TEST_ASSERT_NEAR(n.y, 0.8, kEpsilon);

    Vec2 zero = Normalize(Vec2(0.0, 0.0));
    TEST_ASSERT_EQ(zero.x, 0.0);
    TEST_ASSERT_EQ(zero.y, 0.0);

    // Reflect (1, 0) across normal (1, 0) -> (-1, 0)  (vertical wall bounce)
    Vec2 reflected = Reflect(Vec2(1.0, 0.0), Vec2(1.0, 0.0));
    TEST_ASSERT_NEAR(reflected.x, -1.0, kEpsilon);
    TEST_ASSERT_NEAR(reflected.y, 0.0, kEpsilon);

    // Reflect (1, 0) across normal (0, 1) -> (1, 0)  (parallel to surface, no change)
    Vec2 reflected2 = Reflect(Vec2(1.0, 0.0), Vec2(0.0, 1.0));
    TEST_ASSERT_NEAR(reflected2.x, 1.0, kEpsilon);
    TEST_ASSERT_NEAR(reflected2.y, 0.0, kEpsilon);

    // Non-finite inputs fail closed
    Vec2 bad = Reflect(Vec2(NAN, 0.0), Vec2(0.0, 1.0));
    TEST_ASSERT_EQ(bad.x, 0.0);
    TEST_ASSERT_EQ(bad.y, 0.0);
    return true;
}

// ---------------------------------------------------------------------------
// Ball-ball collision tests
// ---------------------------------------------------------------------------

REGISTER_TEST(swept_ball_ball_no_collision) {
    // Balls moving apart, no collision.
    BallCollision col = SweptBallBall(
        Vec2(0.0, 0.0), Vec2(1.0, 0.0),
        Vec2(100.0, 0.0), Vec2(2.0, 0.0));
    TEST_ASSERT(!col.colliding);
    return true;
}

REGISTER_TEST(swept_ball_ball_head_on_collision) {
    // Balls moving toward each other.
    BallCollision col = SweptBallBall(
        Vec2(0.0, 0.0), Vec2(10.0, 0.0),
        Vec2(100.0, 0.0), Vec2(-10.0, 0.0));
    TEST_ASSERT(col.colliding);
    TEST_ASSERT(col.time_of_impact >= 0.0);
    TEST_ASSERT(IsFinite(col.normal));
    return true;
}

REGISTER_TEST(swept_ball_ball_already_overlapping) {
    // Balls start overlapping -> colliding at t=0.
    BallCollision col = SweptBallBall(
        Vec2(0.0, 0.0), Vec2(0.0, 0.0),
        Vec2(10.0, 0.0), Vec2(0.0, 0.0));
    TEST_ASSERT(col.colliding);
    TEST_ASSERT_EQ(col.time_of_impact, 0.0);
    return true;
}

REGISTER_TEST(swept_ball_ball_rejects_nan) {
    BallCollision col = SweptBallBall(
        Vec2(NAN, 0.0), Vec2(1.0, 0.0),
        Vec2(100.0, 0.0), Vec2(0.0, 0.0));
    TEST_ASSERT(!col.colliding);

    col = SweptBallBall(
        Vec2(0.0, 0.0), Vec2(INFINITY, 0.0),
        Vec2(100.0, 0.0), Vec2(0.0, 0.0));
    TEST_ASSERT(!col.colliding);
    return true;
}

REGISTER_TEST(resolve_ball_collision) {
    // Equal-mass elastic collision: A moving right hits stationary B head-on.
    // After collision: A stops, B moves right at A's original speed.
    Vec2 velA(10.0, 0.0);
    Vec2 velB(0.0, 0.0);
    Vec2 normal(1.0, 0.0);
    ResolveBallCollision(velA, velB, normal);
    TEST_ASSERT_NEAR(velA.x, 0.0, kEpsilon);
    TEST_ASSERT_NEAR(velB.x, 10.0, kEpsilon);
    return true;
}

REGISTER_TEST(resolve_ball_collision_rejects_bad_normal) {
    Vec2 velA(10.0, 0.0);
    Vec2 velB(0.0, 0.0);
    Vec2 degenerate(0.0, 0.0);
    ResolveBallCollision(velA, velB, degenerate);
    // Velocities unchanged.
    TEST_ASSERT_NEAR(velA.x, 10.0, kEpsilon);
    TEST_ASSERT_NEAR(velB.x, 0.0, kEpsilon);
    return true;
}

// ---------------------------------------------------------------------------
// Cushion collision tests
// ---------------------------------------------------------------------------

REGISTER_TEST(swept_ball_cushion_hit) {
    // Cushion along x-axis from (0,0) to (100,0), ball moving down toward it.
    CushionCollision col = SweptBallCushion(
        Vec2(50.0, 50.0), Vec2(0.0, -10.0),
        Vec2(0.0, 0.0), Vec2(100.0, 0.0));
    TEST_ASSERT(col.colliding);
    TEST_ASSERT(col.time_of_impact >= 0.0);
    TEST_ASSERT(IsFinite(col.normal));
    TEST_ASSERT(IsFinite(col.point));
    return true;
}

REGISTER_TEST(swept_ball_cushion_miss) {
    // Ball moving away from cushion.
    CushionCollision col = SweptBallCushion(
        Vec2(50.0, 50.0), Vec2(0.0, 10.0),
        Vec2(0.0, 0.0), Vec2(100.0, 0.0));
    TEST_ASSERT(!col.colliding);
    return true;
}

REGISTER_TEST(swept_ball_cushion_rejects_degenerate_segment) {
    CushionCollision col = SweptBallCushion(
        Vec2(50.0, 50.0), Vec2(0.0, -10.0),
        Vec2(0.0, 0.0), Vec2(0.0, 0.0));
    TEST_ASSERT(!col.colliding);
    return true;
}

// ---------------------------------------------------------------------------
// Coordinate transformation tests
// ---------------------------------------------------------------------------

REGISTER_TEST(projection_roundtrip) {
    Projection proj;
    proj.scale = 2.0;
    proj.offset = Vec2(10.0, 20.0);

    Vec2 table(100.0, 50.0);
    Vec2 screen = proj.Project(table);
    TEST_ASSERT_NEAR(screen.x, 210.0, kEpsilon);  // 10 + 100*2
    TEST_ASSERT_NEAR(screen.y, 120.0, kEpsilon);  // 20 + 50*2

    Vec2 back = proj.Unproject(screen);
    TEST_ASSERT_NEAR(back.x, 100.0, kEpsilon);
    TEST_ASSERT_NEAR(back.y, 50.0, kEpsilon);
    return true;
}

REGISTER_TEST(projection_rejects_invalid) {
    Projection bad;
    bad.scale = 0.0;  // invalid
    bad.offset = Vec2(0.0, 0.0);
    TEST_ASSERT(!bad.IsValid());

    Vec2 result = bad.Project(Vec2(10.0, 10.0));
    TEST_ASSERT_EQ(result.x, 0.0);
    TEST_ASSERT_EQ(result.y, 0.0);
    return true;
}

// ---------------------------------------------------------------------------
// Aim computation tests
// ---------------------------------------------------------------------------

REGISTER_TEST(compute_aim_valid) {
    AimResult aim = ComputeAim(Vec2(0.0, 0.0), Vec2(100.0, 0.0), 50.0);
    TEST_ASSERT(aim.valid);
    TEST_ASSERT_NEAR(aim.direction.x, 1.0, kEpsilon);
    TEST_ASSERT_NEAR(aim.direction.y, 0.0, kEpsilon);
    TEST_ASSERT_NEAR(aim.endpoint.x, 50.0, kEpsilon);
    TEST_ASSERT_NEAR(aim.endpoint.y, 0.0, kEpsilon);
    return true;
}

REGISTER_TEST(compute_aim_coincident_rejects) {
    AimResult aim = ComputeAim(Vec2(50.0, 50.0), Vec2(50.0, 50.0), 100.0);
    TEST_ASSERT(!aim.valid);
    return true;
}

REGISTER_TEST(compute_aim_rejects_negative_length) {
    AimResult aim = ComputeAim(Vec2(0.0, 0.0), Vec2(100.0, 0.0), -10.0);
    TEST_ASSERT(!aim.valid);
    return true;
}

// ---------------------------------------------------------------------------
// Position prediction tests
// ---------------------------------------------------------------------------

REGISTER_TEST(predict_position_stationary) {
    Vec2 pos = PredictPosition(Vec2(10.0, 20.0), Vec2(0.0, 0.0), 5.0);
    TEST_ASSERT_NEAR(pos.x, 10.0, kEpsilon);
    TEST_ASSERT_NEAR(pos.y, 20.0, kEpsilon);
    return true;
}

REGISTER_TEST(predict_position_decays) {
    // Moving ball under friction should not exceed initial distance
    // traveled at constant velocity.
    Vec2 pos = PredictPosition(Vec2(0.0, 0.0), Vec2(100.0, 0.0), 1.0);
    // With friction, distance < 100 * 1 = 100, but > 0.
    TEST_ASSERT(pos.x > 0.0);
    TEST_ASSERT(pos.x < 100.0);
    TEST_ASSERT_EQ(pos.y, 0.0);
    return true;
}

REGISTER_TEST(predict_position_rejects_negative_time) {
    Vec2 pos = PredictPosition(Vec2(0.0, 0.0), Vec2(10.0, 0.0), -1.0);
    TEST_ASSERT_EQ(pos.x, 0.0);
    TEST_ASSERT_EQ(pos.y, 0.0);
    return true;
}

// ---------------------------------------------------------------------------
// Numerical stability / invalid input tests
// ---------------------------------------------------------------------------

REGISTER_TEST(is_finite_detects_nan_inf) {
    TEST_ASSERT(IsFinite(Vec2(1.0, 2.0)));
    TEST_ASSERT(!IsFinite(Vec2(NAN, 2.0)));
    TEST_ASSERT(!IsFinite(Vec2(1.0, INFINITY)));
    TEST_ASSERT(!IsFinite(Vec2(-INFINITY, 2.0)));
    return true;
}

REGISTER_TEST(clamp_behavior) {
    TEST_ASSERT_EQ(Clamp(5.0, 0.0, 10.0), 5.0);
    TEST_ASSERT_EQ(Clamp(-1.0, 0.0, 10.0), 0.0);
    TEST_ASSERT_EQ(Clamp(20.0, 0.0, 10.0), 10.0);
    TEST_ASSERT_EQ(Clamp(NAN, 0.0, 10.0), 0.0);
    return true;
}

REGISTER_TEST(approx_equal) {
    TEST_ASSERT(ApproxEqual(1.0, 1.0 + kEpsilon / 2.0));
    TEST_ASSERT(!ApproxEqual(1.0, 2.0));
    TEST_ASSERT(!ApproxEqual(NAN, 1.0));
    TEST_ASSERT(!ApproxEqual(INFINITY, INFINITY));
    return true;
}

REGISTER_TEST(length_non_finite_returns_zero) {
    TEST_ASSERT_EQ(Length(Vec2(NAN, 0.0)), 0.0);
    TEST_ASSERT_EQ(Length(Vec2(INFINITY, 0.0)), 0.0);
    return true;
}

REGISTER_TEST(distance_non_finite_returns_zero) {
    TEST_ASSERT_EQ(Distance(Vec2(NAN, 0.0), Vec2(1.0, 1.0)), 0.0);
    TEST_ASSERT_EQ(Distance(Vec2(0.0, 0.0), Vec2(INFINITY, 1.0)), 0.0);
    return true;
}
