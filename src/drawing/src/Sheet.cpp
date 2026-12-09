// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/drawing/Sheet.h>

#include <lcad/kernel/Error.h>
#include <lcad/kernel/Stop.h>
#include <lcad/kernel/Transform.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iterator>
#include <optional>
#include <sstream>
#include <utility>

namespace lcad::drawing {

using document::DimensionKind;
using document::Drawing;
using document::DrawingDimension;
using document::DrawingPoint;
using document::DrawingStandard;
using document::DrawingView;
using document::ExplodeDirection;
using document::ObjectId;
using document::SheetSize;
using document::ViewBreak;
using document::ViewKind;
using kernel::EdgeSummary;
using kernel::FlatRegion;
using kernel::Plane;
using kernel::ProjectedCurve;
using kernel::Projection;
using kernel::Vector;
using kernel::ViewFrame;

namespace {

constexpr double pi = 3.14159265358979323846;

// Millimeters on the sheet.
constexpr double margin = 10.0;
constexpr double titleWidth = 180.0;
constexpr double titleHeight = 32.0;
constexpr double hatchSpacing = 2.5;
constexpr double arrowLength = 3.0;
constexpr double arrowWidth = 1.0;
constexpr double textHeight = 3.5;
constexpr double extensionGap = 1.0;
constexpr double extensionPast = 2.0;
constexpr double centerMarkPast = 2.0;

Vector crossOf(const Vector& a, const Vector& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vector negated(const Vector& v) {
    return {-v.x, -v.y, -v.z};
}

// a * ka + b * kb.
Vector combined(const Vector& a, double ka, const Vector& b, double kb) {
    return {a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb};
}

double dotOf(const Vector& a, const Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Point2D operator+(const Point2D& a, const Point2D& b) {
    return {a.x + b.x, a.y + b.y};
}

Point2D operator-(const Point2D& a, const Point2D& b) {
    return {a.x - b.x, a.y - b.y};
}

Point2D operator*(const Point2D& a, double factor) {
    return {a.x * factor, a.y * factor};
}

double dotOf(const Point2D& a, const Point2D& b) {
    return a.x * b.x + a.y * b.y;
}

double lengthOf(const Point2D& a) {
    return std::hypot(a.x, a.y);
}

const DrawingView* findView(const Drawing& drawing, ObjectId id) {
    for (const DrawingView& view : drawing.views) {
        if (view.id == id) {
            return &view;
        }
    }
    return nullptr;
}

ViewFrame frameOfKind(ViewKind kind) {
    const Vector x{1.0, 0.0, 0.0};
    const Vector y{0.0, 1.0, 0.0};
    const Vector z{0.0, 0.0, 1.0};
    switch (kind) {
    case ViewKind::Back:
        return {negated(x), z};
    case ViewKind::Top:
        return {x, y};
    case ViewKind::Bottom:
        return {x, negated(y)};
    case ViewKind::Left:
        return {negated(y), z};
    case ViewKind::Right:
        return {y, z};
    case ViewKind::Isometric: {
        // From the front, the right, and above, as the 3D view's home.
        const double a = std::sqrt(0.5);
        const double b = std::sqrt(1.0 / 6.0);
        return {{a, a, 0.0}, {-b, b, 2.0 * b}};
    }
    default:
        return {x, z};
    }
}

// The side of the cutting line a section's viewer stands on. Unless flipped they look left at
// a line up the parent, and up at a line across it, which shows the section the right way up.
Vector sectionNormal(const ViewFrame& parent, const DrawingView& view) {
    const Vector side = view.sectionVertical ? parent.right : negated(parent.up);
    return view.sectionFlipped ? negated(side) : side;
}

// Whether a view is taken from another one.
bool hasParent(const DrawingView& view) {
    return view.kind == ViewKind::Section || view.kind == ViewKind::Detail ||
           view.kind == ViewKind::Auxiliary;
}

// How an auxiliary view looks, from its parent's frame. Its viewer stands across the parent the
// way its angle says, and looks square to the edge that runs across that way; the view is turned
// on the sheet so that the edge runs in it as it does in the parent, which keeps what lies along
// the edge in line between the two, as drawings have it. At 90 degrees it is the view from above
// the parent, at 180 from its left, and so on round.
ViewFrame auxiliaryFrame(const ViewFrame& parent, double degrees) {
    const double angle = degrees * pi / 180.0;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    const Vector toward = crossOf(parent.right, parent.up);
    const Vector edge = combined(parent.right, s, parent.up, -c);
    return {combined(edge, s, toward, -c), combined(edge, -c, toward, -s)};
}

// Where a view looks from. A section is seen square to its cutting line; a detail as its parent;
// an auxiliary view from beside its parent.
std::optional<ViewFrame> frameOf(const Drawing& drawing, const DrawingView& view, int depth = 0) {
    if (!hasParent(view)) {
        return frameOfKind(view.kind);
    }
    const DrawingView* parent = findView(drawing, view.parent);
    if (parent == nullptr || depth > 8) {
        return std::nullopt;
    }
    const auto from = frameOf(drawing, *parent, depth + 1);
    if (!from.has_value() || view.kind == ViewKind::Detail) {
        return from;
    }
    if (view.kind == ViewKind::Auxiliary) {
        return auxiliaryFrame(*from, view.auxiliaryAngle);
    }
    const Vector normal = sectionNormal(*from, view);
    if (view.sectionVertical) {
        return ViewFrame{crossOf(from->up, normal), from->up};
    }
    // Upright: what faced the parent's viewer is up.
    return ViewFrame{view.sectionFlipped ? negated(from->right) : from->right,
                     crossOf(from->right, from->up)};
}

Plane sectionPlane(const ViewFrame& parent, const ViewFrame& frame, const DrawingView& view) {
    const Vector along = view.sectionVertical ? parent.right : parent.up;
    const kernel::Point origin{along.x * view.sectionPosition, along.y * view.sectionPosition,
                               along.z * view.sectionPosition};
    return kernel::makePlane(origin, sectionNormal(parent, view), frame.right);
}

// A view's lines, in the view's own coordinates, in millimeters of the model.
struct ViewLines {
    Projection projection;
    std::vector<FlatRegion> regions;
    bool hasBounds = false;
    double left = 0.0;
    double bottom = 0.0;
    double right = 0.0;
    double top = 0.0;

    void take(const Point2D& p) {
        if (!hasBounds) {
            left = right = p.x;
            bottom = top = p.y;
            hasBounds = true;
            return;
        }
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        bottom = std::min(bottom, p.y);
        top = std::max(top, p.y);
    }
    void takeAll(const std::vector<ProjectedCurve>& curves) {
        for (const ProjectedCurve& curve : curves) {
            for (const Point2D& p : curve.points) {
                take(p);
            }
        }
    }
    [[nodiscard]] Point2D middle() const { return {(left + right) / 2.0, (bottom + top) / 2.0}; }
};

// How far a break pulls in what lies at `along`, one way of a view, on the sheet: what is past
// a break moves back by what it leaves out, less its gap, and what is in it is squeezed into the
// gap. All of it then moves forward by half of what the breaks leave out, which keeps the middle
// of the view where it was.
double breakShift(const std::vector<ViewBreak>& breaks, bool vertical, double along, double scale) {
    double total = 0.0;
    double before = 0.0;
    for (const ViewBreak& cut : breaks) {
        if (cut.vertical != vertical || !(cut.from < cut.to)) {
            continue;
        }
        const double removed = std::max((cut.to - cut.from) * scale - breakGap, 0.0);
        total += removed;
        before += removed * std::clamp((along - cut.from) / (cut.to - cut.from), 0.0, 1.0);
    }
    return total / 2.0 - before;
}

// The parts of a line that lie outside what a break leaves out.
std::vector<std::vector<Point2D>> outsideOf(const std::vector<Point2D>& points,
                                            const ViewBreak& cut) {
    const auto along = [&cut](const Point2D& p) { return cut.vertical ? p.x : p.y; };
    std::vector<std::vector<Point2D>> pieces;
    std::vector<Point2D> piece;
    const auto close = [&] {
        if (piece.size() > 1) {
            pieces.push_back(std::move(piece));
        }
        piece.clear();
    };
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const Point2D& a = points[i];
        const Point2D& b = points[i + 1];
        const double from = along(a);
        const double to = along(b);
        std::vector<double> at{0.0};
        for (const double edge : {cut.from, cut.to}) {
            if ((from - edge) * (to - edge) < 0.0) {
                at.push_back((edge - from) / (to - from));
            }
        }
        std::sort(at.begin() + 1, at.end());
        at.push_back(1.0);
        for (std::size_t j = 0; j + 1 < at.size(); ++j) {
            const Point2D p = a + (b - a) * at[j];
            const Point2D q = a + (b - a) * at[j + 1];
            const double middle = along((p + q) * 0.5);
            if (middle > cut.from && middle < cut.to) {
                close();
                continue;
            }
            if (piece.empty()) {
                piece.push_back(p);
            }
            piece.push_back(q);
        }
    }
    close();
    return pieces;
}

// From a view's own coordinates to the sheet.
struct Mapping {
    Point2D origin;
    double scale = 1.0;
    Point2D at;
    // Tidied: see tidiedBreaks().
    std::vector<ViewBreak> breaks;

    [[nodiscard]] Point2D operator()(const Point2D& p) const {
        Point2D onSheet = at + (p - origin) * scale;
        if (!breaks.empty()) {
            onSheet.x += breakShift(breaks, true, p.x, scale);
            onSheet.y += breakShift(breaks, false, p.y, scale);
        }
        return onSheet;
    }

    // The point of the view that lies at a place on the sheet.
    [[nodiscard]] Point2D back(const Point2D& onSheet) const {
        Point2D guess = origin + (onSheet - at) * (1.0 / scale);
        if (breaks.empty()) {
            return guess;
        }
        // Each way on its own: the sheet moves on as the view does, so halving finds it.
        const auto solve = [&](bool vertical, double first, double wanted) {
            double reach = 1.0;
            for (const ViewBreak& cut : breaks) {
                reach += cut.to - cut.from;
            }
            double low = first - reach;
            double high = first + reach;
            for (int i = 0; i < 80; ++i) {
                const double middle = (low + high) / 2.0;
                const Point2D p = vertical ? Point2D{middle, 0.0} : Point2D{0.0, middle};
                const Point2D placed = (*this)(p);
                if ((vertical ? placed.x : placed.y) < wanted) {
                    low = middle;
                } else {
                    high = middle;
                }
            }
            return (low + high) / 2.0;
        };
        guess.x = solve(true, guess.x, onSheet.x);
        guess.y = solve(false, guess.y, onSheet.y);
        return guess;
    }

    // Whether a point of the view is drawn: whether no break leaves it out.
    [[nodiscard]] bool shows(const Point2D& p) const {
        return std::none_of(breaks.begin(), breaks.end(), [&p](const ViewBreak& cut) {
            const double along = cut.vertical ? p.x : p.y;
            return along > cut.from + 1e-9 && along < cut.to - 1e-9;
        });
    }

    // The parts of a line of the view that are drawn.
    [[nodiscard]] std::vector<std::vector<Point2D>>
    pieces(const std::vector<Point2D>& points) const {
        std::vector<std::vector<Point2D>> kept{points};
        if (points.size() < 2) {
            if (points.empty() || !shows(points.front())) {
                kept.clear();
            }
            return kept;
        }
        for (const ViewBreak& cut : breaks) {
            std::vector<std::vector<Point2D>> next;
            for (const auto& piece : kept) {
                for (auto& part : outsideOf(piece, cut)) {
                    next.push_back(std::move(part));
                }
            }
            kept = std::move(next);
        }
        return kept;
    }
};

// A break line: thin, with a zigzag in its middle, as a long part is drawn broken off.
void addBreakLine(Sheet& sheet, const Point2D& from, const Point2D& to) {
    const Point2D d = to - from;
    const double length = std::hypot(d.x, d.y);
    if (length < 1e-9) {
        return;
    }
    const Point2D u = d * (1.0 / length);
    const Point2D n{-u.y, u.x};
    const Point2D middle = (from + to) * 0.5;
    Stroke stroke;
    stroke.pen = Pen::Thin;
    stroke.points = {from,
                     middle - u * 2.5,
                     middle - u * 0.8 + n * 1.6,
                     middle + u * 0.8 - n * 1.6,
                     middle + u * 2.5,
                     to};
    sheet.strokes.push_back(std::move(stroke));
}

// One body as it appears in the document.
struct Part {
    ObjectId body;
    std::vector<ObjectId> path;
    kernel::Placement placement;
    kernel::Shape shape;
    std::vector<EdgeSummary> edges;
};

// The points of a curve that lie inside a circle, as the pieces they make.
std::vector<std::vector<Point2D>> insideCircle(const std::vector<Point2D>& points,
                                               const Point2D& center, double radius) {
    std::vector<std::vector<Point2D>> pieces;
    std::vector<Point2D> piece;
    const auto inside = [&](const Point2D& p) { return lengthOf(p - center) <= radius; };
    // The parameters along a segment where it crosses the circle.
    const auto crossings = [&](const Point2D& a, const Point2D& b) {
        const Point2D d = b - a;
        const Point2D f = a - center;
        const double qa = dotOf(d, d);
        const double qb = 2.0 * dotOf(f, d);
        const double qc = dotOf(f, f) - radius * radius;
        std::vector<double> found;
        const double discriminant = qb * qb - 4.0 * qa * qc;
        if (qa > 0.0 && discriminant >= 0.0) {
            const double root = std::sqrt(discriminant);
            for (const double t : {(-qb - root) / (2.0 * qa), (-qb + root) / (2.0 * qa)}) {
                if (t > 0.0 && t < 1.0) {
                    found.push_back(t);
                }
            }
        }
        return found;
    };
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const Point2D& a = points[i];
        const Point2D& b = points[i + 1];
        if (piece.empty() && inside(a)) {
            piece.push_back(a);
        }
        bool in = inside(a);
        for (const double t : crossings(a, b)) {
            const Point2D crossing = a + (b - a) * t;
            if (in) {
                piece.push_back(crossing);
                pieces.push_back(std::move(piece));
                piece.clear();
            } else {
                piece.push_back(crossing);
            }
            in = !in;
        }
        if (in) {
            piece.push_back(b);
        }
    }
    if (piece.size() > 1) {
        pieces.push_back(std::move(piece));
    }
    return pieces;
}

// The hatch lines across a region, at 45 degrees: where a line crosses the outlines an odd
// number of times from its start, it is inside.
std::vector<std::pair<Point2D, Point2D>> hatchLines(const std::vector<std::vector<Point2D>>& loops,
                                                    double spacing) {
    const Point2D along{std::sqrt(0.5), std::sqrt(0.5)};
    const Point2D across{-along.y, along.x};
    double lowest = 1e300;
    double highest = -1e300;
    for (const auto& loop : loops) {
        for (const Point2D& p : loop) {
            const double at = dotOf(p, across);
            lowest = std::min(lowest, at);
            highest = std::max(highest, at);
        }
    }
    std::vector<std::pair<Point2D, Point2D>> lines;
    // Lines at whole multiples of the spacing, so that they do not move when the outline does.
    for (double level = std::ceil(lowest / spacing) * spacing; level <= highest; level += spacing) {
        std::vector<double> crossings;
        for (const auto& loop : loops) {
            for (std::size_t i = 0; i < loop.size(); ++i) {
                const Point2D& a = loop[i];
                const Point2D& b = loop[(i + 1) % loop.size()];
                const double from = dotOf(a, across) - level;
                const double to = dotOf(b, across) - level;
                if ((from < 0.0) != (to < 0.0)) {
                    const Point2D crossing = a + (b - a) * (from / (from - to));
                    crossings.push_back(dotOf(crossing, along));
                }
            }
        }
        std::sort(crossings.begin(), crossings.end());
        for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
            lines.emplace_back(along * crossings[i] + across * level,
                               along * crossings[i + 1] + across * level);
        }
    }
    return lines;
}

Stroke lineOf(Pen pen, const Point2D& a, const Point2D& b) {
    Stroke stroke;
    stroke.pen = pen;
    stroke.points = {a, b};
    return stroke;
}

Stroke circleOf(Pen pen, const Point2D& center, double radius) {
    Stroke stroke;
    stroke.pen = pen;
    stroke.isArc = true;
    stroke.center = center;
    stroke.radius = radius;
    stroke.startAngle = 0.0;
    stroke.endAngle = 2.0 * pi;
    const int pieces = std::clamp(static_cast<int>(radius * 4.0), 24, 180);
    for (int i = 0; i <= pieces; ++i) {
        const double angle = 2.0 * pi * i / pieces;
        stroke.points.push_back(
            {center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)});
    }
    return stroke;
}

