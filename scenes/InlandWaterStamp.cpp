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
#include "../sdf/primitives/RoadDistanceFunction.hpp"
#include "../sdf/primitives/RoadSpline.hpp"
#include "../sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "../sdf/primitives/SvgShape.hpp"

namespace {

constexpr float kMinWaterThickness = 2.0f;
constexpr float kSurfaceLift = 1.0f;
// Inland water is stamped on this lattice instead of the scene terrain leaf
// (Lisbon 125 m, Madeira 200 m), so a river is a real 8 m ribbon and not one
// averaged terrain cell.
constexpr float kStampTileSize = 8.0f;
// 4 m base + 24 m extra so small OSM features still cover a whole stamp tile
// and stay readable at terrain scale.
constexpr float kDefaultRadiusBoost = 28.0f;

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
                        float radiusBoost,
                        float terrainTileSize,
                        const Simplifier& simplifier) {
    const SimpleBrush waterBrush(1);
    const TriplanarMappingPainter painter;
    const AddSignedDistanceOperation add;
    // The scene's terrain leaf is an upper bound only, so a scene built with
    // finer terrain keeps that detail.
    const float tileSize = std::min(terrainTileSize, kStampTileSize);
    const float bias = std::max(1.0f, tileSize * 0.25f);
    // A prism thinner than the stamp lattice disappears at the leaf corners.
    // One full tile keeps at least one corner pair straddling the top face,
    // which is the only place the raymarch can put the water surface.
    const float waterThickness = std::max(kMinWaterThickness, tileSize);
    size_t stamped = 0;

    water.forEachLake([&](std::span<const glm::vec2> ring) {
        glm::vec2 lo(ring[0]), hi(ring[0]);
        for (const glm::vec2& p : ring) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const glm::vec2 center = 0.5f * (lo + hi);
        const glm::vec2 half = 0.5f * (hi - lo);
        // Boosted lakes count too: a small polygon is still visible once its
        // half extents cover at least one stamp tile.
        if (half.x + radiusBoost < tileSize ||
            half.y + radiusBoost < tileSize) {
            return;
        }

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
        // radiusBoost metres.
        const glm::vec2 waterHalf = half + glm::vec2(radiusBoost);
        const Transformation model(
            glm::vec3(waterHalf.x, waterThickness * 0.5f, waterHalf.y),
            glm::vec3(center.x, level - waterThickness * 0.5f, center.y),
            0.0f, 0.0f, 0.0f);
        SvgPolygonDistanceFunction lake(std::shared_ptr<const SvgShape>(shape),
                                        model, bias);
        transparentLayer.apply(add, lake, waterBrush, painter, tileSize,
                               simplifier, transparentUpdateHandler,
                               transparentDeleteHandler);
        ++stamped;
    });

    water.forEachRiver([&](std::span<const glm::vec2> points, float width) {
        // Streams below this length are one or two 8 m cells wide on screen at
        // scene scale, while every stamped body costs a full octree walk: the
        // Madeira extract's long tail of 300-500 m ditches would add a third of
        // the stamping time for water nobody can see. The extract itself keeps
        // them (the coverage stats and masks still count them).
        constexpr float kMinStampedRiverLength = 500.0f;
        float length = 0.0f;
        for (size_t i = 1; i < points.size(); ++i)
            length += glm::length(points[i] - points[i - 1]);
        if (length < kMinStampedRiverLength) return;
        std::vector<RoadSpline::ControlPoint> controls;
        controls.reserve(points.size());
        // Rivers are kilometres long, so the lake boost would turn a 6 m stream
        // into a 62 m slab: on the Madeira extract that is 1027 km of 62 m
        // ribbon, ~4x the octree node budget for this layer and minutes of
        // stamping. A bank of a few metres is enough to cover one 8 m tile and
        // keep the ribbon visible, so the boost is clamped separately.
        const float riverBoost = std::min(radiusBoost, 4.0f);
        const float waterWidth =
            std::max(width + 2.0f * riverBoost, tileSize);
        const float halfWidth = waterWidth * 0.5f;
        // Water level of every cross-section: the DEM the terrain was stamped
        // from is coarser (125/200 m) than the OSM centreline, so a terrain
        // cell can rise several metres above the interpolated centre height.
        // Filling to the highest terrain across the ribbon (centre height plus
        // slope times half width) keeps the ribbon visible instead of letting
        // the fused terrain cells poke through it.
        std::vector<float> tops(points.size(), 0.0f);
        for (size_t i = 0; i < points.size(); ++i) {
            const glm::vec2& p = points[i];
            const HeightFieldColumn column = height.sampleColumn(p.x, p.y);
            // Clamp to 45 degrees: a near-vertical cliff sample would
            // otherwise lift the ribbon by hundreds of metres into a floating
            // water slab.
            const float slope = std::min(
                glm::length(glm::vec2(column.normal.x, column.normal.z)) /
                    std::max(column.normal.y, 1.0e-3f),
                1.0f);
            tops[i] = column.height + halfWidth * slope + kSurfaceLift;
        }
        // A spline dips between control points; filling to the highest of the
        // three surrounding sections keeps the surface above the terrain along
        // the whole span, not only at the sampled points.
        std::vector<float> levels(tops.size(), 0.0f);
        for (size_t i = 0; i < tops.size(); ++i) {
            const float prev = tops[i > 0 ? i - 1 : i];
            const float next = tops[i + 1 < tops.size() ? i + 1 : i];
            levels[i] = std::max(tops[i], std::max(prev, next));
        }
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        for (size_t i = 0; i < points.size(); ++i) {
            controls.emplace_back(
                glm::vec3(points[i].x,
                          levels[i] - waterThickness * 0.5f,
                          points[i].y),
                up);
        }
        if (controls.size() < 2) return;
        RoadSpline spline(controls);
        const BoundingSphere bound =
            spline.boundingSphereInRange(0.0f, 1.0f, halfWidth + bias);
        // No sphere end caps: RoadDistanceFunction implements a cap as an
        // intersection with a width/2 sphere around the end point, which
        // erases everything but the last few metres of a long river. The
        // spline clamps to tMin/tMax, so the ribbon already ends on a flat
        // perpendicular cross-section.
        RoadDistanceFunction river(
            &spline, waterWidth, waterThickness,
            0.0f, 1.0f, false, false, bound.center, bound.radius,
            Transformation(), bias);
        transparentLayer.apply(add, river, waterBrush, painter, tileSize,
                               simplifier, transparentUpdateHandler,
                               transparentDeleteHandler);
        ++stamped;
    });

    return stamped;
}
