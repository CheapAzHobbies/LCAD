// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/document/ObjectId.h>
#include <lcad/sketch/Sketch.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace lcad::document {

/// What a feature does.
enum class FeatureKind {
    /// Pulls outlines of a sketch into a solid. What other programs call extrude.
    Pull,
    /// Turns outlines of a sketch about a line of the sketch.
    Revolve,
    /// Rounds edges.
    Fillet,
    /// Bevels edges.
    Chamfer,
    /// Hollows a body out.
    Shell,
    /// Adds the mirror image of features, or of the whole body, in a plane.
    Mirror,
    /// Repeats features, or the whole body, in rows and columns.
    RectangularPattern,
    /// Repeats features, or the whole body, around an axis.
    CircularPattern,
    /// A construction plane, which sketches can be drawn on: an origin plane or a flat face of a
    /// body, moved along its normal. It makes no solid.
    Plane,
    /// Holes drilled into a body at the points of a sketch.
    Hole,
    /// A construction axis: an origin axis, a straight edge, or the axis of a round edge or
    /// face. Revolves turn about it and circular patterns go around it. It makes no solid.
    Axis,
    // Direct edits: they change the faces of a body as it is, whatever made it, such as a
    // body imported from a STEP file.
    /// Moves faces along their normals by `distance`, the faces around them following.
    OffsetFace,
    /// Moves faces by `distance` along the direction `reference` names.
    MoveFace,
    /// Takes faces out, the faces around them closing the gap.
    DeleteFace,
    /// Puts right what is wrong with a body's geometry, where that can be done.
    Repair,
    /// A solid through outlines of two or more sketches, in order, each usually on a plane of
    /// its own.
    Loft,
    /// Moves outlines of a sketch along a path: the curves of another sketch.
    Sweep,
    /// Tilts faces of a body by `angle` degrees about the plane `reference`, as a mold needs.
    Draft,
    /// Cuts a body in two along the plane `reference`.
    SplitBody,
    /// Joins `tools` to `body`, cuts them out of it, or keeps only what they share, as
    /// `operation` says. The tools are used up unless `keepTools`.
    Combine,
    /// Moves `body` by `move`, and turns it `angle` degrees about the axis `reference`. With
    /// `copy`, makes a moved copy of `tools`' one body instead, as `body`.
    MoveBody,
    /// A round pipe, or rod, along the curves of `pathSketch`: `size` across, with walls
    /// `wall` thick or solid.
    Pipe,
    /// A coil about the axis `reference`: `size` across, `pitch` a turn, `turns` turns, a round
    /// section `section` across.
    Coil,
    /// A screw thread of `pitch` cut into the cylindrical face `faces` names.
    Thread,
    // Surfaces: bodies of faces that need not enclose anything.
    /// Pulls every curve of `sketch`, open or closed, into a surface, `distance` along the
    /// sketch's normal, or half each way if `symmetric`.
    SurfacePull,
    /// Fills closed areas of `sketch` with flat faces, as a surface.
    Patch,
    /// Sews `tools` to `body` where their edges meet to within `size`; a solid where they close
    /// all round. The tools are used up.
    Stitch,
    /// Makes `body`, a surface, into a solid `size` thick.
    Thicken,
    /// A new surface, `body`, `size` away from the surface of `tools`' one body.
    OffsetSurface,
    /// Turns every curve of `sketch`, open or closed, about the line `axis` of it, or the axis
    /// `reference`, by `angle` degrees, into a surface.
    SurfaceRevolve,
    /// `text` in letters `size` tall, starting at (`textU`, `textV`) of `sketch`'s plane, pulled
    /// `distance` along its normal: a body of its own, or embossed or engraved by `operation`.
    Text,
    /// Repeats features, or the whole body, along the curves of `pathSketch`: `count` in all,
    /// `spacing` apart along it, or spread over all of it with `fillPath`.
    PathPattern,
    /// A wall `size` thick from the open line of `sketch` to `body`, half each side of the
    /// sketch's plane, joined to the body; the other way if `flipped`.
    Rib,
    /// A new surface through all the curves of `sketch`, then of each of `sections`' sketches
    /// in turn, each joined end to end: all open, or all closed.
    SurfaceLoft,
    /// A new surface: every curve of `sketch`, open or closed, swept along the curves of
    /// `pathSketch`.
    SurfaceSweep,
    /// Divides the faces `faces` of `body` where the curves of `sketch`, the surface `tools`,
    /// or the plane `reference` cross them, as Split Body would cut it; the body stays whole.
    SplitFace,
    /// Cuts the surface `body` where the curves of `sketch`, the surface `tools`, or the plane
    /// `reference` cross it, as Split Body would, and keeps the side the cutter faces; the
    /// other side if `flipped`.
    TrimSurface,
    /// A construction point: a corner of a body, the center of a round edge or face, where an
    /// edge crosses a plane, or where three planes meet. Planes through three points and axes
    /// through two can go through it. It makes no solid.
    Point,
    /// Walls along the open lines of `sketch`, `size` thick, half each side of a line, and
    /// `distance` deep against the sketch's normal (along it if `flipped`). A line's ends go on
    /// straight until its wall meets `body`, which the walls are joined to.
    Web,
    /// `faces` of `body` are taken away and the body carried on past them, or cut back, to a
    /// plane or surface: `reference` (a plane), `sketch` (its outline pulled), or `tools` (a
    /// surface body), the same as a split's.
    ReplaceFace,
    /// The surface `body` carried on `distance` past `edges` of its border, square to each and
    /// along the surface as it is there.
    ExtendSurface,
    /// The gaps `edges` of the surface `body`'s border go round filled, flat where a gap is in
    /// one plane, or smooth with the faces round it if `tangent`. If that closes it, a solid.
    FillSurface,
    /// A new body, `body`: the sheet `tools`' one body laid out flat, its flat face `faces`
    /// staying where it is and each bend opened out to the length of its neutral layer, which
    /// lies `size` (the K factor, 0 to 1) of the way through the sheet from the inside.
    FlatPattern,
    /// Flanges on straight `edges` of the sheet `body`: at each, the sheet bends `angle` degrees
    /// round an inside radius of `size`, toward the side of its face there (the other side if
    /// `flipped`), and goes on `distance` past the bend.
    EdgeFlange,
};

