// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/kernel/Modeling.h>

#include <lcad/kernel/occt/Guard.h>
#include <lcad/kernel/occt/ShapeAccess.h>
#include <lcad/kernel/occt/Stoppable.h>

#include <BRepAdaptor_CompCurve.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_BooleanOperation.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeShape.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepFill.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepLib.hxx>
#include <BRepLib_FindSurface.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_MakeFilling.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include <BRepOffset_Mode.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <BRepTools_History.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Extrema_ExtPC.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <Geom2dConvert.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Line.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <GeomAPI_IntCS.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_OffsetCurve.hxx>
#include <Geom_Plane.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Precision.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeBuild_ReShape.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Solid.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>

#include <Geom_Surface.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tuple>

namespace lcad::kernel {

namespace {

// Ends of curves closer than this, in millimeters, are joined into one corner of an outline.
constexpr double outlineTolerance = 1e-5;

gp_Pnt toOcct(const Point& p) {
    return gp_Pnt(p.x, p.y, p.z);
}

gp_Vec normalOf(const Plane& plane) {
    return gp_Vec(plane.normal.x, plane.normal.y, plane.normal.z);
}

gp_Pln toOcct(const Plane& plane) {
    return gp_Pln(gp_Ax3(toOcct(plane.origin),
                         gp_Dir(plane.normal.x, plane.normal.y, plane.normal.z),
                         gp_Dir(plane.xDirection.x, plane.xDirection.y, plane.xDirection.z)));
}

// A short number that stands for a long name, so that names made from names stay short.
std::string digest(const std::string& text) {
    std::uint32_t hash = 2166136261U;
    for (const char c : text) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619U;
    }
    char buffer[9];
    std::snprintf(buffer, sizeof(buffer), "%08x", hash);
    return buffer;
}

TopTools_IndexedMapOfShape mapOf(const TopoDS_Shape& shape, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    if (!shape.IsNull()) {
        TopExp::MapShapes(shape, type, map);
    }
    return map;
}

gp_Pnt middleOf(const TopoDS_Edge& edge) {
    const BRepAdaptor_Curve curve(edge);
    return curve.Value((curve.FirstParameter() + curve.LastParameter()) / 2.0);
}

gp_Pnt centerOf(const TopoDS_Shape& face) {
    GProp_GProps properties;
    BRepGProp::SurfaceProperties(face, properties);
    return properties.CentreOfMass();
}

// Where something is, as a key that sorts the same way every time.
std::tuple<double, double, double> placeKey(const gp_Pnt& p) {
    const auto rounded = [](double value) { return std::round(value * 1e6) / 1e6; };
    return {rounded(p.X()), rounded(p.Y()), rounded(p.Z())};
}

void requireValid(const TopoDS_Shape& shape, const char* operation) {
    if (shape.IsNull()) {
        throw Error(operation, "it produced nothing");
    }
    if (!BRepCheck_Analyzer(shape).IsValid()) {
        throw Error(operation, "the result is not a valid solid");
    }
}

bool hasSolid(const TopoDS_Shape& shape) {
    return !shape.IsNull() && TopExp_Explorer(shape, TopAbs_SOLID).More();
}

// Collects, for the faces of a result, the names they could take, and settles on one each.
class FaceNamer {
public:
    explicit FaceNamer(const TopoDS_Shape& result) : m_faces(mapOf(result, TopAbs_FACE)) {
        m_candidates.resize(static_cast<std::size_t>(m_faces.Extent()));
    }

    // Offers `name` to a face of the result. Faces that are not in the result are ignored.
    void offer(const TopoDS_Shape& face, const std::string& name) {
        if (face.IsNull()) {
            return;
        }
        const int index = m_faces.FindIndex(face);
        if (index > 0) {
            m_candidates[static_cast<std::size_t>(index - 1)].push_back(name);
        }
    }

    // Offers `name` to each of the faces something became: the name itself to the first, and
    // the name with a number to the others, in the order of where they are.
    void offerAll(const TopTools_ListOfShape& faces, const std::string& name) {
        std::vector<TopoDS_Shape> present;
        for (TopTools_ListOfShape::Iterator it(faces); it.More(); it.Next()) {
            if (it.Value().ShapeType() == TopAbs_FACE && m_faces.Contains(it.Value())) {
                present.push_back(it.Value());
            }
        }
        std::sort(present.begin(), present.end(), [](const TopoDS_Shape& a, const TopoDS_Shape& b) {
            return placeKey(centerOf(a)) < placeKey(centerOf(b));
        });
        for (std::size_t i = 0; i < present.size(); ++i) {
            offer(present[i], i == 0 ? name : name + ";" + std::to_string(i + 1));
        }
    }

    // Carries the names of a source shape's faces over to what an operation made of them.
    void inherit(const NamedShape& source, BRepBuilderAPI_MakeShape& operation) {
        const TopTools_IndexedMapOfShape faces = mapOf(occt::unwrap(source.shape), TopAbs_FACE);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Shape& face = faces(i);
            const std::string& name = source.faceNames.at(static_cast<std::size_t>(i - 1));
            const TopTools_ListOfShape& modified = operation.Modified(face);
            if (!modified.IsEmpty()) {
                offerAll(modified, name);
            } else if (!operation.IsDeleted(face)) {
                offer(face, name);
            }
        }
    }

    // Offers each face that has been offered nothing yet the name `choose` gives it, if any.
    void offerUnnamed(const std::function<std::string(const TopoDS_Face&)>& choose) {
        for (int i = 1; i <= m_faces.Extent(); ++i) {
            std::vector<std::string>& offered = m_candidates[static_cast<std::size_t>(i - 1)];
            if (offered.empty()) {
                std::string name = choose(TopoDS::Face(m_faces(i)));
                if (!name.empty()) {
                    offered.push_back(std::move(name));
                }
            }
        }
    }

    // Offers `name` to the faces that pass through a point and have been offered nothing yet.
    void offerUnnamedAt(const gp_Pnt& point, const std::string& name) {
        const TopoDS_Vertex probe = BRepBuilderAPI_MakeVertex(point).Vertex();
        for (int i = 1; i <= m_faces.Extent(); ++i) {
            std::vector<std::string>& offered = m_candidates[static_cast<std::size_t>(i - 1)];
            if (!offered.empty()) {
                continue;
            }
            const BRepExtrema_DistShapeShape distance(probe, m_faces(i));
            if (distance.IsDone() && distance.Value() < 1e-6) {
                offered.push_back(name);
            }
        }
    }

    // One name per face of the result. A face nothing was offered to is named after
    // `fallback`; of several names offered, the first in the alphabet is taken, so that the
    // choice does not depend on the order things were found in.
    [[nodiscard]] std::vector<std::string> names(const std::string& fallback) const {
        std::vector<std::string> chosen;
        std::map<std::string, int> used;
        for (std::size_t i = 0; i < m_candidates.size(); ++i) {
            std::string name = m_candidates[i].empty() ? fallback + "/face/" + std::to_string(i)
                                                       : *std::min_element(m_candidates[i].begin(),
                                                                           m_candidates[i].end());
            const int seen = used[name]++;
            if (seen > 0) {
                name += ";" + std::to_string(seen + 1);
            }
            chosen.push_back(std::move(name));
        }
        return chosen;
    }

private:
    TopTools_IndexedMapOfShape m_faces;
    std::vector<std::vector<std::string>> m_candidates;
};

TopoDS_Wire wireOf(const std::vector<OutlineCurve>& curves) {
    Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape();
    for (const OutlineCurve& curve : curves) {
        const TopoDS_Shape& edge = occt::unwrap(curve.edge);
        if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) {
            throw std::invalid_argument("an outline is made of edges");
        }
        edges->Append(edge);
    }
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, outlineTolerance, Standard_False, wires);
    if (wires.IsNull() || wires->Length() != 1) {
        throw Error("make an outline", "the curves do not join into one closed outline");
    }
    const TopoDS_Wire wire = TopoDS::Wire(wires->Value(1));
    if (!BRep_Tool::IsClosed(wire)) {
        throw Error("make an outline", "the outline is not closed");
    }
    return wire;
}

TopoDS_Face faceOf(const Plane& plane, const Region& region) {
    if (region.outer.empty()) {
        throw std::invalid_argument("a region needs an outline");
    }
    BRepBuilderAPI_MakeFace maker(toOcct(plane), wireOf(region.outer), Standard_True);
    for (const std::vector<OutlineCurve>& hole : region.holes) {
        maker.Add(wireOf(hole));
    }
    if (!maker.IsDone()) {
        throw Error("make a region", "the outline does not bound a flat face");
    }
    // Puts the outer outline counter-clockwise and the holes clockwise, whichever way they came.
    ShapeFix_Face fix(maker.Face());
    fix.FixOrientation();
    fix.Perform();
    const TopoDS_Face face = fix.Face();
    if (!BRepCheck_Analyzer(face).IsValid()) {
        throw Error("make a region", "the outline crosses itself");
    }
    return face;
}

// The name of the curve an edge of a region's face came from: the one whose middle is where
// the edge's middle is.
std::string curveNameOf(const Region& region, const TopoDS_Edge& edge) {
    const gp_Pnt middle = middleOf(edge);
    const std::string* best = nullptr;
    double nearest = 0.0;
    const auto consider = [&](const std::vector<OutlineCurve>& curves) {
        for (const OutlineCurve& curve : curves) {
            const double away = middle.Distance(middleOf(TopoDS::Edge(occt::unwrap(curve.edge))));
            if (best == nullptr || away < nearest) {
                best = &curve.name;
                nearest = away;
            }
        }
    };
    consider(region.outer);
    for (const std::vector<OutlineCurve>& hole : region.holes) {
        consider(hole);
    }
    return best != nullptr ? *best : std::string("?");
}

// The name a region goes by: that of the first of its outline's curves in the alphabet. It
// does not change when other regions are added or taken away.
std::string keyOf(const Region& region) {
    std::string key = region.outer.front().name;
    for (const OutlineCurve& curve : region.outer) {
        if (curve.name.size() < key.size() ||
            (curve.name.size() == key.size() && curve.name < key)) {
            key = curve.name;
        }
    }
    return key;
}

double solidVolume(const TopoDS_Shape& shape) {
    GProp_GProps properties;
    BRepGProp::VolumeProperties(shape, properties);
    return properties.Mass();
}

// Whether a shape has a spline face of many control points, as a helix swept makes.
bool hasHeavyFaces(const TopoDS_Shape& shape) {
    for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
        const BRepAdaptor_Surface surface(TopoDS::Face(it.Current()), Standard_False);
        if (surface.GetType() == GeomAbs_BSplineSurface &&
            surface.NbUPoles() * surface.NbVPoles() > 400) {
            return true;
        }
    }
    return false;
}

NamedShape named(const TopoDS_Shape& shape, const FaceNamer& namer, const std::string& tag) {
    return NamedShape{occt::wrap(shape), namer.names(tag)};
}

// Sweeps one region, by whatever `sweep` does to its face, and names the faces that result.
template <typename Sweep>
NamedShape sweepRegion(const Plane& plane, const Region& region, const gp_Trsf* placement,
                       const std::string& tag, const char* operation, Sweep&& sweep) {
    TopoDS_Face face = faceOf(plane, region);
    // Which curve each edge of the face came from, before the face is moved.
    TopTools_IndexedMapOfShape edges = mapOf(face, TopAbs_EDGE);
    std::vector<std::string> curveNames;
    for (int i = 1; i <= edges.Extent(); ++i) {
        curveNames.push_back(curveNameOf(region, TopoDS::Edge(edges(i))));
    }
    if (placement != nullptr) {
        BRepBuilderAPI_Transform move(face, *placement, Standard_True);
        TopTools_IndexedMapOfShape moved;
        for (int i = 1; i <= edges.Extent(); ++i) {
            moved.Add(move.ModifiedShape(edges(i)));
        }
        face = TopoDS::Face(move.Shape());
        edges = moved;
    }

    auto maker = sweep(face);
    const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
    maker->Build(stoppable->Start());
    if (!maker->IsDone()) {
        throw Error(operation, "the outline could not be made into a solid");
    }
    const TopoDS_Shape solid = maker->Shape();
    requireValid(solid, operation);

    FaceNamer namer(solid);
    for (int i = 1; i <= edges.Extent(); ++i) {
        namer.offerAll(maker->Generated(edges(i)),
                       tag + "/side/" + curveNames[static_cast<std::size_t>(i - 1)]);
    }
    // A full turn does not say which face it made from a curve that is square to the axis.
    // Such a face is found by where it is: it is the one the middle of the curve lies on.
    for (int i = 1; i <= edges.Extent(); ++i) {
        if (maker->Generated(edges(i)).IsEmpty()) {
            namer.offerUnnamedAt(middleOf(TopoDS::Edge(edges(i))),
                                 tag + "/side/" + curveNames[static_cast<std::size_t>(i - 1)]);
        }
    }
    const std::string key = keyOf(region);
    namer.offer(maker->FirstShape(), tag + "/start/" + key);
    namer.offer(maker->LastShape(), tag + "/end/" + key);
    return named(solid, namer, tag);
}

NamedShape joinAll(std::vector<NamedShape> solids) {
    NamedShape whole = std::move(solids.front());
    for (std::size_t i = 1; i < solids.size(); ++i) {
        whole = combine(whole, solids[i], Combination::Join);
    }
    return whole;
}

TopoDS_Edge edgeAt(const TopTools_IndexedMapOfShape& edges, int index, const char* operation) {
    if (index < 0 || index >= edges.Extent()) {
        throw std::out_of_range(std::string(operation) + ": there is no edge " +
                                std::to_string(index));
    }
    return TopoDS::Edge(edges(index + 1));
}

// Names the faces of a body after rounding or beveling some of its edges.
template <typename Maker>
NamedShape namedAfterEdges(const NamedShape& body, Maker& maker, const std::string& tag) {
    const TopoDS_Shape result = maker.Shape();
    FaceNamer namer(result);
    namer.inherit(body, maker);
    const std::vector<std::string> edgesByName = edgeNames(body);
    const TopTools_IndexedMapOfShape edges = mapOf(occt::unwrap(body.shape), TopAbs_EDGE);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopTools_ListOfShape& made = maker.Generated(edges(i));
        if (!made.IsEmpty()) {
            namer.offerAll(made,
                           tag + "/edge/" + digest(edgesByName[static_cast<std::size_t>(i - 1)]));
        }
    }
    const TopTools_IndexedMapOfShape corners = mapOf(occt::unwrap(body.shape), TopAbs_VERTEX);
    for (int i = 1; i <= corners.Extent(); ++i) {
        const TopTools_ListOfShape& made = maker.Generated(corners(i));
        if (!made.IsEmpty()) {
            namer.offerAll(made, tag + "/corner/" + std::to_string(i - 1));
        }
    }
    return named(result, namer, tag);
}

} // namespace

NamedShape nameFaces(const Shape& shape, const std::string& prefix) {
    NamedShape result{shape, {}};
    const int count = mapOf(occt::unwrap(shape), TopAbs_FACE).Extent();
    for (int i = 0; i < count; ++i) {
        result.faceNames.push_back(prefix + std::to_string(i));
    }
    return result;
}

std::vector<NamedShape> separated(const NamedShape& shape) {
    const TopoDS_Shape& whole = occt::unwrap(shape.shape);
    if (whole.IsNull()) {
        return {shape};
    }
    const TopTools_IndexedMapOfShape solids = mapOf(whole, TopAbs_SOLID);
    const TopTools_IndexedMapOfShape faces = mapOf(whole, TopAbs_FACE);
    if (solids.Extent() < 2 || faces.Extent() != static_cast<int>(shape.faceNames.size())) {
        return {shape};
    }
    std::vector<NamedShape> pieces;
    int facesOfSolids = 0;
    for (int i = 1; i <= solids.Extent(); ++i) {
        NamedShape piece{occt::wrap(solids(i)), {}};
        const TopTools_IndexedMapOfShape own = mapOf(solids(i), TopAbs_FACE);
        for (int j = 1; j <= own.Extent(); ++j) {
            const int index = faces.FindIndex(own(j));
            if (index == 0) {
                return {shape};
            }
            piece.faceNames.push_back(shape.faceNames[static_cast<std::size_t>(index) - 1]);
        }
        facesOfSolids += own.Extent();
        pieces.push_back(std::move(piece));
    }
    if (facesOfSolids != faces.Extent()) {
        return {shape};
    }
    const auto lowest = [](const NamedShape& piece) {
        return *std::min_element(piece.faceNames.begin(), piece.faceNames.end());
    };
    std::sort(pieces.begin(), pieces.end(), [&lowest](const NamedShape& a, const NamedShape& b) {
        return lowest(a) < lowest(b);
    });
    return pieces;
}

std::vector<std::string> edgeNames(const NamedShape& shape) {
    const TopoDS_Shape& whole = occt::unwrap(shape.shape);
    std::vector<std::string> names;
    if (whole.IsNull()) {
        return names;
    }
    const TopTools_IndexedMapOfShape faces = mapOf(whole, TopAbs_FACE);
    TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
    TopExp::MapShapesAndAncestors(whole, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
    const TopTools_IndexedMapOfShape edges = mapOf(whole, TopAbs_EDGE);

    // The names of the faces around each edge, and then the edges that share those sorted by
    // where they are.
    std::vector<std::string> between(static_cast<std::size_t>(edges.Extent()));
    std::map<std::string, std::vector<int>> groups;
    for (int i = 1; i <= edges.Extent(); ++i) {
        std::vector<std::string> around;
        const int at = facesOfEdge.FindIndex(edges(i));
        if (at > 0) {
            for (TopTools_ListOfShape::Iterator it(facesOfEdge(at)); it.More(); it.Next()) {
                const int face = faces.FindIndex(it.Value());
                if (face > 0 && static_cast<std::size_t>(face) <= shape.faceNames.size()) {
                    around.push_back(shape.faceNames[static_cast<std::size_t>(face - 1)]);
                }
            }
        }
        std::sort(around.begin(), around.end());
        around.erase(std::unique(around.begin(), around.end()), around.end());
        std::string key;
        for (const std::string& name : around) {
            key += key.empty() ? name : "|" + name;
        }
        between[static_cast<std::size_t>(i - 1)] = key;
        groups[key].push_back(i);
    }
    names.resize(between.size());
    for (auto& [key, members] : groups) {
        std::sort(members.begin(), members.end(), [&edges](int a, int b) {
            return placeKey(middleOf(TopoDS::Edge(edges(a)))) <
                   placeKey(middleOf(TopoDS::Edge(edges(b))));
        });
        for (std::size_t n = 0; n < members.size(); ++n) {
            names[static_cast<std::size_t>(members[n] - 1)] = key + "#" + std::to_string(n);
        }
    }
    return names;
}

std::vector<std::string> vertexNames(const NamedShape& shape) {
    const TopoDS_Shape& whole = occt::unwrap(shape.shape);
    std::vector<std::string> names;
    if (whole.IsNull()) {
        return names;
    }
    const TopTools_IndexedMapOfShape faces = mapOf(whole, TopAbs_FACE);
    TopTools_IndexedDataMapOfShapeListOfShape facesOfVertex;
    TopExp::MapShapesAndAncestors(whole, TopAbs_VERTEX, TopAbs_FACE, facesOfVertex);
    const TopTools_IndexedMapOfShape vertices = mapOf(whole, TopAbs_VERTEX);
    std::map<std::string, std::vector<int>> groups;
    for (int i = 1; i <= vertices.Extent(); ++i) {
        std::vector<std::string> around;
        const int at = facesOfVertex.FindIndex(vertices(i));
        if (at > 0) {
            for (TopTools_ListOfShape::Iterator it(facesOfVertex(at)); it.More(); it.Next()) {
                const int face = faces.FindIndex(it.Value());
                if (face > 0 && static_cast<std::size_t>(face) <= shape.faceNames.size()) {
                    around.push_back(shape.faceNames[static_cast<std::size_t>(face - 1)]);
                }
            }
        }
        std::sort(around.begin(), around.end());
        around.erase(std::unique(around.begin(), around.end()), around.end());
        std::string key = "corner:";
        for (std::size_t n = 0; n < around.size(); ++n) {
            key += (n == 0 ? "" : "|") + around[n];
        }
        groups[key].push_back(i);
    }
    names.resize(static_cast<std::size_t>(vertices.Extent()));
    for (auto& [key, members] : groups) {
        std::sort(members.begin(), members.end(), [&vertices](int a, int b) {
            return placeKey(BRep_Tool::Pnt(TopoDS::Vertex(vertices(a)))) <
                   placeKey(BRep_Tool::Pnt(TopoDS::Vertex(vertices(b))));
        });
        for (std::size_t n = 0; n < members.size(); ++n) {
            names[static_cast<std::size_t>(members[n] - 1)] = key + "#" + std::to_string(n);
        }
    }
    return names;
}

int findVertex(const NamedShape& shape, const std::string& name) {
    const std::vector<std::string> names = vertexNames(shape);
    const auto found = std::find(names.begin(), names.end(), name);
    return found == names.end() ? -1 : static_cast<int>(found - names.begin());
}

std::optional<Point> pointOfVertex(const Shape& vertex) {
    const TopoDS_Shape& shape = occt::unwrap(vertex);
    if (shape.IsNull() || shape.ShapeType() != TopAbs_VERTEX) {
        return std::nullopt;
    }
    const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(shape));
    return Point{p.X(), p.Y(), p.Z()};
}

