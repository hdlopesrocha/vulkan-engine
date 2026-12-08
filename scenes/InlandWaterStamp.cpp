#include "InlandWaterStamp.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "../painters/brush/SimpleBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "../sdf/primitives/RoadDistanceFunction.hpp"
#include "../sdf/primitives/RoadSpline.hpp"
#include "../sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "../sdf/primitives/SvgShape.hpp"

namespace {

constexpr float kWaterThickness = 2.0f;
constexpr float kSurfaceLift = 1.0f;
constexpr float kDefaultRadiusBoost = 4.0f;

}  // namespace

float osmWaterRadiusBoost() {
    if (const char* env = std::getenv("VULKAN_OSM_WATER_RADIUS")) {
        const float metres = static_cast<float>(std::atof(env));
        return std::clamp(metres, 0.0f, 1000.0f);
    }
    return kDefaultRadiusBoost;
}

size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& transparentUpdateHandler,
                        Octree::OctreeNodeDataHandler& transparentDeleteHandler,
                        Octree& opaqueLayer,
                        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
                        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
                        const BrushPainter& terrainBrush,
                        float radiusBoost,
                        float minSize,
                        const Simplifier& simplifier) {
    const SimpleBrush waterBrush(1);
    const TriplanarMappingPainter painter;
    const AddSignedDistanceOperation add;
    // The carve is one terrain leaf tall and a quarter-leaf wider than the
    // water shape: a shallower hollow would be simplified away by the octree,
    // and a narrower one could leave solid poking through the water surface.
    const DeleteSignedDistanceOperation carve;
    const float bias = std::max(1.0f, minSize * 0.25f);
    const float carveExtent = std::max(4.0f, minSize * 0.5f);
    const float carveMargin = std::max(4.0f, minSize * 0.25f);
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

        // Fill to the highest sampled shore so a sloping DEM cannot bury the
        // water surface inside the lake footprint.
        float shore = height.sampleColumn(center.x, center.y).height;
        for (const glm::vec2& p : ring)
            shore = std::max(shore, height.sampleColumn(p.x, p.y).height);
        const float level = shore + kSurfaceLift;
        // The contour is normalised with the original half extents; scaling
        // the prism by the boosted half extents expands every edge by
        // radiusBoost metres. The carve uses the same boosted silhouette.
        const glm::vec2 waterHalf = half + glm::vec2(radiusBoost);
        const Transformation model(
            glm::vec3(waterHalf.x, kWaterThickness * 0.5f, waterHalf.y),
            glm::vec3(center.x, level - kWaterThickness * 0.5f, center.y),
            0.0f, 0.0f, 0.0f);
        SvgPolygonDistanceFunction lake(std::shared_ptr<const SvgShape>(shape),
                                        model, bias);
        transparentLayer.apply(add, lake, waterBrush, painter, minSize,
                               simplifier, transparentUpdateHandler,
                               transparentDeleteHandler);

        // Same ring and level as the water prism, padded sideways and in Y so
        // the carved lake bed sits below the visible water plane.
        const Transformation cutModel(
            glm::vec3(waterHalf.x + carveMargin, carveExtent,
                      waterHalf.y + carveMargin),
            glm::vec3(center.x, level, center.y), 0.0f, 0.0f, 0.0f);
        SvgPolygonDistanceFunction lakeCut(shape, cutModel, bias);
        opaqueLayer.apply(carve, lakeCut, terrainBrush, painter, minSize,
                          simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        ++stamped;
    });

    water.forEachRiver([&](std::span<const glm::vec2> points, float width) {
        std::vector<RoadSpline::ControlPoint> controls;
        controls.reserve(points.size());
        std::vector<RoadSpline::ControlPoint> cutControls;
        cutControls.reserve(points.size());
        // The ribbon is centred on the control point, so its top is half a
        // thickness higher; centre the symmetric cut on that top.
        const float cutOffset = kWaterThickness * 0.5f;
        for (const glm::vec2& p : points) {
            const float y =
                height.sampleColumn(p.x, p.y).height + kSurfaceLift;
            const glm::vec3 up(0.0f, 1.0f, 0.0f);
            controls.emplace_back(glm::vec3(p.x, y, p.y), up);
            cutControls.emplace_back(glm::vec3(p.x, y + cutOffset, p.y), up);
        }
        if (controls.size() < 2) return;
        // radiusBoost widens each bank, so the full ribbon grows by twice
        // that amount; the carve inherits the same width plus its own margin.
        const float waterWidth = std::max(width + 2.0f * radiusBoost, minSize);
        RoadSpline spline(controls);
        const BoundingSphere bound =
            spline.boundingSphereInRange(0.0f, 1.0f, waterWidth * 0.5f + bias);
        RoadDistanceFunction river(
            &spline, waterWidth, kWaterThickness,
            0.0f, 1.0f, true, true, bound.center, bound.radius,
            Transformation(), bias);
        transparentLayer.apply(add, river, waterBrush, painter, minSize,
                               simplifier, transparentUpdateHandler, transparentDeleteHandler);

        // The cut follows the same sampled centreline; it is wider and taller
        // than the ribbon so higher DEM cells inside the river cannot cover it.
        RoadSpline cutSpline(cutControls);
        const float cutWidth = waterWidth + 2.0f * carveMargin;
        const BoundingSphere cutBound = cutSpline.boundingSphereInRange(
            0.0f, 1.0f, cutWidth * 0.5f + bias);
        RoadDistanceFunction riverCut(
            &cutSpline, cutWidth, 2.0f * carveExtent,
            0.0f, 1.0f, true, true, cutBound.center, cutBound.radius,
            Transformation(), bias);
        opaqueLayer.apply(carve, riverCut, terrainBrush, painter, minSize,
                          simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        ++stamped;
    });

    return stamped;
}
