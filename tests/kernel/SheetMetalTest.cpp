// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/kernel/Error.h>
#include <lcad/kernel/Measure.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Plane.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/SubShapes.h>
#include <lcad/kernel/Transform.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

using namespace lcad::kernel;
using Catch::Matchers::WithinAbs;

namespace {

const double pi = 3.14159265358979323846;

struct Corner {
    double u;
    double v;
};

OutlineCurve segment(const Plane& plane, Corner a, Corner b, const std::string& name) {
    return {makeSegment(toWorld(plane, a.u, a.v), toWorld(plane, b.u, b.v)), name};
}

// An arc around `c` from `a` counter-clockwise to `b`.
OutlineCurve arc(const Plane& plane, Corner c, Corner a, Corner b, const std::string& name) {
    return {makeArcEdge(plane, c.u, c.v, a.u, a.v, b.u, b.v), name};
}

// An L of sheet 2 thick, 20 wide (Y from -20 to 0), its outside: along the bottom (Z = 0) from
// X = 0 to 40, round a bend of inside radius 3 about (40, 5) in XZ, and up X = 45 to Z = 30.
NamedShape bracket() {
    const Plane p = planeXZ();
    const std::vector<OutlineCurve> outline{
        segment(p, {0, 0}, {40, 0}, "1"),   arc(p, {40, 5}, {40, 0}, {45, 5}, "2"),
        segment(p, {45, 5}, {45, 30}, "3"), segment(p, {45, 30}, {43, 30}, "4"),
        segment(p, {43, 30}, {43, 5}, "5"), arc(p, {40, 5}, {40, 2}, {43, 5}, "6"),
        segment(p, {40, 2}, {0, 2}, "7"),   segment(p, {0, 2}, {0, 0}, "8"),
    };
    return pull(p, {Region{outline, {}}}, 0.0, 20.0, "1");
}

// A channel of sheet 2 thick, 20 wide: a bottom 60 across outside, and two sides 30 up, with
// bends of inside radius 3.
NamedShape channel() {
    const Plane p = planeXZ();
    const std::vector<OutlineCurve> outline{
        arc(p, {5, 5}, {0, 5}, {5, 0}, "1"),    segment(p, {5, 0}, {55, 0}, "2"),
        arc(p, {55, 5}, {55, 0}, {60, 5}, "3"), segment(p, {60, 5}, {60, 30}, "4"),
        segment(p, {60, 30}, {58, 30}, "5"),    segment(p, {58, 30}, {58, 5}, "6"),
        arc(p, {55, 5}, {55, 2}, {58, 5}, "7"), segment(p, {55, 2}, {5, 2}, "8"),
        arc(p, {5, 5}, {2, 5}, {5, 2}, "9"),    segment(p, {2, 5}, {2, 30}, "10"),
        segment(p, {2, 30}, {0, 30}, "11"),     segment(p, {0, 30}, {0, 5}, "12"),
    };
    return pull(p, {Region{outline, {}}}, 0.0, 20.0, "1");
}

// The flat face of a shape whose outward normal is `normal` and that passes through `at`.
int flatFace(const NamedShape& shape, const Vector& normal, const Point& at) {
    for (int i = 0; i < subShapeCount(shape.shape, SubShapeKind::Face); ++i) {
        const auto plane = planeOfFace(subShape(shape.shape, SubShapeKind::Face, i));
        if (plane && std::abs(plane->normal.x - normal.x) < 1e-9 &&
            std::abs(plane->normal.y - normal.y) < 1e-9 &&
            std::abs(plane->normal.z - normal.z) < 1e-9 && std::abs(toLocal(*plane, at).w) < 1e-9) {
            return i;
        }
    }
    return -1;
}

} // namespace

