// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/document/Document.h>
#include <lcad/document/File.h>
#include <lcad/kernel/Check.h>
#include <lcad/kernel/Measure.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Plane.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/Stop.h>
#include <lcad/kernel/SubShapes.h>
#include <lcad/sketch/Edit.h>

#include <TempDir.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace lcad::document;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using lcad::sketch::ConstraintKind;

namespace {

const double pi = 3.14159265358979323846;

// A document with the makings of a bracket: a fully dimensioned plate outline on the XY plane,
// and, for a hole, a circle in a second sketch on the same plane.
struct Bracket {
    Document document;
    ObjectId outline;
    ObjectId holes;
    lcad::sketch::ConstraintId width = 0;
    lcad::sketch::ConstraintId height = 0;
    lcad::sketch::EntityId circle = 0;
    lcad::sketch::EntityId bottom = 0;
    ObjectId plate;  // the Pull that makes the plate
    ObjectId hole;   // the Pull that cuts the hole
    ObjectId rounds; // the Fillet on the plate's four upright edges

    [[nodiscard]] const Body& body() const {
        return *document.findBody(document.findFeature(plate)->body);
    }
    [[nodiscard]] double volume() const { return lcad::kernel::volume(body().shape); }
    void setWidth(double value) {
        lcad::sketch::Sketch geometry = document.findSketch(outline)->geometry;
        REQUIRE(lcad::sketch::tryDimensionValue(geometry, width, value).ok());
        document.setSketchGeometry(outline, geometry, "Change Dimension");
    }
};

// The plate outline: `w` by `h` from the origin, held there, with both sizes dimensioned.
void drawOutline(Bracket& made, double w, double h) {
    made.outline = made.document.addSketch("Outline", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    const lcad::sketch::RectangleParts r = lcad::sketch::addRectangle(s, {0.0, 0.0}, {w, h});
    made.bottom = r.bottom;
    s.addConstraint(ConstraintKind::Coincident, s.find(r.bottom)->start, s.origin());
    made.width = s.addConstraint(ConstraintKind::Distance, s.find(r.bottom)->start,
                                 s.find(r.bottom)->end, 0, w);
    made.height = s.addConstraint(ConstraintKind::Distance, s.find(r.right)->start,
                                  s.find(r.right)->end, 0, h);
    REQUIRE(s.solve().isFullyConstrained());
    made.document.setSketchGeometry(made.outline, s, "Rectangle");
}

Feature pullOf(ObjectId sketch, double distance, Operation operation = Operation::NewBody,
               ObjectId body = {}) {
    Feature feature;
    feature.kind = FeatureKind::Pull;
    feature.sketch = sketch;
    feature.distance = distance;
    feature.operation = operation;
    feature.body = body;
    return feature;
}

// The names of the plate's four upright edges: those between two of the pull's side faces.
std::vector<std::string> uprightEdges(const Document& document, ObjectId body) {
    std::vector<std::string> found;
    for (const std::string& name : lcad::kernel::edgeNames(document.namedBody(body))) {
        const std::size_t bar = name.find('|');
        if (bar != std::string::npos && name.find("/side/") < bar &&
            name.find("/side/", bar) != std::string::npos) {
            found.push_back(name);
        }
    }
    return found;
}

// The whole bracket: a 60 by 40 plate 8 thick, a hole of radius 6 through it at (20, 20), and
// its four corners rounded to 5.
void makeBracket(Bracket& made) {
    drawOutline(made, 60.0, 40.0);
    made.plate = made.document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = made.document.findFeature(made.plate)->body;

    made.holes = made.document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    made.circle = s.addCircle({20.0, 20.0}, 6.0);
    made.document.setSketchGeometry(made.holes, s, "Circle");
    made.hole = made.document.addFeature(pullOf(made.holes, 8.0, Operation::Cut, body));

    Feature rounds;
    rounds.kind = FeatureKind::Fillet;
    rounds.body = body;
    rounds.edges = uprightEdges(made.document, body);
    REQUIRE(rounds.edges.size() == 4);
    rounds.size = 5.0;
    made.rounds = made.document.addFeature(rounds);
}

// What the bracket's volume should be for a plate of `w` by `h`.
double bracketVolume(double w, double h) {
    return (w * h - (4.0 - pi) * 25.0 - pi * 36.0) * 8.0;
}

} // namespace

TEST_CASE("A pull makes a body from a sketch, as one undoable step", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    std::vector<Change::Kind> heard;
    document.addListener([&heard](const Change& change) { heard.push_back(change.kind); });

    const ObjectId id = document.addFeature(pullOf(made.outline, 8.0));
    made.plate = id;
    REQUIRE(document.features().size() == 1);
    const Feature& feature = *document.findFeature(id);
    CHECK(feature.name == "Pull 1");
    CHECK(document.featureError(id).empty());
    CHECK(document.undoLabel() == "Pull");
    // It made a body, which is listed like any other and knows where it comes from.
    REQUIRE(document.bodies().size() == 1);
    const Body& body = document.bodies()[0];
    CHECK(body.id == feature.body);
    CHECK(body.name == "Body");
    CHECK(body.madeBy == id);
    CHECK(body.visible);
    CHECK_THAT(lcad::kernel::volume(body.shape), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
    CHECK(body.faceNames.size() == 6);
    // The timeline has the sketch, then the pull. The body is what they give, not an entry.
    CHECK(document.timeline() == std::vector<ObjectId>{made.outline, id});
    CHECK(document.kindOf(made.outline) == ItemKind::Sketch);
    CHECK(document.kindOf(id) == ItemKind::Feature);
    CHECK(document.historyMarker() == 2);
    // Listeners heard of the body, of its shape, and of the timeline.
    CHECK(std::count(heard.begin(), heard.end(), Change::Kind::BodyAdded) == 1);
    CHECK(std::count(heard.begin(), heard.end(), Change::Kind::BodyGeometryChanged) == 1);
    CHECK(std::count(heard.begin(), heard.end(), Change::Kind::TimelineChanged) >= 1);
    CHECK(heard.back() == Change::Kind::HistoryChanged);

    // (References into the document end with the next edit; keep the id.)
    const ObjectId bodyId = feature.body;
    document.undo();
    CHECK(document.features().empty());
    CHECK(document.bodies().empty());
    CHECK(document.timeline() == std::vector<ObjectId>{made.outline});
    document.redo();
    REQUIRE(document.findFeature(id) != nullptr);
    REQUIRE(document.findBody(bodyId) != nullptr);
    CHECK(document.findFeature(id)->body == bodyId);
    CHECK_THAT(made.volume(), WithinRel(19200.0, 1e-9));

    // A second pull is "Pull 2" and makes "Body 2".
    const ObjectId second = document.addFeature(pullOf(made.outline, -3.0));
    CHECK(document.findFeature(second)->name == "Pull 2");
    CHECK(document.findBody(document.findFeature(second)->body)->name == "Body 2");
    CHECK_THAT(
        lcad::kernel::boundingBox(document.findBody(document.findFeature(second)->body)->shape)
            ->min.z,
        WithinAbs(-3.0, 1e-9));

    // What it names has to be there.
    CHECK_THROWS_AS(document.addFeature(pullOf(ObjectId{999}, 5.0)), std::invalid_argument);
    CHECK_THROWS_AS(document.addFeature(pullOf(made.outline, 5.0, Operation::Join, ObjectId{999})),
                    std::invalid_argument);
    CHECK(document.features().size() == 2);
}

// The acceptance test of Phase 3, at the level of the document: build a dimensioned bracket,
// edit the first sketch, and verify that the features after it update.
TEST_CASE("A bracket follows the sketch it was built on", "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;
    CHECK(document.timeline() ==
          std::vector<ObjectId>{made.outline, made.plate, made.holes, made.hole, made.rounds});
    for (const ObjectId feature : {made.plate, made.hole, made.rounds}) {
        CHECK(document.featureError(feature).empty());
    }
    REQUIRE(document.bodies().size() == 1);
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    CHECK(lcad::kernel::isValid(made.body().shape));

    // Change the width of the plate in the first sketch. The hole stays where it is, the
    // rounded corners move out with the corners, and nothing fails.
    made.setWidth(85.0);
    for (const ObjectId feature : {made.plate, made.hole, made.rounds}) {
        CHECK(document.featureError(feature).empty());
    }
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(85.0, 40.0), 1e-9));
    const auto box = lcad::kernel::boundingBox(made.body().shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->max.x, WithinAbs(85.0, 1e-6));
    CHECK_THAT(box->max.z, WithinAbs(8.0, 1e-6));
    // The fillet still holds on to the edges it rounded: the names it keeps are the same.
    CHECK(document.findFeature(made.rounds)->edges.size() == 4);

    // One undo step puts the sketch and everything built on it back.
    document.undo();
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    document.redo();
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(85.0, 40.0), 1e-9));
}

TEST_CASE("A feature that cannot be applied says why, and the model carries on without it",
          "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;

    SECTION("a fillet too large for a plate that was made narrower") {
        // 9 wide leaves no room for two corners of radius 5.
        made.setWidth(9.0);
        CHECK(document.featureError(made.plate).empty());
        CHECK_THAT(document.featureError(made.rounds),
                   ContainsSubstring("radius does not fit these edges"));
        // The hole no longer meets the plate either, and says so.
        CHECK_THAT(document.featureError(made.hole),
                   ContainsSubstring("does not reach Body, so there is nothing to cut away"));
        // The body is what the features that still work make of it: the bare plate.
        CHECK_THAT(made.volume(), WithinRel(9.0 * 40.0 * 8.0, 1e-9));
        // Put right, everything is applied again without anything having been lost.
        made.setWidth(60.0);
        CHECK(document.featureError(made.rounds).empty());
        CHECK(document.featureError(made.hole).empty());
        CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    }
    SECTION("an outline that is no longer closed") {
        lcad::sketch::Sketch geometry = document.findSketch(made.outline)->geometry;
        geometry.remove(made.bottom);
        document.setSketchGeometry(made.outline, geometry, "Delete");
        CHECK_THAT(document.featureError(made.plate), ContainsSubstring("no closed outline"));
        // Without the plate there is no body for the others to work on, and each says which.
        CHECK(made.body().shape.isNull());
        CHECK_THAT(document.featureError(made.hole),
                   ContainsSubstring("Body, does not exist at this point"));
        CHECK_THAT(document.featureError(made.rounds), ContainsSubstring("does not exist"));
        // The features are all still there to be put right, and undo does that.
        CHECK(document.features().size() == 3);
        document.undo();
        CHECK(document.featureError(made.plate).empty());
        CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    }
    SECTION("an edge that is gone is named") {
        // Pull only the plate again, this time from a sketch with other curves: the edges the
        // fillet knows are not there any more.
        Feature changed = *document.findFeature(made.plate);
        changed.sketch = made.holes;
        document.changeFeature(made.plate, changed);
        CHECK(document.featureError(made.plate).empty());
        const std::string why = document.featureError(made.rounds);
        CHECK_THAT(why, ContainsSubstring("An edge it works on no longer exists"));
        CHECK_THAT(why,
                   ContainsSubstring("the edge between a side of Pull 1 and a side of Pull 1"));
    }
    SECTION("a sketch that is deleted") {
        document.removeSketch(made.holes);
        CHECK_THAT(document.featureError(made.hole), ContainsSubstring("sketch it was made from"));
        // The plate and its rounded corners do not depend on it.
        CHECK(document.featureError(made.rounds).empty());
        CHECK_THAT(made.volume(), WithinRel((2400.0 - (4.0 - pi) * 25.0) * 8.0, 1e-9));
    }
}

TEST_CASE("Features are suppressed, restored, changed, and removed", "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;

    document.setFeatureSuppressed(made.rounds, true);
    CHECK(document.findFeature(made.rounds)->suppressed);
    CHECK(document.featureError(made.rounds).empty());
    CHECK_THAT(made.volume(), WithinRel((2400.0 - pi * 36.0) * 8.0, 1e-9));
    CHECK(document.undoLabel() == "Suppress Fillet 1");
    document.setFeatureSuppressed(made.rounds, false);
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));

    // A larger radius, and a thicker plate.
    Feature rounds = *document.findFeature(made.rounds);
    rounds.size = 8.0;
    document.changeFeature(made.rounds, rounds);
    CHECK_THAT(made.volume(), WithinRel((2400.0 - (4.0 - pi) * 64.0 - pi * 36.0) * 8.0, 1e-9));
    CHECK(document.undoLabel() == "Edit Fillet 1");
    document.undo();
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));

    document.renameFeature(made.hole, "Mounting Hole");
    CHECK(document.findFeature(made.hole)->name == "Mounting Hole");
    CHECK_THROWS_AS(document.renameFeature(made.hole, "  "), std::invalid_argument);

    // Without the hole.
    document.removeFeature(made.hole);
    CHECK(document.findFeature(made.hole) == nullptr);
    CHECK(document.timeline() ==
          std::vector<ObjectId>{made.outline, made.plate, made.holes, made.rounds});
    CHECK_THAT(made.volume(), WithinRel((2400.0 - (4.0 - pi) * 25.0) * 8.0, 1e-9));
    document.undo();
    CHECK(document.timeline() ==
          std::vector<ObjectId>{made.outline, made.plate, made.holes, made.hole, made.rounds});
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));

    // Removing the body removes what makes it and what works on it, as one step.
    const ObjectId body = document.findFeature(made.plate)->body;
    document.removeBody(body);
    CHECK(document.bodies().empty());
    CHECK(document.features().empty());
    CHECK(document.sketches().size() == 2);
    CHECK(document.undoLabel() == "Delete Body");
    document.undo();
    CHECK(document.features().size() == 3);
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));

    CHECK_THROWS_AS(document.removeFeature(ObjectId{999}), std::invalid_argument);
    CHECK_THROWS_AS(document.changeFeature(ObjectId{999}, rounds), std::invalid_argument);
    CHECK_THROWS_AS(document.setFeatureSuppressed(ObjectId{999}, true), std::invalid_argument);
}

TEST_CASE("The history marker, and editing a feature, show the model as it was",
          "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;
    CHECK(document.historyMarker() == 5);

    // Back to after the plate was pulled: no hole, no rounded corners.
    document.setHistoryMarker(2);
    CHECK(document.historyMarker() == 2);
    CHECK_THAT(made.volume(), WithinRel(19200.0, 1e-9));
    CHECK(document.featureError(made.rounds).empty());
    // Back to the very start: the body does not exist yet.
    document.setHistoryMarker(0);
    CHECK(made.body().shape.isNull());
    document.undo();
    CHECK_THAT(made.volume(), WithinRel(19200.0, 1e-9));

    // What is added now goes in where the marker is, and is applied.
    Feature bevel;
    bevel.kind = FeatureKind::Chamfer;
    bevel.body = made.body().id;
    bevel.edges = {uprightEdges(document, made.body().id).front()};
    bevel.size = 2.0;
    const ObjectId added = document.addFeature(bevel);
    CHECK(document.timeline() == std::vector<ObjectId>{made.outline, made.plate, added, made.holes,
                                                       made.hole, made.rounds});
    CHECK(document.historyMarker() == 3);
    CHECK_THAT(made.volume(), WithinRel(19200.0 - 2.0 * 8.0, 1e-9));
    // Forward to the end: the corner that was beveled can no longer be rounded, which the
    // fillet reports while the rest is applied.
    document.setHistoryMarker(99);
    CHECK(document.historyMarker() == 6);
    CHECK_THAT(document.featureError(made.rounds), ContainsSubstring("no longer exists"));
    document.undo();
    document.undo();
    document.undo();
    CHECK(document.historyMarker() == 5);
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));

    // Editing a feature shows the model as it is just before it, so that what it refers to
    // can be seen. That is not an edit: it leaves nothing to undo.
    const std::string lastStep = document.undoLabel();
    const bool modified = document.isModified();
    document.setEditedFeature(made.rounds);
    CHECK(document.editedFeature() == made.rounds);
    CHECK_THAT(made.volume(), WithinRel((2400.0 - pi * 36.0) * 8.0, 1e-9));
    // The edges it rounds are there to be found by name.
    const lcad::kernel::NamedShape before = document.namedBody(made.body().id);
    for (const std::string& edge : document.findFeature(made.rounds)->edges) {
        CHECK(lcad::kernel::findEdge(before, edge) >= 0);
    }
    document.setEditedFeature({});
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    CHECK(document.undoLabel() == lastStep);
    CHECK(document.isModified() == modified);
    CHECK_THROWS_AS(document.setEditedFeature(ObjectId{999}), std::invalid_argument);
}

TEST_CASE("The timeline can be reordered only where nothing depends on the order",
          "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;
    const std::vector<ObjectId> before = document.timeline();

    // The fillet works on the body the pull makes.
    try {
        document.moveInTimeline(made.rounds, 0);
        FAIL("the fillet cannot come before the pull");
    } catch (const std::invalid_argument& refusal) {
        CHECK_THAT(refusal.what(), ContainsSubstring("Fillet 1 works on Body, which Pull 1 makes"));
    }
    // A pull cannot come before its sketch.
    try {
        document.moveInTimeline(made.plate, 0);
        FAIL("the pull cannot come before its sketch");
    } catch (const std::invalid_argument& refusal) {
        CHECK_THAT(refusal.what(), ContainsSubstring("Pull 1 is made from Outline"));
    }
    CHECK(document.timeline() == before);

    // Rounding the corners before cutting the hole is allowed, and gives the same bracket.
    document.moveInTimeline(made.rounds, 2);
    CHECK(document.timeline() ==
          std::vector<ObjectId>{made.outline, made.plate, made.rounds, made.holes, made.hole});
    CHECK(document.featureError(made.rounds).empty());
    CHECK(document.featureError(made.hole).empty());
    CHECK_THAT(made.volume(), WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    document.undo();
    CHECK(document.timeline() == before);
    CHECK_THROWS_AS(document.moveInTimeline(ObjectId{999}, 0), std::invalid_argument);
}

TEST_CASE("Timeline items are grouped, and moving them in or out regroups them",
          "[document][feature]") {
    Document document;
    std::vector<ObjectId> items;
    for (int i = 0; i < 6; ++i) {
        items.push_back(document.addBody("Box " + std::to_string(i + 1),
                                         lcad::kernel::makeBox(1.0 + i, 1.0, 1.0)));
    }
    const ObjectId a = items[0], b = items[1], c = items[2], d = items[3], e = items[4],
                   f = items[5];

    // Only items that follow one another, none of them grouped yet, make a group.
    CHECK_THROWS_AS(document.groupInTimeline({b, d}, "Gap"), std::invalid_argument);
    CHECK_THROWS_AS(document.groupInTimeline({}, "Nothing"), std::invalid_argument);
    CHECK_THROWS_AS(document.groupInTimeline({b}, " "), std::invalid_argument);
    CHECK(document.uniqueGroupName("Group") == "Group 1");
    const ObjectId group = document.groupInTimeline({c, b}, "Group 1");
    CHECK(document.undoLabel() == "Group");
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});
    CHECK(document.groupOf(b) == group);
    CHECK(document.groupOf(c) == group);
    CHECK_FALSE(document.groupOf(a).isValid());
    CHECK_FALSE(document.groupOf(d).isValid());
    CHECK(document.uniqueGroupName("Group") == "Group 2");
    CHECK_THROWS_AS(document.groupInTimeline({c, d}, "Overlap"), std::invalid_argument);

    // Something added inside a group is in it; added past its end, it is not.
    document.setHistoryMarker(2);
    const ObjectId inside = document.addBody("Inside", lcad::kernel::makeBox(1.0, 2.0, 3.0));
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, inside, c});
    document.undo();
    document.undo();
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});

    // Put between two items of the group, an item joins it.
    document.moveInTimeline(e, 2);
    CHECK(document.timeline() == std::vector<ObjectId>{a, b, e, c, d, f});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, e, c});
    CHECK(document.undoLabel() == "Reorder Timeline");
    document.undo();
    CHECK(document.timeline() == std::vector<ObjectId>{a, b, c, d, e, f});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});

    // Moved away, it leaves; moved within, or to the group's end, it stays.
    document.moveInTimeline(b, 4);
    CHECK(document.timeline() == std::vector<ObjectId>{a, c, d, e, b, f});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{c});
    CHECK_FALSE(document.groupOf(b).isValid());
    document.undo();
    document.moveInTimeline(b, 2);
    CHECK(document.timeline() == std::vector<ObjectId>{a, c, b, d, e, f});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{c, b});
    document.undo();

    // A group of one goes along with its item, and goes away if that joins another group.
    const ObjectId single = document.groupInTimeline({e}, "Single");
    document.moveInTimeline(e, 0);
    CHECK(document.groupItems(single) == std::vector<ObjectId>{e});
    document.moveInTimeline(e, 2);
    CHECK(document.timeline() == std::vector<ObjectId>{a, b, e, c, d, f});
    CHECK(document.findGroup(single) == nullptr);
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, e, c});
    document.undo();
    CHECK(document.groupItems(single) == std::vector<ObjectId>{e});
    document.undo();
    document.undo();
    CHECK(document.findGroup(single) == nullptr);

    // Asked for, an item joins a group it is put next to, or leaves one, where it is.
    document.moveInTimeline(a, 0, group);
    CHECK(document.timeline() == std::vector<ObjectId>{a, b, c, d, e, f});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{a, b, c});
    document.undo();
    document.moveInTimeline(c, 2, ObjectId{});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b});
    document.undo();
    CHECK_THROWS_AS(document.moveInTimeline(e, 4, group), std::invalid_argument);
    CHECK_THROWS_AS(document.moveInTimeline(e, 2, ObjectId{}), std::invalid_argument);
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});

    // A group moves as a whole, but not into another.
    document.moveGroupInTimeline(group, 5);
    CHECK(document.timeline() == std::vector<ObjectId>{a, d, e, b, c, f});
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});
    CHECK(document.undoLabel() == "Move Group");
    document.moveGroupInTimeline(group, 0);
    CHECK(document.timeline() == std::vector<ObjectId>{b, c, a, d, e, f});
    const ObjectId other = document.groupInTimeline({d, e}, "Other");
    CHECK_THROWS_AS(document.moveGroupInTimeline(group, 4), std::invalid_argument);
    document.undo();
    document.undo();
    document.undo();
    CHECK(document.timeline() == std::vector<ObjectId>{a, b, c, d, e, f});
    CHECK(document.findGroup(other) == nullptr);

    // Removing items leaves the rest of the group; undoing it brings them back into it.
    document.removeBody(b);
    CHECK(document.groupItems(group) == std::vector<ObjectId>{c});
    document.removeBody(c);
    CHECK(document.groupItems(group).empty());
    CHECK_FALSE(document.groupOf(d).isValid());
    document.undo();
    document.undo();
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});

    // Renamed and taken away, each an undo step; the items stay where they are.
    document.renameGroup(group, "Base");
    CHECK(document.findGroup(group)->name == "Base");
    CHECK(document.undoLabel() == "Rename Group");
    CHECK_THROWS_AS(document.renameGroup(group, ""), std::invalid_argument);

    // Groups are saved with the document.
    const lcad::test::TempDir directory;
    const auto path = directory.file("grouped.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    REQUIRE(loaded.document->timelineGroups().size() == 1);
    CHECK(loaded.document->timelineGroups()[0].name == "Base");
    CHECK(loaded.document->groupItems(group) == std::vector<ObjectId>{b, c});

    document.ungroup(group);
    CHECK(document.timelineGroups().empty());
    CHECK(document.timeline() == std::vector<ObjectId>{a, b, c, d, e, f});
    CHECK(document.undoLabel() == "Ungroup");
    document.undo();
    CHECK(document.groupItems(group) == std::vector<ObjectId>{b, c});
    CHECK_THROWS_AS(document.ungroup(ObjectId{999}), std::invalid_argument);
}

