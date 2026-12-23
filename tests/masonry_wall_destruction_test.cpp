#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/settings/SdfMasonryWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfMasonryWallSimulation.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool ok, const char* name) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        std::printf("FAIL: %s\n", name);
    }
}

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.x) && std::isfinite(q.y) &&
           std::isfinite(q.z) && std::isfinite(q.w);
}

}  // namespace

int main() {
    const auto tStart = std::chrono::steady_clock::now();
    SdfMasonryWallDestructionSettings settings;
    settings.enabled = true;
    settings.clamp();
    check(settings.validate(), "default masonry settings validate");
    check(std::fabs(settings.substepSeconds() - 1.0 / 120.0) < 1e-12,
          "default 30 Hz x 4 substeps is 120 Hz physics");
    check(settings.fixedStepsForDuration(12.0) == 1440,
          "12 s timeline is 1440 fixed 120 Hz steps");
    check(settings.fixedStepsForDuration(1.0 / 30.0) == 4,
          "each 30 FPS frame is four fixed steps");
    check(settings.wall.brickLength > 0.2f && settings.wall.brickLength < 0.23f &&
              settings.wall.brickHeight > 0.06f && settings.wall.brickHeight < 0.07f &&
              settings.wall.brickDepth > 0.09f && settings.wall.brickDepth < 0.12f,
          "default brick modules have realistic clay-brick proportions");

    // JSON round-trip and content-hash sensitivity.
    SdfMasonryWallDestructionSettings edited = settings;
    edited.wall.seed = 444u;
    edited.sphere.radius = 0.53f;
    edited.structure.crackSpeed = 0.71f;
    edited.physics.solverIterations = 12;
    edited.visual.dustIntensity = 0.7f;
    const uint64_t baseHash = settings.contentHash();
    check(edited.contentHash() != baseHash,
          "masonry content hash changes with edited parameters");
    JsonWriter writer;
    edited.writeJson(writer);
    geojson::Value node;
    std::string error;
    check(geojson::parse(writer.str(), node, error),
          "serialized masonry settings parse");
    SdfMasonryWallDestructionSettings loaded;
    check(SdfMasonryWallDestructionSettings::readJson(node, loaded, &error),
          "masonry settings readJson succeeds");
    check(loaded.wall.seed == 444u &&
              std::fabs(loaded.sphere.radius - 0.53f) < 1e-5f &&
              std::fabs(loaded.structure.crackSpeed - 0.71f) < 1e-5f &&
              loaded.physics.solverIterations == 12 &&
              std::fabs(loaded.visual.dustIntensity - 0.7f) < 1e-5f,
          "masonry settings round-trip every parameter block");
    check(std::fabs(loaded.substepSeconds() - 1.0 / 120.0) < 1e-12,
          "loaded masonry settings preserve fixed-step rate");

    SdfMasonryWallSimulation sim;
    sim.reset(settings);
    check(sim.checkpointCount() >= 1 && sim.hasCheckpointAtStep(0),
          "masonry simulation stores initial checkpoint");
    check(sim.bricks().size() > 250 && sim.bricks().size() < 380,
          "running-bond wall constructs ~300 individual bricks");
    check(sim.stats().fullBrickCount > 120 && sim.stats().halfBrickCount > 20,
          "running bond has full bricks and half-bat end bricks");
    check(sim.stats().rows >= 20 && sim.stats().columns >= 8,
          "brick layout rows/columns derived from wall dimensions");
    check(sim.stats().bondCount > sim.bricks().size(),
          "mortar/support bond graph connects adjacent bricks");
    std::unordered_set<uint32_t> brickGeometryIds;
    bool allStaticAtStart = true;
    bool allBricksBox = true;
    bool noVoronoiShapes = true;
    for (const SdfMasonryWallSimulation::Brick& brick : sim.bricks()) {
        const SdfRigidBody* body = sim.world().findBody(brick.bodyId);
        if (!body) { allStaticAtStart = false; continue; }
        if (!body->isStatic) allStaticAtStart = false;
        brickGeometryIds.insert(body->geometryId);
        const SdfLocalGeometry& geom =
            sim.world().geometryLibrary().get(body->geometryId);
        if (geom.type != SdfLocalShapeType::Box) allBricksBox = false;
        if (geom.type == SdfLocalShapeType::BrickWall ||
            geom.type == SdfLocalShapeType::BrickWallFragment)
            noVoronoiShapes = false;
    }
    check(allStaticAtStart && !sim.impacted(),
          "all bricks start structurally supported as static bodies");
    check(allBricksBox && noVoronoiShapes,
          "masonry bricks are analytic boxes; no Voronoi/wall-fragment geometry");
    check(brickGeometryIds.size() == 2u,
          "all bricks share two brick-size SDF geometries");
    check(sim.world().geometryLibrary().size() == 4u,
          "geometry library stores only full/half brick, ground and sphere SDFs");
    check(sim.sphereBodyId() != 0u && sim.groundBodyId() != 0u,
          "projectile and ground bodies exist");

    // Approach: sphere rolls on the floor without triggering early failure.
    sim.advanceToTime(1.0);
    check(!sim.impacted() && sim.stats().detachedBrickCount == 0u,
          "no brick detaches during the initial approach");
    const SdfRigidBody* sphereApproach = sim.world().findBody(sim.sphereBodyId());
    check(sphereApproach && std::fabs(sphereApproach->position.y - 0.5f) < 0.08f &&
              sphereApproach->linearVelocity.z < -5.0f,
          "projectile rolls along the ground toward the wall at ~8 m/s");

    // 2-3 s: impact and initial local failure.
    int impactFrame = -1;
    uint32_t detachedAtImpact = 0u;
    uint32_t detachedAt3s = 0u;
    uint32_t detachedAt5s = 0u;
    uint32_t detachedAt8s = 0u;
    uint32_t maxDust = 0u;
    uint32_t maxChips = 0u;
    bool anyAngularMotion = false;
    bool anyOrientationChange = false;
    const auto initialOrientations = [&] {
        std::vector<glm::quat> out;
        out.reserve(sim.bricks().size());
        for (const SdfMasonryWallSimulation::Brick& brick : sim.bricks()) {
            const SdfRigidBody* body = sim.world().findBody(brick.bodyId);
            out.push_back(body ? body->orientation
                               : glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        }
        return out;
    }();
    for (int frame = 1; frame <= 360; ++frame) {
        sim.advanceToTime(static_cast<double>(frame) / 30.0);
        if (impactFrame < 0 && sim.impacted()) {
            impactFrame = frame;
            detachedAtImpact = sim.stats().detachedBrickCount;
        }
        if (frame == 90) detachedAt3s = sim.stats().detachedBrickCount;
        if (frame == 150) detachedAt5s = sim.stats().detachedBrickCount;
        if (frame == 240) detachedAt8s = sim.stats().detachedBrickCount;
        maxDust = std::max(maxDust, sim.stats().dustParticles);
        maxChips = std::max(maxChips, sim.stats().chipParticles);
        for (const SdfMasonryWallSimulation::Brick& brick : sim.bricks()) {
            if (!brick.dynamic) continue;
            const SdfRigidBody* body = sim.world().findBody(brick.bodyId);
            if (!body) continue;
            if (glm::length(body->angularVelocity) > 0.3f) anyAngularMotion = true;
            if (glm::dot(body->orientation, initialOrientations[brick.id]) < 0.97f)
                anyOrientationChange = true;
        }
    }
    check(impactFrame >= 54 && impactFrame <= 75,
          "wall impact occurs around 2 s on the 12 s timeline");
    check(detachedAtImpact > 5u && detachedAtImpact < sim.bricks().size() / 2u,
          "impact locally detaches a subset of bricks, not the entire wall");
    check(detachedAt3s >= detachedAtImpact &&
              detachedAt5s > detachedAtImpact,
          "bricks progressively detach after the initial impact");
    check(detachedAt8s >= detachedAt5s &&
              sim.stats().detachedBrickCount > detachedAt5s,
          "structural collapse propagates through later frames");
    check(sim.stats().detachedBrickCount < sim.bricks().size(),
          "a supported portion of the wall remains standing");
    check(sim.stats().brokenBondCount > 0u,
          "mortar/support bonds fail during collapse");
    check(maxDust > 10u && maxChips > 3u,
          "impact spawns illuminated dust and chip debris");
    check(anyAngularMotion && anyOrientationChange,
          "detached bricks rotate and tumble as individual rigid bodies");

    bool finiteState = true;
    bool stayedAboveGround = true;
    bool allBrickBodiesBox = true;
    int sleeping = 0;
    int movedBricks = 0;
    double speedSum = 0.0;
    int dynamicCount = 0;
    for (const SdfMasonryWallSimulation::Brick& brick : sim.bricks()) {
        const SdfRigidBody* body = sim.world().findBody(brick.bodyId);
        if (!body) { finiteState = false; continue; }
        if (!finiteVec(body->position) || !finiteQuat(body->orientation) ||
            !finiteVec(body->linearVelocity) || !finiteVec(body->angularVelocity))
            finiteState = false;
        if (body->position.y < -0.05f) stayedAboveGround = false;
        const SdfLocalGeometry& geom =
            sim.world().geometryLibrary().get(body->geometryId);
        if (geom.type != SdfLocalShapeType::Box) allBrickBodiesBox = false;
        if (brick.dynamic) {
            ++dynamicCount;
            speedSum += glm::length(body->linearVelocity);
            if (body->sleeping) ++sleeping;
            if (glm::length(body->position - (sim.wallPosition() + brick.localCenter)) > 0.05f)
                ++movedBricks;
        }
    }
    check(finiteState, "all brick physics state remains finite");
    check(stayedAboveGround, "no brick tunnels through the ground plane");
    check(allBrickBodiesBox, "bricks retain their rectangular box SDF identity");
    check(movedBricks > 10, "detached bricks move independently from their home positions");
    check(dynamicCount == static_cast<int>(sim.stats().detachedBrickCount),
          "stats match dynamic brick count");
    check(sim.stats().contactPoints > 1000u && sim.stats().sdfEvaluations > 1000u,
          "brick contacts and SDF collision queries are executed");
    check(sim.stats().continuousHits > 0u,
          "sphere CCD interacts with the ground/contact world");
    check(sleeping > 0 || (dynamicCount > 0 &&
                           speedSum / std::max(1, dynamicCount) < 2.0),
          "bricks settle under gravity and friction by the end of the film");
    check(sim.stats().mortarIntegrityAverage < 1.0f,
          "mortar integrity decreases during failure");
    check(!sim.debrisParticles().empty(),
          "debris particle list records dust/chip elements");

    // Determinism: repeated forward run and backward checkpoint seek.
    SdfMasonryWallSimulation a;
    a.reset(settings);
    a.advanceToTime(3.0);
    const uint64_t hashA = a.stateHash();
    SdfMasonryWallSimulation b;
    b.reset(settings);
    b.advanceToTime(1.0);
    b.advanceToTime(3.0);
    check(b.stateHash() == hashA,
          "masonry simulation is deterministic across independent runs");
    b.advanceToTime(0.5);
    b.advanceToTime(3.0);
    check(b.stateHash() == hashA,
          "backward seek restores checkpoint and reproduces identical state hash");
    check(a.stats().detachedBrickCount > 0u &&
              a.stats().detachedBrickCount < a.bricks().size(),
          "3 s seek state is mid-collapse");

    const auto elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - tStart).count();
    std::printf("masonry_wall_destruction_test: %d checks, %d failures "
                "(%.2f s, bricks=%u, detached=%u, sleeping=%u, impactFrame=%d)\n",
                gChecks, gFailures, elapsed,
                sim.stats().brickCount, sim.stats().detachedBrickCount,
                sim.stats().sleepingBrickCount, impactFrame);
    return gFailures == 0 ? 0 : 1;
}
