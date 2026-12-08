#include "InlandWaterStamp.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "../painters/brush/SimpleBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/primitives/RoadDistanceFunction.hpp"
#include "../sdf/primitives/RoadSpline.hpp"
#include "../sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "../sdf/primitives/SvgShape.hpp"

namespace {

constexpr float kWaterThickness = 2.0f;
constexpr float kSurfaceLift = 1.0f;

}  // namespace

size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& updateHandler,
                        Octree::OctreeNodeDataHandler& deleteHandler,
                        float minSize,
                        const Simplifier& simplifier) {
    const SimpleBrush waterBrush(1);
    const TriplanarMappingPainter painter;
    const AddSignedDistanceOperation add;
    const float bias = std::max(1.0f, minSize * 0.25f);
    size_t stamped = 0;

    water.forEachLake([&](std::span<const glm::vec2> ring) {
        glm::vec2 lo(ring[0]), hi(ring[0]);
        for (const glm::vec2& p : ring) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const glm::vec2 center = 0.5f * (lo + hi);
        const glm::vec2 half = 0.5f * (hi - lo);
        if (half.x < 8.0f || half.y < 8.0f) return;

        auto shape = std::make_shared<SvgShape>();
        SvgContour contour;
        contour.points.reserve(ring.size());
        for (const glm::vec2& p : ring)
            contour.points.emplace_back((p.x - center.x) / half.x,
                                        (p.y - center.y) / half.y);
        contour.closed = true;
        shape->contours.push_back(std::move(contour));

        const float level =
            height.sampleColumn(center.x, center.y).height + kSurfaceLift;
        const Transformation model(
            glm::vec3(half.x, kWaterThickness * 0.5f, half.y),
            glm::vec3(center.x, level - kWaterThickness * 0.5f, center.y),
            0.0f, 0.0f, 0.0f);
        SvgPolygonDistanceFunction lake(std::shared_ptr<const SvgShape>(shape),
                                        model, bias);
        transparentLayer.apply(add, lake, waterBrush, painter, minSize,
                               simplifier, updateHandler, deleteHandler);
        ++stamped;
    });

    water.forEachRiver([&](std::span<const glm::vec2> points, float width) {
        std::vector<RoadSpline::ControlPoint> controls;
        controls.reserve(points.size());
        for (const glm::vec2& p : points) {
            const float y =
                height.sampleColumn(p.x, p.y).height + kSurfaceLift;
            controls.emplace_back(glm::vec3(p.x, y, p.y),
                                  glm::vec3(0.0f, 1.0f, 0.0f));
        }
        if (controls.size() < 2) return;
        RoadSpline spline(controls);
        const BoundingSphere bound =
            spline.boundingSphereInRange(0.0f, 1.0f, width * 0.5f + bias);
        RoadDistanceFunction river(
            &spline, std::max(width, minSize), kWaterThickness,
            0.0f, 1.0f, true, true, bound.center, bound.radius,
            Transformation(), bias);
        transparentLayer.apply(add, river, waterBrush, painter, minSize,
                               simplifier, updateHandler, deleteHandler);
        ++stamped;
    });

    return stamped;
}
