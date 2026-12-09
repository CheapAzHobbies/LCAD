// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/kernel/Analysis.h>

#include <lcad/kernel/occt/Guard.h>
#include <lcad/kernel/occt/ShapeAccess.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Lin.hxx>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>

namespace lcad::kernel {

namespace {

constexpr double degreesPerRadian = 180.0 / 3.14159265358979323846;

// What is known at one node of a face's triangles.
struct NodeOnFace {
    const TopoDS_Face& face;
    gp_Pnt2d uv;
    gp_Pnt point;
    gp_Dir normal;
};

// Gives every node of every face's triangles the value `measure` finds there.
AnalysisMesh analyse(const Shape& shape, const char* operation,
                     const std::function<double(const NodeOnFace&)>& measure) {
    if (shape.isNull()) {
        throw std::invalid_argument(std::string(operation) + ": there is no shape");
    }
    return occt::guarded(operation, [&] {
        const TopoDS_Shape& whole = occt::unwrap(shape);
        bool meshed = true;
        for (TopExp_Explorer it(whole, TopAbs_FACE); it.More() && meshed; it.Next()) {
            TopLoc_Location where;
            meshed = !BRep_Tool::Triangulation(TopoDS::Face(it.Current()), where).IsNull();
        }
        if (!meshed) {
            // About as fine as a shape is drawn: a thousandth of its size.
            Bnd_Box box;
            BRepBndLib::Add(whole, box);
            const double size = box.IsVoid() ? 1.0 : std::sqrt(box.SquareExtent()) / std::sqrt(3.0);
            const BRepMesh_IncrementalMesh mesher(whole, std::max(size * 1e-3, 1e-4),
                                                  Standard_False, 0.5, Standard_True);
        }
        AnalysisMesh mesh;
        for (TopExp_Explorer it(whole, TopAbs_FACE); it.More(); it.Next()) {
            const TopoDS_Face& face = TopoDS::Face(it.Current());
            TopLoc_Location where;
            const Handle(Poly_Triangulation) triangles = BRep_Tool::Triangulation(face, where);
            if (triangles.IsNull() || !triangles->HasUVNodes()) {
                continue;
            }
            const gp_Trsf placed = where.Transformation();
            const BRepGProp_Face normals(face);
            const int first = static_cast<int>(mesh.nodes.size());
            for (int i = 1; i <= triangles->NbNodes(); ++i) {
                const gp_Pnt2d uv = triangles->UVNode(i);
                gp_Pnt onSurface;
                gp_Vec normal;
                normals.Normal(uv.X(), uv.Y(), onSurface, normal);
                gp_Pnt point = triangles->Node(i);
                point.Transform(placed);
                gp_Dir way(0.0, 0.0, 1.0);
                if (normal.SquareMagnitude() > 1e-24) {
                    way = gp_Dir(normal);
                }
                mesh.nodes.push_back({point.X(), point.Y(), point.Z()});
                mesh.normals.push_back({way.X(), way.Y(), way.Z()});
                mesh.values.push_back(measure(NodeOnFace{face, uv, point, way}));
            }
            const bool reversed = face.Orientation() == TopAbs_REVERSED;
            for (int i = 1; i <= triangles->NbTriangles(); ++i) {
                int a = 0;
                int b = 0;
                int c = 0;
                triangles->Triangle(i).Get(a, b, c);
                if (reversed) {
                    std::swap(b, c);
                }
                mesh.triangles.push_back({first + a - 1, first + b - 1, first + c - 1});
            }
        }
        return mesh;
    });
}

} // namespace

AnalysisMesh draftAnalysis(const Shape& shape, const Vector& pull) {
    const double length = std::sqrt(pull.x * pull.x + pull.y * pull.y + pull.z * pull.z);
    if (!(length > 1e-12)) {
        throw std::invalid_argument("draft analysis: the direction has no length");
    }
    const gp_Dir way(pull.x / length, pull.y / length, pull.z / length);
    return analyse(shape, "draft analysis", [&way](const NodeOnFace& node) {
        const double along = std::clamp(node.normal.Dot(way), -1.0, 1.0);
        return std::asin(along) * degreesPerRadian;
    });
}

AnalysisMesh curvatureAnalysis(const Shape& shape) {
    return analyse(shape, "curvature analysis", [](const NodeOnFace& node) {
        const BRepAdaptor_Surface surface(node.face);
        if (surface.GetType() == GeomAbs_Plane) {
            return 0.0;
        }
        BRepLProp_SLProps properties(surface, node.uv.X(), node.uv.Y(), 2, 1e-7);
        if (!properties.IsCurvatureDefined()) {
            // Where the surface pinches to a point, as at the top of a ball, from a hair away.
            properties.SetParameters(node.uv.X() + (surface.FirstUParameter() +
                                                    surface.LastUParameter() - 2.0 * node.uv.X()) *
                                                       5e-4,
                                     node.uv.Y() + (surface.FirstVParameter() +
                                                    surface.LastVParameter() - 2.0 * node.uv.Y()) *
                                                       5e-4);
            if (!properties.IsCurvatureDefined()) {
                return 0.0;
            }
        }
        return std::max(std::abs(properties.MaxCurvature()), std::abs(properties.MinCurvature()));
    });
}

AnalysisMesh thicknessAnalysis(const Shape& shape) {
    const TopoDS_Shape& whole = occt::unwrap(shape);
    const bool solid = !whole.IsNull() && TopExp_Explorer(whole, TopAbs_SOLID).More();
    IntCurvesFace_ShapeIntersector through;
    if (solid) {
        through.Load(whole, 1e-7);
    }
    return analyse(shape, "thickness analysis", [&](const NodeOnFace& node) {
        if (!solid) {
            return std::numeric_limits<double>::infinity();
        }
        // Straight in, from a hair inside the face's edges, so that a ray from a node on an
        // edge does not run along the face beside it; and a little way in, so as not to find
        // the face it starts on.
        double u0 = 0.0;
        double u1 = 0.0;
        double v0 = 0.0;
        double v1 = 0.0;
        BRepTools::UVBounds(node.face, u0, u1, v0, v1);
        const double u = node.uv.X() + ((u0 + u1) / 2.0 - node.uv.X()) * 1e-3;
        const double v = node.uv.Y() + ((v0 + v1) / 2.0 - node.uv.Y()) * 1e-3;
        gp_Pnt inside;
        gp_Vec normal;
        BRepGProp_Face(node.face).Normal(u, v, inside, normal);
        if (normal.SquareMagnitude() < 1e-24) {
            inside = node.point;
            normal = gp_Vec(node.normal);
        }
        constexpr double start = 1e-4;
        const gp_Dir in = gp_Dir(normal).Reversed();
        const gp_Pnt from = inside.Translated(gp_Vec(in) * start);
        through.Perform(gp_Lin(from, in), 0.0, std::numeric_limits<double>::max());
        double nearest = std::numeric_limits<double>::infinity();
        if (through.IsDone()) {
            for (int i = 1; i <= through.NbPnt(); ++i) {
                if (through.WParameter(i) > 1e-7) {
                    nearest = std::min(nearest, through.WParameter(i));
                }
            }
        }
        return std::isfinite(nearest) ? nearest + start : nearest;
    });
}

} // namespace lcad::kernel
