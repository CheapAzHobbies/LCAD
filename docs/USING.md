# Using LCAD

What LCAD can do today, and how to do it. This grows with each phase; the
[roadmap](../ROADMAP.md) says what comes next.

LCAD sketches, pulls and revolves sketches into solids, rounds, bevels, hollows, patterns, and
drills them, keeps the steps in a timeline that can be edited, changes imported solids directly,
reads and writes other programs' files, and puts parts together into assemblies: components,
joints between them, linked parts from other documents, and their weight and overlaps. From a
model it makes engineering drawings, and toolpaths and G-code for a milling machine.

The box at the top chooses what the window is set up for: **Design**, **Drawing**, or
**Manufacture**. The toolbar, the menus, and the panel on the right change with it, and the model
stays as it is.

## The window

| Region | What it is for |
|---|---|
| Top bar | Menus; buttons for new, open, save, undo, and redo; a tab for each open document; command search. |
| Toolbar | The modeling tools. **Create** starts a sketch, pulls and revolves it, or makes a primitive. **Modify** changes solids. **Assemble** makes components and joins them. **Select** sets what a click picks. **View** fits the view, shows the grid, and sets how bodies are drawn. While a sketch is open, the sketch tools are here instead. |
| Browser (left) | The document as a tree. Tick a body or a sketch to show it, untick to hide it, right-click for more. Double-click a body to rename it, or a sketch to open it. The box above the tree filters by name. Under **Origin** are the reference planes and axes, which can be ticked to show them as guides. After the document's own bodies and sketches come its components, each with its own, and its joints. |
| 3D view | The model. |
| Properties (right) | While a command runs, its settings. While a sketch is open, the sketch: whether it is fully constrained, and the constraints on what is selected. Otherwise, what is selected: a body's name, visibility, and measurements, or the area, length, or position of a face, edge, or vertex. |
| Timeline (bottom) | The sketches and features in the order they are applied. |
| Status bar | What is selected and its measurement, the command in progress, short messages such as "Saved". |

## Finding a command

Press **S** (or Ctrl + K) and type part of a command's name, or another word for it: "ball"
finds Sphere, "zoom all" finds Fit, "dark mode" finds the dark theme. Enter starts the
highlighted command, the arrow keys move the highlight, and Esc closes the box. With nothing
typed, the box lists the commands you used last.

Every command is also in a menu. Commands that cannot be used at the moment are shown grayed.

## Making a solid

1. Click a shape under **Create** in the toolbar, or find it with the command search.
2. Its settings open on the right, and a see-through preview appears in the 3D view and follows
   what you type. Sizes are in millimeters.
3. Press Enter, or click **OK**. Press Esc, or click Cancel, to give up.

Each solid you create is one undo step. You can turn and zoom the view while the panel is open.

## Making a solid from a sketch

This is how most parts start: sketch an outline, then **Pull** it into a solid (what other
programs call extrude).

1. Draw a closed outline in a sketch. You do not have to finish the sketch first.
2. Press **E**, or click **Pull** under **Create**. If the sketch has one closed area, it is
   picked already; otherwise click the areas you want in the 3D view (they light up under the
   pointer; a second click lets one go).
3. Type the distance on the right, or drag the arrow in the 3D view up or down, or type the
   distance into the box beside the arrow and press Enter. A negative distance, or **Flip
   Direction**, pulls the other way. **Direction** pulls to one side, by the same amount to
   both sides (**Symmetric**), by different amounts (**Two Sides**), up to a flat face you
   click in the 3D view (**To Face**), which it then follows, or through every body that way
   (**Through All**: **Flip Direction** chooses the way). **Taper** leans the sides in as the
   pull goes out (negative leans them out); it works on a pull to one side.
   **Wrap Onto Face** embosses the outline onto a round face you click: it is laid round the
   face keeping its size, as a label is stuck on a can, and stands **Depth** out of it; a
   negative depth sinks it in, and Cut cuts it out of the body. The sketch's plane has to be
   parallel to the axis of the round face, as a plane that touches it is.
4. **Operation**: a **New Body**, **Join** it to a body, **Cut** it out of one, or keep only
   what it shares with one (**Intersect**). Until you choose, LCAD guesses: a pull that lies
   mostly inside a body cuts it, one that touches a body joins it, one on its own is a new body.
5. Press Enter or click **OK**. The sketch is hidden; show it again from the browser.

The 3D view shows the result as you type. If it cannot be made, the panel says why and OK waits.

Parts that do not touch are separate bodies. Pull two outlines that lie apart and you get a body
for each, both from the one Pull, so changing its distance changes both. A cut right across a
body leaves two bodies the same way, and so do pattern or mirror copies that do not touch the
original. Delete one body and the others stay; delete the Pull from the timeline and all of them
go.

### When something takes a long time

LCAD never gives up on a hard shape by itself, and the window stays alive while it works. After a
moment a small box says what it is working on and for how long. Leave it as long as you like, or
click **Stop**:

- A feature you stop keeps what it last came to, so the model stays as it was, and the timeline says
  it was stopped. Change it, undo it, or choose **Build Again** on its menu in the timeline to give
  it another go.
- A preview you stop has not failed. **OK** still makes the feature, however long that takes.
- Some work takes a while to notice. If it has not stopped after a few seconds, the box says so, and
  you can keep waiting or choose **Save and Close LCAD**. Your work comes back the next time you
  start LCAD, with that one step left out.

If the geometry library crashes on a shape, LCAD catches it where it can: that feature is marked as
failed, a copy of your work is kept, and you are told to save and restart.

**Revolve** turns closed areas about a line of the same sketch (draw that line as construction
geometry if it is not part of the outline), an origin axis, or a construction axis: choose it
under **Axis** in the panel. **Mirror**, **Rectangular Pattern**, and **Circular
Pattern** (under **Create**, and the pattern button in the toolbar) copy pulls and revolves, or
a whole body: select the feature in the timeline first, or check it in the panel. The plane,
direction, or axis is one through the origin, a construction plane or axis, or an edge or face
you click in the 3D view.

**Pattern on Path** (beside them) copies the same way along the curves of a sketch, which have to
join end to end, open or closed: choose the sketch under **Path**. The copies are spread over the
whole path, or, with **Spread over the whole path** unchecked, set **Spacing** apart along it. An
open path starts at its end nearer what is copied, and a closed one at its point nearest it;
**Flip Direction** starts from the other end, or goes the other way round. With **Turn with the
path**, each copy is turned as the path turns, so that a slot along a curve stays along it.

## Surfaces

A surface is a body of faces that need not enclose anything: a sheet. Surfaces are made under
**Create > Surface**, and end up as solids:

- **Surface Pull** pulls every curve of a sketch, open or closed, into a surface: choose the
  sketch, type the distance, and check **Half each way** for both sides of the sketch.
- **Surface Revolve** turns every curve of a sketch, open or closed, about an axis into a
  surface: choose the sketch, the axis (a line of the sketch, which is left out, or an origin
  or construction axis), and the angle. A vase from its side profile, for instance.
- **Surface Loft** goes through the curves of two sketches or more, in order: click the curves
  of each sketch in the 3D view, or choose it under **Add**; a click on one already picked lets
  it go, as does **Remove**. The curves of each sketch are joined end to end, and have to be all
  open or all closed. Unlike **Loft**, the sketches need not be closed areas, and the result is
  a sheet.
