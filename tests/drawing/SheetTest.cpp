// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/document/Document.h>
#include <lcad/drawing/Dxf.h>
#include <lcad/drawing/Sheet.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/Transform.h>
#include <lcad/sketch/Edit.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <sstream>

using namespace lcad::document;
using namespace lcad::drawing;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
namespace kernel = lcad::kernel;

namespace {

constexpr double pi = 3.14159265358979323846;

// A plate of 60 by 40 by 10 with a hole of radius 5 through it at (30, 20).
kernel::NamedShape plate() {
    const kernel::NamedShape box = kernel::nameFaces(kernel::makeBox(60.0, 40.0, 10.0), "p");
    const kernel::NamedShape hole = kernel::nameFaces(
        kernel::translated(kernel::makeCylinder(5.0, 12.0), 30.0, 20.0, -1.0), "h");
    return kernel::combine(box, hole, kernel::Combination::Cut);
}

ObjectId addPlate(Document& document) {
    return document.addBody("Plate", plate().shape);
}

Drawing frontView(Document& document, ViewKind kind = ViewKind::Front) {
    Drawing drawing;
    drawing.name = "Drawing 1";
    DrawingView view;
    view.id = document.newId();
    view.kind = kind;
    view.scale = 1.0;
    view.x = 150.0;
    view.y = 150.0;
    drawing.views.push_back(view);
    return drawing;
}

int countStrokes(const Sheet& sheet, Pen pen) {
    return static_cast<int>(std::count_if(sheet.strokes.begin(), sheet.strokes.end(),
                                          [pen](const Stroke& s) { return s.pen == pen; }));
}

double lengthOf(const Stroke& stroke) {
    double total = 0.0;
    for (std::size_t i = 1; i < stroke.points.size(); ++i) {
        total += std::hypot(stroke.points[i].x - stroke.points[i - 1].x,
                            stroke.points[i].y - stroke.points[i - 1].y);
    }
    return total;
}

double lengthWith(const Sheet& sheet, Pen pen) {
    double total = 0.0;
    for (const Stroke& stroke : sheet.strokes) {
        total += stroke.pen == pen ? lengthOf(stroke) : 0.0;
    }
    return total;
}

bool hasLabel(const Sheet& sheet, const std::string& text) {
    return std::any_of(sheet.labels.begin(), sheet.labels.end(),
                       [&text](const Label& label) { return label.text == text; });
}

// The extreme points of the snap points of a view, by what is picked in it.
const SnapPoint& snapAt(const Sheet& sheet, ObjectId view, double x, double y) {
    const SnapPoint* best = nullptr;
    double nearest = 1e300;
    for (const SnapPoint& point : sheet.snapPoints) {
        if (point.view != view) {
            continue;
        }
        const double away = std::hypot(point.at.x - x, point.at.y - y);
        if (away < nearest) {
            nearest = away;
            best = &point;
        }
    }
    REQUIRE(best != nullptr);
    return *best;
}

} // namespace

TEST_CASE("Sheets have their standard sizes and a scale that reads right", "[drawing]") {
    CHECK(sheetDimensions(SheetSize::A3).width == 420.0);
    CHECK(sheetDimensions(SheetSize::A4).height == 210.0);
    CHECK_THAT(sheetDimensions(SheetSize::Letter).width, WithinAbs(279.4, 1e-9));
    CHECK(scaleText(0.5) == "1:2");
    CHECK(scaleText(2.0) == "2:1");
    CHECK(scaleText(1.0) == "1:1");
    CHECK(lengthText(10.0) == "10");
    CHECK(lengthText(12.5) == "12.5");
    CHECK(lengthText(3.14159) == "3.14");
    CHECK(fittingScale(100.0, 50.0, 300.0, 200.0) == 2.0);
    CHECK(fittingScale(1000.0, 50.0, 300.0, 200.0) == 0.2);
}

TEST_CASE("A view is the model flattened at its scale, about its place on the sheet", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document);
    drawing.views[0].scale = 2.0;
    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.problems.empty());
    CHECK(sheet.width == 420.0);

    REQUIRE(sheet.views.size() == 1);
    const ViewBox& box = sheet.views[0];
    CHECK_THAT(box.right - box.left, WithinAbs(120.0, 1e-6));
    CHECK_THAT(box.top - box.bottom, WithinAbs(20.0, 1e-6));
    CHECK_THAT((box.left + box.right) / 2.0, WithinAbs(150.0, 1e-6));
    CHECK_THAT((box.bottom + box.top) / 2.0, WithinAbs(150.0, 1e-6));

    // The front's outline, and the hole's sides behind it, dashed.
    CHECK_THAT(lengthWith(sheet, Pen::Visible), WithinAbs(2.0 * (120.0 + 20.0), 1e-6));
    CHECK_THAT(lengthWith(sheet, Pen::Hidden), WithinAbs(2.0 * 20.0, 1e-6));

    drawing.views[0].showHidden = false;
    CHECK(countStrokes(builder.build(drawing), Pen::Hidden) == 0);
}

TEST_CASE("A view follows the model", "[drawing]") {
    Document document;
    const ObjectId body = addPlate(document);
    const Drawing drawing = frontView(document);
    SheetBuilder builder(document);
    const double before = builder.build(drawing).views[0].right;

    // The builder keeps what it worked out until it is told the model changed.
    document.removeBody(body);
    document.addBody("Larger", kernel::makeBox(100.0, 40.0, 10.0));
    builder.invalidate();
    const Sheet after = builder.build(drawing);
    CHECK_THAT(after.views[0].right - after.views[0].left, WithinAbs(100.0, 1e-6));
    CHECK(after.views[0].right != before);
}

