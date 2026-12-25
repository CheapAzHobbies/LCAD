// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/kernel/Error.h>
#include <lcad/kernel/Modeling.h>

#include <lcad/kernel/occt/Guard.h>
#include <lcad/kernel/occt/ShapeAccess.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom2dConvert.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_Plane.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>

#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <stdexcept>
#include <vector>

namespace lcad::kernel {

namespace {

constexpr double pi = 3.14159265358979323846;
// Normals closer than this, in radians, meet smoothly.
constexpr double smoothAngle = 1e-3;
constexpr double lengthTolerance = 1e-6;

const char* const operation = "unfold";

// The normal of a face at (u, v), pointing out of the solid.
gp_Dir normalAt(const TopoDS_Face& face, double u, double v) {
    const BRepAdaptor_Surface surface(face);
    gp_Pnt p;
    gp_Vec du;
    gp_Vec dv;
    surface.D1(u, v, p, du, dv);
    gp_Vec n = du.Crossed(dv);
    if (n.Magnitude() < 1e-12) {
        throw Error(operation, "a face has no normal where it was needed");
    }
    if (face.Orientation() == TopAbs_REVERSED) {
        n.Reverse();
    }
    return {n};
}

// Where the middle of an edge is on a face, in the face's parameters.
gp_Pnt2d middleOn(const TopoDS_Edge& edge, const TopoDS_Face& face) {
    double first = 0.0;
    double last = 0.0;
    const Handle(Geom2d_Curve) curve = BRep_Tool::CurveOnSurface(edge, face, first, last);
    if (curve.IsNull()) {
        throw Error(operation, "an edge does not lie on its face");
    }
    return curve->Value((first + last) / 2.0);
}

gp_Pnt middleOf(const TopoDS_Edge& edge) {
    const BRepAdaptor_Curve curve(edge);
    return curve.Value((curve.FirstParameter() + curve.LastParameter()) / 2.0);
}

// Whether two faces go on smoothly from one to the other across their edge.
bool smooth(const TopoDS_Edge& edge, const TopoDS_Face& a, const TopoDS_Face& b) {
    if (BRep_Tool::Degenerated(edge)) {
        return false;
    }
    const gp_Pnt2d onA = middleOn(edge, a);
    const gp_Pnt2d onB = middleOn(edge, b);
    return normalAt(a, onA.X(), onA.Y()).Angle(normalAt(b, onB.X(), onB.Y())) < smoothAngle;
}

// A point inside a face, in its parameters.
gp_Pnt2d insideOf(const TopoDS_Face& face) {
    double u0 = 0.0;
    double u1 = 0.0;
    double v0 = 0.0;
    double v1 = 0.0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    for (int n = 2; n <= 64; n *= 2) {
        for (int i = 1; i < n; ++i) {
            for (int j = 1; j < n; ++j) {
                const gp_Pnt2d at(u0 + (u1 - u0) * i / n, v0 + (v1 - v0) * j / n);
                if (BRepClass_FaceClassifier(face, at, 1e-7).State() == TopAbs_IN) {
                    return at;
                }
            }
        }
    }
    throw Error(operation, "a face has no inside to start from");
}

// How far it is through the solid from a face, straight in.
double thicknessFrom(const TopoDS_Shape& solid, const TopoDS_Face& face) {
    const gp_Pnt2d at = insideOf(face);
    const gp_Pnt p = BRepAdaptor_Surface(face).Value(at.X(), at.Y());
    const gp_Dir in = normalAt(face, at.X(), at.Y()).Reversed();
    IntCurvesFace_ShapeIntersector hits;
    hits.Load(solid, 1e-7);
    hits.Perform(gp_Lin(p, in), 1e-6, 1e9);
    double nearest = std::numeric_limits<double>::infinity();
    for (int i = 1; i <= hits.NbPnt(); ++i) {
        if (hits.WParameter(i) > 1e-6) {
            nearest = std::min(nearest, hits.WParameter(i));
        }
    }
    if (!std::isfinite(nearest)) {
        throw Error(operation, "the sheet's thickness could not be found from that face");
    }
    return nearest;
}

// Bend faces about one axis that open out together, from where they start.
struct Bend {
    // Where the faces before the bend go when laid flat.
    gp_Trsf before;
    gp_Ax1 axis;
    // Of the side being laid flat.
    double radius = 0.0;
    double neutral = 0.0;
    // From the axis to where the bend starts, and the way it turns from there.
    gp_Dir start;
    gp_Dir turn;
    // How far round and along the axis its faces reach.
    double least = std::numeric_limits<double>::infinity();
    double most = -std::numeric_limits<double>::infinity();
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -std::numeric_limits<double>::infinity();

