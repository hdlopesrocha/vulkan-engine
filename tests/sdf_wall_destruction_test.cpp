#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfBrickWallSdf.hpp"
#include "src/geometry/physics/SdfCollisionDetector.hpp"
#include "src/geometry/physics/SdfContactSolver.hpp"
#include "src/geometry/physics/SdfGeometryLibrary.hpp"
#include "src/geometry/physics/SdfRigidBodyWorld.hpp"
#include "src/geometry/physics/SdfWallDestructionSimulation.hpp"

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
    // ── 1. Procedural brick wall SDF (analytic, material-aware) ─────────────
    SdfWallDestructionSettings settings;
    settings.enabled = true;
    settings.clamp();
    check(settings.validate(), "default wall destruction settings validate");
    check(std::fabs(settings.substepSeconds() - 1.0 / 120.0) < 1e-12,
          "120 Hz fixed substep at 30 FPS / 4 steps per frame");
    check(settings.fixedStepsForDuration(4.0) == 480,
          "4 s timeline is 480 fixed 120 Hz steps");
    check(settings.fixedStepsForDuration(1.0 / 30.0) == 4,
          "each 30 FPS output frame advances four fixed steps");

    const SdfBrickWallSdf wallSdf(settings.wall);
    const glm::vec3 wallHalf = wallSdf.halfExtents();
    check(wallHalf.x > 1.5f && wallHalf.y > 1.0f && wallHalf.z > 0.2f,
          "wall half extents match settings");
    check(wallSdf.distance(glm::vec3(0.0f, 0.0f, 0.8f)) > 0.4f,
          "outside wall SDF positive");
    // Sample many points: solid points are inside/at the wall box, void
    // mortar grooves are shallower than brick faces.
    int brickSamples = 0, mortarSamples = 0, outsideSamples = 0;
    for (int iy = 0; iy < 24; ++iy) {
        for (int ix = 0; ix < 32; ++ix) {
            const glm::vec3 p(
                (static_cast<float>(ix) + 0.5f) / 32.0f * settings.wall.width - wallHalf.x,
                (static_cast<float>(iy) + 0.5f) / 24.0f * settings.wall.height - wallHalf.y,
                0.0f);
            const SdfBrickWallSdf::Sample s = wallSdf.sample(p);
            check(std::isfinite(s.distance), "wall sample distance finite");
            if (s.distance <= 0.0f) {
                if (s.material == SdfBrickWallSdf::Material::Brick) ++brickSamples;
                else if (s.material == SdfBrickWallSdf::Material::Mortar) ++mortarSamples;
            }
        }
    }
    check(brickSamples > 100, "wall contains many brick samples");
    check(mortarSamples > 50, "wall contains mortar samples");
    check(wallSdf.sample(glm::vec3(0.0f, 0.0f, wallHalf.z + 0.2f)).distance > 0.1f,
          "front void outside wall SDF positive");
    outsideSamples = 0;
    for (int i = 0; i < 64; ++i) {
        const float a = static_cast<float>(i) * 0.31f;
        const glm::vec3 p(std::cos(a) * (wallHalf.x + 0.5f),
                          std::sin(a) * (wallHalf.y + 0.5f),
                          wallHalf.z + 0.7f);
        if (wallSdf.distance(p) > 0.0f) ++outsideSamples;
    }
    check(outsideSamples == 64, "all perimeter exterior samples positive");

    // ── 2. Geometry library / mass / inertia from SDF ───────────────────────
    SdfGeometryLibrary library;
    const uint32_t sphereId = library.addSphere(0.16f);
    const SdfGeometryLibrary::MassProperties sphereMp =
        library.computeMassProperties(sphereId, settings.sphere.density, 16);
    const float expectedMass = settings.sphere.density * (4.0f / 3.0f) *
        glm::pi<float>() * 0.16f * 0.16f * 0.16f;
    check(std::fabs(sphereMp.mass - expectedMass) / expectedMass < 1e-4f,
          "sphere mass derived from SDF radius and density");
    check(std::fabs(sphereMp.inertia[0][0] - 0.4f * sphereMp.mass * 0.16f * 0.16f) < 1e-4f,
          "sphere inertia derived analytically from SDF solid");
    const uint32_t boxId = library.addBox(glm::vec3(2.0f, 0.2f, 2.0f));
    const SdfGeometryLibrary::MassProperties boxMp =
        library.computeMassProperties(boxId, 1200.0f, 16);
    check(std::fabs(boxMp.volume - 8.0f * 2.0f * 0.2f * 2.0f) < 1e-4f,
          "box volume exact");
    const uint32_t wallId = library.addBrickWall(settings.wall);
    const SdfGeometryLibrary::MassProperties wallMp =
        library.computeMassProperties(wallId, settings.wall.brickDensity, 14);
    check(wallMp.volume > 0.2f && wallMp.mass > 500.0f &&
          wallMp.inertia[0][0] > 0.0f && wallMp.inertia[1][1] > 0.0f,
          "wall SDF numerical volume/mass/inertia positive");
    check(library.evaluateLocal(sphereId, glm::vec3(0.0f)) < 0.0f &&
          library.evaluateLocal(sphereId, glm::vec3(0.3f, 0.0f, 0.0f)) > 0.0f,
          "sphere local SDF inside/outside signs");

    // ── 3. Rigid-body world: contact, impulse, sleeping, raycast ────────────
    {
        SdfRigidBodyWorld world;
        const uint32_t floorGeom = world.geometryLibrary().addBox(glm::vec3(8.0f, 0.25f, 8.0f));
        const uint32_t floorBody = world.addStaticBody(
            floorGeom, glm::vec3(0.0f, -0.25f, 0.0f));
        const uint32_t ballGeom = world.geometryLibrary().addSphere(0.2f);
        const uint32_t ballBody = world.addDynamicBody(
            ballGeom, 1000.0f, glm::vec3(0.0f, 1.4f, 0.0f),
            glm::quat(1, 0, 0, 0), glm::vec3(0.0f, 0.0f, 0.0f),
            glm::vec3(0.0f), 0.5f, 0.1f);
        SdfWallDestructionSettings::Physics phys = settings.physics;
        int contactsSeen = 0;
        for (int i = 0; i < 360; ++i) {
            world.step(1.0f / 120.0f, phys);
            contactsSeen += static_cast<int>(world.lastStepStats().contactPoints);
        }
        const SdfRigidBody* ball = world.findBody(ballBody);
        check(ball != nullptr, "dynamic ball exists");
        if (ball) {
            check(std::fabs(ball->position.y - 0.2f) < 0.06f,
                  "sphere rests on SDF floor at radius height");
            check(finiteVec(ball->linearVelocity) && finiteVec(ball->angularVelocity),
                  "ball velocities finite after resting contacts");
            check(glm::length(ball->linearVelocity) < 0.15f,
                  "resting sphere slows under friction");
        }
        check(contactsSeen > 10, "sphere-floor SDF contacts generated");
        check(world.lastStepStats().sleepingBodies >= 1,
              "rigid body world sleeps settled sphere");
        // Static body stays static and does not move.
        const SdfRigidBody* floor = world.findBody(floorBody);
        check(floor && floor->isStatic && floor->inverseMass == 0.0f,
              "static floor stays static with zero inverse mass");
        // Ray cast against the sphere and floor.
        const uint32_t raySphereId = world.geometryLibrary().addSphere(0.5f);
        const uint32_t rayBodyId = world.addDynamicBody(
            raySphereId, 1000.0f, glm::vec3(3.0f, 1.0f, 0.0f),
            glm::quat(1, 0, 0, 0));
        const SdfRigidBody* rayBody = world.findBody(rayBodyId);
        SdfCollisionDetector::RayHit hit;
        const bool hitOk = rayBody && SdfCollisionDetector::rayCastBody(
            *rayBody, world.geometryLibrary(), glm::vec3(0.0f, 1.0f, 0.0f),
            glm::vec3(1.0f, 0.0f, 0.0f), 10.0f, hit, 128);
        check(hitOk && std::fabs(hit.t - 2.5f) < 0.02f,
              "SDF sphere raycast returns near-side surface distance");
        glm::vec3 normal(0.0f);
        const glm::vec3 cp = rayBody ? SdfCollisionDetector::closestPointOnBody(
            *rayBody, world.geometryLibrary(), glm::vec3(3.0f, 2.0f, 0.0f), &normal)
            : glm::vec3(0.0f);
        check(std::fabs(cp.y - 1.5f) < 0.05f && normal.y > 0.9f,
              "SDF closest point and outward normal");
    }

    // ── 4. Wall destruction simulation contract ─────────────────────────────
    SdfWallDestructionSimulation sim;
    sim.reset(settings);
    check(sim.checkpointCount() >= 1 && sim.hasCheckpointAtStep(0),
          "initial checkpoint stored at step 0");
    check(sim.sphereBodyId() != 0 && sim.wallBodyId() != 0 && sim.groundBodyId() != 0,
          "static wall, floor and projectile created");
    check(sim.world().findBody(sim.wallBodyId())->isStatic &&
          sim.world().findBody(sim.groundBodyId())->isStatic,
          "wall and floor are static bodies");
    check(!sim.fractured() && sim.fragmentBodyIds().empty(),
          "simulation starts intact with no fragments");
    const uint32_t initialGeometryCount =
        static_cast<uint32_t>(sim.world().geometryLibrary().size());

    // No timestamp trigger: an identical-off-world sphere at rest inside no
    // wall never fractures even after the default trigger time passes.
    {
        SdfWallDestructionSettings idle = settings;
        idle.sphere.initialVelocity = glm::vec3(0.0f);
        idle.sphere.startPosition = glm::vec3(0.0f, 20.0f, -8.0f);
        SdfWallDestructionSimulation idleSim;
        idleSim.reset(idle);
        idleSim.advanceToTime(1.5);
        check(!idleSim.fractured(),
              "no fracture without geometric sphere containment (no timestamp trigger)");
    }

    // Geometric containment trigger: step until fracture and verify the
    // sphere was completely inside the wall solid at that moment, not before.
    bool fractured = false;
    bool preconditionFailed = false;
    int steps = 0;
    float lastContainment = 0.0f;
    while (!sim.fractured() && steps < 480) {
        const uint32_t beforeFracture = sim.fractureStep();
        (void)beforeFracture;
        sim.stepFixed();
        ++steps;
        if (!sim.fractured()) {
            const float maxSdf = sim.sphereMaxContainmentSdf();
            if (maxSdf <= 0.0f) {
                // The strict containment sample may occur only on the step
                // that fractures (trigger checked inside the step); the
                // non-fractured state after the step must never report full
                // containment.
                preconditionFailed = true;
            }
        } else {
            fractured = true;
            lastContainment = sim.sphereMaxContainmentSdf();
        }
    }
    check(fractured, "sphere containment triggers wall fracture");
    check(!preconditionFailed,
          "fracture trigger requires full geometric containment");
    check(sim.fractured() && sim.fractureStep() > 0 &&
          sim.fractureStep() == sim.currentStep(),
          "fracture recorded at trigger step");
    check(lastContainment <= 0.0f,
          "containment sample at trigger is fully negative inside wall SDF");
    check(sim.stats().fragmentCount >= 8 &&
          sim.fragmentBodyIds().size() == sim.stats().fragmentCount,
          "Voronoi fracture creates independent fragments");
    check(sim.stats().voronoiSeeds >= 16 &&
          sim.stats().voronoiPlanesRetained > 50,
          "Voronoi cells built from retained half-space bisectors");
    check(sim.stats().affectedWallVolume > 0.1f &&
          sim.stats().fragmentVolumeSum > 0.90f * sim.stats().affectedWallVolume &&
          sim.stats().fragmentVolumeSum <= 1.10f * sim.stats().affectedWallVolume,
          "fragment volumes conserve the affected wall volume");
    check(sim.world().geometryLibrary().size() > initialGeometryCount,
          "fragment and cut-wall SDF geometries appended separately");

    // Static wall remains the same body id but now uses a cut SDF; all
    // fragments reference distinct local SDF geometries around their COM.
    const SdfRigidBody* cutWall = sim.world().findBody(sim.wallBodyId());
    check(cutWall && cutWall->isStatic, "cut wall stays static");
    if (cutWall) {
        const SdfLocalGeometry& wg = sim.world().geometryLibrary().get(cutWall->geometryId);
        check(wg.cutEnabled, "static wall geometry carries fracture cut");
        const glm::vec3 cutCenter = (wg.cutMin + wg.cutMax) * 0.5f;
        check(wg.evaluateLocal(cutCenter) > 0.0f,
              "cut wall SDF void at removed box centre");
        check(wg.evaluateLocal(glm::vec3(wg.cutMax.x + 0.5f, 0.0f, 0.0f)) < 0.0f ||
              wg.evaluateLocal(glm::vec3(0.0f, wg.cutMax.y + 0.2f, 0.0f)) < 0.0f,
              "cut wall SDF solid outside removed region");
    }
    check(sim.stats().triggeredByContainment, "fracture flagged as containment-triggered");

    for (uint32_t id : sim.fragmentBodyIds()) {
        const SdfRigidBody* b = sim.world().findBody(id);
        check(b != nullptr, "fragment body exists");
        if (!b) continue;
        const SdfLocalGeometry& fg = sim.world().geometryLibrary().get(b->geometryId);
        check(fg.type == SdfLocalShapeType::BrickWallFragment,
              "fragment uses local SDF brick wall fragment geometry");
        check(fg.planes.size() >= 6, "fragment carries Voronoi/box half-spaces");
        check(b->mass > 1.0f && b->inverseMass > 0.0f &&
              b->inertiaLocal[0][0] > 0.0f && b->inertiaLocal[1][1] > 0.0f &&
              b->inertiaLocal[2][2] > 0.0f,
              "fragment mass and inertia derived from SDF solid");
        check(std::fabs(fg.homeCenter.x) < 3.0f &&
              std::fabs(fg.homeCenter.y) < 3.0f,
              "fragment home centre stored in wall-local coordinates");
    }
    const uint32_t spawnedDust = sim.stats().dustParticles;
    const uint32_t spawnedChips = sim.stats().chipParticles;
    check(spawnedDust > 0 && spawnedChips > 0,
          "fracture spawns deterministic dust and chip debris");

    // Continue to the end of the 4 s timeline (120 frames at 30 FPS), ensuring
    // fragments collide with the ground/wall/each other and come to rest.
    sim.advanceToTime(119.0 / 30.0);
    check(sim.currentStep() == 476, "119th 30 FPS frame maps to fixed step 476");
    check(sim.stats().broadPhasePairs > 0 && sim.stats().sdfEvaluations > 0 &&
          sim.stats().contactPoints > 0 && sim.stats().solverIterations > 0,
          "dynamic spatial structure and SDF solver recorded work");
    int grounded = 0, sleeping = 0;
    float maxSpeed = 0.0f;
    float minY = std::numeric_limits<float>::max();
    bool allFinite = true;
    for (uint32_t id : sim.fragmentBodyIds()) {
        const SdfRigidBody* b = sim.world().findBody(id);
        if (!b) continue;
        allFinite = allFinite && finiteVec(b->position) &&
                    finiteVec(b->linearVelocity) && finiteQuat(b->orientation);
        minY = std::min(minY, b->position.y);
        if (b->position.y < 0.65f) ++grounded;
        if (b->sleeping) ++sleeping;
        maxSpeed = std::max(maxSpeed, glm::length(b->linearVelocity));
    }
    check(allFinite, "all fragment state finite after timeline step");
    check(minY > -0.25f, "fragments do not tunnel through static SDF floor");
    check(grounded >= 10, "fragments fall and collide with floor");
    check(sleeping >= 5, "sleeping/waking puts settled fragments to sleep");
    check(maxSpeed < 6.0f, "fragments settle without energy blow-up");
    const SdfRigidBody* finalSphere = sim.world().findBody(sim.sphereBodyId());
    check(finalSphere && finiteVec(finalSphere->position) &&
          finiteVec(finalSphere->linearVelocity),
          "projectile remains finite and inside world bounds");
    check(finalSphere && finalSphere->position.y > -0.5f,
          "projectile does not tunnel through floor");

    // ── 5. Determinism, checkpoints and exact seeking ───────────────────────
    const uint64_t hash119 = sim.stateHash();
    const uint64_t hash60 = [&]() {
        sim.advanceToTime(60.0 / 30.0);
        return sim.stateHash();
    }();
    const uint32_t dust60 = sim.stats().dustParticles;
    check(dust60 <= spawnedDust, "dust particles expire deterministically over time");
    sim.advanceToTime(90.0 / 30.0);
    const uint64_t hash90 = sim.stateHash();
    sim.advanceToTime(60.0 / 30.0);
    check(sim.stateHash() == hash60,
          "backward seek restores checkpoint and re-simulates exact state at 2 s");
    check(sim.stats().dustParticles == dust60,
          "backward seek restores debris particle state");
    sim.advanceToTime(90.0 / 30.0);
    check(sim.stateHash() == hash90,
          "forward replay after checkpoint restore matches exact state at 3 s");
    sim.advanceToTime(119.0 / 30.0);
    check(sim.stateHash() == hash119,
          "final 4 s seek reproduces same state hash");

    // Fresh simulation equals the replayed simulation.
    SdfWallDestructionSimulation fresh;
    fresh.reset(settings);
    fresh.advanceToTime(90.0 / 30.0);
    check(fresh.stateHash() == hash90,
          "independent reset + advance produces deterministic state hash");
    check(fresh.stats().fragmentCount == sim.stats().fragmentCount &&
          fresh.stats().voronoiPlanesRetained == sim.stats().voronoiPlanesRetained,
          "Voronoi seed/material-aware fracture deterministic across runs");

    // Settings content hash changes with any simulation parameter and reset
    // on configure().
    SdfWallDestructionSettings changed = settings;
    changed.fracture.randomSeed += 1u;
    check(changed.contentHash() != settings.contentHash(),
          "fracture seed changes settings content hash");
    check(sim.configure(changed), "configure() rebuilds changed settings");
    check(!sim.fractured() && sim.currentStep() == 0,
          "configure resets simulation to intact state");
    check(!sim.configure(changed), "configure() preserves state when settings unchanged");

    // Debris particles age and expire deterministically.
    const SdfWallDestructionSettings::Visual vis = settings.visual;
    check(vis.dustEnabled && vis.debrisEnabled &&
          vis.dustIntensity > 0.0f && vis.secondaryDebris > 0.0f,
          "visual dust/debris settings enabled in preset");

    std::printf("sdf_wall_destruction_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