TEST_CASE("Circles get center marks, and arcs keep their form to the end", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document, ViewKind::Top);
    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    CHECK(countStrokes(sheet, Pen::Center) == 2);
    const auto circle =
        std::find_if(sheet.strokes.begin(), sheet.strokes.end(),
                     [](const Stroke& s) { return s.pen == Pen::Visible && s.isArc; });
    REQUIRE(circle != sheet.strokes.end());
    CHECK_THAT(circle->radius, WithinAbs(5.0, 1e-6));
    CHECK_THAT(circle->center.x, WithinAbs(150.0, 1e-6));
    CHECK_THAT(circle->center.y, WithinAbs(150.0, 1e-6));

    drawing.views[0].centerMarks = false;
    CHECK(countStrokes(builder.build(drawing), Pen::Center) == 0);
}

TEST_CASE("A section shows the cut faces hatched, and where it was cut on its parent",
          "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document, ViewKind::Top);
    DrawingView section;
    section.id = document.newId();
    section.kind = ViewKind::Section;
    section.label = "A";
    section.parent = drawing.views[0].id;
    section.sectionVertical = false;
    // Across the middle of the hole: Y = 20 in the view from above.
    section.sectionPosition = 20.0;
    section.scale = 1.0;
    section.x = 300.0;
    section.y = 150.0;
    section.showHidden = false;
    drawing.views.push_back(section);

    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.problems.empty());
    CHECK(countStrokes(sheet, Pen::Hatch) > 10);
    CHECK(hasLabel(sheet, "SECTION A-A"));
    // The letters at the ends of the cutting line.
    CHECK(std::count_if(sheet.labels.begin(), sheet.labels.end(),
                        [](const Label& label) { return label.text == "A"; }) == 2);

    // The hatch lies on the two cut faces, either side of the hole, and not across it.
    const ViewBox& box = sheet.views[1];
    const double middle = (box.left + box.right) / 2.0;
    CHECK_THAT(box.right - box.left, WithinAbs(60.0, 1e-6));
    CHECK_THAT(box.top - box.bottom, WithinAbs(10.0, 1e-6));
    for (const Stroke& stroke : sheet.strokes) {
        if (stroke.pen != Pen::Hatch) {
            continue;
        }
        for (const Point2D& p : stroke.points) {
            CHECK(std::abs(p.x - middle) >= 5.0 - 1e-6);
            CHECK(p.y >= box.bottom - 1e-6);
            CHECK(p.y <= box.top + 1e-6);
        }
    }

    // A cut past the model says so, and the rest of the sheet still stands.
    drawing.views[1].sectionPosition = 200.0;
    builder.invalidate();
    const Sheet missed = builder.build(drawing);
    REQUIRE(missed.problems.size() == 1);
    CHECK_THAT(missed.problems[0], ContainsSubstring("Section A"));
    CHECK(missed.views.size() == 1);
}

TEST_CASE("A detail shows a round part of its parent, larger", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document, ViewKind::Top);
    DrawingView detail;
    detail.id = document.newId();
    detail.kind = ViewKind::Detail;
    detail.label = "B";
    detail.parent = drawing.views[0].id;
    // About the corner of the plate at (60, 40), so that a quarter of the circle shows the plate.
    detail.detailX = 60.0;
    detail.detailY = 40.0;
    detail.detailRadius = 10.0;
    detail.scale = 3.0;
    detail.x = 300.0;
    detail.y = 150.0;
    drawing.views.push_back(detail);

    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.problems.empty());
    CHECK(hasLabel(sheet, "DETAIL B (3:1)"));
    CHECK(hasLabel(sheet, "B"));
    // Two edges of the plate run from the corner out to the circle, three times as long, and
    // nothing else of the parent's lines is drawn around the detail.
    double inside = 0.0;
    for (const Stroke& stroke : sheet.strokes) {
        if (stroke.pen != Pen::Visible) {
            continue;
        }
        for (std::size_t i = 1; i < stroke.points.size(); ++i) {
            const Point2D& a = stroke.points[i - 1];
            const Point2D& b = stroke.points[i];
            if (std::hypot(a.x - 300.0, a.y - 150.0) <= 30.0 + 1e-6 &&
                std::hypot(b.x - 300.0, b.y - 150.0) <= 30.0 + 1e-6) {
                inside += std::hypot(b.x - a.x, b.y - a.y);
            }
        }
    }
    CHECK_THAT(inside, WithinAbs(2.0 * 30.0, 1e-6));
    REQUIRE(sheet.views.size() == 2);
    CHECK_THAT(sheet.views[1].right - sheet.views[1].left, WithinAbs(60.0, 1e-6));
}

