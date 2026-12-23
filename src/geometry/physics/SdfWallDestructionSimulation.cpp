#include "src/geometry/physics/SdfWallDestructionSimulation.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>

#include "src/geometry/physics/SdfBrickWallSdf.hpp"
#include "src/geometry/physics/SdfCollisionDetector.hpp"

namespace {

constexpr uint32_t kGroupGround = 1u;
constexpr uint32_t kGroupWall = 2u;
constexpr uint32_t kGroupSphere = 4u;
constexpr uint32_t kGroupFragment = 8u;

struct Accum {
    double volume = 0.0;
    double mass = 0.0;
    double fx = 0.0, fy = 0.0, fz = 0.0;
    double xx = 0.0, yy = 0.0, zz = 0.0, xy = 0.0, xz = 0.0, yz = 0.0;
    glm::vec3 minV = glm::vec3(std::numeric_limits<float>::max());
    glm::vec3 maxV = glm::vec3(std::numeric_limits<float>::lowest());
    uint64_t count = 0u;
};

struct FragmentSpawn {
    uint32_t bodyId = 0u;
    glm::vec3 homeCenter = glm::vec3(0.0f);
    glm::vec3 localMin = glm::vec3(-1.0f);
    glm::vec3 localMax = glm::vec3(1.0f);
    float mass = 1.0f;
    glm::vec3 worldCenter = glm::vec3(0.0f);
};

uint64_t mixBits(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
    return h;
}

uint64_t mixFloat(uint64_t h, float f) {
    uint32_t bits = 0u;
    std::memcpy(&bits, &f, sizeof(bits));
    return mixBits(h, static_cast<uint64_t>(bits));
}

uint64_t mixVec3(uint64_t h, const glm::vec3& v) {
    h = mixFloat(h, v.x);
    h = mixFloat(h, v.y);
    h = mixFloat(h, v.z);
    return h;
}

uint64_t mixQuat(uint64_t h, const glm::quat& q) {
    h = mixFloat(h, q.x);
    h = mixFloat(h, q.y);
    h = mixFloat(h, q.z);
    h = mixFloat(h, q.w);
    return h;
}

glm::mat3 invertSymmetric(const glm::mat3& m, float fallbackInvMass) {
    const double a = m[0][0], b = m[1][0], c = m[2][0];
    const double d = m[1][1], e = m[2][1], f = m[2][2];
    const double det = a * (d * f - e * e) - b * (b * f - e * c) +
                       c * (b * e - d * c);
    if (std::fabs(det) > 1e-12) {
        const double invDet = 1.0 / det;
        const double ia = (d * f - e * e) * invDet;
        const double ib = (c * e - b * f) * invDet;
        const double ic = (b * e - c * d) * invDet;
        const double id = (a * f - c * c) * invDet;
        const double ie = (b * c - a * e) * invDet;
        const double iff = (a * d - b * b) * invDet;
        return glm::mat3(static_cast<float>(ia), static_cast<float>(ib),
                         static_cast<float>(ic), static_cast<float>(ib),
                         static_cast<float>(id), static_cast<float>(ie),
                         static_cast<float>(ic), static_cast<float>(ie),
                         static_cast<float>(iff));
    }
    return glm::mat3(std::max(fallbackInvMass, 1e-5f));
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    return (len > 1e-8f) ? v / len : fallback;
}

}  // namespace

SdfWallDestructionSimulation::SdfWallDestructionSimulation() = default;

uint64_t SdfWallDestructionSimulation::nextRandom() {
    if (rngState_ == 0u) rngState_ = 0x9e3779b97f4a7c15ull;
    uint64_t x = rngState_;
    x ^= x >> 12u;
    x ^= x << 25u;
    x ^= x >> 27u;
    rngState_ = x;
    return x * 2685821657736338717ull;
}

float SdfWallDestructionSimulation::randomUnit() {
    return static_cast<float>((nextRandom() >> 11u) &
                              0x1FFFFFFFFFFFFFull) /
           static_cast<float>(1ull << 53u);
}

glm::vec3 SdfWallDestructionSimulation::randomInBox(const glm::vec3& mn,
                                                    const glm::vec3& mx) {
    return glm::vec3(mn.x + (mx.x - mn.x) * randomUnit(),
                     mn.y + (mx.y - mn.y) * randomUnit(),
                     mn.z + (mx.z - mn.z) * randomUnit());
}