TEST_CASE("A bent sheet is laid out flat, its bends their neutral length", "[kernel][sheet]") {
    const NamedShape l = bracket();
    REQUIRE(isValid(l.shape));
    const int bottom = flatFace(l, {0, 0, -1}, {10, -10, 0});
    REQUIRE(bottom >= 0);

    const SheetFacts facts = sheetFacts(l, bottom);
    CHECK_THAT(facts.thickness, WithinAbs(2.0, 1e-6));
    CHECK(facts.bends == 1);
    CHECK_THAT(facts.innerRadius, WithinAbs(3.0, 1e-6));

    // 40 along the bottom, 25 up the side, and a quarter turn at radius 3 + 0.44 x 2 between.
    const double length = 40.0 + 25.0 + pi / 2.0 * (3.0 + 0.44 * 2.0);
    const NamedShape flat = unfold(l, bottom, 0.44, "2");
    REQUIRE(isValid(flat.shape));
    CHECK_THAT(volume(flat.shape), WithinAbs(length * 20.0 * 2.0, 1e-3));
    const auto box = boundingBox(flat.shape);
    REQUIRE(box);
    // The bottom stays where it is; the side is laid out on along X.
    CHECK_THAT(box->min.x, WithinAbs(0.0, 1e-6));
    CHECK_THAT(box->max.x, WithinAbs(length, 1e-4));
    CHECK_THAT(box->min.y, WithinAbs(-20.0, 1e-6));
    CHECK_THAT(box->max.y, WithinAbs(0.0, 1e-6));
    CHECK_THAT(box->min.z, WithinAbs(0.0, 1e-6));
    CHECK_THAT(box->max.z, WithinAbs(2.0, 1e-6));
    CHECK(countTopology(flat.shape).faces == 6);
    for (const std::string& name : flat.faceNames) {
        CHECK(name.rfind("2/flat/", 0) == 0);
    }

    // With a line across the middle of the bend, on the face laid flat.
    const NamedShape lined = unfold(l, bottom, 0.44, "2", true);
    REQUIRE(isValid(lined.shape));
    CHECK(countTopology(lined.shape).faces == 7);
    CHECK_THAT(volume(lined.shape), WithinAbs(length * 40.0, 1e-3));
    const double middle = 40.0 + pi / 4.0 * (3.0 + 0.44 * 2.0);
    bool marked = false;
    for (int i = 0; i < subShapeCount(lined.shape, SubShapeKind::Edge); ++i) {
        const auto edge = boundingBox(subShape(lined.shape, SubShapeKind::Edge, i));
        marked = marked ||
                 (std::abs(edge->min.x - middle) < 1e-6 && std::abs(edge->max.x - middle) < 1e-6 &&
                  std::abs(edge->max.z) < 1e-6 && edge->max.y - edge->min.y > 19.9);
    }
    CHECK(marked);

    // From the inside of the bend, the same length; another K factor, another.
    const int top = flatFace(l, {0, 0, 1}, {10, -10, 2});
    REQUIRE(top >= 0);
    const NamedShape fromTop = unfold(l, top, 0.44, "2");
    CHECK_THAT(volume(fromTop.shape), WithinAbs(length * 40.0, 1e-3));
    CHECK_THAT(boundingBox(fromTop.shape)->max.z, WithinAbs(2.0, 1e-6));
    const NamedShape loose = unfold(l, bottom, 0.0, "2");
    CHECK_THAT(boundingBox(loose.shape)->max.x, WithinAbs(65.0 + pi / 2.0 * 3.0, 1e-4));

    // From the side: it stays, and the bottom comes down below it.
    const int side = flatFace(l, {1, 0, 0}, {45, -10, 20});
    REQUIRE(side >= 0);
    const NamedShape fromSide = unfold(l, side, 0.44, "2");
    const auto sideBox = boundingBox(fromSide.shape);
    CHECK_THAT(sideBox->min.x, WithinAbs(43.0, 1e-6));
    CHECK_THAT(sideBox->max.x, WithinAbs(45.0, 1e-6));
    CHECK_THAT(sideBox->max.z, WithinAbs(30.0, 1e-6));
    CHECK_THAT(sideBox->min.z, WithinAbs(30.0 - length, 1e-4));

    // Two bends, one after the other along the way.
    const NamedShape u = channel();
    const int base = flatFace(u, {0, 0, -1}, {30, -10, 0});
    REQUIRE(base >= 0);
    CHECK(sheetFacts(u, base).bends == 2);
    const double across = 50.0 + 2.0 * 25.0 + 2.0 * pi / 2.0 * (3.0 + 0.44 * 2.0);
    const NamedShape opened = unfold(u, base, 0.44, "3");
    REQUIRE(isValid(opened.shape));
    const auto openedBox = boundingBox(opened.shape);
    CHECK_THAT(openedBox->max.x - openedBox->min.x, WithinAbs(across, 1e-4));
    CHECK_THAT(openedBox->min.x, WithinAbs(30.0 - across / 2.0, 1e-4));
    CHECK_THAT(volume(opened.shape), WithinAbs(across * 40.0, 1e-3));

    // A hole in a flat part goes with it; one through the bend comes out laid flat too.
    const NamedShape drilled = combine(
        l, nameFaces(placed(makeCylinder(3.0, 10.0), translation({20.0, -10.0, -1.0})), "5/"),
        Combination::Cut);
    const int drilledBottom = flatFace(drilled, {0, 0, -1}, {10, -10, 0});
    REQUIRE(drilledBottom >= 0);
    const NamedShape drilledFlat = unfold(drilled, drilledBottom, 0.44, "2");
    REQUIRE(isValid(drilledFlat.shape));
    CHECK_THAT(volume(drilledFlat.shape), WithinAbs((length * 20.0 - pi * 9.0) * 2.0, 1e-3));
    const double s = std::sqrt(0.5);
    const NamedShape pierced = combine(
        l,
        nameFaces(placed(makeCylinder(1.5, 10.0), frameAt({40.0, -10.0, 5.0}, {s, 0, -s})), "6/"),
        Combination::Cut);
    const int piercedBottom = flatFace(pierced, {0, 0, -1}, {10, -10, 0});
    REQUIRE(piercedBottom >= 0);
    const NamedShape piercedFlat = unfold(pierced, piercedBottom, 0.44, "2");
    REQUIRE(isValid(piercedFlat.shape));
    CHECK(countTopology(piercedFlat.shape).faces == 7);
    CHECK(volume(piercedFlat.shape) < length * 40.0 - 1.0);
    CHECK_THAT(boundingBox(piercedFlat.shape)->max.x, WithinAbs(length, 1e-4));

    // What cannot be unfolded.
    CHECK_THROWS_AS(unfold(l, bottom, 1.5, "2"), std::invalid_argument);
    CHECK_THROWS_AS(unfold(l, bottom, -0.1, "2"), std::invalid_argument);
    int bend = -1;
    for (int i = 0; i < subShapeCount(l.shape, SubShapeKind::Face); ++i) {
        if (!planeOfFace(subShape(l.shape, SubShapeKind::Face, i))) {
            bend = i;
        }
    }
    REQUIRE(bend >= 0);
    CHECK_THROWS_AS(unfold(l, bend, 0.44, "2"), Error);
    const NamedShape ball = nameFaces(makeSphere(10.0), "7/");
    CHECK_THROWS_AS(unfold(ball, 0, 0.44, "2"), Error);
}

