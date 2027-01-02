// Task 03 wildlife anatomy measurement utility: emits deterministic JSON with
// schema summaries, per-species/LOD primitive counts, bounds, bytes, worst-case
// occupancy and CPU build/cache timings (same overview protocol as Task 02).

#include <algorithm>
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

namespace {

std::string hexHash(std::uint64_t h) {
    std::ostringstream s;
    s << std::hex << std::setfill('0') << std::setw(16) << h;
    return s.str();
}

void writeVec(std::ostream& out, const glm::vec3& v) {
    out << "[" << v.x << "," << v.y << "," << v.z << "]";
}

WildlifeAnatomyBuildContext makeContext(const WildlifeSpeciesProfile& p,
                                        int lod) {
    WildlifeAnatomyBuildContext ctx;
    ctx.bodyLengthMeters = p.bodyLengthMeters;
    ctx.bodyHeightMeters = p.bodyHeightMeters;
    ctx.worldBase = glm::vec3(0.0f);
    ctx.worldRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    ctx.seed = 0x33445566u;
    ctx.palette = {{p.bodyColor, p.secondaryColor, p.accentColor}};
    ctx.lod = lod;
    return ctx;
}

WildlifeRenderAnimal makeAnimal(std::uint64_t id, std::uint32_t speciesIndex) {
    WildlifeRenderAnimal a;
    a.id = id;
    a.speciesIndex = speciesIndex;
    a.position = glm::vec2(0.0f);
    a.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    a.heading = glm::vec2(1.0f, 0.0f);
    a.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Idle);
    a.developmentalStage =
        static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
    a.scale = 1.0f;
    a.aggregateCount = 1u;
    a.aggregate = false;
    return a;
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

    struct SpeciesMeasure {
        std::string id;
        std::uint64_t contentHash = 0u;
        std::array<std::uint32_t, 3> count{{0u, 0u, 0u}};
        std::array<std::uint32_t, 3> ellipsoids{{0u, 0u, 0u}};
        std::array<std::uint32_t, 3> capsules{{0u, 0u, 0u}};
        std::array<std::array<std::uint32_t, 3>, 3> slots{};
        std::array<glm::vec3, 3> boundsMin{};
        std::array<glm::vec3, 3> boundsMax{};
        std::array<WildlifeAnatomyBuildStats, 3> stats{};
        double nearBuildUs = 0.0;
    };
    std::vector<SpeciesMeasure> measures;
    measures.reserve(profiles.size());
    std::uint32_t totalNear = 0u, totalMid = 0u, totalFar = 0u;

