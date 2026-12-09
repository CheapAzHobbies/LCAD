// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/document/ObjectId.h>

#include <string>
#include <vector>

// What a drawing is: sheets of paper with views of the model on them, and the dimensions and
// notes that go with those. Everything about the geometry on a sheet is worked out from the model
// each time it is shown (see the drawing module), so that a drawing follows the model; what is
// kept here is only what the user chose. The Document holds them; see Document.h.
namespace lcad::document {

enum class SheetSize { A4, A3, A2, A1, A0, Letter, Tabloid, AnsiC, AnsiD };

[[nodiscard]] const char* toString(SheetSize size);
[[nodiscard]] bool sheetSizeFromString(const std::string& name, SheetSize& size);

/// Which rules a drawing follows: where the side views go, and how numbers are written.
enum class DrawingStandard {
    /// First-angle projection: the view from above goes below the front view.
    Iso,
    /// Third-angle projection: the view from above goes above the front view.
    Ansi,
};

enum class ViewKind {
    Front,
    Back,
    Top,
    Bottom,
    Left,
    Right,
    Isometric,
    /// Its parent, cut through along a line and looked at from one side.
    Section,
    /// A round part of its parent, drawn larger.
    Detail,
    /// Its parent, looked at from a side that is not one of the six: square to a slanted face,
    /// so that the face shows as it is.
    Auxiliary,
};

[[nodiscard]] const char* toString(ViewKind kind);
[[nodiscard]] bool viewKindFromString(const std::string& name, ViewKind& kind);

/// Which way the parts of an exploded view move apart: away from the middle of the assembly, or
/// only along an axis. See explodedInstances().
enum class ExplodeDirection { Outward, X, Y, Z };

[[nodiscard]] const char* toString(ExplodeDirection direction);
[[nodiscard]] bool explodeDirectionFromString(const std::string& name, ExplodeDirection& direction);

/// A stretch of a view left out, to draw a long part shorter: what is on either side of it is
/// drawn closer together, with break lines between. Dimensions across it still say the whole
/// length.
struct ViewBreak {
    /// The break lines run up the view, and a stretch across it is left out; otherwise they run
    /// across it, and a stretch up it is left out.
    bool vertical = true;
    /// What is left out, in the view's coordinates, in millimeters of the model.
    double from = 0.0;
    double to = 0.0;

    friend bool operator==(const ViewBreak&, const ViewBreak&) = default;
};

/// A view of the model on a sheet.
struct DrawingView {
    ObjectId id;
    ViewKind kind = ViewKind::Front;
    /// For a section, a detail, or an auxiliary view, the letter it goes by: "A".
    std::string label;
    /// Millimeters on the sheet for one in the model: 0.5 is a scale of 1:2.
    double scale = 1.0;
    /// The middle of the view, in millimeters from the sheet's lower left corner.
    double x = 0.0;
    double y = 0.0;
    /// Whether what lies behind other things is drawn, dashed.
    bool showHidden = true;
    /// Whether circles and arcs of it get center marks.
    bool centerMarks = true;
    /// For a section, a detail, or an auxiliary view: the view it is taken from.
    ObjectId parent;
    /// For a section: the cutting line, in the coordinates of the parent, in millimeters of the
    /// model. Up the parent if `sectionVertical`, and across it otherwise.
    bool sectionVertical = true;
    double sectionPosition = 0.0;
    /// For a section: looks from the other side of the cutting line. Unless flipped, a section
    /// looks left at a line up its parent, and up at a line across it.
    bool sectionFlipped = false;
    /// For a detail: the circle on the parent that it shows, in the parent's coordinates, in
    /// millimeters of the model.
    double detailX = 0.0;
    double detailY = 0.0;
    double detailRadius = 10.0;
    /// For an auxiliary view: the way it looks from, across its parent, in degrees counter-
    /// clockwise from the parent's right. 90 looks down from above the parent, as a view from
    /// the top does; 30 looks square to a face that slopes up at 30 degrees to the right.
    double auxiliaryAngle = 90.0;
    /// For an assembly, how far apart its parts are drawn: 0 for as they are put together. See
    /// explodedInstances(). A view taken from another takes its parent's.
    double explode = 0.0;
    ExplodeDirection explodeDirection = ExplodeDirection::Outward;
    /// The stretches left out of it. They do not overlap.
    std::vector<ViewBreak> breaks;

    friend bool operator==(const DrawingView&, const DrawingView&) = default;
};

/// A point of the model that a dimension hangs on, by what stays the same when the model changes:
/// which body, seen through which occurrences, which of its edges, and where on it.
struct DrawingPoint {
    ObjectId body;
    std::vector<ObjectId> path;
    std::string edge;
    enum class Where { Start, End, Middle, Center };
    Where where = Where::Start;

    friend bool operator==(const DrawingPoint&, const DrawingPoint&) = default;
};

enum class DimensionKind {
    /// Between two points, along the line between them as the view shows it.
    Aligned,
    /// Between two points, across the sheet.
    Horizontal,
    /// Between two points, up the sheet.
    Vertical,
    /// Of a circle or an arc.
    Radius,
    Diameter,
};

[[nodiscard]] const char* toString(DimensionKind kind);
[[nodiscard]] bool dimensionKindFromString(const std::string& name, DimensionKind& kind);

/// A dimension in a view. Its value is measured from the model each time it is shown.
struct DrawingDimension {
    ObjectId id;
    ObjectId view;
    DimensionKind kind = DimensionKind::Aligned;
    /// What it measures. A radius or a diameter uses `first` alone.
    DrawingPoint first;
    DrawingPoint second;
    /// How far the value stands off from what it measures, in millimeters on the sheet: square
    /// to the dimension for a distance, and along the leader for a radius or a diameter.
    double offset = 10.0;
    /// Shown after the measured value: "H7", "± 0.1", "THRU".
    std::string suffix;