int findFace(const NamedShape& shape, const std::string& name) {
    const auto found = std::find(shape.faceNames.begin(), shape.faceNames.end(), name);
    return found == shape.faceNames.end() ? -1 : static_cast<int>(found - shape.faceNames.begin());
}

int findEdge(const NamedShape& shape, const std::string& name) {
    const std::vector<std::string> names = edgeNames(shape);
    const auto found = std::find(names.begin(), names.end(), name);
    return found == names.end() ? -1 : static_cast<int>(found - names.begin());
}

Shape makeRegionFace(const Plane& plane, const Region& region) {
    return occt::guarded("make a region", [&] { return occt::wrap(faceOf(plane, region)); });
}

namespace {

// Tilts the sides of a pulled solid (the faces named `tag`/side/...) about the plane it was
// pulled from, so that it narrows along `direction` for a positive angle.
NamedShape drafted(const NamedShape& solid, const Plane& plane, const gp_Dir& direction,
                   double angle, const std::string& tag) {
    const TopoDS_Shape& shape = occt::unwrap(solid.shape);
    BRepOffsetAPI_DraftAngle draft(shape);
    const gp_Pln neutral(toOcct(plane.origin),
                         gp_Dir(plane.normal.x, plane.normal.y, plane.normal.z));
    const TopTools_IndexedMapOfShape faces = mapOf(shape, TopAbs_FACE);
    const std::string side = tag + "/side/";
    for (int i = 1; i <= faces.Extent(); ++i) {
        if (solid.faceNames.at(static_cast<std::size_t>(i - 1)).rfind(side, 0) != 0) {
            continue;
        }
        draft.Add(TopoDS::Face(faces(i)), direction, angle, neutral);
        if (!draft.AddDone()) {
            throw Error("pull", "the taper is too steep for this outline");
        }
    }
    draft.Build();
    if (!draft.IsDone() || !hasSolid(draft.Shape())) {
        throw Error("pull", "the taper is too steep for this outline");
    }
    requireValid(draft.Shape(), "pull");
    // A draft says what became of each face one by one, not as a list.
    FaceNamer namer(draft.Shape());
    for (int i = 1; i <= faces.Extent(); ++i) {
        namer.offer(draft.ModifiedShape(faces(i)),
                    solid.faceNames.at(static_cast<std::size_t>(i - 1)));
    }
    return named(draft.Shape(), namer, tag);
}

} // namespace

NamedShape pull(const Plane& plane, const std::vector<Region>& regions, double from, double to,
                const std::string& tag, double taper) {
    if (regions.empty()) {
        throw std::invalid_argument("pull: there is nothing to pull");
    }
    if (!std::isfinite(from) || !std::isfinite(to) || std::abs(to - from) < 1e-7) {
        throw std::invalid_argument("pull: the distance must not be zero");
    }
    if (!std::isfinite(taper) || std::abs(taper) >= M_PI / 2.0 - 1e-6) {
        throw std::invalid_argument("pull: the taper must be less than a right angle");
    }
    if (taper != 0.0 && from != 0.0 && to != 0.0) {
        throw std::invalid_argument("pull: a taper needs a pull to one side");
    }
    if (taper != 0.0) {
        NamedShape straight = pull(plane, regions, from, to, tag);
        const double way =
            std::abs(to) > std::abs(from) ? (to > 0.0 ? 1.0 : -1.0) : (from > 0.0 ? 1.0 : -1.0);
        const gp_Dir along(plane.normal.x * way, plane.normal.y * way, plane.normal.z * way);
        return occt::guarded("pull", [&] { return drafted(straight, plane, along, taper, tag); });
    }
    return occt::guarded("pull", [&] {
        const double low = std::min(from, to);
        const double high = std::max(from, to);
        gp_Trsf placement;
        placement.SetTranslation(normalOf(plane) * low);
        const gp_Vec along = normalOf(plane) * (high - low);
        std::vector<NamedShape> solids;
        for (const Region& region : regions) {
            solids.push_back(sweepRegion(plane, region, std::abs(low) > 0.0 ? &placement : nullptr,
                                         tag, "pull", [&along](const TopoDS_Face& face) {
                                             return std::make_unique<BRepPrimAPI_MakePrism>(face,
                                                                                            along);
                                         }));
        }
        return joinAll(std::move(solids));
    });
}

NamedShape pullTo(const Plane& plane, const std::vector<Region>& regions, const Plane& limit,
                  const std::string& tag) {
    if (regions.empty()) {
        throw std::invalid_argument("pull: there is nothing to pull");
    }
    return occt::guarded("pull", [&] {
        const gp_Vec n(plane.normal.x, plane.normal.y, plane.normal.z);
        const gp_Vec m(limit.normal.x, limit.normal.y, limit.normal.z);
        const double facing = n.Dot(m);
        if (std::abs(facing) < 1e-6) {
            throw Error("pull", "the face runs along the pull, so it cannot end it");
        }
        // How far along the normal each corner of the outlines is from the limit.
        double nearest = std::numeric_limits<double>::infinity();
        double farthest = -std::numeric_limits<double>::infinity();
        const gp_Pnt on = toOcct(limit.origin);
        for (const Region& region : regions) {
            const TopoDS_Face face = faceOf(plane, region);
            for (TopExp_Explorer it(face, TopAbs_VERTEX); it.More(); it.Next()) {
                const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(it.Current()));
                const double t = gp_Vec(p, on).Dot(m) / facing;
                nearest = std::min(nearest, t);
                farthest = std::max(farthest, t);
            }
        }
        if (nearest * farthest <= 1e-9 || std::abs(nearest) < 1e-7) {
            throw Error("pull", "the face passes through the outline, so there is nothing to pull "
                                "up to it");
        }
        // A straight pull through the plane, cut back to it.
        const double reach =
            (farthest > 0.0 ? farthest : nearest) * 1.01 + (farthest > 0.0 ? 1.0 : -1.0);
        if (std::abs(nearest - farthest) < 1e-9) {
            // Parallel: exactly that far.
            return pull(plane, regions, 0.0, nearest, tag);
        }
        const NamedShape straight = pull(plane, regions, 0.0, reach, tag);
        const TopoDS_Face boundary = BRepBuilderAPI_MakeFace(gp_Pln(on, gp_Dir(m))).Face();
        const BRepPrimAPI_MakeHalfSpace keep(boundary, toOcct(plane.origin));
        BRepAlgoAPI_Common cut(occt::unwrap(straight.shape), keep.Solid());
        cut.Build();
        if (!cut.IsDone() || cut.HasErrors() || !hasSolid(cut.Shape())) {
            throw Error("pull", "the solid could not be cut back to the face");
        }
        requireValid(cut.Shape(), "pull");
        FaceNamer namer(cut.Shape());
        namer.inherit(straight, cut);
        // The new end is where the half space bounded it.
        const std::string key = keyOf(regions.front());
        for (TopExp_Explorer it(keep.Solid(), TopAbs_FACE); it.More(); it.Next()) {
            namer.offerAll(cut.Modified(it.Current()), tag + "/end/" + key);
        }
        return named(cut.Shape(), namer, tag);
    });
}

NamedShape revolve(const Plane& plane, const std::vector<Region>& regions, const Axis& axis,
                   double angle, const std::string& tag) {
    const Vector& d = axis.direction;
    if (std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) < 1e-12) {
        throw std::invalid_argument("revolve: the axis needs a direction");
    }
    // Two points of the axis, in the plane's own coordinates and height, give the same turn as
    // an axis drawn in the plane.
    const Point a = axis.origin;
    const Point b{a.x + d.x, a.y + d.y, a.z + d.z};
    const PlaneCoordinates first = toLocal(plane, a);
    const PlaneCoordinates second = toLocal(plane, b);
    if (std::abs(first.w) > 1e-9 || std::abs(second.w) > 1e-9) {
        // Out of the plane: turned about the axis as it is in space.
        if (regions.empty()) {
            throw std::invalid_argument("revolve: there is nothing to turn");
        }
        const double fullTurn = 2.0 * M_PI;
        if (!std::isfinite(angle) || std::abs(angle) < 1e-9 || std::abs(angle) > fullTurn + 1e-9) {
            throw std::invalid_argument("revolve: the angle must be between zero and a full turn");
        }
        return occt::guarded("revolve", [&] {
            const gp_Ax1 line(gp_Pnt(a.x, a.y, a.z), gp_Dir(d.x, d.y, d.z));
            const bool whole = std::abs(std::abs(angle) - fullTurn) < 1e-9;
            std::vector<NamedShape> solids;
            for (const Region& region : regions) {
                solids.push_back(sweepRegion(
                    plane, region, nullptr, tag, "revolve",
                    [&line, whole, angle](const TopoDS_Face& face) {
                        return whole ? std::make_unique<BRepPrimAPI_MakeRevol>(face, line)
                                     : std::make_unique<BRepPrimAPI_MakeRevol>(face, line, angle);
                    }));
            }
            return joinAll(std::move(solids));
        });
    }
    return revolve(plane, regions, first.u, first.v, second.u, second.v, angle, tag);
}

NamedShape revolve(const Plane& plane, const std::vector<Region>& regions, double u1, double v1,
                   double u2, double v2, double angle, const std::string& tag) {
    if (regions.empty()) {
        throw std::invalid_argument("revolve: there is nothing to turn");
    }
    const double fullTurn = 2.0 * M_PI;
    if (!std::isfinite(angle) || std::abs(angle) < 1e-9 || std::abs(angle) > fullTurn + 1e-9) {
        throw std::invalid_argument("revolve: the angle must be between zero and a full turn");
    }
    const gp_Pnt first = toOcct(toWorld(plane, u1, v1));
    const gp_Pnt second = toOcct(toWorld(plane, u2, v2));
    if (first.Distance(second) < 1e-7) {
        throw std::invalid_argument("revolve: the axis needs two different points");
    }
    return occt::guarded("revolve", [&] {
        const gp_Ax1 axis(first, gp_Dir(gp_Vec(first, second)));
        const bool whole = std::abs(std::abs(angle) - fullTurn) < 1e-9;
        std::vector<NamedShape> solids;
        for (const Region& region : regions) {
            solids.push_back(sweepRegion(
                plane, region, nullptr, tag, "revolve",
                [&axis, whole, angle](const TopoDS_Face& face) {
                    return whole ? std::make_unique<BRepPrimAPI_MakeRevol>(face, axis)
                                 : std::make_unique<BRepPrimAPI_MakeRevol>(face, axis, angle);
                }));
        }
        return joinAll(std::move(solids));
    });
}

NamedShape draft(const NamedShape& body, const std::vector<int>& faces, const Plane& neutral,
                 double angle, const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("draft: there is no body");
    }
    if (faces.empty()) {
        throw std::invalid_argument("draft: it needs faces to tilt");
    }
    if (!std::isfinite(angle) || std::abs(angle) < 1e-9 || std::abs(angle) >= M_PI / 2.0) {
        throw std::invalid_argument("draft: the angle must be more than zero and less than 90 "
                                    "degrees either way");
    }
    return occt::guarded("draft", [&] {
        const TopoDS_Shape& shape = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape all = mapOf(shape, TopAbs_FACE);
        const gp_Dir direction(neutral.normal.x, neutral.normal.y, neutral.normal.z);
        const gp_Pln plane(toOcct(neutral.origin), direction);
        BRepOffsetAPI_DraftAngle maker(shape);
        for (const int index : faces) {
            if (index < 0 || index >= all.Extent()) {
                throw std::out_of_range("draft: there is no face " + std::to_string(index));
            }
            maker.Add(TopoDS::Face(all(index + 1)), direction, angle, plane);
            if (!maker.AddDone()) {
                throw Error("draft", "a face cannot be tilted that way: it may lie along the "
                                     "plane, or be too curved");
            }
        }
        maker.Build();
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("draft", "the faces could not be tilted that far");
        }
        requireValid(maker.Shape(), "draft");
        FaceNamer namer(maker.Shape());
        for (int i = 1; i <= all.Extent(); ++i) {
            namer.offer(maker.ModifiedShape(all(i)),
                        body.faceNames.at(static_cast<std::size_t>(i - 1)));
        }
        return named(maker.Shape(), namer, tag);
    });
}

NamedShape split(const NamedShape& body, const Plane& plane, const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("split: there is no body");
    }
    return occt::guarded("split", [&] {
        const TopoDS_Shape& shape = occt::unwrap(body.shape);
        const gp_Pnt on = toOcct(plane.origin);
        const gp_Vec n(plane.normal.x, plane.normal.y, plane.normal.z);
        const TopoDS_Face boundary = BRepBuilderAPI_MakeFace(gp_Pln(on, gp_Dir(n))).Face();
        const double whole = solidVolume(shape);
        BRep_Builder builder;
        TopoDS_Compound pieces;
        builder.MakeCompound(pieces);
        std::vector<std::unique_ptr<BRepAlgoAPI_Common>> cuts;
        std::vector<std::unique_ptr<BRepPrimAPI_MakeHalfSpace>> sides;
        int kept = 0;
        for (const double sign : {1.0, -1.0}) {
            sides.push_back(
                std::make_unique<BRepPrimAPI_MakeHalfSpace>(boundary, on.Translated(n * sign)));
            cuts.push_back(std::make_unique<BRepAlgoAPI_Common>(shape, sides.back()->Solid()));
            BRepAlgoAPI_Common& cut = *cuts.back();
            if (!cut.IsDone() || cut.HasErrors()) {
                throw Error("split", "the body could not be cut along the plane");
            }
            for (TopExp_Explorer it(cut.Shape(), TopAbs_SOLID); it.More(); it.Next()) {
                if (solidVolume(it.Current()) > 1e-9 * std::max(whole, 1.0)) {
                    builder.Add(pieces, it.Current());
                    ++kept;
                }
            }
        }
        if (kept < 2) {
            throw Error("split", "the plane does not pass through the body, so there is "
                                 "nothing to split");
        }
        requireValid(pieces, "split");
        FaceNamer namer(pieces);
        const char* names[] = {"/split/front", "/split/back"};
        for (std::size_t i = 0; i < cuts.size(); ++i) {
            namer.inherit(body, *cuts[i]);
            for (TopExp_Explorer it(sides[i]->Solid(), TopAbs_FACE); it.More(); it.Next()) {
                namer.offerAll(cuts[i]->Modified(it.Current()), tag + names[i]);
            }
        }
        return named(pieces, namer, tag);
    });
}

namespace {
TopoDS_Wire chainOf(const Shape& path, const char* operation);
} // namespace

NamedShape rib(const Plane& plane, const std::vector<OutlineCurve>& curves, const NamedShape& body,
               double thickness, bool flipped, const std::string& tag) {
    if (!std::isfinite(thickness) || thickness <= 1e-7) {
        throw std::invalid_argument("rib: the thickness has to be more than zero");
    }
    if (curves.empty()) {
        throw std::invalid_argument("rib: there is no line");
    }
    if (body.shape.isNull()) {
        throw std::invalid_argument("rib: there is no body");
    }
    return occt::guarded("rib", [&] {
        BRep_Builder builder;
        TopoDS_Compound edges;
        builder.MakeCompound(edges);
        for (const OutlineCurve& curve : curves) {
            builder.Add(edges, occt::unwrap(curve.edge));
        }
        const TopoDS_Wire line = chainOf(occt::wrap(edges), "rib");
        const BRepAdaptor_CompCurve along(line, Standard_True);
        const gp_Pnt start = along.Value(along.FirstParameter());
        const gp_Pnt end = along.Value(along.LastParameter());
        if (start.IsEqual(end, outlineTolerance)) {
            throw Error("rib", "its line closes on itself. A rib is drawn with an open line");
        }
        const gp_Vec normal(plane.normal.x, plane.normal.y, plane.normal.z);
        gp_Vec way = normal.Crossed(gp_Vec(start, end));
        if (way.Magnitude() < 1e-9) {
            throw Error("rib", "its line does not lie across its sketch's plane");
        }
        way.Normalize();
        Bnd_Box box;
        BRepBndLib::Add(occt::unwrap(body.shape), box);
        double x0 = 0.0;
        double y0 = 0.0;
        double z0 = 0.0;
        double x1 = 0.0;
        double y1 = 0.0;
        double z1 = 0.0;
        box.Get(x0, y0, z0, x1, y1, z1);
        const gp_Pnt middle((start.XYZ() + end.XYZ()) / 2.0);
        const gp_Pnt center((x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0);
        const double far = gp_Pnt(x0, y0, z0).Distance(gp_Pnt(x1, y1, z1)) +
                           middle.Distance(center) + start.Distance(end) + 10.0;
        const auto point = [](const gp_Pnt& p) { return Point{p.X(), p.Y(), p.Z()}; };
        const auto solids = [](const TopoDS_Shape& shape) {
            int count = 0;
            for (TopExp_Explorer it(shape, TopAbs_SOLID); it.More(); it.Next()) {
                ++count;
            }
            return count;
        };
        const int bodySolids = solids(occt::unwrap(body.shape));
        // The body with the rib that way, if it reaches the body that way: the part of the wall
        // outside the body that runs along the line and grows into the body, not only touching
        // it. The rest of the wall is beyond the body, or in a hole through it.
        const auto attempt = [&](const gp_Vec& toward) -> std::optional<NamedShape> {
            const gp_Pnt endOut = end.Translated(toward * far);
            const gp_Pnt startOut = start.Translated(toward * far);
            Region outline{curves, {}};
            outline.outer.push_back({makeSegment(point(end), point(endOut)), "rib-end"});
            outline.outer.push_back({makeSegment(point(endOut), point(startOut)), "rib-far"});
            outline.outer.push_back({makeSegment(point(startOut), point(start)), "rib-start"});
            const NamedShape slab = pull(plane, {outline}, -thickness / 2.0, thickness / 2.0, tag);
            NamedShape outside;
            try {
                outside = combine(slab, body, Combination::Cut);
            } catch (const Error&) {
                return std::nullopt;
            }
            NamedShape result = body;
            bool reached = false;
            for (const NamedShape& piece : separated(outside)) {
                BRepExtrema_DistShapeShape toLine(occt::unwrap(piece.shape), line);
                if (!toLine.IsDone() || toLine.Value() > 1e-6) {
                    continue;
                }
                NamedShape joined = combine(result, piece, Combination::Join);
                if (solids(occt::unwrap(joined.shape)) <= bodySolids) {
                    result = std::move(joined);
                    reached = true;
                }
            }
            if (!reached) {
                return std::nullopt;
            }
            return result;
        };
        // Either way it reaches; the one that fills less, the nearer gap, unless flipped.
        std::vector<NamedShape> ways;
        for (const gp_Vec& toward : {way, way.Reversed()}) {
            if (auto made = attempt(toward)) {
                ways.push_back(std::move(*made));
            }
        }
        std::sort(ways.begin(), ways.end(), [](const NamedShape& a, const NamedShape& b) {
            return solidVolume(occt::unwrap(a.shape)) < solidVolume(occt::unwrap(b.shape));
        });
        const std::size_t chosen = flipped ? 1 : 0;
        if (chosen >= ways.size()) {
            throw Error("rib", flipped ? "it does not reach the body the other way"
                                       : "it does not reach the body. Draw its line beside "
                                         "the body, on a plane through it");
        }
        NamedShape result = std::move(ways[chosen]);
        return result;
    });
}

namespace {

// replaceFaces(), with how far to carry the body on past the faces: beyond the target.
NamedShape replaceFacesBy(const NamedShape& body, const std::vector<int>& faces,
                          const Shape& target, double far, const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("replace faces: there is no body");
    }
    if (target.isNull()) {
        throw std::invalid_argument("replace faces: there is nothing to replace them with");
    }
    if (faces.empty()) {
        throw std::invalid_argument("replace faces: there are no faces to replace");
    }
    return occt::guarded("replace faces", [&] {
        const TopoDS_Shape& shape = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape all = mapOf(shape, TopAbs_FACE);
        // The way the first face faces, out of the body, at its middle.
        gp_Vec way;
        {
            const int index = faces.front();
            if (index < 0 || index >= all.Extent()) {
                throw std::out_of_range("replace faces: there is no such face");
            }
            const TopoDS_Face first = TopoDS::Face(all(index + 1));
            double u0 = 0.0;
            double u1 = 0.0;
            double v0 = 0.0;
            double v1 = 0.0;
            BRepTools::UVBounds(first, u0, u1, v0, v1);
            BRepGProp_Face properties(first);
            gp_Pnt middle;
            properties.Normal((u0 + u1) / 2.0, (v0 + v1) / 2.0, middle, way);
            if (way.Magnitude() < 1e-12) {
                throw Error("replace faces", "the first face faces no one way");
            }
            way.Normalize();
        }
        // The body carried on that far past each face.
        std::optional<NamedShape> reach;
        std::vector<TopoDS_Vertex> ends;
        for (const int index : faces) {
            if (index < 0 || index >= all.Extent()) {
                throw std::out_of_range("replace faces: there is no such face");
            }
            const TopoDS_Face face = TopoDS::Face(all(index + 1));
            BRepPrimAPI_MakePrism prism(face, way * far);
            const TopoDS_Shape solid = prism.Shape();
            FaceNamer namer(solid);
            namer.offerUnnamed([&](const TopoDS_Face&) { return tag + "/replace/reach"; });
            NamedShape piece = named(solid, namer, tag);
            reach = reach.has_value() ? combine(*reach, piece, Combination::Join) : piece;
            GProp_GProps mass;
            BRepGProp::SurfaceProperties(face, mass);
            ends.push_back(
                BRepBuilderAPI_MakeVertex(mass.CentreOfMass().Translated(way * far)).Vertex());
        }
        const NamedShape longer = combine(body, *reach, Combination::Join);
        // Cut where the target is; what is past it goes.
        NamedShape cut;
        try {
            cut = splitBy(longer, target, tag);
        } catch (const Error&) {
            throw Error("replace faces",
                        "the target does not reach right across where the faces would go");
        }
        std::optional<NamedShape> kept;
        bool dropped = false;
        for (const NamedShape& piece : separated(cut)) {
            const bool past = std::any_of(ends.begin(), ends.end(), [&](const TopoDS_Vertex& end) {
                BRepExtrema_DistShapeShape distance(occt::unwrap(piece.shape), end);
                return distance.IsDone() && distance.Value() <= 1e-6;
            });
            if (past) {
                dropped = true;
                continue;
            }
            kept = kept.has_value() ? combine(*kept, piece, Combination::Join) : piece;
        }
        if (!kept.has_value() || !dropped) {
            throw Error("replace faces",
                        "the target does not reach right across where the faces would go");
        }
        // The target's faces, as the split named them: numbered again, since a face it made
        // between the pieces was in each of them, and the piece kept may have had the second.
        const std::string split = tag + "/split/";
        std::map<std::string, int> seen;
        for (std::string& name : kept->faceNames) {
            if (name.rfind(split, 0) == 0) {
                const std::string part = name.substr(split.size());
                const std::string base = tag + "/replace/" + part.substr(0, part.find(';'));
                const int count = ++seen[base];
                name = count == 1 ? base : base + ";" + std::to_string(count);
            }
        }
        requireValid(occt::unwrap(kept->shape), "replace faces");
        return *kept;
    });
}

} // namespace

