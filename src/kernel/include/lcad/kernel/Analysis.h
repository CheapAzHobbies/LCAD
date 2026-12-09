// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/kernel/Measure.h>
#include <lcad/kernel/Shape.h>

#include <array>
#include <vector>

namespace lcad::kernel {

/// The faces of a shape as triangles, with what an analysis finds at each corner. The triangles
/// are the ones the shape is drawn with, worked out first if it has none yet.
struct AnalysisMesh {
    std::vector<Point> nodes;
    /// Which way out of the face each node looks: the face's normal there.
    std::vector<Vector> normals;
    /// Indices into `nodes`, wound so that the normal points to the side they are seen
    /// counter-clockwise from.
    std::vector<std::array<int, 3>> triangles;
    /// One for each node.
    std::vector<double> values;
};

/// The draft of the faces against `pull`, the way a mold opens: at each node, the angle in
/// degrees between the face and the direction, positive where the face turns toward it (and
/// comes away freely), negative where it turns away (and would catch), 0 where it runs along
/// it. From -90, facing straight against it, to 90, facing straight along it.
[[nodiscard]] AnalysisMesh draftAnalysis(const Shape& shape, const Vector& pull);

/// How sharply the faces bend: at each node, the larger of the two principal curvatures,
/// without its sign, as 1 / radius. 0 where a face is flat.
[[nodiscard]] AnalysisMesh curvatureAnalysis(const Shape& shape);

/// How thick a solid is: at each node, how far it is straight in from the face to where the
/// ray leaves the solid again. Where it never does, as on a surface, the value is infinite.
[[nodiscard]] AnalysisMesh thicknessAnalysis(const Shape& shape);

} // namespace lcad::kernel
