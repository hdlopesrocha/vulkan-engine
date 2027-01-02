// Task 05 wildlife terrain-conforming locomotion CPU measurement utility.
// Emits query latency, planar-vs-terrain pose latency, renderer build/cache
// timing, LOD query counts, per-species worst cases, multi-animal scenes and
// hedgehog occupancy under the unchanged 2048-body budget.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"
#include "src/world/wildlife/ground/WildlifeAnalyticTerrain.hpp"
#include "src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.hpp"
#include "src/world/wildlife/ground/WildlifeTerrainPatchProvider.hpp"
#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeGaitController.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolveStats.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolver.hpp"

namespace {

template <typename Fn>
double medianUs(Fn&& fn, int warmup, int iters) {
    for (int i = 0; i < warmup; ++i) fn();
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(iters));
    for (int i = 0; i < iters; ++i) {
        const auto start = std::chrono::steady_clock::now();
        fn();
        const auto end = std::chrono::steady_clock::now();
        samples.push_back(std::chrono::duration<double, std::micro>(
                              end - start).count());
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2u];
}

WildlifeRenderAnimal makeAnimal(std::uint64_t id, std::uint32_t si,
                                WildlifeBehavior behavior, float speed,
                                float phase, float altitude = 0.0f,
                                glm::vec2 position = glm::vec2(0.0f)) {
    WildlifeRenderAnimal a;
    a.id = id;
    a.speciesIndex = si;
    a.position = position;
    a.groundNormal = glm::vec3(0, 1, 0);
    a.heading = glm::vec2(1, 0);
    a.speedMps = speed;
    a.altitudeMeters = altitude;
    a.locomotionPhase = phase;
    a.behavior = static_cast<std::uint8_t>(behavior);
    a.developmentalStage =
        static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
    a.scale = 1.0f;
    a.aggregateCount = 1u;
    a.aggregate = false;
    return a;
}