[[nodiscard]] const char* toString(FeatureKind kind);
struct Feature;
/// Every sketch a feature is made from: its own, a loft's other sections', and a sweep's path.
[[nodiscard]] std::vector<ObjectId> sketchesOf(const Feature& feature);
[[nodiscard]] std::optional<FeatureKind> featureKindFromString(const std::string& name);

/// What a pull or a revolve does with the solid it makes.
enum class Operation {
    NewBody,   ///< it becomes a body of its own
    Join,      ///< it is added to a body
    Cut,       ///< it is taken out of a body
    Intersect, ///< only what it shares with a body is kept
};

[[nodiscard]] const char* toString(Operation operation);
[[nodiscard]] std::optional<Operation> operationFromString(const std::string& name);

/// How a construction plane is placed.
enum class PlaneKind {
    /// Parallel to `reference`, `distance` along its normal.
    Offset,
    /// Through the axis `reference2`, turned `angle` degrees about it from `reference`.
    AtAngle,
    /// Halfway between `reference` and `reference2`: between them if they are parallel, and
    /// otherwise halving the angle between them, through the line where they meet.
    Midplane,
    /// Touching the round face `reference` (a cylinder or a sphere) along a line: at the middle
    /// of the face, turned `angle` degrees about its axis from there.
    Tangent,
    /// Through the corners `reference`, `reference2`, and `reference3` of `body`.
    ThreePoints,
    /// Square to the curves of `pathSketch`, joined end to end, `pathPosition` of the way along
    /// them: 0 at their start, 1 at their end; from the end if `flipped`.
    AlongPath,
};

[[nodiscard]] const char* toString(PlaneKind kind);
[[nodiscard]] std::optional<PlaneKind> planeKindFromString(const std::string& name);

/// How a construction axis is placed.
enum class AxisKind {
    /// Along `reference`: an origin axis, a straight edge, the axis of a round edge or face, or
    /// square to a flat face through its middle.
    Along,
    /// Where the planes `reference` and `reference2` meet.
    TwoPlanes,
    /// Through the corners `reference` and `reference2` of `body`, from the first to the second.
    TwoPoints,
};

[[nodiscard]] const char* toString(AxisKind kind);
[[nodiscard]] std::optional<AxisKind> axisKindFromString(const std::string& name);

/// How a construction point is placed.
enum class PointKind {
    /// At the corner `reference` of `body`.
    Corner,
    /// At the center of the round edge or face `reference` of `body` (see kernel::centerOf).
    Center,
    /// Where the edge `reference` of `body` crosses the plane `reference2`: an origin plane, a
    /// construction plane, or a flat face of `body`. A straight edge counts as its whole line.
    EdgeAndPlane,
    /// Where the planes `reference`, `reference2`, and `reference3` meet.
    ThreePlanes,
};

[[nodiscard]] const char* toString(PointKind kind);
[[nodiscard]] std::optional<PointKind> pointKindFromString(const std::string& name);

