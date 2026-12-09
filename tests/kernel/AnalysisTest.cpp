// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/kernel/Analysis.h>
#include <lcad/kernel/Error.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/SubShapes.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace lcad::kernel;
using Catch::Matchers::WithinAbs;

namespace {

// Whether every value is near one of `expected`.
bool allAmong(const AnalysisMesh& mesh, const std::vector<double>& expected, double tolerance) {
    return std::all_of(mesh.values.begin(), mesh.values.end(), [&](double value) {
        return std::any_of(expected.begin(), expected.end(),
                           [&](double e) { return std::abs(value - e) <= tolerance; });
    });
}

bool anyNear(const AnalysisMesh& mesh, double expected, double tolerance) {
    return std::any_of(mesh.values.begin(), mesh.values.end(),
                       [&](double value) { return std::abs(value - expected) <= tolerance; });
}

void checkWellFormed(const AnalysisMesh& mesh) {
    REQUIRE_FALSE(mesh.nodes.empty());
    REQUIRE_FALSE(mesh.triangles.empty());
    CHECK(mesh.normals.size() == mesh.nodes.size());
    CHECK(mesh.values.size() == mesh.nodes.size());
    const int count = static_cast<int>(mesh.nodes.size());
    for (const auto& triangle : mesh.triangles) {
        for (const int index : triangle) {
            REQUIRE(index >= 0);
            REQUIRE(index < count);
        }
    }
}

} // namespace

TEST_CASE("Draft is measured against a direction", "[kernel][analysis]") {
    // A box: its top faces along +Z, its bottom against it, its sides square to it.
    const AnalysisMesh box = draftAnalysis(makeBox(10.0, 20.0, 30.0), {0.0, 0.0, 1.0});
    checkWellFormed(box);
    CHECK(allAmong(box, {-90.0, 0.0, 90.0}, 1e-9));
    CHECK(anyNear(box, 90.0, 1e-9));
    CHECK(anyNear(box, -90.0, 1e-9));
    CHECK(anyNear(box, 0.0, 1e-9));
    // Against -X instead: the side at x = 0 faces along it.
    const AnalysisMesh sideways = draftAnalysis(makeBox(10.0, 20.0, 30.0), {-1.0, 0.0, 0.0});
    CHECK(anyNear(sideways, 90.0, 1e-9));

    // A cone 10 high, narrowing from 10 to 5 round: its side leans in by atan(5 / 10).
    const AnalysisMesh cone = draftAnalysis(makeCone(10.0, 5.0, 10.0), {0.0, 0.0, 1.0});
    checkWellFormed(cone);
    const double lean = std::atan(0.5) * 180.0 / 3.14159265358979323846;
    CHECK(allAmong(cone, {-90.0, lean, 90.0}, 1e-6));
    CHECK(anyNear(cone, lean, 1e-6));

    CHECK_THROWS_AS(draftAnalysis(makeBox(1.0, 1.0, 1.0), {0.0, 0.0, 0.0}), std::invalid_argument);
    CHECK_THROWS_AS(draftAnalysis(Shape(), {0.0, 0.0, 1.0}), std::invalid_argument);
}

TEST_CASE("Curvature is measured as one over the radius", "[kernel][analysis]") {
    // A cylinder 5 round: its side bends with a radius of 5, its ends are flat.
    const AnalysisMesh cylinder = curvatureAnalysis(makeCylinder(5.0, 10.0));
    checkWellFormed(cylinder);
    CHECK(allAmong(cylinder, {0.0, 0.2}, 1e-6));
    CHECK(anyNear(cylinder, 0.2, 1e-6));
    CHECK(anyNear(cylinder, 0.0, 1e-9));
    // A ball 4 round bends the same everywhere.
    const AnalysisMesh ball = curvatureAnalysis(makeSphere(4.0));
    checkWellFormed(ball);
    CHECK(allAmong(ball, {0.25}, 1e-6));
}

TEST_CASE("Thickness is measured straight through a solid", "[kernel][analysis]") {
    // A box: from each face straight through to the one across from it.
    const AnalysisMesh box = thicknessAnalysis(makeBox(10.0, 20.0, 30.0));
    checkWellFormed(box);
    CHECK(allAmong(box, {10.0, 20.0, 30.0}, 1e-6));
    CHECK(anyNear(box, 10.0, 1e-6));
    CHECK(anyNear(box, 30.0, 1e-6));

    // A box hollowed out to walls 2 thick, its top left open: the walls are 2 through.
    const NamedShape solid = nameFaces(makeBox(20.0, 20.0, 20.0), "1");
    int top = -1;
    for (int i = 0; i < static_cast<int>(solid.faceNames.size()); ++i) {
        const auto bounds = boundingBox(subShape(solid.shape, SubShapeKind::Face, i));
        if (bounds.has_value() && bounds->min.z > 19.999) {
            top = i;
        }
    }
    REQUIRE(top >= 0);
    const AnalysisMesh hollow = thicknessAnalysis(shell(solid, {top}, 2.0, "2").shape);
    checkWellFormed(hollow);
    const double thinnest = *std::min_element(hollow.values.begin(), hollow.values.end());
    CHECK_THAT(thinnest, WithinAbs(2.0, 1e-6));

    // A surface has no inside: there is nothing to go through.
    const NamedShape sheet =
        nameFaces(subShape(makeBox(1.0, 1.0, 1.0), SubShapeKind::Face, 0), "3");
    const AnalysisMesh open = thicknessAnalysis(sheet.shape);
    checkWellFormed(open);
    CHECK(std::all_of(open.values.begin(), open.values.end(),
                      [](double value) { return std::isinf(value); }));
}