TEST_CASE("Configurations set parameters and suppression, and follow the model",
          "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    const ObjectId width = document.addParameter("width", "60 mm");
    const ObjectId thick = document.addParameter("thick", "8 mm");
    document.setDimensionExpression(made.outline, made.width, "width");
    Feature plate = pullOf(made.outline, 1.0);
    plate.expressions["distance"] = "thick";
    made.plate = document.addFeature(plate);
    const ObjectId body = document.findFeature(made.plate)->body;
    made.holes = document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    s.addCircle({20.0, 20.0}, 6.0);
    document.setSketchGeometry(made.holes, s, "Circle");
    made.hole = document.addFeature(pullOf(made.holes, 8.0, Operation::Cut, body));
    const double hole = pi * 36.0;
    CHECK_THAT(made.volume(), WithinRel((2400.0 - hole) * 8.0, 1e-9));

    // The first configuration is the active one; it sets nothing yet.
    CHECK_THROWS_AS(document.setParameterConfigured(width, true), std::invalid_argument);
    CHECK(document.uniqueConfigurationName("Configuration") == "Configuration 1");
    const ObjectId small = document.addConfiguration("Small");
    CHECK(document.undoLabel() == "New Configuration");
    CHECK(document.activeConfiguration() == small);
    document.setParameterConfigured(width, true);
    document.setParameterConfigured(thick, true);
    document.setFeatureConfigured(made.hole, true);
    CHECK(document.configuredParameters() == std::vector<ObjectId>{width, thick});
    CHECK(document.configuredFeatures() == std::vector<ObjectId>{made.hole});
    CHECK(document.findConfiguration(small)->parameters.at(width) == "60 mm");
    CHECK(document.findConfiguration(small)->suppressed.at(made.hole) == false);

    // A second one sets the same, to what the model has; it is not active until chosen.
    const ObjectId large = document.addConfiguration("Large");
    CHECK(document.activeConfiguration() == small);
    Configuration changed = *document.findConfiguration(large);
    CHECK(changed.parameters.at(thick) == "8 mm");
    changed.parameters[width] = "90 mm";
    changed.parameters[thick] = "12 mm";
    changed.suppressed[made.hole] = true;
    document.changeConfiguration(changed);
    CHECK_THAT(made.volume(), WithinRel((2400.0 - hole) * 8.0, 1e-9));
    Configuration missing = changed;
    missing.parameters.erase(thick);
    CHECK_THROWS_AS(document.changeConfiguration(missing), std::invalid_argument);

    // Choosing it sets the model, as one step.
    document.activateConfiguration(large);
    CHECK(document.activeConfiguration() == large);
    CHECK(document.undoLabel() == "Switch to Large");
    CHECK(document.findParameter(width)->expression == "90 mm");
    CHECK(document.findFeature(made.hole)->suppressed);
    CHECK_THAT(made.volume(), WithinRel(90.0 * 40.0 * 12.0, 1e-9));
    document.undo();
    CHECK(document.activeConfiguration() == small);
    CHECK_THAT(made.volume(), WithinRel((2400.0 - hole) * 8.0, 1e-9));
    document.redo();
    CHECK_THAT(made.volume(), WithinRel(90.0 * 40.0 * 12.0, 1e-9));

    // A change in the model to what the active one sets is a change to it, in the same step.
    Parameter thicker = *document.findParameter(thick);
    thicker.expression = "15 mm";
    document.changeParameter(thick, thicker);
    CHECK(document.findConfiguration(large)->parameters.at(thick) == "15 mm");
    CHECK(document.findConfiguration(small)->parameters.at(thick) == "8 mm");
    document.setFeatureSuppressed(made.hole, false);
    CHECK(document.findConfiguration(large)->suppressed.at(made.hole) == false);
    document.undo();
    CHECK(document.findConfiguration(large)->suppressed.at(made.hole) == true);
    CHECK(document.findFeature(made.hole)->suppressed);

    // Changing the active one changes the model; a new name for a parameter follows into all.
    Configuration larger = *document.findConfiguration(large);
    larger.parameters[width] = "width2";
    document.addParameter("width2", "100 mm");
    document.changeConfiguration(larger);
    CHECK_THAT(made.volume(), WithinRel(100.0 * 40.0 * 15.0, 1e-9));
    Parameter renamed = *document.findParameter(document.findParameter("width2")->id);
    renamed.name = "broad";
    document.changeParameter(renamed.id, renamed);
    CHECK(document.findConfiguration(large)->parameters.at(width) == "broad");

    // Saved, and opened again, with the active one.
    const lcad::test::TempDir directory;
    const auto path = directory.file("configured.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    REQUIRE(loaded.document->configurations().size() == 2);
    CHECK(loaded.document->configurations() == document.configurations());
    CHECK(loaded.document->activeConfiguration() == large);

    // Back to the first, and then without it: the model stays as it is.
    document.activateConfiguration(small);
    CHECK_THAT(made.volume(), WithinRel((2400.0 - hole) * 8.0, 1e-9));
    document.removeConfiguration(small);
    CHECK_FALSE(document.activeConfiguration().isValid());
    CHECK_THAT(made.volume(), WithinRel((2400.0 - hole) * 8.0, 1e-9));
    document.undo();
    CHECK(document.activeConfiguration() == small);

    // No longer set by any, a parameter is left as it is.
    document.setParameterConfigured(thick, false);
    CHECK(document.configuredParameters() == std::vector<ObjectId>{width});
    CHECK(document.undoLabel() == "Stop Configuring thick");
}

TEST_CASE("Only what depends on a change is built again", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    const ObjectId plate = document.addFeature(pullOf(made.outline, 8.0));
    // A second body from a second sketch, with a feature of its own.
    const ObjectId other = document.addSketch("Disc", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    s.addCircle({200.0, 0.0}, 10.0);
    document.setSketchGeometry(other, s, "Circle");
    const ObjectId disc = document.addFeature(pullOf(other, 5.0));
    const ObjectId plateBody = document.findFeature(plate)->body;
    const ObjectId discBody = document.findFeature(disc)->body;

    const auto* plateBefore = document.findBody(plateBody)->shape.impl();
    const auto* discBefore = document.findBody(discBody)->shape.impl();
    std::vector<ObjectId> reshaped;
    document.addListener([&reshaped](const Change& change) {
        if (change.kind == Change::Kind::BodyGeometryChanged) {
            reshaped.push_back(change.body);
        }
    });
    made.setWidth(70.0);
    // The plate is a new shape. The disc is the very shape it was, and nobody was told
    // otherwise.
    CHECK(document.findBody(plateBody)->shape.impl() != plateBefore);
    CHECK(document.findBody(discBody)->shape.impl() == discBefore);
    CHECK(reshaped == std::vector<ObjectId>{plateBody});

    // While rebuilding is suspended, edits are taken and the bodies wait.
    document.suspendRebuild();
    made.setWidth(90.0);
    made.setWidth(100.0);
    CHECK_THAT(lcad::kernel::volume(document.findBody(plateBody)->shape),
               WithinRel(70.0 * 40.0 * 8.0, 1e-9));
    document.resumeRebuild();
    CHECK_THAT(lcad::kernel::volume(document.findBody(plateBody)->shape),
               WithinRel(100.0 * 40.0 * 8.0, 1e-9));
    CHECK(reshaped == std::vector<ObjectId>{plateBody, plateBody});
    CHECK_THROWS_AS(document.resumeRebuild(), std::logic_error);
}

TEST_CASE("Features work on bodies that were put in as they are", "[document][feature]") {
    Document document;
    const ObjectId box = document.addBody("Box", lcad::kernel::makeBox(50.0, 30.0, 20.0));
    // A boss on top of the box, joined to it.
    lcad::kernel::Plane top = lcad::kernel::planeXY();
    top.origin = {0.0, 0.0, 20.0};
    const ObjectId sketch = document.addSketch("Sketch 1", top);
    lcad::sketch::Sketch s;
    const lcad::sketch::EntityId circle = s.addCircle({25.0, 15.0}, 5.0);
    document.setSketchGeometry(sketch, s, "Circle");
    const ObjectId boss = document.addFeature(pullOf(sketch, 10.0, Operation::Join, box));

    CHECK(document.featureError(boss).empty());
    CHECK(document.bodies().size() == 1);
    CHECK(document.timeline() == std::vector<ObjectId>{box, sketch, boss});
    CHECK(document.kindOf(box) == ItemKind::Body);
    const Body& body = *document.findBody(box);
    CHECK_THAT(lcad::kernel::volume(body.shape), WithinRel(30000.0 + pi * 25.0 * 10.0, 1e-9));
    // The body keeps the shape it was given, which is what a feature before the boss sees.
    CHECK_THAT(lcad::kernel::volume(body.source), WithinRel(30000.0, 1e-9));
    document.setHistoryMarker(1);
    CHECK_THAT(lcad::kernel::volume(document.findBody(box)->shape), WithinRel(30000.0, 1e-9));
    document.undo();

    // Turned into a cut, a blind hole. Turned into a body of its own, a second body.
    Feature changed = *document.findFeature(boss);
    changed.operation = Operation::Cut;
    changed.distance = -8.0;
    document.changeFeature(boss, changed);
    CHECK_THAT(lcad::kernel::volume(document.findBody(box)->shape),
               WithinRel(30000.0 - pi * 25.0 * 8.0, 1e-9));
    changed.operation = Operation::NewBody;
    changed.distance = 10.0;
    document.changeFeature(boss, changed);
    REQUIRE(document.bodies().size() == 2);
    const ObjectId made = document.findFeature(boss)->body;
    CHECK(made != box);
    CHECK(document.findBody(made)->madeBy == boss);
    CHECK_THAT(lcad::kernel::volume(document.findBody(made)->shape),
               WithinRel(pi * 25.0 * 10.0, 1e-9));
    CHECK_THAT(lcad::kernel::volume(document.findBody(box)->shape), WithinRel(30000.0, 1e-9));
    // And back: the body it made goes, as part of the same step.
    document.undo();
    CHECK(document.bodies().size() == 1);
    CHECK(document.findFeature(boss)->body == box);
    document.redo();
    changed.operation = Operation::Join;
    changed.body = box;
    document.changeFeature(boss, changed);
    CHECK(document.bodies().size() == 1);
    CHECK_THAT(lcad::kernel::volume(document.findBody(box)->shape),
               WithinRel(30000.0 + pi * 25.0 * 10.0, 1e-9));

    // The edge where the boss meets the box can be rounded, by its name.
    Feature rounds;
    rounds.kind = FeatureKind::Fillet;
    rounds.body = box;
    rounds.size = 2.0;
    for (const std::string& name : lcad::kernel::edgeNames(document.namedBody(box))) {
        if (name.find("/side/" + std::to_string(circle)) != std::string::npos &&
            name.find("/f") != std::string::npos) {
            rounds.edges.push_back(name);
        }
    }
    REQUIRE(rounds.edges.size() == 1);
    const ObjectId fillet = document.addFeature(rounds);
    CHECK(document.featureError(fillet).empty());
    CHECK(lcad::kernel::volume(document.findBody(box)->shape) > 30000.0 + pi * 25.0 * 10.0);

    // Removing the box removes what was built on it.
    document.removeBody(box);
    CHECK(document.bodies().empty());
    CHECK(document.features().empty());
    document.undo();
    CHECK(document.features().size() == 2);
    CHECK(document.featureError(fillet).empty());
}

TEST_CASE("Revolve and shell are features too", "[document][feature]") {
    Document document;
    const ObjectId sketch = document.addSketch("Sketch 1", lcad::kernel::planeXZ());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {20.0, 0.0}, {30.0, 6.0});
    const lcad::sketch::EntityId axis = s.addLine({0.0, -10.0}, {0.0, 30.0});
    s.setConstruction(axis, true);
    document.setSketchGeometry(sketch, s, "Draw");

    Feature turn;
    turn.kind = FeatureKind::Revolve;
    turn.sketch = sketch;
    turn.axis = axis;
    turn.angle = 360.0;
    const ObjectId ring = document.addFeature(turn);
    CHECK(document.featureError(ring).empty());
    CHECK(document.findFeature(ring)->name == "Revolve 1");
    const ObjectId body = document.findFeature(ring)->body;
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(60.0 * 2.0 * pi * 25.0, 1e-9));
    turn = *document.findFeature(ring);
    turn.angle = 90.0;
    document.changeFeature(ring, turn);
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(60.0 * 2.0 * pi * 25.0 / 4.0, 1e-9));
    // Without its axis it cannot be applied, and says what is missing.
    lcad::sketch::Sketch without = document.findSketch(sketch)->geometry;
    without.remove(axis);
    document.setSketchGeometry(sketch, without, "Delete");
    CHECK_THAT(document.featureError(ring), ContainsSubstring("line it turns about"));
    document.undo();
    turn.angle = 400.0;
    document.changeFeature(ring, turn);
    CHECK_THAT(document.featureError(ring), ContainsSubstring("at most 360 degrees"));
    document.undo();

    // Hollow the quarter ring out through one of its ends.
    Feature hollow;
    hollow.kind = FeatureKind::Shell;
    hollow.body = body;
    hollow.size = 1.0;
    for (const std::string& name : document.findBody(body)->faceNames) {
        if (name.find("/start/") != std::string::npos) {
            hollow.faces.push_back(name);
        }
    }
    REQUIRE(hollow.faces.size() == 1);
    const double solid = lcad::kernel::volume(document.findBody(body)->shape);
    const ObjectId shell = document.addFeature(hollow);
    CHECK(document.featureError(shell).empty());
    CHECK(document.findFeature(shell)->name == "Shell 1");
    CHECK(lcad::kernel::volume(document.findBody(body)->shape) < solid * 0.6);
    hollow = *document.findFeature(shell);
    hollow.size = 20.0;
    document.changeFeature(shell, hollow);
    CHECK_THAT(document.featureError(shell), ContainsSubstring("walls are too thick"));
}

TEST_CASE("Saved state with features is checked like the rest", "[document][feature]") {
    Bracket made;
    makeBracket(made);
    const Document& document = made.document;
    const auto stateOf = [&document] {
        DocumentState state;
        state.bodies = document.bodies();
        state.sketches = document.sketches();
        state.features = document.features();
        state.timeline = document.timeline();
        state.nextId = document.nextObjectId();
        return state;
    };

    // Rebuilt from its sketches and features alone, it is the same bracket.
    Document copy(stateOf());
    CHECK(copy.timeline() == document.timeline());
    CHECK(copy.featureError(made.rounds).empty());
    REQUIRE(copy.bodies().size() == 1);
    CHECK_THAT(lcad::kernel::volume(copy.bodies()[0].shape),
               WithinRel(bracketVolume(60.0, 40.0), 1e-9));
    CHECK_FALSE(copy.isModified());
    CHECK_FALSE(copy.canUndo());

    // Without a timeline, things are applied in the order they are listed.
    DocumentState state = stateOf();
    state.timeline.clear();
    CHECK(Document(state).timeline().size() == 5);

    state = stateOf();
    state.timeline.pop_back();
    CHECK_THROWS_AS(Document(state), std::invalid_argument);
    state = stateOf();
    std::swap(state.timeline[0], state.timeline[1]);
    CHECK_THROWS_AS(Document(state), std::invalid_argument);
    state = stateOf();
    state.features[0].body = ObjectId{999};
    CHECK_THROWS_AS(Document(state), std::invalid_argument);
    state = stateOf();
    state.bodies[0].madeBy = made.rounds;
    CHECK_THROWS_AS(Document(state), std::invalid_argument);
    state = stateOf();
    state.features[1].id = state.features[0].id;
    CHECK_THROWS_AS(Document(state), std::invalid_argument);
    state = stateOf();
    state.features[0].name = " ";
    CHECK_THROWS_AS(Document(state), std::invalid_argument);
}

TEST_CASE("A feature can be tried on the model without changing it", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    int heard = 0;
    document.addListener([&heard](const Change&) { ++heard; });
    const std::string drawn = document.undoLabel();

    // A new body: the result is the pulled plate, and the tool is the same solid.
    FeatureTrial trial = document.tryFeature(pullOf(made.outline, 8.0));
    CHECK(trial.error.empty());
    CHECK_THAT(lcad::kernel::volume(trial.result.shape), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
    CHECK_THAT(lcad::kernel::volume(trial.tool.shape), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
    CHECK(trial.result.faceNames.size() == 6);
    CHECK(heard == 0);
    CHECK(document.undoLabel() == drawn);
    CHECK(document.bodies().empty());

    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    made.holes = document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    made.circle = s.addCircle({20.0, 20.0}, 6.0);
    document.setSketchGeometry(made.holes, s, "Circle");
    const std::string lastStep = document.undoLabel();

    // A cut: the result is the body with the hole, the tool the cylinder that is cut away.
    trial = document.tryFeature(pullOf(made.holes, 8.0, Operation::Cut, body));
    CHECK(trial.error.empty());
    CHECK_THAT(lcad::kernel::volume(trial.result.shape),
               WithinRel((60.0 * 40.0 - pi * 36.0) * 8.0, 1e-6));
    CHECK_THAT(lcad::kernel::volume(trial.tool.shape), WithinRel(pi * 36.0 * 8.0, 1e-6));
    // The body itself is as it was.
    CHECK_THAT(made.volume(), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
    CHECK(document.undoLabel() == lastStep);

    // One that misses the body fails with the reason, and still has its tool to show.
    trial = document.tryFeature(pullOf(made.holes, -8.0, Operation::Cut, body));
    CHECK(trial.result.shape.isNull());
    CHECK_THAT(trial.error, ContainsSubstring("does not reach"));
    CHECK_FALSE(trial.tool.shape.isNull());

    // A fillet of edges the body has, and one whose radius cannot fit.
    Feature rounds;
    rounds.kind = FeatureKind::Fillet;
    rounds.body = body;
    rounds.edges = uprightEdges(document, body);
    rounds.size = 5.0;
    trial = document.tryFeature(rounds);
    CHECK(trial.error.empty());
    CHECK(trial.tool.shape.isNull());
    CHECK_THAT(lcad::kernel::volume(trial.result.shape),
               WithinRel((60.0 * 40.0 - (4.0 - pi) * 25.0) * 8.0, 1e-6));
    rounds.size = 30.0;
    trial = document.tryFeature(rounds);
    CHECK(trial.result.shape.isNull());
    CHECK_FALSE(trial.error.empty());

    // While a feature is being edited, a trial sees the model as it is just before it.
    made.hole = document.addFeature(pullOf(made.holes, 8.0, Operation::Cut, body));
    document.setEditedFeature(made.hole);
    trial = document.tryFeature(pullOf(made.holes, 4.0, Operation::Cut, body));
    CHECK_THAT(lcad::kernel::volume(trial.result.shape),
               WithinRel((60.0 * 40.0 * 8.0 - pi * 36.0 * 4.0), 1e-6));
    document.setEditedFeature({});
    CHECK(heard > 0);
}

TEST_CASE("A pattern on a path repeats features along the curves of a sketch",
          "[document][feature]") {
    Bracket made;
    drawOutline(made, 100.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 5.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    made.holes = document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    made.circle = s.addCircle({10.0, 20.0}, 3.0);
    document.setSketchGeometry(made.holes, s, "Circle");
    made.hole = document.addFeature(pullOf(made.holes, 5.0, Operation::Cut, body));
    const double hole = pi * 9.0 * 5.0;
    const double solid = 100.0 * 40.0 * 5.0;
    REQUIRE_THAT(made.volume(), WithinRel(solid - hole, 1e-6));

    // A path from the far end back to the hole: it starts at the end nearer the hole.
    const ObjectId way = document.addSketch("Way", lcad::kernel::planeXY());
    lcad::sketch::Sketch line;
    line.addLine({90.0, 20.0}, {10.0, 20.0});
    document.setSketchGeometry(way, line, "Line");

    Feature along;
    along.kind = FeatureKind::PathPattern;
    along.body = body;
    along.sources = {made.hole};
    along.pathSketch = way;
    along.count = 5;
    along.fillPath = true;
    const ObjectId pattern = document.addFeature(along);
    CHECK(document.findFeature(pattern)->name == "Path Pattern 1");
    REQUIRE(document.featureError(pattern).empty());
    // At 10, 30, 50, 70, and 90.
    CHECK_THAT(made.volume(), WithinRel(solid - 5.0 * hole, 1e-6));

    // Set apart instead: three, 15 apart, fit; five, 25 apart, do not.
    Feature apart = *document.findFeature(pattern);
    apart.fillPath = false;
    apart.count = 3;
    apart.spacing = 15.0;
    document.changeFeature(pattern, apart);
    CHECK(document.featureError(pattern).empty());
    CHECK_THAT(made.volume(), WithinRel(solid - 3.0 * hole, 1e-6));
    apart.count = 5;
    apart.spacing = 25.0;
    document.changeFeature(pattern, apart);
    CHECK_THAT(document.featureError(pattern), ContainsSubstring("past the end of its path"));
    document.undo();
    document.undo();

    // It follows its path: a shorter one brings the spread copies closer, still five.
    lcad::sketch::Sketch moved;
    moved.addLine({50.0, 20.0}, {10.0, 20.0});
    document.setSketchGeometry(way, moved, "Line");
    CHECK(document.featureError(pattern).empty());
    // At 10, 20, 30, 40, and 50: holes 6 across, 10 apart, do not overlap.
    CHECK_THAT(made.volume(), WithinRel(solid - 5.0 * hole, 1e-6));
    document.undo();

    // Saved and opened again, it is the same pattern.
    const lcad::test::TempDir directory;
    const auto path = directory.file("path-pattern.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    const Feature* reread = loaded.document->findFeature(pattern);
    REQUIRE(reread != nullptr);
    CHECK(*reread == *document.findFeature(pattern));
    CHECK(loaded.document->featureError(pattern).empty());

    // Curves that do not join end to end make no path.
    const ObjectId broken = document.addSketch("Broken", lcad::kernel::planeXY());
    lcad::sketch::Sketch two;
    two.addLine({10.0, 20.0}, {30.0, 20.0});
    two.addLine({50.0, 20.0}, {70.0, 20.0});
    document.setSketchGeometry(broken, two, "Lines");
    Feature lost = *document.findFeature(pattern);
    lost.pathSketch = broken;
    document.changeFeature(pattern, lost);
    CHECK_THAT(document.featureError(pattern), ContainsSubstring("do not join end to end"));
}

TEST_CASE("Patterns and mirrors repeat features and follow them", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    made.holes = document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    made.circle = s.addCircle({10.0, 10.0}, 3.0);
    document.setSketchGeometry(made.holes, s, "Circle");
    made.hole = document.addFeature(pullOf(made.holes, 8.0, Operation::Cut, body));
    const double hole = pi * 9.0 * 8.0;
    const double solid = 60.0 * 40.0 * 8.0;
    REQUIRE_THAT(made.volume(), WithinRel(solid - hole, 1e-6));

    // Four along X, 15 apart, and two along Y, 20 apart: eight holes.
    Feature grid;
    grid.kind = FeatureKind::RectangularPattern;
    grid.body = body;
    grid.sources = {made.hole};
    grid.reference = "X";
    grid.count = 4;
    grid.spacing = 15.0;
    grid.reference2 = "Y";
    grid.count2 = 2;
    grid.spacing2 = 20.0;
    const ObjectId pattern = document.addFeature(grid);
    CHECK(document.findFeature(pattern)->name == "Rectangular Pattern 1");
    CHECK(document.featureError(pattern).empty());
    CHECK_THAT(made.volume(), WithinRel(solid - 8.0 * hole, 1e-6));
    CHECK(document.undoLabel() == "Rectangular Pattern");

    // The copies follow the hole: a larger circle makes every hole larger.
    lcad::sketch::Sketch larger = document.findSketch(made.holes)->geometry;
    larger.addConstraint(ConstraintKind::Radius, made.circle, 0, 0, 4.0);
    larger.solve();
    document.setSketchGeometry(made.holes, larger, "Radius");
    CHECK_THAT(made.volume(), WithinRel(solid - 8.0 * pi * 16.0 * 8.0, 1e-6));
    document.undo();
    CHECK_THAT(made.volume(), WithinRel(solid - 8.0 * hole, 1e-6));

    // Copies that run off the plate take nothing away, and are no failure.
    Feature longer = *document.findFeature(pattern);
    longer.count = 6;
    document.changeFeature(pattern, longer);
    CHECK(document.featureError(pattern).empty());
    CHECK_THAT(made.volume(), WithinRel(solid - 8.0 * hole, 1e-6));
    document.undo();

    // The faces of the copies are named after what they copy, by the pattern.
    bool named = false;
    for (const std::string& face : document.namedBody(body).faceNames) {
        if (face.rfind(std::to_string(pattern.value) + "/1.", 0) == 0 &&
            face.find("/" + std::to_string(made.hole.value) + "/side/") != std::string::npos) {
            named = true;
        }
    }
    CHECK(named);

    // It cannot come before the hole it copies.
    CHECK_THROWS_WITH(document.moveInTimeline(pattern, 2),
                      ContainsSubstring("copies Pull 2, so it cannot come before it"));

    // Suppressing the hole makes the pattern fail, and say why.
    document.setFeatureSuppressed(made.hole, true);
    CHECK_THAT(document.featureError(pattern), ContainsSubstring("is suppressed"));
    CHECK_THAT(made.volume(), WithinRel(solid, 1e-9));
    document.undo();

    // Too few is refused.
    Feature single = *document.findFeature(pattern);
    single.count = 1;
    single.reference2.clear();
    document.changeFeature(pattern, single);
    CHECK_THAT(document.featureError(pattern), ContainsSubstring("nothing to repeat"));
    document.undo();

    // Saved and opened again, the pattern is there and builds the same.
    const lcad::test::TempDir directory;
    const auto path = directory.file("pattern.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    const Feature* reread = loaded.document->findFeature(pattern);
    REQUIRE(reread != nullptr);
    CHECK(*reread == *document.findFeature(pattern));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(body)->shape),
               WithinRel(solid - 8.0 * hole, 1e-6));
}

TEST_CASE("Circular patterns and mirrors", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    made.holes = document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    made.circle = s.addCircle({40.0, 20.0}, 2.0);
    document.setSketchGeometry(made.holes, s, "Circle");
    made.hole = document.addFeature(pullOf(made.holes, 8.0, Operation::Cut, body));
    const double hole = pi * 4.0 * 8.0;
    const double solid = 60.0 * 40.0 * 8.0;

    // Around an upright axis through the middle of the plate: the round face of a hole there.
    lcad::sketch::Sketch middle = document.findSketch(made.holes)->geometry;
    middle.addCircle({30.0, 20.0}, 1.0);
    document.setSketchGeometry(made.holes, middle, "Circle");
    REQUIRE(document.featureError(made.hole).empty());
    std::string axisFace;
    const lcad::kernel::NamedShape plate = document.namedBody(body);
    for (std::size_t i = 0; i < plate.faceNames.size(); ++i) {
        const auto axis = lcad::kernel::axisOf(lcad::kernel::subShape(
            plate.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i)));
        if (axis.has_value() && std::abs(axis->origin.x - 30.0) < 1e-6 &&
            std::abs(axis->origin.y - 20.0) < 1e-6 && std::abs(axis->direction.z) > 0.999 &&
            plate.faceNames[i].find("/side/") != std::string::npos) {
            axisFace = plate.faceNames[i];
        }
    }
    REQUIRE_FALSE(axisFace.empty());
    // Only the outer hole is to be repeated; the middle one is a hole of its own.
    Feature ring;
    ring.kind = FeatureKind::CircularPattern;
    ring.body = body;
    ring.sources = {made.hole};
    ring.reference = axisFace;
    ring.count = 4;
    ring.angle = 360.0;
    const ObjectId around = document.addFeature(ring);
    CHECK(document.featureError(around).empty());
    // Each copy of the feature copies both of its holes; the middle ones land on each other.
    CHECK_THAT(made.volume(), WithinRel(solid - 4.0 * hole - pi * 8.0, 1e-6));
    const auto box = lcad::kernel::boundingBox(made.body().shape);
    REQUIRE(box.has_value());

    // Half a turn, with three: at 0, 90, and 180 degrees.
    Feature half = *document.findFeature(around);
    half.angle = 180.0;
    half.count = 3;
    document.changeFeature(around, half);
    CHECK_THAT(made.volume(), WithinRel(solid - 3.0 * hole - pi * 8.0, 1e-6));
    document.undo();

    // The face that gives the axis goes: the pattern says so.
    lcad::sketch::Sketch without = document.findSketch(made.holes)->geometry;
    for (const lcad::sketch::Entity& entity : without.entities()) {
        if (entity.kind == lcad::sketch::EntityKind::Circle && entity.id != made.circle) {
            without.remove(entity.id);
            break;
        }
    }
    document.setSketchGeometry(made.holes, without, "Delete");
    CHECK_THAT(document.featureError(around), ContainsSubstring("no longer exists"));
    document.undo();
    CHECK(document.featureError(around).empty());

    // A mirror of the whole body in the YZ plane doubles it.
    Feature mirror;
    mirror.kind = FeatureKind::Mirror;
    mirror.body = body;
    mirror.reference = "YZ";
    const ObjectId image = document.addFeature(mirror);
    CHECK(document.featureError(image).empty());
    CHECK_THAT(made.volume(), WithinRel(2.0 * (solid - 4.0 * hole - pi * 8.0), 1e-6));
    const auto doubled = lcad::kernel::boundingBox(made.body().shape);
    REQUIRE(doubled.has_value());
    CHECK_THAT(doubled->min.x, WithinAbs(-60.0, 1e-6));
    // In a face of the body: the right end, at x = 60.
    std::string end;
    const lcad::kernel::NamedShape now = document.namedBody(body);
    for (std::size_t i = 0; i < now.faceNames.size(); ++i) {
        const auto plane = lcad::kernel::planeOfFace(lcad::kernel::subShape(
            now.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i)));
        if (plane.has_value() && plane->normal.x > 0.999) {
            end = now.faceNames[i];
        }
    }
    document.undo();
    REQUIRE_FALSE(end.empty());
    mirror.reference = end;
    const ObjectId other = document.addFeature(mirror);
    CHECK(document.featureError(other).empty());
    const auto across = lcad::kernel::boundingBox(made.body().shape);
    REQUIRE(across.has_value());
    CHECK_THAT(across->max.x, WithinAbs(120.0, 1e-6));
    // A face that is not flat is no plane to mirror in.
    Feature curved = *document.findFeature(other);
    curved.reference = axisFace;
    document.changeFeature(other, curved);
    CHECK_THAT(document.featureError(other), ContainsSubstring("is not flat"));
}

namespace {

// The name of the plate's top face: the flat one facing up at the top.
std::string topFace(const Document& document, ObjectId body) {
    const lcad::kernel::NamedShape named = document.namedBody(body);
    std::string found;
    double highest = -1e9;
    for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
        const lcad::kernel::Shape face = lcad::kernel::subShape(
            named.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i));
        const auto plane = lcad::kernel::planeOfFace(face);
        if (plane.has_value() && plane->normal.z > 0.999 && plane->origin.z > highest) {
            highest = plane->origin.z;
            found = named.faceNames[i];
        }
    }
    return found;
}

} // namespace