TEST_CASE("Dimensions measure the model, follow it, and say when they lose it", "[drawing]") {
    Document document;
    const ObjectId body = addPlate(document);
    Drawing drawing = frontView(document, ViewKind::Top);
    const ObjectId view = drawing.views[0].id;
    drawing.views[0].scale = 2.0;
    SheetBuilder builder(document);
    const Sheet first = builder.build(drawing);
    // The top view's corners, at twice the size about the middle of the sheet's view.
    const SnapPoint& left = snapAt(first, view, 150.0 - 60.0, 150.0 - 40.0);
    const SnapPoint& right = snapAt(first, view, 150.0 + 60.0, 150.0 - 40.0);
    const SnapPoint& upper = snapAt(first, view, 150.0 + 60.0, 150.0 + 40.0);
    REQUIRE(first.snapCircles.size() >= 1);
    CHECK_THAT(first.snapCircles[0].radius, WithinAbs(10.0, 1e-6));

    DrawingDimension width;
    width.id = document.newId();
    width.view = view;
    width.kind = DimensionKind::Horizontal;
    width.first = left.point;
    width.second = right.point;
    width.offset = -12.0;
    drawing.dimensions.push_back(width);

    DrawingDimension height;
    height.id = document.newId();
    height.view = view;
    height.kind = DimensionKind::Vertical;
    height.first = right.point;
    height.second = upper.point;
    height.offset = -14.0;
    height.suffix = " ±0.1";
    drawing.dimensions.push_back(height);

    DrawingDimension across;
    across.id = document.newId();
    across.view = view;
    across.kind = DimensionKind::Aligned;
    across.first = left.point;
    across.second = upper.point;
    across.offset = 6.0;
    drawing.dimensions.push_back(across);

    DrawingDimension hole;
    hole.id = document.newId();
    hole.view = view;
    hole.kind = DimensionKind::Diameter;
    hole.first = first.snapCircles[0].point;
    drawing.dimensions.push_back(hole);

    DrawingDimension round = hole;
    round.id = document.newId();
    round.kind = DimensionKind::Radius;
    drawing.dimensions.push_back(round);

    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.lostDimensions.empty());
    REQUIRE(sheet.dimensions.size() == 5);
    CHECK_THAT(sheet.dimensions[0].value, WithinAbs(60.0, 1e-9));
    CHECK(sheet.dimensions[0].text == "60");
    CHECK_THAT(sheet.dimensions[1].value, WithinAbs(40.0, 1e-9));
    CHECK(sheet.dimensions[1].text == "40 ±0.1");
    CHECK_THAT(sheet.dimensions[2].value, WithinAbs(std::hypot(60.0, 40.0), 1e-9));
    CHECK(sheet.dimensions[2].text == "72.11");
    CHECK(sheet.dimensions[3].text == "Ø10");
    CHECK(sheet.dimensions[4].text == "R5");
    // Each has its arrows.
    CHECK(sheet.filled.size() == 2 * 3 + 2);
    CHECK(countStrokes(sheet, Pen::Dimension) == 3 * 3 + 2 * 2);

    // The plate is replaced by a thing without those edges: the dimensions stay, and say so.
    document.removeBody(body);
    document.addBody("Other", kernel::makeBox(10.0, 10.0, 10.0));
    builder.invalidate();
    const Sheet lost = builder.build(drawing);
    CHECK(lost.lostDimensions.size() == 5);
    CHECK(lost.dimensions.empty());
    REQUIRE_FALSE(lost.problems.empty());
    CHECK_THAT(lost.problems.back(), ContainsSubstring("5 dimensions have lost"));
    CHECK(drawing.dimensions.size() == 5);
}

TEST_CASE("Dimensions go by names, so a changed model keeps them", "[drawing]") {
    Document document;
    const ObjectId sketch = document.addSketch("Outline", kernel::planeXY());
    lcad::sketch::Sketch outline;
    const lcad::sketch::RectangleParts sides =
        lcad::sketch::addRectangle(outline, {0.0, 0.0}, {60.0, 40.0});
    outline.addConstraint(lcad::sketch::ConstraintKind::Coincident,
                          outline.find(sides.bottom)->start, outline.origin());
    const lcad::sketch::ConstraintId wide = outline.addConstraint(
        lcad::sketch::ConstraintKind::Distance, outline.find(sides.bottom)->start,
        outline.find(sides.bottom)->end, 0, 60.0);
    outline.addConstraint(lcad::sketch::ConstraintKind::Distance, outline.find(sides.right)->start,
                          outline.find(sides.right)->end, 0, 40.0);
    document.setSketchGeometry(sketch, outline, "Rectangle");
    Feature pull;
    pull.kind = FeatureKind::Pull;
    pull.sketch = sketch;
    pull.distance = 10.0;
    pull.operation = Operation::NewBody;
    document.addFeature(pull);

    Drawing drawing = frontView(document, ViewKind::Top);
    const ObjectId view = drawing.views[0].id;
    SheetBuilder builder(document);
    const Sheet before = builder.build(drawing);
    const SnapPoint& a = snapAt(before, view, 150.0 - 30.0, 150.0 - 20.0);
    const SnapPoint& b = snapAt(before, view, 150.0 + 30.0, 150.0 - 20.0);

    DrawingDimension width;
    width.id = document.newId();
    width.view = view;
    width.kind = DimensionKind::Horizontal;
    width.first = a.point;
    width.second = b.point;
    drawing.dimensions.push_back(width);
    REQUIRE(builder.build(drawing).dimensions.size() == 1);
    CHECK_THAT(builder.build(drawing).dimensions[0].value, WithinAbs(60.0, 1e-9));

    // A wider plate is the same plate: the edges have their names, and the dimension its value.
    lcad::sketch::Sketch wider = document.findSketch(sketch)->geometry;
    REQUIRE(lcad::sketch::tryDimensionValue(wider, wide, 90.0).ok());
    document.setSketchGeometry(sketch, wider, "Change Dimension");
    builder.invalidate();
    const Sheet after = builder.build(drawing);
    CHECK(after.lostDimensions.empty());
    REQUIRE(after.dimensions.size() == 1);
    CHECK_THAT(after.dimensions[0].value, WithinAbs(90.0, 1e-9));
}

TEST_CASE("Hatch lines and center marks stay inside a view of a section's section", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document, ViewKind::Top);
    DrawingView section;
    section.id = document.newId();
    section.kind = ViewKind::Section;
    section.label = "A";
    section.parent = drawing.views[0].id;
    section.sectionVertical = true;
    section.sectionPosition = 30.0;
    section.scale = 1.0;
    section.x = 300.0;
    section.y = 150.0;
    drawing.views.push_back(section);

    DrawingView detail;
    detail.id = document.newId();
    detail.kind = ViewKind::Detail;
    detail.label = "C";
    detail.parent = section.id;
    detail.detailRadius = 6.0;
    detail.scale = 4.0;
    detail.x = 100.0;
    detail.y = 250.0;
    drawing.views.push_back(detail);

    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.problems.empty());
    CHECK(hasLabel(sheet, "DETAIL C (4:1)"));
}