/// What a hole looks like at the top.
enum class HoleKind {
    Simple,
    /// Wider for a depth, with a flat step: for the head of a cap screw.
    Counterbore,
    /// Wider in a cone: for the head of a flat screw.
    Countersink,
};

[[nodiscard]] const char* toString(HoleKind kind);
[[nodiscard]] std::optional<HoleKind> holeKindFromString(const std::string& name);

/// A section of a loft after its first: one outline of a sketch, by the curves of its outline,
/// sorted; or, with `face` set, the outline of a face of `body`, by the face's name.
struct LoftSection {
    ObjectId sketch;
    std::vector<sketch::EntityId> region;
    ObjectId body;
    std::string face;

    friend bool operator==(const LoftSection&, const LoftSection&) = default;
};

/// One step in the making of the model: what to do, to what, and by how much. The document
/// keeps features in the order they are applied, and builds the bodies from them.
///
/// A feature refers to what it works on in ways that survive the model being built again: a
/// sketch and a body by their ids, an outline by the sketch curves it is made of, an edge or a
/// face by its name (see kernel::NamedShape).
struct Feature {
    ObjectId id;
    std::string name;
    FeatureKind kind = FeatureKind::Pull;
    /// A suppressed feature stays in the timeline and is not applied.
    bool suppressed = false;
    /// The component the feature is part of, as its sketch and its body are. Not valid for the
    /// document's root.
    ObjectId component;
    /// What the names of the faces it makes start with. Empty means its id. A copy of a feature
    /// keeps its original's, so that the faces of the copy have the names the copies of the
    /// features after it refer to.
    std::string tag;

    /// The body the feature changes. For Operation::NewBody: the body it makes.
    ObjectId body;

    // Pull, Revolve, Loft, and Sweep

    /// The sketch the outlines are taken from. For a loft, its first section, which is the one
    /// region in `regions`.
    ObjectId sketch;
    /// The regions used, each given by the curves of its outer outline, sorted. Empty means
    /// every region of the sketch.
    std::vector<std::vector<sketch::EntityId>> regions;
    Operation operation = Operation::NewBody;

    // Pull

    /// How far, in millimeters, along the sketch plane's normal. Negative goes the other way.
    double distance = 10.0;
    /// For a pull to both sides: how far the other way. Zero for a pull to one side.
    double distanceBack = 0.0;
    /// Half of `distance` to each side of the sketch.
    bool symmetric = false;
    /// How far the sides lean in, in degrees, as the pull goes out: narrower for a positive
    /// taper, wider for a negative one. Only for a pull to one side.
    double taper = 0.0;
    /// A pull up to a face: the flat face, by name, of `extentBody`, whose plane the pull ends
    /// in. Empty for a pull by `distance`.
    ObjectId extentBody;
    std::string extentFace;
    /// With `extentFace`, the face is a round one, the face of a cylinder, and the outlines are
    /// wrapped onto it, keeping their size, and stand `distance` out of it: an emboss, or
    /// sunk into it for a negative distance. The sketch's plane is parallel to its axis.
    bool wrap = false;

    // Flat pattern
    /// Whether the face laid flat is divided across the middle of each bend, to show where to bend
    /// it.
    bool bendLines = false;

    // Revolve

    /// The line of the sketch to turn about.
    sketch::EntityId axis = 0;
    /// In degrees, up to 360.
    double angle = 360.0;

    // Fillet, Chamfer, and Shell