void addArrow(Sheet& sheet, const Point2D& tip, const Point2D& direction) {
    const double length = lengthOf(direction);
    if (length < 1e-9) {
        return;
    }
    const Point2D d = direction * (1.0 / length);
    const Point2D n{-d.y, d.x};
    const Point2D back = tip - d * arrowLength;
    sheet.filled.push_back({{tip, back + n * arrowWidth, back - n * arrowWidth}});
}

void addLabel(Sheet& sheet, std::string text, const Point2D& at, double height,
              Label::Align align = Label::Align::Left, bool bold = false, double angle = 0.0) {
    Label label;
    label.text = std::move(text);
    label.at = at;
    label.height = height;
    label.align = align;
    label.bold = bold;
    label.angle = angle;
    sheet.labels.push_back(std::move(label));
}

// One box of the title block, with its caption above its value.
void addField(Sheet& sheet, double left, double top, double width, double height,
              const std::string& caption, const std::string& value, double valueHeight = 3.5) {
    sheet.strokes.push_back(lineOf(Pen::Frame, {left, top}, {left + width, top}));
    sheet.strokes.push_back(lineOf(Pen::Frame, {left, top - height}, {left + width, top - height}));
    sheet.strokes.push_back(lineOf(Pen::Frame, {left, top}, {left, top - height}));
    sheet.strokes.push_back(lineOf(Pen::Frame, {left + width, top}, {left + width, top - height}));
    addLabel(sheet, caption, {left + 1.0, top - 3.0}, 1.8);
    addLabel(sheet, value, {left + 2.0, top - height + 1.8}, valueHeight);
}

// The sign of the projection a drawing uses: a cone seen from the side and from its end.
void addProjectionSymbol(Sheet& sheet, const Point2D& middle, DrawingStandard standard) {
    const double inner = 1.5;
    const double outer = 2.6;
    const double half = 3.0;
    // First-angle has the circles on the right of the cone, third-angle on the left.
    const double cone = standard == DrawingStandard::Iso ? -5.0 : 5.0;
    const Point2D c{middle.x + cone, middle.y};
    const Point2D rings{middle.x - cone, middle.y};
    sheet.strokes.push_back(
        lineOf(Pen::Frame, {c.x - half, c.y - inner}, {c.x + half, c.y - outer}));
    sheet.strokes.push_back(
        lineOf(Pen::Frame, {c.x - half, c.y + inner}, {c.x + half, c.y + outer}));
    sheet.strokes.push_back(
        lineOf(Pen::Frame, {c.x - half, c.y - inner}, {c.x - half, c.y + inner}));
    sheet.strokes.push_back(
        lineOf(Pen::Frame, {c.x + half, c.y - outer}, {c.x + half, c.y + outer}));
    sheet.strokes.push_back(circleOf(Pen::Frame, rings, inner));
    sheet.strokes.push_back(circleOf(Pen::Frame, rings, outer));
}