NamedShape replaceFaces(const NamedShape& body, const std::vector<int>& faces, const Shape& target,
                        const std::string& tag) {
    if (body.shape.isNull() || target.isNull()) {
        return replaceFacesBy(body, faces, target, 0.0, tag);
    }
    // Far enough to be past the target, wherever it is: twice across both together.
    double far = 10.0;
    if (const auto a = boundingBox(body.shape)) {
        if (const auto b = boundingBox(target)) {
            far += 2.0 * std::hypot(std::max(a->max.x, b->max.x) - std::min(a->min.x, b->min.x),
                                    std::max(a->max.y, b->max.y) - std::min(a->min.y, b->min.y),
                                    std::max(a->max.z, b->max.z) - std::min(a->min.z, b->min.z));
        }
    }
    return replaceFacesBy(body, faces, target, far, tag);
}

NamedShape replaceFaces(const NamedShape& body, const std::vector<int>& faces, const Plane& target,
                        const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("replace faces: there is no body");
    }
    // Past the plane, as far as it is from the body and as large as the body again; and a
    // square of the plane wider than all that.
    const auto box = boundingBox(body.shape);
    double far = 10.0;
    double reach = 10.0;
    if (box.has_value()) {
        const double size =
            std::hypot(box->max.x - box->min.x, box->max.y - box->min.y, box->max.z - box->min.z);
        const auto away = [&target](double a, double b, double o) {
            return std::max(std::abs(a - o), std::abs(b - o));
        };
        const double distance = std::hypot(away(box->min.x, box->max.x, target.origin.x),
                                           away(box->min.y, box->max.y, target.origin.y),
                                           away(box->min.z, box->max.z, target.origin.z));
        far += 2.0 * (size + distance);
        reach += distance + far + size;
    }
    const Shape square = occt::guarded("replace faces", [&] {
        return occt::wrap(
            BRepBuilderAPI_MakeFace(toOcct(target), -reach, reach, -reach, reach).Face());
    });
    return replaceFacesBy(body, faces, square, far, tag);
}

NamedShape web(const Plane& plane, const std::vector<OutlineCurve>& curves, const NamedShape& body,
               double thickness, double depth, const std::string& tag) {
    if (!std::isfinite(thickness) || thickness <= 1e-7) {
        throw std::invalid_argument("web: the thickness has to be more than zero");
    }
    if (!std::isfinite(depth) || std::abs(depth) <= 1e-7) {
        throw std::invalid_argument("web: the depth has to be other than zero");
    }
    if (curves.empty()) {
        throw std::invalid_argument("web: there are no lines");
    }
    if (body.shape.isNull()) {
        throw std::invalid_argument("web: there is no body");
    }
    return occt::guarded("web", [&] {
        // The lines: the curves joined end to end.
        Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape();
        for (const OutlineCurve& curve : curves) {
            edges->Append(occt::unwrap(curve.edge));
        }
        Handle(TopTools_HSequenceOfShape) chains;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, outlineTolerance, Standard_False,
                                                      chains);
        if (chains.IsNull() || chains->IsEmpty()) {
            throw Error("web", "its lines could not be followed");
        }
        Bnd_Box box;
        BRepBndLib::Add(occt::unwrap(body.shape), box);
        for (int i = 1; i <= chains->Length(); ++i) {
            BRepBndLib::Add(chains->Value(i), box);
        }
        double x0 = 0.0;
        double y0 = 0.0;
        double z0 = 0.0;
        double x1 = 0.0;
        double y1 = 0.0;
        double z1 = 0.0;
        box.Get(x0, y0, z0, x1, y1, z1);
        // Far enough that a line carried on that far is past the body.
        const double far = 2.0 * gp_Pnt(x0, y0, z0).Distance(gp_Pnt(x1, y1, z1)) + 10.0;
        const gp_Dir normal(plane.normal.x, plane.normal.y, plane.normal.z);
        const gp_Vec down = gp_Vec(normal) * depth;
        const auto solids = [](const TopoDS_Shape& shape) {
            int count = 0;
            for (TopExp_Explorer it(shape, TopAbs_SOLID); it.More(); it.Next()) {
                ++count;
            }
            return count;
        };
        const auto touches = [](const TopoDS_Shape& a, const TopoDS_Shape& b) {
            BRepExtrema_DistShapeShape distance(a, b);
            return distance.IsDone() && distance.Value() <= 1e-6;
        };
        // The section of a wall where a line goes `way` from `at`: across the line, and down
        // from it. Its edges are, in order, left, near, right, and far.
        const auto sectionAt = [&](const gp_Pnt& at, const gp_Vec& way) {
            const gp_Vec across = gp_Vec(normal).Crossed(way) * (thickness / 2.0);
            const gp_Pnt a = at.Translated(across);
            const gp_Pnt b = at.Translated(across.Reversed());
            const gp_Pnt c = b.Translated(down);
            const gp_Pnt d = a.Translated(down);
            return BRepBuilderAPI_MakePolygon(d, a, b, c, Standard_True).Wire();
        };
        // The edges of a section, as the wire has them.
        const auto edgesOf = [](const TopoDS_Wire& section) {
            std::vector<TopoDS_Edge> found;
            for (BRepTools_WireExplorer it(section); it.More(); it.Next()) {
                found.push_back(it.Current());
            }
            return found;
        };
        const char* sides[] = {"left", "near", "right", "far"};
        // A straight wall from the end of a line, carried on `way`: where it stops is where the
        // body stops it.
        struct Extension {
            NamedShape wall;
            TopoDS_Vertex from;
            TopoDS_Vertex to;
        };
        std::vector<TopoDS_Wire> lines;
        std::vector<Extension> extensions;
        std::optional<NamedShape> walls;
        for (int i = 1; i <= chains->Length(); ++i) {
            const TopoDS_Wire line = TopoDS::Wire(chains->Value(i));
            const BRepAdaptor_CompCurve along(line, Standard_True);
            gp_Pnt start;
            gp_Pnt end;
            gp_Vec startWay;
            gp_Vec endWay;
            along.D1(along.FirstParameter(), start, startWay);
            along.D1(along.LastParameter(), end, endWay);
            if (start.IsEqual(end, outlineTolerance)) {
                throw Error("web", "one of its lines closes on itself. A web is drawn with open "
                                   "lines");
            }
            if (startWay.Magnitude() < 1e-12 || endWay.Magnitude() < 1e-12) {
                throw Error("web", "one of its lines has an end that goes no way");
            }
            startWay.Normalize();
            endWay.Normalize();
            lines.push_back(line);
            const std::string prefix = tag + "/web/" + std::to_string(i) + "/";
            // The wall along the line itself.
            const TopoDS_Wire profile = sectionAt(start, startWay);
            const std::vector<TopoDS_Edge> section = edgesOf(profile);
            BRepOffsetAPI_MakePipeShell maker(line);
            maker.SetMode(normal);
            maker.SetTransitionMode(BRepBuilderAPI_RightCorner);
            maker.Add(profile);
            maker.Build();
            if (!maker.IsDone() || !maker.MakeSolid() || !hasSolid(maker.Shape())) {
                throw Error("web", "a wall could not be made along one of its lines");
            }
            const TopoDS_Shape solid = maker.Shape();
            FaceNamer namer(solid);
            for (std::size_t k = 0; k < section.size() && k < 4; ++k) {
                namer.offerAll(maker.Generated(section[k]), prefix + sides[k]);
            }
            namer.offer(maker.FirstShape(), prefix + "start");
            namer.offer(maker.LastShape(), prefix + "end");
            namer.offerUnnamed([&](const TopoDS_Face&) { return prefix + "side"; });
            NamedShape wall = named(solid, namer, tag);
            walls = walls.has_value() ? combine(*walls, wall, Combination::Join) : wall;
            // And straight on from each end.
            for (const auto& [at, way, where] : {std::tuple{start, startWay.Reversed(), "/before"},
                                                 std::tuple{end, endWay, "/after"}}) {
                const TopoDS_Wire capWire = sectionAt(at, way);
                const std::vector<TopoDS_Edge> cap = edgesOf(capWire);
                const TopoDS_Face face = BRepBuilderAPI_MakeFace(capWire, Standard_True).Face();
                BRepPrimAPI_MakePrism prism(face, way * far);
                const TopoDS_Shape straight = prism.Shape();
                FaceNamer straightNamer(straight);
                for (std::size_t k = 0; k < cap.size() && k < 4; ++k) {
                    // After the line's own in the alphabet: where the two make one face, it
                    // is named as the line's.
                    straightNamer.offerAll(prism.Generated(cap[k]), prefix + sides[k] + where);
                }
                straightNamer.offerUnnamed(
                    [&](const TopoDS_Face&) { return prefix + "end" + where; });
                extensions.push_back(
                    {named(straight, straightNamer, tag), BRepBuilderAPI_MakeVertex(at).Vertex(),
                     BRepBuilderAPI_MakeVertex(at.Translated(way * far)).Vertex()});
            }
        }
        // What is outside the body, of the walls along the lines, and of those carried on from
        // their ends where the body stops them.
        std::vector<NamedShape> kept;
        for (const NamedShape& piece : separated(combine(*walls, body, Combination::Cut))) {
            if (std::any_of(lines.begin(), lines.end(), [&](const TopoDS_Wire& line) {
                    return touches(occt::unwrap(piece.shape), line);
                })) {
                kept.push_back(piece);
            }
        }
        for (const Extension& extension : extensions) {
            for (const NamedShape& piece :
                 separated(combine(extension.wall, body, Combination::Cut))) {
                if (touches(occt::unwrap(piece.shape), extension.from) &&
                    !touches(occt::unwrap(piece.shape), extension.to)) {
                    kept.push_back(piece);
                }
            }
        }
        const int bodySolids = solids(occt::unwrap(body.shape));
        NamedShape result = body;
        bool reached = false;
        // Each in turn, those that do not join the body yet waiting for those that join them to
        // it.
        for (bool progress = true; progress && !kept.empty();) {
            progress = false;
            for (auto it = kept.begin(); it != kept.end();) {
                NamedShape joined = combine(result, *it, Combination::Join);
                if (solids(occt::unwrap(joined.shape)) <= bodySolids) {
                    result = std::move(joined);
                    reached = true;
                    progress = true;
                    it = kept.erase(it);
                } else {
                    ++it;
                }
            }
        }
        if (!reached) {
            throw Error("web", "it does not reach the body. Draw its lines over the body, or "
                               "across a hollow in it, and its depth into it");
        }
        return result;
    });
}

NamedShape splitFaces(const NamedShape& body, const std::vector<int>& faces, const Shape& tool,
                      const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("split faces: there is no body");
    }
    if (tool.isNull()) {
        throw std::invalid_argument("split faces: there is nothing to split with");
    }
    return occt::guarded("split faces", [&] {
        const TopoDS_Shape& shape = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape all = mapOf(shape, TopAbs_FACE);
        BRep_Builder builder;
        TopoDS_Compound targets;
        builder.MakeCompound(targets);
        for (int i = 1; i <= all.Extent(); ++i) {
            if (faces.empty() || std::find(faces.begin(), faces.end(), i - 1) != faces.end()) {
                builder.Add(targets, all(i));
            }
        }
        for (const int index : faces) {
            if (index < 0 || index >= all.Extent()) {
                throw std::invalid_argument("split faces: there is no such face");
            }
        }
        // Where the tool crosses them, as edges lying on them.
        BRepAlgoAPI_Section section(targets, occt::unwrap(tool), Standard_False);
        section.Approximation(Standard_True);
        section.Build();
        if (!section.IsDone() || section.HasErrors()) {
            throw Error("split faces", "where it crosses the faces could not be found");
        }
        const TopoDS_Shape lines = section.Shape();
        if (!TopExp_Explorer(lines, TopAbs_EDGE).More()) {
            throw Error("split faces", "it does not cross the faces to split");
        }
        // Split along those edges, which divide the faces but leave the solid whole.
        BRepAlgoAPI_Splitter splitter;
        TopTools_ListOfShape arguments;
        arguments.Append(shape);
        TopTools_ListOfShape tools;
        tools.Append(lines);
        splitter.SetArguments(arguments);
        splitter.SetTools(tools);
        splitter.Build();
        if (!splitter.IsDone() || splitter.HasErrors()) {
            throw Error("split faces", "the faces could not be divided");
        }
        const TopoDS_Shape result = splitter.Shape();
        if (mapOf(result, TopAbs_FACE).Extent() <= all.Extent()) {
            throw Error("split faces", "it does not cross the faces to split from edge to edge, "
                                       "so none is divided");
        }
        requireValid(result, "split faces");
        FaceNamer namer(result);
        namer.inherit(body, splitter);
        return named(result, namer, tag);
    });
}

NamedShape splitFaces(const NamedShape& body, const std::vector<int>& faces, const Plane& plane,
                      const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("split faces: there is no body");
    }
    // A square of the plane wide enough to cross the whole body.
    double reach = 1.0;
    if (const auto box = boundingBox(body.shape)) {
        const auto far = [&plane](double a, double b, double o) {
            return std::max(std::abs(a - o), std::abs(b - o));
        };
        reach += std::hypot(far(box->min.x, box->max.x, plane.origin.x),
                            far(box->min.y, box->max.y, plane.origin.y),
                            far(box->min.z, box->max.z, plane.origin.z));
    }
    const Shape square = occt::guarded("split faces", [&] {
        return occt::wrap(
            BRepBuilderAPI_MakeFace(toOcct(plane), -reach, reach, -reach, reach).Face());
    });
    return splitFaces(body, faces, square, tag);
}

NamedShape splitBy(const NamedShape& body, const Shape& tool, const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("split: there is no body");
    }
    if (tool.isNull()) {
        throw std::invalid_argument("split: there is nothing to split with");
    }
    return occt::guarded("split", [&] {
        const TopoDS_Shape& shape = occt::unwrap(body.shape);
        const TopoDS_Shape& cutter = occt::unwrap(tool);
        BRepAlgoAPI_Splitter splitter;
        TopTools_ListOfShape arguments;
        arguments.Append(shape);
        TopTools_ListOfShape tools;
        tools.Append(cutter);
        splitter.SetArguments(arguments);
        splitter.SetTools(tools);
        splitter.Build();
        if (!splitter.IsDone() || splitter.HasErrors()) {
            throw Error("split", "the body could not be cut with it");
        }
        const TopoDS_Shape& result = splitter.Shape();
        // The names the faces of the pieces take, as they are in the splitter's result.
        FaceNamer first(result);
        first.inherit(body, splitter);
        const TopTools_IndexedMapOfShape toolFaces = mapOf(cutter, TopAbs_FACE);
        for (int i = 1; i <= toolFaces.Extent(); ++i) {
            first.offerAll(splitter.Modified(toolFaces(i)), tag + "/split/" + std::to_string(i));
        }
        const std::vector<std::string> names = first.names(tag);
        const TopTools_IndexedMapOfShape resultFaces = mapOf(result, TopAbs_FACE);
        // The pieces share the faces where they were cut apart. Each is copied on its own so
        // that it has faces of its own, and can be a body of its own.
        const double whole = solidVolume(shape);
        BRep_Builder builder;
        TopoDS_Compound pieces;
        builder.MakeCompound(pieces);
        std::vector<std::pair<TopoDS_Shape, std::string>> offered;
        int kept = 0;
        for (TopExp_Explorer it(result, TopAbs_SOLID); it.More(); it.Next()) {
            if (solidVolume(it.Current()) <= 1e-9 * std::max(whole, 1.0)) {
                continue;
            }
            BRepBuilderAPI_Copy copy(it.Current());
            builder.Add(pieces, copy.Shape());
            ++kept;
            for (TopExp_Explorer face(it.Current(), TopAbs_FACE); face.More(); face.Next()) {
                const int index = resultFaces.FindIndex(face.Current());
                if (index > 0) {
                    offered.emplace_back(copy.ModifiedShape(face.Current()),
                                         names[static_cast<std::size_t>(index - 1)]);
                }
            }
        }
        if (kept < 2) {
            throw Error("split", "it does not cut the body in two. It has to reach right across "
                                 "the body");
        }
        requireValid(pieces, "split");
        FaceNamer namer(pieces);
        for (const auto& [face, name] : offered) {
            namer.offer(face, name);
        }
        return named(pieces, namer, tag);
    });
}

NamedShape loft(const std::vector<std::vector<OutlineCurve>>& sections, const std::string& tag) {
    if (sections.size() < 2) {
        throw std::invalid_argument("loft: it needs two outlines or more");
    }
    return occt::guarded("loft", [&] {
        BRepOffsetAPI_ThruSections maker(Standard_True, Standard_False, 1e-6);
        maker.CheckCompatibility(Standard_True);
        std::vector<TopoDS_Wire> wires;
        for (const std::vector<OutlineCurve>& section : sections) {
            wires.push_back(wireOf(section));
            maker.AddWire(wires.back());
        }
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        maker.Build(stoppable->Start());
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("loft", "the outlines could not be joined into a solid");
        }
        const TopoDS_Shape solid = maker.Shape();
        requireValid(solid, "loft");
        FaceNamer namer(solid);
        Region first;
        first.outer = sections.front();
        Region last;
        last.outer = sections.back();
        const TopTools_IndexedMapOfShape edges = mapOf(wires.front(), TopAbs_EDGE);
        for (int i = 1; i <= edges.Extent(); ++i) {
            namer.offerAll(maker.Generated(edges(i)),
                           tag + "/side/" + curveNameOf(first, TopoDS::Edge(edges(i))));
        }
        namer.offer(maker.FirstShape(), tag + "/start/" + keyOf(first));
        namer.offer(maker.LastShape(), tag + "/end/" + keyOf(last));
        return named(solid, namer, tag);
    });
}

