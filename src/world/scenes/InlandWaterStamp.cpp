#include "src/world/scenes/InlandWaterStamp.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/brushes/brush/RiverPaintBrush.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/RoadDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoadSpline.hpp"
#include "src/geometry/sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"
#include "src/world/scenes/RiverSurfaceConfig.hpp"

namespace {

constexpr float kMinWaterThickness = 2.0f;
constexpr float kSurfaceLift = 1.0f;
// Lakes are stamped on this lattice instead of the scene terrain leaf
// (Lisbon 125 m, Madeira 200 m), so a reservoir keeps its shoreline shape
// instead of one averaged terrain cell.
constexpr float kStampTileSize = 8.0f;
// 4 m base + 24 m extra so small OSM features still cover a whole stamp tile
// and stay readable at terrain scale.
constexpr float kDefaultRadiusBoost = 28.0f;

std::vector<glm::vec2> resamplePolyline(std::span<const glm::vec2> points,
                                        float spacing) {
    std::vector<glm::vec2> path;
    path.reserve(points.size() * 4);
    path.push_back(points.front());
    for (size_t i = 1; i < points.size(); ++i) {
        const glm::vec2 a = points[i - 1];
        const glm::vec2 b = points[i];
        const float segment = glm::length(b - a);
        const int steps = std::max(
            1, static_cast<int>(std::ceil(segment / spacing)));
        for (int step = 1; step <= steps; ++step) {
            path.push_back(glm::mix(a, b, static_cast<float>(step) /
                                             static_cast<float>(steps)));
        }
    }
    return path;
}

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
    // Real-world texture scale: one triplanar texture cycle per metre.
    const TriplanarMappingPainter painter(glm::vec2(1.0f));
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
        if (ring.size() < 3) return;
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

    return stamped;
}

size_t paintInlandRivers(const OsmWaterAreas& water,
                         const HeightFieldSurface& height,
                         Octree& opaqueLayer,
                         Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
                         Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
                         const BrushPainter& terrainBrush,
                         const TextureCoordPainter& terrainPainter,
                         const RiverSurfaceConfig& config,
                         float terrainTileSize,
                         const Simplifier& simplifier) {
    if (!config.enabled) return 0;
    const float tileSize = std::min(
        terrainTileSize,
        std::max(config.tile, RiverSurfaceConfig::kMinTile));
    if (!(tileSize > 0.0f)) return 0;
    const float bias = std::max(1.0f, tileSize * 0.25f);
    const RiverPaintBrush riverBrush(terrainBrush);
    // Paint keeps every stored SDF value (min(existing, max(existing, shape))),
    // so the terrain silhouette and collision field are bit-for-bit unchanged.
    const PaintSignedDistanceOperation paint;
    size_t painted = 0;

    water.forEachRiver([&](std::span<const glm::vec2> points, float width) {
        if (points.size() < 2) return;
        // Short streams are one or two 8 m cells wide on screen at scene scale,
        // while every painted river costs an octree apply pass. Keep the
        // extract/coverage stats unchanged and skip only the paint pass.
        float length = 0.0f;
        for (size_t i = 1; i < points.size(); ++i)
            length += glm::length(points[i] - points[i - 1]);
        if (length < RiverSurfaceConfig::kMinPaintedRiverLength) return;

        // Painted corridors keep a visible minimum width (default 48 m = six
        // 8 m tiles) instead of a 6-16 m OSM channel that would be a hairline
        // from the aerial camera; a wider OSM `width` tag wins.
        const float waterWidth = std::max(width, config.width);
        const float halfWidth = waterWidth * 0.5f;
        const std::vector<glm::vec2> path =
            resamplePolyline(points, RiverSurfaceConfig::kSampleSpacing);
        if (path.size() < 2) return;

        // A paint-only ribbon: its vertical slab only has to cover the terrain
        // surface over the whole corridor width (and across the coarse DEM
        // between 10 m path samples). Unlike the old transparent water level
        // envelope, the slab is centred on the sampled terrain height, so it
        // always straddles the surface on both gentle and steep banks without
        // ever becoming a floating water volume.
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        std::vector<RoadSpline::ControlPoint> controls;
        controls.reserve(path.size());
        float maxVerticalHalf = kSurfaceLift + tileSize;
        for (const glm::vec2& p : path) {
            const HeightFieldColumn column = height.sampleColumn(p.x, p.y);
            // Clamp to 45 degrees: a near-vertical cliff sample must not blow
            // the ribbon vertically across unrelated terrain cells.
            const float slope = std::min(
                glm::length(glm::vec2(column.normal.x, column.normal.z)) /
                    std::max(column.normal.y, 1.0e-3f),
                1.0f);
            maxVerticalHalf = std::max(
                maxVerticalHalf,
                halfWidth * slope + kSurfaceLift + tileSize);
            controls.emplace_back(glm::vec3(p.x, column.height, p.y), up);
        }
        // One uniform vertical thickness keeps the RoadDistanceFunction slab
        // simple and conservative across the whole river: it reaches at least
        // halfWidth * slope above and below every section's centreline.
        const float riverThickness = 2.0f * maxVerticalHalf;
        RoadSpline spline(controls);
        const BoundingSphere bound =
            spline.boundingSphereInRange(0.0f, 1.0f, halfWidth + bias);
        RoadDistanceFunction river(
            &spline, waterWidth, riverThickness,
            0.0f, 1.0f, false, false, bound.center, bound.radius,
            Transformation(), bias);
        opaqueLayer.apply(paint, river, riverBrush, terrainPainter, tileSize,
                          simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        ++painted;
    });

    return painted;
}