void addFrameAndTitle(Sheet& sheet, const Drawing& drawing) {
    const double left = margin;
    const double bottom = margin;
    const double right = sheet.width - margin;
    const double top = sheet.height - margin;
    const std::array<Point2D, 5> corners{
        Point2D{left, bottom}, {right, bottom}, {right, top}, {left, top}, {left, bottom}};
    Stroke frame;
    frame.pen = Pen::Frame;
    frame.points.assign(corners.begin(), corners.end());
    sheet.strokes.push_back(std::move(frame));

    const document::TitleBlock& title = drawing.titleBlock;
    const double x = right - titleWidth;
    const double row = titleHeight / 3.0;
    const double y = bottom + titleHeight;
    addField(sheet, x, y, 110.0, row * 2.0, "Title", title.title, 6.0);
    addField(sheet, x + 110.0, y, 70.0, row, "Company", title.company);
    addField(sheet, x + 110.0, y - row, 50.0, row, "Part number", title.partNumber);
    addField(sheet, x + 160.0, y - row, 20.0, row, "Revision", title.revision);
    addField(sheet, x, y - row * 2.0, 40.0, row, "Drawn by", title.drawnBy);
    addField(sheet, x + 40.0, y - row * 2.0, 30.0, row, "Date", title.date);
    addField(sheet, x + 70.0, y - row * 2.0, 40.0, row, "Material", title.material);
    const std::string scale =
        drawing.views.empty() ? std::string() : scaleText(drawing.views.front().scale);
    addField(sheet, x + 110.0, y - row * 2.0, 20.0, row, "Scale", scale);
    addField(sheet, x + 130.0, y - row * 2.0, 20.0, row, "Sheet", toString(drawing.size));
    addField(sheet, x + 150.0, y - row * 2.0, 30.0, row, "Projection", {});
    // Below its caption.
    addProjectionSymbol(sheet, {x + 165.0, y - row * 2.5 - 1.2}, drawing.standard);
}

// A table above the title block: each body that has a shape, how many there are of it in the
// assembly, and what it is made of, numbered from the bottom up.
void addPartsList(Sheet& sheet, const document::Document& document) {
    struct Row {
        std::string name;
        int count = 1;
        std::string material;
    };
    std::vector<Row> rows;
    for (const document::Body& body : document.bodies()) {
        if (body.shape.isNull() || body.discarded) {
            continue;
        }
        int count = 1;
        if (body.component.isValid()) {
            count = static_cast<int>(std::count_if(
                document.instances().begin(), document.instances().end(),
                [&body](const document::Instance& i) { return i.component == body.component; }));
            count = std::max(count, 1);
        }
        rows.push_back({body.name, count, body.material});
    }
    if (rows.empty()) {
        return;
    }
    const double right = sheet.width - margin;
    const double left = right - titleWidth;
    const double rowHeight = 6.0;
    const double columns[] = {left, left + 12.0, left + 112.0, left + 128.0, right};
    double y = margin + titleHeight;
    const auto row = [&](const std::string& item, const std::string& name, const std::string& count,
                         const std::string& material, bool bold) {
        const double top = y + rowHeight;
        sheet.strokes.push_back(lineOf(Pen::Frame, {left, top}, {right, top}));
        for (const double x : columns) {
            sheet.strokes.push_back(lineOf(Pen::Frame, {x, y}, {x, top}));
        }
        const double base = y + 1.8;
        addLabel(sheet, item, {columns[0] + 6.0, base}, 2.5, Label::Align::Center, bold);
        addLabel(sheet, name, {columns[1] + 1.5, base}, 2.5, Label::Align::Left, bold);
        addLabel(sheet, count, {columns[2] + 8.0, base}, 2.5, Label::Align::Center, bold);
        addLabel(sheet, material, {columns[3] + 1.5, base}, 2.5, Label::Align::Left, bold);
        y = top;
    };
    // The header at the bottom, against the title block, and the parts above it, the first
    // nearest: as drawings usually have it.
    row("Item", "Name", "Qty", "Material", true);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        row(std::to_string(i + 1), rows[i].name, std::to_string(rows[i].count), rows[i].material,
            false);
    }
}

// A number with the decimals it needs.
std::string compactNumber(double value, int decimals) {
    // Not printf, whose point is a comma on a German system.
    char text[64];
    const auto end =
        std::to_chars(text, text + sizeof(text), value, std::chars_format::fixed, decimals).ptr;
    std::string out(text, end);
    if (out.find('.') != std::string::npos) {
        out.erase(out.find_last_not_of('0') + 1);
        if (out.back() == '.') {
            out.pop_back();
        }
    }
    return out;
}

// What a symbol takes up on the sheet, as it is drawn.
struct Extent {
    bool any = false;
    double left = 0.0;
    double bottom = 0.0;
    double right = 0.0;
    double top = 0.0;

    void take(const Point2D& p) {
        if (!any) {
            left = right = p.x;
            bottom = top = p.y;
            any = true;
            return;
        }
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        bottom = std::min(bottom, p.y);
        top = std::max(top, p.y);
    }
};

// Draws the strokes and labels of a symbol, and keeps what they take up.
struct SymbolPen {
    Sheet& sheet;
    Extent extent;

    void line(const Point2D& a, const Point2D& b) {
        sheet.strokes.push_back(lineOf(Pen::Dimension, a, b));
        extent.take(a);
        extent.take(b);
    }
    void polyline(std::vector<Point2D> points, bool closed = false) {
        if (closed && !points.empty()) {
            points.push_back(points.front());
        }
        for (const Point2D& p : points) {
            extent.take(p);
        }
        Stroke stroke;
        stroke.pen = Pen::Dimension;
        stroke.points = std::move(points);
        sheet.strokes.push_back(std::move(stroke));
    }
    void circle(const Point2D& center, double radius) {
        sheet.strokes.push_back(circleOf(Pen::Dimension, center, radius));
        extent.take({center.x - radius, center.y - radius});
        extent.take({center.x + radius, center.y + radius});
    }
    void arc(const Point2D& center, double radius, double from, double to) {
        Stroke stroke;
        stroke.pen = Pen::Dimension;
        stroke.isArc = true;
        stroke.center = center;
        stroke.radius = radius;
        stroke.startAngle = from;
        stroke.endAngle = to;
        const int pieces = 24;
        for (int i = 0; i <= pieces; ++i) {
            const double angle = from + (to - from) * i / pieces;
            const Point2D p{center.x + radius * std::cos(angle),
                            center.y + radius * std::sin(angle)};
            stroke.points.push_back(p);
            extent.take(p);
        }
        sheet.strokes.push_back(std::move(stroke));
    }
    void fill(std::vector<Point2D> corners) {
        for (const Point2D& p : corners) {
            extent.take(p);
        }
        sheet.filled.push_back({std::move(corners)});
    }
    // A filled arrowhead `size` long at `tip`, pointing along `direction`.
    void arrow(const Point2D& tip, const Point2D& direction, double size) {
        const double length = lengthOf(direction);
        if (length < 1e-9) {
            return;
        }
        const Point2D d = direction * (1.0 / length);
        const Point2D n{-d.y, d.x};
        const Point2D back = tip - d * size;
        fill({tip, back + n * (size / 3.0), back - n * (size / 3.0)});
    }
    // Text with its capitals `height` tall, its baseline at `at`.
    void text(const std::string& words, const Point2D& at, double height,
              Label::Align align = Label::Align::Left) {
        if (words.empty()) {
            return;
        }
        addLabel(sheet, words, at, height, align);
        const double wide = textWidth(words, height);
        const double left = align == Label::Align::Left     ? at.x
                            : align == Label::Align::Center ? at.x - wide / 2.0
                                                            : at.x - wide;
        extent.take({left, at.y});
        extent.take({left + wide, at.y + height});
    }
};

