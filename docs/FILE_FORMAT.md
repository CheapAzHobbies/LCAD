# Native file format

The specification of format version 1, the format LCAD reads and writes. The design was decided
on 2026-10-12 and implemented in Phase 1; `src/document/src/File.cpp` is the implementation.

## Decision

An LCAD document is one file with the extension `.lcad`. It is a zip archive that holds the model
as JSON and its geometry as binary B-rep.

```
bracket.lcad
├── manifest.json        format version, the LCAD version that wrote the file, units
├── document.json        the model: components, bodies, sketches, parameters, feature history
├── geometry/
│   └── <id>.brep        one exact shape per file, in OCCT's binary B-rep format
└── thumbnail.png        preview for file managers and the open dialog
```

The archive is an ordinary zip file: `unzip -l part.lcad` lists it, and the two JSON files are
indented text.

### manifest.json

```json
{
  "format": "lcad",
  "formatVersion": 1,
  "writtenBy": {
    "application": "LCAD",
    "version": "0.0.1",
    "kernel": "OCCT 7.6.3"
  },
  "units": {
    "length": "mm"
  }
}
```

| Field | Meaning |
|---|---|
| `format` | Always `"lcad"`. A zip file without it is not an LCAD document. |
| `formatVersion` | The version of this specification the file follows. |
| `writtenBy` | The program that wrote the file, and the geometry kernel it was built with. For diagnosis only; nothing is decided from it. |
| `units.length` | The unit lengths are shown in. Version 1 knows only `"mm"`, and a reader refuses any other value. Geometry is stored in millimeters whatever this says. |

### document.json

```json
{
  "nextId": 3,
  "bodies": [
    {
      "id": 1,
      "name": "Box",
      "visible": true,
      "geometry": {
        "file": "geometry/1.brep",
        "role": "source"
      }
    }
  ]
}
```

| Field | Meaning |
|---|---|
| `nextId` | The id the next new object gets. Larger than every id in the file. Ids are never reused, so this can be larger than the number of objects. |
| `bodies` | The bodies, in the order they were created. |
| `id` | A whole number greater than zero, unique in the document. |
| `name` | Text, not empty. Names need not be unique. |
| `visible` | Whether the body is shown. |
| `geometry.file` | The archive entry that holds the body's shape. |
| `geometry.role` | What that entry is to the document; see below. Version 1 knows only `"source"`. |

`document.json` may also hold `sketches`, a list. It is optional: a document without sketches
has no such field, and a file written before sketches existed opens as it always did.

```json
{
  "id": 2,
  "name": "Sketch 1",
  "visible": true,
  "plane": { "origin": [0, 0, 0], "normal": [0, 0, 1], "xDirection": [1, 0, 0] },
  "nextEntityId": 5,
  "nextConstraintId": 3,
  "entities": [
    { "id": 1, "kind": "point", "x": 0, "y": 0, "owner": 0, "construction": false, "fixed": true },
    { "id": 2, "kind": "line", "start": 3, "end": 4, "construction": false, "fixed": false },
    { "id": 3, "kind": "point", "x": 0, "y": 0, "owner": 2, "construction": false, "fixed": false },
    { "id": 4, "kind": "point", "x": 40, "y": 0, "owner": 2, "construction": false, "fixed": false }
  ],
  "constraints": [
    { "id": 1, "kind": "Horizontal", "entities": [2, 0, 0], "value": 0, "value2": 0 },
    { "id": 2, "kind": "Distance", "entities": [3, 4, 0], "value": 40, "value2": 0 }
  ]
}
```

