# Feature audit against a full CAD checklist

On 2026-11-12 LCAD was checked against a long checklist of what a parametric CAD program is
expected to have, using Fusion 360 as the benchmark. This page says, area by area, what LCAD
has, has in part, and lacks, and in what order the gaps are being closed. It is updated as they
are.

**Have** means it works, is tested, and is in [USING.md](USING.md). **Part** means some of it is
there; the note says what is not. **No** means it is not there at all.

The checklist also asked for NURBS surfacing like Rhino and subdivision modeling like Blender.
LCAD's kernel, Open CASCADE, holds exact B-rep and NURBS geometry, so surfaces can be built on
it without falling back to meshes. Subdivision modeling has no support in OCCT and would be a
large project of its own. Both come after the gaps in mechanical modeling below.

## 1. Sketching

| Item | State | Note |
|---|---|---|
| Line, chains of lines | Have | |
| Rectangle | Have | Two corners, center and corner, or three points at any angle. |
| Circle | Have | Center and radius, or three points. |
| Arc | Have | Center, start, and end; three points; tangent on from a curve. |
| Ellipse, polygon, slot, spline, point | Have | Polygon inside or around a circle; spline is fit-point only. |
| Construction geometry | Have | Any curve can be made construction. |
| Sketch text | Have | Text is a feature (Create > Text), raised, engraved, or a body. Since 2026-12-25, Sketch > Text also writes the outlines of letters into a sketch as curves, to edit and pull; they are not kept as text to change later. |
| Fillet | Have | Between two lines. |
| Chamfer | Have | Equal distance, between two lines. |
| Trim, extend, offset, mirror | Have | |
| Break, split | Have | Since 2026-11-27: Break, of a line or an arc at a point. |
| Sketch patterns (rectangular, circular) | Have | Each copy keeps the constraints among the originals; the copies are not tied to each other. |
| Move, copy, rotate, scale | Have | Since 2026-11-12, of what is selected. |
| Project edges of a body | Have | |
| Intersect (where a body crosses the sketch plane) | Have | Since 2026-12-09 |
| Project onto a surface | Part | Since 2026-12-09, Split Face with a sketch projects its curves straight along the sketch's normal onto faces and divides them there; Wrap Onto Face wraps a sketch round a cylinder. No 3D curves on a face to sweep along or to keep in a sketch. |
| Constraints: coincident, horizontal, vertical, parallel, perpendicular, tangent, equal, concentric, midpoint, collinear, symmetric, fix | Have | |
| Curvature (G2), smooth | Have | Since 2026-12-11: Smooth, between a spline and a line, an arc, or a spline at their ends; Tangent takes splines too. |
| Dimensions: length, horizontal, vertical, aligned, point to line, radius, diameter, angle | Have | |
| Reference (driven) dimensions | Have | Since 2026-11-12: a dimension that would over-constrain goes in as one, in brackets. |
| Fully constrained detection, what can still move, what conflicts | Have | |
| Dragging dimension values | Have | Since 2026-11-12. |
| Expressions in dimensions | Have | |

### Snapping and automatic constraints

| Item | State | Note |
|---|---|---|
| Snap to points, ends, the origin; Coincident added | Have | Drawing and, since 2026-11-12, dragging. |
| Snap to middles of lines and arcs; Midpoint added | Have | |
| Snap onto curves; point-on-curve added | Have | |
| Horizontal and vertical while drawing a line | Have | |
| Snap to circle centers | Have | Centers are points, so they snap as points. |
| Parallel, perpendicular, tangent detected while drawing | Have | Lines, since 2026-11-12: parallel or square to any line, tangent on from an arc. |
| Equal lengths and radii detected | Have | Since 2026-11-27: lines and circles as they are drawn. |
| Snap to intersections | Have | Since 2026-11-12. |
| Snap to quadrants | Have | Since 2026-11-12. |
| Grid snapping | Have | Steps that follow the zoom. |
| Marker showing the snap before release | Have | |
| Inference can be switched off | Have | |

## 2. Construction geometry