    // The point of the bend `angle` round it and `along` its axis.
    [[nodiscard]] gp_Pnt pointAt(double angle, double along) const {
        return axis.Location()
            .Translated(gp_Vec(axis.Direction()) * along)
            .Translated((gp_Vec(start) * std::cos(angle) + gp_Vec(turn) * std::sin(angle)) *
                        radius);
    }

    // How far round the bend a point on it is, from where it starts.
    [[nodiscard]] double angleOf(const gp_Pnt& p) const {
        gp_Vec relative(axis.Location(), p);
        relative -= gp_Vec(axis.Direction()) * relative.Dot(gp_Vec(axis.Direction()));
        double angle = std::atan2(relative.Dot(gp_Vec(turn)), relative.Dot(gp_Vec(start)));
        if (angle < -1e-6) {
            angle += 2.0 * pi;
        }
        return std::max(angle, 0.0);
    }

    // Where a point on the bend goes when laid flat.
    [[nodiscard]] gp_Pnt laid(const gp_Pnt& p) const {
        const double along = gp_Vec(axis.Location(), p).Dot(gp_Vec(axis.Direction()));
        const gp_Pnt onStart = axis.Location()
                                   .Translated(gp_Vec(start) * radius)
                                   .Translated(gp_Vec(axis.Direction()) * along)
                                   .Translated(gp_Vec(turn) * (neutral * angleOf(p)));
        return onStart.Transformed(before);
    }

    // Where the faces go that the bend reaches `angle` round to.
    [[nodiscard]] gp_Trsf after(double angle) const {
        // Turned back about the axis onto where the bend starts...
        const double sense =
            gp_Vec(axis.Direction()).Crossed(gp_Vec(start)).Dot(gp_Vec(turn)) > 0.0 ? -1.0 : 1.0;
        gp_Trsf back;
        back.SetRotation(axis, sense * angle);
        // ...then moved on by the length of the neutral layer.
        gp_Trsf on;
        on.SetTranslation(gp_Vec(turn) * (neutral * angle));
        return before * on * back;
    }
};

struct Unfolded {
    SheetFacts facts;
    std::vector<TopoDS_Shape> faces;
    // Across the middle of each bend, laid flat.
    std::vector<std::pair<gp_Pnt, gp_Pnt>> bendLines;
};

class Unfolder {
public:
    Unfolder(const TopoDS_Shape& solid, int face, double kFactor, bool lay)
        : m_solid(solid), m_kFactor(kFactor), m_lay(lay) {
        TopExp::MapShapes(solid, TopAbs_FACE, m_faces);
        TopExp::MapShapesAndAncestors(solid, TopAbs_EDGE, TopAbs_FACE, m_edgeFaces);
        if (face < 0 || face >= m_faces.Extent()) {
            throw std::out_of_range("unfold: there is no face " + std::to_string(face));
        }
        m_start = TopoDS::Face(m_faces.FindKey(face + 1));
        const BRepAdaptor_Surface surface(m_start);
        if (surface.GetType() != GeomAbs_Plane) {
            throw Error(operation, "the face it stays on has to be flat");
        }
        const gp_Pnt2d inside = insideOf(m_start);
        m_normal = normalAt(m_start, inside.X(), inside.Y());
        const gp_Pln plane = surface.Plane();
        m_plane = new Geom_Plane(gp_Ax3(plane.Location(), m_normal, plane.XAxis().Direction()));
        m_result.facts.thickness = thicknessFrom(solid, m_start);
    }

    // Of the face that stays, out of the solid.
    [[nodiscard]] const gp_Dir& normal() const { return m_normal; }

