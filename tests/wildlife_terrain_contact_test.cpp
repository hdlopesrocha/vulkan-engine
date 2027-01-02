// Task 05 wildlife terrain-conforming locomotion and full limb-chain contact
// acceptance suite. CPU-only; exercises the production WildlifeRenderer ->
// WildlifePoseSolver -> WildlifeAnatomyBuilder path with injected read-only
// ground providers, plus provider adapters (HeightFunction, ColumnGrid, SDF
// octree, analytic diagnostic patches).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/anatomy/WildlifeGaitProfile.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"
#include "src/world/wildlife/ground/WildlifeAnalyticTerrain.hpp"
#include "src/world/wildlife/ground/WildlifeColumnGridGroundProvider.hpp"
#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"
#include "src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.hpp"
#include "src/world/wildlife/ground/WildlifeSdfOctreeGroundProvider.hpp"
#include "src/world/wildlife/ground/WildlifeTerrainPatchProvider.hpp"
#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeGaitController.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolveStats.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolver.hpp"
#include "src/world/wildlife/pose/WildlifeTransform.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

bool finite(float v) { return std::isfinite(v); }
bool finite3(const glm::vec3& v) {
    return finite(v.x) && finite(v.y) && finite(v.z);
}
bool unitVec(const glm::vec3& v, float eps = 1.0e-3f) {
    return finite3(v) && std::fabs(glm::length(v) - 1.0f) < eps;
}
bool finiteQ(const glm::quat& q) {
    return finite(q.x) && finite(q.y) && finite(q.z) && finite(q.w);
}
bool unitQ(const glm::quat& q) {
    return finiteQ(q) && std::fabs(glm::length(q) - 1.0f) < 1.0e-3f;
}

std::uint64_t fnvRecords(const std::vector<DynamicSdfBodyGpu>& bodies) {
    std::uint64_t h = 1469598103934665603ull;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(bodies.data());
    const std::size_t n = bodies.size() * sizeof(DynamicSdfBodyGpu);
    for (std::size_t i = 0; i < n; ++i) {
        h ^= bytes[i];
        h *= 1099511628211ull;
    }
    return h;
}

glm::quat basisWorld(const glm::vec3& forwardIn, const glm::vec3& upIn) {
    glm::vec3 up = upIn;
    if (glm::length(up) < 1e-5f) up = glm::vec3(0, 1, 0);
    up = glm::normalize(up);
    glm::vec3 f = forwardIn - up * glm::dot(forwardIn, up);
    if (glm::length(f) < 1e-5f) f = glm::vec3(1, 0, 0);
    f = glm::normalize(f);
    const glm::vec3 r = glm::normalize(glm::cross(f, up));
    glm::mat3 m(f, up, r);
    return glm::normalize(glm::quat_cast(m));
}

glm::vec3 localToWorldPoint(const WildlifePoseInput& in,
                            const glm::vec3& local) {
    const glm::vec3 up = glm::length(in.groundNormal) > 1e-5f
        ? glm::normalize(in.groundNormal) : glm::vec3(0, 1, 0);
    const glm::vec2 fwd = glm::length(in.heading) > 1e-5f
        ? glm::normalize(in.heading) : glm::vec2(1, 0);
    const glm::quat q = basisWorld(glm::vec3(fwd.x, 0.0f, fwd.y), up);
    const glm::vec3 base(in.position.x,
                         in.elevationMeters + std::max(0.0f, in.altitudeMeters),
                         in.position.y);
    return base + q * local;
}

struct ViewRig {
    glm::mat4 viewProj{1.0f};
    glm::vec3 camera{0.0f};
};

