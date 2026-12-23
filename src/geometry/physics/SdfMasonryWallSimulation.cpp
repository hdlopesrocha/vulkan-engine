#include "src/geometry/physics/SdfMasonryWallSimulation.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>

namespace {

constexpr uint32_t kGroupGround = 1u;
constexpr uint32_t kGroupSphere = 2u;
constexpr uint32_t kGroupBrickStatic = 4u;
constexpr uint32_t kGroupBrickDynamic = 8u;
constexpr size_t kMaxDebrisParticles = 170u;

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

uint32_t hashCell(int row, int col, uint32_t seed) {
    uint64_t h = 0x9e3779b97f4a7c15ull ^ seed;
    h = mixBits(h, static_cast<uint64_t>(static_cast<uint32_t>(row)));
    h = mixBits(h, static_cast<uint64_t>(static_cast<uint32_t>(col)));
    h = mixBits(h, h ^ (h >> 29u));
    const uint32_t out = static_cast<uint32_t>(h ^ (h >> 32u));
    return out == 0u ? 1u : out;
}

float unitHash(uint32_t bits) {
    uint64_t h = 0x9e3779b97f4a7c15ull ^ bits;
    h = mixBits(h, h >> 17u);
    h = mixBits(h, h >> 23u);
    return static_cast<float>((h >> 11u) & 0x1FFFFFFFFFFFFFull) /
           static_cast<float>(1ull << 53u);
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    return len > 1e-8f ? v / len : fallback;
}

}  // namespace

SdfMasonryWallSimulation::SdfMasonryWallSimulation() = default;

uint64_t SdfMasonryWallSimulation::nextRandom() {
    if (rngState_ == 0u) rngState_ = 0x9e3779b97f4a7c15ull;
    uint64_t x = rngState_;
    x ^= x >> 12u;
    x ^= x << 25u;
    x ^= x >> 27u;
    rngState_ = x;
    return x * 2685821657736338717ull;
}

float SdfMasonryWallSimulation::randomUnit() {
    return static_cast<float>((nextRandom() >> 11u) & 0x1FFFFFFFFFFFFFull) /
           static_cast<float>(1ull << 53u);
}

glm::vec3 SdfMasonryWallSimulation::randomInBox(const glm::vec3& mn,
                                                const glm::vec3& mx) {
    return glm::vec3(mn.x + (mx.x - mn.x) * randomUnit(),
                     mn.y + (mx.y - mn.y) * randomUnit(),
                     mn.z + (mx.z - mn.z) * randomUnit());
}

glm::vec3 SdfMasonryWallSimulation::mortarHalfExtents() const {
    return glm::vec3(wallHalfExtents_.x, wallHalfExtents_.y,
                     std::max(0.005f, wallHalfExtents_.z -
                                          settings_.wall.mortarRecess));
}

void SdfMasonryWallSimulation::reset(
        const SdfMasonryWallDestructionSettings& settings) {
    settings_ = settings;
    settings_.clamp();
    configured_ = true;
    configuredHash_ = settings_.contentHash();
    world_.clear();
    world_.setBroadPhaseCellSize(0.5f);
    bricks_.clear();
    bonds_.clear();
    adjacency_.clear();
    bodyToBrick_.clear();
    debris_.clear();
    nextParticleId_ = 1u;
    currentStep_ = 0;
    impacted_ = false;
    impactStep_ = 0u;
    impactLocal_ = glm::vec3(0.0f);
    impactWorld_ = glm::vec3(0.0f);
    checkpoints_.clear();
    stats_ = Stats{};
    rngState_ = (static_cast<uint64_t>(settings_.structure.randomSeed) << 32u) ^
                static_cast<uint64_t>(settings_.wall.seed) ^ 0x9e3779b97f4a7c15ull;
    if (rngState_ == 0u) rngState_ = 1u;

    worldPhysics_ = SdfWallDestructionSettings::Physics{};
    worldPhysics_.gravity = settings_.physics.gravity;
    worldPhysics_.simulationFrequency = settings_.physics.simulationFrequency;
    worldPhysics_.solverIterations = settings_.physics.solverIterations;
    worldPhysics_.substeps = settings_.physics.substeps;
    worldPhysics_.restitution = settings_.physics.restitution;
    worldPhysics_.staticFriction = settings_.physics.staticFriction;
    worldPhysics_.dynamicFriction = settings_.physics.dynamicFriction;
    worldPhysics_.contactTolerance = settings_.physics.contactTolerance;
    worldPhysics_.sleepingLinearThreshold = settings_.physics.sleepingLinearThreshold;
    worldPhysics_.sleepingAngularThreshold = settings_.physics.sleepingAngularThreshold;
    worldPhysics_.sleepTime = settings_.physics.sleepTime;
    worldPhysics_.continuousCollision = settings_.physics.continuousCollision;

    buildLayout();
    saveCheckpoint(0);
}