    constexpr int kTimeIterations = 300;
    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const WildlifeSpeciesProfile& p = profiles[si];
        const WildlifeSpeciesAnatomy anatomy =
            resolveWildlifeSpeciesAnatomy(p);
        SpeciesMeasure m;
        m.id = p.id;
        m.contentHash = anatomy.contentHash();
        for (int lod = 0; lod < 3; ++lod) {
            const WildlifeAnatomyBuildContext ctx = makeContext(p, lod);
            std::vector<DynamicSdfBodyGpu> bodies;
            WildlifeAnatomyBuilder::build(anatomy, ctx, bodies, &m.stats[lod]);
            m.count[lod] = static_cast<std::uint32_t>(bodies.size());
            m.ellipsoids[lod] = m.stats[lod].ellipsoids;
            m.capsules[lod] = m.stats[lod].capsules;
            m.slots[lod] = m.stats[lod].paletteSlots;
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
            if (lod == 0) totalNear += m.count[lod];
            if (lod == 1) totalMid += m.count[lod];
            if (lod == 2) totalFar += m.count[lod];
        }
        // Near builder timing (fresh vector each iteration; same context).
        {
            const WildlifeAnatomyBuildContext ctx = makeContext(p, 0);
            constexpr int kBuilderIterations = 120;
            std::vector<DynamicSdfBodyGpu> bodies;
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < kBuilderIterations; ++i)
                WildlifeAnatomyBuilder::build(anatomy, ctx, bodies,
                                              nullptr);
            const auto stop = std::chrono::steady_clock::now();
            m.nearBuildUs = std::chrono::duration<double, std::micro>(
                stop - start).count() /
                static_cast<double>(kBuilderIterations);
        }
        measures.push_back(m);
    }

    // Overview renderer timing matching Task 02's protocol (13 animals, one
    // per species, near LOD 1000/4000 m, renderQuality 2, 300 iterations).
    std::vector<WildlifeRenderAnimal> overviewAnimals;
    overviewAnimals.reserve(profiles.size());
    for (std::size_t si = 0; si < profiles.size(); ++si)
        overviewAnimals.push_back(makeAnimal(
            0xBA5E0001ull + static_cast<std::uint64_t>(si),
            static_cast<std::uint32_t>(si)));
    const auto overviewSnapshot = WildlifeRenderSnapshot::createDiagnostic(
        overviewAnimals, 2, 1000.0f, 4000.0f, 2048);
    const glm::vec3 cam(0.0f, 2.0f, 30.0f);
    const glm::vec3 target(0.0f, 0.3f, 0.0f);
    const glm::mat4 view = glm::lookAt(cam, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj = glm::perspective(
        glm::radians(35.0f), 16.0f / 9.0f, 0.01f, 200.0f);
    const glm::mat4 viewProj = proj * view;
    std::vector<DynamicSdfBodyGpu> overviewBodies;
    double freshUs = 0.0;
    double cachedUs = 0.0;
    WildlifeRenderer::Stats cachedStats;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kTimeIterations; ++i) {
            WildlifeRenderer renderer;
            renderer.build(overviewSnapshot, profiles, viewProj, cam,
                           overviewBodies);
        }
        const auto stop = std::chrono::steady_clock::now();
        freshUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kTimeIterations);
    }
    {
        WildlifeRenderer renderer;
        renderer.build(overviewSnapshot, profiles, viewProj, cam,
                       overviewBodies);
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kTimeIterations; ++i)
            renderer.build(overviewSnapshot, profiles, viewProj, cam,
                           overviewBodies);
        const auto stop = std::chrono::steady_clock::now();
        cachedUs = std::chrono::duration<double, std::micro>(
            stop - start).count() / static_cast<double>(kTimeIterations);
        cachedStats = renderer.stats();
    }

    out << "{\n";
    out << "  \"schema\": \"wildlife-anatomy-biomechanics-task03-measurements-v1\",\n";
    out << "  \"recordBytes\": " << sizeof(DynamicSdfBodyGpu) << ",\n";
    out << "  \"capacityBodies\": " << kDynamicSdfMaxBodies << ",\n";
    out << "  \"capacityBytes\": " << kDynamicSdfMaxBodies *
           sizeof(DynamicSdfBodyGpu) << ",\n";
    out << "  \"sizeofSpeciesAnatomy\": " << sizeof(WildlifeSpeciesAnatomy)
        << ",\n";
    out << "  \"speciesCount\": " << profiles.size() << ",\n";
    out << "  \"species\": [\n";
    for (std::size_t si = 0; si < measures.size(); ++si) {
        const SpeciesMeasure& m = measures[si];
        const WildlifeSpeciesAnatomy& a =
            *defaultWildlifeSpeciesAnatomyById(m.id.c_str());
        out << "    {\"index\": " << si << ", \"id\": \"" << m.id
            << "\", \"contentHash\": \"" << hexHash(m.contentHash)
            << "\", \"summary\": {\"torsoParts\": "
            << static_cast<unsigned>(a.torsoPartCount)
            << ", \"headParts\": " << static_cast<unsigned>(a.headPartCount)
            << ", \"limbPairs\": " << static_cast<unsigned>(a.limbPairCount)
            << ", \"wingPairs\": " << static_cast<unsigned>(a.wingPairCount)
            << ", \"antlerTines\": " << static_cast<unsigned>(a.antlers.tineCount)
            << ", \"spineNear\": " << static_cast<unsigned>(a.spines.countNear)
            << ", \"spineMid\": " << static_cast<unsigned>(a.spines.countMid)
            << ", \"spineFar\": " << static_cast<unsigned>(a.spines.countFar)
            << ", \"insectStripesNear\": "
            << static_cast<unsigned>(a.insect.stripeCountNear)
            << ", \"hasBeak\": " << (a.beak.enabled ? "true" : "false")
            << ", \"hasTusks\": " << (a.tusks.enabled ? "true" : "false")
            << ", \"hasSpines\": " << (a.spines.enabled ? "true" : "false")
            << ", \"hasInsectBody\": " << (a.insect.enabled ? "true" : "false")
            << ", \"nearBuildUs\": " << m.nearBuildUs << "}, \"lods\": [\n";
        for (int lod = 0; lod < 3; ++lod) {
            const WildlifeAnatomyBuildStats& st = m.stats[lod];
            out << "      {\"lod\": " << lod << ", \"name\": \""
                << (lod == 0 ? "near" : (lod == 1 ? "mid" : "far"))
                << "\", \"total\": " << m.count[lod]
                << ", \"ellipsoids\": " << m.ellipsoids[lod]
                << ", \"capsules\": " << m.capsules[lod]
                << ", \"bytes\": " << m.count[lod] *
                       sizeof(DynamicSdfBodyGpu)
                << ", \"boundsMin\": ";
            writeVec(out, m.boundsMin[lod]);
            out << ", \"boundsMax\": ";
            writeVec(out, m.boundsMax[lod]);
            out << ", \"paletteSlots\": [" << m.slots[lod][0] << ","
                << m.slots[lod][1] << "," << m.slots[lod][2] << "]"
                << ", \"categories\": {\"torso\": " << st.torso
                << ", \"neck\": " << st.neck << ", \"head\": " << st.head
                << ", \"muzzle\": " << st.muzzle << ", \"beak\": " << st.beak
                << ", \"jaw\": " << st.jaw << ", \"eyes\": " << st.eyes
                << ", \"ears\": " << st.ears << ", \"antennae\": " << st.antennae
                << ", \"tusks\": " << st.tusks << ", \"antlers\": " << st.antlers
                << ", \"horns\": " << st.horns
                << ", \"limbSegments\": " << st.limbSegments
                << ", \"feet\": " << st.feet << ", \"wings\": " << st.wings
                << ", \"wingFeathers\": " << st.wingFeathers
                << ", \"tail\": " << st.tail
                << ", \"tailFeathers\": " << st.tailFeathers
                << ", \"spines\": " << st.spines
                << ", \"insect\": " << st.insect << "}}"
                << (lod < 2 ? "," : "") << "\n";
        }
        out << "    ]}" << (si + 1 < measures.size() ? "," : "") << "\n";
    }
    out << "  ],\n";
    const std::uint32_t maxNear = std::max_element(
        measures.begin(), measures.end(),
        [](const SpeciesMeasure& a, const SpeciesMeasure& b) {
            return a.count[0] < b.count[0];
        })->count[0];
    out << "  \"overview\": {\"animals\": " << profiles.size()
        << ", \"nearBodies\": " << totalNear
        << ", \"midBodies\": " << totalMid
        << ", \"farBodies\": " << totalFar
        << ", \"nearBytes\": " << totalNear * sizeof(DynamicSdfBodyGpu)
        << ", \"midBytes\": " << totalMid * sizeof(DynamicSdfBodyGpu)
        << ", \"farBytes\": " << totalFar * sizeof(DynamicSdfBodyGpu)
        << ", \"nearCapacityFraction\": "
        << static_cast<double>(totalNear) / kDynamicSdfMaxBodies
        << ", \"freshBuildBodies\": " << cachedStats.bodyCount
        << ", \"cachedStats\": {\"visible\": " << cachedStats.visibleAnimals
        << ", \"updated\": " << cachedStats.updatedAnimals
        << ", \"reused\": " << cachedStats.reusedAnimals
        << ", \"near\": " << cachedStats.nearLodAnimals << "}},\n";
    out << "  \"occupancy\": {\"maxNearPrimitivesPerAnimal\": " << maxNear
        << ", \"minNearAnimalsWithin2048\": "
        << (kDynamicSdfMaxBodies / maxNear)
        << ", \"nearAnimalsWithin2048BySpecies\": [";
    for (std::size_t si = 0; si < measures.size(); ++si)
        out << (kDynamicSdfMaxBodies / std::max(1u, measures[si].count[0]))
            << (si + 1 < measures.size() ? ", " : "");
    out << "]},\n";
    out << "  \"timing\": {\"iterations\": " << kTimeIterations
        << ", \"overviewAnimals\": " << profiles.size()
        << ", \"overviewBodies\": " << totalNear
        << ", \"freshBuildUsPerFrame\": " << freshUs
        << ", \"cachedBuildUsPerFrame\": " << cachedUs
        << ", \"recordWriteBytesPerFrame\": "
        << totalNear * sizeof(DynamicSdfBodyGpu) << "},\n";
    out << "  \"gpuCompatibility\": {\"dynamicSdfBodyGpuBytes\": "
        << sizeof(DynamicSdfBodyGpu)
        << ", \"primitiveTypes\": [8, 9], \"paletteStyle\": 63"
        << ", \"paletteSlots\": 3},\n";
    out << "  \"profiles\": [\n";
    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const WildlifeSpeciesProfile& p = profiles[si];
        out << "    {\"index\": " << si << ", \"id\": \"" << p.id
            << "\", \"category\": " << static_cast<int>(p.category)
            << ", \"bodyLengthMeters\": " << p.bodyLengthMeters
            << ", \"bodyHeightMeters\": " << p.bodyHeightMeters
            << ", \"bodyMassKg\": " << p.bodyMassKg
            << ", \"canFly\": " << (p.canFly ? "true" : "false")
            << ", \"hasWings\": " << (p.hasWings ? "true" : "false")
            << ", \"hasTail\": " << (p.hasTail ? "true" : "false")
            << ", \"hasEars\": " << (p.hasEars ? "true" : "false")
            << ", \"hasAntlers\": " << (p.hasAntlers ? "true" : "false")
            << ", \"hasHorns\": " << (p.hasHorns ? "true" : "false")
            << ", \"bodyMaterialStyle\": "
            << static_cast<int>(p.bodyMaterialStyle)
            << ", \"secondaryMaterialStyle\": "
            << static_cast<int>(p.secondaryMaterialStyle)
            << ", \"accentMaterialStyle\": "
            << static_cast<int>(p.accentMaterialStyle)
            << ", \"bodyColor\": ";
        writeVec(out, p.bodyColor);
        out << ", \"secondaryColor\": ";
        writeVec(out, p.secondaryColor);
        out << ", \"accentColor\": ";
        writeVec(out, p.accentColor);
        out << "}" << (si + 1 < profiles.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    return 0;
}