namespace {

// The straight edge of a shape that runs along Y at (x, z).
int edgeAlongY(const NamedShape& shape, double x, double z) {
    for (int i = 0; i < subShapeCount(shape.shape, SubShapeKind::Edge); ++i) {
        const auto box = boundingBox(subShape(shape.shape, SubShapeKind::Edge, i));
        if (box && std::abs(box->min.x - x) < 1e-6 && std::abs(box->max.x - x) < 1e-6 &&
            std::abs(box->min.z - z) < 1e-6 && std::abs(box->max.z - z) < 1e-6 &&
            box->max.y - box->min.y > 1.0) {
            return i;
        }
    }
    return -1;
}

} // namespace

TEST_CASE("A sheet's edges take flanges, which lay out flat again", "[kernel][sheet]") {
    // A plate 40 by 20, 2 thick.
    const Plane p = planeXY();
    const NamedShape plate =
        pull(p,
             {Region{{segment(p, {0, 0}, {40, 0}, "1"), segment(p, {40, 0}, {40, 20}, "2"),
                      segment(p, {40, 20}, {0, 20}, "3"), segment(p, {0, 20}, {0, 0}, "4")},
                     {}}},
             0.0, 2.0, "1");
    const int right = edgeAlongY(plate, 40.0, 2.0);
    const int left = edgeAlongY(plate, 0.0, 2.0);
    REQUIRE(right >= 0);
    REQUIRE(left >= 0);
    const double bend = pi / 4.0 * (25.0 - 9.0) * 20.0;

    // Up from the right edge: a bend of inside radius 3, and 20 more.
    const NamedShape l = edgeFlanges(plate, {right}, 20.0, pi / 2.0, 3.0, false, "2");
    REQUIRE(isValid(l.shape));
    CHECK_THAT(volume(l.shape), WithinAbs(1600.0 + bend + 800.0, 1e-3));
    auto box = boundingBox(l.shape);
    CHECK_THAT(box->max.x, WithinAbs(45.0, 1e-6));
    CHECK_THAT(box->max.z, WithinAbs(25.0, 1e-6));
    CHECK_THAT(box->min.z, WithinAbs(0.0, 1e-6));
    bool named = false;
    for (const std::string& name : l.faceNames) {
        named = named || name.rfind("2/flange/1/", 0) == 0;
    }
    CHECK(named);
    // The plate's faces keep their names.
    for (const std::string& name : plate.faceNames) {
        if (name.find("/side/2") == std::string::npos) {
            CHECK(findFace(l, name) >= 0);
        }
    }
    // Laid out flat, it is the plate again, longer by the flange and the bend.
    const int under = flatFace(l, {0, 0, -1}, {10, 10, 0});
    REQUIRE(under >= 0);
    CHECK(sheetFacts(l, under).bends == 1);
    const double flat = 40.0 + 20.0 + pi / 2.0 * (3.0 + 0.44 * 2.0);
    CHECK_THAT(boundingBox(unfold(l, under, 0.44, "3").shape)->max.x, WithinAbs(flat, 1e-4));

    // Down instead; and at 45 degrees.
    const NamedShape down = edgeFlanges(plate, {right}, 20.0, pi / 2.0, 3.0, true, "2");
    REQUIRE(isValid(down.shape));
    box = boundingBox(down.shape);
    CHECK_THAT(box->min.z, WithinAbs(-23.0, 1e-6));
    CHECK_THAT(box->max.z, WithinAbs(2.0, 1e-6));
    CHECK_THAT(volume(down.shape), WithinAbs(1600.0 + bend + 800.0, 1e-3));
    const NamedShape slanted = edgeFlanges(plate, {right}, 20.0, pi / 4.0, 3.0, false, "2");
    REQUIRE(isValid(slanted.shape));
    CHECK_THAT(volume(slanted.shape), WithinAbs(1600.0 + bend / 2.0 + 800.0, 1e-3));

    // Both ends at once: a channel.
    const NamedShape u = edgeFlanges(plate, {left, right}, 20.0, pi / 2.0, 3.0, false, "2");
    REQUIRE(isValid(u.shape));
    CHECK(countTopology(u.shape).solids == 1);
    CHECK_THAT(volume(u.shape), WithinAbs(1600.0 + 2.0 * (bend + 800.0), 1e-3));
    box = boundingBox(u.shape);
    CHECK_THAT(box->min.x, WithinAbs(-5.0, 1e-6));
    CHECK_THAT(box->max.x, WithinAbs(45.0, 1e-6));

    // A sharp bend, with no inside radius.
    const NamedShape sharp = edgeFlanges(plate, {right}, 20.0, pi / 2.0, 0.0, false, "2");
    REQUIRE(isValid(sharp.shape));
    CHECK_THAT(volume(sharp.shape), WithinAbs(1600.0 + pi * 4.0 / 4.0 * 20.0 + 800.0, 1e-3));

    // Folded right back over itself: a hem, which lays out flat too.
    const NamedShape hem = edgeFlanges(plate, {right}, 20.0, pi, 1.0, false, "2");
    REQUIRE(isValid(hem.shape));
    CHECK_THAT(volume(hem.shape), WithinAbs(1600.0 + pi / 2.0 * (9.0 - 1.0) * 20.0 + 800.0, 1e-3));
    box = boundingBox(hem.shape);
    CHECK_THAT(box->max.x, WithinAbs(43.0, 1e-6));
    CHECK_THAT(box->max.z, WithinAbs(6.0, 1e-6));
    const int hemUnder = flatFace(hem, {0, 0, -1}, {10, 10, 0});
    REQUIRE(hemUnder >= 0);
    CHECK_THAT(boundingBox(unfold(hem, hemUnder, 0.44, "3").shape)->max.x,
               WithinAbs(60.0 + pi * (1.0 + 0.44 * 2.0), 1e-4));
    CHECK_THROWS_AS(edgeFlanges(plate, {right}, 20.0, pi, 0.0, false, "2"), std::invalid_argument);

    CHECK_THROWS_AS(edgeFlanges(plate, {right}, 0.0, pi / 2.0, 3.0, false, "2"),
                    std::invalid_argument);
    CHECK_THROWS_AS(edgeFlanges(plate, {right}, 20.0, pi * 1.01, 3.0, false, "2"),
                    std::invalid_argument);
    CHECK_THROWS_AS(edgeFlanges(plate, {right}, 20.0, pi / 2.0, -1.0, false, "2"),
                    std::invalid_argument);
    CHECK_THROWS_AS(edgeFlanges(plate, {}, 20.0, pi / 2.0, 3.0, false, "2"), std::invalid_argument);
    // Not on the round edge of the bend.
    int curved = -1;
    for (int i = 0; i < subShapeCount(l.shape, SubShapeKind::Edge); ++i) {
        const auto box2 = boundingBox(subShape(l.shape, SubShapeKind::Edge, i));
        if (box2 && box2->max.y - box2->min.y < 1e-6 && box2->max.x - box2->min.x > 1.0 &&
            box2->max.z - box2->min.z > 1.0) {
            curved = i;
        }
    }
    REQUIRE(curved >= 0);
    CHECK_THROWS_AS(edgeFlanges(l, {curved}, 20.0, pi / 2.0, 3.0, false, "2"), Error);
}