| Field | Meaning |
|---|---|
| `id`, `name`, `visible` | As for a body. Sketches and bodies share one range of ids. |
| `plane` | Where the sketch sits in space: a point of the plane, its normal (the side the sketch is looked at from), and the direction of the sketch's own X. The directions are of unit length and square to each other. |
| `entities` | The geometry. Every position is a `point`; a `line` names its `start` and `end`, a `circle` its `center` and has a `radius`, an `arc` names its `center`, `start`, and `end` (it runs counter-clockwise from start to end), an `ellipse` names its `center` and `major` (the end of its major axis) and has a `minorRadius`, and a `spline` lists its `controlPoints` (a clamped B-spline of degree 3, or less with fewer points, with its knots spread evenly). `owner` is the curve a point belongs to, or 0. The first entity is the sketch's origin: a fixed point at (0, 0) that belongs to nothing. |
| `construction` | Geometry that guides the sketch and is left out of its outlines. |
| `fixed` | Reference geometry, which the solver leaves where it is. |
| `constraints` | `kind` is one of `Coincident`, `PointOnLine`, `PointOnCircle`, `Horizontal`, `Vertical`, `Parallel`, `Perpendicular`, `Tangent`, `Equal`, `Concentric`, `Midpoint`, `Symmetric`, `Collinear`, `Fix`, `Smooth`, `Distance`, `DistanceX`, `DistanceY`, `PointLineDistance`, `Radius`, `Diameter`, `Angle`. `entities` are the up to three entities it is about, 0 for none. `value` is a dimension's value in millimeters or radians. `markers`, only where a symbol was moved, is `[shift, side, shift, side]` for the first and second curve the symbol hangs on: how far from the curve's middle as a share of the curve, and on which side. `label`, only on a dimension whose value was moved, is `[x, y]`: where the value is, in millimeters, from the middle of what a distance measures, the center of a circle or an arc, or the corner of an angle. `reference`, only on a reference dimension, is `true`: it shows what the geometry measures and does not set it; its `value` is what it measured when the file was saved. |
| `nextEntityId`, `nextConstraintId` | The ids the next entity and constraint get, as `nextId` is for objects. |

Numbers are written with every digit, so a sketch comes back exactly as it was saved and is as
constrained on reopening as it was on saving. A sketch that does not fit together (a line whose
end is not a point, a constraint on entities it does not take, no origin) makes the file
damaged, and the file is refused as a whole like any other.

`document.json` may also hold `features`, `timeline`, and `marker`. Like `sketches` they are
optional, and a file without them opens as it always did.

```json
{
  "id": 7, "name": "Pull 1", "kind": "Pull", "suppressed": false,
  "body": 8, "sketch": 2, "regions": [[3, 6, 9, 12]],
  "operation": "NewBody", "distance": 8, "distanceBack": 0, "symmetric": false,
  "axis": 0, "angle": 360, "edges": [], "faces": [], "size": 1
}
```