ViewRig viewAt(const glm::vec2& center, float eyeHeight = 0.5f,
               float dist = 5.0f, float fovDeg = 35.0f) {
    ViewRig r;
    r.camera = glm::vec3(center.x, eyeHeight, center.y + dist);
    const glm::vec3 target(center.x, 0.15f, center.y);
    const glm::mat4 view = glm::lookAt(r.camera, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj = glm::perspective(
        glm::radians(fovDeg), 16.0f / 9.0f, 0.01f, 200.0f);
    r.viewProj = proj * view;
    return r;
}

WildlifeRenderAnimal makeAnimal(std::uint64_t id, std::uint32_t speciesIndex,
                                WildlifeBehavior behavior, float speedMps,
                                float phaseRad, float altitude = 0.0f,
                                glm::vec2 position = glm::vec2(0.0f),
                                float scale = 1.0f) {
    WildlifeRenderAnimal a;
    a.id = id;
    a.speciesIndex = speciesIndex;
    a.position = position;
    a.elevationMeters = 0.0f;
    a.groundNormal = glm::vec3(0, 1, 0);
    a.heading = glm::vec2(1, 0);
    a.speedMps = speedMps;
    a.altitudeMeters = altitude;
    a.locomotionPhase = phaseRad;
    a.behavior = static_cast<std::uint8_t>(behavior);
    a.activity = 0u;
    a.developmentalStage =
        static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
    a.scale = scale;
    a.aggregateCount = 1u;
    a.aggregate = false;
    return a;
}

WildlifeGaitSelection forcedMode(const WildlifeSpeciesAnatomy& anatomy,
                                 std::uint8_t modeIndex) {
    WildlifeGaitSelection sel;
    sel.activeModeCount = 1u;
    sel.modeIndices[0] = modeIndex;
    sel.families[0] = anatomy.gait.modes[modeIndex].family;
    sel.weights[0] = 1.0f;
    sel.idleWeight = 0.0f;
    return sel;
}

std::pair<glm::mat4, glm::vec3> nearView() {
    const glm::vec3 cam(0.0f, 0.5f, 5.0f);
    const glm::vec3 target(0.0f, 0.1f, 0.0f);
    const glm::mat4 view = glm::lookAt(cam, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj = glm::perspective(
        glm::radians(35.0f), 16.0f / 9.0f, 0.01f, 200.0f);
    return {proj * view, cam};
}

bool poseFinite(const WildlifeArticulatedPose& pose) {
    auto tOk = [](const WildlifeTransform& t) {
        return finite3(t.translation) && finiteQ(t.rotation) && unitQ(t.rotation);
    };
    auto qOk = [](const glm::quat& q) {
        return finite(q.x) && finite(q.y) && finite(q.z) && finite(q.w);
    };
    auto qUnit = [&](const glm::quat& q) {
        return qOk(q) && std::fabs(glm::length(q) - 1.0f) < 1e-2f;
    };
    if (!tOk(pose.rootTransform) || !tOk(pose.headTransform)) return false;
    for (const auto& t : pose.torsoTransforms) if (!tOk(t)) return false;
    for (const auto& t : pose.earLocalTransforms) if (!tOk(t)) return false;
    for (const auto& t : pose.antennaLocalTransforms) if (!tOk(t)) return false;
    if (!tOk(pose.insectHeadTransform) || !tOk(pose.insectThoraxTransform) ||
        !tOk(pose.insectAbdomenTransform) || !tOk(pose.spineTransform))
        return false;
    for (std::uint8_t i = 0; i < pose.neckPointCount; ++i)
        if (!finite3(pose.neckPoints[i])) return false;
    for (const auto& l : pose.limbs) {
        if (!l.valid) continue;
        for (std::uint8_t i = 0; i < l.nodeCount; ++i)
            if (!finite3(l.nodes[i])) return false;
    }
    for (const auto& f : pose.feet) {
        if (!f.valid) continue;
        if (!finite3(f.position) || !finite3(f.supportPoint) ||
            !finite3(f.desiredPoint) || !finite3(f.desiredWorldPoint) ||
            !finite3(f.groundNormal) || !qUnit(f.rotation))
            return false;
    }
    for (const auto& w : pose.wings) {
        if (!w.valid) continue;
        if (!finite3(w.root) || !finite3(w.mid) || !finite3(w.tip) ||
            !qUnit(w.rotation))
            return false;
    }
    for (std::uint8_t i = 0; i < pose.tail.nodeCount; ++i)
        if (!finite3(pose.tail.nodes[i])) return false;
    for (std::uint8_t i = 0; i < pose.jointCount; ++i) {
        const WildlifeJoint& j = pose.joints[i];
        if (!qUnit(j.localRotation) || !qUnit(j.worldRotation) ||
            !finite3(j.localTranslation) || !finite3(j.worldTranslation))
            return false;
    }
    return finite(pose.bodyBobMeters) && finite(pose.bodyPitchDeg) &&
           finite(pose.bodyRollDeg) && finite(pose.supportElevationMeters) &&
           finite(pose.supportPitchDeg) && finite(pose.supportRollDeg);
}

bool segmentLengthsOk(const WildlifeSpeciesAnatomy& anatomy,
                      const WildlifePoseInput& in,
                      const WildlifeArticulatedPose& pose,
                      float relTol = 3.0e-3f) {
    for (int idx = 0; idx < kWildlifeMaxLimbPairs * 2; ++idx) {
        const WildlifeLimbPose& lp = pose.limbs[idx];
        if (!lp.valid) continue;
        if (lp.limbPairIndex >= anatomy.limbPairCount) return false;
        const auto& spec = anatomy.limbs[lp.limbPairIndex];
        const float sign = idx % 2 == 0 ? 1.0f : -1.0f;
        for (std::uint8_t n = 0; n + 1u < lp.nodeCount; ++n) {
            const glm::vec3 ra(spec.nodes[n].position.x * in.bodyLengthMeters,
                               spec.nodes[n].position.y * in.bodyHeightMeters,
                               spec.nodes[n].position.z * in.bodyLengthMeters * sign);
            const glm::vec3 rb(spec.nodes[n + 1u].position.x * in.bodyLengthMeters,
                               spec.nodes[n + 1u].position.y * in.bodyHeightMeters,
                               spec.nodes[n + 1u].position.z * in.bodyLengthMeters * sign);
            const float rl = glm::length(rb - ra);
            const float pl = glm::length(lp.nodes[n + 1u] - lp.nodes[n]);
            if (!(rl > 1e-4f)) continue;
            if (std::fabs(pl - rl) > relTol * std::max(rl, 0.05f)) return false;
        }
    }
    return true;
}

void setPatchAnimal(WildlifeRenderAnimal& a,
                    const WildlifeGroundProvider& provider,
                    int patchIndex) {
    const glm::vec2 c = WildlifeTerrainPatchProvider::patchCenter(patchIndex);
    a.position = c;
    const WildlifeGroundSample s = provider.sampleGround(c.x, c.y);
    if (s.valid()) {
        a.elevationMeters = s.position.y;
        a.groundNormal = s.normal;
    }
}

// Mutable analytic test heightfield for surface-change/revision tests.
class MutableTerrain final : public HeightFunction {
public:
    float offset = 0.0f;
    float slopeX = 0.0f;
    float slopeZ = 0.0f;
    float bump = 0.0f;
    float getHeightAt(float x, float z) const override {
        return offset + slopeX * x + slopeZ * z +
               bump * std::sin(1.3f * x + 0.4f) * std::cos(1.1f * z - 0.2f);
    }
};

class InvalidProvider final : public WildlifeGroundProvider {
public:
    WildlifeGroundSample sampleGround(float, float) const override {
        WildlifeGroundSample s;
        s.status = WildlifeGroundStatus::NoSurface;
        return s;
    }
    std::uint64_t revision() const override { return 1u; }
    std::uint64_t surfaceIdentity() const override { return 0x1234u; }
    WildlifeGroundProviderKind kind() const override {
        return WildlifeGroundProviderKind::AnalyticPatches;
    }
    const char* name() const override { return "invalid_test"; }
};

class ZoneInvalidProvider final : public WildlifeGroundProvider {
public:
    explicit ZoneInvalidProvider(std::shared_ptr<const WildlifeGroundProvider> base)
        : base_(std::move(base)) {}
    bool hasZone = false;
    float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
    WildlifeGroundSample sampleGround(float x, float z) const override {
        if (hasZone && x >= minX && x <= maxX && z >= minZ && z <= maxZ) {
            WildlifeGroundSample s;
            s.status = WildlifeGroundStatus::InvalidSurface;
            return s;
        }
        return base_->sampleGround(x, z);
    }
    std::uint64_t revision() const override { return base_->revision(); }
    std::uint64_t surfaceIdentity() const override {
        return base_->surfaceIdentity() ^ 0x55AAu;
    }
    WildlifeGroundProviderKind kind() const override {
        return WildlifeGroundProviderKind::AnalyticPatches;
    }
    const char* name() const override { return "zone_invalid_test"; }
private:
    std::shared_ptr<const WildlifeGroundProvider> base_;
};

void testGroundProviders() {
    // Contract: failed queries are explicit; never fabricated height/normal.
    WildlifeGroundSample invalid;
    check(invalid.status != WildlifeGroundStatus::Valid && !invalid.valid(),
          "provider: default sample is explicitly invalid");

    // Analytic heightfunction provider (flat/uphill/cross/uneven/step).
    for (int patch = 0; patch < static_cast<int>(
             WildlifeTerrainPatchProvider::kPatchCount); ++patch) {
        WildlifeTerrainPatchProvider p;
        const glm::vec2 c = WildlifeTerrainPatchProvider::patchCenter(patch);
        const WildlifeGroundSample s = p.sampleGround(c.x, c.y);
        check(s.valid() && s.status == WildlifeGroundStatus::Valid &&
                  finite3(s.position) && unitVec(s.normal) && s.normal.y > 0.0f &&
                  std::fabs(s.position.x - c.x) < 1e-6f &&
                  std::fabs(s.position.z - c.y) < 1e-6f,
              std::string("provider: patch valid sample ") +
                  WildlifeTerrainPatchProvider::patchName(patch));
        const WildlifeGroundSample s2 = p.sampleGround(c.x, c.y);
        check(s2.position == s.position && s2.normal == s.normal &&
                  s2.status == s.status,
              "provider: repeated query deterministic and identical");
        check(p.surfaceIdentity() == WildlifeTerrainPatchProvider{}.surfaceIdentity(),
              "provider: stable surface identity for same surface layout");
    }
    {
        WildlifeTerrainPatchProvider p1(7u), p2(8u);
        check(p1.revision() == 7u && p2.revision() == 8u &&
                  p1.surfaceIdentity() == p2.surfaceIdentity(),
              "provider: revision changes independently for cache invalidation");
    }
    {
        WildlifeTerrainPatchProvider p;
        const WildlifeGroundSample gap = p.sampleGround(0.0f, 0.0f);
        check(!gap.valid() && gap.status == WildlifeGroundStatus::OutOfBounds &&
                  gap.normal == glm::vec3(0.0f),
              "provider: gap between patches is explicit OutOfBounds, no zero-normal valid");
        const WildlifeGroundSample nan = p.sampleGround(std::nanf(""), 0.0f);
        check(!nan.valid() && nan.status == WildlifeGroundStatus::InvalidQuery,
              "provider: non-finite X is InvalidQuery");
        const WildlifeGroundSample infZ = p.sampleGround(0.0f, INFINITY);
        check(!infZ.valid() && infZ.status == WildlifeGroundStatus::InvalidQuery,
              "provider: non-finite Z is InvalidQuery");
        const glm::vec2 c = WildlifeTerrainPatchProvider::patchCenter(0);
        const WildlifeGroundSample zOut = p.sampleGround(c.x, 5.0f);
        check(!zOut.valid() && zOut.status == WildlifeGroundStatus::OutOfBounds,
              "provider: outside patch Z is OutOfBounds");
    }
    {
        auto terrain = std::make_shared<WildlifeAnalyticTerrain>();
        terrain->shape = WildlifeTerrainShape::Uphill;
        terrain->slope = 0.25f;
        WildlifeHeightFunctionGroundProvider p(
            terrain, BoundingBox(glm::vec3(-2, -10, -2), glm::vec3(2, 10, 2)),
            3u, 0.02f);
        const WildlifeGroundSample s = p.sampleGround(1.0f, -0.5f);
        check(s.valid() && std::fabs(s.position.y - 0.25f) < 1e-4f &&
                  s.normal.y > 0.9f && s.normal.x < -0.1f && unitVec(s.normal) &&
                  p.revision() == 3u && p.kind() == WildlifeGroundProviderKind::HeightFunction &&
                  std::string(p.name()) == "height_function",
              "provider: height-function uphill height/normal/status");
        const WildlifeGroundSample oob = p.sampleGround(3.0f, 0.0f);
        check(!oob.valid() && oob.status == WildlifeGroundStatus::OutOfBounds,
              "provider: height-function bounds enforced");
    }
    {
        // TerrainColumnGrid adapter (O(1) bilinear heights + normals).
        BoundingBox bounds(glm::vec3(-2, -10, -2), glm::vec3(2, 10, 2));
        const int w = 5, h = 5;
        std::vector<float> heights(static_cast<std::size_t>(w * h));
        for (int r = 0; r < h; ++r) {
            for (int c = 0; c < w; ++c) {
                const float x = -2.0f + static_cast<float>(c);
                const float z = -2.0f + static_cast<float>(r);
                heights[static_cast<std::size_t>(r * w + c)] =
                    0.2f * x - 0.1f * z + 0.05f * x * z;
            }
        }
        auto grid = std::make_shared<TerrainColumnGrid>();
        check(grid->bakeFromHeights(bounds, 1.0f, std::move(heights)),
              "provider: column grid baked for adapter test");
        WildlifeColumnGridGroundProvider p(grid, bounds, 5u, 0.05f);
        const WildlifeGroundSample s = p.sampleGround(0.25f, -0.25f);
        check(s.valid() && finite3(s.position) && unitVec(s.normal) &&
                  s.normal.y > 0.9f && p.kind() == WildlifeGroundProviderKind::ColumnGrid &&
                  p.revision() == 5u,
              "provider: column-grid height/normal/status");
        const WildlifeGroundSample oob = p.sampleGround(3.0f, 0.0f);
        check(!oob.valid() && oob.status == WildlifeGroundStatus::OutOfBounds,
              "provider: column-grid bounds enforced");
    }
    {
        // SDF octree adapter respects sign convention, bounds, normals and
        // resolution (negative inside solid, positive outside).
        auto treePtr = std::make_shared<Octree>(
            BoundingCube(glm::vec3(-4.0f), 8.0f), 1.0f);
        Octree& tree = *treePtr;
        const Simplifier simplifier(0.02f);
        const TriplanarMappingPainter painter;
        Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
        const Transformation model(glm::vec3(3.0f, 1.0f, 3.0f),
                                   glm::vec3(0.0f, -1.0f, 0.0f),
                                   0.0f, 0.0f, 0.0f);
        BoxDistanceFunction box(model, 0.5f);
        SimpleBrush brush(7);
        tree.apply(AddSignedDistanceOperation(), box, brush, painter,
                   0.5f, simplifier, noop, noop);
        WildlifeSdfOctreeGroundProvider p(treePtr, 2.0f, -3.5f, 0.25f, 64u, 20u);
        const WildlifeGroundSample s = p.sampleGround(0.3f, -0.2f);
        check(s.valid() && finite3(s.position) &&
                  std::fabs(s.position.y - 0.0f) < 0.08f &&
                  unitVec(s.normal) && s.normal.y > 0.8f &&
                  p.kind() == WildlifeGroundProviderKind::SdfOctree &&
                  p.revision() == treePtr->structureGeneration(),
              "provider: SDF octree finds top surface y~0 with upward normal (sign convention)");
        const WildlifeGroundSample out = p.sampleGround(9.0f, 0.0f);
        check(!out.valid() && out.status == WildlifeGroundStatus::OutOfBounds,
              "provider: SDF octree root XZ bounds enforced");
        const WildlifeGroundSample noSurf = p.sampleGround(3.5f, 3.5f);
        check(!noSurf.valid() &&
                  (noSurf.status == WildlifeGroundStatus::NoSurface ||
                   noSurf.status == WildlifeGroundStatus::InvalidSurface),
              "provider: SDF octree missing surface is explicit invalid");
        const WildlifeGroundSample nan = p.sampleGround(NAN, 0.0f);
        check(!nan.valid() && nan.status == WildlifeGroundStatus::InvalidQuery,
              "provider: SDF octree non-finite query explicit invalid");
        // Resolution/search bounds: query range excluding the surface returns
        // no surface instead of fabricating one.
        WildlifeSdfOctreeGroundProvider narrow(treePtr, -0.5f, -3.0f, 0.25f, 32u, 12u);
        const WildlifeGroundSample above = narrow.sampleGround(0.0f, 0.0f);
        check(!above.valid(),
              "provider: SDF octree search range bounds are respected");
    }
}

void testPlanarFallbackAndIdleRegression() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    const auto& deerP = profiles[deerIndex];
    const auto* deer = defaultWildlifeSpeciesAnatomyById("red_deer");
    check(deer != nullptr && deerIndex < profiles.size(),
          "fallback: red deer available");
    if (!deer) return;

    WildlifePoseInput in;
    in.bodyLengthMeters = deerP.bodyLengthMeters;
    in.bodyHeightMeters = deerP.bodyHeightMeters;
    in.speedMps = 0.4f;
    in.speedNorm = 0.4f / deerP.runSpeedMps;
    in.gaitStrength = 1.0f;
    in.moving = true;
    in.locomotionPhase = 0.8f;
    WildlifeGaitSelection sel = forcedMode(*deer, 0u);
    sel.phaseRad = in.locomotionPhase;
    sel.cycleFraction = WildlifeGaitController::wrapPhaseFraction(in.locomotionPhase);
    WildlifePoseSolveStats st;
    const WildlifeArticulatedPose pose =
        WildlifePoseSolver::solve(in, sel, *deer, 0, nullptr, &st);
    check(st.groundQueries == 0u && st.terrainContacts == 0u &&
              st.planarContacts > 0u && !pose.terrainContactActive &&
              !pose.supportValid,
          "fallback: no provider keeps explicit Task 04 planar contacts, zero queries");

    // Rest/inactive with a provider injected must not query and must match the
    // Task 03 baseline raw records for all 13 species (idle + resting).
    struct Expected { const char* id; std::uint64_t idle; std::uint64_t rest; };
    const Expected expected[] = {
        {"red_deer", 0xa5e8b82b4da862b5ull, 0xa51e173147326753ull},
        {"roe_deer", 0xdab02da861a9b7baull, 0xc7357be79e297b53ull},
        {"wild_boar", 0x7a1290815af235d0ull, 0xf2d34620bd7d203full},
        {"european_hare", 0x9e325cb7109aff75ull, 0xd4c48ac4cfb9cf4full},
        {"gray_wolf", 0xe06aa3634efb179full, 0xe32904efb32639a2ull},
        {"red_fox", 0xf1eae8e80e52a307ull, 0xa680ffca73ad773full},
        {"pheasant", 0xde440f682efea98full, 0xadea17f807356e70ull},
        {"mallard_duck", 0x3709b0c3901b951bull, 0xc984595b005abcc9ull},
        {"common_hawk", 0xe547bfc4a0037ee6ull, 0x82ab470aca503302ull},
        {"hedgehog", 0x1401f4b5fc749e23ull, 0x38f39e361b1fac59ull},
        {"common_lizard", 0x6fa58a75be967f8cull, 0x77eb34d6f6b43400ull},
        {"common_frog", 0xeb19180eca9817dfull, 0x2aa8bd18af204462ull},
        {"bumblebee", 0xa3c9accf0b760820ull, 0x9e33ce0d292c89b7ull},
    };
    WildlifeTerrainPatchProvider provider;
    const auto view = nearView();
    bool idleOk = true, restOk = true, restNoQuery = true;
    for (const Expected& e : expected) {
        const std::size_t si = wildlifeSpeciesIndexById(e.id);
        if (si >= profiles.size()) { idleOk = restOk = false; continue; }
        for (int mode = 0; mode < 2; ++mode) {
            WildlifeRenderAnimal animal = makeAnimal(
                0x1000ull + si, static_cast<std::uint32_t>(si),
                mode == 0 ? WildlifeBehavior::Idle : WildlifeBehavior::Resting,
                0.0f, 0.7f);
            const auto snap = WildlifeRenderSnapshot::createDiagnostic(
                {animal}, 2, 1000.0f, 4000.0f, 2048);
            WildlifeRenderer renderer;
            std::vector<DynamicSdfBodyGpu> bodies;
            renderer.build(snap, profiles, view.first, view.second, bodies,
                           nullptr, &provider);
            const std::uint64_t h = fnvRecords(bodies);
            if (mode == 0 && h != e.idle) idleOk = false;
            if (mode == 1 && h != e.rest) restOk = false;
            if (renderer.stats().groundQueries != 0u)
                restNoQuery = false;
        }
    }
    check(idleOk && restOk && restNoQuery,
          "rest: all 13 species idle/rest records byte-identical to Task 03 and query-free with provider");
}

void testTerrainFootContactAndSwing() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    const auto& deerP = profiles[deerIndex];
    const auto* deer = defaultWildlifeSpeciesAnatomyById("red_deer");
    if (!deer || deerIndex >= profiles.size()) {
        check(false, "contact: deer available");
        return;
    }
    WildlifeTerrainPatchProvider provider;
    const glm::vec2 patch = WildlifeTerrainPatchProvider::patchCenter(0); // flat
    const WildlifeGroundSample rootGround = provider.sampleGround(patch.x, patch.y);

    auto makeWalkInput = [&](float phase, float xOffset = 0.0f,
                             float speed = 0.35f,
                             int patchIndex = 0) {
        WildlifeRenderAnimal animal = makeAnimal(
            0xE100ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, speed, phase);
        setPatchAnimal(animal, provider, patchIndex);
        animal.position.x += xOffset;
        const WildlifeGroundSample g = provider.sampleGround(
            animal.position.x, animal.position.y);
        if (g.valid()) {
            animal.elevationMeters = g.position.y;
            animal.groundNormal = g.normal;
        }
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = phase;
        sel.cycleFraction = WildlifeGaitController::wrapPhaseFraction(phase);
        return std::make_pair(in, sel);
    };

    // Per-foot terrain contact and orientation on flat.
    {
        auto [in, sel] = makeWalkInput(0.25f);
        WildlifePoseSolveStats st;
        const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    &provider, &st);
        check(poseFinite(pose) && pose.active && pose.terrainContactActive &&
                  st.groundQueries > 0u && st.terrainContacts > 0u &&
                  st.planarContacts == 0u &&
                  pose.supportValid && pose.supportContactCount > 0u &&
                  !pose.supportPartial,
              "contact: flat terrain produces real terrain contacts (not planar fallback)");
        bool stanceContactOk = true, orientationOk = true;
        for (int i = 0; i < 4; ++i) {
            const auto& f = pose.feet[i];
            if (!f.valid) continue;
            if (f.stance) {
                if (!f.contact || !f.terrainContact || !f.terrainSampleValid ||
                    f.unreachable)
                    stanceContactOk = false;
            } else if (f.swing) {
                if (f.contact || f.terrainContact) stanceContactOk = false;
            }
            if (!unitQ(f.rotation) || !unitVec(f.groundNormal) ||
                f.groundNormal.y <= 0.0f || f.groundStatus !=
                    static_cast<std::uint8_t>(WildlifeGroundStatus::Valid))
                orientationOk = false;
        }
        check(stanceContactOk, "contact: stance feet contact only with confirmed terrain sample; swing non-contact");
        check(orientationOk, "contact: foot orientation uses local ground normal and normalized rest basis");
        check(segmentLengthsOk(*deer, in, pose),
              "contact: multi-segment limb lengths preserved on terrain");
        check(st.maxSegmentLengthError < 2.0e-3f && st.jointLimitViolations == 0u,
              "contact: measured max segment error bounded and no joint limit violations");
    }

    // Flat terrain matches Task 04 planar foot placement closely (continuity).
    {
        auto [in, sel] = makeWalkInput(1.1f);
        WildlifePoseSolveStats terrainStats, planarStats;
        const auto terrainPose = WildlifePoseSolver::solve(
            in, sel, *deer, 0, &provider, &terrainStats);
        const auto planarPose = WildlifePoseSolver::solve(
            in, sel, *deer, 0, nullptr, &planarStats);
        bool closeFeet = true;
        for (int i = 0; i < 4; ++i) {
            if (!terrainPose.feet[i].valid || !planarPose.feet[i].valid)
                continue;
            if (glm::length(terrainPose.feet[i].position -
                            planarPose.feet[i].position) > 8.0e-3f)
                closeFeet = false;
        }
        check(closeFeet,
              "contact: flat terrain contact converges to Task 04 planar placement");
    }

    // Independent per-foot elevations and normals on uneven/cross-slope.
    {
        // Uneven patch with snapshot ground normal from the root; feet see
        // different local heights/normals through the provider.
        const int unevenPatch = 4;
        const glm::vec2 c = WildlifeTerrainPatchProvider::patchCenter(unevenPatch);
        WildlifeRenderAnimal animal = makeAnimal(
            0xE200ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, 0.25f, 0.6f);
        setPatchAnimal(animal, provider, unevenPatch);
        animal.groundNormal = glm::vec3(0, 1, 0); // deliberately root-flat
        animal.elevationMeters = provider.sampleGround(c.x, c.y).position.y;
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = 0.6f;
        WildlifePoseSolveStats st;
        const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    &provider, &st);
        bool heightsDiffer = false, normalsDiffer = false;
        float minH = 1e9f, maxH = -1e9f;
        for (int i = 0; i < 4; ++i) {
            const auto& f = pose.feet[i];
            if (!f.valid || !f.terrainSampleValid) continue;
            minH = std::min(minH, f.supportPoint.y);
            maxH = std::max(maxH, f.supportPoint.y);
            for (int j = i + 1; j < 4; ++j) {
                if (!pose.feet[j].terrainSampleValid) continue;
                if (glm::length(f.groundNormal - pose.feet[j].groundNormal) > 1e-4f)
                    normalsDiffer = true;
            }
        }
        heightsDiffer = (maxH - minH) > 1.0e-4f;
        check(poseFinite(pose) && heightsDiffer && normalsDiffer &&
                  pose.supportValid && std::fabs(pose.supportPitchDeg) > 1e-3f,
              "contact: uneven terrain gives independent foot elevations/normals and support adaptation");
        check(pose.supportPitchDeg <= std::fabs(deer->gait.bodyPitchLimitDeg) &&
                  pose.supportRollDeg <= std::fabs(deer->gait.bodyRollLimitDeg) &&
                  std::fabs(pose.supportElevationMeters) <=
                      0.11f * in.bodyHeightMeters,
              "support: adapted pitch/roll/elevation are bounded and restrained");
    }

    // Stance planting: constant world contact over stance while body advances.
    {
        const float speed = 0.12f;
        const float cycle = deer->gait.modes[0].cycleSeconds;
        const float beta = deer->gait.modes[0].stanceFraction[0];
        glm::vec3 world0(0.0f), world1(0.0f);
        bool contact0 = false, contact1 = false;
        for (int i = 0; i < 2; ++i) {
            const float u = i == 0 ? 0.2f : 0.55f;
            const float phase = u * 2.0f * 3.14159265358979323846f;
            const float advance = speed * u * cycle;
            auto [in, sel] = makeWalkInput(phase, advance, speed, 0);
            WildlifePoseSolveStats st;
            const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                        &provider, &st);
            const auto& f = pose.feet[0];
            const glm::vec3 world = localToWorldPoint(in, f.position);
            if (i == 0) { world0 = world; contact0 = f.contact; }
            else { world1 = world; contact1 = f.contact; }
            (void)beta;
        }
        check(contact0 && contact1 &&
                  std::fabs(world0.y - world1.y) < 5e-3f &&
                  glm::length(glm::vec2(world0.x - world1.x,
                                        world0.z - world1.z)) < 1e-3f,
              "contact: stance foot remains planted at sampled world contact while body advances");
    }

    // Swing continuity and valid landing confirmation.
    {
        bool swingObserved = false, liftPositive = false, contactFalse = true;
        bool boundaryNearZero = true, landingValid = false;
        bool aboveGround = true;
        const float beta = deer->gait.modes[0].stanceFraction[0];
        const float sampleS[] = {0.0f, 0.03f, 0.25f, 0.5f, 0.75f, 0.97f};
        for (float s : sampleS) {
            const float u = beta + (1.0f - beta) * s;
            const float phase = u * 2.0f * 3.14159265358979323846f;
            auto [in, sel] = makeWalkInput(phase, 0.0f, 0.35f, 0);
            WildlifePoseSolveStats st;
            const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                        &provider, &st);
            const auto& f = pose.feet[0];
            if (!f.valid || !f.swing) continue;
            swingObserved = true;
            if (f.contact || f.terrainContact) contactFalse = false;
            if (f.liftMeters > 1e-5f && f.position.y > f.supportPoint.y - 1e-4f)
                liftPositive = true;
            if (s == 0.0f && f.liftMeters > 1e-5f)
                boundaryNearZero = false;
            if (f.terrainSampleValid && !f.unreachable) {
                if (f.position.y < f.supportPoint.y - 1e-4f)
                    aboveGround = false;
                if (s > 0.92f) landingValid = true;
            }
        }
        check(swingObserved && contactFalse && liftPositive &&
                  boundaryNearZero && aboveGround && landingValid,
              "swing: continuous non-contact swing with zero boundary lift, no penetration and confirmed valid landing surface");
    }

    // Missing/invalid sample: explicit partial support, no fabricated contact.
    {
        auto base = std::make_shared<WildlifeTerrainPatchProvider>();
        ZoneInvalidProvider zone(base);
        // Invalidate +Z half (one side) to test missing samples.
        zone.hasZone = true;
        zone.minX = -100.0f; zone.maxX = 100.0f;
        zone.minZ = 0.0f; zone.maxZ = 100.0f;
        WildlifeRenderAnimal animal = makeAnimal(
            0xE300ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, 0.3f, 0.25f);
        setPatchAnimal(animal, *base, 0);
        animal.groundNormal = glm::vec3(0, 1, 0);
        animal.elevationMeters = 0.0f;
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = 0.25f;
        WildlifePoseSolveStats st;
        const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    &zone, &st);
        bool invalidFootNoContact = true;
        int validContacts = 0, invalidSamples = 0;
        for (int i = 0; i < 4; ++i) {
            const auto& f = pose.feet[i];
            if (!f.valid) continue;
            if (f.groundStatus ==
                    static_cast<std::uint8_t>(WildlifeGroundStatus::InvalidSurface)) {
                ++invalidSamples;
                if (f.contact || f.terrainContact) invalidFootNoContact = false;
            }
            if (f.contact && f.terrainContact) ++validContacts;
        }
        check(poseFinite(pose) && invalidSamples > 0 && validContacts > 0 &&
                  invalidFootNoContact && st.groundQueryFailures > 0u &&
                  pose.supportPartial && pose.supportContactCount > 0u,
              "missing: invalid sample is explicit, partial support never fabricates contact");
    }
    {
        InvalidProvider invalid;
        WildlifeRenderAnimal animal = makeAnimal(
            0xE400ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, 0.3f, 0.25f);
        animal.position = patch;
        animal.elevationMeters = rootGround.position.y;
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = 0.25f;
        WildlifePoseSolveStats st;
        const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    &invalid, &st);
        bool anyContact = false;
        for (const auto& f : pose.feet)
            if (f.valid && (f.contact || f.terrainContact)) anyContact = true;
        check(poseFinite(pose) && !anyContact && !pose.terrainContactActive &&
                  !pose.supportValid && st.groundQueries > 0u &&
                  st.groundQueryFailures == st.groundQueries &&
                  st.invalidTargets > 0u &&
                  st.groundQueryFailures == st.groundQueries,
              "missing: all-invalid provider yields zero contacts but finite pose and explicit diagnostics");
    }

    // Steep terrain is not traversable contact; unreachable target never stretches.
    {
        auto steep = std::make_shared<WildlifeAnalyticTerrain>();
        steep->shape = WildlifeTerrainShape::Uphill;
        steep->slope = 2.5f; // ~68 degrees, normal.y < 0.55
        WildlifeHeightFunctionGroundProvider steepProvider(
            steep, BoundingBox(glm::vec3(-4, -100, -4), glm::vec3(4, 100, 4)),
            1u, 0.02f);
        WildlifeRenderAnimal animal = makeAnimal(
            0xE500ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, 0.25f, 0.25f);
        animal.position = glm::vec2(0.0f);
        animal.elevationMeters = 0.0f;
        animal.groundNormal = glm::vec3(0, 1, 0);
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = 0.25f;
        WildlifePoseSolveStats st;
        const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    &steepProvider, &st);
        bool anyTerrainContact = false;
        for (const auto& f : pose.feet)
            if (f.valid && f.terrainContact) anyTerrainContact = true;
        check(poseFinite(pose) && !anyTerrainContact &&
                  st.groundQuerySuccess > 0u && st.invalidTargets > 0u &&
                  segmentLengthsOk(*deer, in, pose),
              "terrain: steep slope samples rejected as contact, no climbing, lengths preserved");
    }

    // Explicit unreachable target beyond limb reach: no stretching, contact
    // rejected and unreachable diagnostic counted.
    {
        auto deep = std::make_shared<MutableTerrain>();
        deep->offset = -1.5f;
        WildlifeHeightFunctionGroundProvider deepProvider(
            deep, BoundingBox(glm::vec3(-5, -5, -5), glm::vec3(5, 5, 5)),
            1u, 0.02f);
        WildlifeRenderAnimal animal = makeAnimal(
            0xE550ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, 0.25f, 0.25f);
        animal.position = glm::vec2(0.0f);
        animal.elevationMeters = 0.0f;
        animal.groundNormal = glm::vec3(0, 1, 0);
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = 0.25f;
        WildlifePoseSolveStats st;
        const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    &deepProvider, &st);
        bool anyContact = false;
        for (const auto& f : pose.feet)
            if (f.valid && (f.contact || f.terrainContact)) anyContact = true;
        check(poseFinite(pose) && !anyContact && st.unreachableTargets > 0u &&
                  segmentLengthsOk(*deer, in, pose),
              "terrain: unreachable target beyond reach is rejected without stretching");
    }

    // Surface change updates contacts and cache validity; bounded continuous
    // foot response for small surface changes.
    {
        auto terrain = std::make_shared<MutableTerrain>();
        terrain->offset = 0.0f;
        auto provider1 = std::make_shared<WildlifeHeightFunctionGroundProvider>(
            terrain, BoundingBox(glm::vec3(-5, -5, -5), glm::vec3(5, 5, 5)),
            1u, 0.02f);
        WildlifeRenderAnimal animal = makeAnimal(
            0xE600ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
            WildlifeBehavior::Walking, 0.3f, 0.4f);
        animal.position = glm::vec2(0.0f);
        animal.elevationMeters = 0.0f;
        WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
        WildlifeGaitSelection sel = forcedMode(*deer, 0u);
        sel.phaseRad = 0.4f;
        const auto poseA = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                     provider1.get(), nullptr);
        terrain->offset = 0.03f;
        auto provider2 = std::make_shared<WildlifeHeightFunctionGroundProvider>(
            terrain, BoundingBox(glm::vec3(-5, -5, -5), glm::vec3(5, 5, 5)),
            2u, 0.02f);
        const auto poseB = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                     provider2.get(), nullptr);
        float maxDelta = 0.0f;
        bool changed = false;
        for (int i = 0; i < 4; ++i) {
            const float d = glm::length(poseB.feet[i].position -
                                        poseA.feet[i].position);
            maxDelta = std::max(maxDelta, d);
            if (poseB.feet[i].terrainSampleValid &&
                std::fabs(poseB.feet[i].supportPoint.y -
                          poseA.feet[i].supportPoint.y) > 1e-3f)
                changed = true;
        }
        check(changed && maxDelta < 0.05f && poseFinite(poseB),
              "terrain change: contacts update smoothly on small surface change without teleport");

        // Renderer cache invalidates on provider revision/terrain change.
        const auto view = viewAt(animal.position);
        const auto snap = WildlifeRenderSnapshot::createDiagnostic(
            {animal}, 2, 1000.0f, 4000.0f, 2048);
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        renderer.build(snap, profiles, view.viewProj, view.camera, bodies,
                       nullptr, provider1.get());
        const auto firstBodies = bodies;
        const uint32_t firstQueries = renderer.stats().groundQueries;
        renderer.build(snap, profiles, view.viewProj, view.camera, bodies,
                       nullptr, provider1.get());
        check(renderer.stats().poseSolves == 0u &&
                  renderer.stats().reusedAnimals == 1u &&
                  renderer.stats().groundQueries == 0u &&
                  bodies.size() == firstBodies.size() &&
                  std::memcmp(bodies.data(), firstBodies.data(),
                              bodies.size() * sizeof(DynamicSdfBodyGpu)) == 0,
              "cache: unchanged snapshot/provider reuses bodies with zero terrain queries");
        terrain->offset = 0.05f;
        auto provider3 = std::make_shared<WildlifeHeightFunctionGroundProvider>(
            terrain, BoundingBox(glm::vec3(-5, -5, -5), glm::vec3(5, 5, 5)),
            3u, 0.02f);
        renderer.build(snap, profiles, view.viewProj, view.camera, bodies,
                       nullptr, provider3.get());
        check(renderer.stats().poseSolves == 1u &&
                  renderer.stats().updatedAnimals == 1u &&
                  renderer.stats().cacheInvalidations >= 1u &&
                  renderer.stats().groundQueries > 0u &&
                  renderer.stats().groundQueries != firstQueries + 1u,
              "cache: provider revision/surface change invalidates and re-queries");
        // Same revision reuse after rebuild.
        renderer.build(snap, profiles, view.viewProj, view.camera, bodies,
                       nullptr, provider3.get());
        check(renderer.stats().poseSolves == 0u &&
                  renderer.stats().groundQueries == 0u &&
                  renderer.stats().reusedAnimals == 1u,
              "cache: unchanged new provider revision reuses again");
    }

    // Heading changes keep valid contacts.
    {
        bool ok = true;
        for (int k = 0; k < 4; ++k) {
            const float yaw = k * 0.7f;
            WildlifeRenderAnimal animal = makeAnimal(
                0xE700ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
                WildlifeBehavior::Walking, 0.35f, 0.5f);
            animal.position = patch;
            animal.elevationMeters = rootGround.position.y;
            animal.groundNormal = rootGround.normal;
            animal.heading = glm::vec2(std::cos(yaw), std::sin(yaw));
            WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
            WildlifeGaitSelection sel = forcedMode(*deer, 0u);
            sel.phaseRad = 0.5f;
            WildlifePoseSolveStats st;
            const auto pose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                        &provider, &st);
            if (!poseFinite(pose) || !pose.terrainContactActive ||
                st.terrainContacts == 0u || !segmentLengthsOk(*deer, in, pose))
                ok = false;
        }
        check(ok, "contact: heading changes preserve valid planted terrain contacts");
    }
}

