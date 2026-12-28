// Phase 5 CPU integration test for existing-water reuse: generated drainage
// rivers paint into the existing opaque terrain octree through
// PaintSignedDistanceOperation + RiverPaintBrush (reserved HSV marker, SDF
// unchanged) and generated depression lakes stamp static prisms into the
// existing transparent water octree layer through SimpleBrush(1) +
// SvgPolygonDistanceFunction. No new water renderer or terrain carving.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/RiverPaintBrush.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyWaterStamp.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", name.c_str());
    }
}

bool near(float a, float b, float eps = 1.0e-3f) {
    return std::fabs(a - b) <= eps;
}

float smoothstepDown(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

class HeightTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    explicit HeightTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}

    float getHeightAt(float x, float z) const override { return fn_(x, z); }
    float distance(const glm::vec3& p) const override {
        const float e = 0.5f;
        const float hx =
            (fn_(p.x + e, p.z) - fn_(p.x - e, p.z)) / (2.0f * e);
        const float hz =
            (fn_(p.x, p.z + e) - fn_(p.x, p.z - e)) / (2.0f * e);
        const float slope = std::sqrt(hx * hx + hz * hz);
        return (p.y - fn_(p.x, p.z)) / std::sqrt(1.0f + slope * slope);
    }
    glm::vec3 getCenter() const override { return glm::vec3(0.0f, 128.0f, 0.0f); }
    BoundingSphere getSphere(const Transformation&, float bias) const override {
        return BoundingSphere(glm::vec3(0.0f, 128.0f, 0.0f), 2048.0f + bias);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }

private:
    std::function<float(float, float)> fn_;
};

class RegionTerrainBrush : public BrushPainter {
public:
    int paint(const OctreeNode&) const override { return 7; }
    int paint(const OctreeNode&, const glm::vec3& nodeCenter) const override {
        return nodeCenter.x >= 0.0f ? 11 : 7;
    }
    glm::vec3 paintHSV(const OctreeNode&) const override {
        return glm::vec3(0.0f, 0.5f, 0.5f);
    }
};

struct LeafInfo {
    const OctreeNode* node = nullptr;
    glm::vec3 center{0.0f};
    float size = 0.0f;
    SpaceType type = SpaceType::Empty;
};

void collectLeaves(const Octree& tree, std::vector<LeafInfo>& out) {
    struct Entry {
        const OctreeNode* node;
        BoundingCube cube;
    };
    std::vector<Entry> stack;
    stack.push_back({tree.root, static_cast<const BoundingCube&>(tree)});
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (entry.node == nullptr) continue;
        OctreeNode* children[8] = {};
        if (!entry.node->isLeaf())
            entry.node->getChildren(*tree.allocator, children);
        bool hasChildren = false;
        for (int i = 0; i < 8; ++i)
            if (children[i] != nullptr) hasChildren = true;
        if (!hasChildren) {
            out.push_back(LeafInfo{entry.node, entry.cube.getCenter(),
                                   entry.cube.getLengthX(),
                                   entry.node->getType()});
            continue;
        }
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr)
                stack.push_back({children[i], entry.cube.getChild(i)});
        }
    }
}

HydrologyConfig baseConfig(float resolution) {
    HydrologyConfig config;
    config.enabled = true;
    config.resolutionMeters = resolution;
    config.minChannelContributingAreaMeters2 = 20000.0f;
    config.headwaterThreshold = 0.2f;
    config.lakeSensitivity = 1.0f;
    config.wetlandSensitivity = 0.6f;
    config.sanitize();
    return config;
}

float distanceXZ(const LeafInfo& leaf, const glm::vec2& p) {
    const float dx = leaf.center.x - p.x;
    const float dz = leaf.center.z - p.y;
    return std::sqrt(dx * dx + dz * dz);
}

} // namespace