| Field | Meaning |
|---|---|
| `kind` | `Pull`, `Revolve`, `Fillet`, `Chamfer`, `Shell`, `Mirror`, `Rectangular Pattern`, `Circular Pattern`, `Plane` (a construction plane), `Hole`, `Axis` (a construction axis), `Offset Face`, `Move Face`, `Delete Face`, `Repair`, `Loft`, `Sweep`, `Draft`, `Split Body`, `Combine`, `Move Body`, `Pipe`, `Coil`, `Thread`, `Surface Pull`, `Patch`, `Stitch`, `Thicken`, `Offset Surface`, `Surface Revolve`, `Text`, `Path Pattern`, `Rib`, `Surface Loft`, `Surface Sweep`, `Split Face`, `Trim Surface`, `Point` (a construction point), `Web`, `Replace Face`, `Extend Surface`, `Fill`, `Flat Pattern`, or `Edge Flange`. |
| `suppressed` | Left out of the model, and kept. |
| `body` | The body it changes, or for a pull or revolve with `operation` `NewBody`, the body it makes. |
| `sketch`, `regions` | A pull's or revolve's sketch, and its closed areas, each by the ids of the curves around it, sorted. An empty list means every area of the sketch. |
| `sections` | A loft only: its sections after the first, in order, each `{"sketch", "region"}`: a sketch and one closed area of it, by the ids of the curves around it, sorted. A section on a face of a body is `{"body", "face"}` instead: the body's id and the face's name, and its outline is the face's outer edge. The first section is the loft's `sketch` and the one area in its `regions`. |
| `pathSketch` | A sweep only: the sketch whose curves, joined end to end, its `regions` are moved along. |
| `operation` | `NewBody`, `Join`, `Cut`, or `Intersect`. |
| `distance`, `distanceBack`, `symmetric` | How far a pull goes along the sketch's normal, how far the other way (0 for one side), and whether `distance` is split evenly to both sides. |
| `axis`, `angle` | The sketch line a revolve turns about, and how far, in degrees. A circular pattern's `angle` too. |
| `reference` (revolve) | Written only when a revolve turns about an axis of the model rather than a sketch line: `X`, `Y`, `Z`, or `axis:` and the id of a construction axis. Its `axis` is then 0. |
| `edges`, `faces` | A fillet's or chamfer's edges, a shell's open faces, the faces an Offset Face, Move Face, or Delete Face changes, the edges an Extend Surface carries `body` on past (by its `distance`), the edges round the gaps a Fill fills, by name (see ARCHITECTURE.md, section 11). |
| `tangent` | A fill only: whether each gap is filled smooth with the faces round it, rather than flat where it lies in one plane. |
| `reference` (move face) | Move Face only: the direction, as for a pattern (`X`, `Y`, `Z`, the name of an edge or face, or `axis:` and an id); its `distance` is how far. An Offset Face's `distance` is how far along the faces' normals. |
| `size` | A fillet's radius, a chamfer's distance, a shell's wall thickness, a hole's diameter. |
| `taper` | A pull only, and only when not zero: how far its sides lean in, in degrees. |
| `throughAll` (pull) | A pull only, written only when true: it goes through every body, the way `distance` points, or both ways if `symmetric`; `distance` gives only the way. |
| `faces`, `reference`, `angle` (draft) | A draft only: the faces it tilts, the plane they are tilted about (`XY`, `XZ`, `YZ`, `plane:` and an id, or a flat face of `body`), and by how many degrees. |
| `tools`, `keepTools` (combine) | A combine only: the bodies joined to, cut out of, or intersected with `body`, as `operation` says, and whether they stay bodies of their own. |
| `move`, `copy`, `reference`, `angle`, `tools`, `scale` (move body) | A move only: how many times as large about its middle (written only when not 1), then how far along X, Y, and Z; the axis it is turned about (empty for none) and by how many degrees; and whether it makes a moved copy of the body in `tools` as `body` rather than moving `body`. |
| `pathSketch`, `size`, `wall` (pipe) | A pipe only: the sketch whose curves it runs along, its outside diameter, and its wall thickness (0 for a solid rod). |
| `reference`, `size`, `pitch`, `turns`, `section` (coil) | A coil only: the axis it winds about, its diameter, the rise of a turn, how many turns, and the diameter of its wire. |
| `sketch`, `distance`, `symmetric` (surface pull) | A surface pull only: every curve of the sketch, pulled `distance` along its normal, or half each way. |
| `sketch`, `sections` (surface loft) | A surface loft only: the sketches it goes through, in order, `sketch` first; each of `sections` has only a `sketch`, and an empty `region`, as all the curves of a sketch are taken. |
| `sketch`, `pathSketch` (surface sweep) | A surface sweep only: the sketch whose curves are swept, and the one whose curves, joined end to end, they go along. |
| `sketch`, `axis`, `reference`, `angle` (surface revolve) | A surface revolve only: every curve of the sketch but its axis, turned about the sketch line `axis`, or the model axis `reference` as for a revolve, by `angle` degrees. |
| `sketch`, `regions` (patch) | A patch only: the closed areas filled with flat faces. |
| `tools`, `size` (stitch) | A stitch only: the bodies sewn to `body`, and the widest gap it closes. |
| `tools`, `size` (offset surface) | An offset surface only: the surface it is offset from, and how far; `body` is the new surface. |
| `edges`, `distance`, `angle`, `size`, `flipped` (edge flange) | An edge flange only: the straight edges of `body` it goes on; how far each flange goes on past its bend, in millimeters; how far it bends, in degrees, more than 0 and up to 180 (a hem, which needs a bend radius); the radius inside the bend; and whether it bends toward the other side of the sheet from the face the edge is on. |
| `tools`, `faces`, `size`, `bendLines` (flat pattern) | A flat pattern only: the sheet it lays out, as a list of one body; its flat face that stays where it is; the K factor, 0 to 1, where in the thickness the bends keep their length, from the inside; and whether that face is divided across the middle of each bend (false if missing). `body` is the flat pattern. |
| `text`, `font`, `at`, `size`, `distance` (text) | Text only: the words, in UTF-8; the font's family; where on its `sketch`'s plane it starts, `[u, v]`, the left of its baseline; how tall its letters are; and how far it is pulled. `operation` and `body` as for a pull. |
| `size` (thicken) | A thicken only: how thick the solid made of the surface `body` is; negative is the other way. |
| `size2` (chamfer) | A chamfer of two distances only: the distance on the other face at each edge, `size` being on the first. |
| `faces`, `pitch` (thread) | A thread only: the cylindrical face of `body` it is cut into, and its pitch. |
| `reference`, `sketch`, `tools` (split body) | A split only: what `body` is cut with. A valid `sketch` cuts along that sketch's curves, pulled straight through the body; otherwise a `tools` list (written only when it has one, a surface or another body) cuts with that body's faces; otherwise `reference` is the plane to cut along, as for a draft. A split face has them too, with the faces it divides in `faces`; each piece of a face keeps its name, the second and later with `;2`, `;3`, and so on. A trim surface has them too, for the surface `body` it cuts, with `flipped`: whether it keeps the side the cutter faces away from. A replace face has them too, for the plane, sketch, or surface the faces in `faces` are moved to. |
| `extentBody`, `extentFace`, `wrap` | A pull up to a face only: the body, and the name of its flat face, that the pull ends in. With `wrap` (written only when true) the face is a round one, the face of a cylinder, and the outlines are wrapped onto it, keeping their size, standing `distance` out of it (a negative distance is into it); the sketch's plane is parallel to its axis. |
| `sources`, `reference`, `reference2`, `count`, `count2`, `spacing`, `spacing2` | Mirror and patterns only: the features copied (empty: the whole body), the plane, direction, or axis (`XY`, `XZ`, `YZ`, `X`, `Y`, `Z`, a face or edge name, `plane:` and the id of a construction plane, or `axis:` and the id of a construction axis), how many, and how far apart. |
| `pathSketch`, `fillPath`, `turnWithPath`, `flipped` (path pattern) | A path pattern only: the sketch whose curves, joined end to end, the copies go along; whether they are spread over the whole path rather than `spacing` apart; whether each is turned as the path turns; and whether the path starts from its other end, or goes the other way round a closed one. Its `reference` and `reference2` are empty. |
| `sketch`, `body`, `size`, `distance`, `flipped` (web) | A web only: the sketch with its open lines, the body the walls reach and are joined to, the thickness of each wall, half each side of its line, how deep it reaches from the sketch's plane, and whether it reaches along the plane's normal rather than against it. |
| `sketch`, `body`, `size`, `flipped` (rib) | A rib only: the sketch with its open line, the body it fills to and is joined to, its thickness, half each side of the sketch's plane, and whether it fills the other way from the line: the larger of the two fills, where the line reaches the body both ways. |
| `holeKind`, `throughAll`, `tipAngle`, `headDiameter`, `headDepth`, `countersinkAngle`, `flipped` | A hole only: `Simple`, `Counterbore`, or `Countersink`; right through or to `distance` with a point of `tipAngle` degrees; the width and depth of a counterbore or the angle of a countersink; and whether it is drilled toward the side the sketch is seen from. Its `size` is the diameter. The holes go at `points`, entities of its `sketch`; left out, at the sketch's free-standing points, or with none of those, at the centers of its circles. |
| `reference`, `visible` | A construction plane only: what it is placed against (`XY`, `XZ`, `YZ`, `plane:` and the id of another construction plane, or the name of a flat face of `body`), and whether it is shown. Its `distance` is how far it is from that, along its normal. It makes no body; `body` is 0 for one placed against an origin plane. |
| `planeKind`, `reference2` | A construction plane that is not an offset plane only. `At Angle`: it goes through the axis `reference2` (`X`, `Y`, `Z`, `axis:` and an id, or the name of a straight edge of `body`), turned `angle` degrees about it from `reference`. `Midplane`: it lies halfway between `reference` and the plane or flat face `reference2`, or halves the angle between them if they are not parallel. `Tangent`: it touches the round face `reference` of `body` at the face's middle, turned `angle` degrees about the face's axis; `reference2` is empty. `Three Points`: it goes through the corners `reference`, `reference2`, and `reference3` of `body`, each of which may instead be `point:` and the id of a construction point; only this kind has `reference3`. `Along Path`: it stands square to the curves of `pathSketch`, joined end to end, `pathPosition` of the way along them (0 at their start, 1 at their end), measured from their end if `flipped`; its `reference` and `reference2` are empty, and only this kind has `pathSketch`, `pathPosition`, and `flipped`. A corner is named `corner:` and the names of the faces that meet there, sorted and joined by `|`, then `#` and a number that tells apart corners with the same faces, in the order of where they are. |
| `axisKind`, `reference2` | A construction axis that is not along something only. `Two Planes`: it lies where the planes `reference` and `reference2` meet, each an origin plane, `plane:` and an id, or a flat face of `body`. `Two Points`: it runs from the corner `reference` of `body` through the corner `reference2`, either of which may instead be `point:` and the id of a construction point. |
| `pointKind`, `reference`, `reference2`, `reference3`, `visible` (point) | A construction point only, and all of them always. `Corner`: at the corner `reference` of `body`. `Center`: at the center of the edge or face `reference` of `body`: of a circle, an ellipse, a sphere, or a torus; on the axis of a cylinder or a cone, level with the middle of the face; or the middle of a flat face. `Edge And Plane`: where the edge `reference` of `body` crosses the plane `reference2` (an origin plane, `plane:` and an id, or a flat face of `body`), a straight edge counting as its whole line. `Three Planes`: where the planes `reference`, `reference2`, and `reference3` meet; `body` is 0. The others are empty where the kind does not use them. It makes no body. |
| `reference`, `visible` (axis) | A construction axis only: what it runs along (`X`, `Y`, `Z`, or the name of an edge or a face of `body`: a straight edge, or a round edge or face, whose axis it is), and whether it is shown. It makes no body; `body` is 0 for an origin axis. |

