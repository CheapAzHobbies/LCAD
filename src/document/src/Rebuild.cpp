// SPDX-License-Identifier: GPL-3.0-or-later

#include "Rebuild.h"

#include <lcad/document/SketchShapes.h>
#include <lcad/kernel/Error.h>
#include <lcad/kernel/Measure.h>
#include <lcad/kernel/SubShapes.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <optional>

namespace lcad::document::detail {

namespace {

const double pi = 3.14159265358979323846;

std::string capitalized(std::string text) {
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

// A kernel failure as a sentence about a feature.
FeatureFailure failed(const kernel::Error& error) {
    return FeatureFailure(capitalized(error.reason()) + ".");
}

// The face a name such as "7/side/12" belongs to, in words.
std::string describeFace(const Document& document, const std::string& name) {
    const std::size_t slash = name.find('/');
    std::string owner = "something that is gone";
    try {
        const ObjectId id{std::stoull(name.substr(0, slash))};
        if (const Feature* feature = document.findFeature(id)) {
            owner = feature->name;
        } else if (const Body* body = document.findBody(id)) {
            owner = body->name;
        }
    } catch (const std::exception&) {
        return "a face";
    }
    const std::string rest = slash == std::string::npos ? std::string() : name.substr(slash + 1);
    const auto begins = [&rest](const char* with) { return rest.rfind(with, 0) == 0; };
    // A copy made by a mirror or a pattern: "12/1.3/" and the name of the face copied.
    if (const std::size_t next = rest.find('/');
        next != std::string::npos && next > 0 && rest.find_first_not_of("0123456789.") == next) {
        return "a copy, by " + owner + ", of " + describeFace(document, rest.substr(next + 1));
    }
    if (begins("side/")) {
        return "a side of " + owner;
    }
    if (begins("start/")) {
        return "the start of " + owner;
    }
    if (begins("end/")) {
        return "the end of " + owner;
    }
    if (begins("edge/") || begins("corner/")) {
        return "a face " + owner + " made";
    }
    if (begins("inner/")) {
        return "the inside of " + owner;
    }
    return "a face of " + owner;
}

// The regions of its sketch that a pull or a revolve uses, as the kernel takes them.
std::vector<kernel::Region> regionsOf(const Feature& feature, const SketchItem& sketch) {
    const std::vector<sketch::Region> all = sketch.geometry.regions();
    // All of them is the outlines as drawn: the areas they cut each other into would leave lines
    // where those meet. So is an outline picked before it came to cross another.
    const std::vector<sketch::Region> whole = sketch.geometry.outlineRegions();
    if (all.empty()) {
        throw FeatureFailure("Its sketch, " + sketch.name + ", has no closed outline.");
    }
    std::vector<const sketch::Region*> chosen;
    if (feature.regions.empty()) {
        for (const sketch::Region& region : whole) {
            chosen.push_back(&region);
        }
    }
    for (const std::vector<sketch::EntityId>& wanted : feature.regions) {
        const auto named = [&wanted](const sketch::Region& r) { return r.key == wanted; };
        auto found = std::find_if(all.begin(), all.end(), named);
        if (found == all.end()) {
            found = std::find_if(whole.begin(), whole.end(), named);
            if (found == whole.end()) {
                throw FeatureFailure("An outline it was made from is no longer in " + sketch.name +
                                     ": its curves were changed or removed, or it is no longer "
                                     "closed.");
            }
        }
        chosen.push_back(&*found);
    }
    std::vector<kernel::Region> regions;
    for (const sketch::Region* region : chosen) {
        try {
            regions.push_back(kernelRegion(sketch, *region));
        } catch (const std::invalid_argument&) {
            throw FeatureFailure("A curve of its outline in " + sketch.name +
                                 " has shrunk to nothing.");
        }
    }
    return regions;
}

const kernel::NamedShape& targetOf(const Feature& feature, const Document& document,
                                   const BodyStates& bodies) {
    const auto found = bodies.find(feature.body);
    if (found == bodies.end() || found->second.shape.isNull()) {
        const Body* body = document.findBody(feature.body);
        throw FeatureFailure(body != nullptr ? "The body it works on, " + body->name +
                                                   ", does not exist at this point in the timeline."
                                             : std::string("The body it works on is gone."));
    }
    return found->second;
}

kernel::Axis axisNamed(const std::string& name, const kernel::NamedShape& body,
                       const Document& document);

// The solid a pull or a revolve makes, before it is combined with a body. `bodies` is needed
// for a pull up to a face.
kernel::NamedShape madeBy(const Feature& feature, const Document& document,
                          const BodyStates* bodies) {
    const std::string tag = tagOf(feature);
    const SketchItem* sketch = document.findSketch(feature.sketch);
    if (sketch == nullptr) {
        throw FeatureFailure("The sketch it was made from is gone.");
    }
    const std::vector<kernel::Region> regions = regionsOf(feature, *sketch);
    if (feature.kind == FeatureKind::Loft) {
        if (regions.size() != 1) {
            throw FeatureFailure("Each section of a loft is one closed outline, and " +
                                 sketch->name + " gives it " + std::to_string(regions.size()) +
                                 ".");
        }
        if (feature.sections.empty()) {
            throw FeatureFailure("A loft needs a second outline, on another sketch.");
        }
        const auto solidOnly = [](const kernel::Region& region, const std::string& name) {
            if (!region.holes.empty()) {
                throw FeatureFailure("The outline it goes through in " + name +
                                     " has a hole in it. A loft takes outlines without holes; "
                                     "cut the hole after it.");
            }
        };
        solidOnly(regions.front(), sketch->name);
        std::vector<std::vector<kernel::OutlineCurve>> outlines{regions.front().outer};
        for (const LoftSection& section : feature.sections) {
            if (!section.face.empty()) {
                // The outline of a face of a body.
                const Body* owner = document.findBody(section.body);
                const auto found =
                    bodies != nullptr ? bodies->find(section.body) : BodyStates::const_iterator{};
                if (owner == nullptr || bodies == nullptr || found == bodies->end() ||
                    found->second.shape.isNull()) {
                    throw FeatureFailure(
                        owner != nullptr ? "The body with a face it goes through, " + owner->name +
                                               ", does not exist at this point in the "
                                               "timeline."
                                         : std::string("The body with a face it goes "
                                                       "through is gone."));
                }
                const int index = kernel::findFace(found->second, section.face);
                if (index < 0) {
                    throw FeatureFailure("A face it goes through no longer exists: " +
                                         describeName(document, section.face) + ".");
                }
                outlines.push_back(kernel::faceOutline(
                    kernel::subShape(found->second.shape, kernel::SubShapeKind::Face, index)));
                continue;
            }
            const SketchItem* item = document.findSketch(section.sketch);
            if (item == nullptr) {
                throw FeatureFailure("A sketch it goes through is gone.");
            }
            Feature one;
            one.regions = {section.region};
            const std::vector<kernel::Region> found = regionsOf(one, *item);
            solidOnly(found.front(), item->name);
            outlines.push_back(found.front().outer);
        }
        return kernel::loft(outlines, tag);
    }
    if (feature.kind == FeatureKind::Sweep) {
        const SketchItem* path = document.findSketch(feature.pathSketch);
        if (path == nullptr) {
            throw FeatureFailure("The sketch of its path is gone.");
        }
        const kernel::Shape curves = sketchShape(*path, SketchPart::Ordinary);
        if (curves.isNull()) {
            throw FeatureFailure("Its path, " + path->name + ", has no curves.");
        }
        return kernel::sweep(sketch->plane, regions, curves, tag);
    }
    if (feature.kind == FeatureKind::Pull && !feature.extentFace.empty()) {
        const Body* target = document.findBody(feature.extentBody);
        const bool exists = target != nullptr && bodies != nullptr &&
                            bodies->find(feature.extentBody) != bodies->end() &&
                            !bodies->at(feature.extentBody).shape.isNull();
        const std::string goes = feature.wrap ? "it wraps onto" : "it goes up to";
        if (!exists) {
            throw FeatureFailure(target != nullptr
                                     ? "The body with the face " + goes + ", " + target->name +
                                           ", does not exist at this point in the timeline."
                                     : "The body with the face " + goes + " is gone.");
        }
        const kernel::NamedShape& limitBody = bodies->at(feature.extentBody);
        const int index = kernel::findFace(limitBody, feature.extentFace);
        if (index < 0) {
            throw FeatureFailure("The face " + goes + " no longer exists: " +
                                 describeName(document, feature.extentFace) + ".");
        }
        if (feature.wrap) {
            // Joined or cut, it starts a little the other side of the face, so that it meets
            // the body in a solid rather than in a face.
            const double depth = feature.distance;
            const double overlap = feature.operation == Operation::NewBody
                                       ? 0.0
                                       : std::min(0.1, std::abs(depth) / 4.0);
            const double from = depth > 0.0 ? -overlap : overlap;
            return kernel::wrapPull(
                sketch->plane, regions,
                kernel::subShape(limitBody.shape, kernel::SubShapeKind::Face, index), from, depth,
                tag);
        }
        const auto limit = kernel::planeOfFace(
            kernel::subShape(limitBody.shape, kernel::SubShapeKind::Face, index));
        if (!limit.has_value()) {
            throw FeatureFailure("The face it goes up to, " +
                                 describeName(document, feature.extentFace) +
                                 ", is not flat. Only flat faces can end a pull for now.");
        }
        return kernel::pullTo(sketch->plane, regions, *limit, tag);
    }
    if (feature.kind == FeatureKind::Pull && feature.throughAll) {
        // Through every body there is at this point: as far along the normal, each way it
        // goes, as the farthest corner of any of them, and a little more.
        const kernel::Plane& plane = sketch->plane;
        double ahead = 0.0;
        double behind = 0.0;
        if (bodies != nullptr) {
            for (const auto& [id, shape] : *bodies) {
                const auto box = kernel::boundingBox(shape.shape);
                if (!box.has_value()) {
                    continue;
                }
                for (const double x : {box->min.x, box->max.x}) {
                    for (const double y : {box->min.y, box->max.y}) {
                        for (const double z : {box->min.z, box->max.z}) {
                            const double h = (x - plane.origin.x) * plane.normal.x +
                                             (y - plane.origin.y) * plane.normal.y +
                                             (z - plane.origin.z) * plane.normal.z;
                            ahead = std::max(ahead, h);
                            behind = std::min(behind, h);
                        }
                    }
                }
            }
        }
        const bool forward = !std::signbit(feature.distance);
        const double to = feature.symmetric || forward ? ahead + 1.0 : 0.0;
        const double from = feature.symmetric || !forward ? behind - 1.0 : 0.0;
        if ((feature.symmetric ? ahead - behind : (forward ? ahead : -behind)) < 1e-7) {
            throw FeatureFailure("There is nothing that way for it to go through.");
        }
        return kernel::pull(sketch->plane, regions, from, to, tag);
    }
    if (feature.kind == FeatureKind::Pull) {
        double from = 0.0;
        double to = feature.distance;
        if (feature.symmetric) {
            from = -feature.distance / 2.0;
            to = feature.distance / 2.0;
        } else if (feature.distanceBack != 0.0) {
            from = -feature.distanceBack;
        }
        if (!std::isfinite(from) || !std::isfinite(to) || std::abs(to - from) < 1e-7) {
            throw FeatureFailure("Its distance is zero.");
        }
        if (feature.taper != 0.0 && from != 0.0) {
            throw FeatureFailure("A taper needs a pull to one side.");
        }
        if (!std::isfinite(feature.taper) || std::abs(feature.taper) >= 89.0) {
            throw FeatureFailure("Its taper has to be less than 89 degrees either way.");
        }
        return kernel::pull(sketch->plane, regions, from, to, tag, feature.taper * pi / 180.0);
    }
    if (!std::isfinite(feature.angle) || std::abs(feature.angle) < 1e-9 ||
        std::abs(feature.angle) > 360.0 + 1e-9) {
        throw FeatureFailure("Its angle has to be more than zero and at most 360 degrees.");
    }
    if (!feature.reference.empty()) {
        // About an origin axis or a construction axis.
        const kernel::Axis about = axisNamed(feature.reference, kernel::NamedShape{}, document);
        return kernel::revolve(sketch->plane, regions, about, feature.angle * pi / 180.0, tag);
    }
    const sketch::Entity* axis = sketch->geometry.find(feature.axis);
    if (axis == nullptr || axis->kind != sketch::EntityKind::Line) {
        throw FeatureFailure("The line it turns about is no longer in " + sketch->name + ".");
    }
    const sketch::Point2 a = sketch->geometry.position(axis->start);
    const sketch::Point2 b = sketch->geometry.position(axis->end);
    return kernel::revolve(sketch->plane, regions, a.x, a.y, b.x, b.y, feature.angle * pi / 180.0,
                           tag);
}

// The plane a mirror is in: an origin plane, or a flat face of the body.
kernel::Plane planeNamed(const std::string& name, const kernel::NamedShape& body,
                         const Document& document) {
    if (name == "XY") {
        return kernel::planeXY();
    }
    if (name == "XZ") {
        return kernel::planeXZ();
    }
    if (name == "YZ") {
        return kernel::planeYZ();
    }
    if (name.empty()) {
        throw FeatureFailure("It has no plane.");
    }
    if (name.rfind("plane:", 0) == 0) {
        const ObjectId id{std::stoull(name.substr(6))};
        const Feature* plane = document.findFeature(id);
        const auto state = document.planeState(id);
        if (plane == nullptr || !state.has_value()) {
            throw FeatureFailure(plane != nullptr ? "The plane " + plane->name +
                                                        " does not exist at this point in the "
                                                        "timeline."
                                                  : std::string("The plane it uses is gone."));
        }
        return state->plane;
    }
    const int face = kernel::findFace(body, name);
    if (face < 0) {
        throw FeatureFailure(
            "The face it mirrors in no longer exists: " + describeName(document, name) + ".");
    }
    const auto plane =
        kernel::planeOfFace(kernel::subShape(body.shape, kernel::SubShapeKind::Face, face));
    if (!plane.has_value()) {
        throw FeatureFailure("The face it mirrors in, " + describeName(document, name) +
                             ", is not flat.");
    }
    return *plane;
}

// The line a pattern goes along or around: an origin axis, or what an edge or a face of the
// body stands for.
kernel::Axis axisNamed(const std::string& name, const kernel::NamedShape& body,
                       const Document& document) {
    if (name.rfind("axis:", 0) == 0) {
        // A construction axis, by its id.
        const ObjectId id{std::stoull(name.substr(5))};
        const Feature* axis = document.findFeature(id);
        const auto state = document.axisState(id);
        if (axis == nullptr || !state.has_value()) {
            throw FeatureFailure(axis != nullptr ? "The axis " + axis->name +
                                                       " does not exist at this point in the "
                                                       "timeline."
                                                 : std::string("The axis it uses is gone."));
        }
        return state->axis;
    }
    if (name == "X") {
        return {{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}};
    }
    if (name == "Y") {
        return {{0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
    }
    if (name == "Z") {
        return {{0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}};
    }
    if (name.empty()) {
        throw FeatureFailure("It has no direction or axis.");
    }
    kernel::Shape part;
    if (const int edge = kernel::findEdge(body, name); edge >= 0) {
        part = kernel::subShape(body.shape, kernel::SubShapeKind::Edge, edge);
    } else if (const int face = kernel::findFace(body, name); face >= 0) {
        part = kernel::subShape(body.shape, kernel::SubShapeKind::Face, face);
    } else {
        throw FeatureFailure("The edge or face that gives its direction no longer exists: " +
                             describeName(document, name) + ".");
    }
    const auto axis = kernel::axisOf(part);
    if (!axis.has_value()) {
        throw FeatureFailure(describeName(document, name) + " gives no direction or axis.");
    }
    return *axis;
}

// Mirror and patterns: copies of features' solids, or of the body, each doing to the body what
// its original does.
kernel::NamedShape copiesOf(const Feature& feature, const Document& document,
                            const kernel::NamedShape& body, const BodyStates& bodies) {
    const std::string tag = tagOf(feature);
    struct Piece {
        kernel::NamedShape shape;
        kernel::Combination how = kernel::Combination::Join;
    };
    std::vector<Piece> pieces;
    if (feature.sources.empty()) {
        pieces.push_back({body, kernel::Combination::Join});
    }
    for (const ObjectId id : feature.sources) {
        const Feature* source = document.findFeature(id);
        if (source == nullptr) {
            throw FeatureFailure("A feature it copies is gone.");
        }
        if (source->kind != FeatureKind::Pull && source->kind != FeatureKind::Revolve) {
            throw FeatureFailure("It copies only pulls and revolves, and " + source->name +
                                 " is neither.");
        }
        if (source->body != feature.body) {
            throw FeatureFailure(source->name + ", which it copies, works on another body.");
        }
        if (source->suppressed) {
            throw FeatureFailure(source->name + ", which it copies, is suppressed.");
        }
        Piece piece;
        try {
            piece.shape = madeBy(*source, document, &bodies);
        } catch (const FeatureFailure& failure) {
            throw FeatureFailure(source->name + ", which it copies, cannot be made. " +
                                 failure.what());
        }
        piece.how = source->operation == Operation::Cut         ? kernel::Combination::Cut
                    : source->operation == Operation::Intersect ? kernel::Combination::Intersect
                                                                : kernel::Combination::Join;
        pieces.push_back(std::move(piece));
    }

    // Where the copies go, as what makes each one from its original.
    using Copier = std::function<kernel::NamedShape(const kernel::NamedShape&, const std::string&)>;
    std::vector<Copier> copiers;
    switch (feature.kind) {
    case FeatureKind::Mirror: {
        const kernel::Plane plane = planeNamed(feature.reference, body, document);
        copiers.emplace_back([plane](const kernel::NamedShape& shape, const std::string& prefix) {
            return kernel::mirrored(shape, plane, prefix);
        });
        break;
    }
    case FeatureKind::RectangularPattern: {
        const int rows = feature.reference2.empty() ? 1 : feature.count2;
        if (feature.count < 1 || rows < 1) {
            throw FeatureFailure("It needs at least one in each direction.");
        }
        if (feature.count * rows < 2) {
            throw FeatureFailure("With one in each direction, there is nothing to repeat.");
        }
        if (feature.count * rows > 1000) {
            throw FeatureFailure("It would make more than 1000 copies.");
        }
        if (!std::isfinite(feature.spacing) || !std::isfinite(feature.spacing2)) {
            throw FeatureFailure("Its spacing is not a number.");
        }
        const kernel::Vector first = axisNamed(feature.reference, body, document).direction;
        const kernel::Vector second = feature.reference2.empty()
                                          ? kernel::Vector{}
                                          : axisNamed(feature.reference2, body, document).direction;
        for (int i = 0; i < feature.count; ++i) {
            for (int j = 0; j < rows; ++j) {
                if (i == 0 && j == 0) {
                    continue;
                }
                const double a = feature.spacing * i;
                const double b = feature.spacing2 * j;
                const kernel::Vector by{first.x * a + second.x * b, first.y * a + second.y * b,
                                        first.z * a + second.z * b};
                copiers.emplace_back(
                    [by](const kernel::NamedShape& shape, const std::string& prefix) {
                        return kernel::moved(shape, by, prefix);
                    });
            }
        }
        break;
    }
    case FeatureKind::CircularPattern: {
        if (feature.count < 2) {
            throw FeatureFailure("With only one, there is nothing to repeat.");
        }
        if (feature.count > 1000) {
            throw FeatureFailure("It would make more than 1000 copies.");
        }
        if (!std::isfinite(feature.angle) || std::abs(feature.angle) < 1e-9 ||
            std::abs(feature.angle) > 360.0 + 1e-9) {
            throw FeatureFailure("Its angle has to be more than zero and at most 360 degrees.");
        }
        const kernel::Axis axis = axisNamed(feature.reference, body, document);
        // All the way round, the last one would land on the first.
        const bool round = std::abs(std::abs(feature.angle) - 360.0) < 1e-9;
        const double step =
            feature.angle / (round ? feature.count : feature.count - 1) * pi / 180.0;
        for (int k = 1; k < feature.count; ++k) {
            copiers.emplace_back([axis, angle = step * k](const kernel::NamedShape& shape,
                                                          const std::string& prefix) {
                return kernel::turned(shape, axis, angle, prefix);
            });
        }
        break;
    }
    case FeatureKind::PathPattern: {
        if (feature.count < 2) {
            throw FeatureFailure("With only one, there is nothing to repeat.");
        }
        if (feature.count > 1000) {
            throw FeatureFailure("It would make more than 1000 copies.");
        }
        const SketchItem* sketch = document.findSketch(feature.pathSketch);
        if (sketch == nullptr) {
            throw FeatureFailure("The sketch of its path is gone.");
        }
        const kernel::Shape path = sketchShape(*sketch, SketchPart::Ordinary);
        if (path.isNull()) {
            throw FeatureFailure("Its path, " + sketch->name + ", has no curves.");
        }
        double length = 0.0;
        bool closed = false;
        try {
            length = kernel::pathLength(path);
            closed = kernel::pathClosed(path);
        } catch (const kernel::Error&) {
            throw FeatureFailure("The curves of its path, " + sketch->name +
                                 ", do not join end to end into one chain.");
        }
        double step = feature.spacing;
        if (feature.fillPath) {
            // Over all of an open path, ends included; evenly all the way round a closed one.
            step = length / (closed ? feature.count : feature.count - 1);
        } else {
            if (!std::isfinite(step) || step <= 1e-9) {
                throw FeatureFailure("Its spacing has to be more than zero.");
            }
            if (!closed && step * (feature.count - 1) > length + 1e-6) {
                char buffer[160];
                std::snprintf(buffer, sizeof buffer,
                              "The copies run past the end of its path, which is %.4g mm long.",
                              length);
                throw FeatureFailure(buffer);
            }
        }
        // The path starts where it is nearest what is copied.
        const kernel::NamedShape& first = pieces.front().shape;
        const auto box = kernel::boundingBox(first.shape);
        const kernel::Point near = box.has_value() ? kernel::Point{(box->min.x + box->max.x) / 2.0,
                                                                   (box->min.y + box->max.y) / 2.0,
                                                                   (box->min.z + box->max.z) / 2.0}
                                                   : kernel::Point{};
        for (int k = 1; k < feature.count; ++k) {
            copiers.emplace_back([path, near, &feature, distance = step * k](
                                     const kernel::NamedShape& shape, const std::string& prefix) {
                return kernel::alongPath(shape, path, near, feature.flipped, distance,
                                         feature.turnWithPath, prefix);
            });
        }
        break;
    }
    default:
        break;
    }

    kernel::NamedShape result = body;
    for (std::size_t p = 0; p < pieces.size(); ++p) {
        for (std::size_t c = 0; c < copiers.size(); ++c) {
            const std::string prefix =
                tag + "/" + std::to_string(p + 1) + "." + std::to_string(c + 1);
            const kernel::NamedShape copy = copiers[c](pieces[p].shape, prefix);
            if (pieces[p].how == kernel::Combination::Cut) {
                // A copy that falls beside the body takes nothing away, which is no failure:
                // a pattern may run off the edge.
                try {
                    result = kernel::combine(result, copy, kernel::Combination::Cut);
                } catch (const kernel::Error&) {
                    throw FeatureFailure("A copy cuts away all that is left of the body.");
                }
            } else {
                result = kernel::combine(result, copy, pieces[p].how);
            }
        }
    }
    return result;
}

// Holes drilled into the body at the feature's points of its sketch.
kernel::NamedShape drilled(const Feature& feature, const Document& document,
                           const kernel::NamedShape& body) {
    const std::string tag = tagOf(feature);
    const SketchItem* sketch = document.findSketch(feature.sketch);
    if (sketch == nullptr) {
        throw FeatureFailure("The sketch that says where the holes go is gone.");
    }
    std::vector<const sketch::Entity*> points;
    for (const sketch::EntityId id : holePoints(feature, *sketch)) {
        points.push_back(sketch->geometry.find(id));
    }
    if (points.empty()) {
        throw FeatureFailure("Its sketch, " + sketch->name +
                             ", has no points to drill at. Draw a point where each hole goes.");
    }
    kernel::HoleShape shape;
    shape.kind = feature.holeKind == HoleKind::Counterbore   ? kernel::HoleKind::Counterbore
                 : feature.holeKind == HoleKind::Countersink ? kernel::HoleKind::Countersink
                                                             : kernel::HoleKind::Simple;
    shape.diameter = feature.size;
    shape.depth = feature.distance;
    shape.tipAngle = feature.tipAngle;
    shape.headDiameter = feature.headDiameter;
    shape.headDepth = feature.headDepth;
    shape.countersinkAngle = feature.countersinkAngle;
    const kernel::Vector& n = sketch->plane.normal;
    const double way = feature.flipped ? 1.0 : -1.0;
    const kernel::Vector direction{n.x * way, n.y * way, n.z * way};
    double through = 0.0;
    if (feature.throughAll) {
        // Far enough to leave the body wherever it starts: across the box around the body and
        // the sketch's plane.
        const auto box = kernel::boundingBox(body.shape);
        if (box.has_value()) {
            double reach = 0.0;
            for (const sketch::Entity* point : points) {
                const kernel::Point at = kernel::toWorld(sketch->plane, point->x, point->y);
                for (const double x : {box->min.x, box->max.x}) {
                    for (const double y : {box->min.y, box->max.y}) {
                        for (const double z : {box->min.z, box->max.z}) {
                            reach = std::max(reach, std::hypot(x - at.x, y - at.y, z - at.z));
                        }
                    }
                }
            }
            through = reach + 1.0;
        }
    }
    kernel::NamedShape result = body;
    const double before = kernel::volume(body.shape);
    for (const sketch::Entity* point : points) {
        kernel::NamedShape tool;
        try {
            tool = kernel::holeTool(kernel::toWorld(sketch->plane, point->x, point->y), direction,
                                    shape, through, tag, std::to_string(point->id));
        } catch (const std::invalid_argument& error) {
            throw FeatureFailure(capitalized(error.what()) + ".");
        }
        try {
            result = kernel::combine(result, tool, kernel::Combination::Cut);
        } catch (const kernel::Error&) {
            throw FeatureFailure("The holes take away all that is left of the body.");
        }
    }
    if (std::abs(before - kernel::volume(result.shape)) <= 1e-9 * std::max(before, 1.0)) {
        const Body* target = document.findBody(feature.body);
        throw FeatureFailure("The holes do not reach " +
                             (target != nullptr ? target->name : std::string("the body")) +
                             ". Flip them if they go the wrong way.");
    }
    return result;
}

kernel::NamedShape placed(const Feature& feature, const Document& document,
                          const BodyStates& bodies, const kernel::NamedShape& made) {
    switch (feature.operation) {
    case Operation::NewBody:
        return made;
    case Operation::Join:
        return kernel::combine(targetOf(feature, document, bodies), made,
                               kernel::Combination::Join);
    case Operation::Cut: {
        const kernel::NamedShape& target = targetOf(feature, document, bodies);
        kernel::NamedShape cut = kernel::combine(target, made, kernel::Combination::Cut);
        // A cut that takes nothing away is a mistake worth telling: the tool misses the body.
        const double before = kernel::volume(target.shape);
        if (std::abs(before - kernel::volume(cut.shape)) <= 1e-9 * std::max(before, 1.0)) {
            const Body* body = document.findBody(feature.body);
            throw FeatureFailure("It does not reach " +
                                 (body != nullptr ? body->name : std::string("the body")) +
                                 ", so there is nothing to cut away.");
        }
        return cut;
    }
    case Operation::Intersect:
        return kernel::combine(targetOf(feature, document, bodies), made,
                               kernel::Combination::Intersect);
    }
    return made;
}

} // namespace

std::vector<kernel::NamedShape> solidsOf(const kernel::NamedShape& result, const BodyStates& bodies,
                                         ObjectId body) {
    std::vector<kernel::NamedShape> solids = kernel::separated(result);
    const auto before = bodies.find(body);
    if (solids.size() < 2 || before == bodies.end()) {
        return solids;
    }
    const std::vector<std::string>& names = before->second.faceNames;
    const auto own = std::find_if(solids.begin(), solids.end(), [&names](const auto& solid) {
        return std::find_first_of(solid.faceNames.begin(), solid.faceNames.end(), names.begin(),
                                  names.end()) != solid.faceNames.end();
    });
    if (own != solids.end()) {
        std::rotate(solids.begin(), own, own + 1);
    }
    return solids;
}

PlaneState referencePlane(const std::string& name, const Feature& feature, const Document& document,
                          const BodyStates& bodies);

// The line where two planes meet. Throws if they are parallel.
kernel::Axis meetingOf(const kernel::Plane& a, const kernel::Plane& b) {
    const kernel::Vector& n1 = a.normal;
    const kernel::Vector& n2 = b.normal;
    const kernel::Vector d{n1.y * n2.z - n1.z * n2.y, n1.z * n2.x - n1.x * n2.z,
                           n1.x * n2.y - n1.y * n2.x};
    const double length2 = d.x * d.x + d.y * d.y + d.z * d.z;
    if (length2 < 1e-12) {
        throw FeatureFailure("The two planes are parallel, so they do not meet.");
    }
    const double h1 = n1.x * a.origin.x + n1.y * a.origin.y + n1.z * a.origin.z;
    const double h2 = n2.x * b.origin.x + n2.y * b.origin.y + n2.z * b.origin.z;
    // (h1 (n2 x d) + h2 (d x n1)) / |d|^2 is on both.
    const kernel::Vector u{n2.y * d.z - n2.z * d.y, n2.z * d.x - n2.x * d.z,
                           n2.x * d.y - n2.y * d.x};
    const kernel::Vector v{d.y * n1.z - d.z * n1.y, d.z * n1.x - d.x * n1.z,
                           d.x * n1.y - d.y * n1.x};
    const double length = std::sqrt(length2);
    return {{(h1 * u.x + h2 * v.x) / length2, (h1 * u.y + h2 * v.y) / length2,
             (h1 * u.z + h2 * v.z) / length2},
            {d.x / length, d.y / length, d.z / length}};
}

// A corner of the feature's body, by its name; or a construction point ("point:12").
kernel::Point cornerNamed(const std::string& name, const Feature& feature, const Document& document,
                          const BodyStates& bodies) {
    if (name.empty()) {
        throw FeatureFailure("It has fewer points than it needs. Click corners of a body, or "
                             "construction points, in the 3D view.");
    }
    if (name.rfind("point:", 0) == 0) {
        ObjectId id;
        try {
            id = ObjectId{std::stoull(name.substr(6))};
        } catch (const std::exception&) {
            throw FeatureFailure("A point it goes through is gone.");
        }
        const Feature* point = document.findFeature(id);
        const auto state = document.pointState(id);
        if (point == nullptr || !state.has_value()) {
            throw FeatureFailure(point != nullptr ? "The point " + point->name +
                                                        " does not exist at this point in the "
                                                        "timeline."
                                                  : std::string("A point it goes through is "
                                                                "gone."));
        }
        return *state;
    }
    const auto found = bodies.find(feature.body);
    const Body* body = document.findBody(feature.body);
    if (found == bodies.end() || found->second.shape.isNull()) {
        throw FeatureFailure(body != nullptr ? "The body it is placed on, " + body->name +
                                                   ", does not exist at this point in the timeline."
                                             : std::string("The body it is placed on is gone."));
    }
    const int index = kernel::findVertex(found->second, name);
    if (index < 0) {
        throw FeatureFailure(
            "A corner it goes through no longer exists: " + describeName(document, name) + ".");
    }
    return *kernel::pointOfVertex(
        kernel::subShape(found->second.shape, kernel::SubShapeKind::Vertex, index));
}

AxisState placeAxis(const Feature& feature, const Document& document, const BodyStates& bodies) {
    AxisState state;
    std::optional<kernel::BoundingBox> extent;
    const auto widen = [&extent](const std::optional<kernel::BoundingBox>& box) {
        if (!box.has_value()) {
            return;
        }
        if (!extent.has_value()) {
            extent = box;
            return;
        }
        extent->min = {std::min(extent->min.x, box->min.x), std::min(extent->min.y, box->min.y),
                       std::min(extent->min.z, box->min.z)};
        extent->max = {std::max(extent->max.x, box->max.x), std::max(extent->max.y, box->max.y),
                       std::max(extent->max.z, box->max.z)};
    };
    if (feature.axisKind == AxisKind::TwoPoints) {
        const kernel::Point a = cornerNamed(feature.reference, feature, document, bodies);
        const kernel::Point b = cornerNamed(feature.reference2, feature, document, bodies);
        const kernel::Vector d{b.x - a.x, b.y - a.y, b.z - a.z};
        const double length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (length < 1e-9) {
            throw FeatureFailure("Its two points are in the same place, so no line runs "
                                 "through them.");
        }
        state.axis = {a, {d.x / length, d.y / length, d.z / length}};
        widen(kernel::BoundingBox{{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)},
                                  {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}});
    } else if (feature.axisKind == AxisKind::TwoPlanes) {
        const PlaneState first = referencePlane(feature.reference, feature, document, bodies);
        const PlaneState second = referencePlane(feature.reference2, feature, document, bodies);
        state.axis = meetingOf(first.plane, second.plane);
        // Drawn across both.
        for (const PlaneState* each : {&first, &second}) {
            const double half = each->size / 2.0;
            widen(kernel::BoundingBox{
                {each->center.x - half, each->center.y - half, each->center.z - half},
                {each->center.x + half, each->center.y + half, each->center.z + half}});
        }
    } else if (feature.reference == "X" || feature.reference == "Y" || feature.reference == "Z") {
        state.axis = axisNamed(feature.reference, kernel::NamedShape{}, document);
        // Drawn across the model.
        for (const auto& entry : bodies) {
            widen(kernel::boundingBox(entry.second.shape));
        }
    } else {
        const auto found = bodies.find(feature.body);
        const Body* body = document.findBody(feature.body);
        if (found == bodies.end() || found->second.shape.isNull()) {
            throw FeatureFailure(body != nullptr
                                     ? "The body it is placed on, " + body->name +
                                           ", does not exist at this point in the timeline."
                                     : std::string("The body it is placed on is gone."));
        }
        kernel::Shape part;
        if (const int edge = kernel::findEdge(found->second, feature.reference); edge >= 0) {
            part = kernel::subShape(found->second.shape, kernel::SubShapeKind::Edge, edge);
        } else if (const int face = kernel::findFace(found->second, feature.reference); face >= 0) {
            part = kernel::subShape(found->second.shape, kernel::SubShapeKind::Face, face);
        } else {
            throw FeatureFailure("The edge or face it is placed along no longer exists: " +
                                 describeName(document, feature.reference) + ".");
        }
        const auto axis = kernel::axisOf(part);
        if (!axis.has_value()) {
            throw FeatureFailure(describeName(document, feature.reference) +
                                 " gives no axis: choose a straight edge, a round edge, or a "
                                 "round face.");
        }
        state.axis = *axis;
        widen(kernel::boundingBox(part));
    }
    const kernel::Point& o = state.axis.origin;
    const kernel::Vector& d = state.axis.direction;
    kernel::Point middle = o;
    if (extent.has_value()) {
        middle = {(extent->min.x + extent->max.x) / 2.0, (extent->min.y + extent->max.y) / 2.0,
                  (extent->min.z + extent->max.z) / 2.0};
        const double dx = extent->max.x - extent->min.x;
        const double dy = extent->max.y - extent->min.y;
        const double dz = extent->max.z - extent->min.z;
        state.length = std::max(20.0, 1.3 * std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    // The middle, dropped onto the line.
    const double along = (middle.x - o.x) * d.x + (middle.y - o.y) * d.y + (middle.z - o.z) * d.z;
    state.center = {o.x + d.x * along, o.y + d.y * along, o.z + d.z * along};
    return state;
}

// A plane a construction plane is placed against: an origin plane, another construction plane
// ("plane:12"), or a flat face of the feature's body. With where to draw it and how large.
PlaneState referencePlane(const std::string& name, const Feature& feature, const Document& document,
                          const BodyStates& bodies) {
    PlaneState state;
    if (name == "XY" || name == "XZ" || name == "YZ") {
        state.plane = name == "XY"   ? kernel::planeXY()
                      : name == "XZ" ? kernel::planeXZ()
                                     : kernel::planeYZ();
        // Drawn over the model, as large as the model, where there is one.
        state.center = state.plane.origin;
        std::optional<kernel::BoundingBox> all;
        for (const auto& entry : bodies) {
            const auto box = kernel::boundingBox(entry.second.shape);
            if (!box.has_value()) {
                continue;
            }
            if (!all.has_value()) {
                all = box;
                continue;
            }
            all->min = {std::min(all->min.x, box->min.x), std::min(all->min.y, box->min.y),
                        std::min(all->min.z, box->min.z)};
            all->max = {std::max(all->max.x, box->max.x), std::max(all->max.y, box->max.y),
                        std::max(all->max.z, box->max.z)};
        }
        if (all.has_value()) {
            state.center = {(all->min.x + all->max.x) / 2.0, (all->min.y + all->max.y) / 2.0,
                            (all->min.z + all->max.z) / 2.0};
            const double dx = all->max.x - all->min.x;
            const double dy = all->max.y - all->min.y;
            const double dz = all->max.z - all->min.z;
            state.size = std::max(state.size, 1.2 * std::sqrt(dx * dx + dy * dy + dz * dz));
        }
        return state;
    }
    if (name.rfind("plane:", 0) == 0) {
        ObjectId id;
        try {
            id = ObjectId{std::stoull(name.substr(6))};
        } catch (const std::exception&) {
            throw FeatureFailure("The plane it is placed against is not a plane.");
        }
        const Feature* other = document.findFeature(id);
        const auto found = document.planeState(id);
        if (other == nullptr || !found.has_value() || id == feature.id) {
            throw FeatureFailure(other != nullptr && id != feature.id
                                     ? "The plane " + other->name +
                                           " does not exist at this point in the timeline."
                                     : std::string("The plane it is placed against is gone."));
        }
        return *found;
    }
    if (name.empty()) {
        throw FeatureFailure("It has nothing to be placed against.");
    }
    const auto found = bodies.find(feature.body);
    const Body* body = document.findBody(feature.body);
    if (found == bodies.end() || found->second.shape.isNull()) {
        throw FeatureFailure(body != nullptr ? "The body it is placed on, " + body->name +
                                                   ", does not exist at this point in the timeline."
                                             : std::string("The body it is placed on is gone."));
    }
    const int index = kernel::findFace(found->second, name);
    if (index < 0) {
        throw FeatureFailure(
            "The face it is placed on no longer exists: " + describeName(document, name) + ".");
    }
    const kernel::Shape face =
        kernel::subShape(found->second.shape, kernel::SubShapeKind::Face, index);
    const auto plane = kernel::planeOfFace(face);
    if (!plane.has_value()) {
        throw FeatureFailure("The face it is placed on, " + describeName(document, name) +
                             ", is not flat.");
    }
    state.plane = *plane;
    state.center = plane->origin;
    if (const auto box = kernel::boundingBox(face)) {
        state.center = {(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                        (box->min.z + box->max.z) / 2.0};
        const double dx = box->max.x - box->min.x;
        const double dy = box->max.y - box->min.y;
        const double dz = box->max.z - box->min.z;
        state.size = std::max(20.0, 1.2 * std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    return state;
}

namespace {

double dot(const kernel::Vector& a, const kernel::Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
kernel::Vector cross(const kernel::Vector& a, const kernel::Vector& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
kernel::Vector scaled(const kernel::Vector& a, double k) {
    return {a.x * k, a.y * k, a.z * k};
}
kernel::Vector plus(const kernel::Vector& a, const kernel::Vector& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
kernel::Vector unitOf(const kernel::Vector& a) {
    const double length = std::sqrt(dot(a, a));
    return length > 1e-12 ? scaled(a, 1.0 / length) : a;
}
kernel::Vector between(const kernel::Point& from, const kernel::Point& to) {
    return {to.x - from.x, to.y - from.y, to.z - from.z};
}
kernel::Point moved(const kernel::Point& p, const kernel::Vector& by) {
    return {p.x + by.x, p.y + by.y, p.z + by.z};
}

// A direction in the plane square to the normal, kept as near to `toward` as can be.
kernel::Vector inPlane(const kernel::Vector& normal, const kernel::Vector& toward) {
    kernel::Vector x = plus(toward, scaled(normal, -dot(toward, normal)));
    if (dot(x, x) < 1e-18) {
        x = std::abs(normal.x) < 0.9 ? kernel::Vector{1.0, 0.0, 0.0}
                                     : kernel::Vector{0.0, 1.0, 0.0};
        x = plus(x, scaled(normal, -dot(x, normal)));
    }
    return unitOf(x);
}

} // namespace

// A plane touching a round face: at the face's middle, turned `angle` degrees about its axis.
PlaneState tangentPlane(const Feature& feature, const Document& document,
                        const BodyStates& bodies) {
    const std::string& name = feature.reference;
    if (name == "XY" || name == "XZ" || name == "YZ" || name.rfind("plane:", 0) == 0) {
        throw FeatureFailure("A tangent plane touches a round face: click the side of a "
                             "cylinder, or a sphere.");
    }
    const auto found = bodies.find(feature.body);
    const Body* body = document.findBody(feature.body);
    if (found == bodies.end() || found->second.shape.isNull()) {
        throw FeatureFailure(body != nullptr ? "The body it is placed on, " + body->name +
                                                   ", does not exist at this point in the timeline."
                                             : std::string("The body it touches is gone."));
    }
    const int index = kernel::findFace(found->second, feature.reference);
    if (index < 0) {
        throw FeatureFailure("The face it touches no longer exists: " +
                             describeName(document, feature.reference) + ".");
    }
    const kernel::Shape face =
        kernel::subShape(found->second.shape, kernel::SubShapeKind::Face, index);
    const auto axis = kernel::axisOf(face);
    const auto radius = kernel::radiusOf(face);
    if (!axis.has_value() || !radius.has_value()) {
        throw FeatureFailure(describeName(document, feature.reference) +
                             " is not round: choose the side of a cylinder, or a sphere.");
    }
    if (!std::isfinite(feature.angle)) {
        throw FeatureFailure("Its angle is not a number.");
    }
    const kernel::Vector along = unitOf(axis->direction);
    // Out from the axis toward the middle of the face; for a whole cylinder, whose middle is
    // on the axis, square to the axis and to Z (or X).
    kernel::Point middle = axis->origin;
    double size = 20.0;
    if (const auto box = kernel::boundingBox(face)) {
        middle = {(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                  (box->min.z + box->max.z) / 2.0};
        const double dx = box->max.x - box->min.x;
        const double dy = box->max.y - box->min.y;
        const double dz = box->max.z - box->min.z;
        size = std::max(20.0, 1.2 * std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    const kernel::Vector offAxis = between(axis->origin, middle);
    const kernel::Point foot = moved(axis->origin, scaled(along, dot(offAxis, along)));
    kernel::Vector out = between(foot, middle);
    if (dot(out, out) < 1e-12) {
        out = cross(along, {0.0, 0.0, 1.0});
        if (dot(out, out) < 1e-12) {
            out = cross(along, {1.0, 0.0, 0.0});
        }
    }
    out = unitOf(out);
    const kernel::Vector side = cross(along, out);
    const double turn = feature.angle * 3.14159265358979323846 / 180.0;
    const kernel::Vector normal =
        unitOf(plus(scaled(out, std::cos(turn)), scaled(side, std::sin(turn))));
    const kernel::Point touch = moved(foot, scaled(normal, *radius));
    PlaneState state;
    state.plane = kernel::makePlane(touch, normal, along);
    state.center = touch;
    state.size = size;
    return state;
}

PlaneState placePlane(const Feature& feature, const Document& document, const BodyStates& bodies) {
    if (feature.planeKind == PlaneKind::Tangent) {
        return tangentPlane(feature, document, bodies);
    }
    if (feature.planeKind == PlaneKind::ThreePoints) {
        const kernel::Point a = cornerNamed(feature.reference, feature, document, bodies);
        const kernel::Point b = cornerNamed(feature.reference2, feature, document, bodies);
        const kernel::Point c = cornerNamed(feature.reference3, feature, document, bodies);
        const kernel::Vector ab = between(a, b);
        const kernel::Vector ac = between(a, c);
        const kernel::Vector normal = cross(ab, ac);
        if (dot(normal, normal) < 1e-12 * std::max(1.0, dot(ab, ab) * dot(ac, ac))) {
            throw FeatureFailure("Its three points are in a line, so no one plane goes through "
                                 "them.");
        }
        PlaneState state;
        state.plane = kernel::makePlane(a, unitOf(normal), unitOf(ab));
        state.center = {(a.x + b.x + c.x) / 3.0, (a.y + b.y + c.y) / 3.0, (a.z + b.z + c.z) / 3.0};
        const double widest =
            std::sqrt(std::max({dot(ab, ab), dot(ac, ac), dot(between(b, c), between(b, c))}));
        state.size = std::max(20.0, 1.5 * widest);
        return state;
    }
    if (feature.planeKind == PlaneKind::AlongPath) {
        const SketchItem* path = document.findSketch(feature.pathSketch);
        if (path == nullptr) {
            throw FeatureFailure("The sketch of its path is gone.");
        }
        const kernel::Shape curves = sketchShape(*path, SketchPart::Ordinary);
        if (curves.isNull()) {
            throw FeatureFailure("Its path, " + path->name + ", has no curves.");
        }
        if (!std::isfinite(feature.pathPosition) || feature.pathPosition < 0.0 ||
            feature.pathPosition > 1.0) {
            throw FeatureFailure("How far along its path it is has to be from 0 to 1.");
        }
        const kernel::PathPlace place =
            kernel::placeAlongPath(curves, feature.pathPosition, feature.flipped);
        const kernel::Vector& t = place.tangent;
        // Its x direction lies in the plane of the path's sketch, which the path lies in, so
        // that a sketch on it stands upright.
        kernel::Vector x = cross(path->plane.normal, t);
        if (dot(x, x) < 1e-12 && place.planeNormal.has_value()) {
            x = cross(*place.planeNormal, t);
        }
        if (dot(x, x) < 1e-12) {
            x = inPlane(t, std::abs(t.z) < 0.9 ? kernel::Vector{0.0, 0.0, 1.0}
                                               : kernel::Vector{1.0, 0.0, 0.0});
        }
        PlaneState state;
        state.plane = kernel::makePlane(place.point, t, unitOf(x));
        state.center = place.point;
        state.size = std::max(20.0, 0.25 * kernel::pathLength(curves));
        return state;
    }
    PlaneState state = referencePlane(feature.reference, feature, document, bodies);
    kernel::Plane base = state.plane;
    const auto dropCenter = [&state](const kernel::Plane& onto) {
        const kernel::Vector& n = onto.normal;
        const double above = dot(between(onto.origin, state.center), n);
        state.center = moved(state.center, scaled(n, -above));
    };
    switch (feature.planeKind) {
    case PlaneKind::Offset: {
        if (!std::isfinite(feature.distance)) {
            throw FeatureFailure("Its distance is not a number.");
        }
        base.origin = moved(base.origin, scaled(base.normal, feature.distance));
        break;
    }
    case PlaneKind::AtAngle: {
        if (!std::isfinite(feature.angle)) {
            throw FeatureFailure("Its angle is not a number.");
        }
        kernel::NamedShape body;
        if (const auto found = bodies.find(feature.body); found != bodies.end()) {
            body = found->second;
        }
        const kernel::Axis axis = axisNamed(feature.reference2, body, document);
        const kernel::Vector u = unitOf(axis.direction);
        const kernel::Vector& n = base.normal;
        // The axis has to lie across the plane's normal for a turn about it to mean anything.
        const kernel::Vector across = plus(n, scaled(u, -dot(n, u)));
        if (dot(across, across) < 1e-12) {
            throw FeatureFailure("Its axis is square to the plane it turns from, so there is no "
                                 "angle to turn by.");
        }
        // The plane through the axis that is square to the reference, turned by the angle:
        // at 0 degrees it is the reference moved onto the axis.
        const double a = feature.angle * pi / 180.0;
        const kernel::Vector n0 = unitOf(across);
        const kernel::Vector side = cross(u, n0);
        const kernel::Vector normal = plus(scaled(n0, std::cos(a)), scaled(side, std::sin(a)));
        base = kernel::makePlane(axis.origin, normal, inPlane(normal, u));
        // Drawn by the axis, near where the reference was drawn.
        const double along = dot(between(axis.origin, state.center), u);
        state.center = moved(axis.origin, scaled(u, along));
        break;
    }
    case PlaneKind::Midplane: {
        const PlaneState other = referencePlane(feature.reference2, feature, document, bodies);
        const kernel::Vector n1 = base.normal;
        kernel::Vector n2 = other.plane.normal;
        // Facing the same way, so that "halfway" means between them.
        if (dot(n1, n2) < 0.0) {
            n2 = scaled(n2, -1.0);
        }
        const double gap = dot(between(base.origin, other.plane.origin), n1);
        const kernel::Vector line = cross(n1, n2);
        if (dot(line, line) < 1e-12) {
            if (std::abs(gap) < 1e-9) {
                throw FeatureFailure("Its two planes are the same plane, so there is nothing to "
                                     "be halfway between.");
            }
            base.origin = moved(base.origin, scaled(n1, gap / 2.0));
        } else {
            // Through the line where they meet, halving the angle between them.
            const double d1 = dot(between({0.0, 0.0, 0.0}, base.origin), n1);
            const double d2 = dot(between({0.0, 0.0, 0.0}, other.plane.origin), n2);
            const double c = dot(n1, n2);
            const double det = 1.0 - c * c;
            const kernel::Vector p =
                plus(scaled(n1, (d1 - d2 * c) / det), scaled(n2, (d2 - d1 * c) / det));
            const kernel::Vector normal = unitOf(plus(n1, n2));
            base = kernel::makePlane({p.x, p.y, p.z}, normal, inPlane(normal, unitOf(line)));
        }
        state.center = {(state.center.x + other.center.x) / 2.0,
                        (state.center.y + other.center.y) / 2.0,
                        (state.center.z + other.center.z) / 2.0};
        state.size = std::max(state.size, other.size);
        break;
    }
    case PlaneKind::Tangent:
    case PlaneKind::ThreePoints:
    case PlaneKind::AlongPath:
        break;
    }
    dropCenter(base);
    state.plane = base;
    return state;
}

kernel::Point placePoint(const Feature& feature, const Document& document,
                         const BodyStates& bodies) {
    // An edge or a face of the feature's body, by its name.
    const auto partNamed = [&](const std::string& name, bool facesToo) {
        if (name.empty()) {
            throw FeatureFailure(facesToo ? "It has no edge or face to be placed at. Click one "
                                            "in the 3D view."
                                          : "It has no edge to be placed on. Click one in the "
                                            "3D view.");
        }
        const kernel::NamedShape& body = targetOf(feature, document, bodies);
        if (const int edge = kernel::findEdge(body, name); edge >= 0) {
            return kernel::subShape(body.shape, kernel::SubShapeKind::Edge, edge);
        }
        if (facesToo) {
            if (const int face = kernel::findFace(body, name); face >= 0) {
                return kernel::subShape(body.shape, kernel::SubShapeKind::Face, face);
            }
        }
        throw FeatureFailure("The " + std::string(facesToo ? "edge or face" : "edge") +
                             " it is placed on no longer exists: " + describeName(document, name) +
                             ".");
    };
    switch (feature.pointKind) {
    case PointKind::Corner:
        return cornerNamed(feature.reference, feature, document, bodies);
    case PointKind::Center: {
        const auto center = kernel::centerOf(partNamed(feature.reference, true));
        if (!center.has_value()) {
            throw FeatureFailure(describeName(document, feature.reference) +
                                 " has no center: choose a round edge, or a round or flat "
                                 "face.");
        }
        return *center;
    }
    case PointKind::EdgeAndPlane: {
        const kernel::Shape edge = partNamed(feature.reference, false);
        const PlaneState plane = referencePlane(feature.reference2, feature, document, bodies);
        const auto at = kernel::crossingPoint(edge, plane.plane);
        if (!at.has_value()) {
            throw FeatureFailure("Its edge does not cross its plane: it runs alongside it, or "
                                 "stops short of it.");
        }
        return *at;
    }
    case PointKind::ThreePlanes: {
        const PlaneState a = referencePlane(feature.reference, feature, document, bodies);
        const PlaneState b = referencePlane(feature.reference2, feature, document, bodies);
        const PlaneState c = referencePlane(feature.reference3, feature, document, bodies);
        kernel::Axis line;
        try {
            line = meetingOf(a.plane, b.plane);
        } catch (const FeatureFailure&) {
            throw FeatureFailure("Its first two planes are parallel, so they do not meet.");
        }
        const kernel::Vector& n = c.plane.normal;
        const kernel::Vector& d = line.direction;
        const double across = n.x * d.x + n.y * d.y + n.z * d.z;
        if (std::abs(across) < 1e-9) {
            throw FeatureFailure("Its third plane runs alongside where the other two meet, so "
                                 "the three do not meet in one point.");
        }
        const kernel::Point& o = line.origin;
        const double t = (n.x * (c.plane.origin.x - o.x) + n.y * (c.plane.origin.y - o.y) +
                          n.z * (c.plane.origin.z - o.z)) /
                         across;
        return {o.x + d.x * t, o.y + d.y * t, o.z + d.z * t};
    }
    }
    throw FeatureFailure("It is a point of an unknown kind.");
}

kernel::Plane placeSketch(const SketchItem& sketch, const Document& document,
                          const BodyStates& bodies,
                          const std::unordered_map<ObjectId, PlaneState>& planes) {
    if (const Feature* plane = document.findFeature(sketch.attachedTo)) {
        const auto found = planes.find(plane->id);
        if (found == planes.end()) {
            throw FeatureFailure("The plane it is drawn on, " + plane->name +
                                 ", does not exist at this point in the timeline.");
        }
        return found->second.plane;
    }
    const Body* body = document.findBody(sketch.attachedTo);
    const auto found = bodies.find(sketch.attachedTo);
    if (body == nullptr) {
        throw FeatureFailure("What it was drawn on is gone.");
    }
    if (found == bodies.end() || found->second.shape.isNull()) {
        throw FeatureFailure("The body it was drawn on, " + body->name +
                             ", does not exist at this point in the timeline.");
    }
    const int index = kernel::findFace(found->second, sketch.attachedFace);
    if (index < 0) {
        throw FeatureFailure("The face it was drawn on no longer exists: " +
                             describeName(document, sketch.attachedFace) + ".");
    }
    const auto plane = kernel::planeOfFace(
        kernel::subShape(found->second.shape, kernel::SubShapeKind::Face, index));
    if (!plane.has_value()) {
        throw FeatureFailure("The face it was drawn on is no longer flat.");
    }
    return *plane;
}

std::string tagOf(const Feature& feature) {
    return feature.tag.empty() ? std::to_string(feature.id.value) : feature.tag;
}

std::string tagOf(const Body& body) {
    return body.tag.empty() ? std::to_string(body.id.value) : body.tag;
}

std::string describeName(const Document& document, const std::string& name) {
    // A corner is named by the faces that meet there: "corner:a|b|c#0".
    if (name.rfind("corner:", 0) == 0) {
        const std::size_t hash = name.rfind('#');
        const std::string faces =
            name.substr(7, hash == std::string::npos ? std::string::npos : hash - 7);
        std::vector<std::string> described;
        std::size_t start = 0;
        while (start <= faces.size()) {
            const std::size_t bar = faces.find('|', start);
            const std::string face =
                faces.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
            if (!face.empty()) {
                described.push_back(describeFace(document, face));
            }
            if (bar == std::string::npos) {
                break;
            }
            start = bar + 1;
        }
        std::string text = "the corner where ";
        for (std::size_t i = 0; i < described.size(); ++i) {
            text += (i == 0 ? "" : i + 1 == described.size() ? " and " : ", ") + described[i];
        }
        return text + " meet";
    }
    // An edge is named by the faces it lies between: "a|b#0".
    const std::size_t hash = name.rfind('#');
    const std::string faces = hash == std::string::npos ? name : name.substr(0, hash);
    const std::size_t bar = faces.find('|');
    if (bar == std::string::npos) {
        return describeFace(document, faces);
    }
    return "the edge between " + describeFace(document, faces.substr(0, bar)) + " and " +
           describeFace(document, faces.substr(bar + 1));
}

// What a split cuts with: a plane, or the faces of a shape.
struct Cutter {
    std::optional<kernel::Plane> plane;
    kernel::Shape shape;
};

// A split's cutter: the curves of its sketch pulled both ways far enough to cross the body, the
// surface or other body `tools`, or else the plane `reference`.
Cutter cutterOf(const Feature& feature, const kernel::NamedShape& body, const Document& document,
                const BodyStates& bodies, const std::string& tag) {
    if (feature.sketch.isValid()) {
        const SketchItem* sketch = document.findSketch(feature.sketch);
        if (sketch == nullptr) {
            throw FeatureFailure("The sketch it splits along is gone.");
        }
        const std::vector<kernel::OutlineCurve> curves = sketchCurves(*sketch);
        if (curves.empty()) {
            throw FeatureFailure("Its sketch, " + sketch->name + ", has no curves.");
        }
        double reach = 1.0;
        if (const auto box = kernel::boundingBox(body.shape)) {
            const kernel::Point& o = sketch->plane.origin;
            const double far =
                std::hypot(std::max(std::abs(box->min.x - o.x), std::abs(box->max.x - o.x)),
                           std::max(std::abs(box->min.y - o.y), std::abs(box->max.y - o.y)),
                           std::max(std::abs(box->min.z - o.z), std::abs(box->max.z - o.z)));
            reach = far + 1.0;
        }
        return {std::nullopt,
                kernel::pullSurface(sketch->plane, curves, -reach, reach, tag + "/along").shape};
    }
    if (!feature.tools.empty()) {
        // A surface, or the faces of another body.
        const ObjectId id = feature.tools.front();
        const Body* other = document.findBody(id);
        if (id == feature.body) {
            throw FeatureFailure("A body cannot be split with itself.");
        }
        const auto found = bodies.find(id);
        if (found == bodies.end() || found->second.shape.isNull()) {
            throw FeatureFailure(other != nullptr
                                     ? "The body " + other->name +
                                           " does not exist at this point in the timeline."
                                     : std::string("The body it splits with is gone."));
        }
        return {std::nullopt, found->second.shape};
    }
    return {planeNamed(feature.reference, body, document), {}};
}

kernel::NamedShape evaluate(const Feature& feature, const Document& document,
                            const BodyStates& bodies, kernel::NamedShape* tool) {
    const auto keep = [tool](kernel::NamedShape made) {
        if (tool != nullptr) {
            *tool = made;
        }
        return made;
    };
    const std::string tag = tagOf(feature);
    try {
        switch (feature.kind) {
        case FeatureKind::Pull:
        case FeatureKind::Revolve:
        case FeatureKind::Loft:
        case FeatureKind::Sweep:
            return placed(feature, document, bodies, keep(madeBy(feature, document, &bodies)));
        case FeatureKind::Mirror:
        case FeatureKind::RectangularPattern:
        case FeatureKind::CircularPattern:
        case FeatureKind::PathPattern:
            return copiesOf(feature, document, targetOf(feature, document, bodies), bodies);
        case FeatureKind::Plane:
            throw FeatureFailure("A construction plane makes no solid.");
        case FeatureKind::Axis:
            throw FeatureFailure("A construction axis makes no solid.");
        case FeatureKind::Point:
            throw FeatureFailure("A construction point makes no solid.");
        case FeatureKind::Hole:
            return drilled(feature, document, targetOf(feature, document, bodies));
        case FeatureKind::Fillet:
        case FeatureKind::Chamfer: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.edges.empty()) {
                throw FeatureFailure("It has no edges to work on.");
            }
            if (!std::isfinite(feature.size) || feature.size <= 1e-7) {
                throw FeatureFailure("Its size has to be more than zero.");
            }
            const std::vector<std::string> names = kernel::edgeNames(body);
            std::vector<int> edges;
            for (const std::string& name : feature.edges) {
                const auto found = std::find(names.begin(), names.end(), name);
                if (found == names.end()) {
                    throw FeatureFailure("An edge it works on no longer exists: " +
                                         describeName(document, name) + ".");
                }
                edges.push_back(static_cast<int>(found - names.begin()));
            }
            return feature.kind == FeatureKind::Fillet
                       ? kernel::fillet(body, edges, feature.size, tag)
                       : kernel::chamfer(body, edges, feature.size, tag, feature.size2);
        }
        case FeatureKind::ExtendSurface: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.edges.empty()) {
                throw FeatureFailure("It has no edges to extend.");
            }
            if (!std::isfinite(feature.distance) || feature.distance <= 1e-7) {
                throw FeatureFailure("Its distance has to be more than zero.");
            }
            const std::vector<std::string> names = kernel::edgeNames(body);
            std::vector<int> edges;
            for (const std::string& name : feature.edges) {
                const auto found = std::find(names.begin(), names.end(), name);
                if (found == names.end()) {
                    throw FeatureFailure("An edge it extends no longer exists: " +
                                         describeName(document, name) + ".");
                }
                edges.push_back(static_cast<int>(found - names.begin()));
            }
            return kernel::extendSurface(body, edges, feature.distance, tag);
        }
        case FeatureKind::FillSurface: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.edges.empty()) {
                throw FeatureFailure("It has no edges to fill between.");
            }
            const std::vector<std::string> names = kernel::edgeNames(body);
            std::vector<int> edges;
            for (const std::string& name : feature.edges) {
                const auto found = std::find(names.begin(), names.end(), name);
                if (found == names.end()) {
                    throw FeatureFailure("An edge it fills to no longer exists: " +
                                         describeName(document, name) + ".");
                }
                edges.push_back(static_cast<int>(found - names.begin()));
            }
            return kernel::fillSurface(body, edges, feature.tangent, tag);
        }
        case FeatureKind::OffsetFace:
        case FeatureKind::MoveFace:
        case FeatureKind::DeleteFace: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.faces.empty()) {
                throw FeatureFailure("It has no faces to work on.");
            }
            std::vector<int> faces;
            for (const std::string& name : feature.faces) {
                const int face = kernel::findFace(body, name);
                if (face < 0) {
                    throw FeatureFailure("A face it works on no longer exists: " +
                                         describeName(document, name) + ".");
                }
                faces.push_back(face);
            }
            if (feature.kind == FeatureKind::DeleteFace) {
                return kernel::removeFaces(body, faces, tag);
            }
            if (!std::isfinite(feature.distance) || std::abs(feature.distance) < 1e-7) {
                throw FeatureFailure("Its distance has to be other than zero.");
            }
            if (feature.kind == FeatureKind::OffsetFace) {
                return kernel::offsetFaces(body, faces, feature.distance, tag);
            }
            const kernel::Vector d = axisNamed(feature.reference, body, document).direction;
            const double length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (!(length > 1e-12)) {
                throw FeatureFailure("Its direction is not a direction.");
            }
            const double scale = feature.distance / length;
            return kernel::moveFaces(body, faces, {d.x * scale, d.y * scale, d.z * scale}, tag);
        }
        case FeatureKind::Draft: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.faces.empty()) {
                throw FeatureFailure("It has no faces to tilt.");
            }
            if (!std::isfinite(feature.angle) || std::abs(feature.angle) < 1e-7 ||
                std::abs(feature.angle) >= 89.0) {
                throw FeatureFailure("Its angle has to be more than zero and less than 89 "
                                     "degrees either way.");
            }
            std::vector<int> faces;
            for (const std::string& name : feature.faces) {
                const int face = kernel::findFace(body, name);
                if (face < 0) {
                    throw FeatureFailure(
                        "A face it tilts no longer exists: " + describeName(document, name) + ".");
                }
                faces.push_back(face);
            }
            const kernel::Plane neutral = planeNamed(feature.reference, body, document);
            return kernel::draft(body, faces, neutral, feature.angle * pi / 180.0, tag);
        }
        case FeatureKind::Rib: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            const SketchItem* sketch = document.findSketch(feature.sketch);
            if (sketch == nullptr) {
                throw FeatureFailure("The sketch of its line is gone.");
            }
            const std::vector<kernel::OutlineCurve> curves = sketchCurves(*sketch);
            if (curves.empty()) {
                throw FeatureFailure("Its sketch, " + sketch->name + ", has no curves.");
            }
            if (!std::isfinite(feature.size) || feature.size <= 1e-6) {
                throw FeatureFailure("Its thickness has to be more than zero.");
            }
            return kernel::rib(sketch->plane, curves, body, feature.size, feature.flipped, tag);
        }
        case FeatureKind::Web: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            const SketchItem* sketch = document.findSketch(feature.sketch);
            if (sketch == nullptr) {
                throw FeatureFailure("The sketch of its lines is gone.");
            }
            const std::vector<kernel::OutlineCurve> curves = sketchCurves(*sketch);
            if (curves.empty()) {
                throw FeatureFailure("Its sketch, " + sketch->name + ", has no curves.");
            }
            if (!std::isfinite(feature.size) || feature.size <= 1e-6) {
                throw FeatureFailure("Its thickness has to be more than zero.");
            }
            if (!std::isfinite(feature.distance) || feature.distance <= 1e-6) {
                throw FeatureFailure("Its depth has to be more than zero.");
            }
            try {
                return kernel::web(sketch->plane, curves, body, feature.size,
                                   feature.flipped ? feature.distance : -feature.distance, tag);
            } catch (const kernel::Error& error) {
                if (std::string(error.what()).find("does not reach") == std::string::npos) {
                    throw;
                }
                throw FeatureFailure(
                    "It does not reach the body. Draw its lines over the body or across a "
                    "hollow in it, and flip its direction if it goes away from the body.");
            }
        }
        case FeatureKind::SplitBody: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            const Cutter cutter = cutterOf(feature, body, document, bodies, tag);
            return cutter.plane.has_value() ? kernel::split(body, *cutter.plane, tag)
                                            : kernel::splitBy(body, cutter.shape, tag);
        }
        case FeatureKind::TrimSurface: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            const Cutter cutter = cutterOf(feature, body, document, bodies, tag);
            return cutter.plane.has_value()
                       ? kernel::trimSurface(body, *cutter.plane, feature.flipped, tag)
                       : kernel::trimSurface(body, cutter.shape, feature.flipped, tag);
        }
        case FeatureKind::SplitFace: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            std::vector<int> faces;
            for (const std::string& name : feature.faces) {
                const int index = kernel::findFace(body, name);
                if (index < 0) {
                    throw FeatureFailure(
                        "A face it splits no longer exists: " + describeName(document, name) + ".");
                }
                faces.push_back(index);
            }
            if (faces.empty()) {
                throw FeatureFailure("It has no faces to split.");
            }
            const Cutter cutter = cutterOf(feature, body, document, bodies, tag);
            return cutter.plane.has_value() ? kernel::splitFaces(body, faces, *cutter.plane, tag)
                                            : kernel::splitFaces(body, faces, cutter.shape, tag);
        }
        case FeatureKind::ReplaceFace: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            std::vector<int> faces;
            for (const std::string& name : feature.faces) {
                const int index = kernel::findFace(body, name);
                if (index < 0) {
                    throw FeatureFailure("A face it replaces no longer exists: " +
                                         describeName(document, name) + ".");
                }
                faces.push_back(index);
            }
            if (faces.empty()) {
                throw FeatureFailure("It has no faces to replace.");
            }
            const Cutter cutter = cutterOf(feature, body, document, bodies, tag);
            return cutter.plane.has_value() ? kernel::replaceFaces(body, faces, *cutter.plane, tag)
                                            : kernel::replaceFaces(body, faces, cutter.shape, tag);
        }
        case FeatureKind::Combine: {
            kernel::NamedShape body = targetOf(feature, document, bodies);
            if (feature.tools.empty()) {
                throw FeatureFailure("It has no bodies to combine with.");
            }
            const kernel::Combination how =
                feature.operation == Operation::Cut         ? kernel::Combination::Cut
                : feature.operation == Operation::Intersect ? kernel::Combination::Intersect
                                                            : kernel::Combination::Join;
            for (const ObjectId id : feature.tools) {
                const auto found = bodies.find(id);
                const Body* other = document.findBody(id);
                if (id == feature.body) {
                    throw FeatureFailure("A body cannot be combined with itself.");
                }
                if (found == bodies.end() || found->second.shape.isNull()) {
                    throw FeatureFailure(other != nullptr
                                             ? "The body " + other->name +
                                                   " does not exist at this point in the timeline."
                                             : std::string("A body it combines is gone."));
                }
                body = kernel::combine(body, found->second, how);
            }
            if (kernel::volume(body.shape) <= 1e-12) {
                throw FeatureFailure("Nothing is left of the body.");
            }
            return body;
        }
        case FeatureKind::MoveBody: {
            const kernel::NamedShape* source = nullptr;
            if (feature.copy) {
                const auto found =
                    feature.tools.empty() ? bodies.end() : bodies.find(feature.tools.front());
                if (found == bodies.end() || found->second.shape.isNull()) {
                    throw FeatureFailure("The body it copies does not exist at this point in the "
                                         "timeline.");
                }
                source = &found->second;
            } else {
                source = &targetOf(feature, document, bodies);
            }
            if (!std::isfinite(feature.moveX) || !std::isfinite(feature.moveY) ||
                !std::isfinite(feature.moveZ) || !std::isfinite(feature.angle)) {
                throw FeatureFailure("How far it moves is not a number.");
            }
            if (!std::isfinite(feature.scale) || feature.scale <= 1e-6) {
                throw FeatureFailure("Its scale has to be more than zero.");
            }
            kernel::NamedShape sized = *source;
            if (std::abs(feature.scale - 1.0) > 1e-12) {
                const auto box = kernel::boundingBox(source->shape);
                const kernel::Point middle = box.has_value()
                                                 ? kernel::Point{(box->min.x + box->max.x) / 2.0,
                                                                 (box->min.y + box->max.y) / 2.0,
                                                                 (box->min.z + box->max.z) / 2.0}
                                                 : kernel::Point{};
                sized.shape = kernel::scaled(source->shape, middle, feature.scale);
            }
            source = &sized;
            kernel::Placement where =
                kernel::translation({feature.moveX, feature.moveY, feature.moveZ});
            if (!feature.reference.empty() && std::abs(feature.angle) > 1e-12) {
                const kernel::Axis about = axisNamed(feature.reference, *source, document);
                // Moved first, then turned about the axis where it stands.
                where = kernel::rotation(about, feature.angle * pi / 180.0) * where;
            }
            return kernel::NamedShape{kernel::placed(source->shape, where), source->faceNames};
        }
        case FeatureKind::Pipe:
        case FeatureKind::Coil:
        case FeatureKind::Text: {
            kernel::NamedShape made;
            if (feature.kind == FeatureKind::Text) {
                const SketchItem* sketch = document.findSketch(feature.sketch);
                if (sketch == nullptr) {
                    throw FeatureFailure("The sketch it is written on is gone.");
                }
                if (feature.text.find_first_not_of(" \t\n") == std::string::npos) {
                    throw FeatureFailure("It has no text.");
                }
                if (!std::isfinite(feature.size) || feature.size <= 1e-6) {
                    throw FeatureFailure("Its height has to be more than zero.");
                }
                if (!std::isfinite(feature.distance) || std::abs(feature.distance) < 1e-7) {
                    throw FeatureFailure("Its depth is zero.");
                }
                made = kernel::textSolid(sketch->plane, feature.textU, feature.textV, feature.text,
                                         feature.size, 0.0, feature.distance, feature.font, tag);
            } else if (feature.kind == FeatureKind::Pipe) {
                const SketchItem* path = document.findSketch(feature.pathSketch);
                if (path == nullptr) {
                    throw FeatureFailure("The sketch of its path is gone.");
                }
                const kernel::Shape curves = sketchShape(*path, SketchPart::Ordinary);
                if (curves.isNull()) {
                    throw FeatureFailure("Its path, " + path->name + ", has no curves.");
                }
                made = kernel::pipe(curves, feature.size, feature.wall, tag);
            } else {
                const kernel::Axis about =
                    axisNamed(feature.reference, kernel::NamedShape{}, document);
                made = kernel::coil(about, feature.size, feature.pitch, feature.turns,
                                    feature.section, tag);
            }
            return placed(feature, document, bodies, keep(made));
        }
        case FeatureKind::SurfacePull: {
            const SketchItem* sketch = document.findSketch(feature.sketch);
            if (sketch == nullptr) {
                throw FeatureFailure("The sketch it was made from is gone.");
            }
            const std::vector<kernel::OutlineCurve> curves = sketchCurves(*sketch);
            if (curves.empty()) {
                throw FeatureFailure("Its sketch, " + sketch->name + ", has no curves.");
            }
            const double from = feature.symmetric ? -feature.distance / 2.0 : 0.0;
            const double to = feature.symmetric ? feature.distance / 2.0 : feature.distance;
            if (!std::isfinite(feature.distance) || std::abs(feature.distance) < 1e-7) {
                throw FeatureFailure("Its distance is zero.");
            }
            return kernel::pullSurface(sketch->plane, curves, from, to, tag);
        }
        case FeatureKind::SurfaceLoft: {
            std::vector<std::vector<kernel::OutlineCurve>> chains;
            for (const ObjectId id : sketchesOf(feature)) {
                const SketchItem* sketch = document.findSketch(id);
                if (sketch == nullptr) {
                    throw FeatureFailure("A sketch it goes through is gone.");
                }
                chains.push_back(sketchCurves(*sketch));
                if (chains.back().empty()) {
                    throw FeatureFailure("Its sketch " + sketch->name + " has no curves.");
                }
            }
            if (chains.size() < 2) {
                throw FeatureFailure("A surface loft needs the curves of two sketches or more.");
            }
            return kernel::loftSurface(chains, tag);
        }
        case FeatureKind::SurfaceSweep: {
            const SketchItem* sketch = document.findSketch(feature.sketch);
            if (sketch == nullptr) {
                throw FeatureFailure("The sketch it was made from is gone.");
            }
            const std::vector<kernel::OutlineCurve> curves = sketchCurves(*sketch);
            if (curves.empty()) {
                throw FeatureFailure("Its sketch, " + sketch->name + ", has no curves.");
            }
            const SketchItem* path = document.findSketch(feature.pathSketch);
            if (path == nullptr) {
                throw FeatureFailure("The sketch of its path is gone.");
            }
            if (path->id == sketch->id) {
                throw FeatureFailure("Its path has to be another sketch than the curves it "
                                     "sweeps.");
            }
            const kernel::Shape along = sketchShape(*path, SketchPart::Ordinary);
            if (along.isNull()) {
                throw FeatureFailure("Its path, " + path->name + ", has no curves.");
            }
            return kernel::sweepSurface(curves, along, tag);
        }
        case FeatureKind::SurfaceRevolve: {
            const SketchItem* sketch = document.findSketch(feature.sketch);
            if (sketch == nullptr) {
                throw FeatureFailure("The sketch it was made from is gone.");
            }
            kernel::Axis about;
            std::vector<kernel::OutlineCurve> curves = sketchCurves(*sketch);
            if (!feature.reference.empty()) {
                about = axisNamed(feature.reference, kernel::NamedShape{}, document);
            } else {
                const sketch::Entity* axis = sketch->geometry.find(feature.axis);
                if (axis == nullptr || axis->kind != sketch::EntityKind::Line) {
                    throw FeatureFailure("The line it turns about is no longer in " + sketch->name +
                                         ".");
                }
                const sketch::Point2 a = sketch->geometry.position(axis->start);
                const sketch::Point2 b = sketch->geometry.position(axis->end);
                const kernel::Point from = kernel::toWorld(sketch->plane, a.x, a.y);
                const kernel::Point to = kernel::toWorld(sketch->plane, b.x, b.y);
                about = {from, {to.x - from.x, to.y - from.y, to.z - from.z}};
                // Not the axis itself, if it is drawn as an ordinary line.
                std::erase_if(curves, [&](const kernel::OutlineCurve& curve) {
                    return curve.name == std::to_string(feature.axis);
                });
            }
            if (curves.empty()) {
                throw FeatureFailure("Its sketch, " + sketch->name + ", has no curves to turn.");
            }
            if (!std::isfinite(feature.angle) || std::abs(feature.angle) < 1e-9 ||
                std::abs(feature.angle) > 360.0 + 1e-9) {
                throw FeatureFailure("Its angle has to be more than zero and at most 360 degrees.");
            }
            return kernel::revolveSurface(curves, about, feature.angle * pi / 180.0, tag);
        }
        case FeatureKind::Patch: {
            const SketchItem* sketch = document.findSketch(feature.sketch);
            if (sketch == nullptr) {
                throw FeatureFailure("The sketch it was made from is gone.");
            }
            const std::vector<kernel::Region> regions = regionsOf(feature, *sketch);
            std::vector<kernel::NamedShape> faces;
            for (const kernel::Region& region : regions) {
                faces.push_back(kernel::patch(sketch->plane, region, tag));
            }
            return faces.size() == 1 ? faces.front() : kernel::stitch(faces, 1e-6, tag);
        }
        case FeatureKind::Stitch: {
            std::vector<kernel::NamedShape> pieces{targetOf(feature, document, bodies)};
            if (feature.tools.empty()) {
                throw FeatureFailure("It has no bodies to sew on.");
            }
            for (const ObjectId id : feature.tools) {
                const auto found = bodies.find(id);
                if (id == feature.body || found == bodies.end() || found->second.shape.isNull()) {
                    throw FeatureFailure("A body it sews on does not exist at this point in the "
                                         "timeline.");
                }
                pieces.push_back(found->second);
            }
            if (!std::isfinite(feature.size) || feature.size <= 0.0) {
                throw FeatureFailure("The widest gap it closes has to be more than zero.");
            }
            return kernel::stitch(pieces, feature.size, tag);
        }
        case FeatureKind::Thicken:
            return kernel::thicken(targetOf(feature, document, bodies), feature.size, tag);
        case FeatureKind::OffsetSurface: {
            const auto found =
                feature.tools.empty() ? bodies.end() : bodies.find(feature.tools.front());
            if (found == bodies.end() || found->second.shape.isNull()) {
                throw FeatureFailure("The surface it is offset from does not exist at this point "
                                     "in the timeline.");
            }
            return kernel::offsetSurface(found->second, feature.size, tag);
        }
        case FeatureKind::EdgeFlange: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.edges.empty()) {
                throw FeatureFailure("It has no edges to go on.");
            }
            std::vector<int> edges;
            for (const std::string& name : feature.edges) {
                const int edge = kernel::findEdge(body, name);
                if (edge < 0) {
                    throw FeatureFailure("An edge it goes on no longer exists: " +
                                         describeName(document, name) + ".");
                }
                edges.push_back(edge);
            }
            if (!std::isfinite(feature.distance) || feature.distance <= 1e-7) {
                throw FeatureFailure("Its length has to be more than zero.");
            }
            if (!std::isfinite(feature.angle) || feature.angle <= 0.0 || feature.angle > 180.0) {
                throw FeatureFailure("Its angle has to be more than 0 and no more than 180 "
                                     "degrees.");
            }
            if (!std::isfinite(feature.size) || feature.size < 0.0) {
                throw FeatureFailure("Its bend radius cannot be less than zero.");
            }
            if (feature.angle >= 180.0 && feature.size <= 1e-7) {
                throw FeatureFailure("Folded right back, it needs a bend radius, or it would lie "
                                     "on the sheet.");
            }
            return kernel::edgeFlanges(body, edges, feature.distance, feature.angle * pi / 180.0,
                                       feature.size, feature.flipped, tag);
        }
        case FeatureKind::FlatPattern: {
            const auto found =
                feature.tools.empty() ? bodies.end() : bodies.find(feature.tools.front());
            if (found == bodies.end() || found->second.shape.isNull()) {
                throw FeatureFailure("The sheet it lays out does not exist at this point in the "
                                     "timeline.");
            }
            if (feature.faces.empty()) {
                throw FeatureFailure("It has no face to stay where it is.");
            }
            const int face = kernel::findFace(found->second, feature.faces.front());
            if (face < 0) {
                throw FeatureFailure("The face that stays where it is no longer exists: " +
                                     describeName(document, feature.faces.front()) + ".");
            }
            if (!std::isfinite(feature.size) || feature.size < 0.0 || feature.size > 1.0) {
                throw FeatureFailure("Its K factor has to be from 0 to 1.");
            }
            return kernel::unfold(found->second, face, feature.size, tag, feature.bendLines);
        }
        case FeatureKind::Thread: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (feature.faces.empty()) {
                throw FeatureFailure("It has no face to go on.");
            }
            const int face = kernel::findFace(body, feature.faces.front());
            if (face < 0) {
                throw FeatureFailure("The face it goes on no longer exists: " +
                                     describeName(document, feature.faces.front()) + ".");
            }
            return kernel::thread(body, face, feature.pitch, tag);
        }
        case FeatureKind::Repair:
            if (!std::isfinite(feature.size) || feature.size <= 0.0) {
                throw FeatureFailure("The widest gap it closes has to be more than zero.");
            }
            return kernel::repaired(targetOf(feature, document, bodies), tag, feature.size);
        case FeatureKind::Shell: {
            const kernel::NamedShape& body = targetOf(feature, document, bodies);
            if (!std::isfinite(feature.size) || feature.size <= 1e-7) {
                throw FeatureFailure("Its wall thickness has to be more than zero.");
            }
            std::vector<int> faces;
            for (const std::string& name : feature.faces) {
                const int face = kernel::findFace(body, name);
                if (face < 0) {
                    throw FeatureFailure(
                        "A face it opens no longer exists: " + describeName(document, name) + ".");
                }
                faces.push_back(face);
            }
            return kernel::shell(body, faces, feature.size, tag);
        }
        }
    } catch (const kernel::Error& error) {
        throw failed(error);
    } catch (const std::invalid_argument& error) {
        throw FeatureFailure(std::string("It could not be applied: ") + error.what() + ".");
    }
    throw FeatureFailure("It is of a kind this version of LCAD does not know.");
}

} // namespace lcad::document::detail