bool SdfMasonryWallSimulation::configure(
        const SdfMasonryWallDestructionSettings& settings) {
    const uint64_t h = settings.contentHash();
    if (!configured_ || h != configuredHash_) {
        reset(settings);
        return true;
    }
    return false;
}

double SdfMasonryWallSimulation::currentTime() const {
    return static_cast<double>(currentStep_) * settings_.substepSeconds();
}

int SdfMasonryWallSimulation::targetStepForTime(double localSeconds) const {
    const double sub = std::max(1e-6, settings_.substepSeconds());
    return std::max(0, static_cast<int>(std::llround(
        std::max(0.0, localSeconds) / sub)));
}

void SdfMasonryWallSimulation::buildLayout() {
    const SdfMasonryWallDestructionSettings::Wall& wall = settings_.wall;
    const float cellW = wall.brickLength + wall.mortar;
    const float cellH = wall.brickHeight + wall.mortar;
    columns_ = static_cast<uint32_t>(std::max(
        1, static_cast<int>(std::floor(wall.width / cellW + 1e-4f))));
    rows_ = static_cast<uint32_t>(std::max(
        1, static_cast<int>(std::floor((wall.height + wall.mortar) / cellH + 1e-4f))));
    const float W = static_cast<float>(columns_) * cellW;
    const float H = static_cast<float>(rows_) * cellH - wall.mortar;
    wallHalfExtents_ = glm::vec3(W * 0.5f, H * 0.5f, wall.thickness * 0.5f);
    wallPosition_ = glm::vec3(0.0f, H * 0.5f, 0.0f);

    SdfGeometryLibrary& lib = world_.geometryLibrary();
    const glm::vec3 fullHalf(wall.brickLength * 0.5f,
                             wall.brickHeight * 0.5f,
                             wall.brickDepth * 0.5f);
    const glm::vec3 halfHalf(wall.brickLength * 0.25f,
                             wall.brickHeight * 0.5f,
                             wall.brickDepth * 0.5f);
    fullGeometryId_ = lib.addBox(fullHalf);
    halfGeometryId_ = lib.addBox(halfHalf);
    lib.rebuildSurfaceSamples(fullGeometryId_, 24);
    lib.rebuildSurfaceSamples(halfGeometryId_, 24);

    std::vector<std::vector<uint32_t>> rowBricks;
    rowBricks.resize(rows_);
    auto addBrick = [&](int row, int col, bool halfBat, const glm::vec3& localCenter) {
        Brick b;
        b.id = static_cast<uint32_t>(bricks_.size());
        b.row = row;
        b.col = col;
        b.seed = hashCell(row, col, wall.seed);
        b.localCenter = localCenter;
        b.halfExtents = halfBat ? fullHalf * glm::vec3(0.5f, 1.0f, 1.0f) : fullHalf;
        b.halfBat = halfBat;
        const glm::vec3 worldPos = wallPosition_ + localCenter;
        b.bodyId = world_.addStaticBody(
            halfBat ? halfGeometryId_ : fullGeometryId_, worldPos,
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            0.72f, 0.06f, kGroupBrickStatic,
            kGroupBrickDynamic | kGroupSphere);
        bricks_.push_back(b);
        rowBricks[static_cast<size_t>(row)].push_back(b.id);
    };

    const float left = -wallHalfExtents_.x;
    for (uint32_t row = 0u; row < rows_; ++row) {
        const float localY = -wallHalfExtents_.y +
                             static_cast<float>(row) * cellH +
                             wall.brickHeight * 0.5f;
        if ((row & 1u) == 0u) {
            const float used = static_cast<float>(columns_) * wall.brickLength +
                               static_cast<float>(columns_ - 1u) * wall.mortar;
            const float startX = left + (W - used) * 0.5f;
            for (uint32_t col = 0u; col < columns_; ++col) {
                const float localX = startX + wall.brickLength * 0.5f +
                                     static_cast<float>(col) * cellW;
                addBrick(static_cast<int>(row), static_cast<int>(col), false,
                         glm::vec3(localX, localY, 0.0f));
            }
        } else {
            float cursor = left;
            addBrick(static_cast<int>(row), 0, true,
                     glm::vec3(cursor + wall.brickLength * 0.25f, localY, 0.0f));
            cursor += wall.brickLength * 0.5f + wall.mortar;
            for (uint32_t col = 1u; col < columns_; ++col) {
                addBrick(static_cast<int>(row), static_cast<int>(col), false,
                         glm::vec3(cursor + wall.brickLength * 0.5f, localY, 0.0f));
                cursor += wall.brickLength + wall.mortar;
            }
            addBrick(static_cast<int>(row), static_cast<int>(columns_), true,
                     glm::vec3(cursor + wall.brickLength * 0.25f, localY, 0.0f));
        }
    }

    // Static floor shared with the scene's procedural brick floor (top y=0).
    const uint32_t groundGeom =
        lib.addBox(glm::vec3(20.0f, 0.25f, 20.0f));
    groundBodyId_ = world_.addStaticBody(
        groundGeom, glm::vec3(0.0f, -0.25f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.78f, 0.10f,
        kGroupGround, 0xFFFFFFFFu, false);

    const uint32_t sphereGeom = lib.addSphere(settings_.sphere.radius);
    sphereBodyId_ = world_.addDynamicBody(
        sphereGeom, settings_.sphere.density, settings_.sphere.startPosition,
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        settings_.sphere.initialVelocity,
        settings_.sphere.initialAngularVelocity,
        0.55f, settings_.physics.restitution,
        kGroupSphere, kGroupGround);

    buildBonds(rowBricks);
    rebuildBodyMap();
    world_.updateBroadPhase();

    stats_.brickCount = static_cast<uint32_t>(bricks_.size());
    for (const Brick& b : bricks_) {
        if (b.halfBat) ++stats_.halfBrickCount;
        else ++stats_.fullBrickCount;
    }
    stats_.rows = rows_;
    stats_.columns = columns_;
    stats_.bondCount = static_cast<uint32_t>(bonds_.size());
    updateStats();
}

void SdfMasonryWallSimulation::buildBonds(
        const std::vector<std::vector<uint32_t>>& rowBricks) {
    auto addBond = [&](uint32_t a, uint32_t b) {
        if (a == b) return;
        Bond bond;
        bond.a = std::min(a, b);
        bond.b = std::max(a, b);
        bond.integrity = 1.0f;
        bond.broken = false;
        const uint32_t idx = static_cast<uint32_t>(bonds_.size());
        bonds_.push_back(bond);
        adjacency_[bond.a].push_back(idx);
        adjacency_[bond.b].push_back(idx);
    };
    adjacency_.assign(bricks_.size(), {});
    for (const auto& row : rowBricks) {
        for (size_t i = 1; i < row.size(); ++i)
            addBond(row[i - 1u], row[i]);
    }
    for (size_t row = 1; row < rowBricks.size(); ++row) {
        for (uint32_t upper : rowBricks[row]) {
            const Brick& ub = bricks_[upper];
            const float ux0 = ub.localCenter.x - ub.halfExtents.x;
            const float ux1 = ub.localCenter.x + ub.halfExtents.x;
            for (uint32_t lower : rowBricks[row - 1u]) {
                const Brick& lb = bricks_[lower];
                const float lx0 = lb.localCenter.x - lb.halfExtents.x;
                const float lx1 = lb.localCenter.x + lb.halfExtents.x;
                const float overlap = std::min(ux1, lx1) - std::max(ux0, lx0);
                if (overlap > std::max(0.012f,
                                       std::min(ub.halfExtents.x, lb.halfExtents.x) * 0.30f))
                    addBond(upper, lower);
            }
        }
    }

    // Number of vertical load-path bonds each brick initially has to the
    // course below; used to distinguish fully unsupported from partially
    // supported (eccentrically loaded) bricks during progressive failure.
    for (const Bond& bond : bonds_) {
        const Brick& a = bricks_[bond.a];
        const Brick& b = bricks_[bond.b];
        if (a.row > b.row) bricks_[bond.a].expectedBelow++;
        else if (b.row > a.row) bricks_[bond.b].expectedBelow++;
    }
}

uint32_t SdfMasonryWallSimulation::findBrickIndexByBody(uint32_t bodyId) const {
    auto it = bodyToBrick_.find(bodyId);
    return it == bodyToBrick_.end() ? UINT32_MAX : it->second;
}

void SdfMasonryWallSimulation::rebuildBodyMap() {
    bodyToBrick_.clear();
    for (uint32_t i = 0; i < bricks_.size(); ++i)
        bodyToBrick_[bricks_[i].bodyId] = i;
}

void SdfMasonryWallSimulation::stepFixed() {
    const double sub = settings_.substepSeconds();
    const auto t0 = std::chrono::steady_clock::now();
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

void SdfMasonryWallSimulation::stepSubstep(float dt) {
    SdfRigidBody* sphere = world_.findBody(sphereBodyId_);
    if (!impacted_ && sphere) {
        const float frontZ = wallPosition_.z + wallHalfExtents_.z;
        const float leadingZ = sphere->position.z - settings_.sphere.radius;
        const bool headingTowardWall = sphere->linearVelocity.z < -0.05f;
        const bool withinHeight = sphere->position.y >= -settings_.sphere.radius &&
                                  sphere->position.y <= wallHalfExtents_.y * 2.0f +
                                                              settings_.sphere.radius;
        if (headingTowardWall && withinHeight &&
            leadingZ <= frontZ + 0.02f)
            triggerImpact(*sphere);
    }

    world_.step(dt, worldPhysics_);
    const SdfRigidBodyWorld::StepStats& ws = world_.lastStepStats();
    stats_.broadPhasePairs = ws.broadPhasePairs;
    stats_.sdfEvaluations += ws.sdfEvaluations;
    stats_.contactPoints += ws.contactPoints;
    stats_.solverIterations += ws.solverIterations;
    stats_.continuousHits += ws.continuousHits;

    // Keep rigid-body state bounded: the explicit gyroscopic integration in
    // the generic SDF world is stable for the fragment-sized inertias, but a
    // thin clay brick can acquire a high angular rate from multi-point ground
    // and brick contacts. Clamping to plausible tumbling speeds preserves
    // deterministic, finite motion without changing the surrounding solver.
    for (const Brick& brick : bricks_) {
        if (!brick.dynamic) continue;
        SdfRigidBody* body = world_.findBody(brick.bodyId);
        if (!body) continue;
        if (!std::isfinite(body->linearVelocity.x) ||
            !std::isfinite(body->linearVelocity.y) ||
            !std::isfinite(body->linearVelocity.z))
            body->linearVelocity = glm::vec3(0.0f);
        if (!std::isfinite(body->angularVelocity.x) ||
            !std::isfinite(body->angularVelocity.y) ||
            !std::isfinite(body->angularVelocity.z))
            body->angularVelocity = glm::vec3(0.0f);
        const float lin = glm::length(body->linearVelocity);
        if (lin > 22.0f) body->linearVelocity *= 22.0f / lin;
        const float ang = glm::length(body->angularVelocity);
        if (ang > 20.0f) body->angularVelocity *= 20.0f / ang;
    }

    if (impacted_) {
        // Ground-contact dust/chips for landed bricks.
        for (const Brick& brick : bricks_) {
            if (!brick.dynamic || brick.hadGroundContact) continue;
            Brick& mutableBrick = bricks_[brick.id];
            const SdfRigidBody* body = world_.findBody(brick.bodyId);
            if (!body) continue;
            if (body->position.y <= brick.halfExtents.y + 0.06f &&
                body->linearVelocity.y < -0.25f) {
                mutableBrick.hadGroundContact = true;
                spawnGroundDebris(brick, body->position, body->linearVelocity);
            }
        }
        updateStructure(dt);
    }
    updateDebris(dt);
    updateStats();
}

void SdfMasonryWallSimulation::triggerImpact(SdfRigidBody& sphere) {
    const auto t0 = std::chrono::steady_clock::now();
    impacted_ = true;
    impactStep_ = static_cast<uint64_t>(currentStep_);
    const float ix = std::clamp(sphere.position.x, -wallHalfExtents_.x,
                                wallHalfExtents_.x);
    const float iy = std::clamp(sphere.position.y - wallPosition_.y,
                                -wallHalfExtents_.y, wallHalfExtents_.y);
    impactLocal_ = glm::vec3(ix, iy, wallHalfExtents_.z);
    impactWorld_ = wallPosition_ + impactLocal_;
    const glm::vec3 sphereDir = safeNormalize(
        sphere.linearVelocity, glm::vec3(0.0f, 0.0f, -1.0f));
    const glm::vec3 sphereVel = sphere.linearVelocity;

    // The impactor has already transferred its momentum to the locally
    // failed bricks; it keeps colliding with the ground while passing through
    // the opened panel. This avoids ill-conditioned sphere-centre vs tiny-box
    // contacts after the brick is detached.
    world_.setBodyCollisionFilter(sphereBodyId_, kGroupSphere, kGroupGround);

    std::vector<uint32_t> immediate;
    for (uint32_t i = 0; i < bricks_.size(); ++i) {
        Brick& brick = bricks_[i];
        if (brick.dynamic) continue;
        const glm::vec3 center = wallPosition_ + brick.localCenter;
        const float dx = center.x - impactWorld_.x;
        const float dy = center.y - impactWorld_.y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist <= settings_.structure.directImpactRadius) {
            immediate.push_back(i);
            continue;
        }
        const float severity = std::clamp(
            1.0f - dist / std::max(settings_.structure.damageRadius, 0.1f),
            0.0f, 1.0f);
        if (severity <= 0.0f) continue;
        const float strength = std::max(settings_.structure.mortarStrength, 0.05f);
        brick.damage = std::min(1.0f,
            brick.damage + 0.85f * severity / strength);
        const float jitter = (unitHash(brick.seed ^ 0xa511e9b3u) - 0.5f) * 0.35f;
        brick.crackArrival = std::max(0.02f,
            dist / std::max(settings_.structure.crackSpeed, 0.05f) + jitter);
        brick.crackSeverity = severity;
    }
    for (uint32_t i : immediate) {
        detachBrickInternal(i, sphereVel * 0.55f, true,
                            settings_.structure.impactImpulse);
    }

    // Heavy projectile retains most of its momentum after smashing through the
    // locally failed brick panel; keep it moving through the opening.
    sphere.linearVelocity *= 0.90f;
    sphere.wake();
    spawnImpactDebris(impactWorld_, sphereDir);
    stats_.impacted = true;
    stats_.impactStep = impactStep_;
    stats_.impactTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
}

bool SdfMasonryWallSimulation::detachBrick(uint32_t brickIndex,
                                           const glm::vec3& impulseVelocity) {
    if (brickIndex >= bricks_.size()) return false;
    return detachBrickInternal(brickIndex, impulseVelocity, false, 1.0f);
}

bool SdfMasonryWallSimulation::detachBrickInternal(
        uint32_t brickIndex, const glm::vec3& baseVelocity,
        bool fromImpact, float impulseScale) {
    if (brickIndex >= bricks_.size()) return false;
    Brick& brick = bricks_[brickIndex];
    if (brick.dynamic) return false;
    SdfRigidBody* body = world_.findBody(brick.bodyId);
    if (!body) return false;
    const float density = settings_.wall.brickDensity *
        (0.92f + 0.16f * unitHash(brick.seed ^ 0x68e31da4u));
    const SdfGeometryLibrary::MassProperties mp =
        world_.geometryLibrary().computeMassProperties(
            body->geometryId, density, 4);
    const float u1 = unitHash(brick.seed ^ 0x1b873593u);
    const float u2 = unitHash(brick.seed ^ 0xcc9e2d51u);
    const float u3 = unitHash(brick.seed ^ 0x85ebca6bu);
    const glm::vec3 center = wallPosition_ + brick.localCenter;
    glm::vec3 radial = glm::vec3(center.x - impactWorld_.x,
                                 center.y - impactWorld_.y, 0.0f);
    radial = safeNormalize(radial, glm::vec3(0.0f));
    glm::vec3 velocity;
    glm::vec3 angular;
    if (fromImpact) {
        const float s = std::max(impulseScale, 0.0f);
        velocity = baseVelocity * (0.45f + 0.35f * u1) * s +
                   radial * (1.2f + 1.9f * u2) * s +
                   glm::vec3((u3 - 0.5f) * 1.1f,
                             0.55f + 1.35f * u1,
                             (u2 - 0.5f) * 1.4f);
        angular = glm::vec3((u1 - 0.5f) * 8.0f,
                            (u2 - 0.5f) * 10.0f,
                            (u3 - 0.5f) * 8.0f);
    } else {
        velocity = baseVelocity +
                   glm::vec3((u1 - 0.5f) * 0.18f,
                             0.02f,
                             -0.18f - 0.22f * u2);
        angular = glm::vec3((u1 - 0.5f) * 1.6f,
                            (u2 - 0.5f) * 1.8f,
                            (u3 - 0.5f) * 1.6f);
    }
    const float angLen = glm::length(angular);
    if (angLen > 12.0f) angular *= 12.0f / angLen;
    const bool converted = world_.makeDynamic(
        brick.bodyId, density, mp, velocity, angular,
        kGroupBrickDynamic,
        kGroupGround | kGroupSphere | kGroupBrickStatic | kGroupBrickDynamic);
    if (!converted) return false;
    brick.dynamic = true;
    brick.pendingDetach = false;
    brick.detachTimer = 0.0f;
    brick.unsupportedTime = 0.0f;
    brick.crackApplied = true;
    brick.hadGroundContact = false;

    const float strength = std::max(settings_.structure.mortarStrength, 0.05f);
    for (uint32_t bondIndex : adjacency_[brickIndex]) {
        Bond& bond = bonds_[bondIndex];
        if (bond.broken) continue;
        bond.broken = true;
        bond.integrity = 0.0f;
        const uint32_t otherId = bond.a == brickIndex ? bond.b : bond.a;
        if (otherId >= bricks_.size()) continue;
        Brick& neighbor = bricks_[otherId];
        if (neighbor.dynamic) continue;
        neighbor.load += settings_.structure.neighborLoad *
                         (0.55f + 0.45f * unitHash(neighbor.seed ^ brick.seed)) /
                         strength;
        neighbor.damage = std::min(1.0f,
            neighbor.damage + 0.08f / strength);
    }
    if (fromImpact || ((brick.seed & 1u) == 0u))
        spawnDetachDebris(brick, velocity);
    return true;
}

void SdfMasonryWallSimulation::updateStructure(float dt) {
    if (!impacted_) return;
    const float strength = std::max(settings_.structure.mortarStrength, 0.05f);
    const double tSinceImpact =
        static_cast<double>(currentStep_ - static_cast<int>(impactStep_)) *
        settings_.substepSeconds();

    // Crack front / localized mortar damage wave from the impact.
    for (uint32_t i = 0; i < bricks_.size(); ++i) {
        Brick& brick = bricks_[i];
        if (brick.dynamic || brick.crackApplied || brick.crackSeverity <= 0.02f)
            continue;
        if (tSinceImpact < static_cast<double>(brick.crackArrival)) continue;
        brick.crackApplied = true;
        brick.damage = std::min(1.0f,
            brick.damage + 0.18f * brick.crackSeverity / strength);
        for (uint32_t bondIndex : adjacency_[i]) {
            Bond& bond = bonds_[bondIndex];
            if (bond.broken) continue;
            bond.integrity -= 0.30f * brick.crackSeverity / strength;
            if (bond.integrity <= 0.16f) {
                bond.broken = true;
                bond.integrity = 0.0f;
                const uint32_t otherId = bond.a == i ? bond.b : bond.a;
                if (otherId < bricks_.size()) {
                    Brick& neighbor = bricks_[otherId];
                    if (!neighbor.dynamic) {
                        neighbor.load += 0.28f * settings_.structure.neighborLoad /
                                         strength;
                    }
                }
            }
        }
    }

    std::vector<uint32_t> toDetach;
    toDetach.reserve(bricks_.size());
    for (uint32_t i = 0; i < bricks_.size(); ++i) {
        Brick& brick = bricks_[i];
        if (brick.dynamic) continue;
        int intactBelow = 0;
        for (uint32_t bondIndex : adjacency_[i]) {
            const Bond& bond = bonds_[bondIndex];
            if (bond.broken) continue;
            const uint32_t otherId = bond.a == i ? bond.b : bond.a;
            if (otherId >= bricks_.size()) continue;
            const Brick& other = bricks_[otherId];
            if (other.dynamic || other.pendingDetach) continue;
            if (other.row < brick.row) ++intactBelow;
        }
        if (!brick.pendingDetach) {
            bool unstable = false;
            if (brick.damage >= 0.97f) unstable = true;
            if (brick.load >= settings_.structure.bondFailureLoad) unstable = true;
            if (brick.row > 0) {
                if (intactBelow == 0) {
                    // Unsupported masonry above a failed course loses its
                    // gravity load path immediately; the seeded delay then
                    // cascades to the next row.
                    unstable = true;
                    brick.unsupportedTime += dt;
                } else if (brick.expectedBelow > 0 &&
                           intactBelow < brick.expectedBelow &&
                           (brick.damage > 0.08f || brick.load > 0.05f)) {
                    // Eccentric load: a damaged or loaded brick above a growing
                    // hole weakens progressively instead of arching forever.
                    // Intact far-field piers that retain partial support stay.
                    brick.unsupportedTime += dt;
                    const float tolerance = settings_.structure.supportDelay *
                        (1.0f + 0.65f * static_cast<float>(intactBelow)) *
                        (0.8f + 0.4f * unitHash(brick.seed ^ 0x7f4a7c15u));
                    if (brick.unsupportedTime >= tolerance) unstable = true;
                } else {
                    brick.unsupportedTime = 0.0f;
                }
            }
            if (unstable) {
                brick.pendingDetach = true;
                float delay = settings_.structure.supportDelay *
                    (0.55f + 0.9f * unitHash(brick.seed ^ 0x51d3a7b5u));
                if (brick.damage > 0.60f) delay *= 0.55f;
                brick.detachTimer = std::max(0.03f, delay);
            }
        }
        if (brick.pendingDetach) {
            brick.detachTimer -= dt;
            if (brick.detachTimer <= 0.0f) toDetach.push_back(i);
        }
    }
    for (uint32_t index : toDetach) {
        if (index < bricks_.size() && !bricks_[index].dynamic)
            detachBrickInternal(index, glm::vec3(0.0f), false, 0.5f);
    }
}

void SdfMasonryWallSimulation::addParticle(uint32_t kind,
                                           const glm::vec3& position,
                                           const glm::vec3& velocity,
                                           float radius, float lifetime) {
    if (debris_.size() >= kMaxDebrisParticles) return;
    if (kind == 1u && !settings_.visual.debrisEnabled) return;
    if (kind == 0u && !settings_.visual.dustEnabled) return;
    SdfDebrisParticle p;
    p.id = nextParticleId_++;
    p.kind = kind;
    p.position = position;
    p.velocity = velocity;
    p.radius = radius;
    p.lifetime = lifetime;
    p.seed = randomUnit();
    p.density = 0.45f + 0.65f * randomUnit();
    p.active = true;
    debris_.push_back(p);
}

void SdfMasonryWallSimulation::spawnImpactDebris(const glm::vec3& center,
                                                 const glm::vec3& direction) {
    const int dustCount = settings_.visual.dustEnabled
        ? static_cast<int>(std::lround(72.0f * settings_.visual.dustIntensity))
        : 0;
    const int chipCount = settings_.visual.debrisEnabled
        ? static_cast<int>(std::lround(26.0f * settings_.visual.secondaryDebris))
        : 0;
    for (int i = 0; i < dustCount; ++i) {
        const float theta = 6.2831853f * randomUnit();
        const float z = (randomUnit() - 0.5f) * 2.0f;
        const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const glm::vec3 radial(std::cos(theta) * r, std::abs(z) * 0.8f,
                               std::sin(theta) * r);
        const glm::vec3 pos = center + radial * (settings_.sphere.radius * 1.15f) +
                              glm::vec3(0.0f, 0.0f, 0.06f);
        const glm::vec3 vel = direction * (0.35f + 1.1f * randomUnit()) +
                              radial * (0.45f + 1.0f * randomUnit()) +
                              glm::vec3(0.0f, 0.25f + 0.55f * randomUnit(), 0.15f);
        addParticle(0u, pos, vel, 0.005f + 0.014f * randomUnit(),
                    1.8f + 2.0f * randomUnit());
    }
    for (int i = 0; i < chipCount; ++i) {
        const glm::vec3 pos = center + randomInBox(
            glm::vec3(-0.28f, -0.24f, -0.06f),
            glm::vec3(0.28f, 0.24f, 0.09f));
        const glm::vec3 vel = direction * (0.6f + 1.4f * randomUnit()) +
                              randomInBox(glm::vec3(-1.1f, 0.1f, -0.8f),
                                          glm::vec3(1.1f, 1.5f, 0.6f));
        addParticle(1u, pos, vel, 0.004f + 0.010f * randomUnit(),
                    1.8f + 1.8f * randomUnit());
    }
}

void SdfMasonryWallSimulation::spawnDetachDebris(const Brick& brick,
                                                 const glm::vec3& velocity) {
    const int count = 1 + static_cast<int>(brick.seed % 2u);
    for (int i = 0; i < count; ++i) {
        const glm::vec3 pos = wallPosition_ + brick.localCenter +
            randomInBox(-brick.halfExtents, brick.halfExtents);
        const glm::vec3 vel = velocity * 0.35f +
            randomInBox(glm::vec3(-0.4f, 0.1f, -0.3f),
                        glm::vec3(0.4f, 0.6f, 0.4f));
        if ((brick.seed + static_cast<uint32_t>(i)) & 1u)
            addParticle(0u, pos, vel, 0.0045f + 0.012f * randomUnit(),
                        1.8f + 1.8f * randomUnit());
        else
            addParticle(1u, pos, vel, 0.004f + 0.009f * randomUnit(),
                        1.6f + 1.5f * randomUnit());
    }
}

void SdfMasonryWallSimulation::spawnGroundDebris(const Brick& brick,
                                                 const glm::vec3& position,
                                                 const glm::vec3& velocity) {
    const glm::vec3 base(position.x, std::max(0.02f, position.y -
        brick.halfExtents.y + 0.02f), position.z + brick.halfExtents.z * 0.2f);
    const float speed = glm::length(velocity);
    if (speed > 0.45f) {
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 vel(velocity.x * 0.18f +
                                    randomInBox(glm::vec3(-0.35f), glm::vec3(0.35f)).x,
                                0.25f + 0.45f * randomUnit(),
                                velocity.z * 0.18f +
                                    randomInBox(glm::vec3(-0.35f), glm::vec3(0.35f)).z);
            addParticle(0u, base + randomInBox(glm::vec3(-0.09f, 0.0f, -0.09f),
                                               glm::vec3(0.09f, 0.05f, 0.09f)),
                        vel, 0.0045f + 0.012f * randomUnit(),
                        1.6f + 1.5f * randomUnit());
        }
    }
    addParticle(1u, base, glm::vec3(velocity.x * 0.2f, 0.35f, velocity.z * 0.2f),
                0.004f + 0.008f * randomUnit(), 1.6f + 1.2f * randomUnit());
}