std::vector<OutlineCurve> faceOutline(const Shape& face) {
    if (face.isNull() || occt::unwrap(face).ShapeType() != TopAbs_FACE) {
        throw std::invalid_argument("faceOutline: it is not a face");
    }
    return occt::guarded("find the outline of a face", [&] {
        std::vector<OutlineCurve> curves;
        const TopoDS_Face f = TopoDS::Face(occt::unwrap(face));
        int index = 0;
        for (BRepTools_WireExplorer it(BRepTools::OuterWire(f), f); it.More(); it.Next()) {
            curves.push_back({occt::wrap(it.Current()), "f" + std::to_string(++index)});
        }
        return curves;
    });
}

NamedShape sweep(const Plane& plane, const std::vector<Region>& regions, const Shape& path,
                 const std::string& tag) {
    if (regions.empty()) {
        throw std::invalid_argument("sweep: there is nothing to sweep");
    }
    if (path.isNull()) {
        throw std::invalid_argument("sweep: it needs a path");
    }
    return occt::guarded("sweep", [&] {
        Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape();
        for (TopExp_Explorer it(occt::unwrap(path), TopAbs_EDGE); it.More(); it.Next()) {
            edges->Append(it.Current());
        }
        if (edges->IsEmpty()) {
            throw Error("sweep", "the path has no curves");
        }
        Handle(TopTools_HSequenceOfShape) wires;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, outlineTolerance, Standard_False,
                                                      wires);
        if (wires.IsNull() || wires->Length() != 1) {
            throw Error("sweep", "the curves of the path do not join end to end into one chain");
        }
        const TopoDS_Wire spine = TopoDS::Wire(wires->Value(1));
        std::vector<NamedShape> solids;
        for (const Region& region : regions) {
            solids.push_back(sweepRegion(
                plane, region, nullptr, tag, "sweep", [&spine](const TopoDS_Face& face) {
                    return std::make_unique<BRepOffsetAPI_MakePipe>(spine, face);
                }));
        }
        return joinAll(std::move(solids));
    });
}

namespace {

// The edges of a shape joined end to end into one wire.
TopoDS_Wire chainOf(const Shape& path, const char* operation) {
    Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape();
    for (TopExp_Explorer it(occt::unwrap(path), TopAbs_EDGE); it.More(); it.Next()) {
        edges->Append(it.Current());
    }
    if (edges->IsEmpty()) {
        throw Error(operation, "the path has no curves");
    }
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, outlineTolerance, Standard_False, wires);
    if (wires.IsNull() || wires->Length() != 1) {
        throw Error(operation, "the curves of the path do not join end to end into one chain");
    }
    return TopoDS::Wire(wires->Value(1));
}

// A helix about an axis: `radius` out, rising `pitch` a turn, for `turns` turns, starting on the
// axis's x direction.
TopoDS_Wire helixOf(const gp_Ax3& frame, double radius, double pitch, double turns) {
    const Handle(Geom_CylindricalSurface) surface = new Geom_CylindricalSurface(frame, radius);
    const gp_Dir2d way(2.0 * M_PI, pitch);
    const Handle(Geom2d_Line) line = new Geom2d_Line(gp_Pnt2d(0.0, 0.0), way);
    const double length = turns * std::hypot(2.0 * M_PI, pitch);
    TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(line, surface, 0.0, length).Edge();
    BRepLib::BuildCurves3d(edge);
    return BRepBuilderAPI_MakeWire(edge).Wire();
}

// Sweeps a closed wire along a helix, keeping it square to the axis as it goes round, into a
// solid named `tag`/side/<side>, `tag`/start/<side>, `tag`/end/<side>.
NamedShape helicalSweep(const TopoDS_Wire& spine, const TopoDS_Wire& profile, const gp_Dir& axis,
                        const std::string& tag, const std::string& side, const char* operation) {
    BRepOffsetAPI_MakePipeShell maker(spine);
    maker.SetMode(axis);
    maker.Add(profile);
    maker.Build();
    if (!maker.IsDone() || !maker.MakeSolid()) {
        throw Error(operation, "the section could not be wound round into a solid");
    }
    const TopoDS_Shape solid = maker.Shape();
    if (!hasSolid(solid)) {
        throw Error(operation, "the section could not be wound round into a solid");
    }
    requireValid(solid, operation);
    FaceNamer namer(solid);
    for (TopExp_Explorer it(profile, TopAbs_EDGE); it.More(); it.Next()) {
        namer.offerAll(maker.Generated(it.Current()), tag + "/side/" + side);
    }
    namer.offer(maker.FirstShape(), tag + "/start/" + side);
    namer.offer(maker.LastShape(), tag + "/end/" + side);
    namer.offerUnnamed([&](const TopoDS_Face&) { return tag + "/side/" + side; });
    return named(solid, namer, tag);
}

} // namespace

NamedShape pipe(const Shape& path, double diameter, double wall, const std::string& tag) {
    if (!std::isfinite(diameter) || diameter <= 1e-7) {
        throw std::invalid_argument("pipe: its diameter has to be more than zero");
    }
    if (!std::isfinite(wall) || wall < 0.0 || wall >= diameter / 2.0 - 1e-7) {
        throw std::invalid_argument("pipe: its wall has to be thinner than its radius, or 0 for "
                                    "a solid rod");
    }
    if (path.isNull()) {
        throw std::invalid_argument("pipe: it needs a path");
    }
    return occt::guarded("pipe", [&] {
        const TopoDS_Wire spine = chainOf(path, "pipe");
        // A circle square to the path where it starts.
        BRepAdaptor_CompCurve along(spine);
        gp_Pnt start;
        gp_Vec tangent;
        along.D1(along.FirstParameter(), start, tangent);
        if (tangent.Magnitude() < 1e-12) {
            throw Error("pipe", "the path has no direction where it starts");
        }
        const gp_Ax2 frame(start, gp_Dir(tangent));
        const TopoDS_Edge outer = BRepBuilderAPI_MakeEdge(gp_Circ(frame, diameter / 2.0)).Edge();
        BRepBuilderAPI_MakeFace section(BRepBuilderAPI_MakeWire(outer).Wire(), Standard_True);
        TopoDS_Edge inner;
        if (wall > 0.0) {
            inner = BRepBuilderAPI_MakeEdge(gp_Circ(frame, diameter / 2.0 - wall)).Edge();
            TopoDS_Wire hole = BRepBuilderAPI_MakeWire(inner).Wire();
            hole.Reverse();
            section.Add(hole);
        }
        ShapeFix_Face fix(section.Face());
        fix.FixOrientation();
        fix.Perform();
        const TopoDS_Face face = fix.Face();
        BRepOffsetAPI_MakePipe maker(spine, face);
        maker.Build();
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("pipe", "the circle could not be moved along the path");
        }
        const TopoDS_Shape solid = maker.Shape();
        requireValid(solid, "pipe");
        FaceNamer namer(solid);
        for (TopExp_Explorer it(face, TopAbs_EDGE); it.More(); it.Next()) {
            const double radius = BRepAdaptor_Curve(TopoDS::Edge(it.Current())).Circle().Radius();
            namer.offerAll(maker.Generated(it.Current()),
                           tag +
                               (radius > diameter / 2.0 - 1e-9 ? "/side/outside" : "/side/inside"));
        }
        namer.offer(maker.FirstShape(), tag + "/start/pipe");
        namer.offer(maker.LastShape(), tag + "/end/pipe");
        return named(solid, namer, tag);
    });
}

NamedShape coil(const Axis& axis, double diameter, double pitch, double turns, double section,
                const std::string& tag) {
    const double length =
        std::sqrt(axis.direction.x * axis.direction.x + axis.direction.y * axis.direction.y +
                  axis.direction.z * axis.direction.z);
    if (!(length > 1e-12)) {
        throw std::invalid_argument("coil: the axis needs a direction");
    }
    if (!std::isfinite(diameter) || !std::isfinite(pitch) || !std::isfinite(turns) ||
        !std::isfinite(section) || diameter <= 1e-7 || std::abs(pitch) <= 1e-7 || turns <= 1e-7 ||
        section <= 1e-7) {
        throw std::invalid_argument("coil: its diameter, pitch, turns, and section have to be "
                                    "more than zero");
    }
    if (section >= std::abs(pitch)) {
        throw std::invalid_argument("coil: the section is as thick as the pitch, so the turns "
                                    "would run into each other");
    }
    if (section >= diameter) {
        throw std::invalid_argument("coil: the section is as thick as the coil is wide");
    }
    return occt::guarded("coil", [&] {
        const gp_Dir up(axis.direction.x, axis.direction.y, axis.direction.z);
        const gp_Ax3 frame(gp_Pnt(axis.origin.x, axis.origin.y, axis.origin.z), up);
        const double radius = diameter / 2.0;
        const TopoDS_Wire spine = helixOf(frame, radius, pitch, turns);
        BRepAdaptor_CompCurve along(spine);
        gp_Pnt start;
        gp_Vec tangent;
        along.D1(along.FirstParameter(), start, tangent);
        const TopoDS_Edge round =
            BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(start, gp_Dir(tangent)), section / 2.0)).Edge();
        return helicalSweep(spine, BRepBuilderAPI_MakeWire(round).Wire(), up, tag, "coil", "coil");
    });
}

NamedShape thread(const NamedShape& body, int face, double pitch, const std::string& tag) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("thread: there is no body");
    }
    if (!std::isfinite(pitch) || pitch <= 1e-6) {
        throw std::invalid_argument("thread: its pitch has to be more than zero");
    }
    return occt::guarded("thread", [&] {
        const TopTools_IndexedMapOfShape faces = mapOf(occt::unwrap(body.shape), TopAbs_FACE);
        if (face < 0 || face >= faces.Extent()) {
            throw std::out_of_range("thread: there is no face " + std::to_string(face));
        }
        const TopoDS_Face round = TopoDS::Face(faces(face + 1));
        BRepAdaptor_Surface surface(round);
        if (surface.GetType() != GeomAbs_Cylinder) {
            throw Error("thread", "a thread goes on a cylindrical face");
        }
        const gp_Cylinder cylinder = surface.Cylinder();
        const double radius = cylinder.Radius();
        double uMin = 0.0;
        double uMax = 0.0;
        double vMin = 0.0;
        double vMax = 0.0;
        BRepTools::UVBounds(round, uMin, uMax, vMin, vMax);
        const double length = vMax - vMin;
        if (length < pitch) {
            throw Error("thread", "the face is shorter than one turn of the thread");
        }
        if (pitch > radius) {
            throw Error("thread", "the pitch is too coarse for so small a diameter");
        }
        // Outside a rod, the face looks away from the axis; inside a hole, toward it.
        gp_Pnt on;
        gp_Vec du;
        gp_Vec dv;
        surface.D1((uMin + uMax) / 2.0, (vMin + vMax) / 2.0, on, du, dv);
        gp_Vec normal = du.Crossed(dv);
        if (round.Orientation() == TopAbs_REVERSED) {
            normal.Reverse();
        }
        const gp_Ax1 line = cylinder.Axis();
        const gp_Vec out(
            gp_Pnt(line.Location().XYZ() +
                   gp_Vec(line.Direction())
                       .Multiplied(gp_Vec(line.Location(), on).Dot(gp_Vec(line.Direction())))
                       .XYZ()),
            on);
        const bool outside = normal.Dot(out) > 0.0;
        // The thread starts where the face does along the axis.
        const gp_Ax3 frame(line.Location().Translated(gp_Vec(line.Direction()) * vMin),
                           line.Direction(), cylinder.Position().XDirection());
        // Whole turns, ending within a turn of the face's far end: a helix that stops partway
        // round can leave the cut unable to close.
        const TopoDS_Wire spine = helixOf(frame, radius, pitch, std::floor(length / pitch + 1e-9));
        // A 60-degree groove, 0.6134 of the pitch deep (the external depth of ISO metric
        // threads), reaching a little past the surface so that it cuts cleanly.
        const double depth = 0.6134 * pitch;
        const double past = 0.1 * pitch;
        const double half = (depth + past) * std::tan(M_PI / 6.0);
        const gp_Pnt start = frame.Location().Translated(gp_Vec(frame.XDirection()) * radius);
        const gp_Vec radial(frame.XDirection());
        const gp_Vec axial(frame.Direction());
        const double sign = outside ? 1.0 : -1.0;
        const gp_Pnt mouthA = start.Translated(radial * (sign * past) + axial * half);
        const gp_Pnt mouthB = start.Translated(radial * (sign * past) - axial * half);
        const gp_Pnt tip = start.Translated(radial * (-sign * depth));
        const TopoDS_Wire groove =
            BRepBuilderAPI_MakePolygon(mouthA, tip, mouthB, Standard_True).Wire();
        const NamedShape cutter =
            helicalSweep(spine, groove, frame.Direction(), tag + "/thread", "groove", "thread");
        // Not combine(): a thread leaves no faces to merge, and looking for them along a long
        // helix takes minutes.
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        BRepAlgoAPI_Cut cut(occt::unwrap(body.shape), occt::unwrap(cutter.shape),
                            stoppable->Start());
        if (!cut.IsDone() || cut.HasErrors() || !hasSolid(cut.Shape())) {
            throw Error("thread", "the thread could not be cut into the face");
        }
        requireValid(cut.Shape(), "thread");
        FaceNamer namer(cut.Shape());
        namer.inherit(body, cut);
        namer.inherit(cutter, cut);
        return named(cut.Shape(), namer, tag);
    });
}

NamedShape pullSurface(const Plane& plane, const std::vector<OutlineCurve>& curves, double from,
                       double to, const std::string& tag) {
    if (curves.empty()) {
        throw Error("pull a surface", "there are no curves to pull");
    }
    if (!std::isfinite(from) || !std::isfinite(to) || std::abs(to - from) < 1e-7) {
        throw std::invalid_argument("pullSurface: the distance has to be more than zero");
    }
    return occt::guarded("pull a surface", [&] {
        const gp_Vec n(plane.normal.x, plane.normal.y, plane.normal.z);
        gp_Trsf start;
        start.SetTranslation(n * from);
        BRepBuilderAPI_Sewing sewing(outlineTolerance);
        std::vector<std::pair<TopoDS_Shape, std::string>> made;
        for (const OutlineCurve& curve : curves) {
            const TopoDS_Shape edge =
                BRepBuilderAPI_Transform(occt::unwrap(curve.edge), start, Standard_True).Shape();
            BRepPrimAPI_MakePrism prism(edge, n * (to - from));
            if (!prism.IsDone()) {
                throw Error("pull a surface", "a curve could not be pulled into a face");
            }
            for (TopExp_Explorer it(prism.Shape(), TopAbs_FACE); it.More(); it.Next()) {
                sewing.Add(it.Current());
                made.emplace_back(it.Current(), tag + "/side/" + curve.name);
            }
        }
        sewing.Perform();
        const TopoDS_Shape sewn = sewing.SewedShape();
        FaceNamer namer(sewn);
        for (const auto& [face, name] : made) {
            namer.offer(sewing.IsModified(face) ? sewing.Modified(face) : face, name);
        }
        return named(sewn, namer, tag);
    });
}

NamedShape loftSurface(const std::vector<std::vector<OutlineCurve>>& sections,
                       const std::string& tag) {
    if (sections.size() < 2) {
        throw std::invalid_argument("loftSurface: it needs two chains of curves or more");
    }
    return occt::guarded("loft a surface", [&] {
        BRepOffsetAPI_ThruSections maker(Standard_False, Standard_False, 1e-6);
        maker.CheckCompatibility(Standard_True);
        std::vector<TopoDS_Wire> wires;
        std::optional<bool> closed;
        for (const std::vector<OutlineCurve>& section : sections) {
            if (section.empty()) {
                throw Error("loft a surface", "one of its sections has no curves");
            }
            TopoDS_Compound curves;
            BRep_Builder builder;
            builder.MakeCompound(curves);
            for (const OutlineCurve& curve : section) {
                builder.Add(curves, occt::unwrap(curve.edge));
            }
            wires.push_back(chainOf(occt::wrap(curves), "loft a surface"));
            const bool shut = BRep_Tool::IsClosed(wires.back());
            if (closed.has_value() && *closed != shut) {
                throw Error("loft a surface", "its sections have to be all open or all closed");
            }
            closed = shut;
            maker.AddWire(wires.back());
        }
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        maker.Build(stoppable->Start());
        if (!maker.IsDone() || maker.Shape().IsNull()) {
            throw Error("loft a surface", "the sections could not be joined into a surface");
        }
        const TopoDS_Shape sheet = maker.Shape();
        requireValid(sheet, "loft a surface");
        FaceNamer namer(sheet);
        Region first;
        first.outer = sections.front();
        const TopTools_IndexedMapOfShape edges = mapOf(wires.front(), TopAbs_EDGE);
        for (int i = 1; i <= edges.Extent(); ++i) {
            namer.offerAll(maker.Generated(edges(i)),
                           tag + "/side/" + curveNameOf(first, TopoDS::Edge(edges(i))));
        }
        return named(sheet, namer, tag);
    });
}

NamedShape sweepSurface(const std::vector<OutlineCurve>& curves, const Shape& path,
                        const std::string& tag) {
    if (curves.empty()) {
        throw Error("sweep a surface", "there are no curves to sweep");
    }
    if (path.isNull()) {
        throw std::invalid_argument("sweepSurface: it needs a path");
    }
    return occt::guarded("sweep a surface", [&] {
        const TopoDS_Wire spine = chainOf(path, "sweep a surface");
        BRepBuilderAPI_Sewing sewing(outlineTolerance);
        std::vector<std::pair<TopoDS_Shape, std::string>> made;
        for (const OutlineCurve& curve : curves) {
            BRepOffsetAPI_MakePipe pipe(spine, occt::unwrap(curve.edge));
            pipe.Build();
            if (!pipe.IsDone()) {
                throw Error("sweep a surface", "a curve could not be swept along the path");
            }
            for (TopExp_Explorer it(pipe.Shape(), TopAbs_FACE); it.More(); it.Next()) {
                sewing.Add(it.Current());
                made.emplace_back(it.Current(), tag + "/side/" + curve.name);
            }
        }
        if (made.empty()) {
            throw Error("sweep a surface", "the curves make nothing along the path");
        }
        sewing.Perform();
        const TopoDS_Shape sewn = sewing.SewedShape();
        FaceNamer namer(sewn);
        for (const auto& [face, name] : made) {
            namer.offer(sewing.IsModified(face) ? sewing.Modified(face) : face, name);
        }
        return named(sewn, namer, tag);
    });
}

namespace {

// A point on a face, near its middle.
gp_Pnt pointOnFace(const TopoDS_Face& face) {
    const gp_Pnt middle = centerOf(face);
    const BRepExtrema_DistShapeShape nearest(BRepBuilderAPI_MakeVertex(middle).Vertex(), face);
    return nearest.IsDone() && nearest.NbSolution() > 0 ? nearest.PointOnShape2(1) : middle;
}

// Which side of the faces of `tool` a point is on: positive the way the nearest face faces.
double sideOf(const gp_Pnt& point, const TopoDS_Shape& tool) {
    const TopoDS_Vertex probe = BRepBuilderAPI_MakeVertex(point).Vertex();
    double best = std::numeric_limits<double>::max();
    double side = 0.0;
    for (TopExp_Explorer it(tool, TopAbs_FACE); it.More(); it.Next()) {
        const TopoDS_Face face = TopoDS::Face(it.Current());
        const BRepExtrema_DistShapeShape distance(probe, face);
        if (!distance.IsDone() || distance.NbSolution() == 0 || distance.Value() >= best) {
            continue;
        }
        // The face's surface, unbounded, gives the way it faces even beyond its edges.
        GeomAPI_ProjectPointOnSurf onto(point, BRep_Tool::Surface(face));
        if (onto.NbPoints() == 0) {
            continue;
        }
        double u = 0.0;
        double v = 0.0;
        onto.LowerDistanceParameters(u, v);
        const BRepAdaptor_Surface surface(face, Standard_False);
        gp_Pnt at;
        gp_Vec du;
        gp_Vec dv;
        surface.D1(u, v, at, du, dv);
        gp_Vec normal = du.Crossed(dv);
        if (normal.Magnitude() < 1e-12) {
            continue;
        }
        if (face.Orientation() == TopAbs_REVERSED) {
            normal.Reverse();
        }
        best = distance.Value();
        side = gp_Vec(at, point).Dot(normal.Normalized());
    }
    return side;
}

} // namespace