void SdfWallDestructionSimulation::reset(const SdfWallDestructionSettings& settings) {
    settings_ = settings;
    settings_.clamp();
    configured_ = true;
    configuredHash_ = settings_.contentHash();
    world_.clear();
    debris_.clear();
    fragmentBodyIds_.clear();
    nextParticleId_ = 1u;
    currentStep_ = 0;
    fractured_ = false;
    fractureStep_ = -1;
    sphereContained_ = false;
    lastContainmentSdf_ = 1.0f;
    triggeredByContainment_ = false;
    fractureBoxMin_ = glm::vec3(0.0f);
    fractureBoxMax_ = glm::vec3(0.0f);
    affectedVolume_ = 0.0f;
    fragmentVolumeSum_ = 0.0f;
    retainedPlanes_ = 0u;
    checkpoints_.clear();
    stats_ = Stats{};
    rngState_ = (static_cast<uint64_t>(settings_.fracture.randomSeed) << 32u) ^
                static_cast<uint64_t>(settings_.wall.seed) ^ 0x9e3779b97f4a7c15ull;
    if (rngState_ == 0u) rngState_ = 1u;

    const SdfWallDestructionSettings::Wall& wall = settings_.wall;
    // 1. Static brick wall (intact).
    const uint32_t wallGeom = world_.geometryLibrary().addBrickWall(wall);
    wallBodyId_ = world_.addStaticBody(
        wallGeom, glm::vec3(0.0f, wall.height * 0.5f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.32f, 0.02f,
        kGroupWall, kGroupFragment, true);

    // 2. Static ground slab, top surface at y=0.
    const glm::vec3 groundHalf(14.0f, 0.25f, 14.0f);
    const uint32_t groundGeom = world_.geometryLibrary().addBox(groundHalf);
    groundBodyId_ = world_.addStaticBody(
        groundGeom, glm::vec3(0.0f, -groundHalf.y, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.78f, 0.10f,
        kGroupGround, 0xFFFFFFFFu, false);

    // 3. Dynamic projectile sphere. Its collision mask ignores the intact
    // wall so it penetrates until complete geometric containment triggers the
    // fracture; after fracture the wall occupies its cut complement and the
    // mask includes it again.
    const uint32_t sphereGeom = world_.geometryLibrary().addSphere(settings_.sphere.radius);
    sphereBodyId_ = world_.addDynamicBody(
        sphereGeom, settings_.sphere.density, settings_.sphere.startPosition,
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        settings_.sphere.initialVelocity, settings_.sphere.initialAngularVelocity,
        0.45f, settings_.physics.restitution, kGroupSphere, kGroupGround);
    world_.updateBroadPhase();
    saveCheckpoint(0);
}

bool SdfWallDestructionSimulation::configure(const SdfWallDestructionSettings& settings) {
    const uint64_t h = settings.contentHash();
    if (!configured_ || h != configuredHash_) {
        reset(settings);
        return true;
    }
    return false;
}

double SdfWallDestructionSimulation::currentTime() const {
    return static_cast<double>(currentStep_) * settings_.substepSeconds();
}

int SdfWallDestructionSimulation::targetStepForTime(double localSeconds) const {
    const double sub = std::max(1e-6, settings_.substepSeconds());
    return std::max(0, static_cast<int>(std::llround(
        std::max(0.0, localSeconds) / sub)));
}

void SdfWallDestructionSimulation::setCheckpointEvery(int fixedSteps) {
    checkpointEvery_ = std::max(1, fixedSteps);
}

void SdfWallDestructionSimulation::saveCheckpoint(int step) {
    if (checkpoints_.count(step) != 0u) return;
    Checkpoint cp;
    cp.step = step;
    cp.geometries = world_.geometryLibrary().geometries();
    cp.bodies = world_.bodies();
    cp.manifolds = world_.manifolds();
    cp.nextBodyId = world_.nextBodyId();
    cp.rngState = rngState_;
    cp.fractured = fractured_;
    cp.fractureStep = fractureStep_;
    cp.nextParticleId = nextParticleId_;
    cp.debris = debris_;
    cp.fragmentBodyIds = fragmentBodyIds_;
    cp.fractureBoxMin = fractureBoxMin_;
    cp.fractureBoxMax = fractureBoxMax_;
    cp.affectedVolume = affectedVolume_;
    cp.fragmentVolumeSum = fragmentVolumeSum_;
    cp.retainedPlanes = retainedPlanes_;
    cp.totalFixedSteps = stats_.totalFixedSteps;
    checkpoints_[step] = std::move(cp);
}

void SdfWallDestructionSimulation::restoreCheckpoint(const Checkpoint& cp) {
    world_.restoreRaw(cp.geometries, cp.bodies, cp.manifolds, cp.nextBodyId);
    rngState_ = cp.rngState;
    fractured_ = cp.fractured;
    fractureStep_ = cp.fractureStep;
    nextParticleId_ = cp.nextParticleId;
    debris_ = cp.debris;
    fragmentBodyIds_ = cp.fragmentBodyIds;
    fractureBoxMin_ = cp.fractureBoxMin;
    fractureBoxMax_ = cp.fractureBoxMax;
    affectedVolume_ = cp.affectedVolume;
    fragmentVolumeSum_ = cp.fragmentVolumeSum;
    retainedPlanes_ = cp.retainedPlanes;
    currentStep_ = cp.step;
    stats_.fractured = fractured_;
    stats_.triggerStep = fractureStep_ >= 0 ? static_cast<uint64_t>(fractureStep_) : 0u;
    stats_.affectedWallVolume = affectedVolume_;
    stats_.fragmentVolumeSum = fragmentVolumeSum_;
    stats_.voronoiPlanesRetained = retainedPlanes_;
    stats_.fragmentCount = static_cast<uint32_t>(fragmentBodyIds_.size());
    stats_.dustParticles = 0u;
    stats_.chipParticles = 0u;
    for (const SdfDebrisParticle& p : debris_) {
        if (!p.active) continue;
        if (p.kind == 0u) ++stats_.dustParticles; else ++stats_.chipParticles;
    }
}

const SdfWallDestructionSimulation::Checkpoint*
SdfWallDestructionSimulation::nearestCheckpoint(int targetStep) const {
    const Checkpoint* best = nullptr;
    for (const auto& [step, cp] : checkpoints_) {
        if (step <= targetStep && (!best || cp.step > best->step))
            best = &cp;
    }
    return best;
}

void SdfWallDestructionSimulation::advanceToTime(double localSeconds) {
    if (!configured_) reset(settings_);
    const int target = targetStepForTime(localSeconds);
    if (target < currentStep_) {
        const Checkpoint* cp = nearestCheckpoint(target);
        if (cp) {
            Checkpoint copy = *cp;
            restoreCheckpoint(copy);
        } else if (!checkpoints_.empty()) {
            Checkpoint copy = checkpoints_.begin()->second;
            restoreCheckpoint(copy);
        } else {
            SdfWallDestructionSettings keep = settings_;
            reset(keep);
        }
    }
    while (currentStep_ < target) stepFixed();
}

void SdfWallDestructionSimulation::stepFixed() {
    const double sub = settings_.substepSeconds();
    const auto t0 = std::chrono::steady_clock::now();
    const int subSteps = std::max(1, settings_.physics.substeps);
    // Each call advances one effective substep. The caller's fixed step is
    // already divided by substeps through substepSeconds().
    (void)subSteps;
    stepSubstep(static_cast<float>(sub));
    ++currentStep_;
    ++stats_.totalFixedSteps;
    const double ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    stats_.lastStepMs = ms;
    stats_.physicsTimeMs += ms;
    if (checkpointEvery_ > 0 && currentStep_ % checkpointEvery_ == 0)
        saveCheckpoint(currentStep_);
}

bool SdfWallDestructionSimulation::sphereInsideWall(float tolerance, float* maxSdf) const {
    const SdfRigidBody* sphere = world_.findBody(sphereBodyId_);
    const SdfRigidBody* wall = world_.findBody(wallBodyId_);
    if (!sphere || !wall) {
        if (maxSdf) *maxSdf = 1.0f;
        return false;
    }
    return SdfCollisionDetector::sphereFullyInside(
        *sphere, *wall, world_.geometryLibrary(), tolerance, maxSdf);
}

void SdfWallDestructionSimulation::stepSubstep(float dt) {
    if (!fractured_) {
        world_.step(dt, settings_.physics);
        // Update stats from the world step.
        const SdfRigidBodyWorld::StepStats& ws = world_.lastStepStats();
        stats_.broadPhasePairs = ws.broadPhasePairs;
        stats_.sdfEvaluations += ws.sdfEvaluations;
        stats_.contactPoints += ws.contactPoints;
        stats_.solverIterations += ws.solverIterations;
        stats_.continuousHits += ws.continuousHits;
        stats_.sleepingBodies = ws.sleepingBodies;

        const float tol = std::max(0.0005f, settings_.physics.contactTolerance * 0.5f);
        float maxSdf = 1.0f;
        sphereContained_ = sphereInsideWall(tol, &maxSdf);
        lastContainmentSdf_ = maxSdf;
        if (sphereContained_) triggerFracture();
        return;
    }

    world_.step(dt, settings_.physics);
    const SdfRigidBodyWorld::StepStats& ws = world_.lastStepStats();
    stats_.broadPhasePairs = ws.broadPhasePairs;
    stats_.sdfEvaluations += ws.sdfEvaluations;
    stats_.contactPoints += ws.contactPoints;
    stats_.solverIterations += ws.solverIterations;
    stats_.continuousHits += ws.continuousHits;
    stats_.sleepingBodies = ws.sleepingBodies;
    updateDebris(dt);
    stats_.dustParticles = 0u;
    stats_.chipParticles = 0u;
    for (const SdfDebrisParticle& p : debris_) {
        if (!p.active) continue;
        if (p.kind == 0u) ++stats_.dustParticles; else ++stats_.chipParticles;
    }
}

void SdfWallDestructionSimulation::triggerFracture() {
    const auto t0 = std::chrono::steady_clock::now();
    SdfRigidBody* wallBody = world_.findBody(wallBodyId_);
    SdfRigidBody* sphereBody = world_.findBody(sphereBodyId_);
    if (!wallBody || !sphereBody) return;
    SdfGeometryLibrary& lib = world_.geometryLibrary();
    const SdfLocalGeometry& sphereGeom = lib.get(sphereBody->geometryId);
    const glm::vec3 impactWorld = sphereBody->centerOfMassWorld();
    const glm::vec3 wallPosition = wallBody->position;
    const glm::quat wallQ = glm::normalize(wallBody->orientation);
    const glm::quat wallQi = glm::conjugate(wallQ);
    const glm::vec3 impactLocal = wallQi * (impactWorld - wallPosition);

    const SdfWallDestructionSettings::Wall& wall = settings_.wall;
    const float halfWallX = wall.width * 0.5f;
    const float halfWallY = wall.height * 0.5f;
    const float halfWallZ = wall.thickness * 0.5f;
    const float halfFracX = std::min(settings_.fracture.affectedWidth * 0.5f,
                                     halfWallX);
    const float halfFracY = std::min(settings_.fracture.affectedHeight * 0.5f,
                                     halfWallY);
    const float cx = std::clamp(impactLocal.x, -halfWallX + halfFracX,
                                halfWallX - halfFracX);
    const float cy = std::clamp(impactLocal.y, -halfWallY + halfFracY,
                                halfWallY - halfFracY);
    const glm::vec3 boxMin(cx - halfFracX, cy - halfFracY, -halfWallZ - 0.01f);
    const glm::vec3 boxMax(cx + halfFracX, cy + halfFracY, halfWallZ + 0.01f);
    fractureBoxMin_ = boxMin;
    fractureBoxMax_ = boxMax;

    const SdfBrickWallSdf wallSdf(wall);
    const int seedCount = std::clamp(settings_.fracture.seedCount, 4, 128);
    std::vector<glm::vec3> seeds;
    seeds.reserve(static_cast<size_t>(seedCount));
    const float cellW = wall.brickWidth + wall.mortar;
    const float cellH = wall.brickHeight + wall.mortar;
    for (int i = 0; i < seedCount; ++i) {
        glm::vec3 seed(0.0f);
        bool have = false;
        for (int attempt = 0; attempt < 24 && !have; ++attempt) {
            if (randomUnit() < settings_.fracture.materialAwareStrength) {
                const float yRelMin = boxMin.y + halfWallY;
                const float yRelMax = boxMax.y + halfWallY;
                int rowMin = static_cast<int>(std::floor(yRelMin / cellH));
                int rowMax = static_cast<int>(std::floor(yRelMax / cellH));
                const int row = rowMin + static_cast<int>(
                    randomUnit() * static_cast<float>(std::max(1, rowMax - rowMin + 1)));
                const bool odd = (row & 1) != 0;
                const float rowShift = odd ? cellW * 0.5f : 0.0f;
                int colMin = static_cast<int>(std::floor(
                    (boxMin.x + halfWallX - rowShift) / cellW));
                int colMax = static_cast<int>(std::floor(
                    (boxMax.x + halfWallX - rowShift) / cellW));
                if (colMax < colMin) std::swap(colMin, colMax);
                const int col = colMin + static_cast<int>(
                    randomUnit() * static_cast<float>(std::max(1, colMax - colMin + 1)));
                const glm::vec3 brickCenter(
                    (static_cast<float>(col) + 0.5f) * cellW + rowShift - halfWallX,
                    (static_cast<float>(row) + 0.5f) * cellH - halfWallY,
                    0.0f);
                const float jitter = (1.0f - settings_.fracture.materialAwareStrength) *
                                     0.35f * std::max(0.08f, settings_.fracture.irregularity);
                seed = brickCenter + glm::vec3(
                    (randomUnit() - 0.5f) * cellW * jitter,
                    (randomUnit() - 0.5f) * cellH * jitter,
                    (randomUnit() - 0.5f) * wall.thickness * 0.32f);
                seed.x = std::clamp(seed.x, boxMin.x + 0.01f, boxMax.x - 0.01f);
                seed.y = std::clamp(seed.y, boxMin.y + 0.01f, boxMax.y - 0.01f);
            } else {
                seed = randomInBox(boxMin, boxMax);
                seed.z = std::clamp(seed.z, -halfWallZ * 0.62f, halfWallZ * 0.62f);
            }
            if (wallSdf.sample(seed).distance > -0.001f) {
                seed.z = std::clamp(seed.z, -halfWallZ * 0.5f, halfWallZ * 0.5f);
                if (wallSdf.sample(seed).distance > -0.001f) continue;
            }
            bool tooClose = false;
            for (const glm::vec3& existing : seeds) {
                const glm::vec3 d = existing - seed;
                if (glm::dot(d, d) < 0.02f * 0.02f) { tooClose = true; break; }
            }
            if (!tooClose) have = true;
        }
        if (!have) {
            const glm::vec3 fallback((boxMin.x + boxMax.x) * 0.5f,
                                     (boxMin.y + boxMax.y) * 0.5f, 0.0f);
            seed = fallback + glm::vec3(
                (randomUnit() - 0.5f) * (boxMax.x - boxMin.x) * 0.5f,
                (randomUnit() - 0.5f) * (boxMax.y - boxMin.y) * 0.5f,
                0.0f);
            seed.x = std::clamp(seed.x, boxMin.x + 0.02f, boxMax.x - 0.02f);
            seed.y = std::clamp(seed.y, boxMin.y + 0.02f, boxMax.y - 0.02f);
        }
        seeds.push_back(seed);
    }

    // Voronoi cell half-spaces in wall-local coordinates (centred wall box).
    std::vector<std::vector<glm::vec4>> cellPlanes(seeds.size());
    uint32_t totalPlanes = 0u;
    const glm::vec3 boxCorners[8] = {
        {boxMin.x, boxMin.y, boxMin.z}, {boxMax.x, boxMin.y, boxMin.z},
        {boxMin.x, boxMax.y, boxMin.z}, {boxMax.x, boxMax.y, boxMin.z},
        {boxMin.x, boxMin.y, boxMax.z}, {boxMax.x, boxMin.y, boxMax.z},
        {boxMin.x, boxMax.y, boxMax.z}, {boxMax.x, boxMax.y, boxMax.z}};
    for (size_t i = 0; i < seeds.size(); ++i) {
        std::vector<glm::vec4>& planes = cellPlanes[i];
        // Fracture-box bounds.
        planes.push_back(glm::vec4(1.0f, 0.0f, 0.0f, boxMax.x));
        planes.push_back(glm::vec4(-1.0f, 0.0f, 0.0f, -boxMin.x));
        planes.push_back(glm::vec4(0.0f, 1.0f, 0.0f, boxMax.y));
        planes.push_back(glm::vec4(0.0f, -1.0f, 0.0f, -boxMin.y));
        planes.push_back(glm::vec4(0.0f, 0.0f, 1.0f, boxMax.z));
        planes.push_back(glm::vec4(0.0f, 0.0f, -1.0f, -boxMin.z));
        for (size_t j = 0; j < seeds.size(); ++j) {
            if (i == j) continue;
            const glm::vec3 diff = seeds[j] - seeds[i];
            const float len = glm::length(diff);
            if (len < 1e-5f) continue;
            const glm::vec3 n = diff / len;
            const float d = (glm::dot(seeds[j], seeds[j]) -
                             glm::dot(seeds[i], seeds[i])) / (2.0f * len);
            bool cuts = false;
            for (const glm::vec3& c : boxCorners) {
                if (glm::dot(n, c) - d > 1e-4f) { cuts = true; break; }
            }
            if (cuts) planes.push_back(glm::vec4(n, d));
        }
        totalPlanes += static_cast<uint32_t>(planes.size());
    }
    retainedPlanes_ = totalPlanes;

    // Deterministic volume/mass/COM/inertia integration via a grid partition.
    const glm::vec3 ext = boxMax - boxMin;
    const float maxExt = std::max(ext.x, std::max(ext.y, ext.z));
    const int baseRes = std::clamp(settings_.fracture.resolution, 8, 96);
    glm::ivec3 counts;
    counts.x = std::max(8, baseRes);
    counts.y = std::max(4, static_cast<int>(std::ceil(
        static_cast<float>(baseRes) * ext.y / maxExt)));
    counts.z = std::max(4, static_cast<int>(std::ceil(
        static_cast<float>(baseRes) * ext.z / maxExt)));
    const glm::vec3 step = ext / glm::vec3(counts);
    const float cellVol = step.x * step.y * step.z;
    std::vector<Accum> accum(seeds.size());
    double totalSolidVolume = 0.0;
    for (int iz = 0; iz < counts.z; ++iz) {
        for (int iy = 0; iy < counts.y; ++iy) {
            for (int ix = 0; ix < counts.x; ++ix) {
                const glm::vec3 p = boxMin + glm::vec3(
                    (static_cast<float>(ix) + 0.5f) * step.x,
                    (static_cast<float>(iy) + 0.5f) * step.y,
                    (static_cast<float>(iz) + 0.5f) * step.z);
                const glm::vec2 radial(p.x - impactLocal.x, p.y - impactLocal.y);
                if (glm::length(radial) <
                    settings_.sphere.radius * 1.45f)
                    continue;
                const SdfBrickWallSdf::Sample s = wallSdf.sample(p);
                if (s.distance > 0.0f) continue;
                int best = 0;
                float bestD2 = std::numeric_limits<float>::max();
                for (int si = 0; si < static_cast<int>(seeds.size()); ++si) {
                    const glm::vec3 d = p - seeds[static_cast<size_t>(si)];
                    const float d2 = glm::dot(d, d);
                    if (d2 < bestD2) { bestD2 = d2; best = si; }
                }
                Accum& a = accum[static_cast<size_t>(best)];
                const float rho = (s.material == SdfBrickWallSdf::Material::Mortar)
                    ? wall.mortarDensity : wall.brickDensity;
                const double dm = static_cast<double>(rho) * cellVol;
                a.volume += cellVol;
                a.mass += dm;
                a.fx += static_cast<double>(p.x) * dm;
                a.fy += static_cast<double>(p.y) * dm;
                a.fz += static_cast<double>(p.z) * dm;
                a.xx += static_cast<double>(p.x) * p.x * dm;
                a.yy += static_cast<double>(p.y) * p.y * dm;
                a.zz += static_cast<double>(p.z) * p.z * dm;
                a.xy += static_cast<double>(p.x) * p.y * dm;
                a.xz += static_cast<double>(p.x) * p.z * dm;
                a.yz += static_cast<double>(p.y) * p.z * dm;
                a.minV = glm::min(a.minV, p);
                a.maxV = glm::max(a.maxV, p);
                ++a.count;
                totalSolidVolume += cellVol;
            }
        }
    }

    std::vector<FragmentSpawn> spawns;
    spawns.reserve(seeds.size());
    float volumeSum = 0.0f;
    for (size_t i = 0; i < seeds.size(); ++i) {
        const Accum& a = accum[i];
        if (a.volume < 1e-6 || a.mass < 1e-7) continue;
        const double invMass = 1.0 / a.mass;
        const glm::dvec3 com(a.fx * invMass, a.fy * invMass, a.fz * invMass);
        const double cxx = a.xx * invMass - com.x * com.x;
        const double cyy = a.yy * invMass - com.y * com.y;
        const double czz = a.zz * invMass - com.z * com.z;
        const double cxy = a.xy * invMass - com.x * com.y;
        const double cxz = a.xz * invMass - com.x * com.z;
        const double cyz = a.yz * invMass - com.y * com.z;
        const double ixx = a.mass * (cyy + czz);
        const double iyy = a.mass * (cxx + czz);
        const double izz = a.mass * (cxx + cyy);
        const double ixy = -a.mass * cxy;
        const double ixz = -a.mass * cxz;
        const double iyz = -a.mass * cyz;
        SdfGeometryLibrary::MassProperties mp;
        mp.volume = static_cast<float>(a.volume);
        mp.mass = static_cast<float>(a.mass);
        // Geometry local coordinates are centred at the COM, so the local COM
        // offset is zero; `home` records the wall-local origin for SDF eval.
        mp.centerOfMass = glm::vec3(0.0f);
        mp.inertia = glm::mat3(
            static_cast<float>(ixx), static_cast<float>(ixy), static_cast<float>(ixz),
            static_cast<float>(ixy), static_cast<float>(iyy), static_cast<float>(iyz),
            static_cast<float>(ixz), static_cast<float>(iyz), static_cast<float>(izz));
        mp.inverseInertia = invertSymmetric(mp.inertia, 1.0f / mp.mass);
        const glm::vec3 home(com);
        std::vector<glm::vec4> localPlanes;
        localPlanes.reserve(cellPlanes[i].size());
        // A sub-millimetre shrink creates a clean physical seam between
        // freshly fractured neighbours so they do not start in contact with
        // interpenetrating surface samples before the impact impulse can
        // separate them.
        const float seamGap = 0.0006f;
        for (const glm::vec4& p : cellPlanes[i]) {
            const glm::vec3 n = glm::vec3(p);
            localPlanes.emplace_back(n, p.w - seamGap - glm::dot(n, home));
        }
        glm::vec3 localMin = a.minV - home - step * 0.75f;
        glm::vec3 localMax = a.maxV - home + step * 0.75f;
        localMin = glm::min(localMin, localMax - glm::vec3(1e-3f));
        const uint32_t geomId = lib.addBrickWallFragment(
            wall, home, std::move(localPlanes), localMin, localMax, true,
            impactLocal, settings_.sphere.radius * 1.45f);
        const glm::quat wallRot = wallQ;
        const glm::vec3 worldPos = wallPosition + wallRot * home;
        const float effDensity = static_cast<float>(a.mass / std::max<double>(a.volume, 1e-9));
        const uint32_t bodyId = world_.addDynamicBodyWithMassProperties(
            geomId, effDensity, mp, worldPos, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            glm::vec3(0.0f), glm::vec3(0.0f),
            std::clamp(settings_.physics.staticFriction * 0.16f, 0.0f, 1.0f),
            settings_.physics.restitution, kGroupFragment,
            kGroupGround | kGroupWall | kGroupSphere | kGroupFragment);
        fragmentBodyIds_.push_back(bodyId);
        FragmentSpawn sp;
        sp.bodyId = bodyId;
        sp.homeCenter = home;
        sp.localMin = localMin;
        sp.localMax = localMax;
        sp.mass = mp.mass;
        sp.worldCenter = worldPos;
        spawns.push_back(sp);
        volumeSum += static_cast<float>(a.volume);
    }
    affectedVolume_ = static_cast<float>(totalSolidVolume);
    fragmentVolumeSum_ = volumeSum;

    // Cut the affected volume out of the static wall representation.
    const uint32_t cutWallGeom = lib.addBrickWall(wall, true, boxMin, boxMax);
    world_.replaceGeometry(wallBodyId_, cutWallGeom, 0.0f);
    world_.setBodyCollisionFilter(wallBodyId_, kGroupWall,
                                  kGroupSphere | kGroupFragment);
    world_.setBodyCollisionFilter(sphereBodyId_, kGroupSphere,
                                  kGroupGround | kGroupWall | kGroupFragment);
    for (uint32_t id : fragmentBodyIds_) {
        world_.setBodyCollisionFilter(id, kGroupFragment,
                                      kGroupGround | kGroupWall | kGroupSphere |
                                          kGroupFragment);
    }

    // Body pointers may have been invalidated by fragment insertion; reacquire
    // them by stable id before applying post-fracture global changes.
    wallBody = world_.findBody(wallBodyId_);
    sphereBody = world_.findBody(sphereBodyId_);
    if (!wallBody || !sphereBody) return;

    // Impact impulse distribution from the actual sphere momentum.
    const float sphereMass = std::max(sphereBody->mass, 1e-5f);
    const glm::vec3 sphereVel = sphereBody->linearVelocity;
    const float sphereSpeed = glm::length(sphereVel);
    const float budget = settings_.fracture.impactImpulseFraction *
                         sphereMass * sphereSpeed;
    const float sigma = std::max(0.20f,
        0.34f * std::max(settings_.fracture.affectedWidth,
                         settings_.fracture.affectedHeight) * 0.5f);
    std::vector<float> weights(spawns.size(), 0.0f);
    double weightMassSum = 0.0;
    for (size_t i = 0; i < spawns.size(); ++i) {
        const glm::vec3 d = spawns[i].worldCenter - impactWorld;
        const float dist2 = glm::dot(d, d);
        // Broad linear-plus-Gaussian falloff ensures every fragment in the
        // fractured region receives an impact-derived share of momentum,
        // while the impact neighbourhood gets the strongest kick. This opens
        // the cut cleanly instead of leaving a friction-jammed block in place.
        const float w = 0.35f + 0.65f * std::exp(-0.5f * dist2 / (sigma * sigma));
        weights[i] = w;
        weightMassSum += static_cast<double>(w) * spawns[i].mass;
    }
    const glm::vec3 sphereDir = safeNormalize(sphereVel, glm::vec3(0.0f, 0.0f, 1.0f));
    glm::vec3 totalImpulse(0.0f);
    for (size_t i = 0; i < spawns.size(); ++i) {
        SdfRigidBody* b = world_.findBody(spawns[i].bodyId);
        if (!b) continue;
        const float w = weights[i];
        if (w <= 1e-8f || weightMassSum <= 1e-12) continue;
        const float jMag = static_cast<float>(
            static_cast<double>(budget) * (static_cast<double>(w) * spawns[i].mass) /
            weightMassSum);
        const glm::vec3 radial = safeNormalize(
            spawns[i].worldCenter - impactWorld, sphereDir);
        const glm::vec3 kick(
            randomUnit() - 0.5f, randomUnit() - 0.5f, randomUnit() - 0.5f);
        // Keep the burst mostly along the impact travel direction so the
        // fractured block clears the opening instead of being pressed
        // laterally into the intact wall edges (which would lock it there
        // through friction). Small radial and upward terms scatter pieces.
        const glm::vec3 popUp(0.0f, 0.20f, 0.0f);
        const glm::vec3 dir = safeNormalize(
            sphereDir * 0.92f + radial * 0.10f + popUp + kick * 0.10f, sphereDir);
        const glm::vec3 impulse = dir * jMag;
        // Apply slightly off-centre toward the impact side to generate
        // tumbling, but keep the lever arm bounded: a full edge-point impulse
        // on a small fragment produces tens of rad/s, driving corners deep
        // into neighbours before the solver can separate the cut block.
        // Apply centrally: the freshly created fragments are separated by a
        // sub-millimetre seam and bounded by the intact wall cut; any initial
        // spin drives a corner into a neighbour on the first step and the
        // resulting wedge friction locks the whole cut block in place.
        // Tumbling develops naturally from ground and fragment collisions.
        b->applyCentralImpulse(impulse);
        b->wake();
        totalImpulse += impulse;
    }
    // Momentum conservation: the sphere keeps the remaining momentum and
    // continues through the opening under gravity.
    sphereBody->linearVelocity -= totalImpulse * sphereBody->inverseMass;
    sphereBody->wake();

    // Reset broadphase for new fragments/cut wall before the next step.
    world_.updateBroadPhase();
    spawnDebris();
    fractured_ = true;
    fractureStep_ = currentStep_ + 1;
    triggeredByContainment_ = true;
    stats_.fractured = true;
    stats_.triggeredByContainment = true;
    stats_.triggerStep = static_cast<uint64_t>(std::max(0, fractureStep_));
    stats_.fragmentCount = static_cast<uint32_t>(fragmentBodyIds_.size());
    stats_.voronoiSeeds = static_cast<uint32_t>(seeds.size());
    stats_.voronoiPlanesRetained = retainedPlanes_;
    stats_.affectedWallVolume = affectedVolume_;
    stats_.fragmentVolumeSum = fragmentVolumeSum_;
    stats_.dustParticles = 0u;
    stats_.chipParticles = 0u;
    for (const SdfDebrisParticle& p : debris_) {
        if (!p.active) continue;
        if (p.kind == 0u) ++stats_.dustParticles; else ++stats_.chipParticles;
    }
    stats_.fractureTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    (void)sphereGeom;
}

void SdfWallDestructionSimulation::spawnDebris() {
    debris_.clear();
    nextParticleId_ = 1u;
    if (!settings_.visual.dustEnabled && !settings_.visual.debrisEnabled) return;
    SdfRigidBody* sphere = world_.findBody(sphereBodyId_);
    const glm::vec3 impact = sphere ? sphere->centerOfMassWorld() :
        glm::vec3(0.0f, settings_.wall.height * 0.5f, 0.0f);
    const glm::vec3 dir = sphere ? safeNormalize(sphere->linearVelocity,
                                                  glm::vec3(0.0f, 0.0f, 1.0f))
                                 : glm::vec3(0.0f, 0.0f, 1.0f);
    const int dustCount = settings_.visual.dustEnabled
        ? static_cast<int>(std::lround(64.0f * settings_.visual.dustIntensity))
        : 0;
    const int chipCount = settings_.visual.debrisEnabled
        ? static_cast<int>(std::lround(28.0f * settings_.visual.secondaryDebris))
        : 0;
    debris_.reserve(static_cast<size_t>(std::max(0, dustCount) +
                                        std::max(0, chipCount)));
    const float halfD = settings_.wall.thickness * 0.5f;
    for (int i = 0; i < dustCount; ++i) {
        SdfDebrisParticle p;
        p.id = nextParticleId_++;
        p.kind = 0u;
        const float u = randomUnit();
        const float v = randomUnit();
        const float theta = 6.28318530718f * u;
        const float z = (v - 0.5f) * 2.0f;
        const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const glm::vec3 radial(std::cos(theta) * r, z, std::sin(theta) * r);
        p.position = impact + radial * (settings_.sphere.radius * 1.35f) +
                     glm::vec3(0.0f, 0.0f, -halfD * 0.25f);
        p.velocity = dir * (0.55f + 1.35f * randomUnit()) +
                     radial * (0.35f + 0.95f * randomUnit()) +
                     glm::vec3(0.0f, 0.22f + 0.45f * randomUnit(), 0.0f);
        // Fine airborne dust motes/chips rather than large opaque blobs: the
        // dynamic SDF renderer draws them as small analytic spheres, so a
        // compact radius reads as a dust plume around the impact.
        p.radius = 0.005f + 0.014f * randomUnit();
        p.lifetime = 1.0f + 2.0f * randomUnit();
        p.seed = randomUnit();
        p.density = 0.45f + 0.65f * randomUnit();
        debris_.push_back(p);
    }
    for (int i = 0; i < chipCount; ++i) {
        SdfDebrisParticle p;
        p.id = nextParticleId_++;
        p.kind = 1u;
        p.position = impact + randomInBox(glm::vec3(-0.22f, -0.18f, -halfD),
                                           glm::vec3(0.22f, 0.18f, halfD * 0.2f));
        p.velocity = dir * (0.7f + 1.4f * randomUnit()) +
                     randomInBox(glm::vec3(-1.0f, -0.4f, -1.0f),
                                 glm::vec3(1.0f, 1.1f, 1.0f));
        p.radius = 0.004f + 0.010f * randomUnit();
        p.lifetime = 1.6f + 1.8f * randomUnit();
        p.seed = randomUnit();
        p.density = 0.7f + 0.6f * randomUnit();
        debris_.push_back(p);
    }
}

void SdfWallDestructionSimulation::updateDebris(float dt) {
    const float g = settings_.physics.gravity;
    for (SdfDebrisParticle& p : debris_) {
        if (!p.active) continue;
        p.age += dt;
        if (p.age >= p.lifetime) { p.active = false; continue; }
        if (p.kind == 0u) {
            // Dust: buoyant drag, slow settling near the ground.
            p.velocity *= std::max(0.0f, 1.0f - 2.1f * dt);
            p.velocity.y += (-0.22f * g) * dt;
            p.position += p.velocity * dt;
            if (p.position.y < p.radius) {
                p.position.y = p.radius;
                p.velocity.y = std::max(0.0f, -p.velocity.y * 0.1f);
                p.velocity.x *= 0.80f;
                p.velocity.z *= 0.80f;
            }
            p.radius += dt * 0.003f * p.density;
        } else {
            p.velocity.y -= g * dt;
            p.position += p.velocity * dt;
            if (p.position.y < p.radius) {
                p.position.y = p.radius;
                if (p.velocity.y < 0.0f) p.velocity.y = -p.velocity.y * 0.32f;
                p.velocity.x *= 0.72f;
                p.velocity.z *= 0.72f;
            }
        }
    }
}

uint64_t SdfWallDestructionSimulation::stateHash() const {
    uint64_t h = 1469598103934665603ull;
    h = mixBits(h, static_cast<uint64_t>(currentStep_));
    h = mixBits(h, rngState_);
    h = mixBits(h, fractured_ ? 1u : 0u);
    h = mixBits(h, static_cast<uint64_t>(fractureStep_ + 1));
    h = mixBits(h, static_cast<uint64_t>(world_.bodies().size()));
    h = mixBits(h, static_cast<uint64_t>(world_.geometryLibrary().size()));
    for (const SdfRigidBody& b : world_.bodies()) {
        h = mixBits(h, b.id);
        h = mixBits(h, b.geometryId);
        h = mixVec3(h, b.position);
        h = mixQuat(h, b.orientation);
        h = mixVec3(h, b.linearVelocity);
        h = mixVec3(h, b.angularVelocity);
        h = mixBits(h, b.sleeping ? 1u : 0u);
    }
    for (const SdfDebrisParticle& p : debris_) {
        h = mixBits(h, p.id);
        h = mixBits(h, p.kind);
        h = mixBits(h, p.active ? 1u : 0u);
        h = mixVec3(h, p.position);
        h = mixVec3(h, p.velocity);
        h = mixFloat(h, p.radius);
        h = mixFloat(h, p.age);
        h = mixFloat(h, p.seed);
    }
    return h;
}