| Item | State | Note |
|---|---|---|
| Origin planes, axes, point | Have | |
| Offset plane, from an origin plane or a flat face | Have | |
| Plane at angle, about an axis or an edge | Have | Since 2026-11-12. |
| Midplane, between parallel planes or halving an angle | Have | Since 2026-11-12. |
| Offset from another construction plane | Have | Since 2026-11-12. |
| Tangent plane | Have | Since 2026-11-27, to a cylinder or a sphere. |
| Plane through three points | Have | Since 2026-12-09, through corners of a body. |
| Plane along a path | Have | Since 2026-12-09: square to a sketch's curves, part of the way along. |
| Axis: origin, along an edge, through a cylinder, cone, or torus | Have | |
| Axis through two planes, perpendicular to a face | Have | Since 2026-11-27. |
| Axis through two points | Have | Since 2026-12-09, through corners of a body, which are named now. |
| Construction points | Have | Since 2026-12-09: at a corner, at the center of a round edge or face, where an edge crosses a plane, where three planes meet. Planes and axes go through them; Project brings them into sketches. |
| Rename, hide, edit planes and axes | Have | |
| Drag a plane's offset in the 3D view | Have | Since 2026-11-13, with the pull's arrow. |

## 3. Solids

| Item | State | Note |
|---|---|---|
| Pull (extrude): one side, both sides, symmetric, to a face, taper | Have | |
| Pull through all | Have | Since 2026-11-12. |
| Revolve, loft, sweep | Have | Loft and sweep since 2026-11-12; a loft to a face of a body since 2026-12-09. |
| Hole: simple, counterbore, countersink | Have | |
| Thread | Have | Modeled 60° thread, outside or inside; metric sizes M2 to M30 give the pitch. |
| Coil, pipe | Have | Since 2026-11-12. |
| Emboss and engrave text | Have | Create > Text. |
| Rib | Have | Since 2026-12-09: from an open line of a sketch to the body, joined to it. |
| Web (a grid of ribs) | Have | Since 2026-12-09: walls along open lines, carried on to the body. |
| Emboss of a sketch onto a curved face | Have | Since 2026-12-25: Pull > Wrap Onto Face, onto the round face of a cylinder from a sketch on a plane parallel to its axis, raised or sunk. |
| Primitives: box, cylinder, sphere, cone, torus | Have | |
| Fillet, chamfer, shell | Have | One radius or distance per feature; chamfer by one distance or two. |
| Draft | Have | Since 2026-11-12, about an origin or construction plane. |
| Offset, move, delete face; repair | Have | |
| Replace face | Have | Since 2026-12-09: up to a plane, a sketch, or a surface, or cut back to it. |
| Split body along a plane | Have | Since 2026-11-12. |
| Split body by a surface, a body, or a sketch | Have | Since 2026-12-09. |
| Split face | Have | Since 2026-12-09: along a plane, a sketch, or a surface, the body left whole. |
| Combine bodies as a command | Have | Since 2026-11-12. |
| Move, copy bodies | Have | Since 2026-11-12, by distances and a turn about an axis. |
| Scale bodies | Have | In Move/Copy Body, about the body's middle. |
| Mirror, rectangular and circular patterns | Have | |
| Pattern along a path | Have | Since 2026-12-09: spread over the path or set apart, moved or turned with it. |

## 4. Surfaces, freeform, mesh, sheet metal

| Item | State | Note |
|---|---|---|
| Surface bodies; surface pull, patch, stitch, thicken | Have | Since 2026-11-12. |
| Offset surface | Have | Since 2026-11-12. |
| Surface revolve | Have | Since 2026-11-13. |
| Surface loft, surface sweep | Have | Since 2026-12-09, from open or closed curves of sketches. |
| Trim surfaces | Have | Since 2026-12-09: by a plane, a sketch, or a surface, keeping either side. |
| Extend surfaces | Have | Since 2026-12-09: past edges of the border, the way the surface goes there. |
| Boundary surfaces | Have | Since 2026-12-09: Fill, flat, through the edges, or smooth with the faces round them. |
| Subdivision (freeform) modeling | No | See the top of this page. |
| Mesh import (STL, OBJ, 3MF) to solids | Part | Pull request #15, not merged. |
| Mesh export (STL, 3MF, OBJ) | Have | |
| Mesh editing | No | |
| Sheet metal | Part | Since 2026-12-25: Edge Flange bends a sheet up along straight edges, by an angle round a bend radius, up to a hem folded right back; Flat Pattern lays any bent sheet of even thickness, flat faces and round bends, out flat with a K factor, as a body of its own, with bend lines if asked. A sheet along an open profile is a Surface Pull thickened, which lays out flat too. No sheet metal rules, a contour flange command, or corner reliefs; flanges on edges that meet leave the corner open. |

## 5. Assemblies