    friend bool operator==(const DrawingDimension&, const DrawingDimension&) = default;
};

/// A mark of the drawing standards that a note can be, instead of text.
enum class SymbolKind {
    None,
    /// A feature control frame of geometric tolerancing: in boxes, what is controlled, by how
    /// much, and the datums it is measured from.
    FeatureControl,
    /// The letter of a datum, in a box, on a filled triangle at what it names.
    Datum,
    /// How smooth a surface has to be: a check mark, with its roughness over it.
    SurfaceFinish,
    /// A weld: an arrow to the joint, and the weld's sign on a line from it.
    Weld,
};

[[nodiscard]] const char* toString(SymbolKind kind);
[[nodiscard]] bool symbolKindFromString(const std::string& name, SymbolKind& kind);

/// What a feature control frame controls.
enum class GeometricCharacteristic {
    Straightness,
    Flatness,
    Circularity,
    Cylindricity,
    LineProfile,
    SurfaceProfile,
    Angularity,
    Perpendicularity,
    Parallelism,
    Position,
    Concentricity,
    Symmetry,
    CircularRunout,
    TotalRunout,
};

[[nodiscard]] const char* toString(GeometricCharacteristic characteristic);
[[nodiscard]] bool geometricCharacteristicFromString(const std::string& name,
                                                     GeometricCharacteristic& characteristic);

/// At which size of a feature its tolerance holds: at any, at the most material (a pin at its
/// largest, a hole at its smallest), or at the least.
enum class MaterialCondition { None, Maximum, Least };

[[nodiscard]] const char* toString(MaterialCondition condition);
[[nodiscard]] bool materialConditionFromString(const std::string& name,
                                               MaterialCondition& condition);

/// How a surface may be made: any way, by taking material off (machined), or without (left as
/// cast or rolled).
enum class SurfaceProcess { Any, Machined, NotMachined };

[[nodiscard]] const char* toString(SurfaceProcess process);
[[nodiscard]] bool surfaceProcessFromString(const std::string& name, SurfaceProcess& process);

enum class WeldKind { Fillet, SquareGroove, VGroove, BevelGroove, Plug, Spot, Seam };

[[nodiscard]] const char* toString(WeldKind kind);
[[nodiscard]] bool weldKindFromString(const std::string& name, WeldKind& kind);

/// Text anywhere on a sheet, a balloon, or a symbol.
struct DrawingNote {
    ObjectId id;
    std::string text;
    /// Its lower left corner, in millimeters from the sheet's lower left corner.
    double x = 0.0;
    double y = 0.0;
    /// The height of its letters, in millimeters.
    double height = 3.5;
    /// A balloon: the text, an item number of the parts list, in a circle around (x, y), with a
    /// leader to a point of a view. The point is in millimeters of the model, as the view shows
    /// it, so the leader follows the view when it moves.
    bool balloon = false;
    ObjectId view;
    double leaderX = 0.0;
    double leaderY = 0.0;

    /// A symbol, at (x, y), with a leader to the point of a view if it has a view, as a
    /// balloon's. Its letters are `height` tall. (x, y) is where its leader leaves it: the left
    /// of a feature control frame, halfway up; the middle of a datum's box; the point of a
    /// surface finish's check mark; the start of a weld's line.
    SymbolKind symbol = SymbolKind::None;
    /// For a feature control frame. `text` is not used.
    GeometricCharacteristic characteristic = GeometricCharacteristic::Flatness;
    /// "0.05". With `diametral`, the zone is round, and it is written after "Ø".
    std::string tolerance;
    bool diametral = false;
    MaterialCondition condition = MaterialCondition::None;
    /// The letters of the datums, the first first: "A", "B", "C". At most three.
    std::vector<std::string> datums;
    /// For a datum, `text` is its letter. For a surface finish, `text` is its roughness, "Ra 1.6".
    SurfaceProcess process = SurfaceProcess::Machined;
    /// For a weld, `text` is its size, "6". It is on the side of the arrow, under the line, unless
    /// `otherSide`; `allAround` goes all the way round the joint; a field weld is made where the
    /// parts are put together, not in the shop.
    WeldKind weld = WeldKind::Fillet;
    bool otherSide = false;
    bool allAround = false;
    bool fieldWeld = false;

    friend bool operator==(const DrawingNote&, const DrawingNote&) = default;
};

/// What the title block says.
struct TitleBlock {
    std::string title;
    std::string partNumber;
    std::string revision;
    std::string drawnBy;
    std::string date;
    std::string material;
    std::string company;

    friend bool operator==(const TitleBlock&, const TitleBlock&) = default;
};

/// One sheet.
struct Drawing {
    ObjectId id;
    std::string name;
    SheetSize size = SheetSize::A3;
    DrawingStandard standard = DrawingStandard::Iso;
    TitleBlock titleBlock;
    /// A parts list above the title block: each body, how many of it the assembly has, and
    /// what it is made of.
    bool partsList = false;
    std::vector<DrawingView> views;
    std::vector<DrawingDimension> dimensions;
    std::vector<DrawingNote> notes;

    friend bool operator==(const Drawing&, const Drawing&) = default;
};

} // namespace lcad::document