void setPatch(WildlifeRenderAnimal& a, const WildlifeGroundProvider& p,
              int patch) {
    a.position = WildlifeTerrainPatchProvider::patchCenter(patch);
    const WildlifeGroundSample s = p.sampleGround(a.position.x, a.position.y);
    if (s.valid()) {
        a.elevationMeters = s.position.y;
        a.groundNormal = s.normal;
    }
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    const std::string outPath =
        argc > 1 ? argv[1] : "logs/wildlife-anatomy-biomechanics-task05/metadata/measurements.json";
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const auto& anatomies = defaultWildlifeSpeciesAnatomies();
    WildlifeTerrainPatchProvider provider;

    // Terrain query latency (per provider / shape).
    const WildlifeGroundSample qFlat = provider.sampleGround(
        WildlifeTerrainPatchProvider::patchCenter(0).x, 0.0f);
    const float queryLatencyNs = static_cast<float>(medianUs([&]() {
        volatile float sink = 0.0f;
        for (int k = 0; k < 64; ++k) {
            const auto s = provider.sampleGround(
                WildlifeTerrainPatchProvider::patchCenter(4).x +
                    0.01f * static_cast<float>(k),
                0.15f * static_cast<float>((k % 7) - 3));
            sink += s.position.y + s.normal.y;
        }
        (void)sink;
    }, 50, 500) * 1000.0 / 64.0);

    // Per-species pose solve (planar vs terrain) + renderer cold/warm timings
    // and LOD counts.
    struct SpeciesRow {
        std::string id;
        int nearCount = 0, midCount = 0, farCount = 0;
        double planPoseUs = 0, terrainPoseUs = 0, fastPoseUs = 0, flightPoseUs = 0;
        double coldUs = 0, warmUs = 0, midUs = 0, farUs = 0;
        uint32_t nearQueries = 0, midQueries = 0, farQueries = 0;
        uint32_t terrainContacts = 0, planarContacts = 0;
    };
    std::vector<SpeciesRow> rows;
    rows.reserve(profiles.size());

    const glm::vec3 camera(0.0f, 26.0f, 34.0f);
    const glm::mat4 viewProj =
        glm::perspective(glm::radians(65.0f), 16.0f / 9.0f, 0.1f, 200.0f) *
        glm::lookAt(camera, glm::vec3(0.0f), glm::vec3(0, 1, 0));

    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const auto& p = profiles[si];
        const auto& anat = anatomies[si];
        SpeciesRow row;
        row.id = p.id;
        WildlifeRenderAnimal walk = makeAnimal(
            0x1000ull + si, static_cast<std::uint32_t>(si),
            WildlifeBehavior::Walking, p.walkSpeedMps, 0.65f);
        setPatch(walk, provider, 4);
        WildlifePoseInput walkIn = WildlifePoseInput::extract(walk, p, anat, 0);
        WildlifeGaitSelection walkSel = WildlifeGaitController::select(walkIn, anat);
        WildlifeRenderAnimal fast = makeAnimal(
            0x2000ull + si, static_cast<std::uint32_t>(si),
            WildlifeBehavior::Running, p.runSpeedMps * 0.85f, 0.72f);
        setPatch(fast, provider, 4);
        WildlifePoseInput fastIn = WildlifePoseInput::extract(fast, p, anat, 0);
        WildlifeGaitSelection fastSel = WildlifeGaitController::select(fastIn, anat);
        WildlifeRenderAnimal fly = makeAnimal(
            0x3000ull + si, static_cast<std::uint32_t>(si),
            WildlifeBehavior::Running, p.runSpeedMps * 0.7f, 1.1f, 0.45f);
        setPatch(fly, provider, 0);
        WildlifePoseInput flyIn = WildlifePoseInput::extract(fly, p, anat, 0);
        WildlifeGaitSelection flySel = WildlifeGaitController::select(flyIn, anat);

        row.planPoseUs = medianUs([&]() {
            volatile std::uint64_t sink =
                WildlifePoseSolver::solve(walkIn, walkSel, anat, 0).cacheHash();
            (void)sink;
        }, 20, 200);
        row.terrainPoseUs = medianUs([&]() {
            volatile std::uint64_t sink =
                WildlifePoseSolver::solve(walkIn, walkSel, anat, 0, &provider)
                    .cacheHash();
            (void)sink;
        }, 20, 200);
        row.fastPoseUs = medianUs([&]() {
            volatile std::uint64_t sink =
                WildlifePoseSolver::solve(fastIn, fastSel, anat, 0, &provider)
                    .cacheHash();
            (void)sink;
        }, 20, 200);
        row.flightPoseUs = medianUs([&]() {
            volatile std::uint64_t sink =
                WildlifePoseSolver::solve(flyIn, flySel, anat, 0, &provider)
                    .cacheHash();
            (void)sink;
        }, 20, 100);

        auto countLods = [&](int quality) {
            auto snap = WildlifeRenderSnapshot::createDiagnostic(
                {walk}, quality, 1000.0f, 4000.0f, 2048);
            WildlifeRenderer r;
            std::vector<DynamicSdfBodyGpu> bodies;
            r.build(snap, profiles, viewProj, camera, bodies, nullptr, &provider);
            row.nearCount = static_cast<int>(
                r.stats().nearLodAnimals + r.stats().midLodAnimals +
                r.stats().farLodAnimals);
            return bodies.size();
        };
        countLods(2);

        // Exact near/mid/far counts use per-species diagnostic snapshots.
        const auto nearSnap = WildlifeRenderSnapshot::createDiagnostic(
            {walk}, 2, 1000.0f, 4000.0f, 2048);
        const auto midSnap = WildlifeRenderSnapshot::createDiagnostic(
            {walk}, 2, 0.0f, 100.0f, 2048);
        const auto farSnap = WildlifeRenderSnapshot::createDiagnostic(
            {walk}, 2, 0.0f, 1.0f, 2048);
        WildlifeRenderer rCount;
        std::vector<DynamicSdfBodyGpu> tmp;
        rCount.build(nearSnap, profiles, viewProj, camera, tmp, nullptr, &provider);
        row.nearCount = static_cast<int>(tmp.size());
        row.nearQueries = rCount.stats().nearGroundQueries;
        row.terrainContacts = rCount.stats().terrainContacts;
        row.planarContacts = rCount.stats().planarContacts;
        rCount.build(midSnap, profiles, viewProj, camera, tmp, nullptr, &provider);
        row.midCount = static_cast<int>(tmp.size());
        row.midQueries = rCount.stats().midGroundQueries;
        rCount.build(farSnap, profiles, viewProj, camera, tmp, nullptr, &provider);
        row.farCount = static_cast<int>(tmp.size());
        row.farQueries = rCount.stats().farGroundQueries;

        // Cold and warm renderer build (near, with terrain provider).
        auto nearSnap2 = WildlifeRenderSnapshot::createDiagnostic(
            {walk}, 2, 1000.0f, 4000.0f, 2048);
        row.coldUs = medianUs([&]() {
            WildlifeRenderer r;
            std::vector<DynamicSdfBodyGpu> bodies;
            r.build(nearSnap2, profiles, viewProj, camera, bodies, nullptr,
                    &provider);
        }, 5, 40);
        WildlifeRenderer warmRenderer;
        std::vector<DynamicSdfBodyGpu> warmBodies;
        warmRenderer.build(nearSnap2, profiles, viewProj, camera, warmBodies,
                           nullptr, &provider);
        row.warmUs = medianUs([&]() {
            warmRenderer.build(nearSnap2, profiles, viewProj, camera, warmBodies,
                               nullptr, &provider);
        }, 10, 100);
        WildlifeRenderer midRenderer;
        row.midUs = medianUs([&]() {
            WildlifeRenderer r;
            std::vector<DynamicSdfBodyGpu> bodies;
            r.build(midSnap, profiles, viewProj, camera, bodies, nullptr,
                    &provider);
        }, 5, 40);
        WildlifeRenderer farRenderer;
        row.farUs = medianUs([&]() {
            WildlifeRenderer r;
            std::vector<DynamicSdfBodyGpu> bodies;
            r.build(farSnap, profiles, viewProj, camera, bodies, nullptr,
                    &provider);
        }, 5, 40);
        rows.push_back(row);
    }

    // Multi-animal scenes.
    struct SceneRow {
        std::string name;
        std::size_t animals = 0, bodies = 0, capSkipped = 0;
        uint32_t poseSolves = 0, queries = 0, terrainContacts = 0,
                 contactChanges = 0, reused = 0, fastReuses = 0,
                 poseReuses = 0, invalidations = 0;
        double freshUs = 0, cachedUs = 0;
        std::size_t cacheEntries = 0, cacheCapBytes = 0;
    };
    auto runScene = [&](const std::string& name,
                        std::vector<WildlifeRenderAnimal> animals) {
        const auto snap = WildlifeRenderSnapshot::createDiagnostic(
            animals, 2, 1000.0f, 4000.0f, 2048);
        SceneRow row;
        row.name = name;
        row.animals = animals.size();
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        row.freshUs = medianUs([&]() {
            WildlifeRenderer r;
            std::vector<DynamicSdfBodyGpu> b;
            r.build(snap, profiles, viewProj, camera, b, nullptr, &provider);
            row.bodies = r.stats().bodyCount;
            row.capSkipped = r.stats().capSkippedAnimals;
            row.poseSolves = r.stats().poseSolves;
            row.queries = r.stats().groundQueries;
            row.terrainContacts = r.stats().terrainContacts;
            row.contactChanges = r.stats().contactChanges;
            row.cacheEntries = r.poseCacheEntryCount();
            row.cacheCapBytes = r.bodyCacheCapacityBytes();
        }, 2, 25);
        renderer.build(snap, profiles, viewProj, camera, bodies, nullptr,
                       &provider);
        row.cachedUs = medianUs([&]() {
            renderer.build(snap, profiles, viewProj, camera, bodies, nullptr,
                           &provider);
        }, 5, 50);
        row.fastReuses = renderer.stats().cacheFastPathReuses;
        row.poseReuses = renderer.stats().cachePoseHashReuses;
        row.invalidations = renderer.stats().cacheInvalidations;
        return row;
    };

    std::vector<SceneRow> scenes;
    {
        std::vector<WildlifeRenderAnimal> animals;
        for (std::size_t si = 0; si < profiles.size(); ++si) {
            WildlifeRenderAnimal a = makeAnimal(
                0x4000ull + si, static_cast<std::uint32_t>(si),
                WildlifeBehavior::Walking, profiles[si].walkSpeedMps, 0.2f);
            setPatch(a, provider, static_cast<int>(si % 6u));
            animals.push_back(a);
        }
        scenes.push_back(runScene("13-species overview walk", animals));
    }
    {
        std::vector<WildlifeRenderAnimal> animals;
        for (std::size_t si = 0; si < profiles.size(); ++si) {
            for (int rep = 0; rep < 2; ++rep) {
                const int patch = static_cast<int>((si + rep) % 6u);
                WildlifeRenderAnimal a = makeAnimal(
                    0x5000ull + si * 4u + rep, static_cast<std::uint32_t>(si),
                    WildlifeBehavior::Walking, profiles[si].walkSpeedMps,
                    0.2f + 2.5f * rep);
                setPatch(a, provider, patch);
                animals.push_back(a);
            }
        }
        scenes.push_back(runScene("repeated 26 (2/species)", animals));
    }
    {
        std::vector<WildlifeRenderAnimal> animals;
        for (std::size_t si = 0; si < profiles.size(); ++si) {
            for (int rep = 0; rep < 8; ++rep) {
                const int patch = static_cast<int>((si + rep) % 6u);
                WildlifeRenderAnimal a = makeAnimal(
                    0x6000ull + si * 4u + rep, static_cast<std::uint32_t>(si),
                    WildlifeBehavior::Walking, profiles[si].walkSpeedMps,
                    0.2f + 0.7f * rep);
                setPatch(a, provider, patch);
                a.position.x += static_cast<float>(rep / 6) * 0.2f;
                animals.push_back(a);
            }
        }
        scenes.push_back(runScene("repeated 104 (8/species)", animals));
    }
    auto hedgehogScene = [&](int count, const char* name) {
        const std::size_t hi = wildlifeSpeciesIndexById("hedgehog");
        std::vector<WildlifeRenderAnimal> animals;
        for (int i = 0; i < count; ++i) {
            const int patch = i % 6;
            WildlifeRenderAnimal a = makeAnimal(
                0x7000ull + static_cast<std::uint64_t>(i),
                static_cast<std::uint32_t>(hi), WildlifeBehavior::Walking,
                profiles[hi].walkSpeedMps, static_cast<float>(i) * 0.3f);
            setPatch(a, provider, patch);
            a.position.x += static_cast<float>(i / 6) * 0.2f;
            animals.push_back(a);
        }
        scenes.push_back(runScene(name, animals));
    };
    hedgehogScene(22, "hedgehog-heavy 22");
    hedgehogScene(23, "hedgehog-heavy 23");

    // Write JSON.
    std::ofstream out(outPath);
    if (!out) {
        std::cerr << "cannot write " << outPath << std::endl;
        return 1;
    }
    out.precision(6);
    out << "{\n";
    out << "  \"schema\": \"wildlife-anatomy-biomechanics-task05-measurements-v1\",\n";
    out << "  \"sizes\": {\"dynamicSdfBodyGpuBytes\": " << sizeof(DynamicSdfBodyGpu)
        << ", \"poseBytes\": " << sizeof(WildlifeArticulatedPose)
        << ", \"inputBytes\": " << sizeof(WildlifePoseInput)
        << ", \"dynamicSdfMaxBodies\": " << kDynamicSdfMaxBodies
        << ", \"dynamicSdfMaxPlanes\": " << kDynamicSdfMaxPlanes << "},\n";
    out << "  \"terrainQuery\": {\"provider\": \"analytic_patches\", \"sampleHeight\": "
        << qFlat.position.y << ", \"nanosecondsPerQuery\": "
        << queryLatencyNs << "},\n";
    out << "  \"species\": [\n";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        out << "    {\"id\": \"" << jsonEscape(r.id) << "\""
            << ", \"nearBodies\": " << r.nearCount
            << ", \"midBodies\": " << r.midCount
            << ", \"farBodies\": " << r.farCount
            << ", \"planarWalkPoseUs\": " << r.planPoseUs
            << ", \"terrainWalkPoseUs\": " << r.terrainPoseUs
            << ", \"terrainFastPoseUs\": " << r.fastPoseUs
            << ", \"terrainFlightPoseUs\": " << r.flightPoseUs
            << ", \"coldBuildUs\": " << r.coldUs
            << ", \"warmBuildUs\": " << r.warmUs
            << ", \"midBuildUs\": " << r.midUs
            << ", \"farBuildUs\": " << r.farUs
            << ", \"nearQueries\": " << r.nearQueries
            << ", \"midQueries\": " << r.midQueries
            << ", \"farQueries\": " << r.farQueries
            << ", \"terrainContacts\": " << r.terrainContacts
            << ", \"planarContacts\": " << r.planarContacts << "}"
            << (i + 1 < rows.size() ? "," : "") << "\n";
    }
    out << "  ],\n  \"scenes\": [\n";
    for (std::size_t i = 0; i < scenes.size(); ++i) {
        const auto& s = scenes[i];
        out << "    {\"name\": \"" << jsonEscape(s.name) << "\""
            << ", \"animals\": " << s.animals
            << ", \"bodies\": " << s.bodies
            << ", \"capSkipped\": " << s.capSkipped
            << ", \"poseSolves\": " << s.poseSolves
            << ", \"queries\": " << s.queries
            << ", \"terrainContacts\": " << s.terrainContacts
            << ", \"contactChanges\": " << s.contactChanges
            << ", \"cacheEntries\": " << s.cacheEntries
            << ", \"cacheCapacityBytes\": " << s.cacheCapBytes
            << ", \"freshUs\": " << s.freshUs
            << ", \"cachedUs\": " << s.cachedUs
            << ", \"fastReuses\": " << s.fastReuses
            << ", \"poseReuses\": " << s.poseReuses
            << ", \"invalidations\": " << s.invalidations << "}"
            << (i + 1 < scenes.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    std::cout << "wrote " << outPath << std::endl;
    return 0;
}