| Item | State | Note |
|---|---|---|
| Components, insert, copy, ground, activate | Have | |
| Joints: rigid, revolute, slider, cylindrical, pin-slot, planar, ball; limits; animation | Have | |
| Interference checking, materials, mass properties | Have | |
| Linked parts from other documents | Have | |
| Rigid groups, motion links, contact sets | Have | Since 2026-12-09: rigid groups, and motion links between joints with a ratio. Since 2026-12-25: contact sets, which stop a joint where their parts meet, when it is edited or animated. |
| Exploded views | Have | Since 2026-12-09: in the 3D view, and as drawing views; outward or along an axis. |

## 6. Measuring and inspection

| Item | State | Note |
|---|---|---|
| Distance, angle, length, area, volume, center of mass | Have | |
| Section view in the 3D view | Have | Since 2026-11-12, along an origin or construction plane. |
| Curvature, draft, thickness analysis | Have | Since 2026-12-09: View > Analysis paints the bodies by each. |
| Geometry check | Have | |

## 7. Parametric history

| Item | State | Note |
|---|---|---|
| Timeline: edit, rename, suppress, roll back, reorder | Have | |
| Parameters with expressions | Have | |
| Dependent features update; failures say why | Have | |
| Undo and redo | Have | |
| Folders in the timeline | Have | Since 2026-12-09: groups that fold away, move as one, and are saved. |
| Configurations | Have | Since 2026-12-09: a table of variants setting parameters and suppression, switched from the status bar. |
| Direct editing of imported solids | Have | |

## 8. Drawings

| Item | State | Note |
|---|---|---|
| Base, projected, isometric, section, detail views | Have | |
| Dimensions, center marks, title block | Have | |
| PDF and DXF | Have | |
| Auxiliary and broken views | Have | Since 2026-12-09: an auxiliary view square to an edge of a view, turned in line with it; breaks across or up a view, with true dimensions across them. |
| GD&T, surface finish, weld symbols | Have | Since 2026-12-09: feature control frames of all fourteen characteristics, datum identifiers, surface finish, and weld symbols, with leaders to their view. |
| Parts list | Have | Since 2026-11-27, above the title block. |
| Balloons | Have | Since 2026-11-27. Numbered by hand, from the next free number. |
| DWG | No | |

## 9. Files

| Item | State | Note |
|---|---|---|
| STEP, IGES import; STEP export | Have | |
| STL, OBJ, 3MF export | Have | |
| IGES export | Have | Since 2026-11-13. |
| SAT, DWG | No | |
| Native files with crash recovery | Have | |

## 10. The interface

| Item | State | Note |
|---|---|---|
| Command search, shortcuts that can be changed, context menus | Have | |
| Selection filters, box select, Select Other for overlaps | Have | |
| Standard views, both projections, navigation cube | Have | |
| Display styles, grid | Have | |
| Repeat last command | Have | Edit menu, and first in the 3D view's right-click menu. |
| Saved camera views | Have | Since 2026-11-27, kept in the document. |
| Grid spacing setting | Have | Since 2026-11-27: View > Grid Spacing; the sketch's grid snap follows it. |

## Order of work

1. **Construction geometry:** plane at angle and midplane. Done.
2. **Solids:** pull through all, draft, split body. Done.
3. **Sketching:** center rectangle, three-point circle and arc, tangent arc, chamfer, and sketch
   patterns. Done.
4. **Snapping:** parallel, perpendicular, and tangent detected while drawing, and intersections.
   Done.
5. **Solids, second round:** thread, coil, pipe, combine as a command, and moving bodies. Done.
6. **Inspection:** a section view in the 3D view. Done.
7. **Surfaces:** surface pull, patch, stitch, and thicken. Done. Offsetting, lofting, and
   sweeping, done; trimming, extending, and filling between edges, done.
8. **Against Fusion 360, 2026-12-09:** a loft to a face, pattern along a path, split by a
   sketch or a surface, planes and axes through corners, a plane along a path, rib, split face,
   surface loft and sweep, trimming, extending, and filling surfaces, construction points,
   sketch intersect, web, replace face, draft, curvature, and thickness analysis, folders in the
   timeline, configurations, exploded views, auxiliary and broken drawing views, GD&T,
   surface finish, and weld symbols, rigid groups and motion links, the Smooth (G2)
   constraint, an emboss wrapped onto a round face, contact sets, text in a sketch, and edge
   flanges and the flat pattern of a bent sheet. Done.