NamedShape trimSurface(const NamedShape& surface, const Shape& tool, bool otherSide,
                       const std::string& tag) {
    if (surface.shape.isNull()) {
        throw std::invalid_argument("trim: there is no surface");
    }
    if (tool.isNull()) {
        throw std::invalid_argument("trim: there is nothing to trim with");
    }
    return occt::guarded("trim", [&] {
        const TopoDS_Shape& sheet = occt::unwrap(surface.shape);
        if (TopExp_Explorer(sheet, TopAbs_SOLID).More()) {
            throw Error("trim", "it is a solid; split it, or cut it, instead");
        }
        const TopoDS_Shape& cutter = occt::unwrap(tool);
        BRepAlgoAPI_Splitter splitter;
        TopTools_ListOfShape arguments;
        arguments.Append(sheet);
        TopTools_ListOfShape tools;
        tools.Append(cutter);
        splitter.SetArguments(arguments);
        splitter.SetTools(tools);
        splitter.Build();
        if (!splitter.IsDone() || splitter.HasErrors()) {
            throw Error("trim", "the surface could not be cut with it");
        }
        const TopoDS_Shape result = splitter.Shape();
        const TopTools_IndexedMapOfShape pieces = mapOf(result, TopAbs_FACE);
        if (pieces.Extent() <= mapOf(sheet, TopAbs_FACE).Extent()) {
            throw Error("trim", "it does not cross the surface");
        }
        BRepBuilderAPI_Sewing sewing(outlineTolerance);
        std::vector<TopoDS_Shape> kept;
        for (int i = 1; i <= pieces.Extent(); ++i) {
            const double side = sideOf(pointOnFace(TopoDS::Face(pieces(i))), cutter);
            if (otherSide ? side < 0.0 : side > 0.0) {
                kept.push_back(pieces(i));
                sewing.Add(pieces(i));
            }
        }
        if (kept.empty()) {
            throw Error("trim", "nothing of the surface is left on that side");
        }
        if (static_cast<int>(kept.size()) == pieces.Extent()) {
            throw Error("trim", "all of the surface is on that side, so nothing is cut away");
        }
        sewing.Perform();
        const TopoDS_Shape sewn = sewing.SewedShape();
        // Each face's name goes to what is kept of it: a face cut down to one piece keeps its
        // name as it was, and the pieces kept of one are numbered after the first.
        const auto isKept = [&kept](const TopoDS_Shape& face) {
            return std::any_of(kept.begin(), kept.end(),
                               [&face](const TopoDS_Shape& k) { return k.IsSame(face); });
        };
        FaceNamer namer(sewn);
        const TopTools_IndexedMapOfShape faces = mapOf(sheet, TopAbs_FACE);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const std::string& name = surface.faceNames.at(static_cast<std::size_t>(i - 1));
            const TopTools_ListOfShape& modified = splitter.Modified(faces(i));
            TopTools_ListOfShape left;
            if (modified.IsEmpty()) {
                left.Append(faces(i));
            }
            for (TopTools_ListOfShape::Iterator it(modified); it.More(); it.Next()) {
                left.Append(it.Value());
            }
            TopTools_ListOfShape sewnLeft;
            for (TopTools_ListOfShape::Iterator it(left); it.More(); it.Next()) {
                if (isKept(it.Value())) {
                    sewnLeft.Append(sewing.IsModified(it.Value()) ? sewing.Modified(it.Value())
                                                                  : it.Value());
                }
            }
            namer.offerAll(sewnLeft, name);
        }
        return named(sewn, namer, tag);
    });
}

NamedShape trimSurface(const NamedShape& surface, const Plane& plane, bool otherSide,
                       const std::string& tag) {
    if (surface.shape.isNull()) {
        throw std::invalid_argument("trim: there is no surface");
    }
    double reach = 1.0;
    if (const auto box = boundingBox(surface.shape)) {
        const auto far = [](double a, double b, double o) {
            return std::max(std::abs(a - o), std::abs(b - o));
        };
        reach += std::hypot(far(box->min.x, box->max.x, plane.origin.x),
                            far(box->min.y, box->max.y, plane.origin.y),
                            far(box->min.z, box->max.z, plane.origin.z));
    }
    const Shape square = occt::guarded("trim", [&] {
        return occt::wrap(
            BRepBuilderAPI_MakeFace(toOcct(plane), -reach, reach, -reach, reach).Face());
    });
    return trimSurface(surface, square, otherSide, tag);
}

NamedShape revolveSurface(const std::vector<OutlineCurve>& curves, const Axis& axis, double angle,
                          const std::string& tag) {
    if (curves.empty()) {
        throw Error("revolve a surface", "there are no curves to turn");
    }
    const double fullTurn = 2.0 * M_PI;
    if (!std::isfinite(angle) || std::abs(angle) < 1e-9 || std::abs(angle) > fullTurn + 1e-9) {
        throw std::invalid_argument("revolveSurface: the angle must be between zero and a turn");
    }
    return occt::guarded("revolve a surface", [&] {
        const gp_Ax1 line(toOcct(axis.origin),
                          gp_Dir(axis.direction.x, axis.direction.y, axis.direction.z));
        const bool whole = std::abs(std::abs(angle) - fullTurn) < 1e-9;
        BRepBuilderAPI_Sewing sewing(outlineTolerance);
        std::vector<std::pair<TopoDS_Shape, std::string>> faces;
        for (const OutlineCurve& curve : curves) {
            const TopoDS_Shape& edge = occt::unwrap(curve.edge);
            std::unique_ptr<BRepPrimAPI_MakeRevol> made =
                whole ? std::make_unique<BRepPrimAPI_MakeRevol>(edge, line)
                      : std::make_unique<BRepPrimAPI_MakeRevol>(edge, line, angle);
            BRepPrimAPI_MakeRevol& turn = *made;
            if (!turn.IsDone()) {
                throw Error("revolve a surface", "a curve could not be turned into a face");
            }
            for (TopExp_Explorer it(turn.Shape(), TopAbs_FACE); it.More(); it.Next()) {
                sewing.Add(it.Current());
                faces.emplace_back(it.Current(), tag + "/side/" + curve.name);
            }
        }
        if (faces.empty()) {
            throw Error("revolve a surface", "the curves lie on the axis, so they make nothing");
        }
        sewing.Perform();
        const TopoDS_Shape sewn = sewing.SewedShape();
        FaceNamer namer(sewn);
        for (const auto& [face, name] : faces) {
            namer.offer(sewing.IsModified(face) ? sewing.Modified(face) : face, name);
        }
        return named(sewn, namer, tag);
    });
}

NamedShape patch(const Plane& plane, const Region& region, const std::string& tag) {
    return occt::guarded("patch", [&] {
        const TopoDS_Face face = faceOf(plane, region);
        FaceNamer namer(face);
        namer.offer(face, tag + "/patch/" + keyOf(region));
        return named(face, namer, tag);
    });
}

namespace {

// What has been sewn, as a solid if it is one shell closed all round with an inside; nothing
// otherwise.
std::optional<TopoDS_Shape> closedSolid(const TopoDS_Shape& sewn) {
    std::vector<TopoDS_Shell> shells;
    for (TopExp_Explorer it(sewn, TopAbs_SHELL); it.More(); it.Next()) {
        shells.push_back(TopoDS::Shell(it.Current()));
    }
    if (shells.size() != 1 || !BRep_Tool::IsClosed(shells.front())) {
        return std::nullopt;
    }
    BRepBuilderAPI_MakeSolid solid(shells.front());
    if (!solid.IsDone()) {
        return std::nullopt;
    }
    ShapeFix_Solid fix(solid.Solid());
    fix.Perform();
    const TopoDS_Shape closed = fix.Solid();
    if (!hasSolid(closed) || solidVolume(closed) <= 0.0) {
        return std::nullopt;
    }
    return closed;
}

} // namespace

NamedShape stitch(const std::vector<NamedShape>& pieces, double tolerance, const std::string& tag) {
    if (pieces.empty()) {
        throw std::invalid_argument("stitch: there is nothing to sew");
    }
    if (!std::isfinite(tolerance) || tolerance <= 0.0) {
        throw std::invalid_argument("stitch: the widest gap has to be more than zero");
    }
    return occt::guarded("stitch", [&] {
        BRepBuilderAPI_Sewing sewing(tolerance);
        std::vector<std::pair<TopoDS_Shape, std::string>> faces;
        for (const NamedShape& piece : pieces) {
            const TopTools_IndexedMapOfShape map = mapOf(occt::unwrap(piece.shape), TopAbs_FACE);
            for (int i = 1; i <= map.Extent(); ++i) {
                sewing.Add(map(i));
                faces.emplace_back(map(i), piece.faceNames.at(static_cast<std::size_t>(i - 1)));
            }
        }
        sewing.Perform();
        const TopoDS_Shape result = sewing.SewedShape();
        // One shell, closed all round: a solid.
        if (const std::optional<TopoDS_Shape> closed = closedSolid(result)) {
            // The same faces, in a solid: their names carry over, by where they are if a face
            // is not itself any more.
            FaceNamer namer(*closed);
            const TopTools_IndexedMapOfShape inSolid = mapOf(*closed, TopAbs_FACE);
            for (const auto& [face, name] : faces) {
                const TopoDS_Shape sewn = sewing.IsModified(face) ? sewing.Modified(face) : face;
                if (inSolid.Contains(sewn)) {
                    namer.offer(sewn, name);
                } else {
                    namer.offerUnnamedAt(pointOnFace(TopoDS::Face(sewn)), name);
                }
            }
            return named(*closed, namer, tag);
        }
        FaceNamer namer(result);
        for (const auto& [face, name] : faces) {
            namer.offer(sewing.IsModified(face) ? sewing.Modified(face) : face, name);
        }
        return named(result, namer, tag);
    });
}

namespace {

// Takes a point of a plane, in the plane's own parameters, to the parameters of round surfaces
// about one axis: round them by the arc it lies along across the axis, at `radius`, and along
// the axis as far as it is.
struct Wrapping {
    double across0 = 0.0;
    double acrossU = 0.0;
    double acrossV = 0.0;
    double along0 = 0.0;
    double alongU = 0.0;
    double alongV = 0.0;
    double radius = 1.0;

    [[nodiscard]] gp_Pnt2d operator()(const gp_Pnt2d& p) const {
        return {(across0 + acrossU * p.X() + acrossV * p.Y()) / radius,
                along0 + alongU * p.X() + alongV * p.Y()};
    }
};

// A curve of the flat face `flat`, wrapped by `wrapping` onto `round` as a curve of its own.
// The map is affine, so a spline's poles go where the points they stand for go.
Handle(Geom2d_BSplineCurve) wrappedCurve(const TopoDS_Edge& edge, const TopoDS_Face& flat,
                                         const Wrapping& wrapping) {
    double first = 0.0;
    double last = 0.0;
    const Handle(Geom2d_Curve) onFlat = BRep_Tool::CurveOnSurface(edge, flat, first, last);
    if (onFlat.IsNull()) {
        throw Error("wrap onto a face", "a curve of the outline could not be followed");
    }
    Handle(Geom2d_BSplineCurve) curve =
        Geom2dConvert::CurveToBSplineCurve(new Geom2d_TrimmedCurve(onFlat, first, last));
    for (int i = 1; i <= curve->NbPoles(); ++i) {
        curve->SetPole(i, wrapping(curve->Pole(i)));
    }
    return curve;
}

// The edge a wrapped curve makes on `surface`, with a curve in space to go with it.
TopoDS_Edge edgeOnSurface(const Handle(Geom2d_BSplineCurve)& curve,
                          const Handle(Geom_Surface)& surface) {
    BRepBuilderAPI_MakeEdge maker(curve, surface);
    if (!maker.IsDone()) {
        throw Error("wrap onto a face", "a curve of the outline could not be wrapped");
    }
    TopoDS_Edge edge = maker.Edge();
    BRepLib::BuildCurves3d(edge, 1e-6);
    return edge;
}

// Edges, in any order, joined into one closed wire.
TopoDS_Wire closedWireOf(const std::vector<TopoDS_Edge>& edges) {
    Handle(TopTools_HSequenceOfShape) sequence = new TopTools_HSequenceOfShape();
    for (const TopoDS_Edge& edge : edges) {
        sequence->Append(edge);
    }
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(sequence, outlineTolerance, Standard_False,
                                                  wires);
    if (wires.IsNull() || wires->Length() != 1 ||
        !BRep_Tool::IsClosed(TopoDS::Wire(wires->Value(1)))) {
        throw Error("wrap onto a face", "the wrapped outline does not close");
    }
    return TopoDS::Wire(wires->Value(1));
}

} // namespace

NamedShape wrapPull(const Plane& plane, const std::vector<Region>& regions, const Shape& onto,
                    double from, double to, const std::string& tag) {
    if (regions.empty()) {
        throw std::invalid_argument("wrap onto a face: there is nothing to wrap");
    }
    if (!std::isfinite(from) || !std::isfinite(to) || std::abs(to - from) < 1e-7) {
        throw std::invalid_argument("wrap onto a face: the depth must not be zero");
    }
    const TopoDS_Shape& target = occt::unwrap(onto);
    if (target.IsNull() || target.ShapeType() != TopAbs_FACE) {
        throw std::invalid_argument("wrap onto a face: there is no face to wrap onto");
    }
    return occt::guarded("wrap onto a face", [&] {
        const TopoDS_Face round = TopoDS::Face(target);
        const BRepAdaptor_Surface surface(round);
        if (surface.GetType() != GeomAbs_Cylinder) {
            throw Error("wrap onto a face", "outlines wrap onto a round face, the face of a "
                                            "cylinder");
        }
        const gp_Cylinder cylinder = surface.Cylinder();
        const double radius = cylinder.Radius();
        const gp_Ax1 axis = cylinder.Axis();
        const gp_Vec along(axis.Direction());
        const gp_Vec normal = normalOf(plane);
        if (std::abs(normal.Dot(along)) > 1e-6 * normal.Magnitude()) {
            throw Error("wrap onto a face", "the sketch's plane is not parallel to the axis of "
                                            "the round face");
        }

        // Outside a rod the face looks away from the axis, and its material is inside; inside
        // a hole, the other way round.
        double uMin = 0.0;
        double uMax = 0.0;
        double vMin = 0.0;
        double vMax = 0.0;
        BRepTools::UVBounds(round, uMin, uMax, vMin, vMax);
        gp_Pnt on;
        gp_Vec du;
        gp_Vec dv;
        surface.D1((uMin + uMax) / 2.0, (vMin + vMax) / 2.0, on, du, dv);
        gp_Vec facing = du.Crossed(dv);
        if (round.Orientation() == TopAbs_REVERSED) {
            facing.Reverse();
        }
        const gp_Pnt base = axis.Location();
        const gp_Vec fromAxis = gp_Vec(base, on) - along * gp_Vec(base, on).Dot(along);
        const double away = facing.Dot(fromAxis) > 0.0 ? 1.0 : -1.0;
        const double startRadius = radius + away * from;
        const double endRadius = radius + away * to;
        if (std::min(startRadius, endRadius) < 1e-3) {
            throw Error("wrap onto a face", "it would reach the axis of the round face");
        }

        // Round the axis from the side the plane is on: the middle of the wrap is the point of
        // the face nearest the plane.
        const gp_Pnt origin = toOcct(plane.origin);
        gp_Vec toward = normal.Normalized();
        if (gp_Vec(base, origin).Dot(toward) < 0.0) {
            toward.Reverse();
        }
        const gp_Ax3 frame(base, axis.Direction(), gp_Dir(toward));
        const gp_Vec across(frame.YDirection());
        const gp_Vec xOfPlane(plane.xDirection.x, plane.xDirection.y, plane.xDirection.z);
        const gp_Vec yOfPlane = normal.Normalized().Crossed(xOfPlane);
        Wrapping wrapping;
        wrapping.across0 = gp_Vec(base, origin).Dot(across);
        wrapping.acrossU = xOfPlane.Dot(across);
        wrapping.acrossV = yOfPlane.Dot(across);
        wrapping.along0 = gp_Vec(base, origin).Dot(along);
        wrapping.alongU = xOfPlane.Dot(along);
        wrapping.alongV = yOfPlane.Dot(along);
        wrapping.radius = radius;

        const Handle(Geom_Surface) start = new Geom_CylindricalSurface(frame, startRadius);
        const Handle(Geom_Surface) end = new Geom_CylindricalSurface(frame, endRadius);

        std::vector<NamedShape> solids;
        for (const Region& region : regions) {
            const TopoDS_Face flat = faceOf(plane, region);
            const TopoDS_Wire outer = BRepTools::OuterWire(flat);
            std::vector<std::pair<TopoDS_Shape, std::string>> faces;
            BRepBuilderAPI_MakeFace startFace;
            BRepBuilderAPI_MakeFace endFace;
            double low = std::numeric_limits<double>::infinity();
            double high = -std::numeric_limits<double>::infinity();
            bool first = true;
            // The outer wire first, so that the faces start from it.
            std::vector<TopoDS_Wire> wires{outer};
            for (TopExp_Explorer it(flat, TopAbs_WIRE); it.More(); it.Next()) {
                if (!it.Current().IsSame(outer)) {
                    wires.push_back(TopoDS::Wire(it.Current()));
                }
            }
            for (const TopoDS_Wire& wire : wires) {
                std::vector<TopoDS_Edge> startEdges;
                std::vector<TopoDS_Edge> endEdges;
                for (TopExp_Explorer it(wire, TopAbs_EDGE); it.More(); it.Next()) {
                    const TopoDS_Edge& edge = TopoDS::Edge(it.Current());
                    const Handle(Geom2d_BSplineCurve) curve = wrappedCurve(edge, flat, wrapping);
                    for (int i = 1; i <= curve->NbPoles(); ++i) {
                        low = std::min(low, curve->Pole(i).X());
                        high = std::max(high, curve->Pole(i).X());
                    }
                    const TopoDS_Edge inner = edgeOnSurface(curve, start);
                    const TopoDS_Edge outerEdge = edgeOnSurface(curve, end);
                    startEdges.push_back(inner);
                    endEdges.push_back(outerEdge);
                    faces.emplace_back(BRepFill::Face(inner, outerEdge),
                                       tag + "/side/" + curveNameOf(region, edge));
                }
                const TopoDS_Wire startWire = closedWireOf(startEdges);
                const TopoDS_Wire endWire = closedWireOf(endEdges);
                if (first) {
                    startFace.Init(start, Standard_False, Precision::Confusion());
                    endFace.Init(end, Standard_False, Precision::Confusion());
                    first = false;
                }
                startFace.Add(startWire);
                endFace.Add(endWire);
            }
            // The poles of a curve hold it within them: past a whole turn, the wrap would
            // overlap itself.
            if (high - low >= 2.0 * M_PI - 1e-6) {
                throw Error("wrap onto a face", "the outline is wider than the way round the "
                                                "face");
            }
            const std::string key = keyOf(region);
            for (auto [maker, name] : {std::pair{&startFace, tag + "/start/" + key},
                                       std::pair{&endFace, tag + "/end/" + key}}) {
                if (!maker->IsDone()) {
                    throw Error("wrap onto a face", "the wrapped outline does not bound a face");
                }
                // Holes the other way round from the outline, whichever way they came.
                ShapeFix_Face fix(maker->Face());
                fix.FixOrientation();
                fix.Perform();
                faces.emplace_back(fix.Face(), name);
            }

            BRepBuilderAPI_Sewing sewing(1e-4);
            for (const auto& [face, name] : faces) {
                sewing.Add(face);
            }
            sewing.Perform();
            const std::optional<TopoDS_Shape> solid = closedSolid(sewing.SewedShape());
            if (!solid) {
                throw Error("wrap onto a face", "the wrapped outline could not be made into a "
                                                "solid");
            }
            requireValid(*solid, "wrap onto a face");
            FaceNamer namer(*solid);
            const TopTools_IndexedMapOfShape inSolid = mapOf(*solid, TopAbs_FACE);
            for (const auto& [face, name] : faces) {
                const TopoDS_Shape sewn = sewing.IsModified(face) ? sewing.Modified(face) : face;
                if (inSolid.Contains(sewn)) {
                    namer.offer(sewn, name);
                } else {
                    namer.offerUnnamedAt(pointOnFace(TopoDS::Face(face)), name);
                }
            }
            solids.push_back(named(*solid, namer, tag));
        }
        return joinAll(std::move(solids));
    });
}