void SdfMasonryWallSimulation::updateDebris(float dt) {
    const float g = settings_.physics.gravity;
    for (SdfDebrisParticle& p : debris_) {
        if (!p.active) continue;
        p.age += dt;
        if (p.age >= p.lifetime) {
            p.active = false;
            continue;
        }
        if (p.kind == 0u) {
            p.velocity *= std::max(0.0f, 1.0f - 1.9f * dt);
            p.velocity.y += (-0.18f * g) * dt;
            p.position += p.velocity * dt;
            if (p.position.y < p.radius) {
                p.position.y = p.radius;
                p.velocity.y = std::max(0.0f, -p.velocity.y * 0.1f);
                p.velocity.x *= 0.82f;
                p.velocity.z *= 0.82f;
            }
            p.radius += dt * 0.0025f * p.density;
        } else {
            p.velocity.y -= g * dt;
            p.position += p.velocity * dt;
            if (p.position.y < p.radius) {
                p.position.y = p.radius;
                if (p.velocity.y < 0.0f)
                    p.velocity.y = -p.velocity.y * 0.28f;
                p.velocity.x *= 0.70f;
                p.velocity.z *= 0.70f;
            }
        }
    }
}

void SdfMasonryWallSimulation::updateStats() {
    uint32_t detached = 0u;
    uint32_t sleeping = 0u;
    for (const Brick& brick : bricks_) {
        if (!brick.dynamic) continue;
        ++detached;
        const SdfRigidBody* body = world_.findBody(brick.bodyId);
        if (body && body->sleeping) ++sleeping;
    }
    uint32_t broken = 0u;
    double integritySum = 0.0;
    for (const Bond& bond : bonds_) {
        if (bond.broken) ++broken;
        else integritySum += bond.integrity;
    }
    stats_.detachedBrickCount = detached;
    stats_.sleepingBrickCount = sleeping;
    stats_.brokenBondCount = broken;
    stats_.mortarIntegrityAverage = bonds_.empty()
        ? 1.0f
        : static_cast<float>(integritySum / static_cast<double>(bonds_.size()));
    stats_.dustParticles = 0u;
    stats_.chipParticles = 0u;
    for (const SdfDebrisParticle& p : debris_) {
        if (!p.active) continue;
        if (p.kind == 0u) ++stats_.dustParticles;
        else ++stats_.chipParticles;
    }
}