// The sign of a geometric characteristic, in a square `2 * size` wide about `c`.
void drawCharacteristic(SymbolPen& pen, document::GeometricCharacteristic characteristic,
                        const Point2D& c, double size) {
    using document::GeometricCharacteristic;
    const double s = size;
    const auto at = [&c, s](double x, double y) { return Point2D{c.x + x * s, c.y + y * s}; };
    switch (characteristic) {
    case GeometricCharacteristic::Straightness:
        pen.line(at(-1.0, 0.0), at(1.0, 0.0));
        break;
    case GeometricCharacteristic::Flatness:
        pen.polyline({at(-1.0, -0.4), at(0.5, -0.4), at(1.0, 0.4), at(-0.5, 0.4)}, true);
        break;
    case GeometricCharacteristic::Circularity:
        pen.circle(c, 0.75 * s);
        break;
    case GeometricCharacteristic::Cylindricity: {
        const double r = 0.55;
        pen.circle(c, r * s);
        const Point2D u{std::cos(70.0 * pi / 180.0), std::sin(70.0 * pi / 180.0)};
        const Point2D n{-u.y, u.x};
        for (const double side : {-1.0, 1.0}) {
            const Point2D touch = c + n * (side * r * s);
            pen.line(touch - u * (0.95 * s), touch + u * (0.95 * s));
        }
        break;
    }
    case GeometricCharacteristic::LineProfile:
        pen.arc(at(0.0, -0.4), 0.8 * s, 0.0, pi);
        break;
    case GeometricCharacteristic::SurfaceProfile:
        pen.arc(at(0.0, -0.4), 0.8 * s, 0.0, pi);
        pen.line(at(-0.8, -0.4), at(0.8, -0.4));
        break;
    case GeometricCharacteristic::Angularity:
        pen.polyline({at(1.0, -0.6), at(-1.0, -0.6),
                      at(-1.0 + 2.0 * std::cos(pi / 6.0), -0.6 + 2.0 * std::sin(pi / 6.0))});
        break;
    case GeometricCharacteristic::Perpendicularity:
        pen.line(at(-1.0, -0.7), at(1.0, -0.7));
        pen.line(at(0.0, -0.7), at(0.0, 0.9));
        break;
    case GeometricCharacteristic::Parallelism:
        pen.line(at(-0.7, -0.8), at(0.0, 0.8));
        pen.line(at(0.0, -0.8), at(0.7, 0.8));
        break;
    case GeometricCharacteristic::Position:
        pen.circle(c, 0.6 * s);
        pen.line(at(-1.0, 0.0), at(1.0, 0.0));
        pen.line(at(0.0, -1.0), at(0.0, 1.0));
        break;
    case GeometricCharacteristic::Concentricity:
        pen.circle(c, 0.35 * s);
        pen.circle(c, 0.75 * s);
        break;
    case GeometricCharacteristic::Symmetry:
        pen.line(at(-1.0, 0.0), at(1.0, 0.0));
        pen.line(at(-0.6, 0.45), at(0.6, 0.45));
        pen.line(at(-0.6, -0.45), at(0.6, -0.45));
        break;
    case GeometricCharacteristic::CircularRunout:
        pen.line(at(-0.6, -0.8), at(0.45, 0.6));
        pen.arrow(at(0.6, 0.8), {0.6, 0.8}, 0.7 * s);
        break;
    case GeometricCharacteristic::TotalRunout:
        for (const double x : {-0.35, 0.35}) {
            pen.line(at(x - 0.45, -0.8), at(x + 0.3, 0.4));
            pen.arrow(at(x + 0.45, 0.6), {0.45, 0.6}, 0.6 * s);
        }
        pen.line(at(-0.8, -0.8), at(-0.1, -0.8));
        break;
    }
}

// A feature control frame, its left side halfway up at `at`.
void drawFeatureControl(SymbolPen& pen, const document::DrawingNote& note) {
    const double h = note.height;
    const Point2D at{note.x, note.y};
    const double bottom = at.y - h;
    const double top = at.y + h;
    const double baseline = at.y - h / 2.0;
    std::vector<double> walls{at.x, at.x + 2.0 * h};
    drawCharacteristic(pen, note.characteristic, {at.x + h, at.y}, 0.6 * h);

    // The tolerance: Ø, the value, and the material condition in a circle.
    const std::string value = (note.diametral ? std::string("Ø") : std::string()) + note.tolerance;
    double x = walls.back() + 0.6 * h;
    pen.text(value, {x, baseline}, h);
    x += textWidth(value, h);
    if (note.condition != document::MaterialCondition::None) {
        const double r = 0.75 * h;
        x += 0.3 * h + r;
        pen.circle({x, at.y}, r);
        pen.text(note.condition == document::MaterialCondition::Maximum ? "M" : "L",
                 {x, at.y - 0.4 * h}, 0.8 * h, Label::Align::Center);
        x += r;
    }
    walls.push_back(std::max(x + 0.6 * h, walls.back() + 2.0 * h));

    for (const std::string& datum : note.datums) {
        const double wide = std::max(2.0 * h, textWidth(datum, h) + 1.2 * h);
        pen.text(datum, {walls.back() + wide / 2.0, baseline}, h, Label::Align::Center);
        walls.push_back(walls.back() + wide);
    }
    pen.polyline({{walls.front(), bottom},
                  {walls.back(), bottom},
                  {walls.back(), top},
                  {walls.front(), top}},
                 true);
    for (std::size_t i = 1; i + 1 < walls.size(); ++i) {
        pen.line({walls[i], bottom}, {walls[i], top});
    }
}

// A datum's letter in a box about `(x, y)`.
void drawDatum(SymbolPen& pen, const document::DrawingNote& note) {
    const double h = note.height;
    const double half = std::max(h, textWidth(note.text, h) / 2.0 + 0.6 * h);
    pen.polyline({{note.x - half, note.y - h},
                  {note.x + half, note.y - h},
                  {note.x + half, note.y + h},
                  {note.x - half, note.y + h}},
                 true);
    pen.text(note.text, {note.x, note.y - h / 2.0}, h, Label::Align::Center);
}

// A surface finish's check mark, its point at `(x, y)`.
void drawSurfaceFinish(SymbolPen& pen, const document::DrawingNote& note) {
    const double h = note.height;
    const Point2D tip{note.x, note.y};
    const double a = 1.4 * h;
    const Point2D shortEnd = tip + Point2D{-0.5 * a, std::sqrt(0.75) * a};
    const Point2D longEnd = tip + Point2D{a, std::sqrt(3.0) * a};
    pen.polyline({shortEnd, tip, longEnd});
    switch (note.process) {
    case document::SurfaceProcess::Machined:
        // Closed across: material is taken off.
        pen.line(shortEnd, tip + Point2D{0.5 * a, std::sqrt(0.75) * a});
        break;
    case document::SurfaceProcess::NotMachined:
        // A circle in the V: left as it is.
        pen.circle(tip + Point2D{0.0, 0.8 * a}, 0.4 * a);
        break;
    case document::SurfaceProcess::Any:
        break;
    }
    if (!note.text.empty()) {
        const double wide = textWidth(note.text, h) + 0.6 * h;
        pen.line(longEnd, longEnd + Point2D{wide, 0.0});
        pen.text(note.text, longEnd + Point2D{0.3 * h, -1.4 * h}, h);
    }
}

// A weld: its line starting at `(x, y)` with the weld's sign on it.
void drawWeld(SymbolPen& pen, const document::DrawingNote& note) {
    const double h = note.height;
    const Point2D start{note.x, note.y};
    const double side = note.otherSide ? 1.0 : -1.0;
    const double w = 1.6 * h;
    const double sizeWide = textWidth(note.text, h);
    const double sx = start.x + 1.2 * h + (sizeWide > 0.0 ? sizeWide + 0.4 * h : 0.0);
    const double y = start.y;
    const double length = std::max(sx + w + 1.5 * h - start.x, 6.0 * h);
    pen.line(start, start + Point2D{length, 0.0});
    if (!note.text.empty()) {
        pen.text(note.text, {start.x + 1.0 * h, side > 0.0 ? y + 0.4 * h : y - 1.4 * h}, h);
    }
    const auto at = [&](double x, double up) { return Point2D{sx + x * w, y + side * up * w}; };
    switch (note.weld) {
    case document::WeldKind::Fillet:
        // The upright side always on the left.
        pen.polyline({at(0.0, 0.0), at(0.0, 1.0), at(1.0, 0.0)});
        break;
    case document::WeldKind::SquareGroove:
        pen.line(at(0.3, 0.0), at(0.3, 0.8));
        pen.line(at(0.7, 0.0), at(0.7, 0.8));
        break;
    case document::WeldKind::VGroove:
        pen.polyline({at(0.0, 1.0), at(0.5, 0.0), at(1.0, 1.0)});
        break;
    case document::WeldKind::BevelGroove:
        pen.polyline({at(0.2, 1.0), at(0.2, 0.0), at(0.9, 0.9)});
        break;
    case document::WeldKind::Plug:
        pen.polyline({at(0.0, 0.0), at(0.0, 0.6), at(1.0, 0.6), at(1.0, 0.0)});
        break;
    case document::WeldKind::Spot:
        pen.circle({sx + 0.5 * w, y}, 0.45 * w);
        break;
    case document::WeldKind::Seam:
        pen.circle({sx + 0.5 * w, y}, 0.45 * w);
        pen.line({sx - 0.1 * w, y + 0.15 * w}, {sx + 1.1 * w, y + 0.15 * w});
        pen.line({sx - 0.1 * w, y - 0.15 * w}, {sx + 1.1 * w, y - 0.15 * w});
        break;
    }
    if (note.allAround) {
        pen.circle(start, 0.6 * h);
    }
    if (note.fieldWeld) {
        // A flag on a staff, where the arrow meets the line.
        pen.line(start, start + Point2D{0.0, 2.4 * h});
        pen.fill({start + Point2D{0.0, 2.4 * h}, start + Point2D{1.3 * h, 2.0 * h},
                  start + Point2D{0.0, 1.6 * h}});
    }
}

