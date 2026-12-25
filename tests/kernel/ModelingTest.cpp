// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/kernel/Error.h>
#include <lcad/kernel/Measure.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Plane.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/SubShapes.h>
#include <lcad/kernel/Transform.h>

#include <Tolerances.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace lcad::kernel;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

const double pi = 3.14159265358979323846;

// The outline of a rectangle from (x, y) to (x + w, y + h) on a plane, with its four sides
// named "1" to "4": bottom, right, top, left.
std::vector<OutlineCurve> rectangle(const Plane& plane, double x, double y, double w, double h,
                                    int firstName = 1) {
    const auto at = [&plane](double u, double v) { return toWorld(plane, u, v); };
    return {{makeSegment(at(x, y), at(x + w, y)), std::to_string(firstName)},
            {makeSegment(at(x + w, y), at(x + w, y + h)), std::to_string(firstName + 1)},
            {makeSegment(at(x + w, y + h), at(x, y + h)), std::to_string(firstName + 2)},
            {makeSegment(at(x, y + h), at(x, y)), std::to_string(firstName + 3)}};
}

std::vector<OutlineCurve> circle(const Plane& plane, double u, double v, double radius,
                                 const std::string& name) {
    return {{makeCircleEdge(plane, u, v, radius), name}};
}

// A plate of w by h, pulled `thickness` up from the XY plane, as feature "7".
NamedShape plate(double w, double h, double thickness) {
    return pull(planeXY(), {Region{rectangle(planeXY(), 0.0, 0.0, w, h), {}}}, 0.0, thickness, "7");
}

std::set<std::string> asSet(const std::vector<std::string>& names) {
    return {names.begin(), names.end()};
}

// The edges that lie between two side faces of feature "7": the upright ones of a plate.
std::vector<int> uprightEdges(const NamedShape& shape) {
    std::vector<int> found;
    const std::vector<std::string> names = edgeNames(shape);
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::size_t bar = names[i].find('|');
        if (bar != std::string::npos && names[i].compare(0, 7, "7/side/") == 0 &&
            names[i].compare(bar + 1, 7, "7/side/") == 0) {
            found.push_back(static_cast<int>(i));
        }
    }
    return found;
}

} // namespace

TEST_CASE("Pull makes a solid of an outline, and names its faces", "[kernel][modeling]") {
    const NamedShape solid = plate(40.0, 25.0, 10.0);
    CHECK_THAT(volume(solid.shape), WithinRel(10000.0, 1e-9));
    CHECK(countTopology(solid.shape).solids == 1);
    REQUIRE(solid.faceNames.size() == 6);
    REQUIRE(subShapeCount(solid.shape, SubShapeKind::Face) == 6);
    CHECK(asSet(solid.faceNames) == std::set<std::string>{"7/side/1", "7/side/2", "7/side/3",
                                                          "7/side/4", "7/start/1", "7/end/1"});

    // Each name is on the face it describes: the end is the top, at z = 10, with the area of
    // the outline; the side made from the bottom line of the rectangle lies at y = 0.
    const int top = findFace(solid, "7/end/1");
    REQUIRE(top >= 0);
    const Shape topFace = subShape(solid.shape, SubShapeKind::Face, top);
    CHECK_THAT(surfaceArea(topFace), WithinRel(1000.0, 1e-9));
    CHECK_THAT(boundingBox(topFace)->min.z, WithinAbs(10.0, 1e-9));
    const Shape bottomSide = subShape(solid.shape, SubShapeKind::Face, findFace(solid, "7/side/1"));
    CHECK_THAT(surfaceArea(bottomSide), WithinRel(400.0, 1e-9));
    CHECK_THAT(boundingBox(bottomSide)->max.y, WithinAbs(0.0, 1e-9));
    CHECK_THAT(
        boundingBox(subShape(solid.shape, SubShapeKind::Face, findFace(solid, "7/start/1")))->max.z,
        WithinAbs(0.0, 1e-9));
    CHECK(findFace(solid, "7/side/9") == -1);

    // Every edge has a name of its own, made of the two faces it lies between.
    const std::vector<std::string> edges = edgeNames(solid);
    REQUIRE(edges.size() == 12);
    CHECK(asSet(edges).size() == 12);
    const int topFront = findEdge(solid, "7/end/1|7/side/1#0");
    REQUIRE(topFront >= 0);
    const Shape edge = subShape(solid.shape, SubShapeKind::Edge, topFront);
    CHECK_THAT(length(edge), WithinRel(40.0, 1e-9));
    CHECK_THAT(boundingBox(edge)->min.z, WithinAbs(10.0, 1e-9));
    CHECK_THAT(boundingBox(edge)->max.y, WithinAbs(0.0, 1e-9));
    CHECK(findEdge(solid, "7/end/1|7/side/9#0") == -1);
    CHECK(uprightEdges(solid).size() == 4);
}

TEST_CASE("Corners are named by the faces that meet at them", "[kernel][modeling]") {
    const NamedShape solid = plate(60.0, 40.0, 10.0);
    const std::vector<std::string> corners = vertexNames(solid);
    REQUIRE(corners.size() == 8);
    CHECK(asSet(corners).size() == 8);
    for (const std::string& name : corners) {
        CHECK(name.rfind("corner:", 0) == 0);
        // Three faces meet at each corner of a box.
        CHECK(std::count(name.begin(), name.end(), '|') == 2);
    }
    // The names stay with their corners when the plate changes size.
    const NamedShape larger = plate(90.0, 30.0, 4.0);
    CHECK(asSet(vertexNames(larger)) == asSet(corners));
    for (const std::string& name : corners) {
        const auto a =
            pointOfVertex(subShape(solid.shape, SubShapeKind::Vertex, findVertex(solid, name)));
        const auto b =
            pointOfVertex(subShape(larger.shape, SubShapeKind::Vertex, findVertex(larger, name)));
        REQUIRE(a.has_value());
        REQUIRE(b.has_value());
        CHECK((a->x > 1.0) == (b->x > 1.0));
        CHECK((a->y > 1.0) == (b->y > 1.0));
        CHECK((a->z > 1.0) == (b->z > 1.0));
    }
    CHECK(findVertex(solid, "corner:nothing#0") == -1);
    CHECK_FALSE(pointOfVertex(solid.shape).has_value());
}

TEST_CASE("The names do not change when the outline is given another size", "[kernel][modeling]") {
    const NamedShape smallPlate = plate(40.0, 25.0, 10.0);
    const NamedShape large = plate(95.5, 31.0, 4.0);
    CHECK(asSet(smallPlate.faceNames) == asSet(large.faceNames));
    CHECK(asSet(edgeNames(smallPlate)) == asSet(edgeNames(large)));
    // And a name still means the same face: the side made from the rectangle's right side.
    const Shape right = subShape(large.shape, SubShapeKind::Face, findFace(large, "7/side/2"));
    CHECK_THAT(boundingBox(right)->min.x, WithinAbs(95.5, 1e-9));
    CHECK_THAT(surfaceArea(right), WithinRel(31.0 * 4.0, 1e-9));
}

TEST_CASE("Pull goes where it is told, on any plane, around holes", "[kernel][modeling]") {
    SECTION("downward, and to both sides") {
        const Region region{rectangle(planeXY(), 0.0, 0.0, 40.0, 25.0), {}};
        const NamedShape down = pull(planeXY(), {region}, 0.0, -10.0, "7");
        CHECK_THAT(volume(down.shape), WithinRel(10000.0, 1e-9));
        CHECK_THAT(boundingBox(down.shape)->min.z, WithinAbs(-10.0, 1e-9));
        CHECK_THAT(boundingBox(down.shape)->max.z, WithinAbs(0.0, 1e-9));
        // The start is the lower end, whichever way it was asked for.
        CHECK_THAT(
            boundingBox(subShape(down.shape, SubShapeKind::Face, findFace(down, "7/start/1")))
                ->max.z,
            WithinAbs(-10.0, 1e-9));

        const NamedShape both = pull(planeXY(), {region}, -3.0, 7.0, "7");
        CHECK_THAT(volume(both.shape), WithinRel(10000.0, 1e-9));
        CHECK_THAT(boundingBox(both.shape)->min.z, WithinAbs(-3.0, 1e-9));
        CHECK_THAT(boundingBox(both.shape)->max.z, WithinAbs(7.0, 1e-9));
    }
    SECTION("on the front plane, along its normal") {
        // The XZ plane is looked at from -Y, so pulling it forward goes toward -Y.
        const NamedShape solid = pull(
            planeXZ(), {Region{rectangle(planeXZ(), 0.0, 0.0, 40.0, 25.0), {}}}, 0.0, 10.0, "7");
        CHECK_THAT(volume(solid.shape), WithinRel(10000.0, 1e-9));
        CHECK_THAT(boundingBox(solid.shape)->min.y, WithinAbs(-10.0, 1e-9));
        CHECK_THAT(boundingBox(solid.shape)->max.z, WithinAbs(25.0, 1e-9));
    }
    SECTION("a region with a hole leaves the hole") {
        const Region region{rectangle(planeXY(), 0.0, 0.0, 40.0, 25.0),
                            {circle(planeXY(), 20.0, 12.5, 5.0, "5")}};
        CHECK_THAT(surfaceArea(makeRegionFace(planeXY(), region)),
                   WithinRel(1000.0 - pi * 25.0, 1e-9));
        const NamedShape solid = pull(planeXY(), {region}, 0.0, 10.0, "7");
        CHECK_THAT(volume(solid.shape), WithinRel((1000.0 - pi * 25.0) * 10.0, 1e-9));
        REQUIRE(solid.faceNames.size() == 7);
        // The wall of the hole is named after the circle.
        const int wall = findFace(solid, "7/side/5");
        REQUIRE(wall >= 0);
        CHECK_THAT(surfaceArea(subShape(solid.shape, SubShapeKind::Face, wall)),
                   WithinRel(2.0 * pi * 5.0 * 10.0, 1e-9));
    }
    SECTION("regions that share a side become one solid") {
        const Region left{rectangle(planeXY(), 0.0, 0.0, 20.0, 25.0, 1), {}};
        const Region right{rectangle(planeXY(), 20.0, 0.0, 20.0, 25.0, 11), {}};
        const NamedShape solid = pull(planeXY(), {left, right}, 0.0, 10.0, "7");
        CHECK_THAT(volume(solid.shape), WithinRel(10000.0, 1e-9));
        CHECK(countTopology(solid.shape).solids == 1);
        // No wall between them, and the tops and bottoms have become one face each.
        CHECK(solid.faceNames.size() == 6);
        CHECK(findFace(solid, "7/end/1") >= 0);
        CHECK(asSet(solid.faceNames).size() == solid.faceNames.size());
    }
    SECTION("what cannot be pulled is refused") {
        const Region region{rectangle(planeXY(), 0.0, 0.0, 40.0, 25.0), {}};
        CHECK_THROWS_AS(pull(planeXY(), {region}, 0.0, 0.0, "7"), std::invalid_argument);
        CHECK_THROWS_AS(pull(planeXY(), {}, 0.0, 5.0, "7"), std::invalid_argument);
        // Three sides of a rectangle are no outline.
        Region open = region;
        open.outer.pop_back();
        CHECK_THROWS_AS(pull(planeXY(), {open}, 0.0, 5.0, "7"), Error);
        CHECK_THROWS_AS(makeRegionFace(planeXY(), open), Error);
    }
}

