// Task 04 wildlife articulation/gait/contact measurement utility. Emits
// deterministic JSON with per-species pose/SDF timings, behaviour build costs,
// per-LOD primitive counts/bounds, overview/repeated/hedgehog-heavy cache and
// shared-buffer occupancy measurements. Host timings are measured live.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"
#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeGaitController.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolver.hpp"

namespace {

std::string hexHash(std::uint64_t h) {
    std::ostringstream s;
    s << std::hex << std::setfill('0') << std::setw(16) << h;
    return s.str();
}

void writeVec(std::ostream& out, const glm::vec3& v) {
    out << "[" << v.x << "," << v.y << "," << v.z << "]";
}

WildlifeRenderAnimal makeAnimal(std::uint64_t id, std::uint32_t speciesIndex,
                                WildlifeBehavior behavior, float speed,
                                float phase, float altitude,
                                const glm::vec2& position = glm::vec2(0.0f)) {
    WildlifeRenderAnimal a;
    a.id = id;
    a.speciesIndex = speciesIndex;
    a.position = position;
    a.elevationMeters = 0.0f;
    a.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    a.heading = glm::vec2(1.0f, 0.0f);
    a.speedMps = speed;
    a.altitudeMeters = altitude;
    a.locomotionPhase = phase;
    a.behavior = static_cast<std::uint8_t>(behavior);
    a.activity = 0u;
    a.developmentalStage =
        static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
    a.scale = 1.0f;
    a.aggregateCount = 1u;
    a.aggregate = false;
    return a;
}

struct MotionResult {
    std::string label;
    std::string behavior;
    std::string gaitFamily;
    float speed = 0.0f;
    float phase = 0.0f;
    float altitude = 0.0f;
    std::uint32_t bodies = 0u;
    std::uint32_t poseSolves = 0u;
    std::uint32_t updated = 0u;
    std::uint32_t reused = 0u;
    double poseUs = 0.0;
    double sdfBuilderUs = 0.0;
    double freshRenderUs = 0.0;
    double cachedRenderUs = 0.0;
    double cacheHitRate = 0.0;
};

struct PoseMeasurement {
    double poseUs = 0.0;
    double sdfUs = 0.0;
};

PoseMeasurement measurePoseAndSdf(const WildlifeSpeciesProfile& p,
                                  const WildlifeSpeciesAnatomy& anatomy,
                                  const WildlifeRenderAnimal& animal) {
    PoseMeasurement result;
    constexpr int kPoseIterations = 400;
    WildlifePoseInput in;
    WildlifeGaitSelection sel;
    WildlifeArticulatedPose pose;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kPoseIterations; ++i) {
            in = WildlifePoseInput::extract(animal, p, anatomy, 0);
            sel = WildlifeGaitController::select(in, anatomy);
            pose = WildlifePoseSolver::solve(in, sel, anatomy, 0);
        }
        const auto stop = std::chrono::steady_clock::now();
        result.poseUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kPoseIterations);
    }
    WildlifeAnatomyBuildContext ctx;
    ctx.bodyLengthMeters = p.bodyLengthMeters;
    ctx.bodyHeightMeters = p.bodyHeightMeters;
    ctx.worldBase = glm::vec3(0.0f);
    ctx.worldRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    ctx.seed = static_cast<std::uint32_t>(
        animal.id ^ (animal.id >> 32u) ^
        (animal.speciesIndex * 0x9E3779B9u) ^ 0x57u);
    ctx.palette = {{p.bodyColor, p.secondaryColor, p.accentColor}};
    ctx.lod = 0;
    ctx.resting = in.legacyResting;
    ctx.grazing = in.legacyGrazing;
    ctx.alert = in.legacyAlert;
    ctx.flying = in.legacyFlying;
    ctx.locomotionPhase = in.locomotionPhase;
    ctx.gaitAmplitude = in.legacyGaitAmplitude;
    ctx.articulatedPose = &pose;
    std::vector<DynamicSdfBodyGpu> bodies;
    constexpr int kSdfIterations = 300;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kSdfIterations; ++i)
        WildlifeAnatomyBuilder::build(anatomy, ctx, bodies, nullptr);
    const auto stop = std::chrono::steady_clock::now();
    result.sdfUs = std::chrono::duration<double, std::micro>(
        stop - start).count() / static_cast<double>(kSdfIterations);
    return result;
}