    /// Fillet and Chamfer: the edges, by name.
    std::vector<std::string> edges;
    /// Shell: the faces to leave open, by name. Offset Face, Move Face, and Delete Face: the
    /// faces they change.
    std::vector<std::string> faces;
    /// The radius of a fillet, the distance of a chamfer, the wall thickness of a shell, or the
    /// widest gap between faces that a repair closes.
    double size = 1.0;
    // Mirror and patterns
    /// The features that are copied: pulls and revolves that make or change `body`, each copy
    /// doing to the body what its original does. Empty means the body itself is copied and
    /// joined to it.
    std::vector<ObjectId> sources;
    /// Mirror: the plane to mirror in: "XY", "XZ", "YZ", or the name of a flat face of the
    /// body. Patterns: the direction to repeat along, or the axis to repeat around: "X", "Y",
    /// "Z", or the name of an edge or a face of the body (see kernel::axisOf). Plane: what it
    /// is placed against, an origin plane or a flat face of `body`; `distance` is how far
    /// along that plane's normal it is. Move Face: the direction, like a pattern's, and
    /// `distance` how far.
    std::string reference;
    /// Rectangular pattern: the second direction, like `reference`. Empty for none.
    std::string reference2;
    /// Plane through three points: the third corner. Point where three planes meet: the third
    /// plane.
    std::string reference3;
    /// How many there are in all, the original included: along `reference`, around the axis.
    int count = 2;
    /// Path pattern: spread evenly over the whole path, rather than `spacing` apart.
    bool fillPath = false;
    /// Path pattern: each copy turned as the path turns, rather than only moved.
    bool turnWithPath = false;
    /// Plane along a path: how far along it, from 0 at its start to 1 at its end.
    double pathPosition = 0.5;
    /// Rectangular pattern: how many along `reference2`.
    int count2 = 1;
    /// Rectangular pattern: the distance from one to the next, in millimeters, along each
    /// direction. Negative goes the other way. Circular pattern: `angle` is the angle they are
    /// spread over; 360 spreads them evenly all the way round.
    double spacing = 10.0;
    double spacing2 = 10.0;
    /// Plane: whether it is shown.
    bool visible = true;
    /// Plane: how it is placed.
    PlaneKind planeKind = PlaneKind::Offset;
    /// Axis: how it is placed.
    AxisKind axisKind = AxisKind::Along;
    /// Point: how it is placed.
    PointKind pointKind = PointKind::Corner;
    // Loft
    /// The sections after the first, in the order the loft goes through them.
    std::vector<LoftSection> sections;
    // Sweep and Pipe
    /// The sketch whose curves, joined end to end, the outlines are moved along.
    ObjectId pathSketch;
    // Combine and Move Body
    /// Combine: the bodies combined with `body`. Move Body with `copy`: the body copied.
    std::vector<ObjectId> tools;
    /// Combine: the tools stay bodies of their own.
    bool keepTools = false;
    /// Move Body: how far along X, Y, and Z, in millimeters.
    double moveX = 0.0;
    double moveY = 0.0;
    double moveZ = 0.0;
    /// Move Body: a moved copy, as a new body, rather than the body moved.
    bool copy = false;
    /// Move Body: how many times as large, about the middle of the body, before it is moved.
    double scale = 1.0;
    // Pipe, Coil, Thread
    /// Chamfer: the distance on the other face at each edge; 0 is the same as `size`.
    double size2 = 0.0;
    /// Pipe: wall thickness; 0 is a solid rod.
    double wall = 0.0;
    /// Coil and Thread: the rise of one turn, in millimeters.
    double pitch = 2.0;
    /// Coil: how many turns.
    double turns = 5.0;
    /// Coil: how thick the wire is.
    double section = 1.0;
    // Text
    std::string text;
    /// The font's family; another is used where the system has none by that name.
    std::string font = "Sans";
    /// Where the text starts, in the sketch's coordinates: the left of its baseline.
    double textU = 0.0;
    double textV = 0.0;
    // Hole. Its sketch's free-standing points are where the holes go, its `size` is their
    // diameter and its `distance` their depth.
    HoleKind holeKind = HoleKind::Simple;
    /// Hole: through the whole body, whatever its size, with a flat bottom. Pull: through
    /// every body there is, the way `distance` points, or both ways if `symmetric`.
    bool throughAll = false;
    /// The angle of the point a drill leaves at the bottom, in degrees; 180 for a flat bottom.
    double tipAngle = 118.0;
    /// Counterbore and countersink: the diameter at the top, and the depth of a counterbore.
    double headDiameter = 10.0;
    double headDepth = 3.0;
    /// Countersink: the angle of its cone, in degrees.
    double countersinkAngle = 90.0;
    /// Drilled along the sketch's normal rather than against it: from the sketch's front, the
    /// side it is looked at from, toward its back is the usual way. Path pattern: from the
    /// path's other end, or the other way round a closed path.
    bool flipped = false;
    /// Fill: smooth with the faces round each gap, rather than flat where it can be.
    bool tangent = false;
    /// The points of the sketch to drill at, any points, such as the centers of circles. Empty
    /// means what holePoints() goes by.
    std::vector<sketch::EntityId> points;

    /// Values worked out from parameters: the name of the value ("distance", "distanceBack",
    /// "taper", "angle", "size", "count", "count2", "spacing", "spacing2", "tipAngle",
    /// "headDiameter", "headDepth", "countersinkAngle", "moveX", "moveY", "moveZ", "wall",
    /// "pitch", "turns", "section") and the expression. The value itself is
    /// what the expression last came to.
    std::map<std::string, std::string> expressions;

    friend bool operator==(const Feature&, const Feature&) = default;
};

} // namespace lcad::document