TEST_CASE("Sketches follow the face or the plane they are drawn on", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;

    // A hole drawn on the plate's top face, cut 8 down from it.
    const std::string top = topFace(document, body);
    REQUIRE_FALSE(top.empty());
    const lcad::kernel::Shape topShape =
        lcad::kernel::subShape(document.namedBody(body).shape, lcad::kernel::SubShapeKind::Face,
                               lcad::kernel::findFace(document.namedBody(body), top));
    const ObjectId onTop =
        document.addSketch("On top", *lcad::kernel::planeOfFace(topShape), body, top);
    CHECK(document.findSketch(onTop)->attachedTo == body);
    lcad::sketch::Sketch s;
    s.addCircle({10.0, 10.0}, 4.0);
    document.setSketchGeometry(onTop, s, "Circle");
    const ObjectId hole = document.addFeature(pullOf(onTop, -8.0, Operation::Cut, body));
    REQUIRE(document.featureError(hole).empty());
    CHECK_THAT(made.volume(), WithinRel(60.0 * 40.0 * 8.0 - pi * 16.0 * 8.0, 1e-6));

    // The plate gets thicker: the sketch rises with its top, and the hole is 8 deep from there.
    Feature thicker = *document.findFeature(made.plate);
    thicker.distance = 12.0;
    document.changeFeature(made.plate, thicker);
    CHECK_THAT(document.findSketch(onTop)->plane.origin.z, WithinAbs(12.0, 1e-9));
    CHECK(document.featureError(onTop).empty());
    CHECK_THAT(made.volume(), WithinRel(60.0 * 40.0 * 12.0 - pi * 16.0 * 8.0, 1e-6));
    document.undo();
    CHECK_THAT(document.findSketch(onTop)->plane.origin.z, WithinAbs(8.0, 1e-9));

    // It cannot come before the pull that makes the face it is on.
    CHECK_THROWS_WITH(document.moveInTimeline(onTop, 0),
                      ContainsSubstring("is drawn on a face of Body, which Pull 1 makes"));

    // With the plate suppressed, the face is not there: the sketch stays, and says why.
    document.setFeatureSuppressed(made.plate, true);
    CHECK_THAT(document.featureError(onTop), ContainsSubstring("does not exist at this point"));
    CHECK_THAT(document.findSketch(onTop)->plane.origin.z, WithinAbs(8.0, 1e-9));
    document.undo();
    CHECK(document.featureError(onTop).empty());

    // A construction plane 20 above the XY plane, and a disc pulled up from a sketch on it.
    Feature raised;
    raised.kind = FeatureKind::Plane;
    raised.reference = "XY";
    raised.distance = 20.0;
    const ObjectId plane = document.addFeature(raised);
    CHECK(document.findFeature(plane)->name == "Plane 1");
    CHECK(document.featureError(plane).empty());
    REQUIRE(document.planeState(plane).has_value());
    CHECK_THAT(document.planeState(plane)->plane.origin.z, WithinAbs(20.0, 1e-9));
    CHECK(document.bodies().size() == 1);
    const ObjectId onPlane =
        document.addSketch("On the plane", document.planeState(plane)->plane, plane);
    lcad::sketch::Sketch disc;
    disc.addCircle({30.0, 20.0}, 5.0);
    document.setSketchGeometry(onPlane, disc, "Circle");
    const ObjectId lid = document.addFeature(pullOf(onPlane, 5.0));
    const ObjectId lidBody = document.findFeature(lid)->body;
    auto box = lcad::kernel::boundingBox(document.findBody(lidBody)->shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.z, WithinAbs(20.0, 1e-6));

    // Moving the plane moves the sketch and the disc.
    Feature higher = *document.findFeature(plane);
    higher.distance = 30.0;
    document.changeFeature(plane, higher);
    box = lcad::kernel::boundingBox(document.findBody(lidBody)->shape);
    CHECK_THAT(box->min.z, WithinAbs(30.0, 1e-6));
    CHECK_THAT(document.findSketch(onPlane)->plane.origin.z, WithinAbs(30.0, 1e-9));

    // A plane on a face of the body, 10 above the plate's top.
    Feature onFace;
    onFace.kind = FeatureKind::Plane;
    onFace.body = body;
    onFace.reference = top;
    onFace.distance = 10.0;
    const ObjectId above = document.addFeature(onFace);
    REQUIRE(document.planeState(above).has_value());
    CHECK_THAT(document.planeState(above)->plane.origin.z, WithinAbs(18.0, 1e-9));
    // Drawn over the face's middle.
    CHECK_THAT(document.planeState(above)->center.x, WithinAbs(30.0, 1e-6));
    CHECK_THAT(document.planeState(above)->center.y, WithinAbs(20.0, 1e-6));

    // Saved and opened again, all of it is where it was.
    const lcad::test::TempDir directory;
    const auto path = directory.file("planes.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findSketch(onTop)->attachedTo == body);
    CHECK(loaded.document->findSketch(onTop)->attachedFace == top);
    CHECK(loaded.document->findSketch(onPlane)->attachedTo == plane);
    CHECK(*loaded.document->findFeature(plane) == *document.findFeature(plane));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(body)->shape),
               WithinRel(made.volume(), 1e-9));
    box = lcad::kernel::boundingBox(loaded.document->findBody(lidBody)->shape);
    CHECK_THAT(box->min.z, WithinAbs(30.0, 1e-6));

    // Attaching to something that is not there is refused.
    CHECK_THROWS_AS(document.addSketch("Nowhere", lcad::kernel::planeXY(), ObjectId{9999}),
                    std::invalid_argument);
    CHECK_THROWS_AS(document.addSketch("No face", lcad::kernel::planeXY(), body),
                    std::invalid_argument);
}

TEST_CASE("A hole goes at the points it is given, any points", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    const double solid = 60.0 * 40.0 * 8.0;
    const std::string top = topFace(document, body);
    const lcad::kernel::NamedShape named = document.namedBody(body);
    const auto plane = lcad::kernel::planeOfFace(lcad::kernel::subShape(
        named.shape, lcad::kernel::SubShapeKind::Face, lcad::kernel::findFace(named, top)));
    const ObjectId marks = document.addSketch("Marks", *plane, body, top);
    lcad::sketch::Sketch s;
    const auto a = s.addCircle({15.0, 12.0}, 4.0);
    const auto b = s.addCircle({30.0, 20.0}, 4.0);
    const auto c = s.addCircle({45.0, 28.0}, 4.0);
    document.setSketchGeometry(marks, s, "Circles");

    Feature hole;
    hole.kind = FeatureKind::Hole;
    hole.sketch = marks;
    hole.body = body;
    hole.size = 6.0;
    hole.distance = 5.0;
    hole.tipAngle = 180.0;
    const double each = pi * 9.0 * 5.0;

    // With no points named and none of its own, a sketch of circles goes by their centers.
    const ObjectId holes = document.addFeature(hole);
    REQUIRE(document.featureError(holes).empty());
    CHECK_THAT(made.volume(), WithinRel(solid - 3.0 * each, 1e-6));

    // Two of the three, by name.
    Feature two = *document.findFeature(holes);
    two.points = {s.find(a)->center, s.find(c)->center};
    document.changeFeature(holes, two);
    REQUIRE(document.featureError(holes).empty());
    CHECK_THAT(made.volume(), WithinRel(solid - 2.0 * each, 1e-6));
    static_cast<void>(b);
}

TEST_CASE("One area of outlines that overlap can be pulled", "[document][feature]") {
    Document document;
    const ObjectId id = document.addSketch("Two", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {0.0, 0.0}, {30.0, 20.0});
    lcad::sketch::addRectangle(s, {20.0, 10.0}, {50.0, 30.0});
    document.setSketchGeometry(id, s, "Two");
    const std::vector<lcad::sketch::Region> areas = s.regions();
    REQUIRE(areas.size() == 3);

    // Nothing picked: all of it, as one solid with no lines across it.
    const ObjectId all = document.addFeature(pullOf(id, 5.0));
    REQUIRE(document.featureError(all).empty());
    const ObjectId body = document.findFeature(all)->body;
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape), WithinRel(1100.0 * 5.0, 1e-9));
    document.removeFeature(all);

    // Each area alone.
    for (const lcad::sketch::Region& area : areas) {
        Feature pull = pullOf(id, 5.0);
        pull.regions = {area.key};
        const ObjectId one = document.addFeature(pull);
        REQUIRE(document.featureError(one).empty());
        const ObjectId made = document.findFeature(one)->body;
        CHECK_THAT(lcad::kernel::volume(document.findBody(made)->shape),
                   WithinRel(area.area * 5.0, 1e-9));
        CHECK(lcad::kernel::checkGeometry(document.findBody(made)->shape).empty());
        document.removeFeature(one);
    }

    // The two without what they share: two solids that touch at a corner of the overlap.
    Feature apart = pullOf(id, 5.0);
    for (const lcad::sketch::Region& area : areas) {
        if (area.area > 200.0) {
            apart.regions.push_back(area.key);
        }
    }
    const ObjectId both = document.addFeature(apart);
    REQUIRE(document.featureError(both).empty());
    double total = 0.0;
    for (const lcad::document::Body& body2 : document.bodies()) {
        total += lcad::kernel::volume(body2.shape);
    }
    CHECK_THAT(total, WithinRel(1000.0 * 5.0, 1e-9));
}

TEST_CASE("Holes are drilled at the points of a sketch", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    const double solid = 60.0 * 40.0 * 8.0;

    // Two points on the plate's top face.
    const std::string top = topFace(document, body);
    const lcad::kernel::NamedShape named = document.namedBody(body);
    const auto plane = lcad::kernel::planeOfFace(lcad::kernel::subShape(
        named.shape, lcad::kernel::SubShapeKind::Face, lcad::kernel::findFace(named, top)));
    const ObjectId marks = document.addSketch("Marks", *plane, body, top);
    lcad::sketch::Sketch s;
    s.addPoint({10.0, 10.0});
    s.addPoint({50.0, 30.0});
    document.setSketchGeometry(marks, s, "Points");

    // 6 across and 5 deep, with a drill's point.
    Feature hole;
    hole.kind = FeatureKind::Hole;
    hole.sketch = marks;
    hole.body = body;
    hole.size = 6.0;
    hole.distance = 5.0;
    const ObjectId holes = document.addFeature(hole);
    CHECK(document.findFeature(holes)->name == "Hole 1");
    REQUIRE(document.featureError(holes).empty());
    const double cone = pi * 9.0 * (3.0 / std::tan(59.0 * pi / 180.0)) / 3.0;
    CHECK_THAT(made.volume(), WithinRel(solid - 2.0 * (pi * 9.0 * 5.0 + cone), 1e-6));

    // Through all.
    hole = *document.findFeature(holes);
    hole.throughAll = true;
    document.changeFeature(holes, hole);
    CHECK_THAT(made.volume(), WithinRel(solid - 2.0 * pi * 9.0 * 8.0, 1e-6));

    // Counterbored, 10 across for the first 3.
    hole.holeKind = HoleKind::Counterbore;
    hole.headDiameter = 10.0;
    hole.headDepth = 3.0;
    document.changeFeature(holes, hole);
    CHECK_THAT(made.volume(), WithinRel(solid - 2.0 * (pi * 25.0 * 3.0 + pi * 9.0 * 5.0), 1e-6));
    // A counterbore narrower than the hole is no counterbore.
    hole.headDiameter = 4.0;
    document.changeFeature(holes, hole);
    CHECK_THAT(document.featureError(holes), ContainsSubstring("wider than the hole"));
    document.undo();

    // A thicker plate: the sketch rises with the top, and the holes still go through.
    Feature thicker = *document.findFeature(made.plate);
    thicker.distance = 12.0;
    document.changeFeature(made.plate, thicker);
    CHECK(document.featureError(holes).empty());
    CHECK_THAT(made.volume(),
               WithinRel(60.0 * 40.0 * 12.0 - 2.0 * (pi * 25.0 * 3.0 + pi * 9.0 * 9.0), 1e-6));
    document.undo();

    // A third point makes a third hole; with no points there is nothing to drill.
    lcad::sketch::Sketch three = document.findSketch(marks)->geometry;
    three.addPoint({30.0, 20.0});
    document.setSketchGeometry(marks, three, "Point");
    CHECK_THAT(made.volume(), WithinRel(solid - 3.0 * (pi * 25.0 * 3.0 + pi * 9.0 * 5.0), 1e-6));
    document.setSketchGeometry(marks, lcad::sketch::Sketch(), "Clear");
    CHECK_THAT(document.featureError(holes), ContainsSubstring("has no points to drill at"));
    CHECK_THAT(made.volume(), WithinRel(solid, 1e-9));
    document.undo();
    document.undo();

    // From a sketch under the plate, the holes go the wrong way until flipped.
    const ObjectId under = document.addSketch("Under", lcad::kernel::planeXY());
    lcad::sketch::Sketch below;
    below.addPoint({30.0, 20.0});
    document.setSketchGeometry(under, below, "Point");
    Feature upward;
    upward.kind = FeatureKind::Hole;
    upward.sketch = under;
    upward.body = body;
    upward.size = 4.0;
    upward.throughAll = true;
    const ObjectId fromBelow = document.addFeature(upward);
    CHECK_THAT(document.featureError(fromBelow), ContainsSubstring("Flip them"));
    upward = *document.findFeature(fromBelow);
    upward.flipped = true;
    document.changeFeature(fromBelow, upward);
    CHECK(document.featureError(fromBelow).empty());

    // Saved and opened again, the holes are the same.
    const double volume = made.volume();
    const lcad::test::TempDir directory;
    const auto path = directory.file("holes.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(*loaded.document->findFeature(holes) == *document.findFeature(holes));
    CHECK(*loaded.document->findFeature(fromBelow) == *document.findFeature(fromBelow));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(body)->shape),
               WithinRel(volume, 1e-9));
}

TEST_CASE("A pull can taper, or go up to a face and follow it", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;

    // The plate, its sides leaning in 5 degrees: a prismatoid, whose middle section is the
    // outline shrunk by half as much.
    Feature tapered = pullOf(made.outline, 8.0);
    tapered.taper = 5.0;
    made.plate = document.addFeature(tapered);
    REQUIRE(document.featureError(made.plate).empty());
    const double s = 8.0 * std::tan(5.0 * pi / 180.0);
    const auto area = [](double shrink) { return (60.0 - 2.0 * shrink) * (40.0 - 2.0 * shrink); };
    CHECK_THAT(made.volume(),
               WithinRel(8.0 / 6.0 * (area(0.0) + 4.0 * area(s / 2.0) + area(s)), 1e-6));
    // Both ways at once, with a taper, is refused.
    tapered = *document.findFeature(made.plate);
    tapered.symmetric = true;
    document.changeFeature(made.plate, tapered);
    CHECK_THAT(document.featureError(made.plate), ContainsSubstring("needs a pull to one side"));
    document.undo();
    tapered = *document.findFeature(made.plate);
    tapered.taper = 0.0;
    document.changeFeature(made.plate, tapered);
    CHECK_THAT(made.volume(), WithinRel(60.0 * 40.0 * 8.0, 1e-9));
    const ObjectId body = document.findFeature(made.plate)->body;

    // A post beside the plate, pulled up to the plate's top.
    const ObjectId post = document.addSketch("Post", lcad::kernel::planeXY());
    lcad::sketch::Sketch round;
    round.addCircle({100.0, 0.0}, 5.0);
    document.setSketchGeometry(post, round, "Circle");
    Feature upTo = pullOf(post, 1.0);
    upTo.extentBody = body;
    upTo.extentFace = topFace(document, body);
    const ObjectId rise = document.addFeature(upTo);
    REQUIRE(document.featureError(rise).empty());
    const ObjectId postBody = document.findFeature(rise)->body;
    CHECK_THAT(lcad::kernel::volume(document.findBody(postBody)->shape),
               WithinRel(pi * 25.0 * 8.0, 1e-6));

    // The plate gets thicker; the post follows its top.
    Feature thicker = *document.findFeature(made.plate);
    thicker.distance = 12.0;
    document.changeFeature(made.plate, thicker);
    CHECK_THAT(lcad::kernel::volume(document.findBody(postBody)->shape),
               WithinRel(pi * 25.0 * 12.0, 1e-6));
    // It cannot come before the pull that makes that face. (Its own sketch can.)
    document.moveInTimeline(post, 0);
    CHECK_THROWS_WITH(document.moveInTimeline(rise, 2),
                      ContainsSubstring("goes up to a face of Body, which Pull 1 makes"));
    document.undo();
    // With the plate suppressed, there is no face to go up to.
    document.setFeatureSuppressed(made.plate, true);
    CHECK_THAT(document.featureError(rise), ContainsSubstring("does not exist at this point"));
    document.undo();
    CHECK(document.featureError(rise).empty());

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto path = directory.file("taper.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(*loaded.document->findFeature(rise) == *document.findFeature(rise));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(postBody)->shape),
               WithinRel(pi * 25.0 * 12.0, 1e-6));
}