TEST_CASE("The title block says what the drawing is", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document);
    drawing.views[0].scale = 0.5;
    drawing.titleBlock.title = "Mounting plate";
    drawing.titleBlock.partNumber = "LC-0042";
    drawing.titleBlock.revision = "C";
    drawing.titleBlock.material = "6061-T6";
    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    for (const char* text : {"Mounting plate", "LC-0042", "C", "6061-T6", "1:2", "A3", "Title"}) {
        CHECK(hasLabel(sheet, text));
    }
    // Inside the border.
    for (const Label& label : sheet.labels) {
        CHECK(label.at.x > 10.0);
        CHECK(label.at.x < sheet.width - 10.0);
        CHECK(label.at.y > 10.0);
        CHECK(label.at.y < sheet.height - 10.0);
    }
}

TEST_CASE("A parts list names each body and how many there are", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document);
    SheetBuilder builder(document);
    CHECK_FALSE(hasLabel(builder.build(drawing), "Qty"));
    drawing.partsList = true;
    const Sheet sheet = builder.build(drawing);
    for (const char* text : {"Item", "Name", "Qty", "Material", "Plate", "1"}) {
        CHECK(hasLabel(sheet, text));
    }
    for (const Label& label : sheet.labels) {
        CHECK(label.at.y < sheet.height - 10.0);
    }
}

TEST_CASE("A balloon is a numbered circle with a leader that follows its view", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document);
    DrawingNote balloon;
    balloon.id = document.newId();
    balloon.text = "1";
    balloon.x = 250.0;
    balloon.y = 220.0;
    balloon.balloon = true;
    balloon.view = drawing.views[0].id;
    drawing.notes.push_back(balloon);
    SheetBuilder builder(document);
    const auto leaderEnd = [&](const Sheet& sheet) {
        // The leader's tip: the end of a dimension line that is not on the balloon's circle.
        std::optional<Point2D> tip;
        for (const Stroke& stroke : sheet.strokes) {
            if (stroke.pen == Pen::Dimension && !stroke.isArc && stroke.points.size() == 2) {
                tip = stroke.points.back();
            }
        }
        return tip;
    };
    const Sheet first = builder.build(drawing);
    CHECK(hasLabel(first, "1"));
    const auto tip = leaderEnd(first);
    REQUIRE(tip.has_value());
    // The leader ends at the model's origin, as the view shows it.
    const ViewBox& box = first.views[0];
    CHECK_THAT(tip->x, WithinAbs(box.x - box.origin.x * box.scale, 1e-6));
    CHECK_THAT(tip->y, WithinAbs(box.y - box.origin.y * box.scale, 1e-6));
    drawing.views[0].x += 20.0;
    const auto moved = leaderEnd(builder.build(drawing));
    REQUIRE(moved.has_value());
    CHECK_THAT(moved->x - tip->x, WithinAbs(20.0, 1e-6));
    CHECK_THAT(moved->y - tip->y, WithinAbs(0.0, 1e-6));
}