NamedShape thicken(const NamedShape& surface, double thickness, const std::string& tag) {
    if (surface.shape.isNull()) {
        throw std::invalid_argument("thicken: there is no surface");
    }
    if (!std::isfinite(thickness) || std::abs(thickness) < 1e-7) {
        throw std::invalid_argument("thicken: the thickness has to be other than zero");
    }
    return occt::guarded("thicken", [&] {
        // Offset in its thickening mode, joined at the corners, so that a surface of several
        // faces thickens as one. The simple way, face by face, leaves the corners out.
        BRepOffset_MakeOffset maker;
        maker.Initialize(occt::unwrap(surface.shape), thickness, 1e-6, BRepOffset_Skin,
                         Standard_False, Standard_False, GeomAbs_Intersection, Standard_True);
        maker.MakeOffsetShape();
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("thicken", "the surface could not be thickened that much");
        }
        TopoDS_Shape solid = maker.Shape();
        // Inside out, as it comes for some surfaces: turned the right way.
        if (solidVolume(solid) < 0.0) {
            solid.Reverse();
        }
        requireValid(solid, "thicken");
        // The faces it starts from keep their names; the others are named after where they
        // are, in the order of where they are.
        FaceNamer namer(solid);
        const TopTools_IndexedMapOfShape faces = mapOf(occt::unwrap(surface.shape), TopAbs_FACE);
        for (int i = 1; i <= faces.Extent(); ++i) {
            namer.offerUnnamedAt(centerOf(faces(i)),
                                 surface.faceNames.at(static_cast<std::size_t>(i - 1)));
        }
        return named(solid, namer, tag);
    });
}

NamedShape offsetSurface(const NamedShape& surface, double distance, const std::string& tag) {
    if (surface.shape.isNull()) {
        throw std::invalid_argument("offsetSurface: there is no surface");
    }
    if (!std::isfinite(distance) || std::abs(distance) < 1e-7) {
        throw std::invalid_argument("offsetSurface: the distance has to be other than zero");
    }
    return occt::guarded("offset a surface", [&] {
        BRepOffsetAPI_MakeOffsetShape maker;
        maker.PerformByJoin(occt::unwrap(surface.shape), distance, 1e-6, BRepOffset_Skin,
                            Standard_False, Standard_False, GeomAbs_Intersection);
        if (!maker.IsDone() || maker.Shape().IsNull()) {
            throw Error("offset a surface", "the surface could not be offset that far");
        }
        FaceNamer namer(maker.Shape());
        namer.inherit(surface, maker);
        return named(maker.Shape(), namer, tag);
    });
}

namespace {

// One extension of a surface: the face carried on from a border edge.
TopoDS_Face extensionFace(const TopoDS_Edge& edge, const TopoDS_Face& face, double distance) {
    double first = 0.0;
    double last = 0.0;
    const Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, first, last);
    if (curve.IsNull()) {
        throw Error("extend", "an edge it extends has no curve");
    }
    // The edge as the face goes round it: the face is on its left, seen from the side the
    // face's normal points to, so out of the face is along the edge crossed with the normal.
    TopAbs_Orientation orientation = TopAbs_FORWARD;
    for (TopExp_Explorer it(face, TopAbs_EDGE); it.More(); it.Next()) {
        if (it.Current().IsSame(edge)) {
            orientation = it.Current().Orientation();
            break;
        }
    }
    const double forward = orientation == TopAbs_REVERSED ? -1.0 : 1.0;
    const BRepAdaptor_Curve2d onFace(edge, face);
    const BRepGProp_Face normals(face);
    // Where the edge goes, and the way out of the face there, at points along it.
    constexpr int samples = 24;
    std::vector<double> at;
    std::vector<gp_Pnt> points;
    std::vector<gp_Vec> outward;
    for (int i = 0; i <= samples; ++i) {
        const double t = first + (last - first) * i / samples;
        gp_Pnt point;
        gp_Vec tangent;
        curve->D1(t, point, tangent);
        const gp_Pnt2d uv = onFace.Value(t);
        gp_Pnt onSurface;
        gp_Vec normal;
        normals.Normal(uv.X(), uv.Y(), onSurface, normal);
        gp_Vec out = tangent.Crossed(normal) * forward;
        if (out.Magnitude() < 1e-12) {
            throw Error("extend", "the surface has no one way out at an edge it extends");
        }
        out.Normalize();
        at.push_back(t);
        points.push_back(point);
        outward.push_back(out);
    }
    const TopoDS_Edge start = BRepBuilderAPI_MakeEdge(curve, first, last).Edge();
    const bool closed = BRep_Tool::IsClosed(edge) || points.front().Distance(points.back()) < 1e-7;

    // The same way out all along it: the edge pulled straight that way, which keeps lines
    // lines and circles circles.
    const bool straight = std::all_of(outward.begin(), outward.end(), [&](const gp_Vec& out) {
        return out.IsParallel(outward.front(), 1e-7) && out.Dot(outward.front()) > 0.0;
    });
    if (straight) {
        BRepPrimAPI_MakePrism prism(start, outward.front() * distance);
        if (!prism.IsDone()) {
            throw Error("extend", "an edge could not be carried on");
        }
        for (TopExp_Explorer it(prism.Shape(), TopAbs_FACE); it.More(); it.Next()) {
            return TopoDS::Face(it.Current());
        }
        throw Error("extend", "an edge could not be carried on");
    }

    // On a flat face, a curve the same distance from the edge all along it, in its plane.
    const BRepAdaptor_Surface surface(face);
    if (surface.GetType() == GeomAbs_Plane) {
        gp_Vec normal = gp_Vec(surface.Plane().Axis().Direction());
        if (face.Orientation() == TopAbs_REVERSED) {
            normal.Reverse();
        }
        // An offset curve moves along its tangent crossed with the direction given.
        const Handle(Geom_Curve) away = new Geom_OffsetCurve(
            new Geom_TrimmedCurve(curve, first, last), distance * forward, gp_Dir(normal));
        const TopoDS_Edge end = BRepBuilderAPI_MakeEdge(away).Edge();
        TopoDS_Face made;
        if (closed) {
            // A ring: the edge inside or outside of the curve.
            BRepBuilderAPI_MakeFace ring(surface.Plane(), BRepBuilderAPI_MakeWire(end).Wire());
            ring.Add(BRepBuilderAPI_MakeWire(start).Wire());
            if (!ring.IsDone()) {
                throw Error("extend", "an edge could not be carried on");
            }
            ShapeFix_Face fix(ring.Face());
            fix.FixOrientation();
            fix.Perform();
            made = fix.Face();
        } else {
            const gp_Pnt endFirst = away->Value(away->FirstParameter());
            const gp_Pnt endLast = away->Value(away->LastParameter());
            BRepBuilderAPI_MakeWire wire;
            wire.Add(start);
            wire.Add(BRepBuilderAPI_MakeEdge(points.back(), endLast).Edge());
            wire.Add(TopoDS::Edge(end.Reversed()));
            wire.Add(BRepBuilderAPI_MakeEdge(endFirst, points.front()).Edge());
            if (!wire.IsDone()) {
                throw Error("extend", "an edge could not be carried on");
            }
            BRepBuilderAPI_MakeFace flat(surface.Plane(), wire.Wire(), Standard_True);
            if (!flat.IsDone()) {
                throw Error("extend", "an edge could not be carried on");
            }
            made = flat.Face();
        }
        if (made.IsNull() || !BRepCheck_Analyzer(made).IsValid()) {
            throw Error("extend", "the surface cannot be carried on that far there");
        }
        return made;
    }

    // Otherwise, ruled from the edge to a curve through the points carried out from it.
    TColgp_Array1OfPnt ends(1, static_cast<int>(points.size()));
    TColStd_Array1OfReal parameters(1, static_cast<int>(points.size()));
    for (std::size_t i = 0; i < points.size(); ++i) {
        ends.SetValue(static_cast<int>(i) + 1, points[i].Translated(outward[i] * distance));
        parameters.SetValue(static_cast<int>(i) + 1, at[i]);
    }
    if (closed) {
        // The curve has to close where the edge does.
        ends.SetValue(ends.Upper(), ends.Value(ends.Lower()));
    }
    GeomAPI_PointsToBSpline through(ends, parameters, 3, 8, GeomAbs_C2, 1e-6);
    if (!through.IsDone()) {
        throw Error("extend", "an edge could not be carried on");
    }
    const TopoDS_Edge end = BRepBuilderAPI_MakeEdge(through.Curve()).Edge();
    const TopoDS_Face ruled = BRepFill::Face(start, end);
    if (ruled.IsNull()) {
        throw Error("extend", "an edge could not be carried on");
    }
    return ruled;
}

} // namespace

NamedShape extendSurface(const NamedShape& surface, const std::vector<int>& edges, double distance,
                         const std::string& tag) {
    if (surface.shape.isNull()) {
        throw std::invalid_argument("extendSurface: there is no surface");
    }
    if (!std::isfinite(distance) || distance <= 1e-7) {
        throw std::invalid_argument("extendSurface: the distance has to be more than zero");
    }
    return occt::guarded("extend", [&] {
        const TopoDS_Shape& sheet = occt::unwrap(surface.shape);
        if (TopExp_Explorer(sheet, TopAbs_SOLID).More()) {
            throw Error("extend", "it is a solid; only a surface can be extended");
        }
        if (edges.empty()) {
            throw Error("extend", "there are no edges to extend");
        }
        const TopTools_IndexedMapOfShape allEdges = mapOf(sheet, TopAbs_EDGE);
        TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
        TopExp::MapShapesAndAncestors(sheet, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);

        // Each face carried on from its edge.
        std::vector<TopoDS_Face> extensions;
        std::vector<TopoDS_Shape> picked;
        for (const int index : edges) {
            if (index < 0 || index >= allEdges.Extent()) {
                throw std::invalid_argument("extendSurface: there is no such edge");
            }
            const TopoDS_Edge edge = TopoDS::Edge(allEdges(index + 1));
            if (std::any_of(picked.begin(), picked.end(),
                            [&edge](const TopoDS_Shape& e) { return e.IsSame(edge); })) {
                continue;
            }
            picked.push_back(edge);
            const int at = facesOfEdge.FindIndex(edge);
            TopTools_IndexedMapOfShape around;
            if (at > 0) {
                for (TopTools_ListOfShape::Iterator it(facesOfEdge(at)); it.More(); it.Next()) {
                    around.Add(it.Value());
                }
            }
            if (around.Extent() != 1 || BRep_Tool::IsClosed(edge, TopoDS::Face(around(1))) ||
                BRep_Tool::Degenerated(edge)) {
                throw Error("extend", "an edge it extends is not on the border of the surface");
            }
            extensions.push_back(extensionFace(edge, TopoDS::Face(around(1)), distance));
        }

        // Sewn on to the surface.
        BRepBuilderAPI_Sewing sewing(outlineTolerance);
        const TopTools_IndexedMapOfShape faces = mapOf(sheet, TopAbs_FACE);
        for (int i = 1; i <= faces.Extent(); ++i) {
            sewing.Add(faces(i));
        }
        for (const TopoDS_Face& extension : extensions) {
            sewing.Add(extension);
        }
        sewing.Perform();
        const TopoDS_Shape sewn = sewing.SewedShape();
        const auto sewnOf = [&sewing](const TopoDS_Shape& face) {
            return sewing.IsModified(face) ? sewing.Modified(face) : face;
        };
        TopTools_IndexedMapOfShape added;
        for (const TopoDS_Face& extension : extensions) {
            added.Add(sewnOf(extension));
        }

        // An extension that goes on in the face it came from, such as a flat face carried on
        // flat, becomes part of that face. Nothing else is merged: only across the edges
        // extended.
        ShapeUpgrade_UnifySameDomain unify(sewn, Standard_True, Standard_True, Standard_False);
        TopTools_IndexedDataMapOfShapeListOfShape sewnFacesOfEdge;
        TopExp::MapShapesAndAncestors(sewn, TopAbs_EDGE, TopAbs_FACE, sewnFacesOfEdge);
        TopTools_MapOfShape keep;
        for (int i = 1; i <= sewnFacesOfEdge.Extent(); ++i) {
            int fromExtension = 0;
            int fromSurface = 0;
            for (TopTools_ListOfShape::Iterator it(sewnFacesOfEdge(i)); it.More(); it.Next()) {
                (added.Contains(it.Value()) ? fromExtension : fromSurface) += 1;
            }
            if (fromExtension != 1 || fromSurface != 1) {
                keep.Add(sewnFacesOfEdge.FindKey(i));
            }
        }
        unify.KeepShapes(keep);
        unify.Build();
        const TopoDS_Shape result = unify.Shape();
        const Handle(BRepTools_History) history = unify.History();
        const auto finalOf = [&history](const TopoDS_Shape& face) {
            TopTools_ListOfShape now;
            if (history.IsNull() ||
                (!history->IsRemoved(face) && history->Modified(face).IsEmpty())) {
                now.Append(face);
            } else {
                for (TopTools_ListOfShape::Iterator it(history->Modified(face)); it.More();
                     it.Next()) {
                    now.Append(it.Value());
                }
            }
            return now;
        };

        // The surface's faces keep their names, grown or not; what is new of an extension is
        // named after the order the edges were given in.
        FaceNamer namer(result);
        for (int i = 1; i <= faces.Extent(); ++i) {
            namer.offerAll(finalOf(sewnOf(faces(i))),
                           surface.faceNames.at(static_cast<std::size_t>(i - 1)));
        }
        std::vector<std::pair<TopoDS_Shape, std::string>> extensionNames;
        for (std::size_t i = 0; i < extensions.size(); ++i) {
            const TopTools_ListOfShape now = finalOf(sewnOf(extensions[i]));
            for (TopTools_ListOfShape::Iterator it(now); it.More(); it.Next()) {
                extensionNames.emplace_back(it.Value(), tag + "/extend/" + std::to_string(i + 1));
            }
        }
        namer.offerUnnamed([&extensionNames](const TopoDS_Face& face) {
            for (const auto& [made, name] : extensionNames) {
                if (made.IsSame(face)) {
                    return name;
                }
            }
            return std::string();
        });
        if (result.IsNull() || !BRepCheck_Analyzer(result).IsValid()) {
            throw Error("extend", "the surface cannot be carried on that far");
        }
        return named(result, namer, tag);
    });
}

NamedShape fillSurface(const NamedShape& surface, const std::vector<int>& edges, bool tangent,
                       const std::string& tag) {
    if (surface.shape.isNull()) {
        throw std::invalid_argument("fillSurface: there is no surface");
    }
    return occt::guarded("fill", [&] {
        const TopoDS_Shape& sheet = occt::unwrap(surface.shape);
        if (TopExp_Explorer(sheet, TopAbs_SOLID).More()) {
            throw Error("fill", "it is a solid, which has no gaps to fill");
        }
        if (edges.empty()) {
            throw Error("fill", "there are no edges to fill between");
        }
        const TopTools_IndexedMapOfShape allEdges = mapOf(sheet, TopAbs_EDGE);
        TopTools_IndexedDataMapOfShapeListOfShape facesOfEdge;
        TopExp::MapShapesAndAncestors(sheet, TopAbs_EDGE, TopAbs_FACE, facesOfEdge);
        // The face each edge is on, to be smooth with.
        TopTools_IndexedDataMapOfShapeShape faceOf;
        Handle(TopTools_HSequenceOfShape) border = new TopTools_HSequenceOfShape();
        for (const int index : edges) {
            if (index < 0 || index >= allEdges.Extent()) {
                throw std::invalid_argument("fillSurface: there is no such edge");
            }
            const TopoDS_Edge edge = TopoDS::Edge(allEdges(index + 1));
            if (faceOf.Contains(edge)) {
                continue;
            }
            const int at = facesOfEdge.FindIndex(edge);
            TopTools_IndexedMapOfShape around;
            if (at > 0) {
                for (TopTools_ListOfShape::Iterator it(facesOfEdge(at)); it.More(); it.Next()) {
                    around.Add(it.Value());
                }
            }
            if (around.Extent() != 1 || BRep_Tool::IsClosed(edge, TopoDS::Face(around(1))) ||
                BRep_Tool::Degenerated(edge)) {
                throw Error("fill", "an edge it fills to is not on the border of the surface");
            }
            faceOf.Add(edge, around(1));
            border->Append(edge);
        }

        // The edges, joined end to end into rings; each has to close.
        Handle(TopTools_HSequenceOfShape) rings;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(border, outlineTolerance, Standard_True,
                                                      rings);
        if (rings.IsNull() || rings->IsEmpty()) {
            throw Error("fill", "the edges could not be followed");
        }
        std::vector<TopoDS_Face> fills;
        for (int i = 1; i <= rings->Length(); ++i) {
            const TopoDS_Wire ring = TopoDS::Wire(rings->Value(i));
            TopoDS_Vertex first;
            TopoDS_Vertex last;
            TopExp::Vertices(ring, first, last);
            if (first.IsNull() || last.IsNull() || !first.IsSame(last)) {
                throw Error("fill", "the edges picked do not go all the way round a gap");
            }
            // In one plane, and not to be smooth with the faces round it: a flat face.
            if (!tangent) {
                BRepBuilderAPI_MakeFace flat(ring, Standard_True);
                if (flat.IsDone()) {
                    fills.push_back(flat.Face());
                    continue;
                }
            }
            BRepOffsetAPI_MakeFilling filling;
            for (TopExp_Explorer it(ring, TopAbs_EDGE); it.More(); it.Next()) {
                const TopoDS_Edge edge = TopoDS::Edge(it.Current());
                const int at = faceOf.FindIndex(edge);
                if (tangent && at > 0) {
                    filling.Add(edge, TopoDS::Face(faceOf(at)), GeomAbs_G1);
                } else {
                    filling.Add(edge, GeomAbs_C0);
                }
            }
            filling.Build();
            if (!filling.IsDone() || filling.Shape().IsNull()) {
                throw Error("fill", "the gap could not be filled");
            }
            for (TopExp_Explorer it(filling.Shape(), TopAbs_FACE); it.More(); it.Next()) {
                fills.push_back(TopoDS::Face(it.Current()));
                break;
            }
        }

        // Sewn on; closed all round, a solid.
        BRepBuilderAPI_Sewing sewing(1e-4);
        const TopTools_IndexedMapOfShape faces = mapOf(sheet, TopAbs_FACE);
        for (int i = 1; i <= faces.Extent(); ++i) {
            sewing.Add(faces(i));
        }
        for (const TopoDS_Face& fill : fills) {
            sewing.Add(fill);
        }
        sewing.Perform();
        const TopoDS_Shape sewn = sewing.SewedShape();
        const auto sewnOf = [&sewing](const TopoDS_Shape& face) {
            return sewing.IsModified(face) ? sewing.Modified(face) : face;
        };
        // The fills in order of where they are, so their names do not depend on how the edges
        // were found.
        std::vector<TopoDS_Shape> made;
        for (const TopoDS_Face& fill : fills) {
            made.push_back(sewnOf(fill));
        }
        std::sort(made.begin(), made.end(), [](const TopoDS_Shape& a, const TopoDS_Shape& b) {
            return placeKey(centerOf(a)) < placeKey(centerOf(b));
        });
        const std::optional<TopoDS_Shape> closed = closedSolid(sewn);
        const TopoDS_Shape result = closed.has_value() ? *closed : sewn;
        FaceNamer namer(result);
        const TopTools_IndexedMapOfShape resultFaces = mapOf(result, TopAbs_FACE);
        // Each face is most likely still itself in the solid; if not, the face where it was.
        const auto offer = [&](const TopoDS_Shape& face, const std::string& name) {
            if (resultFaces.Contains(face)) {
                namer.offer(face, name);
            } else {
                namer.offerUnnamedAt(pointOnFace(TopoDS::Face(face)), name);
            }
        };
        for (int i = 1; i <= faces.Extent(); ++i) {
            offer(sewnOf(faces(i)), surface.faceNames.at(static_cast<std::size_t>(i - 1)));
        }
        for (std::size_t i = 0; i < made.size(); ++i) {
            offer(made[i], tag + "/fill/" + std::to_string(i + 1));
        }
        if (!BRepCheck_Analyzer(result).IsValid()) {
            throw Error("fill", "the gap could not be filled");
        }
        return named(result, namer, tag);
    });
}