TEST_CASE("A pull wraps outlines onto a round face, raised or sunk", "[document][feature]") {
    Document document;
    // A rod of radius 20, 60 up the Z axis.
    const ObjectId rodSketch = document.addSketch("Rod", lcad::kernel::planeXY());
    lcad::sketch::Sketch rod;
    rod.addCircle({0.0, 0.0}, 20.0);
    document.setSketchGeometry(rodSketch, rod, "Circle");
    const ObjectId rodPull = document.addFeature(pullOf(rodSketch, 60.0));
    const ObjectId rodBody = document.findFeature(rodPull)->body;
    std::string side;
    std::string top;
    for (const std::string& face : document.namedBody(rodBody).faceNames) {
        if (face.find("/side/") != std::string::npos) {
            side = face;
        } else if (face.find("/end/") != std::string::npos) {
            top = face;
        }
    }
    REQUIRE_FALSE(side.empty());
    REQUIRE_FALSE(top.empty());
    const double rodVolume = pi * 400.0 * 60.0;

    // A label 10 across and 8 up on a plane touching the rod, wrapped round it: half a radian.
    const ObjectId labelSketch = document.addSketch(
        "Label", lcad::kernel::makePlane({0.0, -20.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch label;
    lcad::sketch::addRectangle(label, {-5.0, 20.0}, {5.0, 28.0});
    document.setSketchGeometry(labelSketch, label, "Rectangle");
    Feature wrapped = pullOf(labelSketch, 1.5, Operation::Join, rodBody);
    wrapped.extentBody = rodBody;
    wrapped.extentFace = side;
    wrapped.wrap = true;
    const ObjectId emboss = document.addFeature(wrapped);
    REQUIRE(document.featureError(emboss).empty());
    const auto bodyVolume = [&] { return lcad::kernel::volume(document.findBody(rodBody)->shape); };
    CHECK_THAT(bodyVolume(), WithinRel(rodVolume + 0.5 * (21.5 * 21.5 - 400.0) / 2.0 * 8.0, 1e-6));

    // Sunk 1 into the rod and cut out of it.
    Feature sunk = *document.findFeature(emboss);
    sunk.distance = -1.0;
    sunk.operation = Operation::Cut;
    document.changeFeature(emboss, sunk);
    REQUIRE(document.featureError(emboss).empty());
    CHECK_THAT(bodyVolume(), WithinRel(rodVolume - 0.5 * (400.0 - 361.0) / 2.0 * 8.0, 1e-6));

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto path = directory.file("wrap.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(emboss)->wrap);
    CHECK(*loaded.document->findFeature(emboss) == *document.findFeature(emboss));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(rodBody)->shape),
               WithinRel(bodyVolume(), 1e-9));

    // Not onto a flat face.
    Feature flat = *document.findFeature(emboss);
    flat.extentFace = top;
    document.changeFeature(emboss, flat);
    CHECK_THAT(document.featureError(emboss), ContainsSubstring("round face"));
}

TEST_CASE("A flat pattern lays a bent sheet out flat, and follows it", "[document][feature]") {
    Document document;
    // An L of sheet 2 thick, seen from the front: 40 along the bottom, a bend of inside radius 3,
    // and 25 more up the side to 30 high; pulled 20 back.
    const ObjectId profile = document.addSketch("Profile", lcad::kernel::planeXZ());
    lcad::sketch::Sketch l;
    l.addLine({0.0, 0.0}, {40.0, 0.0});
    l.addArc({40.0, 5.0}, {40.0, 0.0}, {45.0, 5.0});
    l.addLine({45.0, 5.0}, {45.0, 30.0});
    l.addLine({45.0, 30.0}, {43.0, 30.0});
    l.addLine({43.0, 30.0}, {43.0, 5.0});
    l.addArc({40.0, 5.0}, {40.0, 2.0}, {43.0, 5.0});
    l.addLine({40.0, 2.0}, {0.0, 2.0});
    l.addLine({0.0, 2.0}, {0.0, 0.0});
    document.setSketchGeometry(profile, l, "Profile");
    const ObjectId bent = document.addFeature(pullOf(profile, 20.0));
    REQUIRE(document.featureError(bent).empty());
    const ObjectId sheet = document.findFeature(bent)->body;
    // The underside, and the bend's outside.
    std::string under;
    std::string round;
    const lcad::kernel::NamedShape named = document.namedBody(sheet);
    for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
        const auto plane = lcad::kernel::planeOfFace(
            lcad::kernel::subShape(named.shape, lcad::kernel::SubShapeKind::Face, int(i)));
        if (plane && plane->normal.z < -0.999) {
            under = named.faceNames[i];
        } else if (!plane) {
            round = named.faceNames[i];
        }
    }
    REQUIRE_FALSE(under.empty());
    REQUIRE_FALSE(round.empty());

    Feature flat;
    flat.kind = FeatureKind::FlatPattern;
    flat.tools = {sheet};
    flat.faces = {under};
    flat.size = 0.44;
    const ObjectId pattern = document.addFeature(flat);
    REQUIRE(document.featureError(pattern).empty());
    const ObjectId laid = document.findFeature(pattern)->body;
    REQUIRE(laid != sheet);
    CHECK(document.findBody(laid)->name == "Flat Pattern");
    // The sheet is still there, bent, beside it.
    CHECK_THAT(lcad::kernel::volume(document.findBody(sheet)->shape),
               WithinRel((40.0 * 2.0 + 25.0 * 2.0 + pi / 4.0 * (25.0 - 9.0)) * 20.0, 1e-6));
    const auto length = [](double k) { return 40.0 + 25.0 + pi / 2.0 * (3.0 + k * 2.0); };
    const auto laidVolume = [&] { return lcad::kernel::volume(document.findBody(laid)->shape); };
    CHECK_THAT(laidVolume(), WithinRel(length(0.44) * 20.0 * 2.0, 1e-6));
    const auto box = lcad::kernel::boundingBox(document.findBody(laid)->shape);
    REQUIRE(box);
    CHECK_THAT(box->max.x, WithinAbs(length(0.44), 1e-4));
    CHECK_THAT(box->max.z, WithinAbs(2.0, 1e-6));

    // Another K factor; a wider sheet.
    Feature tighter = *document.findFeature(pattern);
    tighter.size = 0.0;
    document.changeFeature(pattern, tighter);
    CHECK_THAT(laidVolume(), WithinRel(length(0.0) * 40.0, 1e-6));
    Feature wider = *document.findFeature(bent);
    wider.distance = 30.0;
    document.changeFeature(bent, wider);
    REQUIRE(document.featureError(pattern).empty());
    CHECK_THAT(laidVolume(), WithinRel(length(0.0) * 60.0, 1e-6));

    // With bend lines: the face laid flat in two, either side of the bend's middle.
    const auto faceCount = [&] {
        return lcad::kernel::countTopology(document.findBody(laid)->shape).faces;
    };
    const int plain = faceCount();
    Feature lined = *document.findFeature(pattern);
    lined.bendLines = true;
    document.changeFeature(pattern, lined);
    REQUIRE(document.featureError(pattern).empty());
    CHECK(faceCount() == plain + 1);
    CHECK_THAT(laidVolume(), WithinRel(length(0.0) * 60.0, 1e-6));

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto path = directory.file("flat.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(pattern)->bendLines);
    CHECK(*loaded.document->findFeature(pattern) == *document.findFeature(pattern));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(laid)->shape),
               WithinRel(laidVolume(), 1e-9));

    // Not from the bend, and not with a K factor past 1.
    Feature fromBend = *document.findFeature(pattern);
    fromBend.faces = {round};
    document.changeFeature(pattern, fromBend);
    CHECK_THAT(document.featureError(pattern), ContainsSubstring("flat"));
    Feature tooFar = *document.findFeature(pattern);
    tooFar.faces = {under};
    tooFar.size = 1.5;
    document.changeFeature(pattern, tooFar);
    CHECK_THAT(document.featureError(pattern), ContainsSubstring("K factor"));
}

TEST_CASE("Edge flanges bend a sheet's edges up, and follow its sketch", "[document][feature]") {
    // A plate 60 by 40, 2 thick, from a dimensioned sketch.
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    made.plate = made.document.addFeature(pullOf(made.outline, 2.0));
    Document& document = made.document;
    const ObjectId plate = document.findFeature(made.plate)->body;
    // Its edge along the top of the right end.
    const auto edgeAt = [&](double x) {
        const lcad::kernel::NamedShape named = document.namedBody(plate);
        const std::vector<std::string> names = lcad::kernel::edgeNames(named);
        for (int i = 0;
             i < lcad::kernel::subShapeCount(named.shape, lcad::kernel::SubShapeKind::Edge); ++i) {
            const auto box = lcad::kernel::boundingBox(
                lcad::kernel::subShape(named.shape, lcad::kernel::SubShapeKind::Edge, i));
            if (box && std::abs(box->min.x - x) < 1e-6 && std::abs(box->max.x - x) < 1e-6 &&
                std::abs(box->min.z - 2.0) < 1e-6 && box->max.y - box->min.y > 1.0) {
                return names[static_cast<std::size_t>(i)];
            }
        }
        return std::string();
    };
    const std::string right = edgeAt(60.0);
    REQUIRE_FALSE(right.empty());

    Feature flange;
    flange.kind = FeatureKind::EdgeFlange;
    flange.body = plate;
    flange.edges = {right};
    flange.distance = 20.0;
    flange.angle = 90.0;
    flange.size = 3.0;
    const ObjectId flanged = document.addFeature(flange);
    REQUIRE(document.featureError(flanged).empty());
    const double bend = pi / 4.0 * (25.0 - 9.0) * 40.0;
    const auto plateVolume = [&] { return lcad::kernel::volume(document.findBody(plate)->shape); };
    CHECK_THAT(plateVolume(), WithinRel(60.0 * 40.0 * 2.0 + bend + 20.0 * 40.0 * 2.0, 1e-6));
    CHECK_THAT(lcad::kernel::boundingBox(document.findBody(plate)->shape)->max.z,
               WithinAbs(25.0, 1e-6));

    // Wider, and the flange goes with the end of the plate.
    made.setWidth(80.0);
    REQUIRE(document.featureError(flanged).empty());
    CHECK_THAT(plateVolume(), WithinRel(80.0 * 40.0 * 2.0 + bend + 20.0 * 40.0 * 2.0, 1e-6));
    CHECK_THAT(lcad::kernel::boundingBox(document.findBody(plate)->shape)->max.x,
               WithinAbs(85.0, 1e-6));

    // Laid out flat again from the underside.
    std::string under;
    const lcad::kernel::NamedShape named = document.namedBody(plate);
    for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
        const auto plane = lcad::kernel::planeOfFace(
            lcad::kernel::subShape(named.shape, lcad::kernel::SubShapeKind::Face, int(i)));
        if (plane && plane->normal.z < -0.999) {
            under = named.faceNames[i];
        }
    }
    REQUIRE_FALSE(under.empty());
    Feature flat;
    flat.kind = FeatureKind::FlatPattern;
    flat.tools = {plate};
    flat.faces = {under};
    flat.size = 0.5;
    const ObjectId pattern = document.addFeature(flat);
    REQUIRE(document.featureError(pattern).empty());
    CHECK_THAT(
        lcad::kernel::boundingBox(document.findBody(document.findFeature(pattern)->body)->shape)
            ->max.x,
        WithinAbs(80.0 + 20.0 + pi / 2.0 * (3.0 + 0.5 * 2.0), 1e-4));

    // Down the other way, saved and opened again.
    Feature down = *document.findFeature(flanged);
    down.flipped = true;
    document.changeFeature(flanged, down);
    REQUIRE(document.featureError(flanged).empty());
    CHECK_THAT(lcad::kernel::boundingBox(document.findBody(plate)->shape)->min.z,
               WithinAbs(-23.0, 1e-6));
    const lcad::test::TempDir directory;
    const auto path = directory.file("flange.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(flanged)->flipped);
    CHECK(*loaded.document->findFeature(flanged) == *document.findFeature(flanged));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(plate)->shape),
               WithinRel(plateVolume(), 1e-9));

    // Folded right back: a hem; but not flat onto the sheet, nor past it.
    Feature hem = *document.findFeature(flanged);
    hem.angle = 180.0;
    hem.size = 1.0;
    hem.flipped = false;
    document.changeFeature(flanged, hem);
    REQUIRE(document.featureError(flanged).empty());
    CHECK_THAT(lcad::kernel::boundingBox(document.findBody(plate)->shape)->max.z,
               WithinAbs(6.0, 1e-6));
    Feature flush = hem;
    flush.size = 0.0;
    document.changeFeature(flanged, flush);
    CHECK_THAT(document.featureError(flanged), ContainsSubstring("bend radius"));
    Feature folded = hem;
    folded.angle = 190.0;
    document.changeFeature(flanged, folded);
    CHECK_THAT(document.featureError(flanged), ContainsSubstring("angle"));
}

TEST_CASE("An open profile pulled and thickened is a sheet that lays out flat",
          "[document][feature]") {
    Document document;
    // A bracket's profile, open, with its bend drawn as an arc of radius 3: 40 along, up 27.
    const ObjectId profile = document.addSketch("Profile", lcad::kernel::planeXZ());
    lcad::sketch::Sketch line;
    line.addLine({0.0, 0.0}, {40.0, 0.0});
    line.addArc({40.0, 3.0}, {40.0, 0.0}, {43.0, 3.0});
    line.addLine({43.0, 3.0}, {43.0, 30.0});
    document.setSketchGeometry(profile, line, "Profile");
    Feature surface;
    surface.kind = FeatureKind::SurfacePull;
    surface.sketch = profile;
    surface.distance = 20.0;
    const ObjectId sheet = document.findFeature(document.addFeature(surface))->body;
    Feature thick;
    thick.kind = FeatureKind::Thicken;
    thick.body = sheet;
    thick.size = 2.0;
    REQUIRE(document.featureError(document.addFeature(thick)).empty());

    std::string under;
    const lcad::kernel::NamedShape named = document.namedBody(sheet);
    for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
        const auto plane = lcad::kernel::planeOfFace(
            lcad::kernel::subShape(named.shape, lcad::kernel::SubShapeKind::Face, int(i)));
        if (plane && plane->normal.z < -0.999) {
            under = named.faceNames[i];
        }
    }
    REQUIRE_FALSE(under.empty());
    const int face = lcad::kernel::findFace(named, under);
    const lcad::kernel::SheetFacts facts = lcad::kernel::sheetFacts(named, face);
    CHECK_THAT(facts.thickness, WithinAbs(2.0, 1e-6));
    CHECK(facts.bends == 1);
    // Thickened to one side or the other, the bend is 3 or 1 inside.
    CHECK((std::abs(facts.innerRadius - 3.0) < 1e-6 || std::abs(facts.innerRadius - 1.0) < 1e-6));

    Feature flat;
    flat.kind = FeatureKind::FlatPattern;
    flat.tools = {sheet};
    flat.faces = {under};
    flat.size = 0.44;
    const ObjectId pattern = document.addFeature(flat);
    REQUIRE(document.featureError(pattern).empty());
    const double length = 40.0 + 27.0 + pi / 2.0 * (facts.innerRadius + 0.44 * 2.0);
    CHECK_THAT(lcad::kernel::volume(document.findBody(document.findFeature(pattern)->body)->shape),
               WithinRel(length * 20.0 * 2.0, 1e-6));
}

TEST_CASE("Parameters drive sketch dimensions and feature values", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    std::vector<Change::Kind> heard;
    document.addListener([&heard](const Change& change) { heard.push_back(change.kind); });

    const ObjectId width = document.addParameter("width", "60 mm", "across the plate");
    const ObjectId height = document.addParameter("height", "4 cm");
    const ObjectId thick = document.addParameter("thick", "width / 10");
    CHECK(document.undoLabel() == "Add Parameter");
    CHECK(document.parameterValue(width) == 60.0);
    CHECK(document.parameterValue(height) == 40.0);
    CHECK(document.parameterValue(thick) == 6.0);
    CHECK(std::find(heard.begin(), heard.end(), Change::Kind::ParametersChanged) != heard.end());
    CHECK(document.evaluate("thick * 2 + 1") == 13.0);
    CHECK_THROWS_AS(document.evaluate("depth"), std::invalid_argument);
    CHECK(document.uniqueParameterName("width") == "width1");

    // Names that cannot be, or are taken, are refused.
    CHECK_THROWS_AS(document.addParameter("2wide", "1"), std::invalid_argument);
    CHECK_THROWS_AS(document.addParameter("sqrt", "1"), std::invalid_argument);
    CHECK_THROWS_AS(document.addParameter("width", "1"), std::invalid_argument);

    // The sketch's width and height follow the parameters, and the pull its thickness.
    document.setDimensionExpression(made.outline, made.width, "width");
    document.setDimensionExpression(made.outline, made.height, "height");
    CHECK(document.findSketch(made.outline)->expressions.at(made.width) == "width");
    Feature plate = pullOf(made.outline, 1.0);
    plate.expressions["distance"] = "thick";
    made.plate = document.addFeature(plate);
    REQUIRE(document.featureError(made.plate).empty());
    CHECK_THAT(made.volume(), WithinRel(60.0 * 40.0 * 6.0, 1e-9));
    // The value it holds is what the expression last came to.
    CHECK(document.findFeature(made.plate)->distance == 1.0);

    // One change to the width moves the sketch, and the thickness with it.
    Parameter wider = *document.findParameter(width);
    wider.expression = "85 mm";
    document.changeParameter(width, wider);
    CHECK(document.undoLabel() == "Change Parameter");
    CHECK(document.parameterValue(thick) == 8.5);
    CHECK_THAT(made.volume(), WithinRel(85.0 * 40.0 * 8.5, 1e-9));
    CHECK_THAT(document.findSketch(made.outline)->geometry.findConstraint(made.width)->value,
               WithinRel(85.0, 1e-12));
    document.undo();
    CHECK_THAT(made.volume(), WithinRel(60.0 * 40.0 * 6.0, 1e-9));
    document.redo();
    CHECK_THAT(made.volume(), WithinRel(85.0 * 40.0 * 8.5, 1e-9));

    // A new name goes everywhere the old one was used, in one step.
    Parameter renamed = *document.findParameter(width);
    renamed.name = "span";
    document.changeParameter(width, renamed);
    CHECK(document.findParameter("width") == nullptr);
    CHECK(document.findParameter(thick)->expression == "span / 10");
    CHECK(document.findSketch(made.outline)->expressions.at(made.width) == "span");
    CHECK_THAT(made.volume(), WithinRel(85.0 * 40.0 * 8.5, 1e-9));
    document.undo();
    CHECK(document.findParameter(thick)->expression == "width / 10");
    CHECK(document.findSketch(made.outline)->expressions.at(made.width) == "width");

    // A parameter worked out from itself, through another, cannot be worked out, and says why.
    const ObjectId a = document.addParameter("a", "b + 1");
    const ObjectId b = document.addParameter("b", "a * 2");
    CHECK_FALSE(document.parameterValue(a).has_value());
    CHECK_THAT(document.parameterError(a) + document.parameterError(b),
               ContainsSubstring("which is worked out from it"));
    document.undo();
    document.undo();

    // A feature that uses a parameter that goes fails, and says which.
    document.removeParameter(thick);
    CHECK_THAT(document.featureError(made.plate),
               ContainsSubstring("There is no parameter called thick"));
    document.undo();
    CHECK(document.featureError(made.plate).empty());

    // Saved and opened again, the parameters and expressions are there and work.
    const lcad::test::TempDir directory;
    const auto path = directory.file("parameters.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->parameters() == document.parameters());
    CHECK(loaded.document->findSketch(made.outline)->expressions ==
          document.findSketch(made.outline)->expressions);
    CHECK(loaded.document->findFeature(made.plate)->expressions ==
          document.findFeature(made.plate)->expressions);
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(made.body().id)->shape),
               WithinRel(85.0 * 40.0 * 8.5, 1e-9));

    // A parameter that cannot be worked out is reported on opening.
    Parameter broken = *document.findParameter(height);
    broken.expression = "nothing + 1";
    document.changeParameter(height, broken);
    saveDocument(document, path);
    const LoadedDocument warned = loadDocument(path);
    REQUIRE(!warned.warnings.empty());
    CHECK_THAT(warned.warnings.front(), ContainsSubstring("parameter height cannot be worked out"));
}