    Unfolded run() {
        std::deque<int> waiting;
        const int first = m_faces.FindIndex(m_start);
        m_flat.emplace(first, gp_Trsf());
        waiting.push_back(first);
        while (!waiting.empty()) {
            const int index = waiting.front();
            waiting.pop_front();
            const TopoDS_Face face = TopoDS::Face(m_faces.FindKey(index));
            layOut(face, index);
            for (TopExp_Explorer edges(face, TopAbs_EDGE); edges.More(); edges.Next()) {
                const TopoDS_Edge& edge = TopoDS::Edge(edges.Current());
                for (const TopoDS_Shape& neighbor : m_edgeFaces.FindFromKey(edge)) {
                    const int next = m_faces.FindIndex(neighbor);
                    if (next == index || m_flat.count(next) != 0 || m_bendOf.count(next) != 0 ||
                        !smooth(edge, face, TopoDS::Face(neighbor))) {
                        continue;
                    }
                    reach(index, edge, TopoDS::Face(neighbor), next);
                    waiting.push_back(next);
                }
            }
        }
        m_result.facts.bends = static_cast<int>(m_bends.size());
        for (const Bend& bend : m_bends) {
            if (bend.least < bend.most && bend.lowest < bend.highest) {
                const double middle = (bend.least + bend.most) / 2.0;
                m_result.bendLines.emplace_back(bend.laid(bend.pointAt(middle, bend.lowest)),
                                                bend.laid(bend.pointAt(middle, bend.highest)));
            }
        }
        return m_result;
    }

private:
    // Where the faces go that lie past `edge` of a face laid out already.
    [[nodiscard]] gp_Trsf placeBeyond(int index, const TopoDS_Edge& edge) const {
        if (const auto flat = m_flat.find(index); flat != m_flat.end()) {
            return flat->second;
        }
        const Bend& bend = m_bends[m_bendOf.at(index)];
        return bend.after(bend.angleOf(middleOf(edge)));
    }

    // Takes in a face that goes on smoothly from one laid out already, across `edge`.
    void reach(int fromIndex, const TopoDS_Edge& edge, const TopoDS_Face& face, int index) {
        const BRepAdaptor_Surface surface(face);
        if (surface.GetType() == GeomAbs_Plane) {
            m_flat.emplace(index, placeBeyond(fromIndex, edge));
            return;
        }
        if (surface.GetType() != GeomAbs_Cylinder) {
            throw Error(operation, "a face that goes on smoothly from the sheet is neither flat "
                                   "nor a round bend");
        }
        const gp_Cylinder cylinder = surface.Cylinder();
        // Another face of the same bend goes on with it.
        if (const auto bent = m_bendOf.find(fromIndex); bent != m_bendOf.end()) {
            const Bend& bend = m_bends[bent->second];
            if (bend.axis.IsCoaxial(cylinder.Axis(), 1e-6, lengthTolerance) &&
                std::abs(bend.radius - cylinder.Radius()) < lengthTolerance) {
                m_bendOf.emplace(index, bent->second);
                return;
            }
        }
        const BRepAdaptor_Curve line(edge);
        if (line.GetType() != GeomAbs_Line ||
            !line.Line().Direction().IsParallel(cylinder.Axis().Direction(), 1e-6)) {
            throw Error(operation, "a bend does not start along a straight edge");
        }
        Bend bend;
        bend.before = placeBeyond(fromIndex, edge);
        bend.axis = cylinder.Axis();
        bend.radius = cylinder.Radius();
        const gp_Dir along = bend.axis.Direction();
        const auto radial = [&](const gp_Pnt& p) {
            gp_Vec relative(bend.axis.Location(), p);
            relative -= gp_Vec(along) * relative.Dot(gp_Vec(along));
            return gp_Dir(relative);
        };
        bend.start = radial(middleOf(edge));
        // It turns toward the middle of the face.
        double u0 = 0.0;
        double u1 = 0.0;
        double v0 = 0.0;
        double v1 = 0.0;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        const double uMiddle = (u0 + u1) / 2.0;
        const double vMiddle = (v0 + v1) / 2.0;
        const gp_Dir middle = radial(surface.Value(uMiddle, vMiddle));
        const gp_Dir across = along.Crossed(bend.start);
        bend.turn = gp_Vec(across).Dot(gp_Vec(middle)) >= 0.0 ? across : across.Reversed();
        // The side laid flat is inside the bend where its normal points to the axis.
        const bool outside = gp_Vec(normalAt(face, uMiddle, vMiddle)).Dot(gp_Vec(middle)) > 0.0;
        const double thickness = m_result.facts.thickness;
        const double inner = outside ? bend.radius - thickness : bend.radius;
        if (inner < -lengthTolerance) {
            throw Error(operation, "a bend is tighter than the sheet is thick");
        }
        bend.neutral = std::max(inner, 0.0) + m_kFactor * thickness;
        if (m_bends.empty() || inner < m_result.facts.innerRadius) {
            m_result.facts.innerRadius = std::max(inner, 0.0);
        }
        m_bendOf.emplace(index, static_cast<int>(m_bends.size()));
        m_bends.push_back(bend);
    }