- **Surface Sweep** moves every curve of a sketch, open or closed, along the curves of another
  sketch, the path, which have to join end to end: choose the two sketches under **Curves** and
  **Path**.
- **Patch** fills closed areas of a sketch, clicked in the 3D view, with flat faces.
- **Fill** fills a gap that edges of a surface's border go round, such as the open end of a
  tube: click the edges, Shift-clicking for more; several gaps can be filled at once. A gap in
  one plane is filled flat; one that is not gets a face through its edges. Check **Smooth with
  the faces round it** for a face that meets them without a crease, such as a dome on a bowl.
  If the fills close the surface all round, it becomes a solid.
- **Stitch** sews surfaces to a surface where their edges meet, closing gaps up to the size
  typed. Where they close all round, the result is a solid; otherwise it stays a surface. The
  surfaces sewn on are used up.
- **Thicken** makes a surface into a solid of the thickness typed, out along its faces'
  normals, or the other way for a negative thickness; the corners are joined.
- **Offset Surface** makes a new surface at the distance typed from the one you click, leaving
  that one as it is.
- **Trim Surface** cuts the surface you click where a plane, the curves of a sketch (pulled straight
  through it), or another surface crosses it, chosen under **Split with** as for **Split
  Body**, and keeps one side: the side the plane's normal, or the cutting surface, faces.
  **Keep Other Side** keeps the other. Trimming a solid is not possible; split or cut it.
- **Extend** carries a surface on past the edges of its border you click, by the distance typed:
  square to each edge, and the way the surface goes there. A flat face goes on flat and stays
  one face; a tube goes on straight; a curved face goes on along its slope at the edge. Where
  two edges meet at a corner, the corner is left open.

A surface has an area but no volume. Like other bodies, surfaces follow the sketches they are
made from.

## Sheet metal