TEST_CASE("Ellipses and splines are pulled into solids, and saved", "[document][feature]") {
    Document document;
    const ObjectId sketch = document.addSketch("Curves", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    // An ellipse 30 by 12 around (100, 0).
    s.addEllipse({100.0, 0.0}, {130.0, 0.0}, 12.0);
    // A cubic spline closed by a line: 420 square millimeters, worked out by hand.
    const lcad::sketch::EntityId curve =
        s.addSpline({{0.0, 0.0}, {10.0, 20.0}, {30.0, 20.0}, {40.0, 0.0}});
    const lcad::sketch::EntityId base = s.addLine({40.0, 0.0}, {0.0, 0.0});
    s.addConstraint(ConstraintKind::Coincident, s.find(curve)->end, s.find(base)->start);
    s.addConstraint(ConstraintKind::Coincident, s.find(base)->end, s.find(curve)->start);
    REQUIRE(s.solve().status == lcad::sketch::SolveStatus::Solved);
    document.setSketchGeometry(sketch, s, "Curves");
    REQUIRE(document.findSketch(sketch)->geometry.regions().size() == 2);

    const ObjectId pulled = document.addFeature(pullOf(sketch, 5.0));
    REQUIRE(document.featureError(pulled).empty());
    // The two are far apart, so they are two bodies.
    const auto volumes = [](const Document& model) {
        std::vector<double> found;
        for (const Body& body : model.bodies()) {
            found.push_back(lcad::kernel::volume(body.shape));
        }
        std::sort(found.begin(), found.end());
        return found;
    };
    REQUIRE(volumes(document).size() == 2);
    CHECK_THAT(volumes(document)[0], WithinRel(420.0 * 5.0, 1e-9));
    CHECK_THAT(volumes(document)[1], WithinRel(pi * 30.0 * 12.0 * 5.0, 1e-9));

    const lcad::test::TempDir directory;
    const auto path = directory.file("curves.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    const auto& reread = loaded.document->findSketch(sketch)->geometry;
    CHECK(reread.find(curve)->kind == lcad::sketch::EntityKind::Spline);
    CHECK(reread.find(curve)->points == s.find(curve)->points);
    REQUIRE(volumes(*loaded.document).size() == 2);
    CHECK_THAT(volumes(*loaded.document)[0], WithinRel(420.0 * 5.0, 1e-9));
    CHECK_THAT(volumes(*loaded.document)[1], WithinRel(pi * 30.0 * 12.0 * 5.0, 1e-9));
}

TEST_CASE("A tangent plane touches a round face, turned about its axis", "[document][feature]") {
    Document document;
    // A rod of radius 5 standing at (50, 0).
    const ObjectId rodSketch = document.addSketch("Rod", lcad::kernel::planeXY());
    lcad::sketch::Sketch rod;
    rod.addCircle({50.0, 0.0}, 5.0);
    document.setSketchGeometry(rodSketch, rod, "Circle");
    const ObjectId rodPull = document.addFeature(pullOf(rodSketch, 20.0));
    const ObjectId rodBody = document.findFeature(rodPull)->body;
    std::string side;
    for (const std::string& face : document.namedBody(rodBody).faceNames) {
        if (face.find("/side/") != std::string::npos) {
            side = face;
        }
    }
    REQUIRE_FALSE(side.empty());
    Feature touching;
    touching.kind = FeatureKind::Plane;
    touching.planeKind = PlaneKind::Tangent;
    touching.body = rodBody;
    touching.reference = side;
    touching.angle = 0.0;
    const ObjectId plane = document.addFeature(touching);
    REQUIRE(document.featureError(plane).empty());
    const auto touchesAt = [&](double angle) {
        Feature turned = *document.findFeature(plane);
        turned.angle = angle;
        document.changeFeature(plane, turned);
        REQUIRE(document.featureError(plane).empty());
        const lcad::kernel::Plane at = document.planeState(plane)->plane;
        // Its normal points out from the axis, and it is 5 from the axis that way.
        const double out = (at.origin.x - 50.0) * at.normal.x + at.origin.y * at.normal.y;
        CHECK_THAT(out, WithinAbs(5.0, 1e-9));
        CHECK_THAT(at.normal.z, WithinAbs(0.0, 1e-12));
        return at.normal;
    };
    const auto first = touchesAt(0.0);
    const auto quarter = touchesAt(90.0);
    CHECK_THAT(first.x * quarter.x + first.y * quarter.y, WithinAbs(0.0, 1e-9));
    // Not on a flat plane.
    Feature flat = *document.findFeature(plane);
    flat.reference = "XY";
    document.changeFeature(plane, flat);
    CHECK_THAT(document.featureError(plane), ContainsSubstring("round face"));
}

TEST_CASE("A construction axis where two planes meet", "[document][feature]") {
    const lcad::test::TempDir folder;
    Document document;
    // A plane 10 above XY, and the axis where it meets XZ: along X, at Z = 10.
    Feature raised;
    raised.kind = FeatureKind::Plane;
    raised.reference = "XY";
    raised.distance = 10.0;
    const ObjectId plane = document.addFeature(raised);
    Feature meet;
    meet.kind = FeatureKind::Axis;
    meet.axisKind = AxisKind::TwoPlanes;
    meet.reference = "plane:" + std::to_string(plane.value);
    meet.reference2 = "XZ";
    const ObjectId axis = document.addFeature(meet);
    REQUIRE(document.featureError(axis).empty());
    const auto state = document.axisState(axis);
    REQUIRE(state.has_value());
    CHECK_THAT(std::abs(state->axis.direction.x), WithinAbs(1.0, 1e-12));
    CHECK_THAT(state->axis.origin.z, WithinAbs(10.0, 1e-9));
    CHECK_THAT(state->axis.origin.y, WithinAbs(0.0, 1e-9));
    // The plane moves: the axis goes with it.
    raised.id = plane;
    raised.name = document.findFeature(plane)->name;
    raised.distance = 25.0;
    document.changeFeature(plane, raised);
    CHECK_THAT(document.axisState(axis)->axis.origin.z, WithinAbs(25.0, 1e-9));
    // It comes back from a file as it was.
    const auto file = folder.file("axis.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(*loaded.document->findFeature(axis) == *document.findFeature(axis));
    // Parallel planes do not meet.
    meet = *document.findFeature(axis);
    meet.reference2 = "XY";
    document.changeFeature(axis, meet);
    CHECK_THAT(document.featureError(axis), ContainsSubstring("parallel"));
}

TEST_CASE("A plane along a path, and a sweep drawn on it", "[document][feature]") {
    Document document;
    // A path 40 along Y.
    const ObjectId path = document.addSketch("Path", lcad::kernel::planeXY());
    lcad::sketch::Sketch line;
    line.addLine({0.0, 0.0}, {0.0, 40.0});
    document.setSketchGeometry(path, line, "Line");
    Feature along;
    along.kind = FeatureKind::Plane;
    along.planeKind = PlaneKind::AlongPath;
    along.pathSketch = path;
    along.pathPosition = 0.25;
    const ObjectId plane = document.addFeature(along);
    REQUIRE(document.featureError(plane).empty());
    // A quarter of the way along, square to it.
    lcad::kernel::Plane placed = document.planeState(plane)->plane;
    CHECK_THAT(placed.origin.y, WithinAbs(10.0, 1e-9));
    CHECK_THAT(placed.normal.y, WithinAbs(1.0, 1e-9));
    // Upright: its x direction lies in the path's plane, square to it.
    CHECK_THAT(placed.xDirection.z, WithinAbs(0.0, 1e-9));

    // From the other end.
    along.flipped = true;
    document.changeFeature(plane, along);
    placed = document.planeState(plane)->plane;
    CHECK_THAT(placed.origin.y, WithinAbs(30.0, 1e-9));
    CHECK_THAT(placed.normal.y, WithinAbs(-1.0, 1e-9));
    along.flipped = false;
    along.pathPosition = 0.0;
    document.changeFeature(plane, along);
    REQUIRE(document.featureError(plane).empty());

    // A circle drawn on it, at the start of the path, swept along it: a rod.
    const ObjectId round = document.addSketch("Round", document.planeState(plane)->plane, plane);
    lcad::sketch::Sketch circle;
    circle.addCircle({0.0, 0.0}, 2.0);
    document.setSketchGeometry(round, circle, "Circle");
    Feature sweep;
    sweep.kind = FeatureKind::Sweep;
    sweep.sketch = round;
    sweep.pathSketch = path;
    const ObjectId rod = document.addFeature(sweep);
    REQUIRE(document.featureError(rod).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(document.findFeature(rod)->body)->shape),
               WithinRel(pi * 4.0 * 40.0, 1e-6));

    const lcad::test::TempDir directory;
    const auto file = directory.file("plane-along.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    const Feature* again = loaded.document->findFeature(plane);
    CHECK(again->planeKind == PlaneKind::AlongPath);
    CHECK(again->pathSketch == path);
    CHECK(again->pathPosition == 0.0);
    CHECK(loaded.document->featureError(rod).empty());

    // Past the end is nowhere.
    along.pathPosition = 1.5;
    document.changeFeature(plane, along);
    CHECK_THAT(document.featureError(plane), ContainsSubstring("from 0 to 1"));
}

TEST_CASE("Construction planes and axes go through corners of a body", "[document][feature]") {
    const lcad::test::TempDir folder;
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    // The name of the corner at a point.
    const auto cornerAt = [&document, body](double x, double y, double z) {
        const lcad::kernel::NamedShape named = document.namedBody(body);
        const std::vector<std::string> names = lcad::kernel::vertexNames(named);
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto p = lcad::kernel::pointOfVertex(lcad::kernel::subShape(
                named.shape, lcad::kernel::SubShapeKind::Vertex, static_cast<int>(i)));
            if (p.has_value() &&
                std::abs(p->x - x) + std::abs(p->y - y) + std::abs(p->z - z) < 1e-6) {
                return names[i];
            }
        }
        return std::string();
    };

    // Across the plate from the top of one long edge to the bottom of the other.
    Feature slant;
    slant.kind = FeatureKind::Plane;
    slant.planeKind = PlaneKind::ThreePoints;
    slant.body = body;
    slant.reference = cornerAt(0.0, 0.0, 8.0);
    slant.reference2 = cornerAt(60.0, 0.0, 8.0);
    slant.reference3 = cornerAt(0.0, 40.0, 0.0);
    REQUIRE_FALSE(slant.reference3.empty());
    const ObjectId plane = document.addFeature(slant);
    REQUIRE(document.featureError(plane).empty());
    auto state = document.planeState(plane);
    REQUIRE(state.has_value());
    // Square to (0, 8, 40), through (0, 0, 8).
    const double n = std::sqrt(64.0 + 1600.0);
    CHECK_THAT(std::abs(state->plane.normal.y), WithinAbs(8.0 / n, 1e-9));
    CHECK_THAT(std::abs(state->plane.normal.z), WithinAbs(40.0 / n, 1e-9));
    CHECK_THAT(state->plane.normal.x, WithinAbs(0.0, 1e-9));
    const auto& o = state->plane.origin;
    const auto& nn = state->plane.normal;
    CHECK_THAT(nn.x * (0.0 - o.x) + nn.y * (40.0 - o.y) + nn.z * (0.0 - o.z), WithinAbs(0.0, 1e-9));

    // From one corner to the far one, through the plate.
    Feature diagonal;
    diagonal.kind = FeatureKind::Axis;
    diagonal.axisKind = AxisKind::TwoPoints;
    diagonal.body = body;
    diagonal.reference = cornerAt(0.0, 0.0, 0.0);
    diagonal.reference2 = cornerAt(60.0, 40.0, 8.0);
    const ObjectId axis = document.addFeature(diagonal);
    REQUIRE(document.featureError(axis).empty());
    const double length = std::sqrt(3600.0 + 1600.0 + 64.0);
    CHECK_THAT(document.axisState(axis)->axis.direction.x, WithinAbs(60.0 / length, 1e-9));
    CHECK_THAT(document.axisState(axis)->axis.direction.z, WithinAbs(8.0 / length, 1e-9));

    // A wider plate: the corners move, and the axis with them.
    lcad::sketch::Sketch wider = document.findSketch(made.outline)->geometry;
    REQUIRE(lcad::sketch::tryDimensionValue(wider, made.width, 90.0).ok());
    document.setSketchGeometry(made.outline, wider, "Change Dimension");
    REQUIRE(document.featureError(axis).empty());
    const double longer = std::sqrt(8100.0 + 1600.0 + 64.0);
    CHECK_THAT(document.axisState(axis)->axis.direction.x, WithinAbs(90.0 / longer, 1e-9));
    document.undo();

    // Both come back from a file as they were.
    const auto file = folder.file("corners.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    CHECK(*loaded.document->findFeature(plane) == *document.findFeature(plane));
    CHECK(*loaded.document->findFeature(axis) == *document.findFeature(axis));
    CHECK(loaded.document->featureError(plane).empty());

    // The same corner twice makes no plane, and no axis.
    slant = *document.findFeature(plane);
    slant.reference3 = slant.reference;
    document.changeFeature(plane, slant);
    CHECK_THAT(document.featureError(plane), ContainsSubstring("in a line"));
    diagonal = *document.findFeature(axis);
    diagonal.reference2 = diagonal.reference;
    document.changeFeature(axis, diagonal);
    CHECK_THAT(document.featureError(axis), ContainsSubstring("same place"));
    // A corner that is not there is named in what it says.
    diagonal.reference2 = "corner:nothing#0";
    document.changeFeature(axis, diagonal);
    CHECK_THAT(document.featureError(axis), ContainsSubstring("no longer exists"));
}

TEST_CASE("Construction points: at corners, centers, crossings, and where planes meet",
          "[document][feature]") {
    const lcad::test::TempDir folder;
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    made.holes = document.addSketch("Holes", lcad::kernel::planeXY());
    lcad::sketch::Sketch circle;
    made.circle = circle.addCircle({20.0, 20.0}, 6.0);
    document.setSketchGeometry(made.holes, circle, "Circle");
    made.hole = document.addFeature(pullOf(made.holes, 8.0, Operation::Cut, body));
    REQUIRE(document.featureError(made.hole).empty());

    using lcad::kernel::SubShapeKind;
    // The name of the first part of the plate of a kind that passes a test.
    const auto partWhere = [&document, body](SubShapeKind kind, const auto& wanted) {
        const lcad::kernel::NamedShape named = document.namedBody(body);
        const std::vector<std::string> names =
            kind == SubShapeKind::Vertex ? lcad::kernel::vertexNames(named)
            : kind == SubShapeKind::Edge ? lcad::kernel::edgeNames(named)
                                         : named.faceNames;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (wanted(lcad::kernel::subShape(named.shape, kind, static_cast<int>(i)))) {
                return names[i];
            }
        }
        return std::string();
    };
    const auto near = [](const lcad::kernel::Point& p, double x, double y, double z) {
        return std::abs(p.x - x) + std::abs(p.y - y) + std::abs(p.z - z) < 1e-6;
    };
    const auto centeredAt = [&](double x, double y, double z) {
        return [&near, x, y, z](const lcad::kernel::Shape& part) {
            const auto center = lcad::kernel::centerOf(part);
            return center.has_value() && near(*center, x, y, z);
        };
    };
    const auto point = [](PointKind kind, ObjectId on, const std::string& a,
                          const std::string& b = {}, const std::string& c = {}) {
        Feature placed;
        placed.kind = FeatureKind::Point;
        placed.pointKind = kind;
        placed.body = on;
        placed.reference = a;
        placed.reference2 = b;
        placed.reference3 = c;
        return placed;
    };
    const auto at = [&document](ObjectId id) {
        INFO(document.featureError(id));
        REQUIRE(document.pointState(id).has_value());
        return *document.pointState(id);
    };

    // At the middle of the hole's top rim, and of its bore.
    const std::string rim = partWhere(SubShapeKind::Edge, centeredAt(20.0, 20.0, 8.0));
    REQUIRE_FALSE(rim.empty());
    const ObjectId top = document.addFeature(point(PointKind::Center, body, rim));
    CHECK(near(at(top), 20.0, 20.0, 8.0));
    const std::string bore = partWhere(SubShapeKind::Face, [&](const lcad::kernel::Shape& face) {
        return !lcad::kernel::planeOfFace(face).has_value() && centeredAt(20.0, 20.0, 4.0)(face);
    });
    REQUIRE_FALSE(bore.empty());
    const ObjectId middle = document.addFeature(point(PointKind::Center, body, bore));
    CHECK(near(at(middle), 20.0, 20.0, 4.0));

    // Where the plate's front bottom edge crosses a plane 25 from the YZ plane, and where that
    // plane meets the XZ and XY planes: the same place.
    Feature offset;
    offset.kind = FeatureKind::Plane;
    offset.reference = "YZ";
    offset.distance = 25.0;
    const ObjectId plane = document.addFeature(offset);
    const std::string planeName = "plane:" + std::to_string(plane.value);
    const std::string front = partWhere(SubShapeKind::Edge, [](const lcad::kernel::Shape& edge) {
        const auto box = lcad::kernel::boundingBox(edge);
        return box.has_value() && std::abs(box->max.y) < 1e-6 && std::abs(box->max.z) < 1e-6 &&
               box->max.x - box->min.x > 50.0;
    });
    REQUIRE_FALSE(front.empty());
    const ObjectId crossing =
        document.addFeature(point(PointKind::EdgeAndPlane, body, front, planeName));
    CHECK(near(at(crossing), 25.0, 0.0, 0.0));
    const ObjectId meeting =
        document.addFeature(point(PointKind::ThreePlanes, ObjectId{}, "XZ", planeName, "XY"));
    CHECK(near(at(meeting), 25.0, 0.0, 0.0));

    // At the far top corner.
    const std::string far = partWhere(SubShapeKind::Vertex, [&](const lcad::kernel::Shape& v) {
        const auto p = lcad::kernel::pointOfVertex(v);
        return p.has_value() && near(*p, 60.0, 40.0, 8.0);
    });
    const ObjectId corner = document.addFeature(point(PointKind::Corner, body, far));
    CHECK(near(at(corner), 60.0, 40.0, 8.0));

    // An axis through two of them, and a plane through three.
    Feature upright;
    upright.kind = FeatureKind::Axis;
    upright.axisKind = AxisKind::TwoPoints;
    upright.reference = "point:" + std::to_string(middle.value);
    upright.reference2 = "point:" + std::to_string(top.value);
    const ObjectId axis = document.addFeature(upright);
    REQUIRE(document.featureError(axis).empty());
    CHECK_THAT(document.axisState(axis)->axis.direction.z, WithinAbs(1.0, 1e-9));
    CHECK(near(document.axisState(axis)->axis.origin, 20.0, 20.0, 4.0));
    Feature slant;
    slant.kind = FeatureKind::Plane;
    slant.planeKind = PlaneKind::ThreePoints;
    slant.reference = "point:" + std::to_string(crossing.value);
    slant.reference2 = "point:" + std::to_string(corner.value);
    slant.reference3 = "point:" + std::to_string(top.value);
    const ObjectId through = document.addFeature(slant);
    REQUIRE(document.featureError(through).empty());
    const auto onPlane = [&document, through](const lcad::kernel::Point& p) {
        const lcad::kernel::Plane& q = document.planeState(through)->plane;
        return std::abs(q.normal.x * (p.x - q.origin.x) + q.normal.y * (p.y - q.origin.y) +
                        q.normal.z * (p.z - q.origin.z)) < 1e-9;
    };
    CHECK(onPlane({25.0, 0.0, 0.0}));
    CHECK(onPlane({60.0, 40.0, 8.0}));
    CHECK(onPlane({20.0, 20.0, 8.0}));

    // The plane they are placed by moves: so do they, and the plane through them.
    offset.distance = 35.0;
    document.changeFeature(plane, offset);
    CHECK(near(at(crossing), 35.0, 0.0, 0.0));
    CHECK(near(at(meeting), 35.0, 0.0, 0.0));
    REQUIRE(document.featureError(through).empty());
    CHECK(onPlane({35.0, 0.0, 0.0}));
    // A point cannot come before what it is placed by, nor a plane before its points.
    CHECK_THROWS_WITH(document.moveInTimeline(crossing, 0), ContainsSubstring("uses"));
    CHECK_THROWS_WITH(document.moveInTimeline(through, 0), ContainsSubstring("uses"));

    // They come back from a file as they were.
    const auto file = folder.file("points.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    for (const ObjectId id : {top, middle, crossing, meeting, corner, through}) {
        CHECK(*loaded.document->findFeature(id) == *document.findFeature(id));
        CHECK(loaded.document->featureError(id).empty());
    }
    CHECK(near(*loaded.document->pointState(meeting), 35.0, 0.0, 0.0));

    // What cannot be placed says why.
    document.changeFeature(meeting, point(PointKind::ThreePlanes, ObjectId{}, "XY", "XY", "XZ"));
    CHECK_THAT(document.featureError(meeting), ContainsSubstring("parallel"));
    CHECK_FALSE(document.pointState(meeting).has_value());
    document.changeFeature(crossing, point(PointKind::EdgeAndPlane, body, front, "XY"));
    CHECK_THAT(document.featureError(crossing), ContainsSubstring("does not cross"));
    // And what is placed by it cannot be placed either.
    CHECK_FALSE(document.featureError(through).empty());
    document.changeFeature(top, point(PointKind::Center, body, front));
    CHECK_THAT(document.featureError(top), ContainsSubstring("has no center"));
}

TEST_CASE("Construction axes: revolves turn about them, patterns go around them",
          "[document][feature]") {
    Document document;
    // A rod of radius 5 standing at (50, 0).
    const ObjectId rodSketch = document.addSketch("Rod", lcad::kernel::planeXY());
    lcad::sketch::Sketch rod;
    const lcad::sketch::EntityId rim = rod.addCircle({50.0, 0.0}, 5.0);
    document.setSketchGeometry(rodSketch, rod, "Circle");
    const ObjectId rodPull = document.addFeature(pullOf(rodSketch, 20.0));
    const ObjectId rodBody = document.findFeature(rodPull)->body;

    // An axis along the origin's Z, and one along the rod's round side.
    Feature upright;
    upright.kind = FeatureKind::Axis;
    upright.reference = "Z";
    const ObjectId zAxis = document.addFeature(upright);
    CHECK(document.findFeature(zAxis)->name == "Axis 1");
    REQUIRE(document.axisState(zAxis).has_value());
    CHECK(document.axisState(zAxis)->axis.direction.z == 1.0);
    CHECK(document.bodies().size() == 1);
    std::string side;
    const lcad::kernel::NamedShape named = document.namedBody(rodBody);
    for (const std::string& face : named.faceNames) {
        if (face.find("/side/") != std::string::npos) {
            side = face;
        }
    }
    REQUIRE_FALSE(side.empty());
    Feature along;
    along.kind = FeatureKind::Axis;
    along.body = rodBody;
    along.reference = side;
    const ObjectId rodAxis = document.addFeature(along);
    REQUIRE(document.featureError(rodAxis).empty());
    CHECK_THAT(document.axisState(rodAxis)->axis.origin.x, WithinAbs(50.0, 1e-9));
    CHECK_THAT(document.axisState(rodAxis)->center.z, WithinAbs(10.0, 1e-9));

    // A rectangle 20 to 30 out and 6 high on the XZ plane, turned about the Z axis: a ring.
    const ObjectId profile = document.addSketch("Profile", lcad::kernel::planeXZ());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {20.0, 0.0}, {30.0, 6.0});
    document.setSketchGeometry(profile, s, "Rectangle");
    Feature turn;
    turn.kind = FeatureKind::Revolve;
    turn.sketch = profile;
    turn.reference = "axis:" + std::to_string(zAxis.value);
    turn.angle = 360.0;
    const ObjectId ring = document.addFeature(turn);
    REQUIRE(document.featureError(ring).empty());
    const ObjectId ringBody = document.findFeature(ring)->body;
    CHECK_THAT(lcad::kernel::volume(document.findBody(ringBody)->shape),
               WithinRel(60.0 * 2.0 * pi * 25.0, 1e-9));
    // About the origin's Z directly, the same.
    turn = *document.findFeature(ring);
    turn.reference = "Z";
    document.changeFeature(ring, turn);
    CHECK_THAT(lcad::kernel::volume(document.findBody(ringBody)->shape),
               WithinRel(60.0 * 2.0 * pi * 25.0, 1e-9));
    document.undo();
    // It cannot come before the axis it turns about, even with its sketch moved first.
    document.moveInTimeline(profile, 0);
    CHECK_THROWS_WITH(document.moveInTimeline(ring, 1), ContainsSubstring("uses Axis 1"));
    document.undo();
    CHECK(document.featureError(ring).empty());

    // Four copies of the ring around the rod's axis; when the rod moves, they follow.
    Feature around;
    around.kind = FeatureKind::CircularPattern;
    around.body = ringBody;
    around.reference = "axis:" + std::to_string(rodAxis.value);
    around.count = 2;
    around.angle = 360.0;
    const ObjectId copies = document.addFeature(around);
    REQUIRE(document.featureError(copies).empty());
    // The copy does not touch the ring, so it is a body of its own: the last one.
    const ObjectId copied = document.bodies().back().id;
    REQUIRE(copied != ringBody);
    CHECK(document.findBody(copied)->madeBy == copies);
    auto box = lcad::kernel::boundingBox(document.findBody(copied)->shape);
    REQUIRE(box.has_value());
    // Half a turn about x = 50, it reaches to 50 + 50 + 30.
    CHECK_THAT(box->max.x, WithinAbs(130.0, 1e-6));
    lcad::sketch::Sketch moved = document.findSketch(rodSketch)->geometry;
    moved.dragBy(rim, 10.0, 0.0);
    document.setSketchGeometry(rodSketch, moved, "Move");
    CHECK_THAT(document.axisState(rodAxis)->axis.origin.x, WithinAbs(60.0, 1e-9));
    box = lcad::kernel::boundingBox(document.findBody(copied)->shape);
    CHECK_THAT(box->max.x, WithinAbs(150.0, 1e-6));

    // An axis along a flat face is no axis to turn about... it is the face's normal. A face
    // that is gone is reported.
    lcad::sketch::Sketch gone = document.findSketch(rodSketch)->geometry;
    gone.remove(rim);
    document.setSketchGeometry(rodSketch, gone, "Delete");
    CHECK_FALSE(document.featureError(rodAxis).empty());
    CHECK_THAT(document.featureError(copies), ContainsSubstring("does not exist at this point"));
    document.undo();
    CHECK(document.featureError(copies).empty());

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto path = directory.file("axes.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(*loaded.document->findFeature(rodAxis) == *document.findFeature(rodAxis));
    CHECK(*loaded.document->findFeature(ring) == *document.findFeature(ring));
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(ringBody)->shape),
               WithinRel(lcad::kernel::volume(document.findBody(ringBody)->shape), 1e-9));
}