void testBodySupportAdaptation() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    const auto& deerP = profiles[deerIndex];
    const auto* deer = defaultWildlifeSpeciesAnatomyById("red_deer");
    if (!deer || deerIndex >= profiles.size()) {
        check(false, "support: deer available");
        return;
    }
    // Gentle diagonal slope with flat snapshot ground normal forces the
    // support estimate to adapt bounded pitch+roll; removing one foot sample
    // leaves the estimate stable.
    auto terrain = std::make_shared<MutableTerrain>();
    terrain->slopeX = 0.12f;
    terrain->slopeZ = 0.08f;
    auto base = std::make_shared<WildlifeHeightFunctionGroundProvider>(
        terrain, BoundingBox(glm::vec3(-5, -5, -5), glm::vec3(5, 5, 5)),
        1u, 0.02f);
    ZoneInvalidProvider partial(base);
    WildlifeRenderAnimal animal = makeAnimal(
        0xF100ull + deerIndex, static_cast<std::uint32_t>(deerIndex),
        WildlifeBehavior::Walking, 0.3f, 0.2f);
    animal.position = glm::vec2(0.0f);
    animal.elevationMeters = 0.0f;
    animal.groundNormal = glm::vec3(0, 1, 0);
    WildlifePoseInput in = WildlifePoseInput::extract(animal, deerP, *deer, 0);
    WildlifeGaitSelection sel = forcedMode(*deer, 0u);
    sel.phaseRad = 0.2f;
    const auto fullPose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                    base.get(), nullptr);
    check(poseFinite(fullPose) && fullPose.supportValid &&
              fullPose.supportContactCount >= 3u &&
              fullPose.supportPitchDeg > 0.5f &&
              std::fabs(fullPose.supportRollDeg) > 0.2f &&
              std::fabs(fullPose.supportElevationMeters) > 1e-4f,
          "support: full terrain contacts adapt torso pitch/roll/elevation");

    // Invalidate one foot sample region (front +Z quadrant around ~0.4, 0.25).
    partial.hasZone = true;
    partial.minX = 0.15f; partial.maxX = 0.70f;
    partial.minZ = 0.05f; partial.maxZ = 0.60f;
    const auto partialPose = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                       &partial, nullptr);
    check(poseFinite(partialPose) && partialPose.supportValid &&
              partialPose.supportPartial &&
              partialPose.supportContactCount < fullPose.supportContactCount &&
              std::fabs(partialPose.supportPitchDeg - fullPose.supportPitchDeg) < 1.5f &&
              std::fabs(partialPose.supportRollDeg - fullPose.supportRollDeg) < 1.5f &&
              std::fabs(partialPose.supportElevationMeters -
                        fullPose.supportElevationMeters) < 0.02f,
          "support: one missing foot sample stays partial without destabilising pitch/roll/elevation");

    // No valid contacts => no fabricated support adaptation.
    InvalidProvider invalid;
    const auto none = WildlifePoseSolver::solve(in, sel, *deer, 0,
                                                &invalid, nullptr);
    check(poseFinite(none) && !none.supportValid && !none.terrainContactActive &&
              none.supportContactCount == 0u,
          "support: zero valid contacts disables support adaptation cleanly");
}