Model a bent sheet as any solid of even thickness, with round bends between its flat faces:
start from a plate, pulled from a sketch, and bend its edges up with **Edge Flange**; or pull
the profile of a bracket, with an arc at each bend (inside and outside, the thickness apart).
For a sheet bent along a profile in one go, draw the profile as an open line with an arc at
each bend (the sketch's **Fillet** rounds a corner), make it a surface with **Surface Pull**,
and **Thicken** it to the sheet's thickness.

**Create > Sheet Metal > Edge Flange** bends a sheet up along the straight edges you click,
where its face meets the edge face across its thickness: round a **Bend radius** inside the
bend (0 bends it sharp), by the **Angle** (90° stands the flange square to the sheet; 180° folds
it right back over the sheet, a hem, which needs a bend radius), and on for the **Length** past
the bend, all along each edge. It bends toward the side of the face the
edge is on; **Bend the Other Way** bends it toward the other. Flange both ends of a plate for a
channel, or the end of a flange for another bend. Flanges on two edges that meet at a corner
leave the corner open between them, as a tray folded from a sheet with its corners notched.

**Create > Sheet Metal > Flat Pattern** lays a bent sheet out flat, the way it is cut from a
sheet before it is bent. Click the flat face that stays where it is: each bend
opens out from there, and the faces past it follow, until the whole sheet lies in that face's
plane. The panel says how thick the sheet is and how many bends it found.

A bend opens out to the length of its neutral layer, which neither stretches nor shrinks as it
bends: its angle times the inside radius plus the **K factor** times the thickness. The K factor
is 0.44 to start with; the less it is, the shorter the flat pattern. A face that goes on
smoothly from the sheet and is neither flat nor round, such as a cone, stops it with a message.

The flat pattern is a body of its own, named **Flat Pattern**, lying where the face stays, so
it overlaps the bent sheet there: hide one to see the other, or move it. It follows the sheet
when the sheet changes. Holes in the sheet, in its flat faces or its bends, come out laid flat
with it. To have it cut, hide the bent sheet, put the flat pattern on a drawing in a view from
above, and **Export DXF**. **Bend lines** divides the face that stays across the middle of each
bend, to show where to bend it; leave it off for a drawing that a cutter follows, or it cuts
along them too.

## Holes

Draw where the holes go in a sketch on the face to drill into: points, or circles. Then press **H**,
or click **Hole**. Every point of the sketch shows as a large dot over the part, those that will
be drilled filled in, and any point counts: points you drew, the ends of lines, the centers of
circles. Click as many as you want; a click on a filled one takes it out again. To begin with it
takes the points you drew, or if there are none the centers of the circles. Choose **Simple**, **Counterbore**, or **Countersink**, the diameter, and a depth (with
the point a drill leaves) or **Through all**. **Flip Direction** drills the other way, for a
sketch that is not on the face itself.

## Changing a solid

Under **Modify**: **Fillet** (F) rounds edges, **Chamfer** bevels them, **Shell** hollows a body
out, open at the faces you click. Click the edges or faces in the 3D view, before or after
starting the command; Shift-click picks more.

**Draft** tilts the faces you click by an angle, about a plane chosen in the panel (an origin
plane or a construction plane): the body keeps its size where the faces cross the plane, and
narrows along the plane's normal, as a part that comes out of a mold must. A negative angle
tilts them the other way.

**Split Body** cuts the body you click into pieces. Under **Split with**, choose **Plane** to cut
along an origin plane or a construction plane; **Sketch** to cut along the curves of a sketch,
pulled straight through the body (they have to reach right across it, and the sketch is put away
afterwards); or **Surface or body** to cut with a surface, or the faces of another body: click
the body to cut, then the one to cut it with. The surface or body stays as it is. Each piece
becomes a body of its own, and the features after it work on them as on any body.

**Split Face** (beside it) divides the faces you click where a plane, the curves of a sketch, or
a surface crosses them, chosen under **Split with** as for **Split Body**, and leaves the body
whole. Each face is divided into pieces that can be picked on their own: split the sides of a
part along its parting line with a plane, then **Draft** the faces above it one way and those
below it the other.

**Replace Face** (under **Modify**) takes away the faces you click and carries the body on to a
plane, the curves of a sketch pulled straight through, or a surface, chosen under **Up to** as
for **Split Body**; if the target is inside the body, the body is cut back to it instead. Raise a
flat top to a construction plane, or to a curved surface to give it that shape. The faces beside
them stretch or shorten to meet it and keep their names; the target has to reach right across
where the faces would go.

**Combine** joins other bodies to a body, cuts them out of it, or keeps only what they share:
choose the body in the panel and click the others in the 3D view. They are used up, unless you
check **Keep the bodies used**.

**Move/Copy Body** scales the body you click about its middle, moves it along X, Y, and Z, and
then turns it about an axis, or with **Make a moved copy** leaves it where it is and makes a
moved copy as a body of its own.

**Chamfer** takes a second distance, **Other side**, for a bevel that is not even: the first
distance is along one face at each edge and the second along the other. 0 makes both the same.

**Edit > Repeat**, also at the top of the menu a right-click opens in the 3D view, starts the
last tool or feature again.

## Changing faces directly

These work on any body, whatever made it, and are the way to change a body imported from a
STEP or IGES file, which has no sketches or features behind it. Each is a step in the timeline
like any other: edit it, suppress it, or move it.

- **Offset Face** (Q) moves the faces you click along their normals by a distance, and the faces
  around them follow. A positive distance adds material (a plate gets thicker); a negative one
  takes it away. On the wall of a hole, a negative distance makes the hole wider.
- **Move Face** moves the faces you click in a direction (along X, Y, or Z, along a construction
  axis, or square to the first face). Click the wall of a hole, or the top and side of a boss, to
  move it across the face it is in. A flat face only moves along its own normal: moving it within
  its plane changes nothing.
- **Delete Face** takes the faces you click out, and the faces around them grow to close the gap:
  a fillet, a hole, or a boss goes as if it had never been made. Where the faces around cannot
  close the gap (the top of a box), it says so.
- **Repair Body** sews loose faces together, turns faces to face outward, and fixes edges and
  tolerances, where that can be done.

## Importing and exporting

**File > Import** (Ctrl + I) adds the solids of a STEP (.step, .stp) or IGES (.igs, .iges) file to
the document as bodies, named as the parts are in the file, in millimeters whatever unit the file
uses. Faces in the file that are not part of a solid are sewn together, and those that close up
become solids; the rest are kept as surfaces, and LCAD says so. Importing is one step to undo.
An imported body has no timeline of its own: change it with the commands above.

**File > Export** (Ctrl + Shift + E) writes the bodies shown, or those selected, to:

- **STEP**: the exact solids, each a part with its name, for other CAD programs. Not the timeline:
  they get the shapes, not how they were made.
- **IGES**: the exact solids and surfaces, in millimeters, for older CAD and CAM programs that do
  not read STEP.
- **STL**, **3MF**, or **OBJ**: triangles, for 3D printing and other tools. Choose how closely the
  triangles follow curved surfaces (Coarse, Medium, Fine, or your own deviation and angle). STL
  can be written as text; 3MF keeps each body's name and the unit. A mesh is an approximation of
  the solid; the LCAD document itself stays as it is.

LCAD remembers the folder and the settings you used last.

## Checking geometry

**View > Check Geometry** looks at the bodies selected, or at all of them, and lists what is wrong
with each: edges that border only one face (it is not closed), faces that face inward, faces that
cross each other, broken outlines, edges too short to work with. Click a problem to see where it
is in the 3D view. **Repair Body** in that list adds a Repair of the body to the timeline.

## Components and assemblies

A **component** is a part, or a group of parts, with bodies, sketches, and features of its own.
The document itself is the top of the assembly; components go inside it, and inside each other.

- **Assemble > New Component** makes an empty one and starts working on it: new sketches and
  bodies go into it, and its name is in bold in the browser. Double-click another component in
  the browser to work on that one, or the document's own entry at the top to work on the whole
  again. A sketch drawn on a face belongs to that face's component, whichever one is being
  worked on.
- **Assemble > Component from Bodies** makes a component of the bodies selected, together with
  the features that made them and the sketches those use. If a sketch is also used by a body
  that is not selected, LCAD says so: select that body too.
- A component can appear more than once. **Duplicate** (right-click it in the browser) adds
  another appearance of the same component: change one and every one changes. **Make
  Independent Copy** makes a new component that starts the same and is changed on its own.
- **Move Component** moves or turns a component by typed amounts. **Ground** holds one where it
  is, so that joints move the other side instead. **Suppress Component** leaves one out of the
  assembly without deleting it.
- Hide, show, isolate, rename (F2), and delete components as you do bodies. Drag a component
  onto another in the browser to move it inside that one, or onto the document's entry to move
  it back to the top.

### Joints

A joint holds two parts together where you say, and lets one move against the other in the
ways its kind allows.

1. **Assemble > Joint** (J).
2. Click a face or an edge of the part that is to move, then a face or an edge of the part it
   goes onto. A flat face joins at its middle, a round face or a circular edge at its axis, a
   straight edge along its length (**At** says where along it). The part moves there in the
   preview, face to face.
3. **Type** is what LCAD suggests from what you clicked; choose another to change it:
   **Rigid** (does not move), **Revolute** (turns), **Slider** (slides), **Cylindrical** (turns
   and slides), **Pin-Slot** (turns, and slides across), **Planar** (slides in a plane and turns
   in it), **Ball** (turns any way).
4. **Offset** stands it off along the joint's axis, **Angle** turns it, **Flip** turns it over.
   Below them, how far the joint has moved now, and with **Limits**, how far it may move.
   **Animate** shows it moving through its range.
5. Click **OK**. The joint is listed under **Joints** in the browser; double-click it to change
   it, untick it to suppress it, right-click it to animate it.

Joints start from the part that is grounded (or from the document's own bodies) and place the
others one after another. A joint that cannot hold together with the others, because both
parts are already placed, says so in the browser and in its properties, and leaves its part
where it was.

### Rigid groups, motion links, and contact sets

**Assemble > Rigid Group** holds the components selected in the browser (two or more, directly
inside the same component) where they are against each other, as if they were one part. A joint
on any of them moves them all. It is listed under **Joints** with the joints; untick it to let
them go, or delete it.

**Assemble > Motion Link** makes one joint move with another, as gears or a rack and pinion do.
Select the two joints in the browser, then say which drives, by which of its motions, and the
**Ratio**: how far the other moves for each degree or millimeter of the driver. Below 0, it
moves the other way, as meshing gears turn against each other: a wheel twice the size of its
gear turns at -0.5. The driven joint moves on from where it already stands. Animating the
driver moves the driven joint with it. Double-click the link to change it. Deleting it, or
either joint, leaves the driven joint where the link last put it. A joint is driven by one link
at most, and links cannot go round in a circle.

**Assemble > Contact Set** keeps the components selected in the browser (two or more, directly
inside the same component) from passing through one another. A joint moving one of them stops
where it meets another: when you change the joint's values in its properties (the status bar
says where it stopped, and OK keeps it there), and when you animate it, which holds it there
until it moves back. Parts of a set that already overlap do not stop each other. It is listed
under **Joints**; untick it to let parts pass through again.

### Exploded view

**View > Exploded View** draws the parts of the assembly apart, to show how it goes together. A
bar at the top left of the 3D view chooses which way they move: **Outward** from the middle of the
assembly, or only **Along X**, **Y**, or **Z** (for a stack, along its height), and a slider how
far: each part moves out by that share of its own middle's distance from the assembly's middle,
from not at all to three times as far. A part moves with everything inside it; bodies that are
not in a component stay where they are. Only what is shown changes, and it follows the model as
you change it. **×** puts the parts together again, as do starting a joint and moving a part by
hand.

### Linked parts

**Assemble > Insert Part** puts another LCAD document into this one as a **linked part**: it is
changed in its own file, and this document follows. Inserting the same file again adds another
appearance of it.

- **File > Linked Files** lists every file the document links to, and the files those link to,
  with whether each is found and whether it changed since it was last read. **Update All** (or
  **File > Update Linked Parts**) takes the changes. When a document is opened, LCAD says if a
  linked part changed or cannot be found.
- A copy of every linked part is kept in the document, so it still opens and shows the part when
  the file is missing. **Find Linked File** (right-click the part) says where the file is now.
- **Open Linked File** opens the part's own document to change it.
- **File > Package Project** gathers the document and every file it links to into one folder,
  with the links pointing at each other there: the folder can be moved to another computer, or
  shared, as it is.

Links are kept relative to the document's folder, so a project moved together keeps working.

### Weight, materials, and overlaps

- Choose what a body is made of under **Material** in its properties: plastics for printing,
  metals, and woods, with their densities. Its mass is shown below. **View > Materials** lists
  them, and adds materials of the document's own with a density you give.
- **View > Physical Properties** shows the mass, volume, center of mass, and moments of inertia of
  the bodies selected, or of everything shown. Bodies without a material are left out of the
  mass and counted.
- **View > Check Interference** finds where parts that are shown overlap, lists each pair with
  the volume they share, and shows that volume in red in the 3D view. Parts that only touch do
  not count.

## Parameters

**Modify > Parameters…** opens a table of named values. **Add** a row, name it (`width`), and type
what it is (`60 mm`), or work it out from others (`width / 10`). Then type the name, or an
expression with it, in place of a number in any value box of a feature (`thick`, `width / 2 + 3`)
or in a sketch dimension. A dimension worked out from parameters is marked **ƒ**. Change a
parameter and everything that uses it follows; rename it and the new name goes everywhere the old
one was. Expressions take units (mm, cm, m, in, ft for lengths; deg, rad for angles), + - * /
and ^, parentheses, and sqrt, abs, sin, cos, tan, asin, acos, atan, min, max, round, floor, ceil,
and pi.

### Configurations

One design can have several variants, such as a short, a long, and a long one without holes.
**Modify > Configurations…** opens a table with a row for each. Under **Configure**, check the
parameters and features the variants differ in: each becomes a column, and the first check makes
the first configuration, set to what the model has. **Add** a row for each variant, name it, and
type the expression each parameter takes in it; a feature's box is checked where the feature is
applied and cleared where it is suppressed.

The row marked **●** is the configuration the model is in. Double-click another row's mark, click
**Activate**, or choose it in the box at the right of the status bar, which shows while there are
configurations, to switch: the parameters take its values and the features are suppressed or
restored, as one step that undo takes back. While a configuration is active, changing one of its
parameters or suppressing one of its features in the model changes the configuration too.
Configurations are saved with the document, with the one the model is in.

**Loft** makes a solid through closed areas of two or more sketches, usually each on an offset
plane of its own: click an area of the first sketch in the 3D view, then one of the next, and so
on. The loft goes through them in the order they are clicked; click a picked one again to let
it go, or another area of the same sketch to take its place. A square to a circle, or a large
outline to a small one, both work. Each area has to be an outline without holes in it.

A loft can also end on a flat face of a body: after the sketch areas, click the face, such as the
top of a box, and the loft runs from the sketch to the face's outline and joins that body. A
loft starts from a sketch, so click a sketch area first.

**Sweep** moves closed areas of a sketch along a path: the curves of another sketch, which have
to join end to end, open or closed. Click the areas in the 3D view and choose the path's sketch
under **Path** (a sketch with no closed outline is offered first). The areas stay where they
are, so draw the path starting on them, for instance on a plane through the profile's center.

Like a pull, a loft or a sweep makes a body of its own or joins, cuts, or intersects one, follows
its sketches when they change, and puts them away when it is made.

**Pipe** makes a round tube along the curves of a sketch chosen under **Path**: type its outside
**Diameter** and its **Wall**, or 0 for a solid rod. It starts where the path starts, square to
it.

**Coil** winds a round wire about an axis (an origin axis or a construction axis), from where the
axis starts: its **Diameter**, the **Pitch** it rises each turn, how many **Turns**, and the
**Wire** thickness, less than the pitch.

**Text** writes letters on the plane of a sketch, from the fonts installed on the computer:
type the text, choose the sketch it goes on, the font, the **Height** of the letters, the
**Depth**, and where it starts (**Across** and **Up**, in the sketch, at the left of the line the
letters stand on). As a new body, joined to a body to raise it, or with **Cut** and a negative
depth to engrave it into a face.

**Rib** (under **Create**) fills a thin wall from an open line of a sketch to a body, and joins
it to the body: a gusset across the inside corner of a bracket, say. Draw the line on a plane
through the body, usually through its middle, beside where the rib goes, with its ends near or
touching the body. Choose the body and the sketch, and the **Thickness**, half on each side of the
sketch's plane. The rib fills from the line toward the body, on whichever side reaches it;
**Flip Direction** takes the other side, which is the larger one when both do.

**Web** (under **Create**) makes thin walls along open lines of a sketch: the walls across the
inside of a tray or a box, say. Draw the lines on the plane of its rim, over the hollow; they
need not reach its sides, since each line goes on straight from its ends until its wall meets
the body. Choose the body and the sketch, the **Thickness** of each wall, half on each side of
its line, and the **Depth** it reaches from the sketch's plane, into the body, away from where
the sketch is seen from; **Flip Direction** reaches the other way. Lines that cross make walls
that cross. What a wall would reach past the body is left out, and a wall that meets no body is
an error.

**Thread** cuts a 60° screw thread along the round face you click: the outside of a rod, or
the inside of a hole. Choose a metric **Size**, M2 to M30, coarse or fine, for its pitch, or type
the **Pitch**. The hole or rod should already be the size the thread is for. The thread runs in
whole turns, so it can stop up to a turn short of the far end of the face.

## Construction planes

**Construction Plane** (under **Create**, and the plane button in the toolbar) adds a plane to
sketch on. Choose its **Type** in the panel:

- **Offset:** pick an origin plane or another construction plane in the panel, or click a flat
  face in the 3D view, and type how far from it, or drag the arrow in the 3D view, or type into
  the box beside it.
- **At Angle:** a plane through an axis, turned from a plane by the angle typed. Pick the axis
  in the panel (an origin axis or a construction axis) or click a straight edge in the 3D view.
- **Midplane:** halfway between two planes: click two flat faces, or pick planes in the panel.
  If the two are not parallel, it halves the angle between them, through the line where they
  meet.
- **Tangent:** touching a round face along a line: click the side of a cylinder, or a sphere.
  It touches at the middle of the face, and the angle turns it about the face's axis from there.
- **Three Points:** through three corners of a body, or construction points: click them in the
  3D view. A fourth click takes the place of the first.
- **Along Path:** square to the curves of a sketch, which have to join end to end, part of the
  way along them: **Along** is 0 at the path's start and 1 at its end, and **Flip Direction**
  measures from the other end. Its x direction lies in the path's sketch, so a sketch on it
  stands upright. Draw the outline of a sweep on it at 0, and the sweep follows the path.

Planes are listed under **Construction** in the browser (uncheck to hide, double-click to
change), and drawn in amber. To sketch on one, select it in the browser and click **New
Sketch**, or click **New Sketch** and then the plane in the 3D view.

A sketch drawn on a construction plane, or started on a flat face of a body, follows it: move
the plane or change the body, and the sketch and what was made from it move too.

**Axis** (under **Create**, and the plane button in the toolbar) adds a construction axis: pick
an origin axis in the panel, or click a straight edge, a round edge or face (the axis of a hole
or a rod), or a flat face (square to it, through its middle), in the 3D view. With **Type**
set to **Where Two Planes Meet**, choose two planes, or click two flat faces, and the axis lies
along the line where they meet; set to **Through Two Points**, click two corners of a body, or
construction points, and it runs from the first through the second. Axes are
listed under **Construction** too and drawn as dashed amber lines. A revolve can turn about one,
and a pattern go along or around one; when the edge or face it runs along moves, the axis and
what uses it follow.

**Construction Point** (in the same places) adds a point for planes and axes to go through,
where a body has no corner. Its **Type**:

- **At a Corner:** click a corner of a body.
- **At the Center:** click a round edge (the center of a circle, an arc, or an ellipse), a round
  face (on the axis of a hole or a rod, halfway along it; the center of a ball), or a flat face
  (its middle).
- **Where an Edge Crosses a Plane:** click an edge and choose a plane. A straight edge counts as
  its whole line, so it can meet the plane beyond its ends.
- **Where Three Planes Meet:** choose three planes. This is what it starts as when nothing is
  selected: the origin.

Points are listed under **Construction** and drawn as amber dots. While a plane through three
points or an axis through two is being placed, they show as dots to click, like corners. In a
sketch, **Project** brings one in as a fixed point. When what a point is placed by moves, the
point and what goes through it follow.

## The timeline

The strip under the 3D view lists the sketches and features in the order they are applied.

- **Click** an entry to select what it made. **Double-click** it, or press Enter, to edit it:
  the model goes back to how it was just before that feature, so that what it works on can be
  picked again, and comes forward again when you click OK or Cancel.
- **Right-click** for **Edit**, **Rename**, **Suppress** (leave it out, and keep it),
  **Roll Back to Here**, **Roll Forward to the End**, and **Delete**.
- **Drag an entry** to move it. LCAD refuses, and says why in the status bar, if that would put
  a feature before something it depends on.
- **Drag the marker** (the dark line with the handle) to the left to see, or work on, an
  earlier state of the model. New features go where the marker is.
- An entry with a **red outline and dot** fails: hover over it, or select it, to read why. The
  rest of the model is built without it.
- **Compact**, on the right, makes the entries smaller.

### Groups

A long timeline can be tidied into groups, each drawn as a folder in front of its entries.

- **Click** one entry and **Shift-click** another, then choose **Group** on the right-click menu
  (or **Modify > Timeline > Group**): they, and everything between them, go into a new group,
  folded away to its folder. Only entries that are in no group yet can be grouped.
- **Click the folder** to show its entries, on a tinted band, or to fold them away again.
- **Drag the folder** to move the group, its entries with it.
- **Drag an entry** between two entries of an open group, or just after its folder, to put it in
  that group; drag it in front of the folder, or anywhere outside, to take it out. Something new
  made where the marker is inside a group is part of it.
- **Right-click the folder** for **Rename Group** and **Ungroup**, which leaves the entries where
  they are. Both are on the menu of an entry in a group too.

Groups are saved with the document; whether one is folded is not.

When you change a sketch, the features made from it follow when you finish the sketch.

## Measuring

Press **M**, or click the measure button under **View**. Click one thing in the 3D view to see
its length, area, radius, or position; click a second to see the distance between them (also
along X, Y, and Z) and, for flat faces and straight edges, the angle between them. A third click
starts again. Esc closes it.


### Section view

**View > Section View** cuts the 3D view along a plane, to see inside the model; the faces it
cuts through are filled in color. A bar at the top left of the view chooses the plane (an origin
plane or a construction plane) and how far along its normal the cut is; it starts through the
middle of the model. **Flip** shows the other side, and **×** shows the model whole again. It
only changes what is shown: the model is not cut, and you can go on working while it is on.

### Analysis

**View > Analysis** paints the bodies in the 3D view by one of three things, chosen in a bar at
the top left of the view; a line under it says what the colors mean. It only changes what is
shown, follows the model as you change it, and **×** shows the bodies as they are again.

- **Draft**: whether each face would come out of a mold that opens the way chosen (up, down,
  or along X or Y). Green leans toward that way by at least the angle typed, and comes out
  freely; yellow has less draft than that, like a straight wall; red leans away, and would catch.
- **Curvature**: how sharply the faces bend. Flat faces are blue, and the color runs through
  green and yellow to red, for a bend as tight as the radius typed or tighter.
- **Thickness**: how thick the solid is straight in from each face. Red is as thin as the wall
  typed or thinner, and the color runs to blue at four times that; a surface, which has no
  inside, is grey.

## Sketching

A sketch is flat geometry on a plane: lines, circles, and arcs, held in shape by constraints
and dimensions.

### Starting and finishing

1. Click **New Sketch** in the toolbar (or press S and type "sketch").
2. The three planes through the origin appear in the 3D view: blue for XY, green for XZ, red
   for YZ. Click one. The plane under the pointer lights up, and the status bar names it. Or
   click a flat face of a body. If a flat face was already selected, the sketch goes straight
   onto it. A plane that is seen edge-on is hard to click; turn the view, or use its button in
   the panel on the right.
3. The view turns to face the plane and the toolbar shows the sketch tools.
4. Draw. When done, click **Finish Sketch** at the right of the toolbar, or press Ctrl + Enter.

The view goes back to where it was. To open a sketch again, double-click it in the browser or
in the 3D view.

### Drawing

| Tool | Key | How |
|---|---|---|
| Line | L | Click where it starts, then each next point. Esc ends the line; clicking the first point again closes the outline. |
| Rectangle | R | Click one corner, then the opposite one. |
| Circle | C | Click the center, then a point on the circle. |
| Arc | A | Click the center, then where it starts, then move round the center and click where it ends. |
| Center Rectangle | | Click the center, then a corner. A construction diagonal holds it centered on the point. In the list beside Rectangle. |
| 3-Point Rectangle | | Click two corners along one side, at any angle, then how far across. The sides are held square to each other. In the list beside Rectangle. |
| 3-Point Circle | | Click three points on the circle. In the list beside Circle. |
| 3-Point Arc | | Click where it starts, where it ends, then a point it passes through. In the list beside Arc. |
| Tangent Arc | | Click the end of a line or an arc, then where the arc ends. It goes on from the curve, joined and tangent to it. In the list beside Arc. |
| Point | | Click where it goes. |
| Polygon | | Click the center, then a corner. The number of sides is set in the panel on the right. With **Polygon fits** set to **Around a circle**, the second click is the middle of a side instead, and a construction circle inside it gives the size across the flats, to dimension a nut, say. |
| Slot | | Click the two centers, then move away from the line between them and click to set the width. |
| Ellipse | | Click the center, then the end of the major axis, then how far out it reaches across (its minor radius). The dimension tool gives it its minor radius; its major radius is the distance from the center to the end of the major axis. |
| Spline | | Click the points it goes through first and last, and the ones it is drawn toward in between. Enter, a double-click, or Esc ends it. Drag its points to reshape it. |
| Text | | Type the text, and choose its font, its height (the size of the font: capitals are about seven tenths of it), and where it starts, on the line it stands on (where the point selected is, if one is). The outlines of its letters go into the sketch as lines and splines, joined end to end, and are selected, to move, scale, or turn into place. Pull them like any outline: a letter with a hole, such as an O, is two areas, the ring and the space inside it. For text that is a feature, which can be changed later, use **Create > Text**. |

While drawing, the pointer catches on what is already there: ends, middles of lines and arcs, and
curves. What it catches on, the new geometry stays attached to. A line that is nearly level or
upright becomes exactly so. **Pick up constraints while drawing**, in the panel, switches all of
that off. A slot keeps to angles 15° apart. Hold **Shift** for any angle, for a slot or a line.

**Typing a size.** While a line, a rectangle, or a circle is being drawn, type a number and
press Enter: the length of the line (in the direction the pointer gives), the width and height
of the rectangle (`40 25`), or the diameter of the circle. The size becomes a dimension.

**Construction geometry** guides a sketch without being part of its outline, and is drawn
dashed. Press X with curves selected to turn them into construction geometry or back. With
nothing selected, X switches what the drawing tools make.


While drawing, LCAD lines things up and holds them so, with a mark by the pointer to say how:

- A click on a point, the origin among them, joins it there (a square mark); on the middle of a
  line or an arc, holds it there (a triangle); on a curve, holds it on the curve (a cross), and
  at the right, top, left, or bottom of a circle or an arc, exactly there; where two curves
  cross, holds it on both (a circled cross).
- A line drawn nearly level or upright is made horizontal or vertical. One drawn nearly parallel
  or square to another line is made parallel (∥) or perpendicular (⊥) to it, and that line is
  lit; one that goes on from the end of an arc nearly the way it goes is made tangent (◠).
- A line drawn nearly as long as another, or a circle nearly the size of another circle or arc,
  is made the same and held equal (=) to it.
- Hold Shift to draw at any angle, or turn all of this off with **Sketch > Pick Up Constraints
  While Drawing**.
- **Sketch > Snap to Grid** puts clicks that land on nothing on round numbers: steps of 0.1,
  0.5, 1, 5, 10 mm and so on, whichever is the smallest that suits the zoom.

**View > Save View** keeps where the camera is under a name, with the document; choose the name
in **View > Saved Views** to go back to it. **View > Delete Saved View** forgets one.
Saving and deleting can be undone.
### Selecting and moving

Press Esc until no tool is active. Then:

- Click a curve or a point to select it. Shift + click or Ctrl + click adds or removes. Drag
  across empty space to select what lies wholly inside the rectangle.
- Drag a point or a curve to move it, as far as its constraints allow. Drag a circle by its rim
  to change its size.
- Let a dragged point go on another point, the origin among them, and it joins it with
  Coincident. On the middle of a line or an arc it goes there with Midpoint, and on a curve it
  stays on it. A mark under the pointer says which, and one undo takes back both.
- Drag a dimension's value to put it elsewhere: a length's line follows it to either side, and a
  radius points to it. It stays there as the sketch changes, and is saved with it.
- Delete removes what is selected.

### Constraints

A constraint is a rule the geometry keeps: these lines are parallel, this point is on that
circle. Select what it is about, then click the constraint in the toolbar. Or click the
constraint first and then what it is about.

| Constraint | Takes |
|---|---|
| Coincident | Two points; or a point and the line or circle it should lie on |
| Horizontal, Vertical | A line (or several); or two points |
| Parallel, Perpendicular, Collinear | Two lines |
| Tangent | A line and a circle or arc; or two circles or arcs; or a spline and a line, an arc, or a spline that meet at their ends |
| Smooth | A spline and a line, an arc, or a spline that meet at their ends: tangent there, and bending alike (curvature continuity, G2), so the join shows no change in how the curve bends. Ends not yet joined are joined, the nearest two |
| Equal | Two lines (same length); or two circles or arcs (same radius) |
| Concentric | Two circles or arcs |
| Midpoint | A line or an arc, clicked or selected, gets a new point at its middle. A point and then a line or an arc puts the point there |
| Symmetric | Two points and the line between them |
| Lock | Points, or curves, which stay where they are |

Each constraint shows as a small symbol by its geometry, on the outside of a shape. Drag a symbol
to move it: along its line or curve, where it comes to rest in the middle when it gets near, or
across to the other side. Click a symbol to select the constraint, and press Delete to remove
it. The symbols of joined ends appear when the pointer is on the point.

The panel on the right lists every constraint on what is selected, or with nothing selected on
what the pointer is on, and says what each is on: `Coincident · Line 1 end, Line 2 start`,
`Length 40 mm · Line 3`. The lines are numbered in the order they were drawn.

- Point at a row and what it is about flashes in the sketch, with its name on it. Click the row
  to keep it showing.
- Point at something in the sketch and the rows about it light up.
- Click a point where lines meet to list everything that holds it. The button on a row
  disconnects that one, and the point stays selected for the next.

If a constraint or a dimension will not go in, what stops it flashes red.

LCAD does not add a constraint that the others already imply, or one that contradicts them. It
says which, in the status bar.

### Dimensions

Press D. The panel on the right says what to click. Click a line and type its length: the
dimension is placed where the pointer is, and Enter sets it. To put it somewhere else first,
move the pointer there, where the dimension follows it, and click. A circle or an arc needs one
click; two points or lines need a click on each.

Or select first, then press D: a line gets its length, a circle its diameter, and the value
opens for typing. With a line selected, the panel says "Press D to give it a length".

A size the other dimensions and constraints already fix, such as the length of the second side
of a rectangle, goes in as a **reference dimension**, in brackets: it shows the size and follows
the sketch, and does not set it. What fixes it flashes red. Its value cannot be typed over;
delete it if it is not wanted.

| Click | Gives |
|---|---|
| A line | Its length |
| A circle | Its diameter |
| An arc | Its radius |
| Two points | The distance between them |
| A point and a line | The distance from the point to the line |
| Two lines | The angle between them, or the distance if they are parallel |

For a slanted line or two points, where the value is put decides what is measured: above or
below gives the horizontal distance, beside gives the vertical one, and anywhere else the
distance straight across.

To change a dimension, double-click its value and type another. If the sketch cannot take the
value, it stays as it was, and what was typed stays in the field to be corrected. A value is a
number, with `mm` after it if you like; angles are in degrees.

### Is it fully constrained?

Geometry that can still move is drawn in blue. Geometry that cannot is drawn in the color of
text: near black in the light theme, near white in the dark one. The panel and the status bar
say how many degrees of freedom are left, and "Fully constrained" when there are none. A closed
outline is tinted, which is how to tell an outline that is closed from one that only looks it.

The usual way to get there: fix the sketch to the origin (start drawing on it, or make a point
coincident with it), then add dimensions until nothing is blue.

### Changing curves

| Tool | Key | How |
|---|---|---|
| Cut | T | Click the part of a curve to remove. It goes up to where other curves cross it. |
| Extend | | Click a line or an arc near an end. It grows to the next curve it meets. |
| Break | | Click a line or an arc where to break it. The two pieces stay joined and in line, or on one circle. In the list beside Extend. |
| Circular Pattern | | Select curves first. Click the point to copy them around; type how many there are to be in all, and press Enter. The copies show before they are made. In the list beside Mirror. |
| Rectangular Pattern | | Select curves first. Click a point, then where that point goes in the next copy; type how many in all, and press Enter. In the list beside Mirror. |
| Move/Copy | | Select curves first. Click a point, then where that point goes; hold Ctrl on the second click to make a copy instead. In the list beside Mirror. |
| Rotate | | Select curves first. Click the point to turn about, type the angle, and press Enter. |
| Scale | | Select curves first. Click the point to scale about, type how many times as large, and press Enter. A dimension that holds the size stops it; a copy is not held. |
| Chamfer | | Click a corner where two lines meet. A line cuts it, the same distance back on each line, and that distance opens to be typed. |
| Fillet | | Click a corner where two lines meet. An arc rounds it, tangent to both lines, and its radius opens to be typed. Its center shows like any arc's, and its radius is a dimension: double-click it to change it. A construction point stays where the corner was, so dimensions to the corner still hold. |
| Offset | O | Click a curve, which takes the whole outline it belongs to. Then click where the copy should go. |
| Mirror | | Select what to mirror, choose Mirror, and click the line to mirror in. |
| Project | P | Click an edge or a corner of a body, or a construction point. It comes into the sketch as reference geometry, in its own color, and does not move. |
| Intersect | | In the list beside Project. Click a body that crosses the sketch's plane: the outline of where it does comes into the sketch as reference geometry, ready to draw on or pull. |

Not there yet: tangent arcs in a chain of lines; patterns in a sketch; moving a dimension's
value somewhere else; cutting, extending, or offsetting an ellipse or a spline, and
constraining a point onto one. A curve that crosses another is not split there unless it is part
of a closed outline: an open line across a shape does not divide it, so cut first. A projected
edge is a copy, and does not follow its body if the body changes.

**Outlines that overlap.** Where closed outlines cross, each area they make can be picked on its
own for a pull: either shape without the other, or just what they share. With nothing picked, a
pull takes the outlines whole, as one solid. Ellipses and splines do not take part in this.

## Drawings

Choose **Drawing** in the box at the top. The first time, LCAD starts a sheet with views of the
model: the front, the top, the right, and an isometric view, at a scale that fits. The panel on
the right has the sheet's size, the standard, and the title block. ISO puts the top view below the
front view (first-angle), and ANSI above it (third-angle). The views show everything that is shown
in the model.

- **A parts list:** check Parts list under the title block. A table above it lists each body, how
  many of it the assembly has, and its material.
- **A balloon:** choose Balloon, click the part, then where the balloon goes. It offers the next
  item number; type another and press Enter. The leader stays on the part when the view moves.
- **Move a view** by dragging it. Select it to change its scale, or to leave out hidden lines or
  center marks.
- **An exploded view:** select a view and choose under **Parts** how its parts are drawn: put
  together, or apart outward or along X, Y, or Z, and how far, as in the 3D view's exploded
  view. An isometric view apart, with balloons and a parts list, is an assembly instruction.
  Sections, details, and auxiliary views show their view's parts as it draws them.
- **Add a view** from the View button.
- **A section:** choose Section, Up or Section, Across, and click the view where the cut goes. The
  section goes beside it, and the cutting line onto it. "Look from the other side" in the panel
  turns it around.
- **A detail:** choose Detail and click the middle of what to show larger.
- **An auxiliary view:** to see a slanted face as it is, choose Auxiliary View, click the face's
  edge in a view, then click the side of the view the new one goes on. It looks square to the
  edge, turned on the sheet so that what lies along the edge stays in line between the two; an
  arrow with its letter beside the first view shows the way it looks, and "VIEW A" is written
  under it. First-angle drawings put it on the other side from where it looks, as they do the
  standard views. **Looks from** in the panel turns it: 90 degrees looks down from above, as the
  view from the top does.
- **A broken view:** to draw a long part shorter, choose Break View and click a view where what is
  left out starts, then where it ends: across the view, or up it. The two ends are drawn close
  together with break lines between them, and a dimension across the break still says the whole
  length. Break a view again to leave out more. **Join Up** in the panel draws it whole again.
  Details and isometric views are not broken.
- **A dimension:** press D, or choose Dimension, and click a line for its length, or a circle for
  its diameter; an arc gives its radius, and Shift gives the other. To measure between two points,
  click near each. Select a dimension to add a tolerance after its value, or to set how far it stands
  off.
- **A note:** choose Note, click, type, and press Enter.
- **Symbols:** the Symbol button (or Drawing > Add Symbol) has a feature control frame, a datum
  identifier, a surface finish, and a weld symbol. Click what the symbol is about in a view, then
  where it goes; it gets a leader to that point, which follows the view, and is set in the panel.
  - A **feature control frame** says how flat, round, square, or in place something has to be:
    choose what it controls (straightness, flatness, circularity, cylindricity, the profile of a
    line or of a surface, angularity, perpendicularity, parallelism, position, concentricity,
    symmetry, circular or total runout), the tolerance, whether its zone is round (Ø), whether
    it holds at the most or the least material, and the datums it is measured from, up to three,
    as letters: "A B C".
  - A **datum identifier** names an edge or a face by a letter, in a box on a filled triangle.
    Each one gets the next letter, without I, O, or Q.
  - A **surface finish** gives the roughness ("Ra 1.6") over the check mark, and whether the
    surface is machined (closed across), not machined (a circle in it), or made any way.
  - A **weld symbol** has an arrow to the joint, and on a line from it the weld (fillet, square,
    V, or bevel groove, plug, spot, or seam) with its size: under the line for the side the arrow
    points to, over it for the other side. All around puts a circle where the arrow meets the
    line, and a field weld a flag.

  Symbols are picked, moved, and deleted as notes are.
- Delete removes what is selected. A view goes with the sections, details, and auxiliary views
  taken from it.

Views are worked out from the model each time: change the model, and the sheet follows. A
dimension hangs on an edge by the name the edge keeps, so it follows too. If the model no longer
has that edge, the dimension is not shown, the panel says so, and it comes back if the edge does.

**Export PDF** writes the sheet at its true size, and **Export DXF** writes it for other CAD
programs and cutters, with each kind of line on a layer of its own.

Not there yet: auxiliary views, GD&T, hole callouts and balloons, a bill of materials, drawing
templates, dragging a dimension, more than one sheet in a drawing (use more drawings), and views of
some bodies only (hide the others).

## Manufacture

Choose **Manufacture** in the box at the top. The first time, LCAD starts a setup: the block the part
is cut from, the machine, and four tools to start from. The tool comes straight down along the
model's Z, so turn the model so that what is to be cut faces up.

1. Check the panel: **Stock** is how much is around, above, and below the part, **Zero at** is where
   zero is on the machine, and **Machine** is what it can do and which G-code it takes. Under
   **Tools**, change the four to match your cutters, or click **Add Tool** for another: its kind,
   diameter, how deep its **Flutes** cut, how far it sticks out of the holder, and its number. Every
   check goes by these, so measure them. A tool an operation uses cannot be deleted.
2. Add operations in the order they run. Each works with what is selected in the 3D view:
   - **Face** levels the top of the stock down to the top of the part.
   - **Pocket** clears down to the flat floor face selected, around any islands in it.
   - **Contour** cuts around the outline of the flat face selected, down to it: select the part's
     bottom face to cut it out.
   - **Drill** drills the round faces selected. A tool has to match the hole.
3. Select an operation in the list to set its tool, feeds, and depths. Use Selected Faces gives it
   other faces. The toolpaths in the 3D view change at once: cuts in blue, rapid moves dotted in red.
   What cannot be done is said at the top of the panel, and the path is left out.
   - **Ramp** is how steeply a pocket or contour goes down into the material, along its path and
     at the plunge feed. The default is 3 degrees; 0 goes straight down. A pocket with no long
     enough ring in the middle spirals down on a small circle. Either way the tool cuts with its
     end, so use an end mill that can: one that is center-cutting.
   - **Tabs** are for a contour that cuts right through, which otherwise leaves the part loose
     against a spinning cutter, and LCAD warns of that. Set how many, how wide, and how high. They
     go evenly around, on straight stretches where they fit. Cut them by hand afterward.
4. **Simulate** runs it all on the stock and shows what is left, with the time it takes. Drag the
   slider to any move. It looks for cuts into the part, rapid moves into the material, and tools
   buried past their flutes.
5. **Write G-code** writes the file. It runs every check again first, and reads back what it wrote as
   the machine would. It refuses if anything fails, and says why.

G-code is for Grbl or LinuxCNC. Grbl has no tool changer, so between tools the program stops for you
to change the tool and set Z zero. Zero in Z is the top of the stock. Level curves are written as
arcs, which makes the file shorter and the motion smoother. Turn off **Write curves as arcs** under
**Machine** for a controller that does not take them.

**Be careful with this.** LCAD's G-code has been checked against its own simulation and its own
reader of each dialect, and has not yet been run on a real machine. The checks know about the
tools, the stock, and the part. They do not know about your clamps, your vise, or feeds that suit your
material, which are yours to set: the defaults are a starting point, not advice. Run a new program
in the air first, with the spindle off and the tool well above the work, and keep a hand near the
stop button.

Not there yet: 3-axis surfacing, adaptive clearing, chamfering, holders checked by their real shape,
and tool libraries shared between documents.

## Moving around the 3D view

| To | Do this |
|---|---|
| Zoom | Roll the wheel. The view zooms about the pointer. |
| Pan | Hold the middle button: the pointer becomes a hand. |
| Orbit | Hold the right button and drag, or drag the navigation cube. Shift + middle button does it too. |
| Open the menu | Click the right button without moving. |
| Zoom by dragging | Hold Ctrl + Shift and drag with the middle button. |
| Fit everything in view | Double-click the middle button, or press F6. |
| Zoom to what is selected | Press Shift + F6. |
| Go to the home view | Press Home. |
| Look from the front, top, and so on | Use the navigation cube, or the View menu. |

**View > Mouse** changes this:

- **Middle Button Orbits** swaps pan and orbit: the middle button alone orbits, Shift + middle
  pans, and Ctrl + middle zooms.
- **Reverse Zoom Direction** makes rolling the wheel away from you zoom out instead of in.

**View > Perspective** switches between perspective and the default orthographic projection.
**View > Animate View Changes** can be turned off to make the cube turn the camera at once.

### The navigation cube

The cube in the top right corner is turned as the model is. All of it can be clicked, and what
the pointer is on lights up and is named underneath, without moving anything.

- A **face** gives the straight view from that side.
- An **edge** gives the view halfway between its two faces.
- A **corner** gives the isometric view from there.
- A **double-click** does that and frames the model.
- Clicking the view you are in goes back to **Home**.
- **Drag** it to turn the view freely.
- With the pointer near it, **arrows** appear around it, each turning the view 45° toward the side
  it points at.

Below it are **Home** and the switch between orthographic and perspective. The small X, Y, and Z
beside it show how the axes lie.

## How the model is drawn

**View > Display Style**, or the last button of the toolbar, offers shaded with edges (the
default), shaded, wireframe, hidden line, and transparent. **View > Grid** shows a reference
grid on the XY plane with lines 10 mm apart, and **View > Axis Marker** the X, Y, Z marker in
the corner. **View > Grid Spacing** sets how far apart the grid's lines are. Snap to Grid in a
sketch then takes its steps from that spacing: tenths, halves, ones, fives, and tens of it, as
suits the zoom.

## Selecting

| To | Do this |
|---|---|
| Select what is under the pointer | Click it. It is outlined as the pointer passes over it. |
| Add to, or take from, the selection | Shift + click, or Ctrl + click. |
| Select everything inside a rectangle | Drag with the left button. |
| Clear the selection | Click empty space. |
| Select a whole body | Click it in the browser, or set **Select** to Bodies and click it. |
| Select a sketch | Click one of its curves, or click it in the browser. |
| Select something that lies behind something else | Right-click there and choose from **Select Other**. |

**Select** in the toolbar sets what a click picks: faces, edges, and vertices together (the
default), or only bodies, faces, edges, or vertices.

Right-clicking in the 3D view or on a body in the browser opens a menu of what can be done with
it: hide, isolate (hide everything else), zoom to it, delete, rename.

## Several documents

Each open document has a tab in the top bar, with a `*` after its name while it has unsaved
changes. Ctrl + N opens a new one, Ctrl + W closes the current one. Every document keeps its own
camera, undo history, and origin guides. **File > Open Recent** lists the last ten documents.

A document is one `.lcad` file. LCAD asks before closing a document with unsaved changes.
Saving replaces the file in one step, so a crash or power cut during a save leaves you with
either the old version or the new one, never half of each.

Every minute LCAD keeps a copy of each document with unsaved changes, apart from your files, in
the `recovery` folder of LCAD's state folder (see [If something goes wrong](#if-something-goes-wrong)
for where that is). If LCAD did not close properly (a crash, a power cut), it
offers to restore that work the next time it starts: each document opens in a tab with its
changes not yet saved, and saving it writes to its own file as usual. The copies go away when
the work is saved, or closed without its changes.