int main() {
    const Simplifier simplifier(0.05f);
    const TriplanarMappingPainter painter(glm::vec2(1.0f));
    Octree::OctreeNodeDataHandler noopUpdate = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler noopDelete = [](const OctreeNodeData&) {};

    // ── 1. Painted drainage rivers reuse RiverPaintBrush marker path ─────
    {
        auto terrain = std::make_shared<HeightTerrain>(
            [](float x, float z) {
                return 100.0f + 0.30f * std::abs(x) - 0.02f * z;
            });
        const BoundingBox bounds(glm::vec3(-384.0f, -128.0f, -384.0f),
                                 glm::vec3(384.0f, 1024.0f, 384.0f));
        HydrologyConfig config = baseConfig(32.0f);
        HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
        check(hydro.valid() && !hydro.rivers().empty(),
              "river stamp fixture produces drainage segments");

        Octree opaque(BoundingCube(glm::vec3(-512.0f, -256.0f, -512.0f),
                                   1024.0f),
                      256.0f);
        opaque.reset();
        SimpleBrush terrainBrush(0);
        opaque.apply(AddSignedDistanceOperation(), *terrain, terrainBrush,
                     painter, 64.0f, simplifier, noopUpdate, noopDelete);

        std::vector<glm::vec3> probes;
        for (const HydrologyRiverSegment& segment : hydro.rivers()) {
            if (segment.points.empty()) continue;
            const HydrologyRiverPoint& midpoint =
                segment.points[segment.points.size() / 2u];
            probes.emplace_back(midpoint.position.x, midpoint.elevation,
                                midpoint.position.y);
            if (probes.size() >= 6u) break;
        }
        probes.emplace_back(300.0f, 190.0f, 300.0f);
        probes.emplace_back(-300.0f, 190.0f, -300.0f);
        std::vector<float> sdfBefore;
        for (const glm::vec3& p : probes) sdfBefore.push_back(opaque.getSdfAt(p));

        const std::size_t painted = paintHydrologyRivers(
            hydro, terrainBrush, painter, opaque, noopUpdate, noopDelete,
            64.0f, simplifier);
        check(painted > 0u, "hydrology rivers paint into opaque terrain");
        bool sdfUnchanged = true;
        for (std::size_t i = 0; i < probes.size(); ++i) {
            if (!near(opaque.getSdfAt(probes[i]), sdfBefore[i], 1.0e-3f))
                sdfUnchanged = false;
        }
        check(sdfUnchanged,
              "river paint preserves stored terrain SDF values");

        std::vector<LeafInfo> leaves;
        collectLeaves(opaque, leaves);
        std::size_t markerLeaves = 0;
        bool markerNearRiver = false;
        bool markerTileBounded = true;
        bool markerBrushPreserved = true;
        for (const LeafInfo& leaf : leaves) {
            if (leaf.type != SpaceType::Surface || leaf.node == nullptr)
                continue;
            const glm::vec3 hsv = leaf.node->getHSV();
            if (!RiverPaintBrush::isMarkerHsv(hsv)) continue;
            ++markerLeaves;
            if (leaf.size > 16.001f) markerTileBounded = false;
            if (leaf.node->getBrush() != terrainBrush.paint(*leaf.node)) {
                markerBrushPreserved = false;
            }
            for (const HydrologyRiverSegment& segment : hydro.rivers()) {
                for (std::size_t i = 0; i < segment.points.size(); i += 2) {
                    if (distanceXZ(leaf, segment.points[i].position) < 32.0f &&
                        std::fabs(leaf.center.y -
                                  segment.points[i].elevation) < 40.0f) {
                        markerNearRiver = true;
                    }
                }
            }
        }
        check(markerLeaves > 0u && markerNearRiver,
              "river paint writes RiverPaintBrush HSV marker near centerline");
        check(markerTileBounded && markerBrushPreserved,
              "river paint refines to paint tile and preserves base material");

        const std::size_t markerBeforeRepeat = markerLeaves;
        const std::size_t paintedAgain = paintHydrologyRivers(
            hydro, terrainBrush, painter, opaque, noopUpdate, noopDelete,
            64.0f, simplifier);
        leaves.clear();
        collectLeaves(opaque, leaves);
        std::size_t markerAfterRepeat = 0;
        for (const LeafInfo& leaf : leaves) {
            if (leaf.type == SpaceType::Surface && leaf.node != nullptr &&
                RiverPaintBrush::isMarkerHsv(leaf.node->getHSV())) {
                ++markerAfterRepeat;
            }
        }
        check(paintedAgain == painted &&
                  markerAfterRepeat == markerBeforeRepeat,
              "river paint repeat is deterministic");

        HydrologyConfig disabledPaint = config;
        disabledPaint.paintRivers = false;
        HydrologyField noPaint(terrain, nullptr, bounds, 0.0f,
                               disabledPaint);
        check(paintHydrologyRivers(noPaint, terrainBrush, painter, opaque,
                                   noopUpdate, noopDelete, 64.0f,
                                   simplifier) == 0u,
              "paintRivers=false skips river painting");
        HydrologyConfig zeroBudget = config;
        zeroBudget.maxPaintedRiverSegments = 0u;
        HydrologyField noBudget(terrain, nullptr, bounds, 0.0f, zeroBudget);
        check(paintHydrologyRivers(noBudget, terrainBrush, painter, opaque,
                                   noopUpdate, noopDelete, 64.0f,
                                   simplifier) == 0u,
              "maxPaintedRiverSegments=0 respects render budget");
    }

    // ── 2. Generated depression lakes reuse transparent water prism path ─
    {
        auto terrain = std::make_shared<HeightTerrain>(
            [](float x, float z) {
                const float r = std::sqrt(x * x + z * z);
                return 130.0f - 25.0f * smoothstepDown(50.0f, 35.0f, r);
            });
        const BoundingBox bounds(glm::vec3(-192.0f, -128.0f, -192.0f),
                                 glm::vec3(192.0f, 1024.0f, 192.0f));
        HydrologyConfig config = baseConfig(16.0f);
        HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
        check(hydro.valid() && !hydro.lakes().empty(),
              "lake stamp fixture produces explicit depression lake");
        if (!hydro.lakes().empty()) {
            const HydrologyLake& lake = hydro.lakes().front();
            Octree transparent(BoundingCube(glm::vec3(-256.0f, -64.0f, -256.0f),
                                            512.0f),
                               256.0f);
            transparent.reset();
            const std::size_t stamped = stampHydrologyLakes(
                hydro, transparent, noopUpdate, noopDelete, 64.0f,
                simplifier);
            check(stamped >= 1u && stamped <= 32u,
                  "hydrology lakes stamp into transparent water layer");
            std::vector<LeafInfo> leaves;
            collectLeaves(transparent, leaves);
            std::size_t waterLeaves = 0;
            std::size_t nearCenter = 0;
            bool surfaceBounded = true;
            for (const LeafInfo& leaf : leaves) {
                if (leaf.type != SpaceType::Surface || leaf.node == nullptr)
                    continue;
                if (leaf.node->getBrush() != 1) continue;
                ++waterLeaves;
                if (distanceXZ(leaf, lake.center) < 80.0f) ++nearCenter;
                if (leaf.center.y > lake.spillElevation + 16.0f ||
                    leaf.center.y < lake.minBedElevation - 2.0f) {
                    surfaceBounded = false;
                }
            }
            check(waterLeaves > 0u && nearCenter > 0u,
                  "lake prism leaves exist near lake center in water layer");
            check(surfaceBounded,
                  "lake prism stays bounded at derived lake surface/elevation");

            HydrologyConfig disabledStamp = config;
            disabledStamp.stampLakes = false;
            HydrologyField noStamp(terrain, nullptr, bounds, 0.0f,
                                   disabledStamp);
            check(stampHydrologyLakes(noStamp, transparent, noopUpdate,
                                      noopDelete, 64.0f, simplifier) == 0u,
                  "stampLakes=false skips lake stamping");
            HydrologyConfig zeroLakes = config;
            zeroLakes.maxRenderedLakes = 0u;
            HydrologyField noLakes(terrain, nullptr, bounds, 0.0f,
                                   zeroLakes);
            check(stampHydrologyLakes(noLakes, transparent, noopUpdate,
                                      noopDelete, 64.0f, simplifier) == 0u,
                  "maxRenderedLakes=0 respects render budget");
        }
    }

    // Source contract: reuse existing water seams, no new shader/bindings.
    {
        std::ifstream in("src/world/hydrology/HydrologyWaterStamp.cpp");
        std::string text((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
        check(text.find("PaintSignedDistanceOperation") != std::string::npos &&
                  text.find("RiverPaintBrush") != std::string::npos &&
                  text.find("AddSignedDistanceOperation") != std::string::npos &&
                  text.find("SimpleBrush") != std::string::npos &&
                  text.find("opaqueLayer") != std::string::npos &&
                  text.find("transparentLayer") != std::string::npos,
              "hydrology water stamp reuses existing paint/prism seams");
    }

    if (failures == 0) {
        std::printf("ok: hydrology water stamp test (%d checks, 0 failures)\n",
                    checks);
        return 0;
    }
    std::fprintf(stderr, "hydrology water stamp test: %d/%d checks failed\n",
                 failures, checks);
    return 1;
}