`document.json` may also hold `parameters`, a list of `{"id", "name", "expression", "comment"}`.
A feature may have `expressions`, an object from the name of a value (`distance`, `size`,
`count`, and so on) to the expression it is worked out from, and a sketch `expressions`, from
the id of a dimension to its expression. The values stored next to them are what the
expressions came to when the file was saved; on opening they are worked out again.

`configurations`, left out when there are none, lists the variants of the design, each with an
`id`, a `name`, `parameters`, a list of `{"parameter", "expression"}`: the id of a parameter and
the expression it takes in that configuration, and `features`, a list of `{"feature",
"suppressed"}`. `activeConfiguration`, if present, is the id of the one the model is in; the
parameters and features in the file are already as it sets them.

A sketch that follows something has `attachedTo`, the id of a construction plane or of a body,
and `attachedFace`, the name of the body's face (empty for a plane). Its `plane` is then where it
was when the file was saved, and it is placed again from what it follows on opening.

A drawing has `partsList`, `true`, only where it shows a parts list above its title block.

A body that a feature makes is written as `{"id", "name", "visible", "madeBy"}`, without
geometry: it is built again from its feature on opening.

### Components and assemblies

Added in Phase 5, still in version 1: each of the following is optional, and a file without it
opens as it always did.

A body, a sketch, and a feature may have `component`, the id of the component it is part of
(none for the document itself; its geometry, or its plane, is then in the component's own
coordinates). A body may have `material`, the name of what it is made of, and a body no feature
makes, or a feature, may have `tag`, the text the names of its faces start with in place of its
id (a copy of a component keeps its original's, so that the copy's features find their faces).