NamedShape combine(const NamedShape& body, const NamedShape& tool, Combination how) {
    if (body.shape.isNull() || tool.shape.isNull()) {
        throw std::invalid_argument("combine: both shapes are needed");
    }
    return occt::guarded("combine", [&] {
        const TopoDS_Shape& first = occt::unwrap(body.shape);
        const TopoDS_Shape& second = occt::unwrap(tool.shape);
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        std::unique_ptr<BRepAlgoAPI_BooleanOperation> operation;
        switch (how) {
        case Combination::Join:
            operation = std::make_unique<BRepAlgoAPI_Fuse>(first, second, stoppable->Start());
            break;
        case Combination::Cut:
            operation = std::make_unique<BRepAlgoAPI_Cut>(first, second, stoppable->Start());
            break;
        case Combination::Intersect:
            operation = std::make_unique<BRepAlgoAPI_Common>(first, second, stoppable->Start());
            break;
        }
        if (!operation->IsDone() || operation->HasErrors()) {
            throw Error("combine", "the two shapes could not be combined");
        }
        // Faces left lying in one plane, and edges left in one line, become one. Not where
        // there are large spline faces, such as a thread's or a coil's: looking for faces to
        // merge along them takes minutes, and they have none.
        if (!hasHeavyFaces(first) && !hasHeavyFaces(second)) {
            operation->SimplifyResult();
        }
        const TopoDS_Shape result = operation->Shape();
        if (!hasSolid(result)) {
            throw Error("combine", how == Combination::Cut ? "the cut leaves nothing of the body"
                                   : how == Combination::Intersect
                                       ? "the two do not overlap"
                                       : "joining them produced no solid");
        }
        requireValid(result, "combine");
        FaceNamer namer(result);
        namer.inherit(body, *operation);
        namer.inherit(tool, *operation);
        return named(result, namer, "combined");
    });
}

NamedShape fillet(const NamedShape& body, const std::vector<int>& edges, double radius,
                  const std::string& tag) {
    if (edges.empty()) {
        throw std::invalid_argument("fillet: there are no edges to round");
    }
    if (!std::isfinite(radius) || radius <= 1e-7) {
        throw std::invalid_argument("fillet: the radius must be greater than zero");
    }
    return occt::guarded("fillet", [&] {
        const TopTools_IndexedMapOfShape all = mapOf(occt::unwrap(body.shape), TopAbs_EDGE);
        BRepFilletAPI_MakeFillet maker(occt::unwrap(body.shape));
        for (const int edge : edges) {
            maker.Add(radius, edgeAt(all, edge, "fillet"));
        }
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        maker.Build(stoppable->Start());
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("fillet", "the radius does not fit these edges");
        }
        requireValid(maker.Shape(), "fillet");
        return namedAfterEdges(body, maker, tag);
    });
}

NamedShape chamfer(const NamedShape& body, const std::vector<int>& edges, double distance,
                   const std::string& tag, double distance2) {
    if (edges.empty()) {
        throw std::invalid_argument("chamfer: there are no edges to bevel");
    }
    if (!std::isfinite(distance) || distance <= 1e-7) {
        throw std::invalid_argument("chamfer: the distance must be greater than zero");
    }
    return occt::guarded("chamfer", [&] {
        const TopTools_IndexedMapOfShape all = mapOf(occt::unwrap(body.shape), TopAbs_EDGE);
        if (!std::isfinite(distance2) || distance2 < 0.0) {
            throw std::invalid_argument("chamfer: the second distance must not be negative");
        }
        BRepFilletAPI_MakeChamfer maker(occt::unwrap(body.shape));
        TopTools_IndexedDataMapOfShapeListOfShape faces;
        TopExp::MapShapesAndAncestors(occt::unwrap(body.shape), TopAbs_EDGE, TopAbs_FACE, faces);
        for (const int edge : edges) {
            const TopoDS_Edge chosen = edgeAt(all, edge, "chamfer");
            if (distance2 > 1e-7 && faces.Contains(chosen) &&
                !faces.FindFromKey(chosen).IsEmpty()) {
                // Measured from the first face at the edge, and the other on the other face.
                maker.Add(distance, distance2, chosen,
                          TopoDS::Face(faces.FindFromKey(chosen).First()));
            } else {
                maker.Add(distance, chosen);
            }
        }
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        maker.Build(stoppable->Start());
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("chamfer", "the distance does not fit these edges");
        }
        requireValid(maker.Shape(), "chamfer");
        return namedAfterEdges(body, maker, tag);
    });
}

NamedShape shell(const NamedShape& body, const std::vector<int>& openFaces, double thickness,
                 const std::string& tag) {
    if (!std::isfinite(thickness) || thickness <= 1e-7) {
        throw std::invalid_argument("shell: the thickness must be greater than zero");
    }
    return occt::guarded("shell", [&] {
        const TopoDS_Shape& solid = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape faces = mapOf(solid, TopAbs_FACE);
        TopTools_ListOfShape open;
        for (const int face : openFaces) {
            if (face < 0 || face >= faces.Extent()) {
                throw std::out_of_range("shell: there is no face " + std::to_string(face));
            }
            open.Append(faces(face + 1));
        }
        BRepOffsetAPI_MakeThickSolid maker;
        // Inward, so that the outside keeps its size.
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        maker.MakeThickSolidByJoin(solid, open, -thickness, 1e-6, BRepOffset_Skin, Standard_False,
                                   Standard_False, GeomAbs_Arc, Standard_False, stoppable->Start());
        if (!maker.IsDone() || !hasSolid(maker.Shape())) {
            throw Error("shell", "the walls are too thick for this body");
        }
        requireValid(maker.Shape(), "shell");
        // Where walls that thick cannot fit, some versions of OCCT still return a solid, its
        // walls passing through each other. A hollowed solid is smaller than the solid, and
        // lies inside it.
        const double was = solidVolume(solid);
        const double now = solidVolume(maker.Shape());
        bool hollowed = now > 1e-9 * was && now < was * (1.0 - 1e-9);
        if (hollowed) {
            BRepAlgoAPI_Common inside(maker.Shape(), solid);
            inside.Build();
            hollowed = inside.IsDone() && std::abs(solidVolume(inside.Shape()) - now) <= 1e-6 * was;
        }
        if (!hollowed) {
            throw Error("shell", "the walls are too thick for this body");
        }
        const TopoDS_Shape result = maker.Shape();
        FaceNamer namer(result);
        namer.inherit(body, maker);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopTools_ListOfShape& made = maker.Generated(faces(i));
            if (!made.IsEmpty()) {
                namer.offerAll(made,
                               tag + "/inner/" +
                                   digest(body.faceNames.at(static_cast<std::size_t>(i - 1))));
            }
        }
        return named(result, namer, tag);
    });
}

NamedShape holeTool(const Point& start, const Vector& direction, const HoleShape& shape,
                    double through, const std::string& tag, const std::string& name) {
    const double length = std::sqrt(direction.x * direction.x + direction.y * direction.y +
                                    direction.z * direction.z);
    if (!std::isfinite(length) || length < 1e-12) {
        throw std::invalid_argument("hole: it needs a direction");
    }
    const double r = shape.diameter / 2.0;
    if (!std::isfinite(r) || r <= 1e-7) {
        throw std::invalid_argument("the diameter has to be more than zero");
    }
    const bool isThrough = through > 0.0;
    const double depth = isThrough ? through : shape.depth;
    if (!std::isfinite(depth) || depth <= 1e-7) {
        throw std::invalid_argument("the depth has to be more than zero");
    }
    const gp_Dir down(direction.x / length, direction.y / length, direction.z / length);
    // A plane that holds the hole's axis: u across it, v up it, out of the hole.
    gp_Dir across = std::abs(down.X()) < 0.9 ? gp_Dir(1.0, 0.0, 0.0) : gp_Dir(0.0, 1.0, 0.0);
    across = gp_Dir(gp_Vec(across) - gp_Vec(down) * gp_Vec(across).Dot(gp_Vec(down)));
    const gp_Dir up = down.Reversed();
    const gp_Dir normal = across.Crossed(up);
    Plane section;
    section.origin = start;
    section.normal = {normal.X(), normal.Y(), normal.Z()};
    section.xDirection = {across.X(), across.Y(), across.Z()};

    // The outline of half the hole, from its middle at the top round to its middle at the
    // bottom, as (u, v) and the name of the curve that ends there.
    std::vector<std::pair<std::pair<double, double>, std::string>> outline;
    outline.push_back({{0.0, 0.0}, ""});
    const double head = shape.headDiameter / 2.0;
    if (shape.kind == HoleKind::Counterbore) {
        if (!std::isfinite(head) || head <= r + 1e-7) {
            throw std::invalid_argument("the counterbore has to be wider than the hole");
        }
        if (!std::isfinite(shape.headDepth) || shape.headDepth <= 1e-7 ||
            shape.headDepth >= depth - 1e-7) {
            throw std::invalid_argument(
                "the counterbore has to be deeper than zero and less deep than the hole");
        }
        outline.push_back({{head, 0.0}, "top"});
        outline.push_back({{head, -shape.headDepth}, "counterbore"});
        outline.push_back({{r, -shape.headDepth}, "shoulder"});
    } else if (shape.kind == HoleKind::Countersink) {
        const double half = shape.countersinkAngle / 2.0 * M_PI / 180.0;
        if (!std::isfinite(head) || head <= r + 1e-7) {
            throw std::invalid_argument("the countersink has to be wider than the hole");
        }
        if (!std::isfinite(half) || half <= 1e-3 || half >= M_PI / 2.0 - 1e-3) {
            throw std::invalid_argument("the countersink angle has to be between 0 and 180");
        }
        const double sinkDepth = (head - r) / std::tan(half);
        if (sinkDepth >= depth - 1e-7) {
            throw std::invalid_argument("the countersink has to be less deep than the hole");
        }
        outline.push_back({{head, 0.0}, "top"});
        outline.push_back({{r, -sinkDepth}, "countersink"});
    } else {
        outline.push_back({{r, 0.0}, "top"});
    }
    outline.push_back({{r, -depth}, "bore"});
    const double tip = shape.tipAngle / 2.0 * M_PI / 180.0;
    if (!isThrough && std::isfinite(tip) && tip > 1e-3 && tip < M_PI / 2.0 - 1e-3) {
        outline.push_back({{0.0, -depth - r / std::tan(tip)}, "tip"});
    } else {
        outline.push_back({{0.0, -depth}, "floor"});
    }

    Region region;
    for (std::size_t i = 1; i <= outline.size(); ++i) {
        const auto& from = outline[i - 1].first;
        const auto& to = outline[i % outline.size()].first;
        const std::string part = i < outline.size() ? outline[i].second : std::string("axis");
        region.outer.push_back({makeSegment(toWorld(section, from.first, from.second),
                                            toWorld(section, to.first, to.second)),
                                part + "@" + name});
    }
    return revolve(section, {region}, 0.0, 0.0, 0.0, 1.0, 2.0 * M_PI, tag);
}

std::optional<Axis> axisOf(const Shape& part) {
    if (part.isNull()) {
        return std::nullopt;
    }
    return occt::guarded("find the axis of a shape", [&]() -> std::optional<Axis> {
        const TopoDS_Shape& shape = occt::unwrap(part);
        const auto axis = [](const gp_Pnt& at, const gp_Dir& along) {
            return Axis{{at.X(), at.Y(), at.Z()}, {along.X(), along.Y(), along.Z()}};
        };
        if (shape.ShapeType() == TopAbs_EDGE) {
            const BRepAdaptor_Curve curve(TopoDS::Edge(shape));
            switch (curve.GetType()) {
            case GeomAbs_Line: {
                const gp_Lin line = curve.Line();
                // Through the edge's start, which is where the user sees the line.
                return axis(curve.Value(curve.FirstParameter()), line.Direction());
            }
            case GeomAbs_Circle:
                return axis(curve.Circle().Location(), curve.Circle().Axis().Direction());
            default:
                return std::nullopt;
            }
        }
        if (shape.ShapeType() == TopAbs_FACE) {
            const BRepAdaptor_Surface surface(TopoDS::Face(shape));
            switch (surface.GetType()) {
            case GeomAbs_Plane: {
                std::optional<Plane> plane = planeOfFace(part);
                if (!plane.has_value()) {
                    return std::nullopt;
                }
                GProp_GProps properties;
                BRepGProp::SurfaceProperties(shape, properties);
                const gp_Pnt middle = properties.CentreOfMass();
                return Axis{{middle.X(), middle.Y(), middle.Z()}, plane->normal};
            }
            case GeomAbs_Cylinder:
                return axis(surface.Cylinder().Location(), surface.Cylinder().Axis().Direction());
            case GeomAbs_Cone:
                return axis(surface.Cone().Location(), surface.Cone().Axis().Direction());
            case GeomAbs_Sphere:
                return axis(surface.Sphere().Location(), surface.Sphere().Position().Direction());
            case GeomAbs_Torus:
                return axis(surface.Torus().Location(), surface.Torus().Axis().Direction());
            default:
                return std::nullopt;
            }
        }
        return std::nullopt;
    });
}

namespace {

// A copy of a shape placed by `placement`, its faces named after those they were copied from.
NamedShape copied(const NamedShape& shape, const gp_Trsf& placement, const std::string& prefix,
                  const char* operation) {
    if (shape.shape.isNull()) {
        throw std::invalid_argument(std::string(operation) + ": there is nothing to copy");
    }
    return occt::guarded(operation, [&] {
        const TopoDS_Shape& original = occt::unwrap(shape.shape);
        // A copy of the geometry, not a placement of the same geometry: a mirror image cannot
        // be a placement, and a copy behaves the same in later operations whatever made it.
        BRepBuilderAPI_Transform maker(original, placement, Standard_True);
        if (!maker.IsDone()) {
            throw Error(operation, "the shape could not be copied");
        }
        const TopoDS_Shape result = maker.Shape();
        requireValid(result, operation);
        FaceNamer namer(result);
        const TopTools_IndexedMapOfShape faces = mapOf(original, TopAbs_FACE);
        for (int i = 1; i <= faces.Extent(); ++i) {
            namer.offer(maker.ModifiedShape(faces(i)),
                        prefix + "/" + shape.faceNames.at(static_cast<std::size_t>(i - 1)));
        }
        return named(result, namer, prefix);
    });
}

} // namespace

NamedShape moved(const NamedShape& shape, const Vector& by, const std::string& prefix) {
    if (!std::isfinite(by.x) || !std::isfinite(by.y) || !std::isfinite(by.z)) {
        throw std::invalid_argument("moved: the distance is not finite");
    }
    gp_Trsf placement;
    placement.SetTranslation(gp_Vec(by.x, by.y, by.z));
    return copied(shape, placement, prefix, "move");
}

NamedShape turned(const NamedShape& shape, const Axis& axis, double angle,
                  const std::string& prefix) {
    const Vector& d = axis.direction;
    const double length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (!std::isfinite(angle) || !std::isfinite(length) || length < 1e-12) {
        throw std::invalid_argument("turned: the axis or the angle is not usable");
    }
    gp_Trsf placement;
    placement.SetRotation(gp_Ax1(gp_Pnt(axis.origin.x, axis.origin.y, axis.origin.z),
                                 gp_Dir(axis.direction.x, axis.direction.y, axis.direction.z)),
                          angle);
    return copied(shape, placement, prefix, "turn");
}

NamedShape mirrored(const NamedShape& shape, const Plane& plane, const std::string& prefix) {
    gp_Trsf placement;
    placement.SetMirror(gp_Ax2(gp_Pnt(plane.origin.x, plane.origin.y, plane.origin.z),
                               gp_Dir(plane.normal.x, plane.normal.y, plane.normal.z)));
    return copied(shape, placement, prefix, "mirror");
}

std::optional<Point> centerOf(const Shape& part) {
    if (part.isNull()) {
        return std::nullopt;
    }
    return occt::guarded("find the center of a shape", [&]() -> std::optional<Point> {
        const TopoDS_Shape& shape = occt::unwrap(part);
        const auto point = [](const gp_Pnt& at) { return Point{at.X(), at.Y(), at.Z()}; };
        if (shape.ShapeType() == TopAbs_EDGE) {
            const BRepAdaptor_Curve curve(TopoDS::Edge(shape));
            switch (curve.GetType()) {
            case GeomAbs_Circle:
                return point(curve.Circle().Location());
            case GeomAbs_Ellipse:
                return point(curve.Ellipse().Location());
            default:
                return std::nullopt;
            }
        }
        if (shape.ShapeType() != TopAbs_FACE) {
            return std::nullopt;
        }
        const BRepAdaptor_Surface surface(TopoDS::Face(shape));
        GProp_GProps properties;
        BRepGProp::SurfaceProperties(shape, properties);
        const gp_Pnt middle = properties.CentreOfMass();
        // The middle of the face, dropped onto the axis it turns about.
        const auto onAxis = [&](const gp_Ax1& axis) {
            const gp_Vec along(axis.Direction());
            const double t = gp_Vec(axis.Location(), middle).Dot(along);
            return point(axis.Location().Translated(along * t));
        };
        switch (surface.GetType()) {
        case GeomAbs_Plane:
            return point(middle);
        case GeomAbs_Cylinder:
            return onAxis(surface.Cylinder().Axis());
        case GeomAbs_Cone:
            return onAxis(surface.Cone().Axis());
        case GeomAbs_Sphere:
            return point(surface.Sphere().Location());
        case GeomAbs_Torus:
            return point(surface.Torus().Location());
        default:
            return std::nullopt;
        }
    });
}

std::optional<Point> crossingPoint(const Shape& edge, const Plane& plane) {
    if (edge.isNull() || occt::unwrap(edge).ShapeType() != TopAbs_EDGE) {
        return std::nullopt;
    }
    return occt::guarded("where an edge crosses a plane", [&]() -> std::optional<Point> {
        const TopoDS_Edge& e = TopoDS::Edge(occt::unwrap(edge));
        const BRepAdaptor_Curve curve(e);
        const gp_Pln pln = toOcct(plane);
        const gp_Dir normal = pln.Axis().Direction();
        if (curve.GetType() == GeomAbs_Line) {
            const gp_Lin line = curve.Line();
            const double across = line.Direction().Dot(normal);
            if (std::abs(across) < 1e-12) {
                return std::nullopt;
            }
            const double t = gp_Vec(line.Location(), pln.Location()).Dot(gp_Vec(normal)) / across;
            const gp_Pnt at = line.Location().Translated(gp_Vec(line.Direction()) * t);
            return Point{at.X(), at.Y(), at.Z()};
        }
        double first = 0.0;
        double last = 0.0;
        const Handle(Geom_Curve) base = BRep_Tool::Curve(e, first, last);
        if (base.IsNull()) {
            return std::nullopt;
        }
        // Where the edge is: this form of Curve() takes the edge's location into account.
        const Handle(Geom_TrimmedCurve) bounded = new Geom_TrimmedCurve(base, first, last);
        GeomAPI_IntCS meeting(bounded, new Geom_Plane(pln));
        if (!meeting.IsDone() || meeting.NbPoints() == 0) {
            return std::nullopt;
        }
        // The one nearest the start of the edge as it runs.
        const bool reversed = e.Orientation() == TopAbs_REVERSED;
        int best = 1;
        double bestParameter = 0.0;
        for (int i = 1; i <= meeting.NbPoints(); ++i) {
            double u = 0.0;
            double v = 0.0;
            double w = 0.0;
            meeting.Parameters(i, u, v, w);
            const double from = reversed ? last - w : w - first;
            if (i == 1 || from < bestParameter) {
                best = i;
                bestParameter = from;
            }
        }
        const gp_Pnt at = meeting.Point(best);
        return Point{at.X(), at.Y(), at.Z()};
    });
}

std::vector<Shape> crossingEdges(const Shape& shape, const Plane& plane) {
    if (shape.isNull()) {
        throw std::invalid_argument("crossing edges: there is no shape");
    }
    return occt::guarded("where it crosses the plane", [&] {
        // Exact curves, not approximations: a plane across a cylinder gives a circle.
        BRepAlgoAPI_Section section(occt::unwrap(shape), toOcct(plane), Standard_False);
        section.Approximation(Standard_False);
        section.Build();
        if (!section.IsDone() || section.HasErrors()) {
            throw Error("where it crosses the plane", "the crossing could not be found");
        }
        std::vector<Shape> edges;
        for (TopExp_Explorer it(section.Shape(), TopAbs_EDGE); it.More(); it.Next()) {
            edges.push_back(occt::wrap(it.Current()));
        }
        return edges;
    });
}

