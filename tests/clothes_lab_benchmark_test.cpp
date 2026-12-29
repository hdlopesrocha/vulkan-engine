// Reproducible CPU benchmark for Clothes Lab scenarios A-E. Prints one JSON
// document to stdout. GPU/rendering timings are intentionally not fabricated
// here; the companion script captures GPU runs separately when the shared
// build/GPU lock is available.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/ClothesLabController.hpp"
#include "src/app/controllers/ClothesLabRenderPacker.hpp"
#include "src/core/clothing/ClothesLabProfile.hpp"
#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentDetailLod.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/OutfitDefinition.hpp"
#include "src/core/clothing/OutfitLibrary.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"
#include "src/world/characters/CharacterGait.hpp"
#include "src/core/character/PosePreset.hpp"

using Clock = std::chrono::steady_clock;

static double elapsedMs(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static std::string jsonString(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        if (c == '\n') { out += "\\n"; continue; }
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

struct ScenarioMetrics {
    std::string key;
    std::string label;
    uint32_t garments = 0;
    uint32_t fitBuilds = 0;
    uint32_t fitReuse = 0;
    uint32_t primitiveCount = 0;
    uint32_t garmentBodies = 0;
    uint32_t fabricRecords = 0;
    uint32_t wordCount = 0;
    uint32_t garmentBodyBytes = 0;
    uint32_t wordBytes = 0;
    uint32_t totalBytes = 0;
    double fitMs = 0.0;
    double deformMeanMs = 0.0;
    double deformP95Ms = 0.0;
    double packMeanMs = 0.0;
    double validateMs = 0.0;
    uint32_t validationErrors = 0;
    uint32_t validationWarnings = 0;
    uint64_t composedFrames = 0;
};

static void equipGarments(OutfitRuntime& runtime,
                          const std::vector<std::string>& ids,
                          std::string* error) {
    for (const std::string& id : ids) {
        if (!runtime.equip(id, "", nullptr, true, error)) {
            std::cerr << "benchmark equip failed: " << id << " " << *error << "\n";
        }
    }
}

static ScenarioMetrics runScenario(const std::string& key,
                                   const std::string& label,
                                   const GarmentCatalogue& catalogue,
                                   const GarmentFabricLibrary& fabrics,
                                   const std::vector<std::string>& garmentIds,
                                   const GarmentBodyMeasurements& body,
                                   const CharacterSkeleton& skeleton,
                                   const std::vector<SkeletonPose>& poses,
                                   GarmentDetailLod lod = GarmentDetailLod::Close) {
    ScenarioMetrics metrics;
    metrics.key = key;
    metrics.label = label;
    std::string error;
    OutfitRuntime runtime(catalogue, fabrics);
    runtime.setBody(body);
    runtime.setDetailLod(lod, &error);
    equipGarments(runtime, garmentIds, &error);

    // Fresh fit timing (3 repeats, fresh runtime each time to avoid cache).
    std::vector<double> fitTimes;
    for (int rep = 0; rep < 3; ++rep) {
        OutfitRuntime timed(catalogue, fabrics);
        timed.setBody(body);
        timed.setDetailLod(lod, &error);
        equipGarments(timed, garmentIds, &error);
        const auto t0 = Clock::now();
        timed.fitAll(&error);
        fitTimes.push_back(elapsedMs(t0));
    }
    std::sort(fitTimes.begin(), fitTimes.end());
    metrics.fitMs = fitTimes[fitTimes.size() / 2];

    const auto fitStart = Clock::now();
    runtime.fitAll(&error);
    (void)fitStart;
    metrics.garments = static_cast<uint32_t>(runtime.instances().size());
    metrics.fitBuilds = runtime.fitBuildCount();
    metrics.fitReuse = runtime.fitReuseCount();

    // Deformation over walking/pose sequence.
    std::vector<double> deformTimes;
    if (!poses.empty()) {
        runtime.fitAll(&error);
        for (const SkeletonPose& pose : poses) {
            const auto t0 = Clock::now();
            runtime.deformOutfit(skeleton, pose, &error);
            deformTimes.push_back(elapsedMs(t0));
        }
    }
    if (!deformTimes.empty()) {
        double sum = 0.0;
        for (double t : deformTimes) sum += t;
        metrics.deformMeanMs = sum / static_cast<double>(deformTimes.size());
        std::vector<double> sorted = deformTimes;
        std::sort(sorted.begin(), sorted.end());
        metrics.deformP95Ms = sorted[std::min<size_t>(
            sorted.size() - 1u, static_cast<size_t>(sorted.size() * 0.95))];
    }

    // Render packing memory/timing with an empty base stream to isolate
    // garment contribution (base character stream unchanged).
    const std::vector<GarmentRenderLayer> layers = {
        GarmentRenderLayer{&runtime, runtime.layerOrder(), false}};
    std::vector<DynamicSdfBodyGpu> outBodies;
    std::vector<glm::vec4> outWords;
    ClothesLabRenderStats stats;
    const int packReps = 10;
    const auto packStart = Clock::now();
    for (int i = 0; i < packReps; ++i) {
        ClothesLabRenderPacker::pack(layers, {}, {}, outBodies, outWords,
                                     &stats, &error);
    }
    metrics.packMeanMs = elapsedMs(packStart) / static_cast<double>(packReps);
    metrics.primitiveCount = stats.primitiveCount;
    metrics.garmentBodies = stats.garmentBodyCount;
    metrics.fabricRecords = stats.fabricRecordCount;
    metrics.wordCount = stats.wordCount;
    metrics.garmentBodyBytes = stats.garmentBodyBytes;
    metrics.wordBytes = stats.wordBytes;
    metrics.totalBytes = stats.garmentBodyBytes + stats.wordBytes;

    // Validation timing and diagnostics.
    const auto validateStart = Clock::now();
    OutfitValidationReport report = runtime.validate();
    metrics.validateMs = elapsedMs(validateStart);
    metrics.validationErrors =
        static_cast<uint32_t>(report.errorCount());
    metrics.validationWarnings =
        static_cast<uint32_t>(report.warningCount());
    metrics.composedFrames = deformTimes.size();
    return metrics;
}

int main() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    GarmentFabricLibrary fabrics = GarmentFabricLibrary::createBuiltin();
    OutfitLibrary outfitLibrary = OutfitLibrary::createBuiltin();
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    proportions.sanitize();
    GarmentBodyMeasurements body =
        GarmentBodyMeasurements::fromRestPose(skeleton, proportions);
    std::string error;

    // 30-frame in-place walking pose sequence (1 s at 30 FPS) for animated
    // scenario timing.
    std::vector<SkeletonPose> walkPoses;
    for (int i = 0; i < 30; ++i) {
        SkeletonPose pose;
        CharacterGaitParameters gait;
        CharacterGait::evaluate(skeleton, gait, static_cast<float>(i) / 30.0f,
                                pose);
        pose.rootPosition.z = 0.0f;
        walkPoses.push_back(pose);
    }

    ScenarioMetrics basic = runScenario(
        "A_basic", "T-shirt, jeans, low sneakers", catalogue, fabrics,
        {"garment.top.tshirt.crew", "garment.bottom.jeans.regular",
         "garment.foot.sneaker.low"}, body, skeleton, walkPoses);
    std::vector<std::string> layeredIds;
    if (const OutfitDefinition* winter = outfitLibrary.find("outfit.winter")) {
        for (const GarmentInstanceConfig& cfg : winter->instances)
            layeredIds.push_back(cfg.garmentId);
    }
    ScenarioMetrics layered = runScenario(
        "B_layered", "Shirt, sweater, winter coat, trousers, boots, scarf",
        catalogue, fabrics, layeredIds, body, skeleton, walkPoses);
    std::vector<std::string> detailedIds = {
        "garment.top.shirt.classic", "garment.top.jacket.denim",
        "garment.top.jacket.leather", "garment.bottom.trousers.cargo",
        "garment.foot.boot.ankle", "garment.acc.scarf.wrap",
        "garment.acc.cap.baseball", "garment.acc.glove.classic"};
    ScenarioMetrics detailed = runScenario(
        "C_detailed", "Denim + leather jacket, cargo, boots, accessories",
        catalogue, fabrics, detailedIds, body, skeleton, walkPoses);
    ScenarioMetrics detailedDistant = runScenario(
        "C_detailed_distant", "Detailed outfit at Distant detail LOD",
        catalogue, fabrics, detailedIds, body, skeleton, walkPoses,
        GarmentDetailLod::Distant);

    // D: Animated comparison (optimized deform vs forced per-frame fitAll
    // baseline mimicking the pre-optimization dependency path).
    OutfitRuntime animRuntime(catalogue, fabrics);
    animRuntime.setBody(body);
    equipGarments(animRuntime, detailedIds, &error);
    animRuntime.fitAll(&error);
    const uint32_t animFitBuildsBefore = animRuntime.fitBuildCount();
    std::vector<double> optimizedTimes;
    for (const SkeletonPose& pose : walkPoses) {
        const auto t0 = Clock::now();
        animRuntime.deformOutfit(skeleton, pose, &error);
        optimizedTimes.push_back(elapsedMs(t0));
    }
    const uint32_t animFitBuildsAfter = animRuntime.fitBuildCount();
    OutfitRuntime forcedRuntime(catalogue, fabrics);
    forcedRuntime.setBody(body);
    equipGarments(forcedRuntime, detailedIds, &error);
    forcedRuntime.fitAll(&error);
    std::vector<double> forcedTimes;
    for (const SkeletonPose& pose : walkPoses) {
        const auto t0 = Clock::now();
        forcedRuntime.fitAll(&error);
        forcedRuntime.deformOutfit(skeleton, pose, &error);
        forcedTimes.push_back(elapsedMs(t0));
    }
    auto meanOf = [](const std::vector<double>& v) {
        double s = 0.0;
        for (double x : v) s += x;
        return v.empty() ? 0.0 : s / static_cast<double>(v.size());
    };
    const double optimizedMean = meanOf(optimizedTimes);
    const double forcedMean = meanOf(forcedTimes);
    // Same-pose repeated update timing (deformer skip path).
    OutfitRuntime sameRuntime(catalogue, fabrics);
    sameRuntime.setBody(body);
    equipGarments(sameRuntime, detailedIds, &error);
    sameRuntime.fitAll(&error);
    SkeletonPose staticPose;
    PosePresetCatalogue::apply(PosePreset::Neutral, staticPose);
    sameRuntime.deformOutfit(skeleton, staticPose, &error);
    const auto sameStart = Clock::now();
    for (int i = 0; i < 30; ++i)
        sameRuntime.deformOutfit(skeleton, staticPose, &error);
    const double samePoseMean = elapsedMs(sameStart) / 30.0;

    // E: Catalogue browsing/filtering/preview/equip UI controller timing.
    ClothesLabController controller;
    controller.configure("outfit.casual", "", &error);
    const auto filterStart = Clock::now();
    const int filterQueries = 600;
    for (int i = 0; i < filterQueries; ++i) {
        switch (i % 5) {
            case 0:
                controller.setCategoryFilter(i % 4);
                break;
            case 1:
                controller.setSearchText(i % 2 ? "shirt" : "jacket");
                break;
            case 2:
                controller.setFitFilter(i % 4);
                break;
            case 3:
                controller.setMaterialFilter(i % 2 ? "cotton" : "leather");
                break;
            default:
                controller.clearFilters();
                break;
        }
        (void)controller.visibleEntries();
    }
    const double filterTotalMs = elapsedMs(filterStart);
    controller.clearFilters();
    const std::vector<std::string> previewIds = {
        "garment.top.shirt.classic", "garment.top.hoodie.pullover",
        "garment.top.jacket.denim", "garment.top.coat.winter",
        "garment.bottom.trousers.cargo"};
    std::vector<double> previewTimes;
    for (const std::string& id : previewIds) {
        controller.selectCatalogueEntry(id);
        const auto t0 = Clock::now();
        controller.previewSelected(&error);
        previewTimes.push_back(elapsedMs(t0));
        controller.clearPreview();
    }
    std::vector<double> equipTimes;
    for (int i = 0; i < 10; ++i) {
        const std::string id = previewIds[static_cast<size_t>(i) % previewIds.size()];
        controller.selectCatalogueEntry(id);
        const auto t0 = Clock::now();
        controller.equipSelected(true, &error);
        equipTimes.push_back(elapsedMs(t0));
        if (!controller.selectedInstanceId().empty())
            controller.removeSelectedInstance();
    }

    // Material update independent of geometry.
    OutfitRuntime matRuntime(catalogue, fabrics);
    matRuntime.setBody(body);
    equipGarments(matRuntime, detailedIds, &error);
    matRuntime.fitAll(&error);
    const uint32_t matFitBefore = matRuntime.fitBuildCount();
    const uint32_t matBuildBefore = matRuntime.materialBuildCount();
    std::vector<double> materialTimes;
    for (int i = 0; i < 50; ++i) {
        const float f = 0.2f + 0.6f * static_cast<float>(i % 7) / 6.0f;
        const auto t0 = Clock::now();
        matRuntime.setMaterialColor("garment.top.jacket.denim", "body",
                                    glm::vec3(f, 0.3f, 0.55f), &error);
        matRuntime.deformOutfit(skeleton, staticPose, &error);
        materialTimes.push_back(elapsedMs(t0));
    }
    const double materialMeanMs = meanOf(materialTimes);
    const uint32_t matFitAfter = matRuntime.fitBuildCount();
    const uint32_t matBuildAfter = matRuntime.materialBuildCount();

    // SDF evaluation CPU timing on detailed jacket template.
    const GarmentDefinition& denimDef =
        catalogue.find("garment.top.jacket.denim")->definition;
    GarmentFitParameters denimFit =
        GarmentBodyFitter::resolveFit(denimDef, GarmentFitProfile::Regular);
    GarmentGeometryTemplate denimClose =
        GarmentGeometryTemplate{};
    GarmentGeometryTemplate denimNormal =
        GarmentGeometryTemplate{};
    GarmentGeometryTemplate denimDistant =
        GarmentGeometryTemplate{};
    const auto buildCloseStart = Clock::now();
    denimClose = GarmentGeometryBuilder::buildAtDetailLod(
        denimDef, body, denimFit, GarmentDetailLod::Close, &error);
    const double buildCloseMs = elapsedMs(buildCloseStart);
    const auto buildNormalStart = Clock::now();
    denimNormal = GarmentGeometryBuilder::buildAtDetailLod(
        denimDef, body, denimFit, GarmentDetailLod::Normal, &error);
    const double buildNormalMs = elapsedMs(buildNormalStart);
    const auto buildDistantStart = Clock::now();
    denimDistant = GarmentGeometryBuilder::buildAtDetailLod(
        denimDef, body, denimFit, GarmentDetailLod::Distant, &error);
    const double buildDistantMs = elapsedMs(buildDistantStart);
    CharacterSdfQueryStats sdfStats;
    const auto sdfStart = Clock::now();
    int sdfSamples = 0;
    const glm::vec3 span = denimClose.boundsMax - denimClose.boundsMin;
    float sdfChecksum = 0.0f;
    for (int ix = 0; ix < 15; ++ix) {
        for (int iy = 0; iy < 15; ++iy) {
            for (int iz = 0; iz < 9; ++iz) {
                const glm::vec3 p = denimClose.boundsMin +
                    glm::vec3((static_cast<float>(ix) + 0.5f) / 15.0f * span.x,
                              (static_cast<float>(iy) + 0.5f) / 15.0f * span.y,
                              (static_cast<float>(iz) + 0.5f) / 9.0f * span.z);
                sdfChecksum += denimClose.evaluate(p, &sdfStats);
                ++sdfSamples;
            }
        }
    }
    const double sdfMs = elapsedMs(sdfStart);
    const double sdfAvgGroups =
        sdfSamples > 0 ? static_cast<double>(sdfStats.groupsEvaluated) /
                             static_cast<double>(sdfSamples)
                       : 0.0;
    const double sdfAvgPrims =
        sdfSamples > 0 ? static_cast<double>(sdfStats.primitivesEvaluated) /
                             static_cast<double>(sdfSamples)
                       : 0.0;

    // Serialization timing/bytes.
    OutfitDefinition serializedOutfit =
        matRuntime.toOutfitDefinition("outfit.benchmark", "Benchmark Outfit");
    const std::string serialized = serializedOutfit.serialize();
    const auto serializeStart = Clock::now();
    for (int i = 0; i < 50; ++i) {
        const std::string s = serializedOutfit.serialize();
        OutfitDefinition parsed;
        parsed.deserialize(s, &error);
    }
    const double serializeMeanMs = elapsedMs(serializeStart) / 50.0;

    // Emit one JSON document.
    std::cout << std::fixed << std::setprecision(4);
    auto emitScenario = [&](const ScenarioMetrics& m, bool comma) {
        std::cout << "    {\n"
                  << "      \"key\": " << jsonString(m.key) << ",\n"
                  << "      \"label\": " << jsonString(m.label) << ",\n"
                  << "      \"garments\": " << m.garments << ",\n"
                  << "      \"fitMs\": " << m.fitMs << ",\n"
                  << "      \"fitBuilds\": " << m.fitBuilds << ",\n"
                  << "      \"fitReuse\": " << m.fitReuse << ",\n"
                  << "      \"primitiveCount\": " << m.primitiveCount << ",\n"
                  << "      \"garmentBodies\": " << m.garmentBodies << ",\n"
                  << "      \"fabricRecords\": " << m.fabricRecords << ",\n"
                  << "      \"wordCount\": " << m.wordCount << ",\n"
                  << "      \"garmentBodyBytes\": " << m.garmentBodyBytes << ",\n"
                  << "      \"wordBytes\": " << m.wordBytes << ",\n"
                  << "      \"totalGarmentBytes\": " << m.totalBytes << ",\n"
                  << "      \"packMeanMs\": " << m.packMeanMs << ",\n"
                  << "      \"deformMeanMs\": " << m.deformMeanMs << ",\n"
                  << "      \"deformP95Ms\": " << m.deformP95Ms << ",\n"
                  << "      \"validateMs\": " << m.validateMs << ",\n"
                  << "      \"validationErrors\": " << m.validationErrors << ",\n"
                  << "      \"validationWarnings\": " << m.validationWarnings << "\n"
                  << "    }" << (comma ? "," : "") << "\n";
    };
    std::cout << "{\n"
              << "  \"format\": \"clothes-lab-cpu-benchmark\",\n"
              << "  \"version\": 1,\n"
              << "  \"status\": \"ok\",\n"
              << "  \"notes\": \"CPU-only measurements in milliseconds; GPU rendering/ray-march measurements are not included and must be captured separately under the build/GPU lock.\",\n"
              << "  \"scenarios\": [\n";
    emitScenario(basic, true);
    emitScenario(layered, true);
    emitScenario(detailed, true);
    emitScenario(detailedDistant, false);
    std::cout << "  ],\n"
              << "  \"animated\": {\n"
              << "    \"frames\": " << walkPoses.size() << ",\n"
              << "    \"optimizedDeformMeanMs\": " << optimizedMean << ",\n"
              << "    \"forcedPerFrameFitDeformMeanMs\": " << forcedMean << ",\n"
              << "    \"speedupRatio\": "
              << (optimizedMean > 1.0e-9 ? forcedMean / optimizedMean : 0.0)
              << ",\n"
              << "    \"samePoseDeformMeanMs\": " << samePoseMean << ",\n"
              << "    \"fitBuildsBefore\": " << animFitBuildsBefore << ",\n"
              << "    \"fitBuildsAfter\": " << animFitBuildsAfter << "\n"
              << "  },\n"
              << "  \"catalogue\": {\n"
              << "    \"registeredEntries\": " << controller.catalogue().size() << ",\n"
              << "    \"filterQueries\": " << filterQueries << ",\n"
              << "    \"filterTotalMs\": " << filterTotalMs << ",\n"
              << "    \"filterMeanUs\": "
              << (filterTotalMs * 1000.0 / static_cast<double>(filterQueries))
              << ",\n"
              << "    \"previewMeanMs\": " << meanOf(previewTimes) << ",\n"
              << "    \"equipRemoveMeanMs\": " << meanOf(equipTimes) << ",\n"
              << "    \"profilerTotalMs\": " << controller.profiler().totalMs()
              << ",\n"
              << "    \"profilerCalls\": " << controller.profiler().totalCalls() << "\n"
              << "  },\n"
              << "  \"materials\": {\n"
              << "    \"edits\": 50,\n"
              << "    \"meanMs\": " << materialMeanMs << ",\n"
              << "    \"fitBuildsBefore\": " << matFitBefore << ",\n"
              << "    \"fitBuildsAfter\": " << matFitAfter << ",\n"
              << "    \"materialBuildsBefore\": " << matBuildBefore << ",\n"
              << "    \"materialBuildsAfter\": " << matBuildAfter << "\n"
              << "  },\n"
              << "  \"details\": {\n"
              << "    \"denimClosePrimitives\": " << denimClose.primitives.size() << ",\n"
              << "    \"denimNormalPrimitives\": " << denimNormal.primitives.size() << ",\n"
              << "    \"denimDistantPrimitives\": " << denimDistant.primitives.size() << ",\n"
              << "    \"buildCloseMs\": " << buildCloseMs << ",\n"
              << "    \"buildNormalMs\": " << buildNormalMs << ",\n"
              << "    \"buildDistantMs\": " << buildDistantMs << "\n"
              << "  },\n"
              << "  \"sdf\": {\n"
              << "    \"samples\": " << sdfSamples << ",\n"
              << "    \"totalMs\": " << sdfMs << ",\n"
              << "    \"meanUsPerEval\": "
              << (sdfSamples > 0 ? sdfMs * 1000.0 / sdfSamples : 0.0) << ",\n"
              << "    \"averageGroupsEvaluated\": " << sdfAvgGroups << ",\n"
              << "    \"averagePrimitivesEvaluated\": " << sdfAvgPrims << ",\n"
              << "    \"checksum\": " << sdfChecksum << "\n"
              << "  },\n"
              << "  \"serialization\": {\n"
              << "    \"outfitBytes\": " << serialized.size() << ",\n"
              << "    \"meanMs\": " << serializeMeanMs << "\n"
              << "  }\n"
              << "}\n";
    return 0;
}
