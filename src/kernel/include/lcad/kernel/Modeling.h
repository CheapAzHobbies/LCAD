// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/kernel/Plane.h>
#include <lcad/kernel/Shape.h>

#include <optional>
#include <string>
#include <vector>

// The operations that make and change solids: pull an outline into a solid, turn it about an
// axis, combine two solids, round or bevel edges, hollow a solid out.
//
// Each of them works on a NamedShape and returns one. A failure that is in the nature of the
// operation (a radius too large for its edge, a cut that leaves nothing) is a kernel::Error
// whose reason can be shown to the user as it is.
namespace lcad::kernel {

/// A shape together with a name for each of its faces.
///
/// A name says where its face came from: which operation made it, and out of what. It stays the
/// same when the shape is built again from changed inputs, which the number of a face does not.
/// That is what lets a later operation keep hold of "the edge between the top and that side"
/// after the sketch underneath has been given another size.
struct NamedShape {
    Shape shape;
    /// One name per face, in the order subShape() numbers the faces. Unique within the shape.
    std::vector<std::string> faceNames;
};

/// The solids of a shape apart, each with the names of its faces, in the order of the lowest name
/// each has: an order that stays the same when the shape is built again. Comes back whole, as the
/// one item, when it has fewer than two solids, or solids that share a face, or faces that belong
/// to no solid.
[[nodiscard]] std::vector<NamedShape> separated(const NamedShape& shape);

/// Names every face `prefix` followed by its number. For a shape that has no history to name
/// its faces by: a primitive, an imported solid.
[[nodiscard]] NamedShape nameFaces(const Shape& shape, const std::string& prefix);

/// A name for every edge, in the order subShape() numbers the edges, made of the names of the
/// faces that meet in it. Where several edges lie between the same faces they are told apart
/// by a number, in the order of where they are.
[[nodiscard]] std::vector<std::string> edgeNames(const NamedShape& shape);

/// A name for every corner (vertex), in the order subShape() numbers them: "corner:" and the
/// names of the faces that meet there, told apart by a number where several corners have the
/// same faces, as edgeNames() does.
[[nodiscard]] std::vector<std::string> vertexNames(const NamedShape& shape);

/// The number of the face, edge, or corner with that name, or -1 if the shape has none.
[[nodiscard]] int findFace(const NamedShape& shape, const std::string& name);
[[nodiscard]] int findEdge(const NamedShape& shape, const std::string& name);
[[nodiscard]] int findVertex(const NamedShape& shape, const std::string& name);

/// Where a vertex is. Nothing for a shape that is not a vertex.
[[nodiscard]] std::optional<Point> pointOfVertex(const Shape& vertex);

/// One curve of a closed outline: an edge, and the name that goes into the name of whatever
/// face is made from it.
struct OutlineCurve {
    Shape edge;
    std::string name;
};

/// A flat region to make a solid from: the outline around it, and the outlines of the holes in
/// it. Each outline is a closed chain of curves, given in any order.
struct Region {
    std::vector<OutlineCurve> outer;
    std::vector<std::vector<OutlineCurve>> holes;
};

/// The region as a flat face, for showing it and picking it. Throws kernel::Error if the
/// curves do not close into outlines.
[[nodiscard]] Shape makeRegionFace(const Plane& plane, const Region& region);

/// Pulls regions of a plane into a solid that reaches from `from` to `to` along the plane's
/// normal, in millimeters from the plane; either may be negative, and they must differ. Regions
/// that touch or overlap become one solid.
///
/// Faces are named `tag`/side/<curve name>, `tag`/start/<name>, and `tag`/end/<name>, where the
/// last part is the name of a curve of the region's outline.
///
/// `taper`, in radians, tilts the sides: a positive taper makes the solid narrower the farther
/// it goes from the plane, a negative one wider. A taper needs a pull to one side: `from` or `to`
/// must be zero. Throws kernel::Error if the taper is too steep for the outline.
[[nodiscard]] NamedShape pull(const Plane& plane, const std::vector<Region>& regions, double from,
                              double to, const std::string& tag, double taper = 0.0);

/// Wraps regions of a plane onto `onto`, the round face of a cylinder whose axis the plane is
/// parallel to, as a label goes round a can, and gives them a thickness: the solid reaches from
/// `from` to `to` millimeters out of the face, away from its material; either may be negative,
/// into it, and they must differ. Lengths across the axis are kept at the face's radius, lengths
/// along it everywhere; the plane need not touch the face. Faces are named as by pull(): the
/// start is the face at `from`, the end the face at `to`.
///
/// Throws kernel::Error if the face is not the face of a cylinder, the plane is not parallel
/// to its axis, the outlines would go all the way round, or the solid would reach the axis.
[[nodiscard]] NamedShape wrapPull(const Plane& plane, const std::vector<Region>& regions,
                                  const Shape& onto, double from, double to,
                                  const std::string& tag);

/// Pulls regions of a plane along its normal, or against it, up to `limit`: the solid ends where
/// it meets that plane, which need not be parallel to the regions'. The end is named as by
/// pull(). Throws kernel::Error if the limit runs along the pull or passes through the regions.
[[nodiscard]] NamedShape pullTo(const Plane& plane, const std::vector<Region>& regions,
                                const Plane& limit, const std::string& tag);

/// Turns regions of a plane about an axis that lies in the plane, through the points (u1, v1)
/// and (u2, v2), by `angle` radians: up to a full turn, counter-clockwise seen from the second
/// point looking toward the first. Faces are named as by pull(); a full turn has no start or
/// end.
[[nodiscard]] NamedShape revolve(const Plane& plane, const std::vector<Region>& regions, double u1,
                                 double v1, double u2, double v2, double angle,
                                 const std::string& tag);

/// Turns regions of a plane about an axis anywhere in space, by `angle` radians,
/// counter-clockwise seen looking against the axis's direction. Faces are named as by pull().
[[nodiscard]] NamedShape revolve(const Plane& plane, const std::vector<Region>& regions,
                                 const Axis& axis, double angle, const std::string& tag);

/// A solid through closed outlines, in order: from the first to the last, smoothly through
/// those between. Each outline is a closed chain of curves in model space, usually in a plane of
/// its own. The sides are named `tag`/side/<curve name> after the curves of the first outline,
/// and the ends `tag`/start/<name> and `tag`/end/<name> as by pull(). Throws
/// std::invalid_argument for fewer than two outlines, and kernel::Error if they cannot be
/// joined into a solid.
[[nodiscard]] NamedShape loft(const std::vector<std::vector<OutlineCurve>>& sections,
                              const std::string& tag);

/// The outer outline of a face, as curves joined end to end, for a loft to go through. Its holes
/// are left out. Throws std::invalid_argument for a shape that is not a face.
[[nodiscard]] std::vector<OutlineCurve> faceOutline(const Shape& face);

/// Moves regions of a plane along a path: the edges of `path`, in model space, joined end to
/// end into one chain, open or closed. The regions keep their place, so the path usually
/// starts on them. Faces are named as by pull(). Throws kernel::Error if the edges do not join
/// into one chain, or what is swept is not a valid solid.
[[nodiscard]] NamedShape sweep(const Plane& plane, const std::vector<Region>& regions,
                               const Shape& path, const std::string& tag);

/// Tilts faces of a body by `angle` radians about where they cross the plane `neutral`, as a
/// mold needs: a positive angle narrows the body along the plane's normal. The faces keep their
/// names. Throws kernel::Error if the faces cannot be tilted that far, or are not ones a draft
/// can tilt.
[[nodiscard]] NamedShape draft(const NamedShape& body, const std::vector<int>& faces,
                               const Plane& neutral, double angle, const std::string& tag);

/// Cuts a body in two along a plane. The result holds a solid for each piece, which do not
/// share faces: the faces made by the cut are named `tag`/split/front on the side the plane's
/// normal points to and `tag`/split/back on the other, and the others keep their names.
/// Throws kernel::Error if the plane does not pass through the body.
[[nodiscard]] NamedShape split(const NamedShape& body, const Plane& plane, const std::string& tag);

/// A rib: a wall `thickness` thick, half each side of `plane`, from the open line `curves` (in
/// the plane, joined end to end) to `body`, which it fills the gap to, square to the line's
/// chord, and is joined to. It goes toward the body, or away from it if `flipped`. The faces it
/// makes are named as by pull(), the line's own curves by their names and the sides that run to
/// the body `rib-start` and `rib-end`. Throws kernel::Error if the line is closed or the rib
/// does not reach the body.
[[nodiscard]] NamedShape rib(const Plane& plane, const std::vector<OutlineCurve>& curves,
                             const NamedShape& body, double thickness, bool flipped,
                             const std::string& tag);

/// The faces `faces` of `body` (by kernel::subShape number) replaced by `target`, a surface or a
/// body's faces: the body is carried on past them, the way the first of them faces, as far as
/// the target, or cut back to it where the target is inside the body. The faces the target
/// makes are named `tag`/replace/<n>, and the faces beside those replaced, carried on, keep
/// their names. Throws kernel::Error if the target does not reach right across where the faces
/// would go.
[[nodiscard]] NamedShape replaceFaces(const NamedShape& body, const std::vector<int>& faces,
                                      const Shape& target, const std::string& tag);
/// The same, with a plane as the target.
[[nodiscard]] NamedShape replaceFaces(const NamedShape& body, const std::vector<int>& faces,
                                      const Plane& target, const std::string& tag);

/// A web: a wall along each open line of `curves` (in `plane`; curves that join end to end make
/// one line), `thickness` thick, half each side of the line, and `depth` deep along the plane's
/// normal, or against it if `depth` is negative. The ends of each line go on straight until the
/// wall meets `body`, which the walls are joined to; what a wall would reach beyond the body is
/// left out. The faces of the walls are named `tag`/web/<n>/<side>, n counting the lines from 1
/// and side left, right, near (in the plane), or far; where a wall is carried on from the start
/// or the end of its line, `tag`/web/<n>/<side>/before or `tag`/web/<n>/<side>/after. Throws
/// kernel::Error if a line is closed or no wall reaches the body.
[[nodiscard]] NamedShape web(const Plane& plane, const std::vector<OutlineCurve>& curves,
                             const NamedShape& body, double thickness, double depth,
                             const std::string& tag);

/// Divides faces of a body where `tool` (a surface, or the faces of another body) crosses
/// them, leaving it one body: the faces numbered `faces`, as subShape() numbers them, or every
/// face it crosses if `faces` is empty. The pieces of a face keep its name, numbered after the
/// first. Throws kernel::Error if it crosses none of them.
[[nodiscard]] NamedShape splitFaces(const NamedShape& body, const std::vector<int>& faces,
                                    const Shape& tool, const std::string& tag);
/// The same, where a plane crosses them.
[[nodiscard]] NamedShape splitFaces(const NamedShape& body, const std::vector<int>& faces,
                                    const Plane& plane, const std::string& tag);

/// Cuts a body into pieces with the faces of `tool`: a surface, or the faces of another body.
/// The result holds a solid for each piece, which do not share faces: the faces made by the cut
/// are named `tag`/split/<n> after the tool's n-th face, and the others keep their names.
/// Throws kernel::Error if the tool does not cut the body in two.
[[nodiscard]] NamedShape splitBy(const NamedShape& body, const Shape& tool, const std::string& tag);

/// A round pipe along a path: the edges of `path` joined end to end, as for sweep(). Its
/// outside diameter is `diameter`; with a `wall` thickness short of the radius it is hollow,
/// and with 0 solid. Its faces are named `tag`/side/outside, `tag`/side/inside, `tag`/start/pipe,
/// and `tag`/end/pipe. Throws kernel::Error if the path does not join into one chain or the
/// pipe runs into itself, and std::invalid_argument for sizes that make no pipe.
[[nodiscard]] NamedShape pipe(const Shape& path, double diameter, double wall,
                              const std::string& tag);

/// A coil: a round section of `section` diameter wound about `axis` at `diameter`, rising
/// `pitch` each turn, for `turns` turns, starting where the axis's origin is. Faces are named
/// `tag`/side/coil, `tag`/start/coil, and `tag`/end/coil. Throws std::invalid_argument if the
/// section is too thick for the pitch or the diameter.
[[nodiscard]] NamedShape coil(const Axis& axis, double diameter, double pitch, double turns,
                              double section, const std::string& tag);

/// Cuts a 60-degree screw thread of `pitch` into a cylindrical face of a body, all along it: on
/// the outside of a rod, or the inside of a hole. The faces it makes are named `tag`/thread/....
/// Throws kernel::Error if the face is not cylindrical or the thread cannot be cut.
[[nodiscard]] NamedShape thread(const NamedShape& body, int face, double pitch,
                                const std::string& tag);

// Surfaces: bodies of faces that need not enclose anything.

/// Pulls curves of a plane, open or closed, into a surface: a face from each, reaching from
/// `from` to `to` along the plane's normal, sewn together where they meet. Each face is named
/// `tag`/side/<curve name>. Throws kernel::Error if there is nothing to pull.
[[nodiscard]] NamedShape pullSurface(const Plane& plane, const std::vector<OutlineCurve>& curves,
                                     double from, double to, const std::string& tag);

/// Turns curves, open or closed, about `axis` by `angle` radians into a surface: a face from
/// each, sewn together where they meet, named `tag`/side/<curve name>. Throws kernel::Error if
/// there is nothing to turn.
[[nodiscard]] NamedShape revolveSurface(const std::vector<OutlineCurve>& curves, const Axis& axis,
                                        double angle, const std::string& tag);

/// A surface through chains of curves in order, each joined end to end: all open, or all
/// closed. Unlike loft(), it is a sheet, not a solid, so the chains need not be closed or flat.
/// Its faces are named `tag`/side/<curve of the first chain>. Throws kernel::Error if the
/// curves of a chain do not join, or the chains cannot be lofted.
[[nodiscard]] NamedShape loftSurface(const std::vector<std::vector<OutlineCurve>>& sections,
                                     const std::string& tag);

/// Sweeps curves, open or closed, along a path, the edges of `path` joined end to end as for
/// sweep(), into a surface: a face from each, sewn together where they meet, named
/// `tag`/side/<curve name>. Throws kernel::Error if there is nothing to sweep or the path does
/// not join.
[[nodiscard]] NamedShape sweepSurface(const std::vector<OutlineCurve>& curves, const Shape& path,
                                      const std::string& tag);

/// Cuts a surface where `tool` (a surface, or the faces of a body) crosses it, and keeps what
/// is on the side the tool's faces face, or the other side if `otherSide`. What is kept keeps
/// its names, the pieces of a face numbered after the first. Throws kernel::Error if the tool
/// does not cross the surface, or nothing is left on that side.
[[nodiscard]] NamedShape trimSurface(const NamedShape& surface, const Shape& tool, bool otherSide,
                                     const std::string& tag);
/// The same, cut by a plane: what is on the side its normal points to is kept.
[[nodiscard]] NamedShape trimSurface(const NamedShape& surface, const Plane& plane, bool otherSide,
                                     const std::string& tag);

/// A flat face filling a region of a plane, named `tag`/patch/<name of the region>.
[[nodiscard]] NamedShape patch(const Plane& plane, const Region& region, const std::string& tag);

/// Sews bodies' faces together where their edges meet to within `tolerance`. Where they close
/// all round, the result is a solid; otherwise a surface. Faces keep their names. Throws
/// kernel::Error if nothing could be sewn.
[[nodiscard]] NamedShape stitch(const std::vector<NamedShape>& pieces, double tolerance,
                                const std::string& tag);

/// A solid from a surface, `thickness` thick, out from it along its faces' normals, or the
/// other way for a negative thickness. The faces it starts from keep their names. Throws
/// kernel::Error if the surface cannot be thickened that much.
[[nodiscard]] NamedShape thicken(const NamedShape& surface, double thickness,
                                 const std::string& tag);

/// A surface `distance` away from another, along its faces' normals, or the other way for a
/// negative distance, joined where its faces meet. The faces keep their names. Throws
/// kernel::Error if it cannot be offset that far.
[[nodiscard]] NamedShape offsetSurface(const NamedShape& surface, double distance,
                                       const std::string& tag);

/// A surface carried on past `edges` of its border by `distance`: square to each edge, along
/// the surface as it is at the edge. A flat face is carried on flat, and becomes one face with
/// what it is carried on from; so does any other that goes on in the same surface. The faces
/// keep their names; what is new from the nth edge is named `tag`/extend/<n>. Throws
/// kernel::Error for a solid, or an edge that is not on the border, or if it cannot be carried
/// on that far.
[[nodiscard]] NamedShape extendSurface(const NamedShape& surface, const std::vector<int>& edges,
                                       double distance, const std::string& tag);

/// Fills the gaps a surface's border goes round: `edges` of the border, joined end to end into
/// rings, each closing. A ring in one plane is filled flat, unless `tangent`; otherwise, and
/// then, with a face through it, smooth with the faces round it if `tangent`. The fills are sewn
/// on, and if that closes the surface all round, the result is a solid. The faces keep their
/// names; the fills are named `tag`/fill/<n>, in order of where they are. Throws kernel::Error
/// for a solid, an edge that is not on the border, or edges that do not close.
[[nodiscard]] NamedShape fillSurface(const NamedShape& surface, const std::vector<int>& edges,
                                     bool tangent, const std::string& tag);

/// Text as a solid: the letters of `text`, `height` tall, in the font named (or another if the
/// system has none by that name), starting at (u, v) of the plane along its X direction, pulled
/// from `from` to `to` along the plane's normal. Faces are named `tag`/text/... in the order of
/// where they are. Throws kernel::Error if no font can be found or the text makes nothing.
[[nodiscard]] NamedShape textSolid(const Plane& plane, double u, double v, const std::string& text,
                                   double height, double from, double to, const std::string& font,
                                   const std::string& tag);

/// What unfolding a sheet found: how thick it is, and its bends.
struct SheetFacts {
    double thickness = 0.0;
    int bends = 0;
    /// The smallest inside radius of a bend; 0 if there are none.
    double innerRadius = 0.0;
};

/// What a sheet is, as unfold() reads it from its face numbered `face` (as subShape() numbers
/// them), which has to be flat. Throws kernel::Error as unfold() does.
[[nodiscard]] SheetFacts sheetFacts(const NamedShape& sheet, int face);

/// A sheet of even thickness, of flat faces and round bends, laid out flat: its flat pattern.
/// The face numbered `face` stays where it is, and each bend is opened out about its axis, the
/// faces past it following, until the side of the sheet that `face` is on lies in that face's
/// plane. A bend takes the length of its neutral layer: its angle times its inside radius plus
/// `kFactor` (0 to 1) times the thickness. The result is a solid of that thickness, its faces
/// named `tag`/flat/... in the order of where they are. With `bendLines`, the face laid flat is
/// divided across the middle of each bend, which shows where to bend it. Throws
/// std::invalid_argument for a K factor outside 0 to 1, and kernel::Error if the face is not flat,
/// the sheet's thickness cannot be found, or a face that goes on smoothly from it is neither flat
/// nor a bend.
[[nodiscard]] NamedShape unfold(const NamedShape& sheet, int face, double kFactor,
                                const std::string& tag, bool bendLines = false);

/// Flanges along straight edges of a sheet. Each of `edges` (as subShape() numbers them) is where
/// a flat face of the sheet meets the flat face square to it across its thickness. There the sheet
/// bends by `angle` radians (more than 0, up to pi for a hem folded right back) toward the side the
/// flat face faces, or the other side if `flip`, round an inside radius of `radius` (0 or more;
/// more for a hem), and goes on `length` past the bend, all along the edge. The flanges are joined
/// to the sheet; its faces keep their names, and those of the flange on the nth edge are named
/// `tag`/flange/<n>/... in the order of where they are. Throws std::invalid_argument for a length,
/// angle, or radius out of range, and kernel::Error for an edge that is not straight between two
/// flat faces square to each other.
[[nodiscard]] NamedShape edgeFlanges(const NamedShape& sheet, const std::vector<int>& edges,
                                     double length, double angle, double radius, bool flip,
                                     const std::string& tag);

/// How two solids are combined.
enum class Combination {
    Join,      ///< everything that is in either
    Cut,       ///< the body, less what the tool covers
    Intersect, ///< only what is in both
};

/// Combines a body with a tool. A face that survives keeps its name, also when it has been cut
/// to another outline; faces that end up lying in one plane become one face. Throws
/// kernel::Error if nothing is left.
[[nodiscard]] NamedShape combine(const NamedShape& body, const NamedShape& tool, Combination how);

/// Rounds the edges with the given numbers to `radius`. The new faces are named
/// `tag`/edge/<a number made from the edge's name>.
[[nodiscard]] NamedShape fillet(const NamedShape& body, const std::vector<int>& edges,
                                double radius, const std::string& tag);

/// Bevels the edges with the given numbers by `distance` on each side, or, with `distance2`
/// more than 0, by `distance` on the first face at each edge and `distance2` on the other. The
/// new faces are named as by fillet().
[[nodiscard]] NamedShape chamfer(const NamedShape& body, const std::vector<int>& edges,
                                 double distance, const std::string& tag, double distance2 = 0.0);

/// Hollows a solid out, leaving walls of `thickness`, open at the faces with the given numbers.
/// The inside of a face is named `tag`/inner/<a number made from the face's name>.
[[nodiscard]] NamedShape shell(const NamedShape& body, const std::vector<int>& openFaces,
                               double thickness, const std::string& tag);

// Direct edits: changes to the faces of a solid as it is, whatever made it, such as a solid
// read from a STEP file. A face that is changed keeps its name.

/// Moves faces along their outward normals by `distance` in millimeters, the faces around them
/// stretching or shrinking to meet them: a positive distance adds material, a negative one
/// takes it away. A flat face moves parallel to itself; a round one, such as the wall of a
/// hole, grows or shrinks. Throws kernel::Error if the faces around cannot meet them there.
[[nodiscard]] NamedShape offsetFaces(const NamedShape& body, const std::vector<int>& faces,
                                     double distance, const std::string& tag);

/// Takes faces out of a solid, the faces around them extending to close the gap: a fillet, a
/// hole, a boss goes as if it had never been made. Throws kernel::Error if the faces around
/// cannot close the gap.
[[nodiscard]] NamedShape removeFaces(const NamedShape& body, const std::vector<int>& faces,
                                     const std::string& tag);

/// Moves faces by `by`, in millimeters, the faces around them following. Flat faces move along
/// their normals (a flat face moved within its own plane does not change). Faces that are not
/// all flat move as one piece: the material they bound is taken out, as by removeFaces(), and
/// put back moved, so that a hole or a boss can be moved across the face it is in. Throws
/// kernel::Error if that cannot be done.
[[nodiscard]] NamedShape moveFaces(const NamedShape& body, const std::vector<int>& faces,
                                   const Vector& by, const std::string& tag);

/// A solid with its defects put right where that can be done: faces whose edges are less than
/// `gap` millimeters apart sewn together, faces turned to face out, edges and tolerances fixed.
/// A face that is fixed keeps its name. Throws kernel::Error if no valid solid can be made of
/// it.
[[nodiscard]] NamedShape repaired(const NamedShape& body, const std::string& tag,
                                  double gap = 1e-3);

/// The kinds of hole.
enum class HoleKind {
    Simple,
    /// Wider at the top, with a flat step: for the head of a cap screw.
    Counterbore,
    /// Wider at the top, in a cone: for the head of a flat screw.
    Countersink,
};

/// What a hole looks like. Lengths in millimeters, angles in degrees.
struct HoleShape {
    HoleKind kind = HoleKind::Simple;
    double diameter = 5.0;
    /// How deep the full diameter goes. A hole through is as deep as it needs to be instead.
    double depth = 10.0;
    /// The angle of the point a drill leaves at the bottom of a hole that is not through. 180
    /// for a flat bottom.
    double tipAngle = 118.0;
    /// Counterbore and countersink: the diameter at the top.
    double headDiameter = 10.0;
    /// Counterbore: how deep the wider part goes.
    double headDepth = 3.0;
    /// Countersink: the angle of its cone.
    double countersinkAngle = 90.0;
};

/// The solid a hole takes away, starting at `start` and going along `direction`, which must
/// not be zero. `through`, if more than zero, makes it that deep with a flat bottom instead of
/// `shape.depth` and its point. The faces are named `tag`/side/<part>@`name`, where part is
/// top, bore, tip, floor, counterbore, shoulder, or countersink. Throws std::invalid_argument
/// for sizes that describe no hole.
[[nodiscard]] NamedShape holeTool(const Point& start, const Vector& direction,
                                  const HoleShape& shape, double through, const std::string& tag,
                                  const std::string& name);

/// The line a part of a shape stands for: a straight edge's own line; the axis of a circular
/// edge, or of a cylindrical, conical, spherical, or toroidal face; the normal of a flat face,
/// through its middle. Nothing for anything else, and for a null shape.
[[nodiscard]] std::optional<Axis> axisOf(const Shape& part);

/// The middle a part of a shape stands for: the center of a circular or elliptical edge, or of
/// a spherical or toroidal face; the middle of a cylindrical or conical face, on its axis; the
/// middle of a flat face. Nothing for anything else, and for a null shape.
[[nodiscard]] std::optional<Point> centerOf(const Shape& part);

/// Where an edge crosses a plane. A straight edge counts as its whole line, so that it may meet
/// the plane beyond its ends; any other edge only as far as it goes, and where it crosses the
/// plane more than once, the crossing nearest its start. Nothing where they do not meet, and
/// where a straight edge lies in the plane or runs alongside it.
[[nodiscard]] std::optional<Point> crossingPoint(const Shape& edge, const Plane& plane);

// Copies, for mirroring and patterns. Each face of a copy keeps the name of the face it was
// copied from, with `prefix` and a slash put in front, so that copies are told apart from the
// original and from each other.

/// A copy of `shape` moved by `by`, in millimeters.
[[nodiscard]] NamedShape moved(const NamedShape& shape, const Vector& by,
                               const std::string& prefix);
/// A copy of `shape` turned about `axis` by `angle` radians, counter-clockwise as seen looking
/// against the axis's direction.
[[nodiscard]] NamedShape turned(const NamedShape& shape, const Axis& axis, double angle,
                                const std::string& prefix);
/// The mirror image of `shape` in `plane`.
[[nodiscard]] NamedShape mirrored(const NamedShape& shape, const Plane& plane,
                                  const std::string& prefix);

/// The edges where a shape (a body, or a face) crosses a plane: lines, circles, and arcs where
/// it is flat or round, and other curves elsewhere. Empty where it does not cross it.
[[nodiscard]] std::vector<Shape> crossingEdges(const Shape& shape, const Plane& plane);

/// The length of a path, in millimeters: the edges of `path` joined end to end, as for sweep().
/// Throws kernel::Error if they do not join into one chain.
[[nodiscard]] double pathLength(const Shape& path);
/// Whether the edges of `path`, joined end to end, close on themselves.
[[nodiscard]] bool pathClosed(const Shape& path);

/// A place on a path: where it is, the way the path runs there, and the normal of the plane the
/// whole path lies in, where it lies in one.
struct PathPlace {
    Point point;
    Vector tangent;
    std::optional<Vector> planeNormal;
};

/// The place `fraction` of the way along a path, the edges of `path` joined end to end as for
/// sweep(): 0 at its start and 1 at its end, or the other way round if `reversed`; the
/// tangent points the way it is measured. Throws kernel::Error if the edges do not join or the
/// path has no length, std::invalid_argument if `fraction` is not from 0 to 1.
[[nodiscard]] PathPlace placeAlongPath(const Shape& path, double fraction, bool reversed);
/// A copy of `shape` moved `distance` along a path, the edges of `path` joined end to end: by
/// as far as the place that far along is from where the path starts. An open path starts at
/// its end nearer `near`, or the other end if `reversed`; a closed one at its point nearest
/// `near`, going one way round or, if `reversed`, the other. With `turn`, the copy is also
/// turned as the path turns between the two places. A distance past the end of a closed path
/// goes on round it. Throws kernel::Error if the edges do not join into one chain.
[[nodiscard]] NamedShape alongPath(const NamedShape& shape, const Shape& path, const Point& near,
                                   bool reversed, double distance, bool turn,
                                   const std::string& prefix);

} // namespace lcad::kernel