namespace {

// Two squares 10 across, in one sketch on the XY plane: at the origin, and 30 along X.
ObjectId twoSquares(Document& document) {
    const ObjectId id = document.addSketch("Squares", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    (void)lcad::sketch::addRectangle(s, {0.0, 0.0}, {10.0, 10.0});
    (void)lcad::sketch::addRectangle(s, {30.0, 0.0}, {40.0, 10.0});
    document.setSketchGeometry(id, s, "Rectangles");
    return id;
}

double centerX(const Body& body) {
    return lcad::kernel::centerOfMass(body.shape)->x;
}

// The bodies that exist.
std::vector<const Body*> solidBodies(const Document& document) {
    std::vector<const Body*> found;
    for (const Body& body : document.bodies()) {
        if (!body.shape.isNull()) {
            found.push_back(&body);
        }
    }
    return found;
}

} // namespace

TEST_CASE("Solids that do not touch are bodies of their own", "[document][feature]") {
    Document document;
    const ObjectId sketch = twoSquares(document);

    SECTION("pulling two outlines apart makes two bodies, in one step") {
        const std::size_t steps = document.timeline().size();
        const ObjectId pull = document.addFeature(pullOf(sketch, 5.0));
        REQUIRE(document.featureError(pull).empty());
        REQUIRE(document.bodies().size() == 2);
        const Body& first = document.bodies()[0];
        const Body& second = document.bodies()[1];
        CHECK(first.name == "Body");
        CHECK(second.name == "Body 2");
        for (const Body& body : document.bodies()) {
            CHECK(lcad::kernel::countTopology(body.shape).solids == 1);
            CHECK_THAT(lcad::kernel::volume(body.shape), WithinAbs(500.0, 1e-6));
            CHECK(body.madeBy == pull);
        }
        CHECK_THAT(std::abs(centerX(first) - centerX(second)), WithinAbs(30.0, 1e-6));
        // The feature has the one place in the timeline.
        CHECK(document.timeline().size() == steps + 1);

        document.undo();
        CHECK(document.bodies().empty());
        CHECK(document.features().empty());
        document.redo();
        REQUIRE(document.bodies().size() == 2);
        CHECK_THAT(lcad::kernel::volume(document.bodies()[1].shape), WithinAbs(500.0, 1e-6));
    }

    SECTION("outlines that touch are one body") {
        const ObjectId touching = document.addSketch("Touching", lcad::kernel::planeXY());
        lcad::sketch::Sketch s;
        (void)lcad::sketch::addRectangle(s, {0.0, 0.0}, {10.0, 10.0});
        (void)lcad::sketch::addRectangle(s, {10.0, 0.0}, {20.0, 10.0});
        document.setSketchGeometry(touching, s, "Rectangles");
        const ObjectId pull = document.addFeature(pullOf(touching, 5.0));
        REQUIRE(document.featureError(pull).empty());
        REQUIRE(document.bodies().size() == 1);
        CHECK(lcad::kernel::countTopology(document.bodies()[0].shape).solids == 1);
    }

    SECTION("a cut right across a body leaves two, and it comes back when the cut stops short") {
        const ObjectId plate = document.addSketch("Plate", lcad::kernel::planeXY());
        lcad::sketch::Sketch outline;
        (void)lcad::sketch::addRectangle(outline, {0.0, 0.0}, {60.0, 20.0});
        document.setSketchGeometry(plate, outline, "Rectangle");
        const ObjectId made = document.addFeature(pullOf(plate, 10.0));
        const ObjectId body = document.findFeature(made)->body;
        REQUIRE(document.bodies().size() == 1);

        const ObjectId slot = document.addSketch("Slot", lcad::kernel::planeXY());
        lcad::sketch::Sketch across;
        (void)lcad::sketch::addRectangle(across, {25.0, -5.0}, {35.0, 25.0});
        document.setSketchGeometry(slot, across, "Rectangle");
        const ObjectId cut = document.addFeature(pullOf(slot, 10.0, Operation::Cut, body));
        REQUIRE(document.featureError(cut).empty());
        REQUIRE(document.bodies().size() == 2);
        const ObjectId other = document.bodies()[1].id;
        CHECK(document.findBody(other)->madeBy == cut);
        CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
                   WithinAbs(25.0 * 20.0 * 10.0, 1e-6));
        CHECK_THAT(lcad::kernel::volume(document.findBody(other)->shape),
                   WithinAbs(25.0 * 20.0 * 10.0, 1e-6));

        // Which is which stays the same as the model changes.
        const double left = centerX(*document.findBody(body));
        Feature deeper = *document.findFeature(cut);
        deeper.distance = 12.0;
        document.changeFeature(cut, deeper);
        CHECK_THAT(centerX(*document.findBody(body)), WithinAbs(left, 1e-6));

        // Short of the bottom, the two are joined under the slot: the second body is not there,
        // and back it comes.
        Feature shallow = *document.findFeature(cut);
        shallow.distance = 4.0;
        document.changeFeature(cut, shallow);
        CHECK(solidBodies(document).size() == 1);
        CHECK(document.findBody(other) != nullptr);
        CHECK(document.findBody(other)->shape.isNull());
        document.changeFeature(cut, deeper);
        REQUIRE(solidBodies(document).size() == 2);
        CHECK_THAT(lcad::kernel::volume(document.findBody(other)->shape),
                   WithinAbs(25.0 * 20.0 * 10.0, 1e-6));

        // A cut that goes on to split the body, by a change and not as it is made: one undo step.
        document.changeFeature(cut, shallow);
        document.undo();
        CHECK(solidBodies(document).size() == 2);
    }

    SECTION("joining something apart from a body leaves two") {
        const ObjectId plate = document.addSketch("Plate", lcad::kernel::planeXY());
        lcad::sketch::Sketch outline;
        (void)lcad::sketch::addRectangle(outline, {0.0, 50.0}, {10.0, 60.0});
        document.setSketchGeometry(plate, outline, "Rectangle");
        const ObjectId made = document.addFeature(pullOf(plate, 5.0));
        const ObjectId body = document.findFeature(made)->body;
        const double y = lcad::kernel::centerOfMass(document.findBody(body)->shape)->y;

        const ObjectId join = document.addFeature(pullOf(sketch, 5.0, Operation::Join, body));
        REQUIRE(document.featureError(join).empty());
        REQUIRE(document.bodies().size() == 3);
        // The body it was stays that one.
        CHECK_THAT(lcad::kernel::centerOfMass(document.findBody(body)->shape)->y,
                   WithinAbs(y, 1e-6));
    }

    SECTION("each is a body to work on, and they are saved and read back") {
        const ObjectId pull = document.addFeature(pullOf(sketch, 5.0));
        const ObjectId second = document.bodies()[1].id;
        const ObjectId first = document.bodies()[0].id;

        Feature rounds;
        rounds.kind = FeatureKind::Fillet;
        rounds.body = second;
        rounds.edges = uprightEdges(document, second);
        REQUIRE(rounds.edges.size() == 4);
        rounds.size = 1.0;
        const ObjectId rounded = document.addFeature(rounds);
        REQUIRE(document.featureError(rounded).empty());
        CHECK_THAT(lcad::kernel::volume(document.findBody(first)->shape), WithinAbs(500.0, 1e-6));
        const double roundedVolume = (100.0 - (4.0 - pi)) * 5.0;
        CHECK_THAT(lcad::kernel::volume(document.findBody(second)->shape),
                   WithinAbs(roundedVolume, 1e-6));

        // It follows the model.
        Feature taller = *document.findFeature(pull);
        taller.distance = 10.0;
        document.changeFeature(pull, taller);
        CHECK_THAT(lcad::kernel::volume(document.findBody(second)->shape),
                   WithinAbs(roundedVolume * 2.0, 1e-6));

        const lcad::test::TempDir directory;
        const std::filesystem::path path = directory.file("apart.lcad");
        saveDocument(document, path);
        const LoadedDocument loaded = loadDocument(path);
        REQUIRE(loaded.document->bodies().size() == 2);
        CHECK(loaded.document->findBody(second)->piece == 1);
        CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(second)->shape),
                   WithinAbs(roundedVolume * 2.0, 1e-6));
        CHECK_FALSE(loaded.document->isModified());
    }

    SECTION("deleting one leaves the other") {
        const ObjectId pull = document.addFeature(pullOf(sketch, 5.0));
        const ObjectId first = document.bodies()[0].id;
        const ObjectId second = document.bodies()[1].id;

        document.removeBody(second);
        REQUIRE(solidBodies(document).size() == 1);
        CHECK(solidBodies(document).front()->id == first);
        CHECK(document.findFeature(pull) != nullptr);
        // It stays gone as the model changes.
        Feature taller = *document.findFeature(pull);
        taller.distance = 10.0;
        document.changeFeature(pull, taller);
        REQUIRE(solidBodies(document).size() == 1);
        document.undo();
        document.undo();
        REQUIRE(solidBodies(document).size() == 2);

        // The first of them too: that one is the one the feature works on.
        document.removeBody(first);
        REQUIRE(solidBodies(document).size() == 1);
        CHECK(solidBodies(document).front()->id == second);
        CHECK(document.findFeature(pull) != nullptr);
        // And with the last, the feature goes, and all with it.
        document.removeBody(second);
        document.removeFeature(pull);
        CHECK(document.bodies().empty());
    }

    SECTION("deleting the feature takes all it left, and what works on them") {
        const ObjectId pull = document.addFeature(pullOf(sketch, 5.0));
        const ObjectId second = document.bodies()[1].id;
        Feature rounds;
        rounds.kind = FeatureKind::Fillet;
        rounds.body = second;
        rounds.edges = uprightEdges(document, second);
        rounds.size = 1.0;
        const ObjectId rounded = document.addFeature(rounds);

        document.removeFeature(pull);
        CHECK(document.bodies().empty());
        CHECK(document.features().empty());
        document.undo();
        REQUIRE(document.bodies().size() == 2);
        REQUIRE(document.findFeature(rounded) != nullptr);
        CHECK(document.featureError(rounded).empty());
        CHECK_FALSE(document.findBody(second)->shape.isNull());
    }

    SECTION("a component's copy has them too") {
        const ObjectId pull = document.addFeature(pullOf(sketch, 5.0));
        const ObjectId first = document.bodies()[0].id;
        const ObjectId second = document.bodies()[1].id;
        const ObjectId component = document.makeComponent("Parts", {first, second});
        const ObjectId copy = document.copyComponent(document.occurrencesOf(component).front());
        const ObjectId copied = document.findOccurrence(copy)->component;
        int pieces = 0;
        for (const Body& body : document.bodies()) {
            if (body.component == copied) {
                ++pieces;
                CHECK_THAT(lcad::kernel::volume(body.shape), WithinAbs(500.0, 1e-6));
            }
        }
        CHECK(pieces == 2);
        CHECK(document.bodies().size() == 4);
        CHECK(document.featureError(pull).empty());
    }

    SECTION("a component of the one solid is copied as it is") {
        (void)document.addFeature(pullOf(sketch, 5.0));
        const ObjectId second = document.bodies()[1].id;
        const ObjectId component = document.makeComponent("Part", {second});
        const ObjectId copy = document.copyComponent(document.occurrencesOf(component).front());
        const ObjectId copied = document.findOccurrence(copy)->component;
        std::vector<const Body*> found;
        for (const Body& body : document.bodies()) {
            if (body.component == copied) {
                found.push_back(&body);
            }
        }
        REQUIRE(found.size() == 1);
        CHECK_THAT(lcad::kernel::volume(found.front()->shape), WithinAbs(500.0, 1e-6));
    }
}

TEST_CASE("Only what a change reaches is built again", "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;
    std::vector<std::string> built;
    Document::setWorkRunner([&built](const std::string& name, const std::function<void()>& work) {
        built.push_back(name);
        work();
    });
    Feature chamfer;
    chamfer.kind = FeatureKind::Chamfer;
    chamfer.body = made.body().id;
    chamfer.edges = {lcad::kernel::edgeNames(document.namedBody(chamfer.body)).front()};
    chamfer.size = 0.5;
    chamfer.name = "Chamfer";

    // The new feature alone: not the plate, the hole, and the rounds before it.
    const ObjectId id = document.addFeature(chamfer);
    CHECK(built == std::vector<std::string>{"Chamfer"});

    // Changed, the same.
    built.clear();
    Feature larger = *document.findFeature(id);
    larger.size = 0.75;
    document.changeFeature(id, larger);
    CHECK(built == std::vector<std::string>{"Chamfer"});

    // Further back, it and all that comes after.
    built.clear();
    Feature wider = *document.findFeature(made.rounds);
    wider.size = 4.0;
    document.changeFeature(made.rounds, wider);
    CHECK(built == std::vector<std::string>{document.findFeature(made.rounds)->name, "Chamfer"});
    Document::setWorkRunner({});
}

TEST_CASE("Long work can be stopped, and what was there stays", "[document][feature]") {
    Bracket made;
    makeBracket(made);
    Document& document = made.document;
    const double whole = made.volume();

    // Lets the rest of a test go on as usual, whatever became of it.
    struct Restore {
        Restore() = default;
        Restore(const Restore&) = delete;
        Restore& operator=(const Restore&) = delete;
        ~Restore() {
            Document::setWorkRunner({});
            lcad::kernel::clearStop();
        }
    } restore;
    // The user presses Stop as each step of work gets going.
    int steps = 0;
    const auto stopEachStep = [&steps](const std::string&, const std::function<void()>& work) {
        ++steps;
        lcad::kernel::requestStop();
        work();
    };

    SECTION("A feature being added stops, and is there to be built again") {
        Feature rounds;
        rounds.kind = FeatureKind::Chamfer;
        rounds.body = made.body().id;
        const std::vector<std::string> names =
            lcad::kernel::edgeNames(document.namedBody(rounds.body));
        REQUIRE_FALSE(names.empty());
        rounds.edges = {names.front()};
        rounds.size = 0.5;
        Document::setWorkRunner(stopEachStep);
        const ObjectId id = document.addFeature(rounds);
        CHECK(steps == 1);
        CHECK_THAT(document.featureError(id), ContainsSubstring("stopped before it finished"));
        // The model is what it was before this step.
        CHECK_THAT(made.volume(), WithinRel(whole, 1e-9));

        // Later, it is built after all: nothing has changed, and it goes through.
        Document::setWorkRunner({});
        document.buildAgain(id);
        CHECK(document.featureError(id).empty());
        CHECK(made.volume() < whole);
        // Or the user changes their mind.
        document.undo();
        CHECK(document.findFeature(id) == nullptr);
        CHECK_THAT(made.volume(), WithinRel(whole, 1e-9));
    }
    SECTION("A rebuild stops where it was, and tries none of what comes after") {
        Document::setWorkRunner(stopEachStep);
        made.setWidth(70.0);
        CHECK(steps == 1);
        CHECK_THAT(document.featureError(made.plate), ContainsSubstring("stopped"));
        CHECK_THAT(document.featureError(made.hole), ContainsSubstring("has not been built"));
        CHECK_THAT(document.featureError(made.rounds), ContainsSubstring("has not been built"));
        // What was there stays there, until it can be replaced.
        CHECK_THAT(made.volume(), WithinRel(whole, 1e-9));

        // Built again from there, all of it follows.
        Document::setWorkRunner({});
        document.buildAgain(made.plate);
        CHECK(document.featureError(made.plate).empty());
        CHECK(document.featureError(made.hole).empty());
        CHECK(document.featureError(made.rounds).empty());
        CHECK_THAT(made.volume(), WithinRel(bracketVolume(70.0, 40.0), 1e-6));
    }
    SECTION("Undo takes a stopped change away") {
        Document::setWorkRunner(stopEachStep);
        made.setWidth(70.0);
        Document::setWorkRunner({});
        document.undo();
        CHECK(document.featureError(made.plate).empty());
        CHECK(document.featureError(made.rounds).empty());
        CHECK_THAT(made.volume(), WithinRel(whole, 1e-9));
    }
    SECTION("A trial that stops has not failed") {
        Feature hole = pullOf(made.holes, 8.0, Operation::Cut, made.body().id);
        Document::setWorkRunner(stopEachStep);
        const FeatureTrial trial = document.tryFeature(hole);
        CHECK(trial.stopped);
        CHECK(trial.error.empty());
        CHECK(trial.result.shape.isNull());
        CHECK_FALSE(lcad::kernel::stopRequested());
    }
}