TEST_CASE("Combining solids keeps the names of the faces that survive", "[kernel][modeling]") {
    const NamedShape body = plate(40.0, 25.0, 10.0);
    // A round post standing on the plate, and reaching 5 into it: feature "9".
    const Plane top = makePlane({0.0, 0.0, 10.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const NamedShape post =
        pull(top, {Region{circle(top, 20.0, 12.5, 5.0, "3"), {}}}, -5.0, 8.0, "9");

    SECTION("join") {
        const NamedShape joined = combine(body, post, Combination::Join);
        CHECK_THAT(volume(joined.shape), WithinRel(10000.0 + pi * 25.0 * 8.0, 1e-9));
        CHECK(countTopology(joined.shape).solids == 1);
        // The plate's six faces, the post's wall, and the post's top. What was inside is gone.
        CHECK(asSet(joined.faceNames) == std::set<std::string>{"7/side/1", "7/side/2", "7/side/3",
                                                               "7/side/4", "7/start/1", "7/end/1",
                                                               "9/side/3", "9/end/3"});
        // The plate's top keeps its name with a hole cut into it by the post.
        CHECK_THAT(
            surfaceArea(subShape(joined.shape, SubShapeKind::Face, findFace(joined, "7/end/1"))),
            WithinRel(1000.0 - pi * 25.0, 1e-9));
        // The edge where the post meets the plate is the one between those two faces.
        const int foot = findEdge(joined, "7/end/1|9/side/3#0");
        REQUIRE(foot >= 0);
        CHECK_THAT(length(subShape(joined.shape, SubShapeKind::Edge, foot)),
                   WithinRel(2.0 * pi * 5.0, 1e-9));
    }
    SECTION("cut") {
        const NamedShape cut = combine(body, post, Combination::Cut);
        CHECK_THAT(volume(cut.shape), WithinRel(10000.0 - pi * 25.0 * 5.0, 1e-9));
        // A blind hole: its wall is the tool's side, its floor the tool's start.
        CHECK(asSet(cut.faceNames) == std::set<std::string>{"7/side/1", "7/side/2", "7/side/3",
                                                            "7/side/4", "7/start/1", "7/end/1",
                                                            "9/side/3", "9/start/3"});
        CHECK_THAT(surfaceArea(subShape(cut.shape, SubShapeKind::Face, findFace(cut, "9/start/3"))),
                   WithinRel(pi * 25.0, 1e-9));
    }
    SECTION("intersect") {
        const NamedShape common = combine(body, post, Combination::Intersect);
        CHECK_THAT(volume(common.shape), WithinRel(pi * 25.0 * 5.0, 1e-9));
        CHECK(findFace(common, "9/side/3") >= 0);
        CHECK(findFace(common, "7/end/1") >= 0);
        CHECK(findFace(common, "7/side/1") == -1);
    }
    SECTION("a cut that leaves nothing, and solids that do not meet, say so") {
        const NamedShape cover = pull(
            planeXY(), {Region{rectangle(planeXY(), -5.0, -5.0, 50.0, 35.0), {}}}, -1.0, 11.0, "9");
        try {
            (void)combine(body, cover, Combination::Cut);
            FAIL("the cut should have been refused");
        } catch (const Error& failure) {
            CHECK(failure.reason() == "the cut leaves nothing of the body");
        }
        const NamedShape distant = pull(
            planeXY(), {Region{rectangle(planeXY(), 100.0, 0.0, 5.0, 5.0), {}}}, 0.0, 5.0, "9");
        try {
            (void)combine(body, distant, Combination::Intersect);
            FAIL("the intersection should have been refused");
        } catch (const Error& failure) {
            CHECK(failure.reason() == "the two do not overlap");
        }
        // Joined, they are two solids in one shape.
        const NamedShape both = combine(body, distant, Combination::Join);
        CHECK(countTopology(both.shape).solids == 2);
        CHECK_THAT(volume(both.shape), WithinRel(10125.0, 1e-9));

        // And apart again, each with the names of its own faces.
        const std::vector<NamedShape> apart = separated(both);
        REQUIRE(apart.size() == 2);
        std::size_t faces = 0;
        for (const NamedShape& piece : apart) {
            CHECK(countTopology(piece.shape).solids == 1);
            REQUIRE(static_cast<int>(piece.faceNames.size()) == countTopology(piece.shape).faces);
            faces += piece.faceNames.size();
            for (const std::string& name : piece.faceNames) {
                CHECK(std::count(both.faceNames.begin(), both.faceNames.end(), name) == 1);
            }
        }
        CHECK(faces == both.faceNames.size());
        CHECK(apart[0].faceNames.front() != apart[1].faceNames.front());
        CHECK_THAT(volume(apart[0].shape) + volume(apart[1].shape), WithinRel(10125.0, 1e-9));
        // In the same order whichever way round they were put together.
        const std::vector<NamedShape> again = separated(combine(distant, body, Combination::Join));
        REQUIRE(again.size() == 2);
        CHECK(std::is_permutation(again[0].faceNames.begin(), again[0].faceNames.end(),
                                  apart[0].faceNames.begin(), apart[0].faceNames.end()));
        // One solid is not taken apart.
        CHECK(separated(body).size() == 1);
    }
    SECTION("faces without a history get numbers") {
        const NamedShape box = nameFaces(makeBox(10.0, 10.0, 10.0), "2/f");
        REQUIRE(box.faceNames.size() == 6);
        CHECK(box.faceNames[0] == "2/f0");
        CHECK(box.faceNames[5] == "2/f5");
        CHECK(asSet(edgeNames(box)).size() == 12);
        CHECK(edgeNames(NamedShape{}).empty());
    }
}

TEST_CASE("Fillet and chamfer find their edges by name after the body has changed",
          "[kernel][modeling]") {
    const NamedShape body = plate(40.0, 25.0, 10.0);
    const std::vector<int> corners = uprightEdges(body);
    REQUIRE(corners.size() == 4);

    SECTION("rounding the four upright edges") {
        const NamedShape rounded = fillet(body, corners, 5.0, "8");
        // Each corner loses a square of side r less a quarter disc of radius r.
        CHECK_THAT(volume(rounded.shape), WithinRel((1000.0 - (4.0 - pi) * 25.0) * 10.0, 1e-9));
        // The six faces it had, and four new ones named after the edges they replace.
        REQUIRE(rounded.faceNames.size() == 10);
        int made = 0;
        for (const std::string& name : rounded.faceNames) {
            made += name.compare(0, 7, "8/edge/") == 0 ? 1 : 0;
        }
        CHECK(made == 4);
        for (const char* kept :
             {"7/side/1", "7/side/2", "7/side/3", "7/side/4", "7/start/1", "7/end/1"}) {
            CHECK(findFace(rounded, kept) >= 0);
        }
        CHECK(asSet(rounded.faceNames).size() == 10);
    }
    SECTION("the same edges, by the same names, on a plate of another size") {
        std::vector<std::string> names;
        const std::vector<std::string> all = edgeNames(body);
        for (const int edge : corners) {
            names.push_back(all[static_cast<std::size_t>(edge)]);
        }
        const NamedShape larger = plate(90.0, 60.0, 4.0);
        std::vector<int> found;
        for (const std::string& name : names) {
            const int edge = findEdge(larger, name);
            REQUIRE(edge >= 0);
            // An upright edge, as long as the plate is thick.
            CHECK_THAT(length(subShape(larger.shape, SubShapeKind::Edge, edge)),
                       WithinRel(4.0, 1e-9));
            found.push_back(edge);
        }
        const NamedShape rounded = fillet(larger, found, 5.0, "8");
        CHECK_THAT(volume(rounded.shape), WithinRel((5400.0 - (4.0 - pi) * 25.0) * 4.0, 1e-9));
        // The new faces have the names they had on the smaller plate.
        CHECK(asSet(rounded.faceNames) == asSet(fillet(body, corners, 5.0, "8").faceNames));
    }
    SECTION("beveling one edge") {
        const NamedShape beveled = chamfer(body, {corners.front()}, 3.0, "8");
        CHECK_THAT(volume(beveled.shape), WithinRel(10000.0 - 4.5 * 10.0, 1e-9));
        CHECK(beveled.faceNames.size() == 7);
    }
    SECTION("what does not fit is refused, with the reason") {
        try {
            (void)fillet(body, corners, 13.0, "8");
            FAIL("a radius of more than half the plate's width should not fit");
        } catch (const Error& failure) {
            CHECK(failure.reason() == "the radius does not fit these edges");
        }
        CHECK_THROWS_AS(chamfer(body, corners, 30.0, "8"), Error);
        CHECK_THROWS_AS(fillet(body, {}, 2.0, "8"), std::invalid_argument);
        CHECK_THROWS_AS(fillet(body, corners, 0.0, "8"), std::invalid_argument);
        CHECK_THROWS_AS(fillet(body, {99}, 2.0, "8"), std::out_of_range);
    }
}

TEST_CASE("Shell hollows a body out", "[kernel][modeling]") {
    const NamedShape body = plate(40.0, 25.0, 10.0);
    const NamedShape hollow = shell(body, {findFace(body, "7/end/1")}, 2.0, "8");
    // A tray: the outside as it was, less the inside, 36 by 21 and 8 deep.
    CHECK_THAT(volume(hollow.shape), WithinRel(10000.0 - 36.0 * 21.0 * 8.0, 1e-9));
    // The outside keeps its names. What is left of the top that was opened, the rim of the
    // tray, still goes by the top's name.
    CHECK(findFace(hollow, "7/side/1") >= 0);
    CHECK(findFace(hollow, "7/start/1") >= 0);
    const int rim = findFace(hollow, "7/end/1");
    REQUIRE(rim >= 0);
    CHECK_THAT(surfaceArea(subShape(hollow.shape, SubShapeKind::Face, rim)),
               WithinRel(1000.0 - 36.0 * 21.0, 1e-9));
    CHECK(asSet(hollow.faceNames).size() == hollow.faceNames.size());
    int inner = 0;
    for (const std::string& name : hollow.faceNames) {
        inner += name.compare(0, 8, "8/inner/") == 0 ? 1 : 0;
    }
    CHECK(inner == 5);
    CHECK_THROWS_AS(shell(body, {findFace(body, "7/end/1")}, 20.0, "8"), Error);
    // A quarter ring 10 wide and 6 high, opened at one end, cannot have walls 20 thick. Some
    // versions of OCCT return a solid for it anyway, which is refused.
    const NamedShape ring =
        revolve(planeXZ(), {Region{rectangle(planeXZ(), 20.0, 0.0, 10.0, 6.0), {}}}, 0.0, -10.0,
                0.0, 30.0, pi / 2.0, "9");
    const int opening = findFace(ring, "9/start/1");
    REQUIRE(opening >= 0);
    CHECK_NOTHROW(shell(ring, {opening}, 1.0, "8"));
    CHECK_THROWS_AS(shell(ring, {opening}, 20.0, "8"), Error);
    CHECK_THROWS_AS(shell(body, {99}, 2.0, "8"), std::out_of_range);
    CHECK_THROWS_AS(shell(body, {}, 0.0, "8"), std::invalid_argument);
}

TEST_CASE("Revolve turns an outline about an axis in its plane", "[kernel][modeling]") {
    // A 10 by 6 rectangle whose middle is 25 from the Y axis of the XY plane.
    const Region region{rectangle(planeXY(), 20.0, 0.0, 10.0, 6.0), {}};

    const NamedShape ring = revolve(planeXY(), {region}, 0.0, 0.0, 0.0, 1.0, 2.0 * pi, "7");
    // Pappus: the area times the distance its middle travels.
    CHECK_THAT(volume(ring.shape), WithinRel(60.0 * 2.0 * pi * 25.0, 1e-9));
    CHECK(countTopology(ring.shape).solids == 1);
    // Four faces, one from each side of the rectangle, and no ends.
    CHECK(asSet(ring.faceNames) ==
          std::set<std::string>{"7/side/1", "7/side/2", "7/side/3", "7/side/4"});

    const NamedShape quarter = revolve(planeXY(), {region}, 0.0, 0.0, 0.0, 1.0, pi / 2.0, "7");
    CHECK_THAT(volume(quarter.shape), WithinRel(60.0 * 2.0 * pi * 25.0 / 4.0, 1e-9));
    CHECK(findFace(quarter, "7/start/1") >= 0);
    CHECK(findFace(quarter, "7/end/1") >= 0);
    CHECK(quarter.faceNames.size() == 6);

    CHECK_THROWS_AS(revolve(planeXY(), {region}, 0.0, 0.0, 0.0, 0.0, pi, "7"),
                    std::invalid_argument);
    CHECK_THROWS_AS(revolve(planeXY(), {region}, 0.0, 0.0, 0.0, 1.0, 0.0, "7"),
                    std::invalid_argument);
    CHECK_THROWS_AS(revolve(planeXY(), {}, 0.0, 0.0, 0.0, 1.0, pi, "7"), std::invalid_argument);
}

namespace {

// The middle of each face of a shape, in the order the faces are numbered.
std::vector<Point> faceMiddles(const Shape& shape) {
    std::vector<Point> middles;
    for (int i = 0; i < subShapeCount(shape, SubShapeKind::Face); ++i) {
        const auto box = boundingBox(subShape(shape, SubShapeKind::Face, i));
        REQUIRE(box.has_value());
        middles.push_back({(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                           (box->min.z + box->max.z) / 2.0});
    }
    return middles;
}

} // namespace

TEST_CASE("Copies keep their faces' names, behind a prefix", "[kernel][modeling]") {
    const NamedShape original = plate(60.0, 40.0, 8.0);
    const std::vector<Point> before = faceMiddles(original.shape);

    SECTION("moved") {
        const NamedShape copy = moved(original, {100.0, 0.0, 5.0}, "9/1");
        CHECK(isValid(copy.shape));
        CHECK_THAT(volume(copy.shape), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
        REQUIRE(copy.faceNames.size() == original.faceNames.size());
        const std::vector<Point> after = faceMiddles(copy.shape);
        for (std::size_t i = 0; i < copy.faceNames.size(); ++i) {
            // The face of that name is the copy of the face of the original's name.
            const int j = findFace(original, copy.faceNames[i].substr(4));
            REQUIRE(j >= 0);
            CHECK(copy.faceNames[i].rfind("9/1/", 0) == 0);
            CHECK_THAT(after[i].x, WithinAbs(before[static_cast<std::size_t>(j)].x + 100.0, 1e-6));
            CHECK_THAT(after[i].z, WithinAbs(before[static_cast<std::size_t>(j)].z + 5.0, 1e-6));
        }
        // The original is untouched.
        CHECK(faceMiddles(original.shape)[0].x == before[0].x);
    }

    SECTION("turned") {
        // A quarter turn about the Z axis: X goes to Y.
        const NamedShape copy =
            turned(original, Axis{{0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}}, pi / 2.0, "9/1");
        CHECK(isValid(copy.shape));
        const auto box = boundingBox(copy.shape);
        REQUIRE(box.has_value());
        CHECK_THAT(box->min.x, WithinAbs(-40.0, 1e-6));
        CHECK_THAT(box->max.y, WithinAbs(60.0, 1e-6));
        const std::vector<Point> after = faceMiddles(copy.shape);
        for (std::size_t i = 0; i < copy.faceNames.size(); ++i) {
            const auto j =
                static_cast<std::size_t>(findFace(original, copy.faceNames[i].substr(4)));
            CHECK_THAT(after[i].x, WithinAbs(-before[j].y, 1e-6));
            CHECK_THAT(after[i].y, WithinAbs(before[j].x, 1e-6));
        }
    }

    SECTION("mirrored") {
        // In the YZ plane: X changes sign. The image is a proper solid, not inside out.
        const NamedShape copy = mirrored(original, planeYZ(), "9/1");
        CHECK(isValid(copy.shape));
        CHECK_THAT(volume(copy.shape), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
        const std::vector<Point> after = faceMiddles(copy.shape);
        for (std::size_t i = 0; i < copy.faceNames.size(); ++i) {
            const auto j =
                static_cast<std::size_t>(findFace(original, copy.faceNames[i].substr(4)));
            CHECK_THAT(after[i].x, WithinAbs(-before[j].x, 1e-6));
            CHECK_THAT(after[i].y, WithinAbs(before[j].y, 1e-6));
        }
        // Its flat faces face out of it, as the original's do: the image of the end at x = 60
        // faces toward -X.
        for (int i = 0; i < subShapeCount(copy.shape, SubShapeKind::Face); ++i) {
            const auto plane = planeOfFace(subShape(copy.shape, SubShapeKind::Face, i));
            REQUIRE(plane.has_value());
            const Point middle = after[static_cast<std::size_t>(i)];
            if (std::abs(middle.x + 60.0) < 1e-6) {
                CHECK_THAT(plane->normal.x, WithinAbs(-1.0, 1e-9));
            }
            if (std::abs(middle.z - 8.0) < 1e-6) {
                CHECK_THAT(plane->normal.z, WithinAbs(1.0, 1e-9));
            }
        }
        // It joins its original along the plane into one block.
        const NamedShape both = combine(original, copy, Combination::Join);
        CHECK_THAT(volume(both.shape), WithinRel(2.0 * 60.0 * 40.0 * 8.0, 1e-9));
        CHECK(countTopology(both.shape).solids == 1);
    }

    CHECK_THROWS_AS(moved(NamedShape{}, {1.0, 0.0, 0.0}, "9"), std::invalid_argument);
    CHECK_THROWS_AS(turned(original, Axis{{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}}, 1.0, "9"),
                    std::invalid_argument);
}

TEST_CASE("Where a body crosses a plane", "[kernel][modeling]") {
    // A block 20 by 10 by 10, crossed halfway up: a rectangle of four lines.
    const NamedShape block = plate(20.0, 10.0, 10.0);
    const Plane halfway = makePlane({0.0, 0.0, 5.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const std::vector<Shape> rim = crossingEdges(block.shape, halfway);
    REQUIRE(rim.size() == 4);
    double around = 0.0;
    for (const Shape& edge : rim) {
        const auto flat = projectOnto(halfway, edge);
        REQUIRE(flat.has_value());
        CHECK(flat->kind == PlaneCurve::Kind::Segment);
        around += std::hypot(flat->u2 - flat->u1, flat->v2 - flat->v1);
    }
    CHECK_THAT(around, WithinRel(60.0, 1e-9));
    // A rod crossed square to it: a circle.
    const Shape rod = makeCylinder(4.0, 10.0);
    bool round = false;
    for (const Shape& edge : crossingEdges(rod, halfway)) {
        const auto flat = projectOnto(halfway, edge);
        round = round ||
                (flat.has_value() &&
                 (flat->kind == PlaneCurve::Kind::Circle || flat->kind == PlaneCurve::Kind::Arc) &&
                 std::abs(flat->radius - 4.0) < 1e-9);
    }
    CHECK(round);
    // Above it, nothing.
    const Plane above = makePlane({0.0, 0.0, 50.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    CHECK(crossingEdges(block.shape, above).empty());
}

TEST_CASE("Centers of round parts, and where an edge crosses a plane", "[kernel][modeling]") {
    // A rod of radius 4 standing 10 high on the origin: its rims and its side are centered on
    // the Z axis.
    const Shape rod = makeCylinder(4.0, 10.0);
    bool rim = false;
    for (int i = 0; i < subShapeCount(rod, SubShapeKind::Edge); ++i) {
        const auto center = centerOf(subShape(rod, SubShapeKind::Edge, i));
        if (center.has_value() && std::abs(center->z - 10.0) < 1e-9) {
            CHECK_THAT(center->x, WithinAbs(0.0, 1e-9));
            CHECK_THAT(center->y, WithinAbs(0.0, 1e-9));
            rim = true;
        }
    }
    CHECK(rim);
    bool side = false;
    for (int i = 0; i < subShapeCount(rod, SubShapeKind::Face); ++i) {
        const Shape face = subShape(rod, SubShapeKind::Face, i);
        const auto axis = axisOf(face);
        const auto center = centerOf(face);
        REQUIRE(center.has_value());
        CHECK_THAT(center->x, WithinAbs(0.0, 1e-9));
        CHECK_THAT(center->y, WithinAbs(0.0, 1e-9));
        if (axis.has_value() && !planeOfFace(face).has_value()) {
            // Halfway up its side.
            CHECK_THAT(center->z, WithinAbs(5.0, 1e-6));
            side = true;
        }
    }
    CHECK(side);
    // A ball's center, wherever it is.
    const Shape ball = makeSphere(3.0);
    const auto middle = centerOf(subShape(ball, SubShapeKind::Face, 0));
    REQUIRE(middle.has_value());
    CHECK_THAT(std::hypot(middle->x, middle->y, middle->z), WithinAbs(0.0, 1e-9));
    // A straight edge is not round.
    CHECK_FALSE(centerOf(makeSegment({0.0, 0.0, 0.0}, {1.0, 0.0, 0.0})).has_value());

    // A line from (0, 0, 0) to (10, 0, 10) crosses z = 5 halfway along, and z = 20 beyond its
    // end; it does not cross a plane it runs alongside.
    const Shape slant = makeSegment({0.0, 0.0, 0.0}, {10.0, 0.0, 10.0});
    const auto at = [](double z) {
        return makePlane({0.0, 0.0, z}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    };
    auto crossing = crossingPoint(slant, at(5.0));
    REQUIRE(crossing.has_value());
    CHECK_THAT(crossing->x, WithinAbs(5.0, 1e-9));
    CHECK_THAT(crossing->z, WithinAbs(5.0, 1e-9));
    crossing = crossingPoint(slant, at(20.0));
    REQUIRE(crossing.has_value());
    CHECK_THAT(crossing->x, WithinAbs(20.0, 1e-9));
    const Plane alongside = makePlane({0.0, 5.0, 0.0}, {0.0, 1.0, 0.0}, {1.0, 0.0, 0.0});
    CHECK_FALSE(crossingPoint(slant, alongside).has_value());
    // A circle of radius 4 about the Z axis crosses the plane x = 2 where y is ±sqrt(12).
    const Shape circle = makeCircleEdge(planeXY(), 0.0, 0.0, 4.0);
    const Plane x2 = makePlane({2.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    crossing = crossingPoint(circle, x2);
    REQUIRE(crossing.has_value());
    CHECK_THAT(crossing->x, WithinAbs(2.0, 1e-9));
    CHECK_THAT(std::abs(crossing->y), WithinAbs(std::sqrt(12.0), 1e-9));
    // Nor does a curve reach a plane beyond it.
    const Plane x9 = makePlane({9.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    CHECK_FALSE(crossingPoint(circle, x9).has_value());
}

TEST_CASE("Places along a path", "[kernel][modeling]") {
    // An L: 10 along X, then 10 along Y.
    const Shape l = makeCompound({makeSegment({0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}),
                                  makeSegment({10.0, 0.0, 0.0}, {10.0, 10.0, 0.0})});
    const PathPlace quarter = placeAlongPath(l, 0.25, false);
    CHECK_THAT(quarter.point.x, WithinAbs(5.0, 1e-9));
    CHECK_THAT(quarter.point.y, WithinAbs(0.0, 1e-9));
    CHECK_THAT(quarter.tangent.x, WithinAbs(1.0, 1e-9));
    REQUIRE(quarter.planeNormal.has_value());
    CHECK_THAT(std::abs(quarter.planeNormal->z), WithinAbs(1.0, 1e-9));
    // From the other end, pointing back along it.
    const PathPlace back = placeAlongPath(l, 0.25, true);
    CHECK_THAT(back.point.x, WithinAbs(10.0, 1e-9));
    CHECK_THAT(back.point.y, WithinAbs(5.0, 1e-9));
    CHECK_THAT(back.tangent.y, WithinAbs(-1.0, 1e-9));
    CHECK_THAT(placeAlongPath(l, 1.0, false).point.y, WithinAbs(10.0, 1e-9));
    CHECK_THROWS_AS(placeAlongPath(l, 1.5, false), std::invalid_argument);
}

TEST_CASE("Copies go along a path, moved or turned as it turns", "[kernel][modeling]") {
    // A 2 by 8 block, its long side along Y, at (30, 0): on a circle of radius 30 about the
    // origin, along the circle's way there.
    const Region bar{rectangle(planeXY(), 29.0, -4.0, 2.0, 8.0), {}};
    const NamedShape original = pull(planeXY(), {bar}, 0.0, 3.0, "9");
    const Point near{30.0, 0.0, 1.5};
    const Shape round = makeCircleEdge(planeXY(), 0.0, 0.0, 30.0);
    CHECK_THAT(pathLength(round), WithinRel(2.0 * pi * 30.0, 1e-9));
    CHECK(pathClosed(round));
    const double quarter = pi * 30.0 / 2.0;

    // A quarter of the way round, counter-clockwise: at (0, 30).
    const NamedShape moved = alongPath(original, round, near, false, quarter, false, "9/1");
    auto box = boundingBox(moved.shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.x, WithinAbs(-1.0, 1e-6));
    CHECK_THAT(box->max.x, WithinAbs(1.0, 1e-6));
    CHECK_THAT(box->min.y, WithinAbs(26.0, 1e-6));
    CHECK_THAT(box->max.y, WithinAbs(34.0, 1e-6));
    CHECK(findFace(moved, "9/1/9/start/1") >= 0);

    // Turned with the path, it lies along the circle there: long along X.
    const NamedShape turnedWith = alongPath(original, round, near, false, quarter, true, "9/2");
    box = boundingBox(turnedWith.shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.x, WithinAbs(-4.0, 1e-6));
    CHECK_THAT(box->max.x, WithinAbs(4.0, 1e-6));
    CHECK_THAT(box->min.y, WithinAbs(29.0, 1e-6));
    CHECK_THAT(box->max.y, WithinAbs(31.0, 1e-6));
    CHECK_THAT(volume(turnedWith.shape), WithinRel(48.0, 1e-9));

    // The other way round: at (0, -30). Past a whole lap, it goes on round.
    box = boundingBox(alongPath(original, round, near, true, quarter, false, "9/3").shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->max.y, WithinAbs(-26.0, 1e-6));
    box = boundingBox(
        alongPath(original, round, near, false, quarter + 2.0 * pi * 30.0, false, "9/4").shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.y, WithinAbs(26.0, 1e-6));

    // An open path starts at its end nearer the original, whichever way it was drawn.
    const Shape line = makeSegment({100.0, 0.0, 0.0}, {30.0, 0.0, 0.0});
    CHECK_FALSE(pathClosed(line));
    CHECK_THAT(pathLength(line), WithinRel(70.0, 1e-9));
    box = boundingBox(alongPath(original, line, near, false, 20.0, false, "9/5").shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.x, WithinAbs(49.0, 1e-6));
    // Reversed, it starts at the far end: moved as far as from there to 20 along.
    box = boundingBox(alongPath(original, line, near, true, 20.0, false, "9/6").shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.x, WithinAbs(29.0 - 20.0, 1e-6));

    // Curves that do not join make no path.
    const Shape apart = makeCompound({line, makeSegment({0.0, 50.0, 0.0}, {0.0, 60.0, 0.0})});
    CHECK_THROWS_AS(pathLength(apart), Error);
    CHECK_THROWS_AS(alongPath(original, apart, near, false, 5.0, false, "9"), Error);
}

TEST_CASE("Surfaces are extended past edges of their border", "[kernel][modeling]") {
    // The first edge of a surface whose bounding box passes `test`.
    const auto edgeWhere = [](const NamedShape& surface, auto&& test) {
        for (int i = 0; i < countTopology(surface.shape).edges; ++i) {
            const auto box = boundingBox(subShape(surface.shape, SubShapeKind::Edge, i));
            if (box.has_value() && test(*box)) {
                return i;
            }
        }
        return -1;
    };
    const auto at = [](double x, double y) { return toWorld(planeXY(), x, y); };

    // A wall 40 long and 10 high, carried on 5 up: still one face, under its own name.
    const NamedShape wall =
        pullSurface(planeXY(), {{makeSegment(at(0, 0), at(40, 0)), "1"}}, 0.0, 10.0, "5");
    const int top = edgeWhere(wall, [](const BoundingBox& b) { return b.min.z > 9.999; });
    const int end = edgeWhere(wall, [](const BoundingBox& b) { return b.min.x > 39.999; });
    REQUIRE(top >= 0);
    REQUIRE(end >= 0);
    const NamedShape taller = extendSurface(wall, {top}, 5.0, "9");
    CHECK_THAT(surfaceArea(taller.shape), WithinRel(600.0, 1e-9));
    CHECK(countTopology(taller.shape).faces == 1);
    CHECK(findFace(taller, "5/side/1") >= 0);
    CHECK_THAT(boundingBox(taller.shape)->max.z, WithinAbs(15.0, 1e-6));
    // And along at the end: an L of one face, the corner between left open.
    const NamedShape both = extendSurface(wall, {top, end}, 5.0, "9");
    CHECK_THAT(surfaceArea(both.shape), WithinRel(650.0, 1e-9));
    CHECK(countTopology(both.shape).faces == 1);
    CHECK_THAT(boundingBox(both.shape)->max.x, WithinAbs(45.0, 1e-6));

    // A round patch 10 across the middle, carried on 5 round its edge: a disk of 15.
    const NamedShape disk =
        patch(planeXY(), Region{{{makeCircleEdge(planeXY(), 0.0, 0.0, 10.0), "1"}}, {}}, "6");
    const NamedShape wider = extendSurface(disk, {0}, 5.0, "9");
    CHECK_THAT(surfaceArea(wider.shape), WithinRel(pi * 15.0 * 15.0, 1e-6));
    CHECK(countTopology(wider.shape).faces == 1);
    CHECK(findFace(wider, "6/patch/1") >= 0);

    // A tube carried on 5 up from its top: straight on, the same round.
    const NamedShape tube =
        pullSurface(planeXY(), {{makeCircleEdge(planeXY(), 0.0, 0.0, 10.0), "1"}}, 0.0, 10.0, "7");
    const int rim = edgeWhere(tube, [](const BoundingBox& b) { return b.min.z > 9.999; });
    REQUIRE(rim >= 0);
    const NamedShape longer = extendSurface(tube, {rim}, 5.0, "9");
    CHECK_THAT(surfaceArea(longer.shape), WithinRel(2.0 * pi * 10.0 * 15.0, 1e-6));
    CHECK_THAT(boundingBox(longer.shape)->max.z, WithinAbs(15.0, 1e-6));
    CHECK(findFace(longer, "7/side/1") >= 0);
    // The seam, where the tube closes on itself, is no border.
    const int seam = edgeWhere(tube, [](const BoundingBox& b) { return b.max.z - b.min.z > 9.0; });
    REQUIRE(seam >= 0);
    CHECK_THROWS_AS(extendSurface(tube, {seam}, 5.0, "9"), Error);

    // A cap of a ball 10 round, from 45 degrees up to the top, carried on 5 down from its rim
    // as a cone along the ball's slope there.
    const double r = 10.0 * std::sqrt(0.5);
    const NamedShape cap =
        revolveSurface({{makeArcEdge(planeXZ(), 0.0, 0.0, r, r, 0.0, 10.0), "1"}},
                       Axis{{0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}}, 2.0 * pi, "8");
    const int edge = edgeWhere(
        cap, [r](const BoundingBox& b) { return b.max.z - b.min.z < 1e-6 && b.max.x > r - 1e-6; });
    REQUIRE(edge >= 0);
    const NamedShape skirt = extendSurface(cap, {edge}, 5.0, "9");
    const double capArea = 2.0 * pi * 10.0 * (10.0 - r);
    const double cone = pi * (r + r + 5.0 * std::sqrt(0.5)) * 5.0;
    CHECK_THAT(surfaceArea(skirt.shape), WithinRel(capArea + cone, 1e-3));
    CHECK(countTopology(skirt.shape).faces == 2);
    CHECK(findFace(skirt, "9/extend/1") >= 0);
    CHECK_THAT(boundingBox(skirt.shape)->min.z, WithinAbs(r - 5.0 * std::sqrt(0.5), 1e-3));

    // Not a solid, and not no distance.
    const NamedShape box = nameFaces(makeBox(10.0, 10.0, 10.0), "2");
    CHECK_THROWS_AS(extendSurface(box, {0}, 5.0, "9"), Error);
    CHECK_THROWS_AS(extendSurface(wall, {top}, 0.0, "9"), std::invalid_argument);
}

TEST_CASE("Gaps in surfaces are filled, flat or smooth", "[kernel][modeling]") {
    // The edges of a surface whose bounding boxes pass `test`.
    const auto edgesWhere = [](const NamedShape& surface, auto&& test) {
        std::vector<int> found;
        for (int i = 0; i < countTopology(surface.shape).edges; ++i) {
            const auto box = boundingBox(subShape(surface.shape, SubShapeKind::Edge, i));
            if (box.has_value() && test(*box)) {
                found.push_back(i);
            }
        }
        return found;
    };
    // A tube 10 round and 20 high, open at both ends.
    const NamedShape tube =
        pullSurface(planeXY(), {{makeCircleEdge(planeXY(), 0.0, 0.0, 10.0), "1"}}, 0.0, 20.0, "7");
    const std::vector<int> top =
        edgesWhere(tube, [](const BoundingBox& b) { return b.min.z > 19.999; });
    const std::vector<int> bottom =
        edgesWhere(tube, [](const BoundingBox& b) { return b.max.z < 1e-6; });
    REQUIRE(top.size() == 1);
    REQUIRE(bottom.size() == 1);

    // Its top filled flat: still open at the bottom.
    const NamedShape lid = fillSurface(tube, top, false, "9");
    CHECK(countTopology(lid.shape).solids == 0);
    CHECK(countTopology(lid.shape).faces == 2);
    CHECK_THAT(surfaceArea(lid.shape), WithinRel(pi * 100.0 + 2.0 * pi * 10.0 * 20.0, 1e-6));
    CHECK(findFace(lid, "7/side/1") >= 0);
    CHECK(findFace(lid, "9/fill/1") >= 0);

    // Both ends at once: a solid, the ends named from the bottom up.
    std::vector<int> ends = top;
    ends.push_back(bottom.front());
    const NamedShape can = fillSurface(tube, ends, false, "9");
    CHECK(countTopology(can.shape).solids == 1);
    CHECK_THAT(volume(can.shape), WithinRel(pi * 100.0 * 20.0, 1e-6));
    CHECK(findFace(can, "7/side/1") >= 0);
    const int first = findFace(can, "9/fill/1");
    REQUIRE(first >= 0);
    CHECK(boundingBox(subShape(can.shape, SubShapeKind::Face, first))->max.z < 1e-6);
    CHECK(findFace(can, "9/fill/2") >= 0);

    // A band of a ball 10 round, from 45 degrees below its middle to 45 above. Smooth with it,
    // the top is a dome rising on toward the ball's top; flat, it stays at the rim.
    const double r = 10.0 * std::sqrt(0.5);
    const NamedShape band = revolveSurface({{makeArcEdge(planeXZ(), 0.0, 0.0, r, -r, r, r), "1"}},
                                           Axis{{0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}}, 2.0 * pi, "6");
    const std::vector<int> brim =
        edgesWhere(band, [r](const BoundingBox& b) { return b.min.z > r - 1e-6; });
    REQUIRE(brim.size() == 1);
    CHECK_THAT(boundingBox(fillSurface(band, brim, false, "9").shape)->max.z, WithinAbs(r, 1e-6));
    const NamedShape dome = fillSurface(band, brim, true, "9");
    CHECK(countTopology(dome.shape).faces == 2);
    CHECK(boundingBox(dome.shape)->max.z > r + 1.0);
    CHECK(boundingBox(dome.shape)->max.z < 11.0);

    // A thinner tube cut off by a ball beside its axis: the edge left is not in one plane, so
    // it is filled with a face through it, and with the bottom flat, it closes.
    const NamedShape thin =
        pullSurface(planeXY(), {{makeCircleEdge(planeXY(), 0.0, 0.0, 5.0), "1"}}, 0.0, 20.0, "7");
    const NamedShape cut =
        trimSurface(thin, translated(makeSphere(10.0), 3.0, 0.0, 20.0), false, "8");
    const std::vector<int> rim =
        edgesWhere(cut, [](const BoundingBox& b) { return b.min.z > 5.0; });
    const std::vector<int> foot =
        edgesWhere(cut, [](const BoundingBox& b) { return b.max.z < 1e-6; });
    REQUIRE_FALSE(rim.empty());
    REQUIRE(foot.size() == 1);
    // The cut runs from 10.2 high, nearest the ball's middle, to 14 at the far side.
    std::vector<int> all = rim;
    all.push_back(foot.front());
    const NamedShape closed = fillSurface(cut, all, false, "9");
    CHECK(countTopology(closed.shape).solids == 1);
    CHECK(volume(closed.shape) > pi * 25.0 * 10.2);
    CHECK(volume(closed.shape) < pi * 25.0 * 14.0);
    CHECK(findFace(closed, "9/fill/1") >= 0);
    CHECK(findFace(closed, "9/fill/2") >= 0);

    // An edge that does not close a gap, an edge that is not on the border, and a solid.
    const auto at = [](double x, double y) { return toWorld(planeXY(), x, y); };
    const NamedShape wall =
        pullSurface(planeXY(), {{makeSegment(at(0, 0), at(40, 0)), "1"}}, 0.0, 10.0, "5");
    const std::vector<int> wallTop =
        edgesWhere(wall, [](const BoundingBox& b) { return b.min.z > 9.999; });
    CHECK_THROWS_AS(fillSurface(wall, wallTop, false, "9"), Error);
    const NamedShape box = nameFaces(makeBox(10.0, 10.0, 10.0), "2");
    CHECK_THROWS_AS(fillSurface(box, {0}, false, "9"), Error);
}

TEST_CASE("Faces are replaced by a plane or a surface", "[kernel][modeling]") {
    // A block 40 by 20 by 10, and its top.
    const NamedShape block = plate(40.0, 20.0, 10.0);
    int top = -1;
    for (int i = 0; i < subShapeCount(block.shape, SubShapeKind::Face); ++i) {
        const auto plane = planeOfFace(subShape(block.shape, SubShapeKind::Face, i));
        if (plane.has_value() && plane->normal.z > 0.999) {
            top = i;
        }
    }
    REQUIRE(top >= 0);
    const std::string topName = block.faceNames.at(static_cast<std::size_t>(top));
    const auto level = [](double z) {
        return makePlane({0.0, 0.0, z}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    };
    // Up to a plane above it: the block grows, its sides with it.
    const NamedShape taller = replaceFaces(block, {top}, level(15.0), "8");
    CHECK(countTopology(taller.shape).solids == 1);
    CHECK(countTopology(taller.shape).faces == 6);
    CHECK_THAT(volume(taller.shape), WithinRel(40.0 * 20.0 * 15.0, 1e-9));
    CHECK(findFace(taller, "8/replace/1") >= 0);
    CHECK(findFace(taller, topName) < 0);
    for (const std::string& name : block.faceNames) {
        if (name != topName) {
            CHECK(findFace(taller, name) >= 0);
        }
    }
    // Down to one inside it: the block is cut back.
    CHECK_THAT(volume(replaceFaces(block, {top}, level(6.0), "8").shape),
               WithinRel(40.0 * 20.0 * 6.0, 1e-9));
    // A slope, from 12 high at x = 0 to 20 at x = 40.
    const Plane slope = makePlane({0.0, 0.0, 12.0}, {-0.2, 0.0, 1.0}, {1.0, 0.0, 0.2});
    CHECK_THAT(volume(replaceFaces(block, {top}, slope, "8").shape),
               WithinRel(20.0 * (12.0 * 40.0 + 0.2 * 40.0 * 40.0 / 2.0), 1e-9));
    // A surface wide enough: a sheet 15 up, wider than the block.
    const std::vector<OutlineCurve> edge{
        {makeSegment({-10.0, -10.0, 15.0}, {50.0, -10.0, 15.0}), "1"}};
    const NamedShape sheet = pullSurface(
        makePlane({0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {1.0, 0.0, 0.0}), edge, 0.0, 40.0, "9");
    CHECK_THAT(volume(replaceFaces(block, {top}, sheet.shape, "8").shape),
               WithinRel(40.0 * 20.0 * 15.0, 1e-9));
    // One that covers only some of where the top would go does not do.
    const std::vector<OutlineCurve> short_{
        {makeSegment({5.0, -10.0, 15.0}, {10.0, -10.0, 15.0}), "1"}};
    const NamedShape patch = pullSurface(
        makePlane({0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {1.0, 0.0, 0.0}), short_, 0.0, 40.0, "9");
    CHECK_THROWS_AS(replaceFaces(block, {top}, patch.shape, "8"), Error);
    // Nor does a plane under the block, which the top never reaches.
    CHECK_THROWS_AS(replaceFaces(block, {top}, level(-5.0), "8"), Error);
}

TEST_CASE("Faces are split, leaving the body whole", "[kernel][modeling]") {
    const NamedShape block = plate(20.0, 10.0, 10.0);
    const double before = volume(block.shape);
    int top = -1;
    for (int i = 0; i < subShapeCount(block.shape, SubShapeKind::Face); ++i) {
        const auto plane = planeOfFace(subShape(block.shape, SubShapeKind::Face, i));
        if (plane.has_value() && plane->normal.z > 0.999) {
            top = i;
        }
    }
    REQUIRE(top >= 0);
    const std::string topName = block.faceNames.at(static_cast<std::size_t>(top));
    // The top only, along x = 5: two faces where there was one.
    const Plane across = makePlane({5.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    const NamedShape split = splitFaces(block, {top}, across, "8");
    CHECK(countTopology(split.shape).solids == 1);
    CHECK(countTopology(split.shape).faces == 7);
    CHECK_THAT(volume(split.shape), WithinRel(before, 1e-9));
    CHECK(findFace(split, topName) >= 0);
    CHECK(findFace(split, topName + ";2") >= 0);
    // Every face the plane crosses: the top, the bottom, and the two long sides.
    CHECK(countTopology(splitFaces(block, {}, across, "8").shape).faces == 10);
    // A plane beside the block crosses nothing.
    const Plane beside = makePlane({30.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    CHECK_THROWS_AS(splitFaces(block, {top}, beside, "8"), Error);
    // A surface standing across the top along y = 4: two faces again.
    const std::vector<OutlineCurve> line{{makeSegment({-5.0, 4.0, 0.0}, {25.0, 4.0, 0.0}), "1"}};
    const NamedShape fence = pullSurface(planeXY(), line, -5.0, 20.0, "9");
    CHECK(countTopology(splitFaces(block, {top}, fence.shape, "8").shape).faces == 7);
}

TEST_CASE("A rib fills from an open line to the body", "[kernel][modeling]") {
    // An L: a base 40 by 20 by 5, and a wall 5 thick and 40 high at x = 0.
    const NamedShape base =
        pull(planeXY(), {Region{rectangle(planeXY(), 0.0, 0.0, 40.0, 20.0), {}}}, 0.0, 5.0, "1");
    const NamedShape wall =
        pull(planeXY(), {Region{rectangle(planeXY(), 0.0, 0.0, 5.0, 20.0), {}}}, 0.0, 40.0, "2");
    const NamedShape bracket = combine(base, wall, Combination::Join);
    const double before = volume(bracket.shape);
    // On the plane through the middle, y = 10: a line across the inside corner.
    const Plane middle = makePlane({0.0, 10.0, 0.0}, {0.0, 1.0, 0.0}, {1.0, 0.0, 0.0});
    const std::vector<OutlineCurve> line{{makeSegment({5.0, 10.0, 30.0}, {30.0, 10.0, 5.0}), "1"}};
    const NamedShape ribbed = rib(middle, line, bracket, 4.0, false, "3");
    CHECK(countTopology(ribbed.shape).solids == 1);
    // A triangle 25 by 25, 4 thick.
    CHECK_THAT(volume(ribbed.shape), WithinRel(before + 25.0 * 25.0 / 2.0 * 4.0, 1e-6));
    CHECK(findFace(ribbed, "3/side/1") >= 0);

    // Flipped, it runs away from the body and reaches nothing.
    CHECK_THROWS_AS(rib(middle, line, bracket, 4.0, true, "3"), Error);
    // A closed line is no rib.
    const std::vector<OutlineCurve> loop{{makeCircleEdge(middle, 20.0, -20.0, 3.0), "1"}};
    CHECK_THROWS_AS(rib(middle, loop, bracket, 4.0, false, "3"), Error);
    CHECK_THROWS_AS(rib(middle, line, bracket, 0.0, false, "3"), std::invalid_argument);
}

TEST_CASE("A web of walls across a hollow, carried on to its sides", "[kernel][modeling]") {
    // A tray: a box 100 by 60 by 30, hollowed out 3 thick, open at the top.
    const NamedShape box =
        pull(planeXY(), {Region{rectangle(planeXY(), 0.0, 0.0, 100.0, 60.0), {}}}, 0.0, 30.0, "1");
    const NamedShape hollow =
        pull(planeXY(), {Region{rectangle(planeXY(), 3.0, 3.0, 94.0, 54.0), {}}}, 3.0, 40.0, "2");
    const NamedShape tray = combine(box, hollow, Combination::Cut);
    const double before = volume(tray.shape);
    // On the plane of the rim, two lines across the hollow that stop short of its sides.
    const Plane rim = makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const std::vector<OutlineCurve> lines{
        {makeSegment({20.0, 30.0, 30.0}, {80.0, 30.0, 30.0}), "1"},
        {makeSegment({50.0, 10.0, 30.0}, {50.0, 50.0, 30.0}), "2"}};
    // 2 thick, 20 down into the hollow: each wall runs from side to side.
    const NamedShape webbed = web(rim, lines, tray, 2.0, -20.0, "3");
    CHECK(countTopology(webbed.shape).solids == 1);
    const double along = 94.0 * 2.0 * 20.0;
    const double across = 54.0 * 2.0 * 20.0;
    const double shared = 2.0 * 2.0 * 20.0;
    CHECK_THAT(volume(webbed.shape), WithinRel(before + along + across - shared, 1e-6));
    // Each wall's faces are named after it, and no two alike.
    const auto named = [&webbed](const std::string& start) {
        return std::count_if(
            webbed.faceNames.begin(), webbed.faceNames.end(),
            [&start](const std::string& name) { return name.rfind(start, 0) == 0; });
    };
    CHECK(named("3/web/1/") >= 4);
    CHECK(named("3/web/2/") >= 4);
    CHECK(findFace(webbed, "3/web/1/left") >= 0);
    CHECK(std::set<std::string>(webbed.faceNames.begin(), webbed.faceNames.end()).size() ==
          webbed.faceNames.size());

    // Up out of the tray there is nothing to carry the walls on to: only the lines as drawn,
    // standing on the rim where they cross it... which they do not, so only what stands on it.
    const std::vector<OutlineCurve> over{{makeSegment({-10.0, 1.5, 30.0}, {20.0, 1.5, 30.0}), "1"}};
    const NamedShape standing = web(rim, over, tray, 2.0, 5.0, "3");
    // From x = -10 to 20, where it stands on the rim 3 wide: all of it, as drawn.
    CHECK_THAT(volume(standing.shape), WithinRel(before + 30.0 * 2.0 * 5.0, 1e-6));
    CHECK(countTopology(standing.shape).solids == 1);

    // A line beside the tray reaches nothing.
    const std::vector<OutlineCurve> beside{
        {makeSegment({20.0, 80.0, 30.0}, {80.0, 80.0, 30.0}), "1"}};
    CHECK_THROWS_AS(web(rim, beside, tray, 2.0, -20.0, "3"), Error);
    // A closed line makes no web.
    const std::vector<OutlineCurve> loop{{makeCircleEdge(rim, 50.0, 30.0, 10.0), "1"}};
    CHECK_THROWS_AS(web(rim, loop, tray, 2.0, -20.0, "3"), Error);
    CHECK_THROWS_AS(web(rim, lines, tray, 0.0, -20.0, "3"), std::invalid_argument);
    CHECK_THROWS_AS(web(rim, lines, tray, 2.0, 0.0, "3"), std::invalid_argument);
}

TEST_CASE("Edges and faces stand for axes", "[kernel][modeling]") {
    // A cylinder of radius 5 and height 10 standing at (20, 0, 0).
    const Shape rod = translated(makeCylinder(5.0, 10.0), 20.0, 0.0, 0.0);
    int round = 0;
    int straight = 0;
    for (int i = 0; i < subShapeCount(rod, SubShapeKind::Edge); ++i) {
        const Shape edge = subShape(rod, SubShapeKind::Edge, i);
        const auto axis = axisOf(edge);
        REQUIRE(axis.has_value());
        if (std::abs(axis->direction.z) > 0.999) {
            // The rims are circles about the rod's axis, and the seam runs along it.
            if (std::abs(axis->origin.x - 20.0) < 1e-6 && std::abs(axis->origin.y) < 1e-6) {
                ++round;
            } else {
                ++straight;
            }
        }
    }
    CHECK(round == 2);
    CHECK(straight == 1);
    int sides = 0;
    int ends = 0;
    for (int i = 0; i < subShapeCount(rod, SubShapeKind::Face); ++i) {
        const auto axis = axisOf(subShape(rod, SubShapeKind::Face, i));
        REQUIRE(axis.has_value());
        CHECK_THAT(std::abs(axis->direction.z), WithinAbs(1.0, 1e-9));
        CHECK_THAT(axis->origin.x, WithinAbs(20.0, 1e-6));
        CHECK_THAT(axis->origin.y, WithinAbs(0.0, 1e-6));
        // A flat end's axis goes through its middle, and points out of the rod.
        if (std::abs(axis->origin.z - 10.0) < 1e-6) {
            CHECK(axis->direction.z > 0.0);
            ++ends;
        } else if (std::abs(axis->origin.z) < 1e-6 && axis->direction.z < 0.0) {
            ++ends;
        } else {
            ++sides;
        }
    }
    CHECK(ends == 2);
    CHECK(sides == 1);
    CHECK_FALSE(axisOf(Shape()).has_value());
    CHECK_FALSE(axisOf(rod).has_value());
}

TEST_CASE("Holes: simple, counterbored, countersunk, and through", "[kernel][modeling]") {
    const Point top{10.0, 10.0, 8.0};
    const Vector down{0.0, 0.0, -1.0};
    const double r = 3.0;
    HoleShape simple;
    simple.diameter = 2.0 * r;
    simple.depth = 5.0;
    simple.tipAngle = 118.0;
    const double tip = r / std::tan(59.0 * pi / 180.0);

    // Drilled to 5 with a drill's point: a cylinder and a cone.
    const NamedShape drilled = holeTool(top, down, simple, 0.0, "9", "4");
    CHECK(isValid(drilled.shape));
    CHECK_THAT(volume(drilled.shape), WithinRel(pi * r * r * 5.0 + pi * r * r * tip / 3.0, 1e-6));
    auto box = boundingBox(drilled.shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->max.z, WithinAbs(8.0, 1e-6));
    CHECK_THAT(box->min.z, WithinAbs(3.0 - tip, 1e-6));
    CHECK_THAT(box->min.x, WithinAbs(7.0, 1e-6));
    for (const char* part : {"9/side/bore@4", "9/side/tip@4", "9/side/top@4"}) {
        CHECK(findFace(drilled, part) >= 0);
    }

    // Through, 8 deep: a plain cylinder, flat at the bottom.
    const NamedShape through = holeTool(top, down, simple, 8.0, "9", "4");
    CHECK_THAT(volume(through.shape), WithinRel(pi * r * r * 8.0, 1e-6));
    CHECK(findFace(through, "9/side/floor@4") >= 0);

    // Counterbored: 10 wide for the first 2.
    HoleShape counterbore = simple;
    counterbore.kind = HoleKind::Counterbore;
    counterbore.headDiameter = 10.0;
    counterbore.headDepth = 2.0;
    const NamedShape bored = holeTool(top, down, counterbore, 8.0, "9", "4");
    CHECK_THAT(volume(bored.shape), WithinRel(pi * 25.0 * 2.0 + pi * r * r * 6.0, 1e-6));
    CHECK(findFace(bored, "9/side/counterbore@4") >= 0);
    CHECK(findFace(bored, "9/side/shoulder@4") >= 0);

    // Countersunk at 90 degrees from 10 wide: a cone 2 deep down to the hole's width.
    HoleShape countersink = simple;
    countersink.kind = HoleKind::Countersink;
    countersink.headDiameter = 10.0;
    countersink.countersinkAngle = 90.0;
    const NamedShape sunk = holeTool(top, down, countersink, 8.0, "9", "4");
    const double frustum = pi * 2.0 / 3.0 * (25.0 + 5.0 * r + r * r);
    CHECK_THAT(volume(sunk.shape), WithinRel(frustum + pi * r * r * 6.0, 1e-6));
    CHECK(findFace(sunk, "9/side/countersink@4") >= 0);

    // Through a plate, it takes away exactly that.
    const NamedShape body = plate(40.0, 25.0, 8.0);
    const NamedShape holed = combine(body, through, Combination::Cut);
    CHECK_THAT(volume(holed.shape), WithinRel(40.0 * 25.0 * 8.0 - pi * r * r * 8.0, 1e-9));

    // Sideways works too: along X into the side of the plate.
    const NamedShape side = holeTool({40.0, 12.5, 4.0}, {-1.0, 0.0, 0.0}, simple, 0.0, "9", "5");
    box = boundingBox(side.shape);
    CHECK_THAT(box->max.x, WithinAbs(40.0, 1e-6));
    CHECK_THAT(box->min.x, WithinAbs(35.0 - tip, 1e-6));

    // Sizes that describe no hole are refused.
    HoleShape wrong = simple;
    wrong.diameter = 0.0;
    CHECK_THROWS_AS(holeTool(top, down, wrong, 0.0, "9", "4"), std::invalid_argument);
    wrong = counterbore;
    wrong.headDiameter = 4.0;
    CHECK_THROWS_AS(holeTool(top, down, wrong, 8.0, "9", "4"), std::invalid_argument);
    wrong = counterbore;
    wrong.headDepth = 9.0;
    CHECK_THROWS_AS(holeTool(top, down, wrong, 8.0, "9", "4"), std::invalid_argument);
    CHECK_THROWS_AS(holeTool(top, {0.0, 0.0, 0.0}, simple, 0.0, "9", "4"), std::invalid_argument);
}

TEST_CASE("A pull can taper, and can go up to a face", "[kernel][modeling]") {
    const std::vector<Region> square{Region{rectangle(planeXY(), 0.0, 0.0, 20.0, 20.0), {}}};

    // Tapered 10 degrees over 10 up: the top is narrower by 2·10·tan(10°) each way. A frustum
    // of a square pyramid.
    const double shrink = 10.0 * std::tan(10.0 * pi / 180.0);
    const NamedShape narrowing = pull(planeXY(), square, 0.0, 10.0, "7", 10.0 * pi / 180.0);
    CHECK(isValid(narrowing.shape));
    const double top = 20.0 - 2.0 * shrink;
    CHECK_THAT(volume(narrowing.shape),
               WithinRel(10.0 / 3.0 * (400.0 + top * top + 20.0 * top), 1e-6));
    auto box = boundingBox(narrowing.shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->max.x, WithinAbs(20.0, 1e-6));
    // The faces keep their names.
    CHECK(findFace(narrowing, "7/side/1") >= 0);
    CHECK(findFace(narrowing, "7/end/1") >= 0);
    CHECK(findFace(narrowing, "7/start/1") >= 0);
    // A negative taper widens, also going down.
    const NamedShape widening = pull(planeXY(), square, -10.0, 0.0, "7", -10.0 * pi / 180.0);
    const double bottom = 20.0 + 2.0 * shrink;
    CHECK_THAT(volume(widening.shape),
               WithinRel(10.0 / 3.0 * (400.0 + bottom * bottom + 20.0 * bottom), 1e-6));
    box = boundingBox(widening.shape);
    CHECK_THAT(box->min.z, WithinAbs(-10.0, 1e-6));
    CHECK_THAT(box->min.x, WithinAbs(-shrink, 1e-6));
    // Both ways at once, or too steep, is refused.
    CHECK_THROWS_AS(pull(planeXY(), square, -5.0, 5.0, "7", 0.1), std::invalid_argument);
    CHECK_THROWS_AS(pull(planeXY(), square, 0.0, 5.0, "7", pi / 2.0), std::invalid_argument);

    // Up to a parallel plane 12 above: exactly that far.
    Plane above = planeXY();
    above.origin = {0.0, 0.0, 12.0};
    NamedShape up = pullTo(planeXY(), square, above, "8");
    CHECK_THAT(volume(up.shape), WithinRel(400.0 * 12.0, 1e-9));
    // Up to a slanted plane, rising from 10 at x = 0 to 30 at x = 20: a wedge on a block.
    Plane slant;
    slant.origin = {0.0, 0.0, 10.0};
    const double len = std::sqrt(2.0);
    slant.normal = {-1.0 / len, 0.0, 1.0 / len};
    slant.xDirection = {1.0 / len, 0.0, 1.0 / len};
    up = pullTo(planeXY(), square, slant, "8");
    CHECK(isValid(up.shape));
    CHECK_THAT(volume(up.shape), WithinRel(20.0 * 20.0 * 20.0, 1e-6));
    box = boundingBox(up.shape);
    CHECK_THAT(box->max.z, WithinAbs(30.0, 1e-6));
    CHECK(findFace(up, "8/end/1") >= 0);
    CHECK(findFace(up, "8/side/2") >= 0);
    // Down to a plane below works the same way.
    Plane below = planeXY();
    below.origin = {0.0, 0.0, -4.0};
    up = pullTo(planeXY(), square, below, "8");
    box = boundingBox(up.shape);
    CHECK_THAT(box->min.z, WithinAbs(-4.0, 1e-9));
    // A plane that runs along the pull, or through the outline, cannot end it.
    CHECK_THROWS_AS(pullTo(planeXY(), square, planeXZ(), "8"), Error);
    Plane through;
    through.origin = {10.0, 0.0, 0.0};
    through.normal = {-1.0 / len, 0.0, 1.0 / len};
    through.xDirection = {1.0 / len, 0.0, 1.0 / len};
    CHECK_THROWS_AS(pullTo(planeXY(), square, through, "8"), Error);
}

namespace {

// The face of a shape whose area is `area`, to a part in a million.
Shape faceOfArea(const Shape& shape, double area) {
    for (int i = 0; i < subShapeCount(shape, SubShapeKind::Face); ++i) {
        Shape face = subShape(shape, SubShapeKind::Face, i);
        if (std::abs(surfaceArea(face) - area) < area * 1e-6) {
            return face;
        }
    }
    return {};
}

double areaOfFace(const NamedShape& shape, const std::string& name) {
    const int index = findFace(shape, name);
    return index >= 0 ? surfaceArea(subShape(shape.shape, SubShapeKind::Face, index)) : 0.0;
}

} // namespace

TEST_CASE("Outlines are wrapped onto a round face, keeping their size", "[kernel][modeling]") {
    // A rod of radius 20 up the Z axis, and a plane touching it on the -Y side, its x along X
    // and its y up Z.
    const Shape rod = makeCylinder(20.0, 60.0);
    const Shape round = faceOfArea(rod, 2.0 * pi * 20.0 * 60.0);
    REQUIRE_FALSE(round.isNull());
    const Plane touching = makePlane({0.0, -20.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0});
    // 10 across and 8 up: half a radian round the rod.
    const std::vector<Region> label{Region{rectangle(touching, -5.0, 20.0, 10.0, 8.0), {}}};

    // Raised 1.5 out of the rod.
    const NamedShape raised = wrapPull(touching, label, round, 0.0, 1.5, "9");
    CHECK(isValid(raised.shape));
    CHECK(countTopology(raised.shape).solids == 1);
    CHECK_THAT(volume(raised.shape), WithinRel(0.5 * (21.5 * 21.5 - 400.0) / 2.0 * 8.0, 1e-3));
    CHECK(asSet(raised.faceNames) == std::set<std::string>{"9/side/1", "9/side/2", "9/side/3",
                                                           "9/side/4", "9/start/1", "9/end/1"});
    // The start is on the rod, as big as the outline; the end is out at radius 21.5.
    CHECK_THAT(areaOfFace(raised, "9/start/1"), WithinRel(80.0, 1e-4));
    CHECK_THAT(areaOfFace(raised, "9/end/1"), WithinRel(0.5 * 21.5 * 8.0, 1e-4));
    // Round the side the plane is on, centered where the plane touches.
    auto box = boundingBox(raised.shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.y, WithinAbs(-21.5, 1e-3));
    CHECK_THAT(box->max.x, WithinAbs(21.5 * std::sin(0.25), 1e-3));
    CHECK_THAT(box->min.x, WithinAbs(-21.5 * std::sin(0.25), 1e-3));
    CHECK_THAT(box->min.z, WithinAbs(20.0, 1e-3));
    CHECK_THAT(box->max.z, WithinAbs(28.0, 1e-3));
    // Joined to the rod, it adds what it holds.
    const NamedShape joined = combine(nameFaces(rod, "rod"), raised, Combination::Join);
    CHECK_THAT(volume(joined.shape), WithinRel(volume(rod) + volume(raised.shape), 1e-6));

    // A ring: round curves, and a hole, wrap too. Its area stays on the rod and grows going
    // out as the radius does.
    const std::vector<Region> ring{
        Region{circle(touching, 0.0, 40.0, 3.0, "c"), {circle(touching, 0.0, 40.0, 1.0, "h")}}};
    const NamedShape washer = wrapPull(touching, ring, round, 0.0, 1.5, "9");
    CHECK(isValid(washer.shape));
    CHECK(asSet(washer.faceNames) ==
          std::set<std::string>{"9/side/c", "9/side/h", "9/start/c", "9/end/c"});
    CHECK_THAT(areaOfFace(washer, "9/start/c"), WithinRel(8.0 * pi, 1e-4));
    CHECK_THAT(areaOfFace(washer, "9/end/c"), WithinRel(8.0 * pi * 21.5 / 20.0, 1e-4));
    CHECK_THAT(volume(washer.shape),
               WithinRel(8.0 * pi / 20.0 * (21.5 * 21.5 - 400.0) / 2.0, 1e-2));

    // A plane farther off wraps the same: across the axis by the arc at the face.
    const Plane off = makePlane({0.0, -50.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0});
    const std::vector<Region> offLabel{Region{rectangle(off, -5.0, 20.0, 10.0, 8.0), {}}};
    CHECK_THAT(volume(wrapPull(off, offLabel, round, 0.0, 1.5, "9").shape),
               WithinRel(volume(raised.shape), 1e-6));

    // Inside a hole of radius 10 through a tube, from a plane in the hole: 4 across is 0.4 of
    // a radian. Out of the face goes toward the axis; a negative depth sinks into the tube.
    const Shape tube = combine(nameFaces(makeCylinder(30.0, 60.0), "a"),
                               nameFaces(makeCylinder(10.0, 60.0), "b"), Combination::Cut)
                           .shape;
    const Shape hole = faceOfArea(tube, 2.0 * pi * 10.0 * 60.0);
    REQUIRE_FALSE(hole.isNull());
    const Plane inside = makePlane({0.0, -5.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0});
    const std::vector<Region> small{Region{rectangle(inside, -2.0, 20.0, 4.0, 8.0), {}}};
    const NamedShape out = wrapPull(inside, small, hole, 0.0, 1.0, "9");
    CHECK(isValid(out.shape));
    CHECK_THAT(areaOfFace(out, "9/start/1"), WithinRel(0.4 * 10.0 * 8.0, 1e-4));
    CHECK_THAT(areaOfFace(out, "9/end/1"), WithinRel(0.4 * 9.0 * 8.0, 1e-4));
    box = boundingBox(out.shape);
    CHECK_THAT(box->min.y, WithinAbs(-10.0, 1e-3));
    const NamedShape sunk = wrapPull(inside, small, hole, 0.0, -1.5, "9");
    CHECK(isValid(sunk.shape));
    CHECK_THAT(areaOfFace(sunk, "9/end/1"), WithinRel(0.4 * 11.5 * 8.0, 1e-4));
    CHECK_THAT(volume(sunk.shape), WithinRel(0.4 * (11.5 * 11.5 - 100.0) / 2.0 * 8.0, 1e-2));
    box = boundingBox(sunk.shape);
    CHECK_THAT(box->min.y, WithinAbs(-11.5, 1e-3));

    // A flat face, a plane across the axis, a depth past the axis, and an outline wider than
    // the way round are refused.
    const Shape top = faceOfArea(rod, pi * 400.0);
    REQUIRE_FALSE(top.isNull());
    CHECK_THROWS_AS(wrapPull(touching, label, top, 0.0, 1.0, "9"), Error);
    const std::vector<Region> square{Region{rectangle(planeXY(), 0.0, 0.0, 5.0, 5.0), {}}};
    CHECK_THROWS_AS(wrapPull(planeXY(), square, round, 0.0, 1.0, "9"), Error);
    CHECK_THROWS_AS(wrapPull(touching, label, round, 0.0, -25.0, "9"), Error);
    const std::vector<Region> wide{Region{rectangle(touching, -70.0, 20.0, 140.0, 8.0), {}}};
    CHECK_THROWS_AS(wrapPull(touching, wide, round, 0.0, 1.0, "9"), Error);
    CHECK_THROWS_AS(wrapPull(touching, label, round, 1.0, 1.0, "9"), std::invalid_argument);
}

TEST_CASE("A loft goes through outlines on planes of their own", "[kernel][modeling]") {
    // A 20 by 20 square at the bottom, a 10 by 10 square 30 above it, centered over each other:
    // a frustum of a pyramid.
    const Plane top = makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const std::vector<OutlineCurve> bottom = rectangle(planeXY(), -10.0, -10.0, 20.0, 20.0);
    const std::vector<OutlineCurve> upper = rectangle(top, -5.0, -5.0, 10.0, 10.0, 5);
    const NamedShape frustum = loft({bottom, upper}, "7");
    CHECK(countTopology(frustum.shape).solids == 1);
    // h/3 (A1 + A2 + sqrt(A1 A2)).
    CHECK_THAT(volume(frustum.shape), WithinRel(30.0 / 3.0 * (400.0 + 100.0 + 200.0), 1e-6));
    // Four sides, named after the first outline, and the two ends.
    CHECK(asSet(frustum.faceNames) == std::set<std::string>{"7/side/1", "7/side/2", "7/side/3",
                                                            "7/side/4", "7/start/1", "7/end/5"});

    // A circle to a square, through a smaller circle.
    const Plane middle = makePlane({0.0, 0.0, 15.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const NamedShape blend = loft(
        {circle(planeXY(), 0.0, 0.0, 8.0, "a"), circle(middle, 0.0, 0.0, 4.0, "b"), upper}, "8");
    CHECK(countTopology(blend.shape).solids == 1);
    CHECK(volume(blend.shape) > 0.0);

    CHECK_THROWS_AS(loft({bottom}, "7"), std::invalid_argument);
    // Two outlines in the same place make nothing.
    CHECK_THROWS(loft({bottom, bottom}, "7"));
}

TEST_CASE("A sweep moves an outline along a path", "[kernel][modeling]") {
    // A 4 by 4 square in the XZ plane, moved along a straight line up Y and then a quarter turn.
    const Region square{rectangle(planeXZ(), -2.0, -2.0, 4.0, 4.0), {}};
    const Shape line = makeSegment({0.0, 0.0, 0.0}, {0.0, -25.0, 0.0});
    const NamedShape bar = sweep(planeXZ(), {square}, line, "7");
    CHECK(countTopology(bar.shape).solids == 1);
    CHECK_THAT(volume(bar.shape), WithinRel(16.0 * 25.0, 1e-6));
    CHECK(findFace(bar, "7/start/1") >= 0);
    CHECK(findFace(bar, "7/end/1") >= 0);
    CHECK(findFace(bar, "7/side/1") >= 0);

    // Along a line and an arc joined at their ends, given in any order: Pappus again for the
    // bend, of radius 20 about the Z axis through (20, -25).
    const Shape bend = makeArcEdge(planeXY(), 20.0, -25.0, 0.0, -25.0, 20.0, -45.0);
    const NamedShape elbow = sweep(planeXZ(), {square}, makeCompound({bend, line}), "8");
    CHECK(countTopology(elbow.shape).solids == 1);
    CHECK_THAT(volume(elbow.shape), WithinRel(16.0 * 25.0 + 16.0 * 20.0 * pi / 2.0, 1e-4));

    // Curves that do not join make no path.
    const Shape apart = makeSegment({50.0, 0.0, 0.0}, {60.0, 0.0, 0.0});
    CHECK_THROWS_AS(sweep(planeXZ(), {square}, makeCompound({line, apart}), "7"), Error);
    CHECK_THROWS_AS(sweep(planeXZ(), {}, line, "7"), std::invalid_argument);
}

TEST_CASE("A draft tilts faces about a plane", "[kernel][modeling]") {
    // A 20 by 20 by 10 block; its four sides tilted 5 degrees about its bottom, narrowing up.
    const NamedShape block = plate(20.0, 20.0, 10.0);
    std::vector<int> sides;
    for (std::size_t i = 0; i < block.faceNames.size(); ++i) {
        if (block.faceNames[i].find("/side/") != std::string::npos) {
            sides.push_back(static_cast<int>(i));
        }
    }
    REQUIRE(sides.size() == 4);
    const double angle = 5.0 * pi / 180.0;
    const NamedShape drafted = draft(block, sides, planeXY(), angle, "8");
    CHECK(countTopology(drafted.shape).solids == 1);
    // A frustum: 20 square at the bottom, 20 - 2 * 10 tan(5) square at the top.
    const double top = 20.0 - 2.0 * 10.0 * std::tan(angle);
    CHECK_THAT(volume(drafted.shape),
               WithinRel(10.0 / 3.0 * (400.0 + top * top + 20.0 * top), 1e-6));
    // The faces keep their names.
    CHECK(asSet(drafted.faceNames) == asSet(block.faceNames));
    // Negative widens it.
    CHECK(volume(draft(block, sides, planeXY(), -angle, "8").shape) > volume(block.shape));

    CHECK_THROWS_AS(draft(block, {}, planeXY(), angle, "8"), std::invalid_argument);
    CHECK_THROWS_AS(draft(block, sides, planeXY(), 0.0, "8"), std::invalid_argument);
}

TEST_CASE("A split cuts a body in two along a plane", "[kernel][modeling]") {
    const NamedShape block = plate(20.0, 10.0, 10.0);
    const Plane across = makePlane({5.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    const NamedShape halves = split(block, across, "8");
    CHECK(countTopology(halves.shape).solids == 2);
    CHECK_THAT(volume(halves.shape), WithinRel(2000.0, 1e-9));
    // Each piece is a body of its own, with its cut face named after its side.
    const std::vector<NamedShape> pieces = separated(halves);
    REQUIRE(pieces.size() == 2);
    std::set<double> volumes{volume(pieces[0].shape), volume(pieces[1].shape)};
    CHECK_THAT(*volumes.begin(), WithinRel(500.0, 1e-9));
    CHECK_THAT(*volumes.rbegin(), WithinRel(1500.0, 1e-9));
    CHECK(findFace(halves, "8/split/front") >= 0);
    CHECK(findFace(halves, "8/split/back") >= 0);
    // The faces it did not cut keep their names; the top is cut in two, so has two.
    CHECK(findFace(halves, "7/end/1") >= 0);
    CHECK(findFace(halves, "7/end/1;2") >= 0);

    // A plane that misses the body splits nothing.
    const Plane beside = makePlane({50.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    CHECK_THROWS_AS(split(block, beside, "8"), Error);
}

TEST_CASE("Pipes, coils, and threads", "[kernel][modeling]") {
    // A pipe along a line of 50: solid, then with walls 1 thick.
    const Shape line = makeSegment({0.0, 0.0, 0.0}, {0.0, 0.0, 50.0});
    const NamedShape rod = pipe(line, 10.0, 0.0, "7");
    CHECK(countTopology(rod.shape).solids == 1);
    CHECK_THAT(volume(rod.shape), WithinRel(pi * 25.0 * 50.0, 1e-6));
    CHECK(findFace(rod, "7/side/outside") >= 0);
    CHECK(findFace(rod, "7/start/pipe") >= 0);
    const NamedShape tube = pipe(line, 10.0, 1.0, "7");
    CHECK_THAT(volume(tube.shape), WithinRel(pi * (25.0 - 16.0) * 50.0, 1e-6));
    CHECK(findFace(tube, "7/side/inside") >= 0);
    // Round a bend too.
    const Shape bend = makeArcEdge(planeXZ(), 20.0, 50.0, 0.0, 50.0, 20.0, 70.0);
    CHECK(countTopology(pipe(makeCompound({line, bend}), 4.0, 0.0, "7").shape).solids == 1);
    CHECK_THROWS_AS(pipe(line, 10.0, 5.0, "7"), std::invalid_argument);

    // A coil of 3 turns, 20 across, rising 5 a turn, with a section 2 across: a tube of the
    // helix's length.
    const NamedShape spring = coil({{0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}}, 20.0, 5.0, 3.0, 2.0, "8");
    CHECK(countTopology(spring.shape).solids == 1);
    const double helix = 3.0 * std::hypot(2.0 * pi * 10.0, 5.0);
    CHECK_THAT(volume(spring.shape), WithinRel(pi * 1.0 * helix, 1e-2));
    const auto box = boundingBox(spring.shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->max.x, WithinAbs(11.0, 0.05));
    CHECK_THROWS_AS(coil({{0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}}, 20.0, 2.0, 3.0, 2.0, "8"),
                    std::invalid_argument);

    // A thread of pitch 1.5 on the outside of a rod 10 across and 20 long.
    const NamedShape bolt = nameFaces(makeCylinder(5.0, 20.0), "9");
    int side = -1;
    for (int i = 0; i < subShapeCount(bolt.shape, SubShapeKind::Face); ++i) {
        if (!planeOfFace(subShape(bolt.shape, SubShapeKind::Face, i)).has_value()) {
            side = i;
        }
    }
    REQUIRE(side >= 0);
    const NamedShape threaded = thread(bolt, side, 1.5, "10");
    CHECK(countTopology(threaded.shape).solids == 1);
    const double before = volume(bolt.shape);
    const double after = volume(threaded.shape);
    CHECK(after < before);
    // A groove 0.92 deep takes off less than a ring that deep would.
    CHECK(after > pi * (5.0 - 0.92) * (5.0 - 0.92) * 20.0);
    CHECK_THROWS_AS(thread(bolt, side == 0 ? 1 : 0, 1.5, "10"), Error);
}

TEST_CASE("Threads of any pitch cut, whole turns or not", "[kernel][modeling][thread]") {
    const NamedShape bolt = nameFaces(makeCylinder(5.0, 20.0), "9");
    int side = -1;
    for (int i = 0; i < subShapeCount(bolt.shape, SubShapeKind::Face); ++i) {
        if (!planeOfFace(subShape(bolt.shape, SubShapeKind::Face, i)).has_value()) {
            side = i;
        }
    }
    REQUIRE(side >= 0);
    for (const double pitch : {0.8, 1.0, 1.25, 1.4, 1.75, 3.0}) {
        INFO("pitch " << pitch);
        NamedShape threaded;
        CHECK_NOTHROW(threaded = thread(bolt, side, pitch, "10"));
        if (!threaded.shape.isNull()) {
            CHECK(countTopology(threaded.shape).solids == 1);
            CHECK(volume(threaded.shape) < volume(bolt.shape));
        }
    }
    // 21.4 turns' worth on a longer rod.
    const NamedShape longer = nameFaces(makeCylinder(5.0, 30.0), "11");
    int round = -1;
    for (int i = 0; i < subShapeCount(longer.shape, SubShapeKind::Face); ++i) {
        if (!planeOfFace(subShape(longer.shape, SubShapeKind::Face, i)).has_value()) {
            round = i;
        }
    }
    REQUIRE(round >= 0);
    CHECK_NOTHROW(thread(longer, round, 1.4, "12"));
}

TEST_CASE("Surfaces are pulled, patched, stitched, and thickened", "[kernel][modeling]") {
    // An L of two lines pulled 10 up: two faces sewn at the corner, not a solid.
    const auto at = [](double x, double y) { return toWorld(planeXY(), x, y); };
    const std::vector<OutlineCurve> l{{makeSegment(at(0, 0), at(20, 0)), "1"},
                                      {makeSegment(at(20, 0), at(20, 10)), "2"}};
    const NamedShape wall = pullSurface(planeXY(), l, 0.0, 10.0, "7");
    CHECK(countTopology(wall.shape).solids == 0);
    CHECK(countTopology(wall.shape).faces == 2);
    CHECK(findFace(wall, "7/side/1") >= 0);
    CHECK_THAT(surfaceArea(wall.shape), WithinRel(300.0, 1e-9));

    // A box from surfaces alone: four sides pulled, a patch at the bottom and the top.
    const std::vector<OutlineCurve> outline = rectangle(planeXY(), 0.0, 0.0, 20.0, 10.0);
    const NamedShape sides = pullSurface(planeXY(), outline, 0.0, 5.0, "8");
    const NamedShape bottom = patch(planeXY(), Region{outline, {}}, "9");
    const Plane up = makePlane({0.0, 0.0, 5.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const NamedShape top = patch(up, Region{rectangle(up, 0.0, 0.0, 20.0, 10.0), {}}, "10");
    CHECK(countTopology(bottom.shape).faces == 1);
    const NamedShape box = stitch({sides, bottom, top}, 1e-3, "11");
    CHECK(countTopology(box.shape).solids == 1);
    CHECK_THAT(volume(box.shape), WithinRel(1000.0, 1e-6));
    // Without its top it stays a surface, open.
    CHECK(countTopology(stitch({sides, bottom}, 1e-3, "11").shape).solids == 0);

    // The L thickened 2: a solid.
    const NamedShape thick = thicken(wall, 2.0, "12");
    CHECK(countTopology(thick.shape).solids == 1);
    // About 300 of area by 2, give or take what the corner shares.
    CHECK(volume(thick.shape) > 400.0);
    CHECK(volume(thick.shape) < 700.0);
    CHECK(findFace(thick, "7/side/1") >= 0);
}

TEST_CASE("Surfaces are lofted and swept from open or closed curves", "[kernel][modeling]") {
    const Plane up = makePlane({0.0, 0.0, 20.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    // Two straight lines, one 20 above the other: a flat sheet 20 by 20.
    const std::vector<OutlineCurve> low{{makeSegment({0.0, 0.0, 0.0}, {20.0, 0.0, 0.0}), "1"}};
    const std::vector<OutlineCurve> high{{makeSegment({0.0, 0.0, 20.0}, {20.0, 0.0, 20.0}), "2"}};
    const NamedShape sheet = loftSurface({low, high}, "5");
    CHECK(countTopology(sheet.shape).solids == 0);
    CHECK(countTopology(sheet.shape).faces == 1);
    CHECK_THAT(surfaceArea(sheet.shape), WithinRel(400.0, 1e-6));
    CHECK(findFace(sheet, "5/side/1") >= 0);
    // Two circles: the side of a cylinder, open at both ends.
    const std::vector<OutlineCurve> ring{{makeCircleEdge(planeXY(), 0.0, 0.0, 10.0), "1"}};
    const std::vector<OutlineCurve> ringUp{{makeCircleEdge(up, 0.0, 0.0, 10.0), "2"}};
    const NamedShape tube = loftSurface({ring, ringUp}, "6");
    CHECK(countTopology(tube.shape).solids == 0);
    CHECK_THAT(surfaceArea(tube.shape), WithinRel(2.0 * M_PI * 10.0 * 20.0, 1e-4));
    // Open and closed do not mix; one chain is not enough.
    CHECK_THROWS_AS(loftSurface({low, ringUp}, "6"), Error);
    CHECK_THROWS_AS(loftSurface({low}, "6"), std::invalid_argument);
    // Two lines that do not meet are not one chain.
    const std::vector<OutlineCurve> apart{{makeSegment({0.0, 0.0, 20.0}, {5.0, 0.0, 20.0}), "2"},
                                          {makeSegment({10.0, 0.0, 20.0}, {20.0, 0.0, 20.0}), "3"}};
    CHECK_THROWS_AS(loftSurface({low, apart}, "6"), Error);

    // A line swept 20 up a path: a sheet 20 by 20, and a circle: the side of a cylinder.
    const Shape path = makeSegment({0.0, 0.0, 0.0}, {0.0, 0.0, 20.0});
    const NamedShape swept = sweepSurface(low, path, "7");
    CHECK(countTopology(swept.shape).solids == 0);
    CHECK_THAT(surfaceArea(swept.shape), WithinRel(400.0, 1e-6));
    CHECK(findFace(swept, "7/side/1") >= 0);
    CHECK_THAT(surfaceArea(sweepSurface(ring, path, "8").shape),
               WithinRel(2.0 * M_PI * 10.0 * 20.0, 1e-4));
    // An L of two lines swept along an L of a path: four faces, sewn at the corners.
    const std::vector<OutlineCurve> l{{makeSegment({0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}), "1"},
                                      {makeSegment({10.0, 0.0, 0.0}, {10.0, 5.0, 0.0}), "2"}};
    const Shape bent = makeCompound({makeSegment({0.0, 0.0, 0.0}, {0.0, 0.0, 20.0}),
                                     makeSegment({0.0, 0.0, 20.0}, {0.0, -30.0, 20.0})});
    const NamedShape channel = sweepSurface(l, bent, "9");
    CHECK(countTopology(channel.shape).faces == 4);
    CHECK_THROWS_AS(sweepSurface({}, path, "9"), Error);
}

TEST_CASE("Surfaces are trimmed, keeping one side", "[kernel][modeling]") {
    // A wall 20 long and 10 high along X, and a plane across it at x = 5, facing +X.
    const std::vector<OutlineCurve> line{{makeSegment({0.0, 0.0, 0.0}, {20.0, 0.0, 0.0}), "1"}};
    const NamedShape wall = pullSurface(planeXY(), line, 0.0, 10.0, "7");
    const Plane across = makePlane({5.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    const NamedShape kept = trimSurface(wall, across, false, "8");
    CHECK(countTopology(kept.shape).faces == 1);
    CHECK_THAT(surfaceArea(kept.shape), WithinRel(150.0, 1e-6));
    CHECK(boundingBox(kept.shape)->min.x > 4.9);
    CHECK(findFace(kept, "7/side/1") >= 0);
    // The other side.
    CHECK_THAT(surfaceArea(trimSurface(wall, across, true, "8").shape), WithinRel(50.0, 1e-6));
    // A plane beside it cuts nothing; a solid is not trimmed.
    const Plane beside = makePlane({30.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    CHECK_THROWS_AS(trimSurface(wall, beside, false, "8"), Error);
    CHECK_THROWS_AS(trimSurface(plate(10.0, 10.0, 10.0), across, false, "8"), Error);

    // Trimmed by another surface: a wall along Y at x = 12, its face facing one way or the other.
    const std::vector<OutlineCurve> fence{
        {makeSegment({12.0, -5.0, -1.0}, {12.0, 5.0, -1.0}), "1"}};
    const NamedShape tool = pullSurface(planeXY(), fence, 0.0, 12.0, "9");
    const double one = surfaceArea(trimSurface(wall, tool.shape, false, "8").shape);
    const double other = surfaceArea(trimSurface(wall, tool.shape, true, "8").shape);
    CHECK_THAT(one + other, WithinRel(200.0, 1e-6));
    CHECK_THAT(std::min(one, other), WithinRel(80.0, 1e-6));
}

TEST_CASE("A chamfer of two distances", "[kernel][modeling]") {
    const NamedShape block = plate(20.0, 10.0, 10.0);
    const std::vector<int> upright = uprightEdges(block);
    REQUIRE(!upright.empty());
    // One upright edge, 10 long, cut 2 back on one face and 4 on the other: a triangle of 4.
    const NamedShape cut = chamfer(block, {upright.front()}, 2.0, "8", 4.0);
    CHECK_THAT(volume(cut.shape), WithinRel(2000.0 - 0.5 * 2.0 * 4.0 * 10.0, 1e-9));
    CHECK_THAT(volume(chamfer(block, {upright.front()}, 2.0, "8").shape),
               WithinRel(2000.0 - 0.5 * 2.0 * 2.0 * 10.0, 1e-9));
    CHECK_THROWS_AS(chamfer(block, {upright.front()}, 2.0, "8", -1.0), std::invalid_argument);
}

TEST_CASE("Text is made into solid letters", "[kernel][modeling]") {
    const NamedShape word = textSolid(planeXY(), 5.0, 5.0, "LCAD", 10.0, 0.0, 2.0, "Sans", "7");
    CHECK(countTopology(word.shape).solids >= 4);
    CHECK(volume(word.shape) > 20.0);
    const auto box = boundingBox(word.shape);
    REQUIRE(box.has_value());
    // Starting where it was put, 2 deep, about as tall as asked, and wider than it is tall.
    CHECK(box->min.x >= 5.0 - 1.0);
    CHECK_THAT(box->max.z - box->min.z, WithinAbs(2.0, 1e-6));
    CHECK(box->max.y - box->min.y > 5.0);
    CHECK(box->max.y - box->min.y < 15.0);
    CHECK(box->max.x - box->min.x > 15.0);
    CHECK_THROWS_AS(textSolid(planeXY(), 0.0, 0.0, "  ", 10.0, 0.0, 2.0, "Sans", "7"),
                    std::invalid_argument);
}