// The leader of a symbol: from where it leaves the symbol to the point it marks.
void drawSymbolLeader(SymbolPen& pen, const document::DrawingNote& note, const Extent& drawn,
                      const Point2D& tip) {
    const double h = note.height;
    Point2D from{note.x, note.y};
    switch (note.symbol) {
    case document::SymbolKind::FeatureControl:
        // From whichever end of the frame is nearer.
        if (tip.x > drawn.right) {
            from = {drawn.right, note.y};
        }
        break;
    case document::SymbolKind::Datum: {
        // From the side of the box toward the point, to a filled triangle standing on it.
        const Point2D way = tip - from;
        const bool upright = std::abs(way.y) * (drawn.right - drawn.left) >=
                             std::abs(way.x) * (drawn.top - drawn.bottom);
        if (upright) {
            from = {note.x, way.y < 0.0 ? drawn.bottom : drawn.top};
        } else {
            from = {way.x < 0.0 ? drawn.left : drawn.right, note.y};
        }
        const Point2D d = from - tip;
        const double length = lengthOf(d);
        if (length < 1e-9) {
            return;
        }
        const Point2D u = d * (1.0 / length);
        const Point2D n{-u.y, u.x};
        const double size = 0.9 * h;
        pen.line(from, tip + u * size);
        pen.fill({tip + n * (size * 0.6), tip - n * (size * 0.6), tip + u * size});
        return;
    }
    case document::SymbolKind::SurfaceFinish:
    case document::SymbolKind::Weld:
    case document::SymbolKind::None:
        break;
    }
    if (lengthOf(tip - from) < 1e-6) {
        return;
    }
    pen.line(from, tip);
    pen.arrow(tip, tip - from, 0.9 * h);
}

} // namespace

SheetDimensions sheetDimensions(SheetSize size) {
    switch (size) {
    case SheetSize::A4:
        return {297.0, 210.0};
    case SheetSize::A3:
        return {420.0, 297.0};
    case SheetSize::A2:
        return {594.0, 420.0};
    case SheetSize::A1:
        return {841.0, 594.0};
    case SheetSize::A0:
        return {1189.0, 841.0};
    case SheetSize::Letter:
        return {279.4, 215.9};
    case SheetSize::Tabloid:
        return {431.8, 279.4};
    case SheetSize::AnsiC:
        return {558.8, 431.8};
    case SheetSize::AnsiD:
        return {863.6, 558.8};
    }
    return {420.0, 297.0};
}

double fittingScale(double modelWidth, double modelHeight, double roomWidth, double roomHeight) {
    for (const double scale :
         {10.0, 5.0, 2.0, 1.0, 0.5, 0.2, 0.1, 0.05, 0.02, 0.01, 0.005, 0.002, 0.001}) {
        if (modelWidth * scale <= roomWidth && modelHeight * scale <= roomHeight) {
            return scale;
        }
    }
    return 0.001;
}

double textWidth(const std::string& text, double height) {
    // Letters, not bytes: Ø is two of those.
    const auto letters = std::count_if(text.begin(), text.end(), [](char c) {
        return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    });
    return static_cast<double>(letters) * height * 0.75;
}

double balloonRadius(const document::DrawingNote& note) {
    const double letters = static_cast<double>(std::max<std::size_t>(note.text.size(), 1));
    return note.height * (0.95 + 0.3 * letters);
}

std::string scaleText(double scale) {
    if (scale >= 1.0) {
        return compactNumber(scale, 2) + ":1";
    }
    return "1:" + compactNumber(1.0 / scale, 2);
}

std::string lengthText(double millimeters) {
    return compactNumber(millimeters, 2);
}

std::vector<ViewBreak> tidiedBreaks(const std::vector<ViewBreak>& breaks) {
    std::vector<ViewBreak> sorted;
    std::copy_if(breaks.begin(), breaks.end(), std::back_inserter(sorted),
                 [](const ViewBreak& cut) { return cut.from < cut.to; });
    std::sort(sorted.begin(), sorted.end(), [](const ViewBreak& a, const ViewBreak& b) {
        return std::pair(a.vertical, a.from) < std::pair(b.vertical, b.from);
    });
    std::vector<ViewBreak> tidied;
    for (const ViewBreak& cut : sorted) {
        if (!tidied.empty() && tidied.back().vertical == cut.vertical &&
            cut.from <= tidied.back().to) {
            tidied.back().to = std::max(tidied.back().to, cut.to);
            continue;
        }
        tidied.push_back(cut);
    }
    return tidied;
}

Point2D ViewBox::toSheet(const Point2D& inView) const {
    return Mapping{origin, scale, {x, y}, breaks}(inView);
}

Point2D ViewBox::toView(const Point2D& onSheet) const {
    return Mapping{origin, scale, {x, y}, breaks}.back(onSheet);
}

struct SheetBuilder::Impl {
    explicit Impl(const document::Document& shown) : document(shown) {}

    const document::Document& document;
    // The model as a view shows it: put together, or exploded so far one way.
    struct Model {
        std::vector<Part> parts;
        bool partsKnown = false;
        kernel::Shape whole;
        std::map<std::string, ViewLines> kept;
    };
    using Explode = std::pair<double, ExplodeDirection>;
    std::map<Explode, Model> models;
    Explode explode{0.0, ExplodeDirection::Outward};

    void forget() {
        models.clear();
        use({0.0, ExplodeDirection::Outward});
    }

    // What follows is about the model exploded this way.
    void use(const Explode& how) {
        explode = how.first == 0.0 ? Explode{0.0, ExplodeDirection::Outward} : how;
    }

    [[nodiscard]] Model& model() { return models[explode]; }

    // How far apart a view shows the parts: one taken from another as that one does.
    static Explode explodeOf(const Drawing& drawing, const DrawingView& view) {
        const DrawingView* shown = &view;
        for (int depth = 0; depth < 9 && shown != nullptr && hasParent(*shown); ++depth) {
            shown = findView(drawing, shown->parent);
        }
        if (shown == nullptr || hasParent(*shown)) {
            return {0.0, ExplodeDirection::Outward};
        }
        return {shown->explode, shown->explodeDirection};
    }

    // Each body shown, once for each place it appears.
    const std::vector<Part>& modelParts() {
        Model& current = model();
        std::vector<Part>& parts = current.parts;
        if (current.partsKnown) {
            return parts;
        }
        current.partsKnown = true;
        std::vector<kernel::Shape> shapes;
        const std::vector<document::Instance> instances =
            explode.first == 0.0
                ? document.instances()
                : document::explodedInstances(document, explode.first, explode.second);
        for (const document::Instance& instance : instances) {
            if (!instance.visible) {
                continue;
            }
            for (const document::Body& body : document.bodies()) {
                if (body.component != instance.component || body.shape.isNull() || !body.visible) {
                    continue;
                }
                Part part;
                part.body = body.id;
                part.path = instance.path;
                part.placement = instance.placement;
                part.shape = kernel::placed(body.shape, instance.placement);
                try {
                    part.edges = kernel::edgeSummaries(document.namedBody(body.id));
                } catch (const kernel::Error&) {
                    part.edges.clear();
                }
                shapes.push_back(part.shape);
                parts.push_back(std::move(part));
            }
        }
        current.whole = kernel::makeCompound(shapes);
        return parts;
    }

    // The lines of a view from `frame`, cut by `section` if there is one.
    const ViewLines& linesOf(const ViewFrame& frame, const std::optional<Plane>& section) {
        modelParts();
        std::ostringstream key;
        key.precision(12);
        key << frame.right.x << ' ' << frame.right.y << ' ' << frame.right.z << ' ' << frame.up.x
            << ' ' << frame.up.y << ' ' << frame.up.z;
        if (section.has_value()) {
            key << " cut " << section->origin.x << ' ' << section->origin.y << ' '
                << section->origin.z << ' ' << section->normal.x << ' ' << section->normal.y << ' '
                << section->normal.z;
        }
        std::map<std::string, ViewLines>& kept = model().kept;
        const kernel::Shape& whole = model().whole;
        const auto found = kept.find(key.str());
        if (found != kept.end()) {
            return found->second;
        }
        ViewLines lines;
        if (section.has_value()) {
            kernel::SectionCut cut = kernel::sectionBy(whole, *section, frame);
            lines.projection = kernel::project(cut.behind, frame);
            lines.regions = std::move(cut.regions);
        } else {
            lines.projection = kernel::project(whole, frame);
        }
        lines.takeAll(lines.projection.visible);
        lines.takeAll(lines.projection.hidden);
        lines.takeAll(lines.projection.smooth);
        for (const FlatRegion& region : lines.regions) {
            for (const Point2D& p : region.outer) {
                lines.take(p);
            }
        }
        return kept.emplace(key.str(), std::move(lines)).first->second;
    }

    [[nodiscard]] std::optional<EdgeSummary> edgeOf(const DrawingPoint& point,
                                                    kernel::Placement& placement) {
        for (const Part& part : modelParts()) {
            if (part.body != point.body || part.path != point.path) {
                continue;
            }
            for (const EdgeSummary& edge : part.edges) {
                if (edge.name == point.edge) {
                    placement = part.placement;
                    return edge;
                }
            }
        }
        return std::nullopt;
    }

    // Where a point a dimension hangs on is in the model, if it still has it.
    [[nodiscard]] std::optional<kernel::Point> pointOf(const DrawingPoint& point) {
        kernel::Placement placement;
        const auto edge = edgeOf(point, placement);
        if (!edge.has_value()) {
            return std::nullopt;
        }
        switch (point.where) {
        case DrawingPoint::Where::Start:
            return kernel::apply(placement, edge->start);
        case DrawingPoint::Where::End:
            return kernel::apply(placement, edge->end);
        case DrawingPoint::Where::Middle:
            return kernel::apply(placement, edge->middle);
        case DrawingPoint::Where::Center:
            if (!edge->isCircle) {
                return std::nullopt;
            }
            return kernel::apply(placement, edge->center);
        }
        return std::nullopt;
    }

    struct Placed {
        const DrawingView* view = nullptr;
        ViewFrame frame;
        Mapping mapping;
        std::optional<Plane> section;
    };