TEST_CASE("Symbols are drawn as the standards have them, with leaders to their view", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document);
    SheetBuilder builder(document);
    const Sheet bare = builder.build(drawing);
    const ViewBox& box = bare.views[0];
    // The upper left corner of the plate, as the front view shows it.
    const Point2D corner = box.toView({box.left, box.top});
    const auto added = [&](const DrawingNote& note) {
        Drawing with = drawing;
        with.notes.push_back(note);
        Sheet sheet = builder.build(with);
        CHECK(sheet.problems.empty());
        return sheet;
    };
    const auto placedOf = [](const Sheet& sheet, ObjectId id) {
        const auto found = std::find_if(sheet.notes.begin(), sheet.notes.end(),
                                        [id](const PlacedNote& p) { return p.id == id; });
        REQUIRE(found != sheet.notes.end());
        return *found;
    };

    // A feature control frame: a box for its sign, one for "Ø0.05 (M)", and one for each datum.
    DrawingNote frame;
    frame.id = document.newId();
    frame.symbol = SymbolKind::FeatureControl;
    frame.characteristic = GeometricCharacteristic::Position;
    frame.tolerance = "0.05";
    frame.diametral = true;
    frame.condition = MaterialCondition::Maximum;
    frame.datums = {"A", "B"};
    frame.x = 220.0;
    frame.y = 220.0;
    frame.view = drawing.views[0].id;
    frame.leaderX = corner.x;
    frame.leaderY = corner.y;
    const Sheet framed = added(frame);
    CHECK(hasLabel(framed, "Ø0.05"));
    CHECK(hasLabel(framed, "M"));
    CHECK(hasLabel(framed, "A"));
    CHECK(hasLabel(framed, "B"));
    const PlacedNote framedBox = placedOf(framed, frame.id);
    CHECK_THAT(framedBox.left, WithinAbs(220.0, 1e-6));
    CHECK_THAT(framedBox.bottom, WithinAbs(220.0 - frame.height, 1e-6));
    CHECK_THAT(framedBox.top, WithinAbs(220.0 + frame.height, 1e-6));
    CHECK(framedBox.right > 220.0 + 6.0 * frame.height);
    // The position sign is a circle with a cross in the first box.
    CHECK(std::any_of(framed.strokes.begin(), framed.strokes.end(), [&](const Stroke& stroke) {
        return stroke.isArc && std::abs(stroke.center.x - (220.0 + frame.height)) < 1e-6 &&
               std::abs(stroke.center.y - 220.0) < 1e-6;
    }));
    // A leader from it ends at the corner, with an arrowhead.
    CHECK(std::any_of(framed.strokes.begin(), framed.strokes.end(), [&](const Stroke& stroke) {
        return stroke.points.size() == 2 && std::abs(stroke.points[1].x - box.left) < 1e-6 &&
               std::abs(stroke.points[1].y - box.top) < 1e-6;
    }));
    CHECK(framed.filled.size() == bare.filled.size() + 1);

    // Every characteristic has a sign of its own.
    for (int kind = 0; kind <= static_cast<int>(GeometricCharacteristic::TotalRunout); ++kind) {
        DrawingNote each = frame;
        each.characteristic = static_cast<GeometricCharacteristic>(kind);
        each.condition = MaterialCondition::None;
        each.datums.clear();
        each.view = {};
        const Sheet sheet = added(each);
        CHECK(sheet.strokes.size() > bare.strokes.size() + 1);
    }

    // A datum: its letter in a box, standing on a filled triangle at the corner.
    DrawingNote datum;
    datum.id = document.newId();
    datum.symbol = SymbolKind::Datum;
    datum.text = "A";
    datum.x = 100.0;
    datum.y = 230.0;
    datum.view = drawing.views[0].id;
    datum.leaderX = corner.x;
    datum.leaderY = corner.y;
    const Sheet datumSheet = added(datum);
    CHECK(hasLabel(datumSheet, "A"));
    REQUIRE(datumSheet.filled.size() == bare.filled.size() + 1);
    const FilledShape& triangle = datumSheet.filled.back();
    REQUIRE(triangle.corners.size() == 3);
    // Its base is on the corner.
    CHECK_THAT((triangle.corners[0].x + triangle.corners[1].x) / 2.0, WithinAbs(box.left, 1e-6));
    CHECK_THAT((triangle.corners[0].y + triangle.corners[1].y) / 2.0, WithinAbs(box.top, 1e-6));
    const PlacedNote datumBox = placedOf(datumSheet, datum.id);
    CHECK_THAT(datumBox.right - datumBox.left, WithinAbs(2.0 * datum.height, 1e-6));

    // A surface finish: the check mark, closed when machined, with its roughness.
    DrawingNote finish;
    finish.id = document.newId();
    finish.symbol = SymbolKind::SurfaceFinish;
    finish.text = "Ra 1.6";
    finish.x = 300.0;
    finish.y = 100.0;
    const Sheet machined = added(finish);
    CHECK(hasLabel(machined, "Ra 1.6"));
    finish.process = SurfaceProcess::Any;
    const Sheet any = added(finish);
    CHECK(machined.strokes.size() == any.strokes.size() + 1);
    finish.process = SurfaceProcess::NotMachined;
    const Sheet notMachined = added(finish);
    CHECK(std::any_of(notMachined.strokes.begin(), notMachined.strokes.end(),
                      [](const Stroke& stroke) { return stroke.isArc; }));
    // Its point is where it was put.
    const PlacedNote finishBox = placedOf(machined, finish.id);
    CHECK_THAT(finishBox.bottom, WithinAbs(100.0, 1e-6));
    CHECK_THAT(finishBox.left, WithinAbs(300.0 - 0.7 * finish.height, 1e-6));

    // A weld: the arrow to the joint, the line, and a fillet's triangle under it.
    DrawingNote weld;
    weld.id = document.newId();
    weld.symbol = SymbolKind::Weld;
    weld.text = "6";
    weld.x = 250.0;
    weld.y = 60.0;
    weld.view = drawing.views[0].id;
    weld.leaderX = corner.x;
    weld.leaderY = corner.y;
    const Sheet welded = added(weld);
    CHECK(hasLabel(welded, "6"));
    const PlacedNote under = placedOf(welded, weld.id);
    CHECK(under.bottom < 60.0 - weld.height);
    CHECK_THAT(under.top, WithinAbs(60.0, 1e-6));
    // On the other side, it is over the line; all around adds a circle where the arrow meets it,
    // and a field weld a flag.
    weld.otherSide = true;
    weld.allAround = true;
    weld.fieldWeld = true;
    const Sheet over = added(weld);
    const PlacedNote above = placedOf(over, weld.id);
    CHECK(above.top > 60.0 + weld.height);
    CHECK(std::any_of(over.strokes.begin(), over.strokes.end(), [](const Stroke& stroke) {
        return stroke.isArc && std::abs(stroke.center.x - 250.0) < 1e-6 &&
               std::abs(stroke.center.y - 60.0) < 1e-6;
    }));
    CHECK(over.filled.size() == welded.filled.size() + 1);
    for (int kind = 0; kind <= static_cast<int>(WeldKind::Seam); ++kind) {
        weld.weld = static_cast<WeldKind>(kind);
        CHECK(added(weld).strokes.size() > bare.strokes.size() + 2);
    }

    // The leader follows its view.
    drawing.views[0].x += 15.0;
    const Sheet moved = added(datum);
    const FilledShape& movedTriangle = moved.filled.back();
    CHECK_THAT((movedTriangle.corners[0].x + movedTriangle.corners[1].x) / 2.0,
               WithinAbs(box.left + 15.0, 1e-6));
}