void SdfMasonryWallSimulation::saveCheckpoint(int step) {
    if (checkpoints_.count(step) != 0u) return;
    Checkpoint cp;
    cp.step = step;
    cp.geometries = world_.geometryLibrary().geometries();
    cp.bodies = world_.bodies();
    cp.manifolds = world_.manifolds();
    cp.nextBodyId = world_.nextBodyId();
    cp.rngState = rngState_;
    cp.impacted = impacted_;
    cp.impactStep = impactStep_;
    cp.impactLocal = impactLocal_;
    cp.impactWorld = impactWorld_;
    cp.bricks = bricks_;
    cp.bonds = bonds_;
    cp.debris = debris_;
    cp.nextParticleId = nextParticleId_;
    cp.totalFixedSteps = stats_.totalFixedSteps;
    checkpoints_[step] = std::move(cp);
}

void SdfMasonryWallSimulation::restoreCheckpoint(const Checkpoint& cp) {
    world_.restoreRaw(cp.geometries, cp.bodies, cp.manifolds, cp.nextBodyId);
    world_.setBroadPhaseCellSize(0.5f);
    rngState_ = cp.rngState;
    impacted_ = cp.impacted;
    impactStep_ = cp.impactStep;
    impactLocal_ = cp.impactLocal;
    impactWorld_ = cp.impactWorld;
    bricks_ = cp.bricks;
    bonds_ = cp.bonds;
    debris_ = cp.debris;
    nextParticleId_ = cp.nextParticleId;
    currentStep_ = cp.step;
    stats_.totalFixedSteps = cp.totalFixedSteps;
    stats_.impacted = impacted_;
    stats_.impactStep = impactStep_;
    rebuildBodyMap();
    updateStats();
}