    void addCurves(Sheet& sheet, const std::vector<ProjectedCurve>& curves, Pen pen,
                   const Mapping& mapping, const DrawingView& view) {
        const bool detail = view.kind == ViewKind::Detail;
        const Point2D center{view.detailX, view.detailY};
        for (const ProjectedCurve& curve : curves) {
            if (detail) {
                for (const auto& piece : insideCircle(curve.points, center, view.detailRadius)) {
                    Stroke stroke;
                    stroke.pen = pen;
                    for (const Point2D& p : piece) {
                        stroke.points.push_back(mapping(p));
                    }
                    sheet.strokes.push_back(std::move(stroke));
                }
                continue;
            }
            if (!mapping.breaks.empty()) {
                const auto pieces = mapping.pieces(curve.points);
                const bool whole =
                    pieces.size() == 1 && pieces.front().size() == curve.points.size();
                // An arc stays one only if no break comes between it and its center.
                const bool round =
                    whole && curve.isArc && mapping.shows(curve.center) &&
                    lengthOf((mapping(curve.points.front()) - mapping(curve.center)) -
                             (curve.points.front() - curve.center) * mapping.scale) < 1e-6;
                if (!round) {
                    for (const auto& piece : pieces) {
                        Stroke stroke;
                        stroke.pen = pen;
                        for (const Point2D& p : piece) {
                            stroke.points.push_back(mapping(p));
                        }
                        sheet.strokes.push_back(std::move(stroke));
                    }
                    continue;
                }
            }
            Stroke stroke;
            stroke.pen = pen;
            for (const Point2D& p : curve.points) {
                stroke.points.push_back(mapping(p));
            }
            if (curve.isArc) {
                stroke.isArc = true;
                stroke.center = mapping(curve.center);
                stroke.radius = curve.radius * mapping.scale;
                stroke.startAngle = curve.startAngle;
                stroke.endAngle = curve.endAngle;
            }
            sheet.strokes.push_back(std::move(stroke));
        }
    }

    void addHatch(Sheet& sheet, const std::vector<FlatRegion>& regions, const Mapping& mapping,
                  const DrawingView& view) {
        const bool detail = view.kind == ViewKind::Detail;
        const Point2D center = mapping({view.detailX, view.detailY});
        const double radius = view.detailRadius * mapping.scale;
        // The hatching is worked out on the view as if it were whole, and then broken as the
        // lines are.
        Mapping whole = mapping;
        whole.breaks.clear();
        for (const FlatRegion& region : regions) {
            std::vector<std::vector<Point2D>> loops;
            loops.emplace_back();
            for (const Point2D& p : region.outer) {
                loops.back().push_back(whole(p));
            }
            for (const auto& hole : region.holes) {
                loops.emplace_back();
                for (const Point2D& p : hole) {
                    loops.back().push_back(whole(p));
                }
            }
            for (const auto& [from, to] : hatchLines(loops, hatchSpacing)) {
                if (!mapping.breaks.empty()) {
                    for (const auto& piece : mapping.pieces({whole.back(from), whole.back(to)})) {
                        sheet.strokes.push_back(
                            lineOf(Pen::Hatch, mapping(piece.front()), mapping(piece.back())));
                    }
                    continue;
                }
                if (!detail) {
                    sheet.strokes.push_back(lineOf(Pen::Hatch, from, to));
                    continue;
                }
                for (const auto& piece : insideCircle({from, to}, center, radius)) {
                    sheet.strokes.push_back(lineOf(Pen::Hatch, piece.front(), piece.back()));
                }
            }
        }
    }

    // A center mark for each circle or half circle seen, once.
    void addCenterMarks(Sheet& sheet, const std::vector<ProjectedCurve>& curves,
                        const Mapping& mapping, const DrawingView& view) {
        std::vector<Point2D> marked;
        for (const ProjectedCurve& curve : curves) {
            if (!curve.isArc || curve.endAngle - curve.startAngle < pi - 1e-6) {
                continue;
            }
            if (view.kind == ViewKind::Detail &&
                lengthOf(curve.center - Point2D{view.detailX, view.detailY}) > view.detailRadius) {
                continue;
            }
            if (!mapping.shows(curve.center)) {
                continue;
            }
            const Point2D center = mapping(curve.center);
            const bool done =
                std::any_of(marked.begin(), marked.end(), [&center](const Point2D& other) {
                    return lengthOf(other - center) < 1e-3;
                });
            if (done) {
                continue;
            }
            marked.push_back(center);
            const double reach = curve.radius * mapping.scale + centerMarkPast;
            sheet.strokes.push_back(
                lineOf(Pen::Center, {center.x - reach, center.y}, {center.x + reach, center.y}));
            sheet.strokes.push_back(
                lineOf(Pen::Center, {center.x, center.y - reach}, {center.x, center.y + reach}));
        }
    }

    void addSnaps(Sheet& sheet, const Placed& placed) {
        const DrawingView& view = *placed.view;
        if (view.kind == ViewKind::Isometric) {
            return;
        }
        const auto keep = [&](const kernel::Point& p) {
            if (placed.section.has_value()) {
                const Plane& plane = *placed.section;
                const Vector from{p.x - plane.origin.x, p.y - plane.origin.y, p.z - plane.origin.z};
                if (dotOf(from, plane.normal) > 1e-6) {
                    return false;
                }
            }
            const Point2D flat = kernel::projected(placed.frame, p);
            if (view.kind == ViewKind::Detail) {
                return lengthOf(flat - Point2D{view.detailX, view.detailY}) <= view.detailRadius;
            }
            return placed.mapping.shows(flat);
        };
        for (const Part& part : modelParts()) {
            for (const EdgeSummary& edge : part.edges) {
                const auto add = [&](const kernel::Point& p, DrawingPoint::Where where) {
                    const kernel::Point inModel = kernel::apply(part.placement, p);
                    if (keep(inModel)) {
                        sheet.snapPoints.push_back(
                            {view.id,
                             {part.body, part.path, edge.name, where},
                             placed.mapping(kernel::projected(placed.frame, inModel))});
                    }
                };
                if (edge.isCircle) {
                    add(edge.center, DrawingPoint::Where::Center);
                    const kernel::Point center = kernel::apply(part.placement, edge.center);
                    // Round only in a view along its axis.
                    const Vector axis = kernel::apply(part.placement, edge.axis);
                    const double facing =
                        std::abs(kernel::depthOf(placed.frame, {axis.x, axis.y, axis.z}));
                    if (keep(center) && facing > 1.0 - 1e-6) {
                        const double closed =
                            std::hypot(edge.start.x - edge.end.x, edge.start.y - edge.end.y) +
                            std::abs(edge.start.z - edge.end.z);
                        sheet.snapCircles.push_back(
                            {view.id,
                             {part.body, part.path, edge.name, DrawingPoint::Where::Center},
                             placed.mapping(kernel::projected(placed.frame, center)),
                             edge.radius * placed.mapping.scale,
                             closed < 1e-6});
                    }
                }
                // Where a whole circle starts is only where its seam happens to be.
                const bool closedCircle =
                    edge.isCircle &&
                    std::hypot(edge.start.x - edge.end.x, edge.start.y - edge.end.y) +
                            std::abs(edge.start.z - edge.end.z) <
                        1e-6;
                if (edge.isCircle && !closedCircle) {
                    add(edge.start, DrawingPoint::Where::Start);
                    add(edge.end, DrawingPoint::Where::End);
                }
                if (edge.isLine) {
                    const kernel::Point from = kernel::apply(part.placement, edge.start);
                    const kernel::Point to = kernel::apply(part.placement, edge.end);
                    const Point2D a = placed.mapping(kernel::projected(placed.frame, from));
                    const Point2D b = placed.mapping(kernel::projected(placed.frame, to));
                    // An edge seen end on is a point, and has no length to give; what shows
                    // there belongs to what it runs away from.
                    if (lengthOf(b - a) > 1e-6) {
                        add(edge.start, DrawingPoint::Where::Start);
                        add(edge.end, DrawingPoint::Where::End);
                        add(edge.middle, DrawingPoint::Where::Middle);
                        if (keep(from) && keep(to)) {
                            sheet.snapEdges.push_back(
                                {view.id,
                                 {part.body, part.path, edge.name, DrawingPoint::Where::Start},
                                 {part.body, part.path, edge.name, DrawingPoint::Where::End},
                                 a,
                                 b});
                        }
                    }
                }
            }
        }
    }

    void addSection(Sheet& sheet, const Placed& parent, const DrawingView& view,
                    const ViewBox& box) {
        // The cutting line across the parent, with arrows the way it is looked at.
        const double position = view.sectionPosition;
        const Mapping& map = parent.mapping;
        Point2D from;
        Point2D to;
        if (view.sectionVertical) {
            const double x = map({position, 0.0}).x;
            from = {x, box.bottom - 6.0};
            to = {x, box.top + 6.0};
        } else {
            const double y = map({0.0, position}).y;
            from = {box.left - 6.0, y};
            to = {box.right + 6.0, y};
        }
        sheet.strokes.push_back(lineOf(Pen::Center, from, to));
        Point2D looking = view.sectionVertical ? Point2D{-1.0, 0.0} : Point2D{0.0, 1.0};
        if (view.sectionFlipped) {
            looking = looking * -1.0;
        }
        for (const Point2D& end : {from, to}) {
            const Point2D tail = end - looking * 8.0;
            sheet.strokes.push_back(lineOf(Pen::Dimension, tail, end));
            addArrow(sheet, end, looking);
            addLabel(sheet, view.label, tail - looking * 1.0 + Point2D{0.0, -1.5}, 5.0,
                     Label::Align::Center, true);
        }
    }