TEST_CASE("Flanges on edges that meet leave the corner open, and lay out flat", "[kernel][sheet]") {
    // A plate 40 by 20, flanged up along its right end and its back.
    const Plane p = planeXY();
    const NamedShape plate =
        pull(p,
             {Region{{segment(p, {0, 0}, {40, 0}, "1"), segment(p, {40, 0}, {40, 20}, "2"),
                      segment(p, {40, 20}, {0, 20}, "3"), segment(p, {0, 20}, {0, 0}, "4")},
                     {}}},
             0.0, 2.0, "1");
    const int right = edgeAlongY(plate, 40.0, 2.0);
    int back = -1;
    for (int i = 0; i < subShapeCount(plate.shape, SubShapeKind::Edge); ++i) {
        const auto box = boundingBox(subShape(plate.shape, SubShapeKind::Edge, i));
        if (std::abs(box->min.y - 20) < 1e-6 && std::abs(box->max.y - 20) < 1e-6 &&
            std::abs(box->min.z - 2) < 1e-6 && std::abs(box->max.z - 2) < 1e-6) {
            back = i;
        }
    }
    REQUIRE(back >= 0);
    const NamedShape both = edgeFlanges(plate, {right, back}, 20.0, pi / 2.0, 3.0, false, "2");
    CHECK(isValid(both.shape));
    CHECK(countTopology(both.shape).solids == 1);
    const int under = flatFace(both, {0, 0, -1}, {10, 10, 0});
    REQUIRE(under >= 0);
    const NamedShape flat = unfold(both, under, 0.44, "3");
    CHECK(isValid(flat.shape));
    const double ba = pi / 2.0 * (3.0 + 0.44 * 2.0);
    CHECK_THAT(volume(flat.shape), WithinAbs(2.0 * (800.0 + 60.0 * (ba + 20.0)), 1e-3));
}