TEST_CASE("A loft goes through outlines of sketches on planes of their own",
          "[document][feature]") {
    Document document;
    // A 20 by 20 square on the XY plane, and a circle of radius 5 on a plane 30 above it.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch square;
    const lcad::sketch::RectangleParts r =
        lcad::sketch::addRectangle(square, {-10.0, -10.0}, {10.0, 10.0});
    const lcad::sketch::ConstraintId width =
        square.addConstraint(ConstraintKind::Distance, square.find(r.bottom)->start,
                             square.find(r.bottom)->end, 0, 20.0);
    document.setSketchGeometry(base, square, "Draw");
    const ObjectId top = document.addSketch(
        "Top", lcad::kernel::makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch round;
    const lcad::sketch::EntityId circle = round.addCircle({0.0, 0.0}, 5.0);
    document.setSketchGeometry(top, round, "Draw");

    Feature loft;
    loft.kind = FeatureKind::Loft;
    loft.sketch = base;
    loft.regions = {document.findSketch(base)->geometry.regions().front().key};
    loft.sections = {LoftSection{top, {circle}, {}, {}}};
    const ObjectId made = document.addFeature(loft);
    CHECK(document.featureError(made).empty());
    CHECK(document.findFeature(made)->name == "Loft 1");
    const ObjectId body = document.findFeature(made)->body;
    const double volume = lcad::kernel::volume(document.findBody(body)->shape);
    // Between the prism of the square and the cylinder of the circle.
    CHECK(volume < 400.0 * 30.0);
    CHECK(volume > pi * 25.0 * 30.0);

    // It follows its sketches.
    lcad::sketch::Sketch wider = document.findSketch(base)->geometry;
    REQUIRE(lcad::sketch::tryDimensionValue(wider, width, 30.0).ok());
    document.setSketchGeometry(base, wider, "Change Dimension");
    CHECK(document.featureError(made).empty());
    CHECK(lcad::kernel::volume(document.findBody(body)->shape) > volume);

    // Saved and opened again, it is the same loft.
    const lcad::test::TempDir directory;
    const auto path = directory.file("loft.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    const Feature* reread = loaded.document->findFeature(made);
    REQUIRE(reread != nullptr);
    CHECK(reread->sections == document.findFeature(made)->sections);
    CHECK(loaded.document->featureError(made).empty());

    // Without its second section it says so.
    Feature alone = *document.findFeature(made);
    alone.sections.clear();
    document.changeFeature(made, alone);
    CHECK_THAT(document.featureError(made), ContainsSubstring("second outline"));
}

TEST_CASE("A loft goes from an outline to a face of a body", "[document][feature]") {
    Bracket made;
    drawOutline(made, 20.0, 20.0);
    Document& document = made.document;
    const ObjectId box = document.addFeature(pullOf(made.outline, 10.0));
    REQUIRE(document.featureError(box).empty());
    const ObjectId body = document.findFeature(box)->body;
    const std::string top = topFace(document, body);
    REQUIRE_FALSE(top.empty());
    const double before = lcad::kernel::volume(document.findBody(body)->shape);

    // A circle 30 above the box, lofted down to its top face and joined to it.
    const ObjectId high = document.addSketch(
        "High", lcad::kernel::makePlane({10.0, 10.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch round;
    const lcad::sketch::EntityId circle = round.addCircle({0.0, 0.0}, 4.0);
    document.setSketchGeometry(high, round, "Draw");

    Feature loft;
    loft.kind = FeatureKind::Loft;
    loft.sketch = high;
    loft.regions = {{circle}};
    loft.sections = {LoftSection{{}, {}, body, top}};
    loft.operation = Operation::Join;
    loft.body = body;
    const ObjectId lofted = document.addFeature(loft);
    REQUIRE(document.featureError(lofted).empty());
    const double after = lcad::kernel::volume(document.findBody(body)->shape);
    // Between a cylinder of the circle and a prism of the square, 20 high.
    CHECK(after > before + pi * 16.0 * 20.0);
    CHECK(after < before + 400.0 * 20.0);

    // Saved and opened again, it goes to the same face.
    const lcad::test::TempDir directory;
    const auto path = directory.file("loft-face.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    const Feature* reread = loaded.document->findFeature(lofted);
    REQUIRE(reread != nullptr);
    CHECK(reread->sections == document.findFeature(lofted)->sections);
    CHECK(loaded.document->featureError(lofted).empty());
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(body)->shape),
               WithinRel(after, 1e-6));

    // A face that is not there is named in what it says.
    Feature lost = *document.findFeature(lofted);
    lost.sections.front().face = "nothing";
    document.changeFeature(lofted, lost);
    CHECK_THAT(document.featureError(lofted), ContainsSubstring("no longer exists"));
}

TEST_CASE("A sweep moves an outline along the curves of another sketch", "[document][feature]") {
    Document document;
    // A circle of radius 2 on the XZ plane, swept along a line of 40 along -Y from its center.
    const ObjectId profile = document.addSketch("Profile", lcad::kernel::planeXZ());
    lcad::sketch::Sketch round;
    round.addCircle({0.0, 0.0}, 2.0);
    document.setSketchGeometry(profile, round, "Draw");
    const ObjectId path = document.addSketch("Path", lcad::kernel::planeXY());
    lcad::sketch::Sketch line;
    line.addLine({0.0, 0.0}, {0.0, -40.0});
    document.setSketchGeometry(path, line, "Draw");

    Feature sweep;
    sweep.kind = FeatureKind::Sweep;
    sweep.sketch = profile;
    sweep.pathSketch = path;
    const ObjectId made = document.addFeature(sweep);
    CHECK(document.featureError(made).empty());
    CHECK(document.findFeature(made)->name == "Sweep 1");
    const ObjectId body = document.findFeature(made)->body;
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(pi * 4.0 * 40.0, 1e-6));

    // The path's sketch changed, and the sweep follows.
    lcad::sketch::Sketch longer;
    longer.addLine({0.0, 0.0}, {0.0, -60.0});
    document.setSketchGeometry(path, longer, "Draw");
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(pi * 4.0 * 60.0, 1e-6));

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto file = directory.file("sweep.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    REQUIRE(loaded.document->findFeature(made) != nullptr);
    CHECK(loaded.document->findFeature(made)->pathSketch == path);
    CHECK(loaded.document->featureError(made).empty());

    // A path that is not one chain is refused, with the reason.
    lcad::sketch::Sketch broken;
    broken.addLine({0.0, 0.0}, {0.0, -20.0});
    broken.addLine({10.0, -30.0}, {10.0, -50.0});
    document.setSketchGeometry(path, broken, "Draw");
    CHECK_THAT(document.featureError(made), ContainsSubstring("one chain"));
    // And a feature without a path sketch is refused outright.
    Feature without = sweep;
    without.pathSketch = ObjectId{9999};
    CHECK_THROWS_AS(document.addFeature(without), std::invalid_argument);
}

TEST_CASE("Planes at an angle and midplanes", "[document][feature]") {
    Document document;
    // A plate 60 by 40 by 10 to put them on.
    const ObjectId outline = document.addSketch("Outline", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {0.0, 0.0}, {60.0, 40.0});
    document.setSketchGeometry(outline, s, "Draw");
    Feature pull;
    pull.kind = FeatureKind::Pull;
    pull.sketch = outline;
    pull.distance = 10.0;
    const ObjectId plate = document.addFeature(pull);
    const ObjectId body = document.findFeature(plate)->body;
    std::string top;
    std::string bottom;
    for (const std::string& name : document.findBody(body)->faceNames) {
        if (name.find("/end/") != std::string::npos) {
            top = name;
        }
        if (name.find("/start/") != std::string::npos) {
            bottom = name;
        }
    }
    REQUIRE(!top.empty());
    REQUIRE(!bottom.empty());

    // The XY plane turned 30 degrees about the X axis.
    Feature tilted;
    tilted.kind = FeatureKind::Plane;
    tilted.planeKind = PlaneKind::AtAngle;
    tilted.reference = "XY";
    tilted.reference2 = "X";
    tilted.angle = 30.0;
    const ObjectId angled = document.addFeature(tilted);
    CHECK(document.featureError(angled).empty());
    auto state = document.planeState(angled);
    REQUIRE(state.has_value());
    CHECK_THAT(std::abs(state->plane.normal.z), WithinAbs(std::cos(pi / 6.0), 1e-9));
    CHECK_THAT(std::abs(state->plane.normal.y), WithinAbs(std::sin(pi / 6.0), 1e-9));
    CHECK_THAT(state->plane.normal.x, WithinAbs(0.0, 1e-9));
    // It goes through the axis.
    CHECK_THAT(state->plane.origin.y * state->plane.normal.y +
                   state->plane.origin.z * state->plane.normal.z,
               WithinAbs(0.0, 1e-9));
    // 90 degrees about Z is not a turn at all for the XY plane: Z is square to it.
    tilted = *document.findFeature(angled);
    tilted.reference2 = "Z";
    document.changeFeature(angled, tilted);
    CHECK_THAT(document.featureError(angled), ContainsSubstring("square"));
    document.undo();

    // Halfway between the top and the bottom of the plate.
    Feature middle;
    middle.kind = FeatureKind::Plane;
    middle.planeKind = PlaneKind::Midplane;
    middle.body = body;
    middle.reference = bottom;
    middle.reference2 = top;
    const ObjectId mid = document.addFeature(middle);
    CHECK(document.featureError(mid).empty());
    state = document.planeState(mid);
    REQUIRE(state.has_value());
    CHECK_THAT(std::abs(state->plane.normal.z), WithinAbs(1.0, 1e-9));
    CHECK_THAT(state->plane.origin.z, WithinAbs(5.0, 1e-9));

    // It follows the plate: twice as thick, and the midplane is at 10.
    Feature thicker = *document.findFeature(plate);
    thicker.distance = 20.0;
    document.changeFeature(plate, thicker);
    CHECK_THAT(document.planeState(mid)->plane.origin.z, WithinAbs(10.0, 1e-9));

    // Between two planes that meet: XY and the angled one, halving the 30 degrees.
    Feature halving;
    halving.kind = FeatureKind::Plane;
    halving.planeKind = PlaneKind::Midplane;
    halving.reference = "XY";
    halving.reference2 = "plane:" + std::to_string(angled.value);
    const ObjectId half = document.addFeature(halving);
    CHECK(document.featureError(half).empty());
    CHECK_THAT(std::abs(document.planeState(half)->plane.normal.z),
               WithinAbs(std::cos(pi / 12.0), 1e-9));
    // The same plane twice is nothing to be halfway between.
    halving.reference2 = "XY";
    document.changeFeature(half, halving);
    CHECK_THAT(document.featureError(half), ContainsSubstring("same plane"));
    document.undo();
    CHECK(document.featureError(half).empty());

    // An offset from another construction plane.
    Feature above;
    above.kind = FeatureKind::Plane;
    above.reference = "plane:" + std::to_string(mid.value);
    above.distance = 7.0;
    const ObjectId over = document.addFeature(above);
    CHECK(document.featureError(over).empty());
    // Along the midplane's normal, which is the bottom face's: downward.
    const double expected = 10.0 + 7.0 * document.planeState(mid)->plane.normal.z;
    CHECK_THAT(document.planeState(over)->plane.origin.z, WithinAbs(expected, 1e-9));

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto path = directory.file("planes.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    for (const auto& warning : loaded.warnings) {
        UNSCOPED_INFO(warning);
    }
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(angled)->planeKind == PlaneKind::AtAngle);
    CHECK(loaded.document->findFeature(mid)->reference2 == top);
    CHECK_THAT(loaded.document->planeState(mid)->plane.origin.z, WithinAbs(10.0, 1e-9));
    CHECK_THAT(loaded.document->planeState(over)->plane.origin.z, WithinAbs(expected, 1e-9));
}

TEST_CASE("Pull through all and draft and split body", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    const ObjectId plate = document.addFeature(pullOf(made.outline, 10.0));
    const ObjectId body = document.findFeature(plate)->body;

    // A circle on a plane 30 above, cut down through all of the plate.
    const ObjectId above = document.addSketch(
        "Above", lcad::kernel::makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch round;
    round.addCircle({30.0, 20.0}, 5.0);
    document.setSketchGeometry(above, round, "Circle");
    Feature hole = pullOf(above, -1.0, Operation::Cut, body);
    hole.throughAll = true;
    const ObjectId through = document.addFeature(hole);
    CHECK(document.featureError(through).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(60.0 * 40.0 * 10.0 - pi * 25.0 * 10.0, 1e-6));
    // Thicker plate, still through.
    Feature thicker = *document.findFeature(plate);
    thicker.distance = 20.0;
    document.changeFeature(plate, thicker);
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel((60.0 * 40.0 - pi * 25.0) * 20.0, 1e-6));
    document.undo();
    // Up, away from the plate, there is nothing to go through.
    hole = *document.findFeature(through);
    hole.distance = 1.0;
    document.changeFeature(through, hole);
    CHECK_THAT(document.featureError(through), ContainsSubstring("nothing that way"));
    document.undo();

    // Draft the four outer sides 3 degrees about the bottom: the plate narrows upward.
    const double before = lcad::kernel::volume(document.findBody(body)->shape);
    Feature draft;
    draft.kind = FeatureKind::Draft;
    draft.body = body;
    draft.reference = "XY";
    draft.angle = 3.0;
    for (const std::string& name : document.findBody(body)->faceNames) {
        if (name.rfind(std::to_string(plate.value) + "/side/", 0) == 0) {
            draft.faces.push_back(name);
        }
    }
    REQUIRE(draft.faces.size() == 4);
    const ObjectId drafted = document.addFeature(draft);
    CHECK(document.featureError(drafted).empty());
    CHECK(document.findFeature(drafted)->name == "Draft 1");
    const double after = lcad::kernel::volume(document.findBody(body)->shape);
    CHECK(after < before);
    CHECK(after > before * 0.9);

    // Split along the YZ plane moved to x = 20: two bodies.
    Feature cut;
    cut.kind = FeatureKind::Plane;
    cut.reference = "YZ";
    cut.distance = 20.0;
    const ObjectId plane = document.addFeature(cut);
    Feature split;
    split.kind = FeatureKind::SplitBody;
    split.body = body;
    split.reference = "plane:" + std::to_string(plane.value);
    const ObjectId halves = document.addFeature(split);
    CHECK(document.featureError(halves).empty());
    std::size_t solids = 0;
    double total = 0.0;
    for (const Body& b : document.bodies()) {
        if (!b.shape.isNull()) {
            ++solids;
            total += lcad::kernel::volume(b.shape);
        }
    }
    CHECK(solids == 2);
    CHECK_THAT(total, WithinRel(after, 1e-6));

    // Saved and opened again.
    const lcad::test::TempDir directory;
    const auto path = directory.file("split.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(through)->throughAll);
    CHECK(loaded.document->findFeature(drafted)->faces == draft.faces);
    CHECK(loaded.document->findFeature(halves)->reference == split.reference);
    CHECK(loaded.document->featureError(halves).empty());
}

TEST_CASE("A body splits along a sketch or with a surface", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    const double whole = 60.0 * 40.0 * 8.0;
    // The solid bodies there are, and all their volume.
    const auto solids = [&document] {
        std::pair<std::size_t, double> found{0, 0.0};
        for (const Body& b : document.bodies()) {
            if (!b.shape.isNull() && lcad::kernel::volume(b.shape) > 1e-6) {
                ++found.first;
                found.second += lcad::kernel::volume(b.shape);
            }
        }
        return found;
    };

    // A stepped line across the plate, pulled through it: two pieces, 20 + 10 and 40 - 10 wide.
    const ObjectId step = document.addSketch("Step", lcad::kernel::planeXY());
    lcad::sketch::Sketch lines;
    lines.addLine({20.0, -10.0}, {20.0, 20.0});
    lines.addLine({20.0, 20.0}, {40.0, 20.0});
    lines.addLine({40.0, 20.0}, {40.0, 50.0});
    document.setSketchGeometry(step, lines, "Lines");
    Feature split;
    split.kind = FeatureKind::SplitBody;
    split.body = body;
    split.sketch = step;
    const ObjectId cut = document.addFeature(split);
    REQUIRE(document.featureError(cut).empty());
    CHECK(solids().first == 2);
    CHECK_THAT(solids().second, WithinRel(whole, 1e-6));
    const double smaller = std::min(lcad::kernel::volume(document.findBody(body)->shape),
                                    whole - lcad::kernel::volume(document.findBody(body)->shape));
    CHECK_THAT(smaller, WithinRel((20.0 * 20.0 + 40.0 * 20.0) * 8.0, 1e-6));
    // The faces of the cut are named after the curves they come from.
    bool named = false;
    for (const std::string& face : document.namedBody(body).faceNames) {
        named = named || face.find("/split/") != std::string::npos;
    }
    CHECK(named);

    // Saved and opened again, it splits the same way.
    const lcad::test::TempDir directory;
    const auto path = directory.file("split-sketch.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(cut)->sketch == step);
    CHECK(loaded.document->featureError(cut).empty());

    // A line that stops inside the plate does not cut it in two.
    lcad::sketch::Sketch shortLine;
    shortLine.addLine({20.0, -10.0}, {20.0, 20.0});
    document.setSketchGeometry(step, shortLine, "Line");
    CHECK_THAT(document.featureError(cut), ContainsSubstring("does not cut the body in two"));
    document.undo();
    REQUIRE(document.featureError(cut).empty());
    document.undo();
    document.undo();
    REQUIRE(solids().first == 1);

    // A surface across the plate at y = 15: pieces 15 and 25 deep.
    const ObjectId fenceLine = document.addSketch(
        "Fence", lcad::kernel::makePlane({0.0, 0.0, -10.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch across;
    across.addLine({-10.0, 15.0}, {70.0, 15.0});
    document.setSketchGeometry(fenceLine, across, "Line");
    Feature fence;
    fence.kind = FeatureKind::SurfacePull;
    fence.sketch = fenceLine;
    fence.distance = 30.0;
    const ObjectId sheet = document.findFeature(document.addFeature(fence))->body;
    Feature withSurface;
    withSurface.kind = FeatureKind::SplitBody;
    withSurface.body = body;
    withSurface.tools = {sheet};
    const ObjectId parted = document.addFeature(withSurface);
    REQUIRE(document.featureError(parted).empty());
    CHECK(solids().first == 2);
    CHECK_THAT(solids().second, WithinRel(whole, 1e-6));
    // The surface is still there, to split something else with.
    CHECK_FALSE(document.findBody(sheet)->shape.isNull());

    saveDocument(document, path);
    const LoadedDocument again = loadDocument(path);
    CHECK(again.warnings.empty());
    CHECK(again.document->findFeature(parted)->tools == withSurface.tools);
    CHECK(again.document->featureError(parted).empty());

    // A body cannot split itself.
    withSurface.tools = {body};
    document.changeFeature(parted, withSurface);
    CHECK_THAT(document.featureError(parted), ContainsSubstring("itself"));
}

TEST_CASE("A web of walls across a tray, carried on to its sides", "[document][feature]") {
    Document document;
    // A tray: a block 100 by 60 by 30, with a pocket 27 deep leaving walls 3 thick.
    const ObjectId blockSketch = document.addSketch("Block", lcad::kernel::planeXY());
    lcad::sketch::Sketch block;
    lcad::sketch::addRectangle(block, {0.0, 0.0}, {100.0, 60.0});
    document.setSketchGeometry(blockSketch, block, "Draw");
    const ObjectId body =
        document.findFeature(document.addFeature(pullOf(blockSketch, 30.0)))->body;
    lcad::kernel::Plane rim = lcad::kernel::planeXY();
    rim.origin = {0.0, 0.0, 30.0};
    const ObjectId pocketSketch = document.addSketch("Pocket", rim);
    lcad::sketch::Sketch pocket;
    lcad::sketch::addRectangle(pocket, {3.0, 3.0}, {97.0, 57.0});
    document.setSketchGeometry(pocketSketch, pocket, "Draw");
    const ObjectId cut = document.addFeature(pullOf(pocketSketch, -27.0, Operation::Cut, body));
    REQUIRE(document.featureError(cut).empty());
    const double before = lcad::kernel::volume(document.findBody(body)->shape);
    REQUIRE_THAT(before, WithinRel(100.0 * 60.0 * 30.0 - 94.0 * 54.0 * 27.0, 1e-9));

    // On the plane of the rim, two lines across the hollow, short of its sides.
    const ObjectId linesSketch = document.addSketch("Web", rim);
    lcad::sketch::Sketch lines;
    lines.addLine({20.0, 30.0}, {80.0, 30.0});
    lines.addLine({50.0, 10.0}, {50.0, 50.0});
    document.setSketchGeometry(linesSketch, lines, "Lines");
    Feature web;
    web.kind = FeatureKind::Web;
    web.body = body;
    web.sketch = linesSketch;
    web.size = 2.0;
    web.distance = 20.0;
    const ObjectId added = document.addFeature(web);
    REQUIRE(document.featureError(added).empty());
    // Down into the hollow, from side to side.
    const double walls = 94.0 * 2.0 * 20.0 + 54.0 * 2.0 * 20.0 - 2.0 * 2.0 * 20.0;
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(before + walls, 1e-6));
    CHECK(lcad::kernel::countTopology(document.findBody(body)->shape).solids == 1);
    CHECK(sketchesOf(*document.findFeature(added)) == std::vector<ObjectId>{linesSketch});

    // Saved and opened again, it is the same web.
    const lcad::test::TempDir directory;
    const auto path = directory.file("web.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    REQUIRE(loaded.document->findFeature(added) != nullptr);
    CHECK(*loaded.document->findFeature(added) == *document.findFeature(added));
    CHECK(loaded.document->featureError(added).empty());

    // Flipped, the walls stand up out of the hollow, over nothing: they reach no body.
    web.flipped = true;
    document.changeFeature(added, web);
    CHECK_THAT(document.featureError(added), ContainsSubstring("does not reach the body"));
    saveDocument(document, path);
    CHECK(loadDocument(path).document->findFeature(added)->flipped);
    // No depth is no web.
    web.flipped = false;
    web.distance = 0.0;
    document.changeFeature(added, web);
    CHECK_THAT(document.featureError(added), ContainsSubstring("depth"));
}

TEST_CASE("A rib fills from a line of a sketch to a body", "[document][feature]") {
    Document document;
    // An L: a base 40 by 20 by 5, and a wall 5 thick and 40 high at x = 0.
    const ObjectId baseSketch = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch base;
    lcad::sketch::addRectangle(base, {0.0, 0.0}, {40.0, 20.0});
    document.setSketchGeometry(baseSketch, base, "Draw");
    const ObjectId body = document.findFeature(document.addFeature(pullOf(baseSketch, 5.0)))->body;
    const ObjectId wallSketch = document.addSketch("Wall", lcad::kernel::planeXY());
    lcad::sketch::Sketch wall;
    lcad::sketch::addRectangle(wall, {0.0, 0.0}, {5.0, 20.0});
    document.setSketchGeometry(wallSketch, wall, "Draw");
    document.addFeature(pullOf(wallSketch, 40.0, Operation::Join, body));
    const double before = lcad::kernel::volume(document.findBody(body)->shape);

    // On the plane through the middle, y = 10, its sketch's y up: a line across the corner.
    const ObjectId lineSketch = document.addSketch(
        "Rib", lcad::kernel::makePlane({0.0, 10.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch line;
    line.addLine({5.0, 30.0}, {30.0, 5.0});
    document.setSketchGeometry(lineSketch, line, "Line");
    Feature rib;
    rib.kind = FeatureKind::Rib;
    rib.body = body;
    rib.sketch = lineSketch;
    rib.size = 4.0;
    const ObjectId added = document.addFeature(rib);
    REQUIRE(document.featureError(added).empty());
    CHECK(document.findFeature(added)->body == body);
    // A triangle 25 by 25, 4 thick, joined to the L.
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(before + 25.0 * 25.0 / 2.0 * 4.0, 1e-6));
    CHECK(lcad::kernel::countTopology(document.findBody(body)->shape).solids == 1);
    CHECK(sketchesOf(*document.findFeature(added)) == std::vector<ObjectId>{lineSketch});

    // Saved and opened again, it is the same rib.
    const lcad::test::TempDir directory;
    const auto path = directory.file("rib.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    const Feature* again = loaded.document->findFeature(added);
    REQUIRE(again != nullptr);
    CHECK(again->kind == FeatureKind::Rib);
    CHECK(again->sketch == lineSketch);
    CHECK(again->size == 4.0);
    CHECK(loaded.document->featureError(added).empty());

    // Flipped, it runs away from the body, and reaches nothing.
    rib.flipped = true;
    document.changeFeature(added, rib);
    CHECK_THAT(document.featureError(added), ContainsSubstring("does not reach the body"));
    saveDocument(document, path);
    CHECK(loadDocument(path).document->findFeature(added)->flipped);
    // No thickness is no rib.
    rib.flipped = false;
    rib.size = 0.0;
    document.changeFeature(added, rib);
    CHECK_FALSE(document.featureError(added).empty());
}

TEST_CASE("A face split in two, and half of it drafted", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    const double whole = 60.0 * 40.0 * 8.0;
    // A parting line halfway up: a plane 4 above the XY plane.
    Feature parting;
    parting.kind = FeatureKind::Plane;
    parting.reference = "XY";
    parting.distance = 4.0;
    const ObjectId plane = document.addFeature(parting);
    // And a line across the top at x = 20.
    const ObjectId across = document.addSketch("Across", lcad::kernel::planeXY());
    lcad::sketch::Sketch line;
    line.addLine({20.0, -10.0}, {20.0, 50.0});
    document.setSketchGeometry(across, line, "Line");
    // The faces of the plate facing `way`, by name, lowest first.
    const auto facing = [&document, body](const lcad::kernel::Vector& way) {
        const lcad::kernel::NamedShape named = document.namedBody(body);
        std::vector<std::pair<double, std::string>> found;
        for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
            const lcad::kernel::Shape face = lcad::kernel::subShape(
                named.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i));
            const auto flat = lcad::kernel::planeOfFace(face);
            if (flat.has_value() &&
                flat->normal.x * way.x + flat->normal.y * way.y + flat->normal.z * way.z > 0.999) {
                found.emplace_back(lcad::kernel::boundingBox(face)->min.z, named.faceNames[i]);
            }
        }
        std::sort(found.begin(), found.end());
        std::vector<std::string> names;
        for (const auto& [z, name] : found) {
            names.push_back(name);
        }
        return names;
    };
    const std::vector<std::string> front = facing({0.0, -1.0, 0.0});
    REQUIRE(front.size() == 1);

    // The front split along the parting line: still one solid, the same size.
    Feature split;
    split.kind = FeatureKind::SplitFace;
    split.body = body;
    split.faces = front;
    split.reference = "plane:" + std::to_string(plane.value);
    const ObjectId divided = document.addFeature(split);
    REQUIRE(document.featureError(divided).empty());
    CHECK(lcad::kernel::countTopology(document.findBody(body)->shape).solids == 1);
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape), WithinRel(whole, 1e-9));
    const std::vector<std::string> halves = facing({0.0, -1.0, 0.0});
    REQUIRE(halves.size() == 2);

    // The upper half drafted 5 degrees about the parting line: a wedge 4 high, 60 long.
    Feature draft;
    draft.kind = FeatureKind::Draft;
    draft.body = body;
    draft.reference = split.reference;
    draft.angle = 5.0;
    draft.faces = {halves.back()};
    const ObjectId drafted = document.addFeature(draft);
    REQUIRE(document.featureError(drafted).empty());
    const double wedge = 60.0 * 4.0 * 4.0 * std::tan(5.0 * pi / 180.0) / 2.0;
    CHECK_THAT(std::abs(lcad::kernel::volume(document.findBody(body)->shape) - whole),
               WithinRel(wedge, 1e-6));

    // Saved and opened again, it splits the same way.
    const lcad::test::TempDir directory;
    const auto file = directory.file("split-face.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(divided)->kind == FeatureKind::SplitFace);
    CHECK(loaded.document->findFeature(divided)->faces == front);
    CHECK(loaded.document->featureError(drafted).empty());
    document.undo();

    // The top split along the line of the sketch instead.
    split.faces = facing({0.0, 0.0, 1.0});
    split.reference.clear();
    split.sketch = across;
    document.changeFeature(divided, split);
    REQUIRE(document.featureError(divided).empty());
    CHECK(facing({0.0, 0.0, 1.0}).size() == 2);

    // A parting plane above the plate crosses nothing.
    split.sketch = {};
    split.reference = "plane:" + std::to_string(plane.value);
    split.faces = front;
    document.changeFeature(divided, split);
    REQUIRE(document.featureError(divided).empty());
    parting.distance = 20.0;
    document.changeFeature(plane, parting);
    CHECK_THAT(document.featureError(divided), ContainsSubstring("does not cross"));
}

TEST_CASE("The top of a plate replaced by a plane above it and below it", "[document][feature]") {
    Bracket made;
    drawOutline(made, 60.0, 40.0);
    Document& document = made.document;
    made.plate = document.addFeature(pullOf(made.outline, 8.0));
    const ObjectId body = document.findFeature(made.plate)->body;
    // The plate's top face, by name.
    std::string top;
    {
        const lcad::kernel::NamedShape named = document.namedBody(body);
        for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
            const lcad::kernel::Shape face = lcad::kernel::subShape(
                named.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i));
            const auto flat = lcad::kernel::planeOfFace(face);
            if (flat.has_value() && flat->normal.z > 0.999) {
                top = named.faceNames[i];
            }
        }
    }
    REQUIRE_FALSE(top.empty());
    // A plane 12 above the XY plane.
    Feature level;
    level.kind = FeatureKind::Plane;
    level.reference = "XY";
    level.distance = 12.0;
    const ObjectId plane = document.addFeature(level);

    // The top carried up to the plane: the plate 12 thick.
    Feature replace;
    replace.kind = FeatureKind::ReplaceFace;
    replace.body = body;
    replace.faces = {top};
    replace.reference = "plane:" + std::to_string(plane.value);
    const ObjectId replaced = document.addFeature(replace);
    REQUIRE(document.featureError(replaced).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(60.0 * 40.0 * 12.0, 1e-9));
    CHECK(lcad::kernel::countTopology(document.findBody(body)->shape).faces == 6);

    // The plane moved down into the plate: it is cut back to 5 thick.
    level.distance = 5.0;
    document.changeFeature(plane, level);
    REQUIRE(document.featureError(replaced).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(60.0 * 40.0 * 5.0, 1e-9));

    // Saved and opened again, it is the same.
    const lcad::test::TempDir directory;
    const auto file = directory.file("replace-face.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    const Feature* again = loaded.document->findFeature(replaced);
    REQUIRE(again != nullptr);
    CHECK(again->kind == FeatureKind::ReplaceFace);
    CHECK(again->faces == std::vector<std::string>{top});
    CHECK(again->reference == replace.reference);
    CHECK(loaded.document->featureError(replaced).empty());
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(body)->shape),
               WithinRel(60.0 * 40.0 * 5.0, 1e-9));

    // Below the plate the plane leaves nothing to keep.
    level.distance = -3.0;
    document.changeFeature(plane, level);
    CHECK_THAT(document.featureError(replaced), ContainsSubstring("does not reach"));
    // With no faces it has nothing to do.
    level.distance = 12.0;
    document.changeFeature(plane, level);
    replace.faces.clear();
    document.changeFeature(replaced, replace);
    CHECK_THAT(document.featureError(replaced), ContainsSubstring("no faces to replace"));
}

TEST_CASE("Combine and move bodies", "[document][feature]") {
    Document document;
    // Two plates, the second over half of the first.
    const ObjectId a = document.addSketch("A", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {0.0, 0.0}, {40.0, 20.0});
    document.setSketchGeometry(a, s, "Draw");
    const ObjectId b = document.addSketch("B", lcad::kernel::planeXY());
    lcad::sketch::Sketch t;
    lcad::sketch::addRectangle(t, {20.0, 0.0}, {60.0, 20.0});
    document.setSketchGeometry(b, t, "Draw");
    const ObjectId first = document.addFeature(pullOf(a, 10.0));
    const ObjectId second = document.addFeature(pullOf(b, 10.0));
    const ObjectId body = document.findFeature(first)->body;
    const ObjectId other = document.findFeature(second)->body;
    REQUIRE(body != other);

    // The second cut out of the first, and used up.
    Feature cut;
    cut.kind = FeatureKind::Combine;
    cut.body = body;
    cut.tools = {other};
    cut.operation = Operation::Cut;
    const ObjectId combined = document.addFeature(cut);
    CHECK(document.featureError(combined).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(20.0 * 20.0 * 10.0, 1e-9));
    CHECK(document.findBody(other)->shape.isNull());
    // It follows the tool: a narrower second plate takes less.
    lcad::sketch::Sketch narrower;
    lcad::sketch::addRectangle(narrower, {30.0, 0.0}, {60.0, 20.0});
    document.setSketchGeometry(b, narrower, "Draw");
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(30.0 * 20.0 * 10.0, 1e-9));
    document.undo();
    // Kept, the tool stays a body.
    cut = *document.findFeature(combined);
    cut.keepTools = true;
    cut.operation = Operation::Join;
    document.changeFeature(combined, cut);
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape),
               WithinRel(60.0 * 20.0 * 10.0, 1e-9));
    CHECK(!document.findBody(other)->shape.isNull());

    // Moved 100 along X and turned a quarter about Z.
    Feature move;
    move.kind = FeatureKind::MoveBody;
    move.body = other;
    move.moveX = 100.0;
    const ObjectId moved = document.addFeature(move);
    CHECK(document.featureError(moved).empty());
    auto box = lcad::kernel::boundingBox(document.findBody(other)->shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.x, WithinAbs(120.0, 1e-6));
    // A copy of it, as a body of its own, 50 up.
    Feature copy;
    copy.kind = FeatureKind::MoveBody;
    copy.copy = true;
    copy.tools = {other};
    copy.moveZ = 50.0;
    const ObjectId copied = document.addFeature(copy);
    CHECK(document.featureError(copied).empty());
    const ObjectId copyBody = document.findFeature(copied)->body;
    REQUIRE(copyBody != other);
    box = lcad::kernel::boundingBox(document.findBody(copyBody)->shape);
    REQUIRE(box.has_value());
    CHECK_THAT(box->min.z, WithinAbs(50.0, 1e-6));
    CHECK_THAT(box->min.x, WithinAbs(120.0, 1e-6));
    // Turned a quarter about the Z axis: from x 120..160 to y 120..160.
    move = *document.findFeature(moved);
    move.reference = "Z";
    move.angle = 90.0;
    document.changeFeature(moved, move);
    box = lcad::kernel::boundingBox(document.findBody(other)->shape);
    CHECK_THAT(box->min.y, WithinAbs(120.0, 1e-6));

    const lcad::test::TempDir directory;
    const auto path = directory.file("combine.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(combined)->tools == std::vector<ObjectId>{other});
    CHECK(loaded.document->findFeature(copied)->copy);
    CHECK_THAT(loaded.document->findFeature(moved)->angle, WithinAbs(90.0, 1e-12));
}

TEST_CASE("Pipes and coils and threads as features", "[document][feature]") {
    Document document;
    // A pipe along a line of 50 up from the origin.
    const ObjectId path = document.addSketch("Path", lcad::kernel::planeXZ());
    lcad::sketch::Sketch line;
    line.addLine({0.0, 0.0}, {0.0, 50.0});
    document.setSketchGeometry(path, line, "Line");
    Feature tube;
    tube.kind = FeatureKind::Pipe;
    tube.pathSketch = path;
    tube.size = 10.0;
    tube.wall = 1.0;
    const ObjectId piped = document.addFeature(tube);
    CHECK(document.featureError(piped).empty());
    const ObjectId pipeBody = document.findFeature(piped)->body;
    CHECK_THAT(lcad::kernel::volume(document.findBody(pipeBody)->shape),
               WithinRel(pi * (25.0 - 16.0) * 50.0, 1e-6));

    // A coil about the Z axis.
    Feature spring;
    spring.kind = FeatureKind::Coil;
    spring.reference = "Z";
    spring.size = 30.0;
    spring.pitch = 4.0;
    spring.turns = 3.0;
    spring.section = 2.0;
    const ObjectId coiled = document.addFeature(spring);
    CHECK(document.featureError(coiled).empty());
    // Too thick a wire for the pitch, said so.
    spring = *document.findFeature(coiled);
    spring.section = 5.0;
    document.changeFeature(coiled, spring);
    CHECK_THAT(document.featureError(coiled), ContainsSubstring("pitch"));
    document.undo();

    // A thread inside the pipe.
    std::string inside;
    for (const std::string& name : document.findBody(pipeBody)->faceNames) {
        if (name.find("/side/inside") != std::string::npos) {
            inside = name;
        }
    }
    REQUIRE(!inside.empty());
    const double before = lcad::kernel::volume(document.findBody(pipeBody)->shape);
    Feature screw;
    screw.kind = FeatureKind::Thread;
    screw.body = pipeBody;
    screw.faces = {inside};
    screw.pitch = 1.0;
    const ObjectId threaded = document.addFeature(screw);
    CHECK(document.featureError(threaded).empty());
    CHECK(lcad::kernel::volume(document.findBody(pipeBody)->shape) < before);

    const lcad::test::TempDir directory;
    const auto file = directory.file("pipe.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    CHECK_THAT(loaded.document->findFeature(piped)->wall, WithinAbs(1.0, 1e-12));
    CHECK_THAT(loaded.document->findFeature(coiled)->turns, WithinAbs(3.0, 1e-12));
    CHECK_THAT(loaded.document->findFeature(threaded)->pitch, WithinAbs(1.0, 1e-12));
}

TEST_CASE("A box made of surfaces and a thickened wall", "[document][feature]") {
    Document document;
    // A rectangle on the XY plane and the same on a plane 5 above.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {0.0, 0.0}, {20.0, 10.0});
    document.setSketchGeometry(base, s, "Draw");
    const ObjectId lid = document.addSketch(
        "Lid", lcad::kernel::makePlane({0.0, 0.0, 5.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    document.setSketchGeometry(lid, s, "Draw");

    Feature walls;
    walls.kind = FeatureKind::SurfacePull;
    walls.sketch = base;
    walls.distance = 5.0;
    const ObjectId pulled = document.addFeature(walls);
    CHECK(document.featureError(pulled).empty());
    const ObjectId sides = document.findFeature(pulled)->body;
    CHECK(document.findFeature(pulled)->name == "Surface Pull 1");
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(sides)->shape),
               WithinRel(2.0 * (20.0 + 10.0) * 5.0, 1e-9));
    CHECK_THAT(lcad::kernel::volume(document.findBody(sides)->shape), WithinAbs(0.0, 1e-9));

    Feature bottom;
    bottom.kind = FeatureKind::Patch;
    bottom.sketch = base;
    const ObjectId floor = document.findFeature(document.addFeature(bottom))->body;
    Feature top = bottom;
    top.sketch = lid;
    const ObjectId cap = document.findFeature(document.addFeature(top))->body;

    // Sewn: a solid box, and the patches used up.
    Feature sew;
    sew.kind = FeatureKind::Stitch;
    sew.body = sides;
    sew.tools = {floor, cap};
    sew.size = 0.01;
    const ObjectId sewn = document.addFeature(sew);
    CHECK(document.featureError(sewn).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(sides)->shape), WithinRel(1000.0, 1e-6));
    CHECK(document.findBody(floor)->shape.isNull());
    // It follows the sides: taller than the lid, they no longer close, and it is a surface.
    walls = *document.findFeature(pulled);
    walls.distance = 8.0;
    document.changeFeature(pulled, walls);
    CHECK(document.featureError(sewn).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(sides)->shape), WithinAbs(0.0, 1e-6));
    document.undo();
    CHECK_THAT(lcad::kernel::volume(document.findBody(sides)->shape), WithinRel(1000.0, 1e-6));

    // An open wall thickened into a solid.
    const ObjectId line = document.addSketch("Line", lcad::kernel::planeXY());
    lcad::sketch::Sketch l;
    l.addLine({0.0, 30.0}, {40.0, 30.0});
    document.setSketchGeometry(line, l, "Draw");
    Feature fence;
    fence.kind = FeatureKind::SurfacePull;
    fence.sketch = line;
    fence.distance = 10.0;
    const ObjectId sheet = document.findFeature(document.addFeature(fence))->body;
    Feature thick;
    thick.kind = FeatureKind::Thicken;
    thick.body = sheet;
    thick.size = 2.0;
    const ObjectId thickened = document.addFeature(thick);
    CHECK(document.featureError(thickened).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(sheet)->shape), WithinRel(800.0, 1e-6));

    const lcad::test::TempDir directory;
    const auto path = directory.file("surfaces.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(sewn)->tools == sew.tools);
    CHECK_THAT(lcad::kernel::volume(loaded.document->findBody(sides)->shape),
               WithinRel(1000.0, 1e-6));
}

TEST_CASE("A body scaled about its middle", "[document][feature]") {
    Bracket made;
    drawOutline(made, 20.0, 10.0);
    Document& document = made.document;
    const ObjectId plate = document.addFeature(pullOf(made.outline, 10.0));
    const ObjectId body = document.findFeature(plate)->body;
    Feature grow;
    grow.kind = FeatureKind::MoveBody;
    grow.body = body;
    grow.scale = 2.0;
    const ObjectId grown = document.addFeature(grow);
    CHECK(document.featureError(grown).empty());
    CHECK_THAT(lcad::kernel::volume(document.findBody(body)->shape), WithinRel(8.0 * 2000.0, 1e-9));
    // About its middle: it still is where it was.
    const auto box = lcad::kernel::boundingBox(document.findBody(body)->shape);
    REQUIRE(box.has_value());
    CHECK_THAT((box->min.x + box->max.x) / 2.0, WithinAbs(10.0, 1e-9));
    CHECK_THAT(box->max.x - box->min.x, WithinAbs(40.0, 1e-9));
    grow = *document.findFeature(grown);
    grow.scale = 0.0;
    document.changeFeature(grown, grow);
    CHECK_THAT(document.featureError(grown), ContainsSubstring("scale"));
    document.undo();

    const lcad::test::TempDir directory;
    const auto path = directory.file("scale.lcad");
    saveDocument(document, path);
    CHECK_THAT(loadDocument(path).document->findFeature(grown)->scale, WithinAbs(2.0, 1e-12));
}

TEST_CASE("A surface offset from another", "[document][feature]") {
    Document document;
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    lcad::sketch::addRectangle(s, {0.0, 0.0}, {20.0, 10.0});
    document.setSketchGeometry(base, s, "Draw");
    Feature fill;
    fill.kind = FeatureKind::Patch;
    fill.sketch = base;
    const ObjectId sheet = document.findFeature(document.addFeature(fill))->body;
    Feature offset;
    offset.kind = FeatureKind::OffsetSurface;
    offset.tools = {sheet};
    offset.size = 5.0;
    const ObjectId made = document.addFeature(offset);
    CHECK(document.featureError(made).empty());
    const ObjectId copy = document.findFeature(made)->body;
    REQUIRE(copy != sheet);
    CHECK(!document.findBody(sheet)->shape.isNull());
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(copy)->shape), WithinRel(200.0, 1e-9));
    const auto box = lcad::kernel::boundingBox(document.findBody(copy)->shape);
    REQUIRE(box.has_value());
    CHECK_THAT(std::abs(box->min.z), WithinAbs(5.0, 1e-6));
    CHECK_THAT(box->max.z - box->min.z, WithinAbs(0.0, 1e-6));
}