    void layOut(const TopoDS_Face& face, int index) {
        if (!m_lay) {
            return;
        }
        if (const auto flat = m_flat.find(index); flat != m_flat.end()) {
            m_result.faces.push_back(BRepBuilderAPI_Transform(face, flat->second, true).Shape());
            return;
        }
        Bend& bend = m_bends[m_bendOf.at(index)];
        // How far the face reaches, round the bend and along it.
        const BRepAdaptor_Surface surface(face);
        double u0 = 0.0;
        double u1 = 0.0;
        double v0 = 0.0;
        double v1 = 0.0;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        for (const double u : {u0, u1}) {
            for (const double v : {v0, v1}) {
                const gp_Pnt p = surface.Value(u, v);
                const double angle = bend.angleOf(p);
                const double along =
                    gp_Vec(bend.axis.Location(), p).Dot(gp_Vec(bend.axis.Direction()));
                bend.least = std::min(bend.least, angle);
                bend.most = std::max(bend.most, angle);
                bend.lowest = std::min(bend.lowest, along);
                bend.highest = std::max(bend.highest, along);
            }
        }
        m_result.faces.push_back(laidBend(face, bend));
    }

    // A bend face opened out flat: its outline, curve by curve, carried from the cylinder's
    // parameters to the plane, which for a cylinder is a matter of scaling and moving.
    TopoDS_Face laidBend(const TopoDS_Face& face, const Bend& bend) const {
        const BRepAdaptor_Surface surface(face);
        const gp_Ax3 frame = m_plane->Position();
        const auto flat = [&](double u, double v) {
            const gp_Vec offset(frame.Location(), bend.laid(surface.Value(u, v)));
            return gp_XY(offset.Dot(gp_Vec(frame.XDirection())),
                         offset.Dot(gp_Vec(frame.YDirection())));
        };
        double u0 = 0.0;
        double u1 = 0.0;
        double v0 = 0.0;
        double v1 = 0.0;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        const double uc = (u0 + u1) / 2.0;
        const double vc = (v0 + v1) / 2.0;
        const double hu = std::max((u1 - u0) / 2.0, 1e-6);
        const double hv = std::max((v1 - v0) / 2.0, 1e-6);
        const gp_XY base = flat(uc, vc);
        const gp_XY perU = (flat(uc + hu, vc) - base) / hu;
        const gp_XY perV = (flat(uc, vc + hv) - base) / hv;
        const auto carry = [&](const gp_Pnt2d& uv) {
            return gp_Pnt2d(base + perU * (uv.X() - uc) + perV * (uv.Y() - vc));
        };

        const TopoDS_Wire outer = BRepTools::OuterWire(face);
        TopoDS_Wire flatOuter;
        std::vector<TopoDS_Wire> holes;
        for (TopExp_Explorer wires(face, TopAbs_WIRE); wires.More(); wires.Next()) {
            const TopoDS_Wire& wire = TopoDS::Wire(wires.Current());
            Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
            for (TopExp_Explorer explorer(wire, TopAbs_EDGE); explorer.More(); explorer.Next()) {
                const TopoDS_Edge& edge = TopoDS::Edge(explorer.Current());
                if (BRep_Tool::Degenerated(edge)) {
                    continue;
                }
                double first = 0.0;
                double last = 0.0;
                const Handle(Geom2d_Curve) curve =
                    BRep_Tool::CurveOnSurface(edge, face, first, last);
                if (curve.IsNull()) {
                    throw Error(operation, "an edge of a bend does not lie on it");
                }
                Handle(Geom2d_BSplineCurve) spline =
                    Geom2dConvert::CurveToBSplineCurve(new Geom2d_TrimmedCurve(curve, first, last));
                for (int i = 1; i <= spline->NbPoles(); ++i) {
                    spline->SetPole(i, carry(spline->Pole(i)));
                }
                BRepBuilderAPI_MakeEdge make(spline, m_plane);
                if (!make.IsDone()) {
                    throw Error(operation, "an edge of a bend could not be laid flat");
                }
                TopoDS_Edge laid = make.Edge();
                BRepLib::BuildCurves3d(laid, 1e-7);
                edges->Append(laid);
            }
            Handle(TopTools_HSequenceOfShape) joined;
            ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-5, Standard_False, joined);
            if (joined.IsNull() || joined->Length() != 1) {
                throw Error(operation, "the outline of a bend does not close when laid flat");
            }
            const TopoDS_Wire laid = TopoDS::Wire(joined->Value(1));
            if (wire.IsSame(outer)) {
                flatOuter = laid;
            } else {
                holes.push_back(laid);
            }
        }
        if (flatOuter.IsNull()) {
            throw Error(operation, "a bend has no outline");
        }
        // The outline goes round counter-clockwise, as seen from the side the plane faces, and
        // the holes the other way: then a point far off is outside the one and inside the others.
        const auto turned = [this](TopoDS_Wire wire, bool outline) {
            const TopoDS_Face alone = BRepBuilderAPI_MakeFace(m_plane, wire, true).Face();
            const bool farInside =
                BRepTopAdaptor_FClass2d(alone, 1e-7).PerformInfinitePoint() == TopAbs_IN;
            if (farInside == outline) {
                wire.Reverse();
            }
            return wire;
        };
        BRepBuilderAPI_MakeFace make(m_plane, turned(flatOuter, true), true);
        for (const TopoDS_Wire& hole : holes) {
            make.Add(turned(hole, false));
        }
        if (!make.IsDone()) {
            throw Error(operation, "a bend could not be laid flat");
        }
        ShapeFix_Face fix(make.Face());
        fix.Perform();
        return fix.Face();
    }