void testMultiSegmentAndSpecies() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const auto& anatomies = defaultWildlifeSpeciesAnatomies();
    check(profiles.size() == 13u && anatomies.size() == 13u,
          "species: 13 catalogue profiles/anatomies preserved");
    WildlifeTerrainPatchProvider provider;

    // Two-segment regression (bee/lizard/bird 3-node chains on terrain).
    {
        const auto* bee = defaultWildlifeSpeciesAnatomyById("bumblebee");
        const std::size_t si = wildlifeSpeciesIndexById("bumblebee");
        check(bee && si < profiles.size(), "species: bumblebee available");
        if (bee && si < profiles.size()) {
            WildlifeRenderAnimal a = makeAnimal(
                0xA000ull + si, static_cast<std::uint32_t>(si),
                WildlifeBehavior::Walking, profiles[si].walkSpeedMps, 0.5f);
            setPatchAnimal(a, provider, 4); // uneven
            WildlifePoseInput in = WildlifePoseInput::extract(a, profiles[si], *bee, 0);
            WildlifeGaitSelection sel = forcedMode(*bee, 1u); // tripod is mode 1? select by family
            // Ensure the explicit Tripod mode is selected deterministically.
            for (std::uint8_t m = 0; m < bee->gait.modeCount; ++m)
                if (bee->gait.modes[m].family == WildlifeGaitFamily::InsectTripod)
                    sel = forcedMode(*bee, m);
            sel.phaseRad = 0.5f;
            WildlifePoseSolveStats st;
            const auto pose = WildlifePoseSolver::solve(in, sel, *bee, 0,
                                                        &provider, &st);
            check(poseFinite(pose) && pose.gaitFamily == WildlifeGaitFamily::InsectTripod &&
                      segmentLengthsOk(*bee, in, pose) &&
                      st.solverIterations > 0u &&
                      st.groundQueries <= 6u && st.groundQueries >= 1u &&
                      st.jointLimitViolations == 0u,
                  "multi-segment: bee 6-leg tripod uses separate bounded solver path, lengths/iterations bounded");
            // Four wings retained.
            int validWings = 0;
            for (int w = 0; w < 4; ++w) if (pose.wings[w].valid) ++validWings;
            check(validWings == 4, "species: bee retains four-wing articulation");
        }
    }

    // 4/5-node chains: full solver preserves lengths, limits, bend side and
    // determinism across all 13 species/gait families on all terrain patches.
    bool allFinite = true, allLengths = true, noViolations = true;
    bool allTerrainPose = true, supportValid = true;
    bool bendOk = true, deterministic = true;
    bool hopNoArtificialSupport = true, flightNoGround = true;
    int visitedContacts = 0;
    for (std::uint32_t si = 0; si < profiles.size(); ++si) {
        const auto& p = profiles[si];
        const auto& anat = anatomies[si];
        for (int patch = 0; patch < static_cast<int>(
                 WildlifeTerrainPatchProvider::kPatchCount); ++patch) {
            for (int phaseIdx = 0; phaseIdx < 4; ++phaseIdx) {
                const float phase = static_cast<float>(phaseIdx) * 1.4f;
                WildlifeRenderAnimal a = makeAnimal(
                    0xB000ull + si * 0x20u + patch * 4u + phaseIdx, si,
                    phaseIdx % 2 == 0 ? WildlifeBehavior::Walking
                                      : WildlifeBehavior::Running,
                    phaseIdx % 2 == 0 ? p.walkSpeedMps : p.runSpeedMps * 0.45f,
                    phase);
                setPatchAnimal(a, provider, patch);
                const int lod = phaseIdx == 3 ? 1 : 0;
                WildlifePoseInput in = WildlifePoseInput::extract(a, p, anat, lod);
                WildlifeGaitSelection sel = WildlifeGaitController::select(in, anat);
                WildlifePoseSolveStats st;
                const auto pose = WildlifePoseSolver::solve(in, sel, anat, lod,
                                                            &provider, &st);
                if (!poseFinite(pose)) allFinite = false;
                if (!segmentLengthsOk(anat, in, pose)) allLengths = false;
                if (st.jointLimitViolations != 0u) noViolations = false;
                if (lod == 0 && pose.contactSolved && !pose.terrainContactActive &&
                    !pose.supportValid) {
                    // Idle rest inactive is allowed; moving gait should use terrain
                    // unless altitude/flight mode is selected.
                    bool flightMode = anat.gait.modeCount > 0u &&
                        (sel.families[0] == WildlifeGaitFamily::Flight ||
                         (sel.activeModeCount > 1u &&
                          sel.families[1] == WildlifeGaitFamily::Flight &&
                          sel.flightWeight > 0.9f));
                    if (!flightMode) allTerrainPose = false;
                }
                if (pose.supportValid && pose.supportContactCount == 0u)
                    supportValid = false;
                if (st.terrainContacts > 0) ++visitedContacts;
                if (phaseIdx == 0 && lod == 0) {
                    WildlifePoseSolveStats st2;
                    const auto pose2 = WildlifePoseSolver::solve(
                        in, sel, anat, lod, &provider, &st2);
                    if (pose.cacheHash() != pose2.cacheHash() ||
                        pose.cacheHash() == 0u)
                        deterministic = false;
                }
                // Bend side: for non-insect 4+ node chains on terrain the knee
                // stays on the rest bend side relative to the root-end chord.
                if (!anat.insect.enabled && lod == 0) {
                    for (int idx = 0; idx < kWildlifeMaxLimbPairs * 2; ++idx) {
                        const auto& lp = pose.limbs[idx];
                        if (!lp.valid || lp.nodeCount < 4u) continue;
                        const std::uint8_t pairIdx = lp.limbPairIndex;
                        if (pairIdx >= anat.limbPairCount) continue;
                        const auto& spec = anat.limbs[pairIdx];
                        const float sign = idx % 2 == 0 ? 1.0f : -1.0f;
                        const glm::vec3 r0(spec.nodes[0].position.x * in.bodyLengthMeters,
                                           spec.nodes[0].position.y * in.bodyHeightMeters,
                                           spec.nodes[0].position.z * in.bodyLengthMeters * sign);
                        const glm::vec3 r1(spec.nodes[1].position.x * in.bodyLengthMeters,
                                           spec.nodes[1].position.y * in.bodyHeightMeters,
                                           spec.nodes[1].position.z * in.bodyLengthMeters * sign);
                        const glm::vec3 rn(spec.nodes[lp.nodeCount - 1u].position.x * in.bodyLengthMeters,
                                           spec.nodes[lp.nodeCount - 1u].position.y * in.bodyHeightMeters,
                                           spec.nodes[lp.nodeCount - 1u].position.z * in.bodyLengthMeters * sign);
                        const glm::vec3 chord = glm::normalize(rn - r0);
                        glm::vec3 bend = (r1 - r0) - chord * glm::dot(r1 - r0, chord);
                        const auto& tf = pose.limbs[idx];
                        glm::vec3 p0 = tf.nodes[0];
                        glm::vec3 p1 = tf.nodes[1];
                        glm::vec3 pn = tf.nodes[lp.nodeCount - 1u];
                        const glm::vec3 pchord = glm::normalize(pn - p0);
                        glm::vec3 pbend = (p1 - p0) - pchord * glm::dot(p1 - p0, pchord);
                        if (glm::length(bend) > 1e-4f) {
                            // Rest/parent orientation sign is preserved loosely:
                            // the posed knee must not permanently flip sides
                            // relative to the torso-transformed rest bend.
                            // Compare projected bend directions in pose torso
                            // frame via root transform (which is identity-ish).
                            const glm::vec3 parentBend = pose.rootTransform.rotation * bend;
                            if (glm::dot(pbend, parentBend) < -1.0e-5f &&
                                glm::length(pbend) > 1e-3f &&
                                glm::length(parentBend) > 1e-3f)
                                bendOk = false;
                        }
                    }
                }
                const bool flightMode = sel.activeModeCount > 0u &&
                    sel.families[0] == WildlifeGaitFamily::Flight &&
                    sel.idleWeight == 0.0f;
                if (flightMode && st.groundQueries != 0u)
                    flightNoGround = false;
                if (anat.id == "common_frog" || anat.id == "european_hare") {
                    if (pose.supportContactCount > 0u &&
                        pose.supportPartial &&
                        pose.supportContactCount < 2u)
                        hopNoArtificialSupport = false;
                }
            }
        }
    }
    check(allFinite, "species: all 13 species x 6 terrains x phases finite/normalised");
    check(allLengths, "species: segment lengths preserved across all species/terrains");
    check(noViolations, "species: zero joint-limit violations on traversable terrain");
    check(allTerrainPose, "species: active ground gaits carry terrain contact diagnostics");
    check(supportValid, "support: support never claims valid with zero contacts");
    check(bendOk, "species: vertebrate knee bend direction not inverted");
    check(deterministic, "determinism: identical inputs/provider samples produce identical pose hash");
    check(flightNoGround, "species: explicit flight mode issues zero ground queries");
    check(visitedContacts > 0, "species: terrain contacts observed across matrix");

    // Hop/flight state: frog/hare airborne phases have no artificial support;
    // flyers in flight mode never query ground and keep 4 wings/bee legs.
    {
        const auto* hawk = defaultWildlifeSpeciesAnatomyById("common_hawk");
        const std::size_t hi = wildlifeSpeciesIndexById("common_hawk");
        if (hawk && hi < profiles.size()) {
            WildlifeRenderAnimal a = makeAnimal(
                0xC000ull + hi, static_cast<std::uint32_t>(hi),
                WildlifeBehavior::Escaping, profiles[hi].runSpeedMps * 0.7f,
                0.5f, 0.5f);
            setPatchAnimal(a, provider, 0);
            WildlifePoseInput in = WildlifePoseInput::extract(a, profiles[hi], *hawk, 0);
            WildlifeGaitSelection sel = WildlifeGaitController::select(in, *hawk);
            WildlifePoseSolveStats st;
            const auto pose = WildlifePoseSolver::solve(in, sel, *hawk, 0,
                                                        &provider, &st);
            bool anyTerrainContact = false;
            for (const auto& f : pose.feet)
                if (f.valid && f.terrainContact) anyTerrainContact = true;
            check(poseFinite(pose) && st.groundQueries == 0u &&
                      !anyTerrainContact && !pose.supportValid &&
                      pose.wings[0].valid && pose.wings[1].valid &&
                      pose.wings[0].extension > 0.99f,
                  "flight: hawk flight state skips ground queries/contacts and preserves extended wings");
        }
        // Frog squash/hop with terrain provider: during full airborne phase no
        // support estimate but finite limbs, and landing returns contacts.
        const auto* frog = defaultWildlifeSpeciesAnatomyById("common_frog");
        const std::size_t fi = wildlifeSpeciesIndexById("common_frog");
        if (frog && fi < profiles.size()) {
            bool sawNoSupport = false, sawSupport = false, frogFinite = true;
            for (int k = 0; k < 24; ++k) {
                const float phase = static_cast<float>(k) * 0.27f;
                WildlifeRenderAnimal a = makeAnimal(
                    0xC100ull + fi, static_cast<std::uint32_t>(fi),
                    WildlifeBehavior::Running, profiles[fi].runSpeedMps * 0.8f,
                    phase);
                setPatchAnimal(a, provider, 4);
                WildlifePoseInput in = WildlifePoseInput::extract(a, profiles[fi], *frog, 0);
                WildlifeGaitSelection sel = WildlifeGaitController::select(in, *frog);
                const auto pose = WildlifePoseSolver::solve(in, sel, *frog, 0,
                                                            &provider, nullptr);
                if (!poseFinite(pose)) frogFinite = false;
                if (!pose.supportValid && pose.supportContactCount == 0u)
                    sawNoSupport = true;
                if (pose.supportValid) sawSupport = true;
            }
            check(frogFinite && sawSupport && sawNoSupport &&
                      hopNoArtificialSupport,
                  "hop: frog uses real contacts when planted and no artificial support when airborne");
        }
    }

    // LOD/cache/query budgets: near per-foot, mid one tangent query, far zero,
    // culled/aggregate zero; unchanged cache reuse.
    {
        const std::size_t si = wildlifeSpeciesIndexById("red_deer");
        const auto& p = profiles[si];
        const auto& anat = anatomies[si];
        WildlifeRenderAnimal fine = makeAnimal(
            0xC200ull + si, si, WildlifeBehavior::Walking,
            p.walkSpeedMps * 0.2f, 0.4f);
        setPatchAnimal(fine, provider, 4); // uneven
        const auto view = viewAt(fine.position);
        WildlifeRenderer nearR, midR, farR, cullR, aggR;
        std::vector<DynamicSdfBodyGpu> bodies;
        const auto nearSnap = WildlifeRenderSnapshot::createDiagnostic(
            {fine}, 2, 1000.0f, 4000.0f, 2048);
        nearR.build(nearSnap, profiles, view.viewProj, view.camera, bodies,
                    nullptr, &provider);
        check(nearR.stats().nearLodAnimals == 1u &&
                  nearR.stats().nearGroundQueries ==
                      nearR.stats().groundQueries &&
                  nearR.stats().nearGroundQueries >= 4u &&
                  nearR.stats().nearGroundQueries <= 8u &&
                  nearR.stats().terrainContacts > 0u,
              "LOD: near queries per foot (<=2 blended modes) and solves contacts");
        const auto midSnap = WildlifeRenderSnapshot::createDiagnostic(
            {fine}, 2, 0.0f, 100.0f, 2048);
        midR.build(midSnap, profiles, view.viewProj, view.camera, bodies,
                   nullptr, &provider);
        check(midR.stats().midLodAnimals == 1u &&
                  midR.stats().midGroundQueries == 1u &&
                  midR.stats().groundQueries == 1u &&
                  midR.stats().midTangentContacts > 0u &&
                  midR.stats().terrainContacts > 0u &&
                  bodies.size() == 48u,
              "LOD: mid uses one measured terrain tangent sample and preserves terrain adaptation");
        const auto farSnap = WildlifeRenderSnapshot::createDiagnostic(
            {fine}, 2, 0.0f, 1.0f, 2048);
        farR.build(farSnap, profiles, view.viewProj, view.camera, bodies,
                   nullptr, &provider);
        check(farR.stats().farLodAnimals == 1u &&
                  farR.stats().groundQueries == 0u &&
                  farR.stats().farGroundQueries == 0u &&
                  farR.stats().terrainContacts == 0u &&
                  bodies.size() == 18u,
              "LOD: far skips per-foot terrain queries and contact solve");
        const glm::vec3 awayCam(1000.0f, 0.5f, 1000.0f);
        const glm::mat4 awayView = glm::lookAt(
            awayCam, glm::vec3(1000.0f, 0.1f, 999.0f), glm::vec3(0, 1, 0));
        const glm::mat4 awayVp = glm::perspective(
            glm::radians(35.0f), 16.0f / 9.0f, 0.01f, 200.0f) * awayView;
        cullR.build(nearSnap, profiles, awayVp, awayCam, bodies,
                    nullptr, &provider);
        check(cullR.stats().culledAnimals == 1u &&
                  cullR.stats().poseSolves == 0u &&
                  cullR.stats().groundQueries == 0u,
              "LOD: culled animals issue zero ground queries");
        WildlifeRenderAnimal agg = fine;
        agg.aggregate = true;
        agg.aggregateCount = 3u;
        const auto aggSnap = WildlifeRenderSnapshot::createDiagnostic(
            {agg}, 2, 1000.0f, 4000.0f, 2048);
        aggR.build(aggSnap, profiles, view.viewProj, view.camera, bodies,
                   nullptr, &provider);
        check(aggR.stats().aggregateMarkers == 1u &&
                  aggR.stats().poseSolves == 0u &&
                  aggR.stats().groundQueries == 0u,
              "LOD: aggregate markers issue zero ground queries");
        (void)anat;
    }

    // Compatibility and multi-animal occupancy unchanged.
    static_assert(sizeof(DynamicSdfBodyGpu) == 192u,
                  "DynamicSdfBodyGpu must stay 192 B");
    check(sizeof(DynamicSdfBodyGpu) == 192u &&
              kDynamicSdfMaxBodies == 2048u && kDynamicSdfMaxPlanes == 8192u,
          "compat: 192 B record and 2048/8192 budgets unchanged");
    {
        const std::size_t hi = wildlifeSpeciesIndexById("hedgehog");
        const auto& hp = profiles[hi];
        std::vector<WildlifeRenderAnimal> animals;
        for (int i = 0; i < 22; ++i) {
            WildlifeRenderAnimal a = makeAnimal(
                0xD000ull + static_cast<std::uint64_t>(i),
                static_cast<std::uint32_t>(hi), WildlifeBehavior::Walking,
                hp.walkSpeedMps, static_cast<float>(i) * 0.3f);
            animals.push_back(a);
        }
        for (std::size_t i = 0; i < animals.size(); ++i) {
            const int patch = static_cast<int>(i % 6u);
            setPatchAnimal(animals[i], provider, patch);
            animals[i].position.x += static_cast<float>(i / 6u) * 0.15f;
        }
        const auto snap = WildlifeRenderSnapshot::createDiagnostic(
            animals, 2, 1000.0f, 4000.0f, 2048);
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        const glm::vec3 wideCam(0.0f, 26.0f, 34.0f);
        const glm::mat4 wideView = glm::lookAt(
            wideCam, glm::vec3(0.0f), glm::vec3(0, 1, 0));
        const glm::mat4 wideVp = glm::perspective(
            glm::radians(65.0f), 16.0f / 9.0f, 0.1f, 200.0f) * wideView;
        renderer.build(snap, profiles, wideVp, wideCam, bodies,
                       nullptr, &provider);
        check(renderer.stats().visibleAnimals == 22u &&
                  renderer.stats().bodyCount == 2002u &&
                  renderer.stats().capSkippedAnimals == 0u,
              "budget: 22 hedgehogs remain 2002/2048 bodies with terrain contacts (no cap increase)");
    }
}

