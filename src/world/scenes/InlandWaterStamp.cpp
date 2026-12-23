#include "src/world/scenes/InlandWaterStamp.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/RoadDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoadSpline.hpp"
#include "src/geometry/sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"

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
// Rivers are stamped at a fixed visible width instead of their OSM channel
// width (6-16 m), which is below one 8 m stamp tile across most of the
// extract and reads as a hairline from the air. A wider tag still wins.
constexpr float kRiverWaterWidth = 48.0f;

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
        // Every river is at least kRiverWaterWidth wide (48 m = six 8 m stamp
        // tiles), so it reads as a river from the air instead of a hairline;
        // a wider OSM `width` tag still wins.
        const float waterWidth = std::max(width, kRiverWaterWidth);
        const float halfWidth = waterWidth * 0.5f;
        // Rivers are long and thin, so the march's distance LOD samples over
        // them much sooner than over a lake. A deeper prism (top still at the
        // water level) keeps the ribbon continuous further out without
        // changing the visible surface.
        const float riverThickness = std::max(waterThickness, 16.0f);
        // Densify the OSM polyline before the level pass. OSM ways carry
        // vertices every 10-100 m, and a Catmull-Rom through such sparse
        // heights dips below the fused terrain between them, which is what
        // broke a river into separate dots of water. Resampling at
        // kRiverSampleSpacing lets the ribbon follow the ground closely enough
        // that the level envelope stays above it for the whole run.
        constexpr float kRiverSampleSpacing = 10.0f;
        std::vector<glm::vec2> path;
        path.reserve(points.size() * 4);
        path.push_back(points.front());
        for (size_t i = 1; i < points.size(); ++i) {
            const glm::vec2 a = points[i - 1];
            const glm::vec2 b = points[i];
            const float segment = glm::length(b - a);
            const int steps = std::max(
                1, static_cast<int>(std::ceil(segment / kRiverSampleSpacing)));
            for (int step = 1; step <= steps; ++step) {
                path.push_back(glm::mix(a, b, static_cast<float>(step) /
                                                 static_cast<float>(steps)));
            }
        }
        // Water level of every cross-section: the DEM the terrain was stamped
        // from is coarser (125/200 m) than the OSM centreline, so a terrain
        // cell can rise several metres above the interpolated centre height.
        // Filling to the highest terrain across the ribbon (centre height plus
        // slope times half width) keeps the ribbon visible instead of letting
        // the fused terrain cells poke through it.
        std::vector<float> tops(path.size(), 0.0f);
        for (size_t i = 0; i < path.size(); ++i) {
            const glm::vec2& p = path[i];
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
        // A spline still dips between control points, and the trilinear terrain
        // cell the water is stamped over is not exactly the sampled DEM. Fill
        // to the highest section within a short longitudinal window so the
        // surface bridges those dips instead of vanishing for a few metres and
        // reappearing further down the valley.
        constexpr size_t kLevelWindow = 3;  // samples each side (10 m each)
        std::vector<float> levels(tops.size(), 0.0f);
        for (size_t i = 0; i < tops.size(); ++i) {
            float level = tops[i];
            const size_t last = std::min(tops.size() - 1, i + kLevelWindow);
            const size_t first = i > kLevelWindow ? i - kLevelWindow : 0;
            for (size_t j = first; j <= last; ++j) level = std::max(level, tops[j]);
            levels[i] = level;
        }
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        for (size_t i = 0; i < path.size(); ++i) {
            controls.emplace_back(
                glm::vec3(path[i].x, levels[i] - riverThickness * 0.5f,
                          path[i].y),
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
            &spline, waterWidth, riverThickness,
            0.0f, 1.0f, false, false, bound.center, bound.radius,
            Transformation(), bias);
        transparentLayer.apply(add, river, waterBrush, painter, tileSize,
                               simplifier, transparentUpdateHandler,
                               transparentDeleteHandler);
        ++stamped;
    });

    return stamped;
}