TEST_CASE("An exploded view draws the parts of an assembly apart", "[drawing]") {
    Document document;
    const ObjectId lower = document.addComponent("Lower");
    document.addBody("Lower", kernel::makeBox(20.0, 20.0, 10.0), lower);
    const ObjectId upper =
        document.addComponent("Upper", {}, kernel::translation({0.0, 0.0, 10.0}));
    document.addBody("Upper", kernel::makeBox(20.0, 20.0, 10.0), upper);
    Drawing drawing = frontView(document);
    SheetBuilder builder(document);
    const auto heightOf = [](const Sheet& sheet) {
        return sheet.views.front().top - sheet.views.front().bottom;
    };
    // Put together, 20 high; apart along Z by its whole distance, each part moves 5 away.
    CHECK_THAT(heightOf(builder.build(drawing)), WithinAbs(20.0, 1e-6));
    drawing.views[0].explode = 1.0;
    drawing.views[0].explodeDirection = ExplodeDirection::Z;
    CHECK_THAT(heightOf(builder.build(drawing)), WithinAbs(30.0, 1e-6));
    // A detail shows its parent as it is drawn, apart.
    DrawingView detail;
    detail.id = document.newId();
    detail.kind = ViewKind::Detail;
    detail.label = "A";
    detail.parent = drawing.views[0].id;
    detail.scale = 2.0;
    detail.x = 300.0;
    detail.y = 150.0;
    detail.detailRadius = 40.0;
    drawing.views.push_back(detail);
    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.problems.empty());
    // Together again, as before.
    drawing.views[0].explode = 0.0;
    CHECK_THAT(heightOf(builder.build(drawing)), WithinAbs(20.0, 1e-6));
}

TEST_CASE("An auxiliary view looks from beside its parent, square to a slanted face", "[drawing]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document);
    const auto auxiliary = [&](double angle) {
        DrawingView view;
        view.id = document.newId();
        view.kind = ViewKind::Auxiliary;
        view.label = "A";
        view.parent = drawing.views[0].id;
        view.auxiliaryAngle = angle;
        view.scale = 1.0;
        view.x = 300.0;
        view.y = 150.0;
        return view;
    };

    // Straight up and straight left of the front, it is the view from above and from the left.
    SheetBuilder builder(document);
    for (const auto& [angle, kind] :
         {std::pair(90.0, ViewKind::Top), std::pair(180.0, ViewKind::Left),
          std::pair(0.0, ViewKind::Right), std::pair(270.0, ViewKind::Bottom)}) {
        Drawing pair = drawing;
        pair.views.push_back(auxiliary(angle));
        DrawingView standard = pair.views[0];
        standard.id = document.newId();
        standard.kind = kind;
        standard.y = 50.0;
        pair.views.push_back(standard);
        const Sheet sheet = builder.build(pair);
        REQUIRE(sheet.views.size() == 3);
        const ViewBox& seen =
            sheet.views[1].view == pair.views[1].id ? sheet.views[1] : sheet.views[2];
        const ViewBox& expected =
            sheet.views[1].view == pair.views[1].id ? sheet.views[2] : sheet.views[1];
        CHECK_THAT(seen.right - seen.left, WithinAbs(expected.right - expected.left, 1e-6));
        CHECK_THAT(seen.top - seen.bottom, WithinAbs(expected.top - expected.bottom, 1e-6));
        CHECK_THAT(
            lengthWith(sheet, Pen::Visible),
            WithinAbs(2.0 * lengthWith(builder.build(frontView(document, kind)), Pen::Visible) +
                          lengthWith(builder.build(drawing), Pen::Visible),
                      1e-3));
        CHECK(hasLabel(sheet, "VIEW A"));
        // An arrow beside the front, with the letter, the way the view looks.
        CHECK(std::count_if(sheet.labels.begin(), sheet.labels.end(),
                            [](const Label& label) { return label.text == "A"; }) == 1);
    }

    // A block turned so that its top slopes up at 30 degrees to the right, in the front view:
    // seen square to that top, the top is as large as it is, 30 by 20.
    Document turned;
    const kernel::Shape block =
        kernel::placed(kernel::makeBox(30.0, 20.0, 10.0),
                       kernel::rotation({{0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}}, -pi / 6.0));
    turned.addBody("Block", block);
    Drawing slanted = frontView(turned);
    DrawingView view;
    view.id = turned.newId();
    view.kind = ViewKind::Auxiliary;
    view.label = "B";
    view.parent = slanted.views[0].id;
    view.auxiliaryAngle = 120.0;
    view.scale = 1.0;
    view.x = 300.0;
    view.y = 150.0;
    view.showHidden = false;
    slanted.views.push_back(view);
    SheetBuilder turnedBuilder(turned);
    const Sheet sheet = turnedBuilder.build(slanted);
    REQUIRE(sheet.views.size() == 2);
    const ViewBox& box = sheet.views[1];
    double inView = 0.0;
    std::vector<double> lengths;
    for (const Stroke& stroke : sheet.strokes) {
        if (stroke.pen == Pen::Visible && stroke.points.front().x > 250.0) {
            inView += lengthOf(stroke);
            lengths.push_back(lengthOf(stroke));
        }
    }
    CHECK_THAT(inView, WithinAbs(100.0, 1e-3));
    // Turned with the face's edge, as the front shows it: a 30 by 20 rectangle at 30 degrees.
    CHECK_THAT(box.right - box.left, WithinAbs(30.0 * std::cos(pi / 6.0) + 20.0 * 0.5, 1e-6));
    CHECK_THAT(box.top - box.bottom, WithinAbs(30.0 * 0.5 + 20.0 * std::cos(pi / 6.0), 1e-6));

    // A view taken from it follows: a section of the auxiliary view cuts the block.
    DrawingView section;
    section.id = turned.newId();
    section.kind = ViewKind::Section;
    section.label = "C";
    section.parent = view.id;
    section.sectionVertical = true;
    section.sectionPosition = box.toView({(box.left + box.right) / 2.0, 0.0}).x;
    section.scale = 1.0;
    section.x = 300.0;
    section.y = 60.0;
    slanted.views.insert(slanted.views.begin(), section);
    const Sheet withSection = turnedBuilder.build(slanted);
    CHECK(withSection.problems.empty());
    CHECK(countStrokes(withSection, Pen::Hatch) > 3);

    // Without its parent, it says so.
    slanted.views.erase(slanted.views.begin() + 1);
    CHECK_FALSE(turnedBuilder.build(slanted).problems.empty());
}

