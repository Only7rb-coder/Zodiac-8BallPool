#include "test.h"

#include <cmath>

#include "zodiac/types.h"

REGISTER_TEST(vec2d_construction_and_operators) {
    Vec2d a(3.0, 4.0);
    Vec2d b(1.0, 2.0);
    Vec2d c = a + b;
    TEST_ASSERT_EQ(c.x, 4.0);
    TEST_ASSERT_EQ(c.y, 6.0);
    Vec2d d = a - b;
    TEST_ASSERT_EQ(d.x, 2.0);
    TEST_ASSERT_EQ(d.y, 2.0);
    Vec2d e = a * 2.0;
    TEST_ASSERT_EQ(e.x, 6.0);
    TEST_ASSERT_EQ(e.y, 8.0);
    Vec2d neg = -a;
    TEST_ASSERT_EQ(neg.x, -3.0);
    TEST_ASSERT_EQ(neg.y, -4.0);
    return true;
}

REGISTER_TEST(vec2d_square_and_length) {
    Vec2d a(3.0, 4.0);
    TEST_ASSERT_EQ(a.square(), 25.0);
    TEST_ASSERT(a.x == 3.0 && a.y == 4.0);
    Vec2d zero(0.0, 0.0);
    TEST_ASSERT(!static_cast<bool>(zero));
    TEST_ASSERT(static_cast<bool>(a));
    return true;
}

REGISTER_TEST(vec2d_equality) {
    Vec2d a(1.5, 2.5);
    Vec2d b(1.5, 2.5);
    Vec2d c(1.5, 2.6);
    TEST_ASSERT(a == b);
    TEST_ASSERT(!(a == c));
    TEST_ASSERT(a != c);
    return true;
}

REGISTER_TEST(point2d_alias) {
    Point2D p(10.0, 20.0);
    TEST_ASSERT_EQ(p.x, 10.0);
    TEST_ASSERT_EQ(p.y, 20.0);
    TEST_ASSERT_EQ(Point2D{}.x, 0.0);
    return true;
}