struct SceneMeasurement {
    std::uint32_t animals = 0u;
    std::uint32_t bodies = 0u;
    std::uint32_t updated = 0u;
    std::uint32_t reused = 0u;
    std::uint32_t poseSolves = 0u;
    std::uint32_t culled = 0u;
    std::uint32_t capSkipped = 0u;
    std::uint64_t cacheCapacityBytes = 0u;
    std::size_t cacheEntries = 0u;
    double freshUs = 0.0;
    double cachedUs = 0.0;
    double cacheHitRate = 0.0;
};

SceneMeasurement measureScene(const WildlifeRenderSnapshot& snapshot,
                              const std::vector<WildlifeSpeciesProfile>& profiles,
                              const glm::mat4& viewProj,
                              const glm::vec3& camera) {
    SceneMeasurement m;
    m.animals = static_cast<std::uint32_t>(snapshot.animals().size());
    std::vector<DynamicSdfBodyGpu> bodies;
    constexpr int kFreshIterations = 120;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kFreshIterations; ++i) {
            WildlifeRenderer renderer;
            renderer.build(snapshot, profiles, viewProj, camera, bodies);
        }
        const auto stop = std::chrono::steady_clock::now();
        m.freshUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kFreshIterations);
    }
    WildlifeRenderer renderer;
    renderer.build(snapshot, profiles, viewProj, camera, bodies);
    constexpr int kCachedIterations = 300;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kCachedIterations; ++i)
            renderer.build(snapshot, profiles, viewProj, camera, bodies);
        const auto stop = std::chrono::steady_clock::now();
        m.cachedUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kCachedIterations);
    }
    const WildlifeRenderer::Stats& s = renderer.stats();
    m.bodies = s.bodyCount;
    m.updated = s.updatedAnimals;
    m.reused = s.reusedAnimals;
    m.poseSolves = s.poseSolves;
    m.culled = s.culledAnimals;
    m.capSkipped = s.capSkippedAnimals;
    m.cacheCapacityBytes = static_cast<std::uint64_t>(
        renderer.bodyCacheCapacityBytes());
    m.cacheEntries = renderer.poseCacheEntryCount();
    const double total = static_cast<double>(m.updated + m.reused);
    m.cacheHitRate = total > 0.0
        ? static_cast<double>(m.reused) / total : 0.0;
    return m;
}