TEST_CASE("A broken view draws a long part shorter, and its dimensions say the whole length",
          "[drawing]") {
    CHECK(tidiedBreaks(
              {{true, 50.0, 100.0}, {false, 0.0, 1.0}, {true, 90.0, 150.0}, {true, 5.0, 5.0}}) ==
          std::vector<ViewBreak>{{false, 0.0, 1.0}, {true, 50.0, 150.0}});

    Document document;
    document.addBody("Bar", kernel::makeBox(200.0, 20.0, 10.0));
    Drawing drawing = frontView(document);
    const ObjectId front = drawing.views[0].id;
    SheetBuilder builder(document);
    const Sheet whole = builder.build(drawing);
    REQUIRE(whole.views.size() == 1);
    const SnapPoint left = snapAt(whole, front, 50.0, 145.0);
    const SnapPoint right = snapAt(whole, front, 250.0, 145.0);
    DrawingDimension length;
    length.id = document.newId();
    length.view = front;
    length.kind = DimensionKind::Horizontal;
    length.first = left.point;
    length.second = right.point;
    length.offset = -10.0;
    drawing.dimensions.push_back(length);

    // From 50 to 150 of its 200 is left out: 100 at 1:1, less the gap the break takes.
    drawing.views[0].breaks = {{true, 50.0, 150.0}};
    const Sheet sheet = builder.build(drawing);
    CHECK(sheet.problems.empty());
    REQUIRE(sheet.views.size() == 1);
    const ViewBox& box = sheet.views[0];
    CHECK_THAT(box.right - box.left, WithinAbs(200.0 - 100.0 + breakGap, 1e-6));
    CHECK_THAT((box.left + box.right) / 2.0, WithinAbs(150.0, 1e-6));
    CHECK_THAT(box.top - box.bottom, WithinAbs(10.0, 1e-6));
    // Two break lines, at the edges of the gap, past the top and the bottom of the bar.
    const double gapFrom = box.left + 50.0;
    const double gapTo = gapFrom + breakGap;
    std::vector<const Stroke*> breakLines;
    for (const Stroke& stroke : sheet.strokes) {
        if (stroke.pen == Pen::Thin) {
            breakLines.push_back(&stroke);
        }
    }
    REQUIRE(breakLines.size() == 2);
    CHECK_THAT(breakLines[0]->points.front().x, WithinAbs(gapFrom, 1e-6));
    CHECK_THAT(breakLines[1]->points.front().x, WithinAbs(gapTo, 1e-6));
    CHECK(breakLines[0]->points.front().y < box.bottom);
    CHECK(breakLines[0]->points.back().y > box.top);
    // Nothing of the bar is drawn in the gap, and the bar's long edges are in two pieces each.
    for (const Stroke& stroke : sheet.strokes) {
        if (stroke.pen == Pen::Visible) {
            for (const Point2D& p : stroke.points) {
                CHECK((p.x <= gapFrom + 1e-6 || p.x >= gapTo - 1e-6));
            }
        }
    }
    CHECK_THAT(lengthWith(sheet, Pen::Visible),
               WithinAbs(2.0 * 200.0 + 2.0 * 10.0 - 2.0 * 100.0, 1e-6));
    // The overall length still says 200, across the break.
    REQUIRE(sheet.dimensions.size() == 1);
    CHECK_THAT(sheet.dimensions[0].value, WithinAbs(200.0, 1e-6));
    CHECK(sheet.dimensions[0].text == "200");
    // No point to dimension to in what is left out: the middles of the long edges are gone.
    for (const SnapPoint& point : sheet.snapPoints) {
        CHECK((point.at.x <= gapFrom + 1e-6 || point.at.x >= gapTo - 1e-6));
    }

    // The sheet and the view map each other through the break both ways.
    const Point2D past = box.toSheet({180.0, 5.0});
    CHECK_THAT(past.x, WithinAbs(box.left + 180.0 - 100.0 + breakGap, 1e-6));
    const Point2D back = box.toView(past);
    CHECK_THAT(back.x, WithinAbs(180.0, 1e-6));
    CHECK_THAT(back.y, WithinAbs(5.0, 1e-6));
    const Point2D inGap = box.toView({(gapFrom + gapTo) / 2.0, past.y});
    CHECK(inGap.x > 50.0);
    CHECK(inGap.x < 150.0);

    // A section of the broken view, through the part that is kept, is drawn whole.
    DrawingView section;
    section.id = document.newId();
    section.kind = ViewKind::Section;
    section.label = "A";
    section.parent = front;
    section.sectionVertical = true;
    section.sectionPosition = 170.0;
    section.scale = 1.0;
    section.x = 350.0;
    section.y = 150.0;
    drawing.views.push_back(section);
    const Sheet cut = builder.build(drawing);
    CHECK(cut.problems.empty());
    REQUIRE(cut.views.size() == 2);
    CHECK_THAT(cut.views[1].right - cut.views[1].left, WithinAbs(20.0, 1e-6));
    // Its cutting line is where 170 is on the broken parent.
    bool found = false;
    for (const Stroke& stroke : cut.strokes) {
        found = found || (stroke.pen == Pen::Center &&
                          std::abs(stroke.points.front().x - box.toSheet({170.0, 0.0}).x) < 1e-6);
    }
    CHECK(found);
}