A body may also have `piece`, set where a feature leaves solids that do not touch. The body the
feature works on holds the first of them, and `piece` says which of the others this body holds,
from 1, with `madeBy` naming that feature. A body with `discarded` set to true was deleted while
the feature behind it stayed for the sake of its other solids: it has no shape, and is not made
again.

`components` lists `{"id", "name"}`, and for a linked part `link`, the path of its document
relative to this one's folder (or whole), and `linkStamp`, what identifies the content that
file had when it was last read. Each component appears at least once in `occurrences`:

```json
{ "id": 21, "component": 20, "parent": 0,
  "placement": { "origin": [80, 20, 15], "xAxis": [1, 0, 0], "yAxis": [0, 1, 0], "zAxis": [0, 0, 1] },
  "grounded": false, "visible": true, "suppressed": false }
```

| Field | Meaning |
|---|---|
| `component` | The component that appears. |
| `parent` | The component it appears in, 0 for the document itself. A component never appears inside itself. |
| `placement` | Where it is in the parent's coordinates when no joint places it: its origin and its X, Y, and Z directions, of unit length, square, and right-handed. |
| `grounded` | Joints move the other side, not this one. |
| `visible`, `suppressed` | Shown; left out of the assembly altogether. |

`joints` lists the joints:

```json
{ "id": 30, "name": "Revolute 1", "kind": "Revolute", "component": 0,
  "moving": { "path": [23], "kind": "face", "body": 24, "name": "24/f5", "snap": "center" },
  "fixed": { "path": [21], "kind": "face", "body": 22, "name": "22/f4", "snap": "center" },
  "offset": 0, "angle": 0, "flipped": false,
  "values": [30, 0, 0], "limits": [{ "minimum": -90, "maximum": 90 }, {}, {}],
  "suppressed": false }
```