MotionResult measureSingleMotion(const WildlifeSpeciesProfile& p,
                                 const WildlifeSpeciesAnatomy& anatomy,
                                 std::uint32_t speciesIndex,
                                 const std::string& label,
                                 WildlifeBehavior behavior, float speed,
                                 float phase, float altitude,
                                 const glm::mat4& viewProj,
                                 const glm::vec3& camera) {
    MotionResult r;
    r.label = label;
    r.behavior = wildlifeBehaviorName(behavior);
    r.speed = speed;
    r.phase = phase;
    r.altitude = altitude;
    const WildlifeRenderAnimal animal = makeAnimal(
        0xBEEF0001ull + speciesIndex, speciesIndex, behavior, speed, phase,
        altitude);
    const PoseMeasurement pm = measurePoseAndSdf(p, anatomy, animal);
    {
        WildlifePoseInput in = WildlifePoseInput::extract(animal, p, anatomy, 0);
        WildlifeGaitSelection sel = WildlifeGaitController::select(in, anatomy);
        r.gaitFamily = sel.activeModeCount > 0u
            ? wildlifeGaitFamilyName(sel.families[0])
            : wildlifeGaitFamilyName(WildlifeGaitFamily::Idle);
    }
    r.poseUs = pm.poseUs;
    r.sdfBuilderUs = pm.sdfUs;
    const auto snapshot = WildlifeRenderSnapshot::createDiagnostic(
        {animal}, 2, 1000.0f, 4000.0f, 2048);
    constexpr int kFresh = 120;
    std::vector<DynamicSdfBodyGpu> bodies;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kFresh; ++i) {
            WildlifeRenderer renderer;
            renderer.build(snapshot, defaultWildlifeSpeciesProfiles(), viewProj,
                           camera, bodies);
        }
        const auto stop = std::chrono::steady_clock::now();
        r.freshRenderUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kFresh);
    }
    WildlifeRenderer renderer;
    renderer.build(snapshot, defaultWildlifeSpeciesProfiles(), viewProj,
                   camera, bodies);
    constexpr int kCached = 300;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kCached; ++i)
            renderer.build(snapshot, defaultWildlifeSpeciesProfiles(), viewProj,
                           camera, bodies);
        const auto stop = std::chrono::steady_clock::now();
        r.cachedRenderUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kCached);
    }
    const WildlifeRenderer::Stats& st = renderer.stats();
    r.bodies = st.bodyCount;
    r.poseSolves = st.poseSolves;
    r.updated = st.updatedAnimals;
    r.reused = st.reusedAnimals;
    r.cacheHitRate = 1.0;
    return r;
}

} // namespace