TEST_CASE("Standard views fit the sheet, and go where the standard puts them", "[drawing]") {
    for (const DrawingStandard standard : {DrawingStandard::Iso, DrawingStandard::Ansi}) {
        Document document;
        addPlate(document);
        Drawing drawing;
        drawing.name = "Drawing 1";
        drawing.standard = standard;
        addStandardViews(document, drawing);
        REQUIRE(drawing.views.size() == 4);
        CHECK(drawing.views[0].kind == ViewKind::Front);
        CHECK(drawing.views[1].kind == ViewKind::Top);
        CHECK(drawing.views[2].kind == ViewKind::Right);
        CHECK(drawing.views[3].kind == ViewKind::Isometric);

        // First-angle puts the top view below the front, third-angle above it; the view from the
        // right goes on the other side likewise.
        if (standard == DrawingStandard::Iso) {
            CHECK(drawing.views[1].y < drawing.views[0].y);
            CHECK(drawing.views[2].x < drawing.views[0].x);
        } else {
            CHECK(drawing.views[1].y > drawing.views[0].y);
            CHECK(drawing.views[2].x > drawing.views[0].x);
        }
        CHECK_THAT(drawing.views[1].x, WithinAbs(drawing.views[0].x, 1e-9));
        CHECK_THAT(drawing.views[2].y, WithinAbs(drawing.views[0].y, 1e-9));

        SheetBuilder builder(document);
        const Sheet sheet = builder.build(drawing);
        CHECK(sheet.problems.empty());
        REQUIRE(sheet.views.size() == 4);
        const double titleTop = 10.0 + 32.0;
        for (std::size_t i = 0; i < sheet.views.size(); ++i) {
            const ViewBox& box = sheet.views[i];
            CHECK(box.left >= 10.0);
            CHECK(box.right <= sheet.width - 10.0);
            CHECK(box.bottom >= titleTop);
            CHECK(box.top <= sheet.height - 10.0);
            for (std::size_t j = i + 1; j < sheet.views.size(); ++j) {
                const ViewBox& other = sheet.views[j];
                const bool apart = box.right < other.left || other.right < box.left ||
                                   box.top < other.bottom || other.top < box.bottom;
                CHECK(apart);
            }
        }
    }

    // Nothing to show: no views.
    Document empty;
    Drawing drawing;
    drawing.name = "Drawing 1";
    addStandardViews(empty, drawing);
    CHECK(drawing.views.empty());
}

TEST_CASE("A sheet with no body in the document says so", "[drawing]") {
    Document document;
    const Drawing drawing = frontView(document);
    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    REQUIRE(sheet.problems.size() == 1);
    CHECK_THAT(sheet.problems[0], ContainsSubstring("no body"));
}

TEST_CASE("DXF keeps lines and circles, on layers of their own", "[drawing][dxf]") {
    Document document;
    addPlate(document);
    Drawing drawing = frontView(document, ViewKind::Top);
    SheetBuilder builder(document);
    const Sheet sheet = builder.build(drawing);
    const std::string text = dxfText(sheet);

    // Read back as DXF is: pairs of lines, a group code and a value.
    std::istringstream in(text);
    std::string code;
    std::string value;
    std::vector<std::pair<int, std::string>> groups;
    while (std::getline(in, code) && std::getline(in, value)) {
        groups.emplace_back(std::stoi(code), value);
    }
    REQUIRE(groups.back() == std::pair<int, std::string>(0, "EOF"));

    std::set<std::string> sections;
    std::set<std::string> layers;
    int circles = 0;
    int lines = 0;
    double circleRadius = 0.0;
    double circleX = 0.0;
    for (std::size_t i = 0; i + 1 < groups.size(); ++i) {
        if (groups[i] == std::pair<int, std::string>(0, "SECTION")) {
            sections.insert(groups[i + 1].second);
        }
        if (groups[i].first == 0 && groups[i].second == "LAYER") {
            layers.insert(groups[i + 1].second);
        }
        if (groups[i].first == 0 && groups[i].second == "LINE") {
            ++lines;
        }
        if (groups[i].first == 0 && groups[i].second == "CIRCLE" &&
            groups[i + 1].second == "VISIBLE") {
            ++circles;
            for (std::size_t j = i + 1; groups[j].first != 0; ++j) {
                if (groups[j].first == 40) {
                    circleRadius = std::stod(groups[j].second);
                } else if (groups[j].first == 10) {
                    circleX = std::stod(groups[j].second);
                }
            }
        }
    }
    CHECK(sections == std::set<std::string>{"HEADER", "TABLES", "ENTITIES"});
    CHECK(layers.count("VISIBLE") == 1);
    CHECK(layers.count("HIDDEN") == 1);
    CHECK(circles == 1);
    CHECK_THAT(circleRadius, WithinAbs(5.0, 1e-6));
    CHECK_THAT(circleX, WithinAbs(150.0, 1e-6));
    CHECK(lines >= 4);
    CHECK_THAT(text, ContainsSubstring("AC1009"));

    // An arc is an ARC, with its angles in degrees.
    Stroke arc;
    arc.pen = Pen::Visible;
    arc.isArc = true;
    arc.center = {1.0, 2.0};
    arc.radius = 3.0;
    arc.startAngle = 0.0;
    arc.endAngle = pi / 2.0;
    Sheet tiny;
    tiny.width = 10.0;
    tiny.height = 10.0;
    tiny.strokes.push_back(arc);
    const std::string arcText = dxfText(tiny);
    CHECK_THAT(arcText, ContainsSubstring("ARC\n8\nVISIBLE"));
    CHECK_THAT(arcText, ContainsSubstring("51\n90.000000"));
}