TEST_CASE("Surfaces lofted and swept from the curves of sketches", "[document][feature]") {
    Document document;
    // A line along X at the bottom, and one 20 above it: a flat sheet 20 by 20 between.
    const auto lineAt = [&document](double height, const std::string& name) {
        const ObjectId id = document.addSketch(
            name, lcad::kernel::makePlane({0.0, 0.0, height}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
        lcad::sketch::Sketch s;
        s.addLine({0.0, 0.0}, {20.0, 0.0});
        document.setSketchGeometry(id, s, "Line");
        return id;
    };
    const ObjectId bottom = lineAt(0.0, "Bottom");
    const ObjectId middle = lineAt(10.0, "Middle");
    const ObjectId top = lineAt(20.0, "Top");
    Feature loft;
    loft.kind = FeatureKind::SurfaceLoft;
    loft.sketch = bottom;
    loft.sections = {LoftSection{top, {}, {}, {}}};
    const ObjectId lofted = document.addFeature(loft);
    REQUIRE(document.featureError(lofted).empty());
    const ObjectId sheet = document.findFeature(lofted)->body;
    CHECK(lcad::kernel::countTopology(document.findBody(sheet)->shape).solids == 0);
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(sheet)->shape), WithinRel(400.0, 1e-6));
    // Through the middle one too, in order.
    loft.sections = {LoftSection{middle, {}, {}, {}}, LoftSection{top, {}, {}, {}}};
    document.changeFeature(lofted, loft);
    REQUIRE(document.featureError(lofted).empty());
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(sheet)->shape), WithinRel(400.0, 1e-4));
    CHECK(sketchesOf(*document.findFeature(lofted)) == std::vector<ObjectId>{bottom, middle, top});

    // A line along X swept 30 along Y: a sheet 20 by 30.
    const ObjectId along = document.addSketch("Along", lcad::kernel::planeXY());
    lcad::sketch::Sketch path;
    path.addLine({0.0, 0.0}, {0.0, 30.0});
    document.setSketchGeometry(along, path, "Line");
    Feature sweep;
    sweep.kind = FeatureKind::SurfaceSweep;
    sweep.sketch = bottom;
    sweep.pathSketch = along;
    const ObjectId swept = document.addFeature(sweep);
    REQUIRE(document.featureError(swept).empty());
    const ObjectId sweptBody = document.findFeature(swept)->body;
    CHECK(sweptBody != sheet);
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(sweptBody)->shape),
               WithinRel(600.0, 1e-6));

    // Saved and opened again, both are the same.
    const lcad::test::TempDir directory;
    const auto file = directory.file("surfaces.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(lofted)->sections == loft.sections);
    CHECK(loaded.document->findFeature(swept)->pathSketch == along);
    CHECK(loaded.document->featureError(lofted).empty());
    CHECK(loaded.document->featureError(swept).empty());

    // A circle at the top does not go with open lines.
    lcad::sketch::Sketch ring;
    ring.addCircle({10.0, 0.0}, 5.0);
    document.setSketchGeometry(top, ring, "Circle");
    CHECK_THAT(document.featureError(lofted), ContainsSubstring("all open or all closed"));
    // A sweep along its own curves is no sweep.
    sweep.pathSketch = bottom;
    document.changeFeature(swept, sweep);
    CHECK_THAT(document.featureError(swept), ContainsSubstring("another sketch"));
    // Given its path back, it sweeps again.
    sweep.pathSketch = along;
    document.changeFeature(swept, sweep);
    REQUIRE(document.featureError(swept).empty());
}

TEST_CASE("A surface extended past an edge, and the edge gone", "[document][feature]") {
    Document document;
    // A wall 20 long and 10 high along X.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    s.addLine({0.0, 0.0}, {20.0, 0.0});
    document.setSketchGeometry(base, s, "Line");
    Feature pull;
    pull.kind = FeatureKind::SurfacePull;
    pull.sketch = base;
    pull.distance = 10.0;
    const ObjectId pulled = document.addFeature(pull);
    const ObjectId wall = document.findFeature(pulled)->body;
    // Its top edge, by name.
    const auto topEdge = [&document, wall] {
        const lcad::kernel::NamedShape named = document.namedBody(wall);
        const std::vector<std::string> names = lcad::kernel::edgeNames(named);
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto box = lcad::kernel::boundingBox(lcad::kernel::subShape(
                named.shape, lcad::kernel::SubShapeKind::Edge, static_cast<int>(i)));
            if (box.has_value() && box->min.z > 9.999) {
                return names[i];
            }
        }
        return std::string();
    };
    const std::string top = topEdge();
    REQUIRE_FALSE(top.empty());
    const auto area = [&document, wall] {
        return lcad::kernel::surfaceArea(document.findBody(wall)->shape);
    };

    // Carried on 5 up: 20 by 15, still one face.
    Feature extend;
    extend.kind = FeatureKind::ExtendSurface;
    extend.body = wall;
    extend.edges = {top};
    extend.distance = 5.0;
    const ObjectId extended = document.addFeature(extend);
    REQUIRE(document.featureError(extended).empty());
    CHECK_THAT(area(), WithinRel(300.0, 1e-9));
    CHECK(lcad::kernel::countTopology(document.findBody(wall)->shape).faces == 1);

    const lcad::test::TempDir directory;
    const auto file = directory.file("extend.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    const Feature* again = loaded.document->findFeature(extended);
    REQUIRE(again != nullptr);
    CHECK(again->kind == FeatureKind::ExtendSurface);
    CHECK(again->edges == std::vector<std::string>{top});
    CHECK(again->distance == 5.0);
    CHECK(loaded.document->featureError(extended).empty());

    // No distance is an error; so is an edge that is gone.
    extend.distance = 0.0;
    document.changeFeature(extended, extend);
    CHECK_THAT(document.featureError(extended), ContainsSubstring("more than zero"));
    extend.distance = 5.0;
    extend.edges = {"no such edge"};
    document.changeFeature(extended, extend);
    CHECK_THAT(document.featureError(extended), ContainsSubstring("no longer exists"));
}

TEST_CASE("A tube's ends filled, flat and then smooth", "[document][feature]") {
    Document document;
    // A tube 10 round and 20 high, open at both ends.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    s.addCircle({0.0, 0.0}, 10.0);
    document.setSketchGeometry(base, s, "Circle");
    Feature pull;
    pull.kind = FeatureKind::SurfacePull;
    pull.sketch = base;
    pull.distance = 20.0;
    const ObjectId tube = document.findFeature(document.addFeature(pull))->body;
    // The names of its rims.
    std::vector<std::string> rims;
    {
        const lcad::kernel::NamedShape named = document.namedBody(tube);
        const std::vector<std::string> names = lcad::kernel::edgeNames(named);
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto box = lcad::kernel::boundingBox(lcad::kernel::subShape(
                named.shape, lcad::kernel::SubShapeKind::Edge, static_cast<int>(i)));
            if (box.has_value() && box->max.z - box->min.z < 1e-6) {
                rims.push_back(names[i]);
            }
        }
    }
    REQUIRE(rims.size() == 2);

    // Both filled flat: a solid can.
    Feature fill;
    fill.kind = FeatureKind::FillSurface;
    fill.body = tube;
    fill.edges = rims;
    const ObjectId filled = document.addFeature(fill);
    REQUIRE(document.featureError(filled).empty());
    CHECK(lcad::kernel::countTopology(document.findBody(tube)->shape).solids == 1);
    CHECK_THAT(lcad::kernel::volume(document.findBody(tube)->shape),
               WithinRel(pi * 100.0 * 20.0, 1e-6));

    // One rim only: still open. Then smooth with the tube, which is saved with it.
    fill.edges = {rims.front()};
    document.changeFeature(filled, fill);
    REQUIRE(document.featureError(filled).empty());
    CHECK(lcad::kernel::countTopology(document.findBody(tube)->shape).solids == 0);
    fill.tangent = true;
    document.changeFeature(filled, fill);

    const lcad::test::TempDir directory;
    const auto file = directory.file("fill.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    const Feature* again = loaded.document->findFeature(filled);
    REQUIRE(again != nullptr);
    CHECK(again->kind == FeatureKind::FillSurface);
    CHECK(again->tangent);
    CHECK(again->edges == fill.edges);

    // An edge that is gone.
    fill.edges = {"no such edge"};
    document.changeFeature(filled, fill);
    CHECK_THAT(document.featureError(filled), ContainsSubstring("no longer exists"));
}

TEST_CASE("A surface trimmed by a plane and by a sketch", "[document][feature]") {
    Document document;
    // A wall 20 long and 10 high along X, a plane 5 along from the YZ plane, and a line across
    // the wall at x = 12.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s;
    s.addLine({0.0, 0.0}, {20.0, 0.0});
    document.setSketchGeometry(base, s, "Line");
    Feature pull;
    pull.kind = FeatureKind::SurfacePull;
    pull.sketch = base;
    pull.distance = 10.0;
    const ObjectId wall = document.findFeature(document.addFeature(pull))->body;
    Feature offset;
    offset.kind = FeatureKind::Plane;
    offset.reference = "YZ";
    offset.distance = 5.0;
    const ObjectId plane = document.addFeature(offset);
    const ObjectId across = document.addSketch("Across", lcad::kernel::planeXY());
    lcad::sketch::Sketch line;
    line.addLine({12.0, -5.0}, {12.0, 5.0});
    document.setSketchGeometry(across, line, "Line");
    const auto area = [&document, wall] {
        return lcad::kernel::surfaceArea(document.findBody(wall)->shape);
    };

    // Trimmed by the plane: what is on the side it faces, past x = 5, is kept.
    Feature trim;
    trim.kind = FeatureKind::TrimSurface;
    trim.body = wall;
    trim.reference = "plane:" + std::to_string(plane.value);
    const ObjectId trimmed = document.addFeature(trim);
    REQUIRE(document.featureError(trimmed).empty());
    CHECK_THAT(area(), WithinRel(150.0, 1e-6));
    CHECK(lcad::kernel::boundingBox(document.findBody(wall)->shape)->min.x > 4.9);
    trim.flipped = true;
    document.changeFeature(trimmed, trim);
    CHECK_THAT(area(), WithinRel(50.0, 1e-6));

    const lcad::test::TempDir directory;
    const auto file = directory.file("trim.lcad");
    saveDocument(document, file);
    const LoadedDocument loaded = loadDocument(file);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(trimmed)->flipped);
    CHECK(loaded.document->findFeature(trimmed)->reference == trim.reference);
    CHECK(loaded.document->featureError(trimmed).empty());

    // Trimmed along the line of the sketch instead: one side or the other, 12 or 8 long.
    trim.reference.clear();
    trim.sketch = across;
    trim.flipped = false;
    document.changeFeature(trimmed, trim);
    REQUIRE(document.featureError(trimmed).empty());
    const double one = area();
    trim.flipped = true;
    document.changeFeature(trimmed, trim);
    REQUIRE(document.featureError(trimmed).empty());
    CHECK_THAT(one + area(), WithinRel(200.0, 1e-6));
    CHECK_THAT(std::min(one, area()), WithinRel(80.0, 1e-6));

    // A solid is not trimmed.
    const ObjectId square = document.addSketch("Square", lcad::kernel::planeXY());
    lcad::sketch::Sketch box;
    lcad::sketch::addRectangle(box, {30.0, 0.0}, {40.0, 10.0});
    document.setSketchGeometry(square, box, "Rectangle");
    const ObjectId block = document.findFeature(document.addFeature(pullOf(square, 5.0)))->body;
    trim.body = block;
    trim.sketch = {};
    trim.reference = "XZ";
    CHECK_THAT(document.featureError(document.addFeature(trim)), ContainsSubstring("solid"));
}

TEST_CASE("Open curves turned into a surface", "[document][feature]") {
    Document document;
    // A line 10 out from the Z axis, 20 long, on the XZ plane.
    const ObjectId profile = document.addSketch("Profile", lcad::kernel::planeXZ());
    lcad::sketch::Sketch s;
    s.addLine({10.0, 0.0}, {10.0, 20.0});
    const lcad::sketch::EntityId axis = s.addLine({0.0, -5.0}, {0.0, 25.0});
    document.setSketchGeometry(profile, s, "Draw");
    Feature turn;
    turn.kind = FeatureKind::SurfaceRevolve;
    turn.sketch = profile;
    turn.axis = axis;
    turn.angle = 360.0;
    const ObjectId made = document.addFeature(turn);
    CHECK(document.featureError(made).empty());
    const ObjectId body = document.findFeature(made)->body;
    // A cylinder's side, without the axis line turned into anything.
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(body)->shape),
               WithinRel(2.0 * pi * 10.0 * 20.0, 1e-6));
    // Half a turn, about the Z axis of the model instead.
    turn = *document.findFeature(made);
    turn.axis = 0;
    turn.reference = "Z";
    turn.angle = 180.0;
    document.changeFeature(made, turn);
    CHECK(document.featureError(made).empty());
    // The line drawn on the axis turns into nothing, as it lies on it: half the cylinder.
    CHECK_THAT(lcad::kernel::surfaceArea(document.findBody(body)->shape),
               WithinRel(pi * 10.0 * 20.0, 1e-6));

    const lcad::test::TempDir directory;
    const auto path = directory.file("vase.lcad");
    saveDocument(document, path);
    const LoadedDocument loaded = loadDocument(path);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.document->findFeature(made)->reference == "Z");
}