const SdfMasonryWallSimulation::Checkpoint*
SdfMasonryWallSimulation::nearestCheckpoint(int targetStep) const {
    const Checkpoint* best = nullptr;
    for (const auto& [step, cp] : checkpoints_) {
        if (step <= targetStep && (!best || cp.step > best->step))
            best = &cp;
    }
    return best;
}

void SdfMasonryWallSimulation::advanceToTime(double localSeconds) {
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
            SdfMasonryWallDestructionSettings keep = settings_;
            reset(keep);
        }
    }
    while (currentStep_ < target) stepFixed();
}

void SdfMasonryWallSimulation::setCheckpointEvery(int fixedSteps) {
    checkpointEvery_ = std::max(1, fixedSteps);
}

uint64_t SdfMasonryWallSimulation::stateHash() const {
    uint64_t h = 1469598103934665603ull;
    h = mixBits(h, static_cast<uint64_t>(currentStep_));
    h = mixBits(h, rngState_);
    h = mixBits(h, impacted_ ? 1u : 0u);
    h = mixBits(h, impactStep_);
    h = mixVec3(h, impactLocal_);
    h = mixBits(h, static_cast<uint64_t>(bricks_.size()));
    h = mixBits(h, static_cast<uint64_t>(bonds_.size()));
    for (const SdfRigidBody& b : world_.bodies()) {
        h = mixBits(h, b.id);
        h = mixBits(h, b.geometryId);
        h = mixVec3(h, b.position);
        h = mixQuat(h, b.orientation);
        h = mixVec3(h, b.linearVelocity);
        h = mixVec3(h, b.angularVelocity);
        h = mixBits(h, b.sleeping ? 1u : 0u);
    }
    for (const Brick& b : bricks_) {
        h = mixBits(h, b.id);
        h = mixBits(h, b.dynamic ? 1u : 0u);
        h = mixBits(h, b.pendingDetach ? 1u : 0u);
        h = mixFloat(h, b.detachTimer);
        h = mixFloat(h, b.damage);
        h = mixFloat(h, b.load);
    }
    for (const Bond& b : bonds_) {
        h = mixBits(h, b.broken ? 1u : 0u);
        h = mixFloat(h, b.integrity);
    }
    for (const SdfDebrisParticle& p : debris_) {
        h = mixBits(h, p.id);
        h = mixBits(h, p.kind);
        h = mixBits(h, p.active ? 1u : 0u);
        h = mixVec3(h, p.position);
        h = mixVec3(h, p.velocity);
        h = mixFloat(h, p.radius);
        h = mixFloat(h, p.age);
    }
    return h;
}