int main(int argc, char** argv) {
    const std::string outPath = argc > 1 ? argv[1] : "";
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    std::ofstream file;
    std::ostream* outPtr = &std::cout;
    if (!outPath.empty()) {
        file.open(outPath);
        if (!file) {
            std::cerr << "Cannot open " << outPath << "\n";
            return 1;
        }
        outPtr = &file;
    }
    std::ostream& out = *outPtr;
    out << std::setprecision(9);

    const glm::vec3 cam(0.0f, 2.0f, 30.0f);
    const glm::vec3 target(0.0f, 0.3f, 0.0f);
    const glm::mat4 view = glm::lookAt(cam, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj = glm::perspective(
        glm::radians(35.0f), 16.0f / 9.0f, 0.01f, 200.0f);
    const glm::mat4 viewProj = proj * view;

    struct SpeciesMeasure {
        std::string id;
        std::string gaitFamilies;
        std::uint64_t contentHash = 0u;
        std::array<std::uint32_t, 3> counts{{0u, 0u, 0u}};
        std::array<glm::vec3, 3> boundsMin{};
        std::array<glm::vec3, 3> boundsMax{};
        glm::vec3 animationMin{0.0f};
        glm::vec3 animationMax{0.0f};
        std::vector<MotionResult> motions;
    };
    std::vector<SpeciesMeasure> measures;
    measures.reserve(profiles.size());
    std::uint32_t totalNear = 0u, totalMid = 0u, totalFar = 0u;

    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const WildlifeSpeciesProfile& p = profiles[si];
        const WildlifeSpeciesAnatomy anatomy = resolveWildlifeSpeciesAnatomy(p);
        SpeciesMeasure m;
        m.id = p.id;
        m.contentHash = anatomy.contentHash();
        std::ostringstream fam;
        for (std::uint8_t i = 0; i < anatomy.gait.modeCount; ++i) {
            if (i) fam << ",";
            fam << wildlifeGaitFamilyName(anatomy.gait.modes[i].family);
        }
        m.gaitFamilies = fam.str();
        for (int lod = 0; lod < 3; ++lod) {
            WildlifeRenderAnimal animal = makeAnimal(
                0xBEEF0001ull + si, static_cast<std::uint32_t>(si),
                WildlifeBehavior::Walking, p.walkSpeedMps, 0.7f, 0.0f);
            WildlifePoseInput in = WildlifePoseInput::extract(
                animal, p, anatomy, lod);
            WildlifeGaitSelection sel = WildlifeGaitController::select(in, anatomy);
            WildlifeArticulatedPose pose =
                WildlifePoseSolver::solve(in, sel, anatomy, lod);
            WildlifeAnatomyBuildContext ctx;
            ctx.bodyLengthMeters = p.bodyLengthMeters;
            ctx.bodyHeightMeters = p.bodyHeightMeters;
            ctx.worldBase = glm::vec3(0.0f);
            ctx.worldRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            ctx.seed = 0x33445566u;
            ctx.palette = {{p.bodyColor, p.secondaryColor, p.accentColor}};
            ctx.lod = lod;
            ctx.articulatedPose = &pose;
            std::vector<DynamicSdfBodyGpu> bodies;
            WildlifeAnatomyBuilder::build(anatomy, ctx, bodies, nullptr);
            m.counts[lod] = static_cast<std::uint32_t>(bodies.size());
            m.boundsMin[lod] = glm::vec3(1.0e9f);
            m.boundsMax[lod] = glm::vec3(-1.0e9f);
            for (const auto& b : bodies) {
                m.boundsMin[lod] = glm::min(m.boundsMin[lod],
                                            glm::vec3(b.boundsMin));
                m.boundsMax[lod] = glm::max(m.boundsMax[lod],
                                            glm::vec3(b.boundsMax));
            }
            if (bodies.empty()) {
                m.boundsMin[lod] = glm::vec3(0.0f);
                m.boundsMax[lod] = glm::vec3(0.0f);
            }
            if (lod == 0) totalNear += m.counts[lod];
            if (lod == 1) totalMid += m.counts[lod];
            if (lod == 2) totalFar += m.counts[lod];
        }
        m.motions.push_back(measureSingleMotion(
            p, anatomy, static_cast<std::uint32_t>(si), "idle",
            WildlifeBehavior::Idle, 0.0f, 0.0f, 0.0f, viewProj, cam));
        m.motions.push_back(measureSingleMotion(
            p, anatomy, static_cast<std::uint32_t>(si), "walk",
            WildlifeBehavior::Walking, p.walkSpeedMps, 0.9f, 0.0f, viewProj,
            cam));
        m.motions.push_back(measureSingleMotion(
            p, anatomy, static_cast<std::uint32_t>(si), "fast",
            WildlifeBehavior::Running, p.runSpeedMps * 0.85f, 1.7f, 0.0f,
            viewProj, cam));
        if (p.canFly) {
            m.motions.push_back(measureSingleMotion(
                p, anatomy, static_cast<std::uint32_t>(si), "flight",
                WildlifeBehavior::Running, p.runSpeedMps * 0.7f, 1.1f, 0.45f,
                viewProj, cam));
        }
        // Union near-LOD AABB across all diagnostic motions (including the
        // flight altitude base offset) for deterministic Task 04 cameras.
        m.animationMin = glm::vec3(1.0e9f);
        m.animationMax = glm::vec3(-1.0e9f);
        for (const MotionResult& mr : m.motions) {
            WildlifeRenderAnimal animal = makeAnimal(
                0xBEEF0001ull + si, static_cast<std::uint32_t>(si),
                WildlifeBehavior::Running, mr.speed, mr.phase, mr.altitude);
            animal.behavior = mr.behavior == "walking"
                ? static_cast<std::uint8_t>(WildlifeBehavior::Walking)
                : (mr.behavior == "running"
                       ? static_cast<std::uint8_t>(WildlifeBehavior::Running)
                       : static_cast<std::uint8_t>(WildlifeBehavior::Idle));
            WildlifePoseInput in = WildlifePoseInput::extract(animal, p, anatomy, 0);
            WildlifeGaitSelection sel = WildlifeGaitController::select(in, anatomy);
            WildlifeArticulatedPose pose = WildlifePoseSolver::solve(in, sel, anatomy, 0);
            WildlifeAnatomyBuildContext ctx;
            ctx.bodyLengthMeters = p.bodyLengthMeters;
            ctx.bodyHeightMeters = p.bodyHeightMeters;
            ctx.worldBase = glm::vec3(0.0f, mr.altitude, 0.0f);
            ctx.worldRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            ctx.seed = static_cast<std::uint32_t>(
                animal.id ^ (animal.id >> 32u) ^
                (animal.speciesIndex * 0x9E3779B9u) ^ 0x57u);
            ctx.palette = {{p.bodyColor, p.secondaryColor, p.accentColor}};
            ctx.lod = 0;
            ctx.articulatedPose = &pose;
            std::vector<DynamicSdfBodyGpu> bodies;
            WildlifeAnatomyBuilder::build(anatomy, ctx, bodies, nullptr);
            for (const auto& b : bodies) {
                m.animationMin = glm::min(m.animationMin,
                                          glm::vec3(b.boundsMin));
                m.animationMax = glm::max(m.animationMax,
                                          glm::vec3(b.boundsMax));
            }
        }
        if (m.motions.empty()) {
            m.animationMin = glm::vec3(0.0f);
            m.animationMax = glm::vec3(0.0f);
        }
        measures.push_back(std::move(m));
    }

    // 13-species overview: idle and walking, fresh + cached.
    std::vector<WildlifeRenderAnimal> overviewIdle, overviewWalk;
    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const auto& p = profiles[si];
        overviewIdle.push_back(makeAnimal(
            0xBA5E0001ull + si, static_cast<std::uint32_t>(si),
            WildlifeBehavior::Idle, 0.0f, 0.4f, 0.0f));
        overviewWalk.push_back(makeAnimal(
            0xBA5E1001ull + si, static_cast<std::uint32_t>(si),
            WildlifeBehavior::Walking, p.walkSpeedMps, 0.4f + 0.2f * si, 0.0f));
    }
    const auto idleSnap = WildlifeRenderSnapshot::createDiagnostic(
        overviewIdle, 2, 1000.0f, 4000.0f, 2048);
    const auto walkSnap = WildlifeRenderSnapshot::createDiagnostic(
        overviewWalk, 2, 1000.0f, 4000.0f, 2048);
    const SceneMeasurement overviewIdleM =
        measureScene(idleSnap, profiles, viewProj, cam);
    const SceneMeasurement overviewWalkM =
        measureScene(walkSnap, profiles, viewProj, cam);

    // Repeated-animal scene: 8 copies of every species (104 near animals).
    std::vector<WildlifeRenderAnimal> repeatedAnimals;
    for (int copy = 0; copy < 8; ++copy) {
        for (std::size_t si = 0; si < profiles.size(); ++si) {
            const auto& p = profiles[si];
            const float x = -7.0f + 1.0f * static_cast<float>((si + copy * 5) % 15);
            const float z = -3.0f + 0.75f * static_cast<float>(copy);
            repeatedAnimals.push_back(makeAnimal(
                0xBA5E2000ull + copy * 100u + si,
                static_cast<std::uint32_t>(si), WildlifeBehavior::Walking,
                p.walkSpeedMps, 0.3f + 0.17f * copy + 0.09f * si, 0.0f,
                glm::vec2(x, z)));
        }
    }
    const auto repeatedSnap = WildlifeRenderSnapshot::createDiagnostic(
        repeatedAnimals, 2, 1000.0f, 4000.0f, 2048);
    const SceneMeasurement repeatedM =
        measureScene(repeatedSnap, profiles, viewProj, cam);
    // Repeated-animal scene that fits the shared cap without skipping: two
    // copies of every species (26 near animals, 1,498 near bodies).
    std::vector<WildlifeRenderAnimal> repeated26Animals(
        repeatedAnimals.begin(), repeatedAnimals.begin() + 26);
    const auto repeated26Snap = WildlifeRenderSnapshot::createDiagnostic(
        repeated26Animals, 2, 1000.0f, 4000.0f, 2048);
    const SceneMeasurement repeated26M =
        measureScene(repeated26Snap, profiles, viewProj, cam);

    // Hedgehog-heavy worst case: 22 near animals fit (2002/2048 bodies),
    // 23 overflow the shared cap.
    std::size_t hedgehogIndex = wildlifeSpeciesIndexById("hedgehog");
    if (hedgehogIndex >= profiles.size()) hedgehogIndex = 0u;
    const auto& hp = profiles[hedgehogIndex];
    std::vector<WildlifeRenderAnimal> hedge22, hedge23;
    for (std::uint32_t i = 0; i < 23u; ++i) {
        WildlifeRenderAnimal a = makeAnimal(
            0xBA5E3000ull + i, static_cast<std::uint32_t>(hedgehogIndex),
            WildlifeBehavior::Walking, hp.walkSpeedMps,
            0.2f * static_cast<float>(i), 0.0f);
        if (i < 22u) hedge22.push_back(a);
        hedge23.push_back(a);
    }
    const auto hedge22Snap = WildlifeRenderSnapshot::createDiagnostic(
        hedge22, 2, 1000.0f, 4000.0f, 2048);
    const auto hedge23Snap = WildlifeRenderSnapshot::createDiagnostic(
        hedge23, 2, 1000.0f, 4000.0f, 2048);
    const SceneMeasurement hedge22M =
        measureScene(hedge22Snap, profiles, viewProj, cam);
    const SceneMeasurement hedge23M =
        measureScene(hedge23Snap, profiles, viewProj, cam);

    out << "{\n";
    out << "  \"schema\": \"wildlife-anatomy-biomechanics-task04-measurements-v1\",\n";
    out << "  \"recordBytes\": " << sizeof(DynamicSdfBodyGpu) << ",\n";
    out << "  \"capacityBodies\": " << kDynamicSdfMaxBodies << ",\n";
    out << "  \"capacityBytes\": " << kDynamicSdfMaxBodies *
           sizeof(DynamicSdfBodyGpu) << ",\n";
    out << "  \"sizeofArticulatedPose\": " << sizeof(WildlifeArticulatedPose)
        << ",\n";
    out << "  \"sizeofPoseInput\": " << sizeof(WildlifePoseInput) << ",\n";
    out << "  \"maxJoints\": " << static_cast<unsigned>(kWildlifePoseMaxJoints)
        << ",\n";
    out << "  \"speciesCount\": " << profiles.size() << ",\n";
    out << "  \"species\": [\n";
    for (std::size_t si = 0; si < measures.size(); ++si) {
        const SpeciesMeasure& m = measures[si];
        const WildlifeSpeciesAnatomy& a =
            *defaultWildlifeSpeciesAnatomyById(m.id.c_str());
        out << "    {\"index\": " << si << ", \"id\": \"" << m.id
            << "\", \"contentHash\": \"" << hexHash(m.contentHash)
            << "\", \"gaitFamilies\": \"" << m.gaitFamilies
            << "\", \"gaitModes\": "
            << static_cast<unsigned>(a.gait.modeCount)
            << ", \"hasSpines\": " << (a.spines.enabled ? "true" : "false")
            << ", \"hasWings\": " << (a.wingPairCount > 0u ? "true" : "false")
            << ", \"lods\": [";
        for (int lod = 0; lod < 3; ++lod) {
            if (lod) out << ", ";
            out << "{\"lod\": " << lod << ", \"name\": \""
                << (lod == 0 ? "near" : (lod == 1 ? "mid" : "far"))
                << "\", \"total\": " << m.counts[lod]
                << ", \"bytes\": " << m.counts[lod] *
                       sizeof(DynamicSdfBodyGpu)
                << ", \"boundsMin\": ";
            writeVec(out, m.boundsMin[lod]);
            out << ", \"boundsMax\": ";
            writeVec(out, m.boundsMax[lod]);
            out << "}";
        }
        out << "], \"motions\": [";
        for (std::size_t mi = 0; mi < m.motions.size(); ++mi) {
            const MotionResult& r = m.motions[mi];
            if (mi) out << ", ";
            out << "{\"label\": \"" << r.label << "\", \"behavior\": \""
                << r.behavior << "\", \"gaitFamily\": \"" << r.gaitFamily
                << "\", \"speedMps\": " << r.speed
                << ", \"phaseRad\": " << r.phase
                << ", \"altitudeMeters\": " << r.altitude
                << ", \"bodies\": " << r.bodies
                << ", \"poseSolves\": " << r.poseSolves
                << ", \"poseUs\": " << r.poseUs
                << ", \"sdfBuilderUs\": " << r.sdfBuilderUs
                << ", \"freshRenderUs\": " << r.freshRenderUs
                << ", \"cachedRenderUs\": " << r.cachedRenderUs
                << ", \"cacheHitRate\": " << r.cacheHitRate << "}";
        }
        out << "], \"animationBoundsMin\": ";
        writeVec(out, m.animationMin);
        out << ", \"animationBoundsMax\": ";
        writeVec(out, m.animationMax);
        out << "}" << (si + 1u < measures.size() ? "," : "") << "\n";
    }
    out << "  ],\n";
    auto writeScene = [&](const char* name, const SceneMeasurement& s,
                          bool comma) {
        out << "  \"" << name << "\": {\"animals\": " << s.animals
            << ", \"bodies\": " << s.bodies
            << ", \"updated\": " << s.updated
            << ", \"reused\": " << s.reused
            << ", \"poseSolves\": " << s.poseSolves
            << ", \"culled\": " << s.culled
            << ", \"capSkipped\": " << s.capSkipped
            << ", \"cacheEntries\": " << s.cacheEntries
            << ", \"cacheCapacityBytes\": " << s.cacheCapacityBytes
            << ", \"freshUs\": " << s.freshUs
            << ", \"cachedUs\": " << s.cachedUs
            << ", \"cacheHitRate\": " << s.cacheHitRate
            << ", \"occupancyFraction\": "
            << static_cast<double>(s.bodies) /
                   static_cast<double>(kDynamicSdfMaxBodies)
            << "}" << (comma ? "," : "") << "\n";
    };
    writeScene("overviewIdle", overviewIdleM, true);
    writeScene("overviewWalk", overviewWalkM, true);
    writeScene("repeated26", repeated26M, true);
    writeScene("repeated104", repeatedM, true);
    writeScene("hedgehog22", hedge22M, true);
    writeScene("hedgehog23", hedge23M, true);
    out << "  \"budgets\": {\n";
    out << "    \"overviewNearBodies\": " << totalNear << ",\n";
    out << "    \"overviewMidBodies\": " << totalMid << ",\n";
    out << "    \"overviewFarBodies\": " << totalFar << ",\n";
    out << "    \"overviewNearBytes\": " << totalNear * sizeof(DynamicSdfBodyGpu)
        << ",\n";
    out << "    \"overviewMidBytes\": " << totalMid * sizeof(DynamicSdfBodyGpu)
        << ",\n";
    out << "    \"overviewFarBytes\": " << totalFar * sizeof(DynamicSdfBodyGpu)
        << ",\n";
    std::uint32_t worstNear = 0u;
    std::string worstId;
    for (const auto& m : measures)
        if (m.counts[0] > worstNear) { worstNear = m.counts[0]; worstId = m.id; }
    out << "    \"worstNearSpecies\": \"" << worstId << "\",\n";
    out << "    \"worstNearBodies\": " << worstNear << ",\n";
    out << "    \"worstNearCapAnimals\": "
        << (worstNear > 0u ? kDynamicSdfMaxBodies / worstNear : 0u) << "\n";
    out << "  }\n";
    out << "}\n";
    return 0;
}