double pathLength(const Shape& path) {
    if (path.isNull()) {
        throw std::invalid_argument("path length: there is no path");
    }
    return occt::guarded("path length", [&] {
        const BRepAdaptor_CompCurve curve(chainOf(path, "path length"), Standard_True);
        return GCPnts_AbscissaPoint::Length(curve);
    });
}

bool pathClosed(const Shape& path) {
    if (path.isNull()) {
        throw std::invalid_argument("path: there is no path");
    }
    return occt::guarded("path", [&] {
        const BRepAdaptor_CompCurve curve(chainOf(path, "path"), Standard_True);
        return curve.Value(curve.FirstParameter())
            .IsEqual(curve.Value(curve.LastParameter()), outlineTolerance);
    });
}

PathPlace placeAlongPath(const Shape& path, double fraction, bool reversed) {
    if (path.isNull()) {
        throw std::invalid_argument("place along a path: there is no path");
    }
    if (!std::isfinite(fraction) || fraction < -1e-12 || fraction > 1.0 + 1e-12) {
        throw std::invalid_argument("place along a path: the fraction is not from 0 to 1");
    }
    return occt::guarded("place along a path", [&] {
        const TopoDS_Wire wire = chainOf(path, "place along a path");
        const BRepAdaptor_CompCurve curve(wire, Standard_True);
        const double length = GCPnts_AbscissaPoint::Length(curve);
        if (length < 1e-9) {
            throw Error("place along a path", "the path has no length");
        }
        const double along = std::clamp(fraction, 0.0, 1.0) * length;
        const GCPnts_AbscissaPoint there(curve, reversed ? -along : along,
                                         reversed ? curve.LastParameter() : curve.FirstParameter());
        if (!there.IsDone()) {
            throw Error("place along a path", "the place along the path could not be found");
        }
        gp_Pnt point;
        gp_Vec tangent;
        curve.D1(there.Parameter(), point, tangent);
        if (tangent.Magnitude() < 1e-12) {
            throw Error("place along a path", "the path has no direction there");
        }
        tangent.Normalize();
        if (reversed) {
            tangent.Reverse();
        }
        PathPlace place;
        place.point = {point.X(), point.Y(), point.Z()};
        place.tangent = {tangent.X(), tangent.Y(), tangent.Z()};
        BRepLib_FindSurface flat(wire, outlineTolerance, Standard_True);
        const Handle(Geom_Plane) plane =
            flat.Found() ? Handle(Geom_Plane)::DownCast(flat.Surface()) : Handle(Geom_Plane)();
        if (!plane.IsNull()) {
            const gp_Dir n = plane->Position().Direction();
            place.planeNormal = Vector{n.X(), n.Y(), n.Z()};
        }
        return place;
    });
}

NamedShape alongPath(const NamedShape& shape, const Shape& path, const Point& near, bool reversed,
                     double distance, bool turn, const std::string& prefix) {
    if (path.isNull()) {
        throw std::invalid_argument("along path: there is no path");
    }
    if (!std::isfinite(distance)) {
        throw std::invalid_argument("along path: the distance is not finite");
    }
    const gp_Trsf placement = occt::guarded("pattern along a path", [&] {
        const TopoDS_Wire wire = chainOf(path, "pattern along a path");
        const BRepAdaptor_CompCurve curve(wire, Standard_True);
        const double first = curve.FirstParameter();
        const double last = curve.LastParameter();
        const double length = GCPnts_AbscissaPoint::Length(curve);
        if (length < 1e-9) {
            throw Error("pattern along a path", "the path has no length");
        }
        const gp_Pnt target(near.x, near.y, near.z);
        const bool closed = curve.Value(first).IsEqual(curve.Value(last), outlineTolerance);
        // Where it starts, as a parameter, and where the copy goes, as one.
        double start = first;
        double end = first;
        if (closed) {
            Extrema_ExtPC nearest(target, curve);
            if (nearest.IsDone() && nearest.NbExt() > 0) {
                int best = 1;
                for (int i = 2; i <= nearest.NbExt(); ++i) {
                    if (nearest.SquareDistance(i) < nearest.SquareDistance(best)) {
                        best = i;
                    }
                }
                start = nearest.Point(best).Parameter();
            }
            // Round and round: measured from the chain's own start, within one lap.
            const double before = GCPnts_AbscissaPoint::Length(curve, first, start);
            double along = std::fmod(before + (reversed ? -distance : distance), length);
            if (along < 0.0) {
                along += length;
            }
            const GCPnts_AbscissaPoint there(curve, along, first);
            if (!there.IsDone()) {
                throw Error("pattern along a path", "a place along the path could not be found");
            }
            end = there.Parameter();
        } else {
            const bool lastNearer = curve.Value(last).SquareDistance(target) <
                                    curve.Value(first).SquareDistance(target);
            const bool fromLast = lastNearer != reversed;
            start = fromLast ? last : first;
            const GCPnts_AbscissaPoint there(curve, fromLast ? -distance : distance, start);
            if (!there.IsDone()) {
                throw Error("pattern along a path", "a place along the path could not be found");
            }
            end = there.Parameter();
        }
        gp_Pnt from;
        gp_Vec fromTangent;
        gp_Pnt to;
        gp_Vec toTangent;
        curve.D1(start, from, fromTangent);
        curve.D1(end, to, toTangent);
        gp_Trsf result;
        result.SetTranslation(gp_Vec(from, to));
        if (!turn || fromTangent.Magnitude() < 1e-12 || toTangent.Magnitude() < 1e-12) {
            return result;
        }
        const gp_Dir a(fromTangent);
        const gp_Dir b(toTangent);
        // About the normal of the path's plane where it has one, so that a half turn goes the
        // way the path does; and otherwise about what is square to both directions.
        gp_Dir about;
        double angle = 0.0;
        BRepLib_FindSurface flat(wire, outlineTolerance, Standard_True);
        const Handle(Geom_Plane) plane =
            flat.Found() ? Handle(Geom_Plane)::DownCast(flat.Surface()) : Handle(Geom_Plane)();
        if (!plane.IsNull()) {
            about = plane->Position().Direction();
            angle = std::atan2(a.Crossed(b).Dot(about), a.Dot(b));
        } else {
            const gp_Vec cross = gp_Vec(a).Crossed(gp_Vec(b));
            if (cross.Magnitude() < 1e-9) {
                if (a.Dot(b) > 0.0) {
                    return result;
                }
                const gp_Vec other = std::abs(a.X()) < 0.9 ? gp_Vec(1, 0, 0) : gp_Vec(0, 1, 0);
                about = gp_Dir(gp_Vec(a).Crossed(other));
                angle = M_PI;
            } else {
                about = gp_Dir(cross);
                angle = std::atan2(cross.Magnitude(), a.Dot(b));
            }
        }
        gp_Trsf rotation;
        rotation.SetRotation(gp_Ax1(from, about), angle);
        return result * rotation;
    });
    return copied(shape, placement, prefix, "pattern along a path");
}

namespace {

// Offsets chosen faces of a solid, each by a distance of its own, while the other faces stay
// where they are: OCCT's offset algorithm with no offset of its own and one set on each of
// those faces. Its history then says what became of every face.
class FaceOffsetter : public BRepOffsetAPI_MakeOffsetShape {
public:
    void perform(const TopoDS_Shape& solid,
                 const std::vector<std::pair<TopoDS_Face, double>>& offsets) {
        myLastUsedAlgo = OffsetAlgo_JOIN;
        myOffsetShape.Initialize(solid, 0.0, 1e-7, BRepOffset_Skin, Standard_False, Standard_False,
                                 GeomAbs_Intersection);
        for (const auto& [face, distance] : offsets) {
            myOffsetShape.SetOffsetOnFace(face, distance);
        }
        myOffsetShape.MakeOffsetShape();
        if (!myOffsetShape.IsDone()) {
            NotDone();
            return;
        }
        myShape = myOffsetShape.Shape();
        Done();
    }
};

// A shape made of closed shells as a solid with its faces facing out; any other as it is.
TopoDS_Shape asSolid(const TopoDS_Shape& shape) {
    if (shape.IsNull() || hasSolid(shape)) {
        return shape;
    }
    TopExp_Explorer shell(shape, TopAbs_SHELL);
    if (!shell.More()) {
        return shape;
    }
    BRepBuilderAPI_MakeSolid maker;
    for (; shell.More(); shell.Next()) {
        if (!BRep_Tool::IsClosed(shell.Current())) {
            return shape;
        }
        maker.Add(TopoDS::Shell(shell.Current()));
    }
    if (!maker.IsDone()) {
        return shape;
    }
    ShapeFix_Solid fix(maker.Solid());
    fix.Perform();
    return fix.Solid();
}

TopoDS_Face faceAt(const TopTools_IndexedMapOfShape& faces, int index, const char* operation) {
    if (index < 0 || index >= faces.Extent()) {
        throw std::out_of_range(std::string(operation) + ": there is no face " +
                                std::to_string(index));
    }
    return TopoDS::Face(faces(index + 1));
}

void requireSolid(const NamedShape& body, const char* operation) {
    if (body.shape.isNull()) {
        throw std::invalid_argument(std::string(operation) + ": there is no body");
    }
    if (!hasSolid(occt::unwrap(body.shape))) {
        throw Error(operation, "the body is not a solid");
    }
}

// Offsets faces by the numbers, each by its own distance.
NamedShape offsetBy(const NamedShape& body, const std::vector<std::pair<int, double>>& offsets,
                    const std::string& tag, const char* operation) {
    requireSolid(body, operation);
    return occt::guarded(operation, [&] {
        const TopoDS_Shape& solid = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape faces = mapOf(solid, TopAbs_FACE);
        std::vector<std::pair<TopoDS_Face, double>> chosen;
        bool outward = true;
        bool inward = true;
        for (const auto& [index, distance] : offsets) {
            chosen.emplace_back(faceAt(faces, index, operation), distance);
            outward = outward && distance > 0.0;
            inward = inward && distance < 0.0;
        }
        FaceOffsetter maker;
        maker.perform(solid, chosen);
        const auto cannot = [operation] {
            return Error(operation, "the faces around them cannot be made to meet them there");
        };
        if (!maker.IsDone()) {
            throw cannot();
        }
        const TopoDS_Shape result = asSolid(maker.Shape());
        if (!hasSolid(result) || !BRepCheck_Analyzer(result).IsValid()) {
            throw cannot();
        }
        // Moving faces out adds material and moving them in takes it away; a result that
        // does otherwise has folded over itself.
        const double was = solidVolume(solid);
        const double now = solidVolume(result);
        if ((outward && now <= was) || (inward && now >= was) || now <= 0.0) {
            throw cannot();
        }
        FaceNamer namer(result);
        namer.inherit(body, maker);
        // The offset algorithm reports a face it moved as made from the face, not as changed.
        for (int i = 1; i <= faces.Extent(); ++i) {
            namer.offerAll(maker.Generated(faces(i)),
                           body.faceNames.at(static_cast<std::size_t>(i - 1)));
        }
        const std::vector<std::string> edgesByName = edgeNames(body);
        const TopTools_IndexedMapOfShape edges = mapOf(solid, TopAbs_EDGE);
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopTools_ListOfShape& made = maker.Generated(edges(i));
            if (!made.IsEmpty()) {
                namer.offerAll(made, tag + "/edge/" +
                                         digest(edgesByName[static_cast<std::size_t>(i - 1)]));
            }
        }
        return named(result, namer, tag);
    });
}

// The same shape in another place, each face keeping its name: the faces are the same faces,
// placed elsewhere.
NamedShape placedAt(const NamedShape& shape, const gp_Trsf& placement) {
    return NamedShape{occt::wrap(occt::unwrap(shape.shape).Moved(TopLoc_Location(placement))),
                      shape.faceNames};
}

// What is left of `body` with `tool` taken away, or nothing if nothing is left.
std::optional<NamedShape> remainderOf(const NamedShape& body, const NamedShape& tool) {
    try {
        NamedShape left = combine(body, tool, Combination::Cut);
        if (solidVolume(occt::unwrap(left.shape)) <=
            1e-9 * std::max(1.0, solidVolume(occt::unwrap(body.shape)))) {
            return std::nullopt;
        }
        return left;
    } catch (const Error&) {
        return std::nullopt;
    }
}

} // namespace

NamedShape offsetFaces(const NamedShape& body, const std::vector<int>& faces, double distance,
                       const std::string& tag) {
    if (faces.empty()) {
        throw std::invalid_argument("offsetFaces: there are no faces to offset");
    }
    if (!std::isfinite(distance) || std::abs(distance) < 1e-7) {
        throw std::invalid_argument("offsetFaces: the distance must not be zero");
    }
    std::vector<std::pair<int, double>> offsets;
    for (const int face : faces) {
        offsets.emplace_back(face, distance);
    }
    return offsetBy(body, offsets, tag, "offset faces");
}

NamedShape removeFaces(const NamedShape& body, const std::vector<int>& faces,
                       const std::string& tag) {
    if (faces.empty()) {
        throw std::invalid_argument("removeFaces: there are no faces to delete");
    }
    requireSolid(body, "delete faces");
    return occt::guarded("delete faces", [&] {
        const TopoDS_Shape& solid = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape all = mapOf(solid, TopAbs_FACE);
        TopTools_ListOfShape chosen;
        for (const int face : faces) {
            chosen.Append(faceAt(all, face, "delete faces"));
        }
        BRepAlgoAPI_Defeaturing maker;
        maker.SetShape(solid);
        maker.AddFacesToRemove(chosen);
        maker.SetToFillHistory(Standard_True);
        const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
        maker.Build(stoppable->Start());
        const auto cannot = [] {
            return Error("delete faces",
                         "the faces around them cannot be extended to close the gap");
        };
        if (!maker.IsDone() || maker.HasErrors()) {
            throw cannot();
        }
        // Where it cannot take a face out, OCCT leaves the solid as it was and says nothing.
        for (TopTools_ListOfShape::Iterator it(chosen); it.More(); it.Next()) {
            if (!maker.IsDeleted(it.Value())) {
                throw cannot();
            }
        }
        const TopoDS_Shape result = maker.Shape();
        if (!hasSolid(result) || !BRepCheck_Analyzer(result).IsValid()) {
            throw cannot();
        }
        FaceNamer namer(result);
        namer.inherit(body, maker);
        return named(result, namer, tag);
    });
}

NamedShape moveFaces(const NamedShape& body, const std::vector<int>& faces, const Vector& by,
                     const std::string& tag) {
    if (faces.empty()) {
        throw std::invalid_argument("moveFaces: there are no faces to move");
    }
    if (!std::isfinite(by.x) || !std::isfinite(by.y) || !std::isfinite(by.z) ||
        std::sqrt(by.x * by.x + by.y * by.y + by.z * by.z) < 1e-7) {
        throw std::invalid_argument("moveFaces: the distance must not be zero");
    }
    requireSolid(body, "move faces");
    const TopTools_IndexedMapOfShape all = mapOf(occt::unwrap(body.shape), TopAbs_FACE);
    // Flat faces: a plane moved by `by` is the plane moved along its normal by the part of
    // `by` that lies along it.
    std::vector<std::pair<int, double>> offsets;
    bool flat = true;
    occt::guarded("move faces", [&] {
        for (const int index : faces) {
            const TopoDS_Face face = faceAt(all, index, "move faces");
            const BRepAdaptor_Surface surface(face);
            if (surface.GetType() != GeomAbs_Plane) {
                flat = false;
                return;
            }
            gp_Dir normal = surface.Plane().Axis().Direction();
            if (face.Orientation() == TopAbs_REVERSED) {
                normal.Reverse();
            }
            const double along = by.x * normal.X() + by.y * normal.Y() + by.z * normal.Z();
            if (std::abs(along) > 1e-9) {
                offsets.emplace_back(index, along);
            }
        }
    });
    if (flat) {
        if (offsets.empty()) {
            throw Error("move faces", "flat faces moved within their own planes do not change");
        }
        return offsetBy(body, offsets, tag, "move faces");
    }

    // Otherwise the material the faces bound is taken out, moved, and put back.
    NamedShape without;
    try {
        without = removeFaces(body, faces, tag);
    } catch (const Error&) {
        throw Error("move faces",
                    "taking them out leaves a gap that the faces around them cannot close");
    }
    gp_Trsf placement;
    placement.SetTranslation(gp_Vec(by.x, by.y, by.z));
    // Material the faces add, such as a boss, and material they take away, such as a hole.
    const std::optional<NamedShape> added = remainderOf(body, without);
    const std::optional<NamedShape> taken = remainderOf(without, body);
    if (!added.has_value() && !taken.has_value()) {
        throw Error("move faces", "the faces bound no material that could be moved");
    }
    NamedShape result = without;
    if (added.has_value()) {
        result = combine(result, placedAt(*added, placement), Combination::Join);
    }
    if (taken.has_value()) {
        result = combine(result, placedAt(*taken, placement), Combination::Cut);
    }
    return result;
}

NamedShape repaired(const NamedShape& body, const std::string& tag, double gap) {
    if (body.shape.isNull()) {
        throw std::invalid_argument("repaired: there is no body");
    }
    if (!std::isfinite(gap) || gap <= 0.0) {
        throw std::invalid_argument("repaired: the gap must be greater than zero");
    }
    return occt::guarded("repair", [&] {
        const TopoDS_Shape& original = occt::unwrap(body.shape);
        const TopTools_IndexedMapOfShape faces = mapOf(original, TopAbs_FACE);
        // What each face of the body has become so far.
        std::vector<TopoDS_Shape> became;
        for (int i = 1; i <= faces.Extent(); ++i) {
            became.push_back(faces(i));
        }

        TopoDS_Shape current = original;
        // Faces that do not join up into a closed solid are sewn together.
        bool open = !hasSolid(current);
        for (TopExp_Explorer shell(current, TopAbs_SHELL); shell.More() && !open; shell.Next()) {
            ShapeAnalysis_FreeBounds bounds(shell.Current(), Standard_False, Standard_False);
            open = TopExp_Explorer(bounds.GetClosedWires(), TopAbs_EDGE).More() ||
                   TopExp_Explorer(bounds.GetOpenWires(), TopAbs_EDGE).More();
        }
        if (open) {
            BRepBuilderAPI_Sewing sewing(gap);
            sewing.Add(current);
            const Handle(occt::Stoppable) stoppable = new occt::Stoppable();
            sewing.Perform(stoppable->Start());
            for (TopoDS_Shape& face : became) {
                if (sewing.IsModified(face)) {
                    face = sewing.Modified(face);
                }
            }
            current = asSolid(sewing.SewedShape());
            if (!hasSolid(current)) {
                throw Error("repair",
                            "the faces do not close up into a solid: " +
                                std::to_string(sewing.NbFreeEdges()) +
                                (sewing.NbFreeEdges() == 1 ? " edge borders" : " edges border") +
                                " only one face, with gaps wider than it closes");
            }
        }

        // Edges, wires, and tolerances.
        ShapeFix_Shape fix(current);
        fix.SetPrecision(1e-7);
        fix.SetMaxTolerance(std::max(1e-3, gap));
        fix.Perform();
        current = fix.Shape();
        for (TopoDS_Shape& face : became) {
            face = fix.Context()->Value(face);
        }
        // A solid that faces inward.
        if (solidVolume(current) < 0.0) {
            current.Reverse();
        }
        if (!hasSolid(current) || !BRepCheck_Analyzer(current).IsValid()) {
            throw Error("repair", "it could not be made into a valid solid");
        }

        FaceNamer namer(current);
        std::map<const Geom_Surface*, std::string> bySurface;
        for (std::size_t i = 0; i < became.size(); ++i) {
            const std::string& name = body.faceNames.at(i);
            bySurface.emplace(
                BRep_Tool::Surface(TopoDS::Face(faces(static_cast<int>(i) + 1))).get(), name);
            if (became[i].IsNull()) {
                continue;
            }
            TopTools_ListOfShape now;
            for (TopExp_Explorer face(became[i], TopAbs_FACE); face.More(); face.Next()) {
                now.Append(face.Current());
            }
            namer.offerAll(now, name);
        }
        // A face rebuilt on the surface it had keeps its name too.
        namer.offerUnnamed([&bySurface](const TopoDS_Face& face) {
            const auto found = bySurface.find(BRep_Tool::Surface(face).get());
            return found == bySurface.end() ? std::string() : found->second;
        });
        return named(current, namer, tag);
    });
}

} // namespace lcad::kernel