    TopoDS_Shape m_solid;
    double m_kFactor;
    bool m_lay;
    TopTools_IndexedMapOfShape m_faces;
    TopTools_IndexedDataMapOfShapeListOfShape m_edgeFaces;
    TopoDS_Face m_start;
    gp_Dir m_normal;
    Handle(Geom_Plane) m_plane;
    std::map<int, gp_Trsf> m_flat;
    std::map<int, int> m_bendOf;
    std::vector<Bend> m_bends;
    Unfolded m_result;
};

// The flange on one edge of a sheet, as a solid of its own that meets the sheet's edge face.
TopoDS_Shape flangeOn(const TopoDS_Shape& solid,
                      const TopTools_IndexedDataMapOfShapeListOfShape& edgeFaces,
                      const TopoDS_Edge& edge, double length, double angle, double radius,
                      bool flip) {
    const char* const what = "edge flange";
    const BRepAdaptor_Curve curve(edge);
    if (curve.GetType() != GeomAbs_Line) {
        throw Error(what, "a flange goes on a straight edge");
    }
    const gp_Pnt start = curve.Value(curve.FirstParameter());
    const gp_Pnt end = curve.Value(curve.LastParameter());
    std::vector<TopoDS_Face> faces;
    for (const TopoDS_Shape& face : edgeFaces.FindFromKey(edge)) {
        faces.push_back(TopoDS::Face(face));
    }
    if (faces.size() != 2 || BRepAdaptor_Surface(faces[0]).GetType() != GeomAbs_Plane ||
        BRepAdaptor_Surface(faces[1]).GetType() != GeomAbs_Plane) {
        throw Error(what, "a flange goes on an edge between two flat faces");
    }
    std::vector<gp_Dir> normals;
    for (const TopoDS_Face& face : faces) {
        const gp_Pnt2d at = middleOn(edge, face);
        normals.push_back(normalAt(face, at.X(), at.Y()));
    }
    if (std::abs(normals[0].Dot(normals[1])) > 1e-6) {
        throw Error(what, "a flange goes on an edge where the sheet's face meets its edge face "
                          "square");
    }
    // The sheet's face is the one it is thin from; the other is the face across its thickness.
    const double through0 = thicknessFrom(solid, faces[0]);
    const double through1 = thicknessFrom(solid, faces[1]);
    const bool firstIsFace = through0 <= through1;
    const double thickness = firstIsFace ? through0 : through1;
    const gp_Dir up = firstIsFace ? normals[0] : normals[1];
    const gp_Dir out = firstIsFace ? normals[1] : normals[0];

    // In the plane square to the edge where it starts: x out from the edge face, y toward the
    // side it bends to, the inside of the bend.
    const gp_Dir toward = flip ? up.Reversed() : up;
    const double inside = flip ? thickness : 0.0;
    const double outside = flip ? 0.0 : -thickness;
    const auto at = [&](double x, double y) {
        return start.Translated(gp_Vec(out) * x + gp_Vec(toward) * y);
    };
    const double cy = inside + radius;
    const auto round = [&](double r, double phi) {
        return at(r * std::cos(phi), cy + r * std::sin(phi));
    };
    const double from = -pi / 2.0;
    const double to = from + angle;
    const double middle = from + angle / 2.0;
    const gp_Vec on = (gp_Vec(out) * -std::sin(to) + gp_Vec(toward) * std::cos(to)) * length;
    const gp_Pnt innerStart = at(0.0, inside);
    const gp_Pnt innerEnd = round(radius, to);
    const gp_Pnt outerStart = at(0.0, outside);
    const gp_Pnt outerEnd = round(radius + thickness, to);

    BRepBuilderAPI_MakeWire wire;
    if (radius > lengthTolerance) {
        wire.Add(BRepBuilderAPI_MakeEdge(
                     GC_MakeArcOfCircle(innerStart, round(radius, middle), innerEnd).Value())
                     .Edge());
    }
    wire.Add(BRepBuilderAPI_MakeEdge(innerEnd, innerEnd.Translated(on)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(innerEnd.Translated(on), outerEnd.Translated(on)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(outerEnd.Translated(on), outerEnd).Edge());
    wire.Add(
        BRepBuilderAPI_MakeEdge(
            GC_MakeArcOfCircle(outerEnd, round(radius + thickness, middle), outerStart).Value())
            .Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(outerStart, innerStart).Edge());
    if (!wire.IsDone()) {
        throw Error(what, "the flange's outline did not close");
    }
    BRepBuilderAPI_MakeFace section(wire.Wire(), true);
    if (!section.IsDone()) {
        throw Error(what, "the flange's outline is not flat");
    }
    BRepPrimAPI_MakePrism prism(section.Face(), gp_Vec(start, end));
    if (!prism.IsDone()) {
        throw Error(what, "the flange could not be made along the edge");
    }
    return prism.Shape();
}

const TopoDS_Shape& sheetSolid(const NamedShape& sheet) {
    const TopoDS_Shape& shape = occt::unwrap(sheet.shape);
    if (shape.IsNull() || !TopExp_Explorer(shape, TopAbs_SOLID).More()) {
        throw Error(operation, "only a solid can be unfolded");
    }
    return shape;
}

} // namespace

SheetFacts sheetFacts(const NamedShape& sheet, int face) {
    return occt::guarded("unfold",
                         [&] { return Unfolder(sheetSolid(sheet), face, 0.5, false).run().facts; });
}

NamedShape edgeFlanges(const NamedShape& sheet, const std::vector<int>& edges, double length,
                       double angle, double radius, bool flip, const std::string& tag) {
    if (!std::isfinite(length) || length <= lengthTolerance) {
        throw std::invalid_argument("edgeFlanges: the length has to be more than zero");
    }
    if (!std::isfinite(angle) || angle <= 1e-6 || angle > pi + 1e-9) {
        throw std::invalid_argument("edgeFlanges: the angle has to be more than 0 and no more "
                                    "than 180 degrees");
    }
    if (!std::isfinite(radius) || radius < 0.0) {
        throw std::invalid_argument("edgeFlanges: the bend radius cannot be less than zero");
    }
    // Folded right back, it needs room inside the bend, or it lies on the sheet.
    if (angle > pi - 1e-6 && radius <= lengthTolerance) {
        throw std::invalid_argument("edgeFlanges: folded right back, a flange needs a bend "
                                    "radius");
    }
    if (edges.empty()) {
        throw std::invalid_argument("edgeFlanges: there are no edges");
    }
    const TopoDS_Shape& solid = occt::unwrap(sheet.shape);
    if (solid.IsNull() || !TopExp_Explorer(solid, TopAbs_SOLID).More()) {
        throw Error("edge flange", "only a solid sheet takes a flange");
    }
    std::vector<TopoDS_Shape> flanges = occt::guarded("edge flange", [&] {
        TopTools_IndexedMapOfShape all;
        TopExp::MapShapes(solid, TopAbs_EDGE, all);
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
        TopExp::MapShapesAndAncestors(solid, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
        std::vector<TopoDS_Shape> made;
        for (const int index : edges) {
            if (index < 0 || index >= all.Extent()) {
                throw std::out_of_range("edgeFlanges: there is no edge " + std::to_string(index));
            }
            made.push_back(flangeOn(solid, edgeFaces, TopoDS::Edge(all.FindKey(index + 1)), length,
                                    angle, radius, flip));
        }
        return made;
    });
    // Each from the sheet as it was, then joined on in turn.
    NamedShape result = sheet;
    for (std::size_t i = 0; i < flanges.size(); ++i) {
        result = combine(
            result,
            nameFaces(occt::wrap(flanges[i]), tag + "/flange/" + std::to_string(i + 1) + "/"),
            Combination::Join);
    }
    return result;
}

NamedShape unfold(const NamedShape& sheet, int face, double kFactor, const std::string& tag,
                  bool bendLines) {
    if (!std::isfinite(kFactor) || kFactor < 0.0 || kFactor > 1.0) {
        throw std::invalid_argument("unfold: the K factor has to be from 0 to 1");
    }
    return occt::guarded("unfold", [&] {
        Unfolder unfolder(sheetSolid(sheet), face, kFactor, true);
        const Unfolded laid = unfolder.run();
        TopoDS_Shape flat = laid.faces.front();
        if (laid.faces.size() > 1) {
            TopTools_ListOfShape arguments;
            TopTools_ListOfShape tools;
            arguments.Append(laid.faces.front());
            for (std::size_t i = 1; i < laid.faces.size(); ++i) {
                tools.Append(laid.faces[i]);
            }
            BRepAlgoAPI_Fuse fuse;
            fuse.SetArguments(arguments);
            fuse.SetTools(tools);
            fuse.Build();
            if (!fuse.IsDone()) {
                throw Error(operation, "the faces laid flat could not be joined");
            }
            ShapeUpgrade_UnifySameDomain unify(fuse.Shape(), true, true, true);
            unify.Build();
            flat = unify.Shape();
        }
        // Each piece, thick as the sheet, into it from the side laid flat.
        const gp_Vec into = gp_Vec(unfolder.normal()) * -laid.facts.thickness;
        std::vector<TopoDS_Shape> solids;
        for (TopExp_Explorer faces(flat, TopAbs_FACE); faces.More(); faces.Next()) {
            TopoDS_Face piece = TopoDS::Face(faces.Current());
            const gp_Pnt2d inside = insideOf(piece);
            if (normalAt(piece, inside.X(), inside.Y()).Dot(unfolder.normal()) < 0.0) {
                piece.Reverse();
            }
            BRepPrimAPI_MakePrism prism(piece, into);
            if (!prism.IsDone()) {
                throw Error(operation, "the flat pattern could not be given its thickness");
            }
            solids.push_back(prism.Shape());
        }
        if (solids.empty()) {
            throw Error(operation, "nothing was left when laid flat");
        }
        TopoDS_Shape result = solids.front();
        for (std::size_t i = 1; i < solids.size(); ++i) {
            BRepAlgoAPI_Fuse join(result, solids[i]);
            if (!join.IsDone()) {
                throw Error(operation, "the pieces of the flat pattern could not be joined");
            }
            result = join.Shape();
        }
        // The sides are one face each, not split where the bends were.
        ShapeUpgrade_UnifySameDomain unify(result, true, true, true);
        unify.Build();
        result = unify.Shape();
        // The face laid flat divided across the middle of each bend.
        if (bendLines && !laid.bendLines.empty()) {
            TopTools_ListOfShape arguments;
            arguments.Append(result);
            TopTools_ListOfShape tools;
            for (const auto& [from, to] : laid.bendLines) {
                if (from.Distance(to) > lengthTolerance) {
                    tools.Append(BRepBuilderAPI_MakeEdge(from, to).Edge());
                }
            }
            BRepAlgoAPI_Splitter split;
            split.SetArguments(arguments);
            split.SetTools(tools);
            split.Build();
            if (!split.IsDone()) {
                throw Error(operation, "the bend lines could not be drawn on the flat pattern");
            }
            result = split.Shape();
        }
        if (!BRepCheck_Analyzer(result).IsValid()) {
            throw Error(operation, "the flat pattern is not a valid solid");
        }
        return nameFaces(occt::wrap(result), tag + "/flat/");
    });
}

} // namespace lcad::kernel