void testCompatibilityLegacyABIAndWarnings() {
    // Deterministic solver with no hidden frame state across two independent
    // renderers and repeated solves on terrain.
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t si = wildlifeSpeciesIndexById("european_hare");
    const auto& p = profiles[si];
    WildlifeTerrainPatchProvider provider;
    WildlifeRenderAnimal a = makeAnimal(
        0xEE00ull + si, static_cast<std::uint32_t>(si),
        WildlifeBehavior::Running, p.runSpeedMps * 0.85f, 0.9f);
    setPatchAnimal(a, provider, 4);
    const auto snap = WildlifeRenderSnapshot::createDiagnostic(
        {a}, 2, 1000.0f, 4000.0f, 2048);
    const auto view = viewAt(a.position);
    WildlifeRenderer r1, r2;
    std::vector<DynamicSdfBodyGpu> b1, b2;
    r1.build(snap, profiles, view.viewProj, view.camera, b1, nullptr, &provider);
    r2.build(snap, profiles, view.viewProj, view.camera, b2, nullptr, &provider);
    check(!b1.empty() && b1.size() == b2.size() &&
              std::memcmp(b1.data(), b2.data(),
                          b1.size() * sizeof(DynamicSdfBodyGpu)) == 0,
          "determinism: independent renderers yield byte-identical terrain-conforming records");
}

} // namespace

int main() {
    testGroundProviders();
    testPlanarFallbackAndIdleRegression();
    testTerrainFootContactAndSwing();
    testBodySupportAdaptation();
    testMultiSegmentAndSpecies();
    testCompatibilityLegacyABIAndWarnings();
    std::cout << "wildlife_terrain_contact_test: " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