To open a document from a terminal or a file manager, give its name to LCAD: `lcad part.lcad`.
On Windows and macOS, double-clicking a `.lcad` document opens it in LCAD; on Windows, when the
installer was left to make LCAD what opens them.

## The window itself

- **Window > Theme** chooses a light or a dark interface, or follows the desktop.
- Panels can be dragged to another side, resized, or hidden from the **Window** menu. LCAD
  remembers the arrangement. **Window > Reset Layout** puts everything back.
- **Window > Focus on 3D View** (F11) hides the panels and the toolbar; the same command brings
  them back.
- **Window > Keyboard Shortcuts** lists every command with its shortcut and lets you change it.

## Keyboard

These are the shortcuts LCAD starts with. On macOS, Ctrl in them is the Command key (⌘).

| Key | Action |
|---|---|
| S, or Ctrl + K | Search commands |
| Ctrl + N, Ctrl + O, Ctrl + W | New document, open a document, close the document |
| Ctrl + S, Ctrl + Shift + S | Save, save under another name |
| Ctrl + Z | Undo |
| Ctrl + Shift + Z, or Ctrl + Y | Redo |
| Delete | Delete what is selected |
| F2 | Rename the selected body, sketch, component, or joint |
| Esc | Leave the command in progress; in a sketch, step back from the tool in use |
| Ctrl + Enter | Finish the sketch |
| L, R, C, A | In a sketch: line, rectangle, circle, arc |
| D, T, O, P, X | In a sketch: dimension, trim, offset, project, construction. D also dimensions on a drawing's sheet |
| E | Pull (also from inside a sketch, which it finishes) |
| F | Fillet |
| H | Hole |
| Q | Offset Face |
| J | Joint |
| M | Measure |
| Ctrl + I, Ctrl + Shift + E | Import a STEP or IGES file, export bodies |
| F6, Shift + F6, Home | Fit the view, zoom to the selection, go to the home view |
| F11 | Give the window to the 3D view, and back |
| Ctrl + Q | Quit |

Not there yet: inches as a display unit, importing meshes (STL, OBJ, 3MF) or exporting IGES,
pulling up to a curved face, dragging a component or a joint in the 3D view (they are moved by
typed values), joints that close a loop (each part is placed by one joint at a time), exploded
views, and a bill of materials. Construction axes are not picked by clicking them in the
3D view: choose them from the list in the panel.
The origin guides that are shown are not saved with the document.

## If something goes wrong

LCAD keeps a log, `lcad.log`, in its state folder:

| System | State folder |
|---|---|
| Linux | `~/.local/state/lcad/` (or `lcad` under `$XDG_STATE_HOME`, if that is set) |
| Linux, the Flatpak | `~/.var/app/io.github.cheapazhobbies.LCAD/.local/state/lcad/` |
| Windows | `%LOCALAPPDATA%\LCAD\` |
| macOS | `~/Library/Application Support/LCAD/` |

Help > About shows the path, along with the versions of LCAD, Qt, and Open CASCADE and the
graphics driver in use. Include both when reporting a problem.