| Field | Meaning |
|---|---|
| `kind` | `Rigid`, `Revolute`, `Slider`, `Cylindrical`, `Pin-Slot`, `Planar`, `Ball`, `Rigid Group`, `Motion Link`, or `Contact Set`. |
| `component` | The component the joint is part of; both sides lie in it. 0 for the document itself. |
| `moving`, `fixed` | Where each side is: `path`, the occurrences from the joint's component down to the part (empty for the component's own bodies); `kind`, `origin`, `face`, or `edge`; the `body` and the `name` of its face or edge; and `snap`, `center`, `start`, or `end`, along a straight edge or a round face. |
| `offset`, `angle`, `flipped` | How far the moving side stands off along the joint's axis, in millimeters, and turns about it, in degrees, and whether it faces the same way rather than against. |
| `values`, `limits` | How far the joint has moved along each way it moves (in degrees or millimeters, in the order its kind lists them), and the least and most for each, where there are limits. |
| `members` | For a rigid group: the occurrences it holds, each `{"occurrence", "placement"}`, where it stands against the first, which stands as it is. For a contact set: the occurrences that stop one another, each `{"occurrence"}`. Either way they lie directly in its `component`. |
| `driver`, `driverMotion`, `driven`, `drivenMotion`, `ratio` | For a motion link only: the joint that drives and the one it moves, the index of the motion of each (in the order its kind lists them), and how far the driven joint moves for each degree or millimeter of the driver. The driven joint's own `values` are where it stands with the driver at 0. |

A rigid group, a motion link, and a contact set have no `moving` and `fixed` sides, and no `values` of their own.

`materials` lists the document's own materials, `{"name", "density"}`, the density in grams per
cubic centimeter. Names not among them are LCAD's own materials.

A body of a linked part is stored like a body put in as it is, with `"role": "linked"` for its
geometry, and `linkKey`, which tells it apart among the bodies of the linked document, and
`faceNames`, the names its faces have there. It is not in the `timeline`: the linked document is
where it is made. It is the last known shape of that body, shown when the linked file cannot be
found. `timeline` lists the ids of the bodies
put in as they are, the sketches, and the features in the order they are applied; `marker`, if
present, is how many of them are applied. `groups`, left out when there are none, lists the
groups of the timeline, each with an `id`, a `name`, and `items`: the ids of the entries in it,
which follow one another in the `timeline`. Groups do not overlap. A feature that cannot be applied on opening does not
stop the file from opening: it is reported, with its reason, as a warning.

A reader ignores fields and archive entries it does not know, so that a later LCAD can add
optional ones without changing the version. Everything listed above is required, and a file
with a missing or wrong value is refused as a whole. LCAD never opens a document partially.

### Drawings, tools, and setups

These lists, each left out when empty, keep what the user chose. The views on a sheet and the
toolpaths of a setup are worked out from the model when they are wanted, and are not stored.

`drawings` is a list of sheets:

| Field | Meaning |
|---|---|
| `id`, `name` | As for other objects |
| `size` | `A4` to `A0`, `Letter`, `Tabloid`, `ANSI C`, `ANSI D` |
| `standard` | `iso` for first-angle projection, `ansi` for third-angle |
| `titleBlock` | `title`, `partNumber`, `revision`, `drawnBy`, `date`, `material`, `company` |
| `views` | Each with `id`, `kind` (`front`, `back`, `top`, `bottom`, `left`, `right`, `isometric`, `section`, `detail`, `auxiliary`), `label`, `scale` (sheet millimeters per model millimeter), `x` and `y` (its middle on the sheet), `showHidden`, `centerMarks`. A section, a detail, or an auxiliary view has `parent`. A section has `sectionVertical`, `sectionPosition`, `sectionFlipped`. A detail has `detailX`, `detailY`, `detailRadius`. An auxiliary view has `auxiliaryAngle`: the way it looks from across its parent, in degrees counter-clockwise from the parent's right (90 is from above). A view whose parts are drawn apart has `explode`, how many times its distance from the middle each part moves out, and `explodeDirection` (`outward`, `x`, `y`, `z`). A broken view has `breaks`, each with `vertical` (whether its lines run up the view) and `from` and `to`, what it leaves out in the view's coordinates, in model millimeters; `from` is less than `to` |
| `dimensions` | Each with `id`, `view`, `kind` (`aligned`, `horizontal`, `vertical`, `radius`, `diameter`), `first`, and but for a radius or a diameter `second`, then `offset` and `suffix`. A point is `body`, `path`, `edge` (the edge's name), and `where` (`start`, `end`, `middle`, `center`) |
| `notes` | Each with `id`, `text`, `x`, `y`, `height`; a balloon also has `balloon`, `true`, the `view` its leader points into, and `leaderX`, `leaderY`, where in that view, in millimeters of the model. A symbol has `symbol` (`featureControl`, `datum`, `surfaceFinish`, `weld`), and `view`, `leaderX`, `leaderY` if it has a leader. A feature control frame has `characteristic` (`straightness`, `flatness`, `circularity`, `cylindricity`, `lineProfile`, `surfaceProfile`, `angularity`, `perpendicularity`, `parallelism`, `position`, `concentricity`, `symmetry`, `circularRunout`, `totalRunout`), `tolerance`, `diametral`, `condition` (`none`, `maximum`, `least`), and `datums`, a list of at most three letters. A datum's `text` is its letter. A surface finish's `text` is its roughness, and it has `process` (`any`, `machined`, `notMachined`). A weld's `text` is its size, and it has `weld` (`fillet`, `squareGroove`, `vGroove`, `bevelGroove`, `plug`, `spot`, `seam`), `otherSide`, `allAround`, and `fieldWeld` |

`views` is a list of saved camera positions, each with `id`, `name`, `eye`, `center`, and `up`
(each three numbers: where the camera is, the point it looks at, and which way is up), `scale`,
and `perspective`. Written only when there are some.

`tools` is a list with `id`, `name`, `kind` (`flat`, `ball`, `drill`), `diameter`, `fluteLength`,
`stickout`, `flutes`, `tipAngle`, and `number`.

`setups` is a list with:

| Field | Meaning |
|---|---|
| `id`, `name` | As for other objects |
| `machine` | `name`, `dialect` (`grbl`, `linuxcnc`), `travelX`, `travelY`, `travelZ`, `rapidRate`, `maxFeed`, `maxSpindle`, and optionally `arcs`, whether curves are written as arcs (false if absent) |
| `stock` | `side`, `top`, `bottom`: how much around the part's box |
| `origin` | `stock top corner` or `stock top center` |
| `operations` | Each with `id`, `name`, `kind` (`face`, `pocket`, `contour`, `drill`), `tool`, `targets` (each `body`, `path`, and `face`, the face's name), `feed`, `plungeFeed`, `spindle`, `stepover`, `stepdown`, `clearance`, `retract`, `stockToLeave`, `side` (`outside`, `inside`), `peck`, `suppressed`. Optionally `rampAngle` (0, straight down, if absent), `tabs`, `tabWidth`, and `tabHeight` |

### Geometry

Each file in `geometry/` is one shape in OCCT's binary B-rep format, without display meshes.
Display meshes are regenerated when a document is opened.

### What is authoritative

`document.json` is the model. A file in `geometry/` is one of three things, and its `role` says
which:

- **`source`: the only copy.** A solid made directly, with no history that could rebuild it, or
  imported from another program's file.
- **`linked`: a copy.** The last known shape of a body of a linked part, kept for when its file
  cannot be found. The linked file is what is authoritative.
- **A cached result** (not in version 1). When features arrive, the shape a feature produced
  will be stored so that a document opens without recomputing, and can still show its geometry
  in a version of LCAD whose kernel would recompute it differently. That changes what a reader
  must do with the file, so it comes with a new format version.

### Preview

`thumbnail.png` is optional: a picture of the 3D view, at most 256 pixels on a side, taken when
the document was saved.

### Limits

A reader refuses an archive holding more than 4 GiB of uncompressed data, so that a damaged or
hostile file cannot exhaust memory. Every entry is checked against its zip checksum.

## Versioning

- `manifest.json` carries `formatVersion`, an integer that starts at 1.
- It increases whenever a file written the new way would be misread by an older LCAD. Adding
  an optional field that old readers can ignore does not increase it.
- LCAD opens older versions by running migrations in order: one function per step, from version
  N to N+1. Migration happens in memory. The file on disk is not touched until the user saves,
  and LCAD says so when saving will convert a file to a newer format.
- LCAD refuses a file whose `formatVersion` is newer than it understands, and names the LCAD
  version needed. It does not open such a file partially.
- Every released format version keeps a sample file in the test suite, so each migration stays
  tested for as long as LCAD can read that version.
- Version 1 is not frozen until LCAD's first release. Until then there is no older LCAD in
  anyone's hands to protect, so what a phase adds goes into version 1: sketches were added in
  Phase 2 as an optional field. The first release fixes version 1 as it is on that day.

### B-rep compatibility between OCCT versions

The same LCAD release is built against OCCT 7.6 on one distribution and 7.9 on another, and a
file saved on either must open on the other. OCCT's binary B-rep format has numbered versions of
its own, and its writer takes the version as an argument. LCAD always writes B-rep format
version 4, which OCCT 7.6 reads and writes and newer versions still read, and never "whatever is
current".

This is tested, not assumed. `tests/models/format-1/` holds the same document as written by
LCAD built against each OCCT series, every build reads all of them, and CI builds against both
7.6 and 7.9.

## Saving

- A save never modifies the existing file in place. LCAD writes the complete new archive to a
  temporary file in the same directory, flushes it to disk, and renames it over the target.
  A rename within one directory is atomic, so after a crash or power loss the file is either the
  whole old version or the whole new one. The directory entry is flushed too.
- The new file keeps the permissions of the one it replaces. Saving through a symbolic link
  updates the file the link points to.
- If a save fails, the existing file is untouched and no temporary file is left behind.
- No backup copy of the previous version is kept beside the document. The atomic replacement
  covers a failed save, and keeping old versions is the job of autosave and of version control.
- Autosave never writes to the user's file. Every minute LCAD writes a copy of each document with
  unsaved changes, as a complete `.lcad` file and in the same way as a save, into a folder of its
  own under `$XDG_STATE_HOME/lcad/recovery/` (by default `~/.local/state/lcad/recovery/`), with
  a note of the file it belongs to. After a crash LCAD offers to restore from it.
- Saving a document, saving a copy, exporting geometry, and packaging a project are four separate
  commands, as the brief requires. Saving and packaging write `.lcad` files; a package also
  writes copies of the files the document links to, with their links pointing at each other.

## Linked components

A component inserted from another file is stored as a link: the path relative to the referring
document's folder (`link`), and a stamp of the file's content (`linkStamp`: its size and a hash
of its bytes), which tells LCAD when the file changed. The bodies of the linked document are
copied into this one (role `linked`, above). A missing link is reported, and the copy is shown.
File > Linked Files is the dependency report, and Package Project gathers every linked file into
one portable folder. When a document is saved in another folder, its links are rewritten to lead
to the same files from there.

## Why this and not something else

| Option | Why not |
|---|---|
| A SQLite database | Its strength is updating part of a large file in place. An LCAD document's source of truth is a small history plus cached shapes, and rewriting it whole is cheap. In exchange SQLite gives up a format that can be inspected with an unzip tool and a text editor. Very large assemblies are handled by linking part files, not by one huge file. |
| A directory of files | Friendly to version control, but users expect a document to be one file they can email, copy to a USB stick, or attach to an issue. |
| OCCT's own document format | Follows from using OCCT's application framework for the model, which [ARCHITECTURE.md](ARCHITECTURE.md) decides against. |
| A single JSON or XML file | Binary geometry would have to be encoded as text, which is large and slow. |

A zip container holding a text description plus binary parts is also how comparable formats are
built, FreeCAD's `.FCStd` and 3MF among them.

## Libraries

libzip for the archive, nlohmann/json for JSON, and OCCT's `BinTools` for B-rep. Versions and
licenses are in [DEPENDENCIES.md](DEPENDENCIES.md).

## Not done yet

- **Where a projected edge came from.** A projected edge keeps the geometry, not the edge. (A
  sketch on a face now follows the face; see `attachedTo` above.)
- **Where a dimension's value is drawn.** Not stored: values place themselves.

- **The notice before converting.** When the first migration exists, LCAD has to say so before
  a save converts an older file to the newer format. There is no older format yet.
- **Inches.** `units.length` will accept `"in"` when LCAD can show lengths in inches.
- **Cached display meshes.** Not stored. To be reconsidered if large documents open slowly.