    // An arrow beside the parent of an auxiliary view, the way the view looks, with its letter.
    static void addViewingArrow(Sheet& sheet, const ViewBox& parent, const DrawingView& view) {
        const double angle = view.auxiliaryAngle * pi / 180.0;
        const Point2D way{std::cos(angle), std::sin(angle)};
        const Point2D middle{(parent.left + parent.right) / 2.0,
                             (parent.bottom + parent.top) / 2.0};
        const double reach = std::abs(way.x) * (parent.right - parent.left) / 2.0 +
                             std::abs(way.y) * (parent.top - parent.bottom) / 2.0;
        const Point2D tip = middle + way * (reach + 4.0);
        const Point2D tail = tip + way * 10.0;
        sheet.strokes.push_back(lineOf(Pen::Dimension, tail, tip));
        addArrow(sheet, tip, way * -1.0);
        addLabel(sheet, view.label, tail + way * 4.0 + Point2D{0.0, -2.5}, 5.0,
                 Label::Align::Center, true);
    }

    Sheet build(const Drawing& drawing) {
        Sheet sheet;
        const SheetDimensions size = sheetDimensions(drawing.size);
        sheet.width = size.width;
        sheet.height = size.height;
        addFrameAndTitle(sheet, drawing);
        if (drawing.partsList) {
            addPartsList(sheet, document);
        }

        std::map<ObjectId, Placed> placedViews;
        std::map<ObjectId, ViewBox> boxes;
        // Parents first: a view taken from another draws on it.
        std::vector<std::pair<int, const DrawingView*>> byDepth;
        for (const DrawingView& view : drawing.views) {
            int depth = 0;
            for (const DrawingView* up = &view; up != nullptr && hasParent(*up) && depth < 9;
                 up = findView(drawing, up->parent)) {
                ++depth;
            }
            byDepth.emplace_back(depth, &view);
        }
        std::stable_sort(byDepth.begin(), byDepth.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<const DrawingView*> ordered;
        for (const auto& [depth, view] : byDepth) {
            ordered.push_back(view);
        }

        for (const DrawingView* viewPointer : ordered) {
            if (kernel::stopRequested()) {
                sheet.problems.push_back("It was stopped before all the views were drawn.");
                break;
            }
            const DrawingView& view = *viewPointer;
            use(explodeOf(drawing, view));
            modelParts();
            const auto frame = frameOf(drawing, view);
            if (!frame.has_value()) {
                sheet.problems.push_back("A view has lost the view it was taken from.");
                continue;
            }
            if (model().whole.isNull()) {
                sheet.problems.push_back("There is no body to show.");
                continue;
            }
            std::optional<Plane> section;
            const DrawingView* parent = findView(drawing, view.parent);
            if (view.kind == ViewKind::Section) {
                section = sectionPlane(*frameOf(drawing, *parent), *frame, view);
            } else if (view.kind == ViewKind::Detail) {
                // What the parent shows, cut as it is.
                if (parent->kind == ViewKind::Section) {
                    const DrawingView* grandparent = findView(drawing, parent->parent);
                    section = sectionPlane(*frameOf(drawing, *grandparent), *frame, *parent);
                }
            }
            const ViewLines* lines = nullptr;
            try {
                lines = &linesOf(*frame, section);
            } catch (const kernel::Error& error) {
                sheet.problems.push_back(view.kind == ViewKind::Section
                                             ? "Section " + view.label +
                                                   " does not pass through the model."
                                             : "A view could not be worked out: " + error.reason());
                continue;
            }
            Placed placed;
            placed.view = &view;
            placed.frame = *frame;
            placed.section = section;
            placed.mapping.scale = view.scale;
            placed.mapping.at = {view.x, view.y};
            placed.mapping.origin = view.kind == ViewKind::Detail
                                        ? Point2D{view.detailX, view.detailY}
                                        : lines->middle();
            // A detail shows a little of its parent, whole.
            if (view.kind != ViewKind::Detail) {
                placed.mapping.breaks = tidiedBreaks(view.breaks);
            }
            const Mapping& map = placed.mapping;

            addCurves(sheet, lines->projection.visible, Pen::Visible, map, view);
            if (view.kind == ViewKind::Isometric) {
                addCurves(sheet, lines->projection.smooth, Pen::Thin, map, view);
            } else {
                addCurves(sheet, lines->projection.smooth, Pen::Visible, map, view);
            }
            if (view.showHidden) {
                addCurves(sheet, lines->projection.hidden, Pen::Hidden, map, view);
            }
            addHatch(sheet, lines->regions, map, view);
            if (view.centerMarks && view.kind != ViewKind::Isometric) {
                addCenterMarks(sheet, lines->projection.visible, map, view);
            }

            ViewBox box;
            box.view = view.id;
            box.origin = map.origin;
            box.x = view.x;
            box.y = view.y;
            box.scale = view.scale;
            box.breaks = map.breaks;
            if (view.kind == ViewKind::Detail) {
                const double radius = view.detailRadius * view.scale;
                box.left = view.x - radius;
                box.right = view.x + radius;
                box.bottom = view.y - radius;
                box.top = view.y + radius;
                sheet.strokes.push_back(circleOf(Pen::Thin, {view.x, view.y}, radius));
            } else {
                const Point2D low = map({lines->left, lines->bottom});
                const Point2D high = map({lines->right, lines->top});
                box.left = low.x;
                box.bottom = low.y;
                box.right = high.x;
                box.top = high.y;
            }
            for (const ViewBreak& cut : map.breaks) {
                const double past = 3.0;
                for (const double edge : {cut.from, cut.to}) {
                    if (cut.vertical) {
                        const double x = map({edge, 0.0}).x;
                        addBreakLine(sheet, {x, box.bottom - past}, {x, box.top + past});
                    } else {
                        const double y = map({0.0, edge}).y;
                        addBreakLine(sheet, {box.left - past, y}, {box.right + past, y});
                    }
                }
            }

            if (view.kind == ViewKind::Section) {
                addLabel(sheet, "SECTION " + view.label + "-" + view.label,
                         {view.x, box.bottom - 8.0}, 4.0, Label::Align::Center, true);
                const auto parentPlaced = placedViews.find(view.parent);
                if (parentPlaced != placedViews.end()) {
                    addSection(sheet, parentPlaced->second, view, boxes[view.parent]);
                }
            } else if (view.kind == ViewKind::Auxiliary) {
                addLabel(sheet, "VIEW " + view.label, {view.x, box.bottom - 8.0}, 4.0,
                         Label::Align::Center, true);
                const auto parentBox = boxes.find(view.parent);
                if (parentBox != boxes.end()) {
                    addViewingArrow(sheet, parentBox->second, view);
                }
            } else if (view.kind == ViewKind::Detail) {
                addLabel(sheet, "DETAIL " + view.label + " (" + scaleText(view.scale) + ")",
                         {view.x, box.bottom - 8.0}, 4.0, Label::Align::Center, true);
                const auto parentPlaced = placedViews.find(view.parent);
                if (parentPlaced != placedViews.end()) {
                    const Mapping& onParent = parentPlaced->second.mapping;
                    const Point2D center = onParent({view.detailX, view.detailY});
                    const double radius = view.detailRadius * onParent.scale;
                    sheet.strokes.push_back(circleOf(Pen::Thin, center, radius));
                    addLabel(sheet, view.label,
                             center + Point2D{radius * 0.75 + 1.0, radius * 0.75 + 1.0}, 5.0,
                             Label::Align::Left, true);
                }
            }
            addSnaps(sheet, placed);
            boxes[view.id] = box;
            sheet.views.push_back(box);
            placedViews[view.id] = placed;
        }

        for (const DrawingDimension& dimension : drawing.dimensions) {
            const auto placed = placedViews.find(dimension.view);
            if (placed != placedViews.end()) {
                use(explodeOf(drawing, *placed->second.view));
            }
            if (placed == placedViews.end() || !addDimension(sheet, dimension, placed->second)) {
                sheet.lostDimensions.push_back(dimension.id);
                continue;
            }
        }
        if (!sheet.lostDimensions.empty()) {
            const std::size_t lost = sheet.lostDimensions.size();
            sheet.problems.push_back(
                lost == 1 ? "1 dimension has lost what it measures, and is not shown."
                          : std::to_string(lost) +
                                " dimensions have lost what they measure, and are not shown.");
        }
        for (const document::DrawingNote& note : drawing.notes) {
            if (note.symbol != document::SymbolKind::None) {
                addSymbol(sheet, note, placedViews);
                continue;
            }
            if (!note.balloon) {
                addLabel(sheet, note.text, {note.x, note.y}, note.height);
                sheet.notes.push_back({note.id, note.x, note.y,
                                       note.x + textWidth(note.text, note.height),
                                       note.y + note.height});
                continue;
            }
            sheet.notes.push_back({note.id, note.x - balloonRadius(note),
                                   note.y - balloonRadius(note), note.x + balloonRadius(note),
                                   note.y + balloonRadius(note)});
            const Point2D center{note.x, note.y};
            const double radius = balloonRadius(note);
            sheet.strokes.push_back(circleOf(Pen::Dimension, center, radius));
            addLabel(sheet, note.text, {note.x, note.y - note.height / 2.0}, note.height,
                     Label::Align::Center);
            // The leader, from the edge of the circle to a dot on the part.
            const auto placedView = placedViews.find(note.view);
            if (placedView == placedViews.end()) {
                continue;
            }
            const Point2D tip = placedView->second.mapping({note.leaderX, note.leaderY});
            const double dx = tip.x - center.x;
            const double dy = tip.y - center.y;
            const double length = std::hypot(dx, dy);
            if (length > radius) {
                const Point2D edge{center.x + dx / length * radius,
                                   center.y + dy / length * radius};
                sheet.strokes.push_back(lineOf(Pen::Dimension, edge, tip));
            }
            sheet.strokes.push_back(circleOf(Pen::Dimension, tip, 0.5));
        }
        return sheet;
    }

    static void addSymbol(Sheet& sheet, const document::DrawingNote& note,
                          const std::map<ObjectId, Placed>& placedViews) {
        SymbolPen pen{sheet, {}};
        switch (note.symbol) {
        case document::SymbolKind::FeatureControl:
            drawFeatureControl(pen, note);
            break;
        case document::SymbolKind::Datum:
            drawDatum(pen, note);
            break;
        case document::SymbolKind::SurfaceFinish:
            drawSurfaceFinish(pen, note);
            break;
        case document::SymbolKind::Weld:
            drawWeld(pen, note);
            break;
        case document::SymbolKind::None:
            return;
        }
        const Extent drawn = pen.extent;
        sheet.notes.push_back({note.id, drawn.left, drawn.bottom, drawn.right, drawn.top});
        const auto view = placedViews.find(note.view);
        if (view != placedViews.end()) {
            drawSymbolLeader(pen, note, drawn, view->second.mapping({note.leaderX, note.leaderY}));
        } else if (note.symbol == document::SymbolKind::Datum) {
            // On its own, it stands on a triangle under its box.
            drawSymbolLeader(pen, note, drawn, {note.x, drawn.bottom - 2.0 * note.height});
        }
    }

    bool addDimension(Sheet& sheet, const DrawingDimension& dimension, const Placed& placed) {
        if (dimension.kind == DimensionKind::Radius || dimension.kind == DimensionKind::Diameter) {
            return addRoundDimension(sheet, dimension, placed);
        }
        const auto first = pointOf(dimension.first);
        const auto second = pointOf(dimension.second);
        if (!first.has_value() || !second.has_value()) {
            return false;
        }
        const Point2D a3 = kernel::projected(placed.frame, *first);
        const Point2D b3 = kernel::projected(placed.frame, *second);
        const Point2D a = placed.mapping(a3);
        const Point2D b = placed.mapping(b3);

        Point2D along{1.0, 0.0};
        if (dimension.kind == DimensionKind::Vertical) {
            along = {0.0, 1.0};
        } else if (dimension.kind == DimensionKind::Aligned) {
            const double length = lengthOf(b - a);
            if (length < 1e-9) {
                return false;
            }
            along = (b - a) * (1.0 / length);
        }
        const Point2D across{-along.y, along.x};
        const double side = dimension.offset >= 0.0 ? 1.0 : -1.0;
        const double start = side > 0.0 ? std::max(dotOf(a, across), dotOf(b, across))
                                        : std::min(dotOf(a, across), dotOf(b, across));
        const double level = start + dimension.offset;
        const Point2D lineA = a + across * (level - dotOf(a, across));
        const Point2D lineB = b + across * (level - dotOf(b, across));
        const double value = std::abs(dotOf(b3 - a3, along));

        sheet.strokes.push_back(lineOf(Pen::Dimension, a + across * (side * extensionGap),
                                       lineA + across * (side * extensionPast)));
        sheet.strokes.push_back(lineOf(Pen::Dimension, b + across * (side * extensionGap),
                                       lineB + across * (side * extensionPast)));
        sheet.strokes.push_back(lineOf(Pen::Dimension, lineA, lineB));
        const Point2D between = lineB - lineA;
        if (lengthOf(between) > arrowLength * 2.5) {
            addArrow(sheet, lineA, between * -1.0);
            addArrow(sheet, lineB, between);
        } else {
            // No room inside: the arrows point in from outside.
            addArrow(sheet, lineA, between);
            addArrow(sheet, lineB, between * -1.0);
        }

        double angle = std::atan2(along.y, along.x);
        Point2D lift = across;
        if (angle > pi / 2.0 + 1e-9 || angle <= -pi / 2.0 + 1e-9) {
            angle += angle > 0.0 ? -pi : pi;
            lift = lift * -1.0;
        }
        const Point2D textAt = (lineA + lineB) * 0.5 + lift * 1.0;
        std::string text = lengthText(value) + dimension.suffix;
        addLabel(sheet, text, textAt, textHeight, Label::Align::Center, false, angle);
        sheet.dimensions.push_back({dimension.id, value, std::move(text), textAt});
        return true;
    }

    bool addRoundDimension(Sheet& sheet, const DrawingDimension& dimension, const Placed& placed) {
        kernel::Placement placement;
        const auto edge = edgeOf(dimension.first, placement);
        if (!edge.has_value() || !edge->isCircle) {
            return false;
        }
        const Point2D center =
            placed.mapping(kernel::projected(placed.frame, kernel::apply(placement, edge->center)));
        const double radius = edge->radius * placed.mapping.scale;
        const Point2D out{std::sqrt(0.5), std::sqrt(0.5)};
        const Point2D rim = center + out * radius;
        const Point2D end = rim + out * std::max(dimension.offset, 4.0);
        const Point2D shelf = end + Point2D{8.0, 0.0};
        sheet.strokes.push_back(lineOf(Pen::Dimension, rim, end));
        sheet.strokes.push_back(lineOf(Pen::Dimension, end, shelf));
        addArrow(sheet, rim, out * -1.0);

        const bool diameter = dimension.kind == DimensionKind::Diameter;
        const double value = diameter ? edge->radius * 2.0 : edge->radius;
        std::string text = std::string(diameter ? "Ø" : "R") + lengthText(value) + dimension.suffix;
        const Point2D textAt = end + Point2D{0.5, 1.0};
        addLabel(sheet, text, textAt, textHeight);
        sheet.dimensions.push_back({dimension.id, value, std::move(text), textAt});
        return true;
    }
};

SheetBuilder::SheetBuilder(const document::Document& document)
    : m_impl(std::make_unique<Impl>(document)) {}

SheetBuilder::~SheetBuilder() = default;

Sheet SheetBuilder::build(const Drawing& drawing) {
    return m_impl->build(drawing);
}

void SheetBuilder::invalidate() {
    m_impl->forget();
}

void addStandardViews(document::Document& document, Drawing& drawing) {
    std::vector<kernel::Shape> shapes;
    for (const document::Instance& instance : document.instances()) {
        if (!instance.visible) {
            continue;
        }
        for (const document::Body& body : document.bodies()) {
            if (body.component == instance.component && !body.shape.isNull() && body.visible) {
                shapes.push_back(kernel::placed(body.shape, instance.placement));
            }
        }
    }
    const auto bounds = kernel::boundingBox(kernel::makeCompound(shapes));
    if (!bounds.has_value()) {
        return;
    }
    const double dx = bounds->max.x - bounds->min.x;
    const double dy = bounds->max.y - bounds->min.y;
    const double dz = bounds->max.z - bounds->min.z;

    const SheetDimensions size = sheetDimensions(drawing.size);
    const double gap = 25.0;
    const double left = margin + 10.0;
    const double bottom = margin + titleHeight + 12.0;
    const double right = size.width - margin - 10.0;
    const double top = size.height - margin - 10.0;
    // Two views across and two up, and to their side a third of the room for the isometric one.
    const double roomWidth = (right - left - gap) * 0.68;
    const double roomHeight = top - bottom - gap;
    const double scale = fittingScale(dx + dy, dz + dy, roomWidth, roomHeight);

    const double frontWidth = dx * scale;
    const double frontHeight = dz * scale;
    const double depth = dy * scale;
    const bool firstAngle = drawing.standard == DrawingStandard::Iso;

    const auto add = [&](ViewKind kind, double x, double y) {
        DrawingView view;
        view.id = document.newId();
        view.kind = kind;
        view.scale = scale;
        view.x = x;
        view.y = y;
        drawing.views.push_back(view);
    };
    double frontX = 0.0;
    double frontY = 0.0;
    if (firstAngle) {
        // The view from above goes below, and the view from the right to the left.
        frontX = left + depth + gap + frontWidth / 2.0;
        frontY = bottom + depth + gap + frontHeight / 2.0;
        add(ViewKind::Front, frontX, frontY);
        add(ViewKind::Top, frontX, bottom + depth / 2.0);
        add(ViewKind::Right, left + depth / 2.0, frontY);
    } else {
        // The view from above goes above, and the view from the right to the right.
        frontX = left + frontWidth / 2.0;
        frontY = bottom + frontHeight / 2.0;
        add(ViewKind::Front, frontX, frontY);
        add(ViewKind::Top, frontX, bottom + frontHeight + gap + depth / 2.0);
        add(ViewKind::Right, left + frontWidth + gap + depth / 2.0, frontY);
    }

    // The isometric view in what room is left, at the upper right.
    const double used =
        firstAngle ? left + depth + gap + frontWidth : left + frontWidth + gap + depth;
    const double isoRoomWidth = right - used - gap / 2.0;
    const double isoWidth = (dx + dy) * std::sqrt(0.5);
    const double isoHeight = (dx + dy) * std::sqrt(1.0 / 6.0) + dz * std::sqrt(2.0 / 3.0);
    if (isoRoomWidth > 20.0) {
        const double isoScale =
            std::min(scale, fittingScale(isoWidth, isoHeight, isoRoomWidth, (top - bottom) * 0.75));
        DrawingView view;
        view.id = document.newId();
        view.kind = ViewKind::Isometric;
        view.scale = isoScale;
        view.x = right - isoRoomWidth / 2.0;
        view.y = top - isoHeight * isoScale / 2.0 - 4.0;
        view.showHidden = false;
        view.centerMarks = false;
        drawing.views.push_back(view);
    }
}

} // namespace lcad::drawing
