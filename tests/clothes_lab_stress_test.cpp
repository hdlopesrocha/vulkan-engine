// CPU stress and regression validation for Clothes Lab fitting, deformation,
// layered outfits, profiling, detail LOD and update dependency invariants.
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/ClothesLabController.hpp"
#include "src/core/clothing/ClothesLabProfile.hpp"
#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/geometry/clothing/GarmentDeformer.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"
#include "src/world/characters/CharacterGait.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static bool allFinite(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static bool templateFinite(const GarmentGeometryTemplate& tpl) {
    if (!tpl.valid() || !allFinite(tpl.boundsMin) || !allFinite(tpl.boundsMax))
        return false;
    if (tpl.boundsMax.x <= tpl.boundsMin.x ||
        tpl.boundsMax.y <= tpl.boundsMin.y ||
        tpl.boundsMax.z <= tpl.boundsMin.z)
        return false;
    for (const CharacterPrimitive& p : tpl.primitives) {
        if (!allFinite(p.center) || !allFinite(p.radii) ||
            !std::isfinite(p.rotation.w) || !std::isfinite(p.blendRadius))
            return false;
        for (const CharacterSweepSample& s : p.sweep)
            if (!allFinite(s.position) || !allFinite(s.normal) ||
                !std::isfinite(s.radii.x))
                return false;
    }
    return true;
}

struct ProportionCase {
    string name;
    BodyProportions proportions;
};

static vector<ProportionCase> proportionCases() {
    vector<ProportionCase> cases;
    auto add = [&](const string& name, BodyProportions p) {
        p.sanitize();
        cases.push_back({name, p});
    };
    add("reference", BodyProportions{});
    { BodyProportions p; p.shoulderWidth = 0.33f; p.chestWidth = 0.255f; add("narrow_shoulders", p); }
    { BodyProportions p; p.shoulderWidth = 0.53f; p.chestWidth = 0.40f; add("broad_shoulders", p); }
    { BodyProportions p; p.waistWidth = 0.21f; p.waistDepth = 0.15f; add("narrow_waist", p); }
    { BodyProportions p; p.waistWidth = 0.37f; p.waistDepth = 0.27f; add("broad_waist", p); }
    { BodyProportions p; p.hipWidth = 0.44f; p.hipDepth = 0.28f; add("wide_hips", p); }
    { BodyProportions p; p.armLengthScale = 1.16f; p.forearmScale = 1.12f; p.height = 1.86f; add("long_arms_tall", p); }
    { BodyProportions p; p.armLengthScale = 0.84f; p.upperArmScale = 0.86f; add("short_arms", p); }
    { BodyProportions p; p.thighScale = 1.22f; p.calfScale = 1.16f; add("thick_thighs_calves", p); }
    { BodyProportions p; p.legLengthScale = 1.14f; p.height = 1.83f; add("long_legs", p); }
    return cases;
}

static SkeletonPose poseForIndex(int index, const CharacterSkeleton& skeleton,
                                 float walkTime) {
    SkeletonPose pose;
    switch (index % 9) {
        case 0: PosePresetCatalogue::apply(PosePreset::Neutral, pose); break;
        case 1: PosePresetCatalogue::apply(PosePreset::ArmsRaised, pose); break;
        case 2: PosePresetCatalogue::apply(PosePreset::ArmsExtended, pose); break;
        case 3: PosePresetCatalogue::apply(PosePreset::ElbowFlexion, pose); break;
        case 4: PosePresetCatalogue::apply(PosePreset::TorsoRotation, pose); break;
        case 5: PosePresetCatalogue::apply(PosePreset::ForwardBending, pose); break;
        case 6: PosePresetCatalogue::apply(PosePreset::Squatting, pose); break;
        case 7: {
            PosePresetCatalogue::apply(PosePreset::Neutral, pose);
            const glm::quat hip = glm::angleAxis(glm::radians(-34.0f), glm::vec3(1, 0, 0));
            const glm::quat knee = glm::angleAxis(glm::radians(58.0f), glm::vec3(1, 0, 0));
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftHip)] = hip;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::RightHip)] = hip;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] = knee;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::RightKnee)] = knee;
            break;
        }
        default: {
            CharacterGaitParameters gait;
            pose.rootPosition.z = 0.0f;
            if (!CharacterGait::evaluate(skeleton, gait, walkTime, pose))
                PosePresetCatalogue::apply(PosePreset::Neutral, pose);
            pose.rootPosition.z = 0.0f;
            break;
        }
    }
    return pose;
}

static void testFittingAndDeformationMatrix(const GarmentCatalogue& catalogue) {
    const GarmentDefinition& top =
        catalogue.find("garment.top.shirt.classic")->definition;
    const GarmentDefinition& lower =
        catalogue.find("garment.bottom.trousers.cargo")->definition;
    CharacterSkeleton skeleton;
    const vector<ProportionCase> cases = proportionCases();
    const vector<GarmentDefinition> garments = {top, lower};
    uint32_t builds = 0u;
    uint32_t deformUpdates = 0u;
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        const ProportionCase& pc = cases[ci];
        GarmentBodyMeasurements measurements =
            GarmentBodyMeasurements::fromRestPose(skeleton, pc.proportions);
        measurements.torsoLength *= (ci % 2 == 0) ? 1.05f : 0.94f;
        measurements.sanitize();
        clothesCheck(measurements.validate(), "measurements valid: " + pc.name);
        for (int fitIndex = 0; fitIndex < 4; ++fitIndex) {
            const auto fitProfile = static_cast<GarmentFitProfile>(fitIndex);
            for (const GarmentDefinition& def : garments) {
                GarmentFitParameters fit =
                    GarmentBodyFitter::resolveFit(def, fitProfile);
                fit.sanitize();
                string error;
                GarmentGeometryTemplate tpl =
                    GarmentBodyFitter::fitAtDetailLod(def, measurements, fit,
                                                      GarmentDetailLod::Close,
                                                      &error);
                ++builds;
                clothesCheck(templateFinite(tpl),
                             pc.name + " " + def.id + " " +
                                 garmentFitProfileKey(fitProfile) +
                                 " fitted template finite: " + error);
                // Deterministic reconstruction for every combination.
                GarmentGeometryTemplate tpl2 =
                    GarmentBodyFitter::fitAtDetailLod(def, measurements, fit,
                                                      GarmentDetailLod::Close,
                                                      &error);
                clothesCheck(tpl.valid() && tpl2.valid() &&
                                 tpl.computeContentHash() ==
                                     tpl2.computeContentHash(),
                             pc.name + " " + def.id + " deterministic rebuild");
                // SDF evaluation finite at representative probes.
                const glm::vec3 center = 0.5f * (tpl.boundsMin + tpl.boundsMax);
                const glm::vec3 probes[] = {
                    center, tpl.boundsMin, tpl.boundsMax,
                    center + glm::vec3(0.05f, 0.08f, 0.03f),
                    center - glm::vec3(0.08f, 0.12f, 0.04f)};
                for (const glm::vec3& probe : probes) {
                    const float d = tpl.evaluate(probe);
                    clothesCheck(std::isfinite(d) && d > -1.0f && d < 10.0f,
                                 pc.name + " " + def.id + " finite SDF probe");
                }
                // Deformation matrix for a representative subset: all fits,
                // first three body classes, all nine animation states.
                if (ci >= 3u) continue;
                GarmentDeformer deformer;
                clothesCheck(deformer.configure(tpl, skeleton, &error),
                             pc.name + " " + def.id + " deformer config: " + error);
                for (int poseIndex = 0; poseIndex < 9; ++poseIndex) {
                    const SkeletonPose pose =
                        poseForIndex(poseIndex, skeleton, 0.2f * poseIndex);
                    GarmentGeometryTemplate posed;
                    clothesCheck(deformer.update(pose, posed, nullptr, 0.002f,
                                                 &error) &&
                                     templateFinite(posed),
                                 pc.name + " " + def.id + " pose " +
                                     to_string(poseIndex) + " finite: " + error);
                    clothesCheck(posed.primitives.size() == tpl.primitives.size(),
                                 "deformation preserves primitive/component count");
                    ++deformUpdates;
                    GarmentGeometryTemplate repeat;
                    clothesCheck(deformer.update(pose, repeat, nullptr, 0.002f,
                                                 &error) &&
                                     repeat.computeContentHash() ==
                                         posed.computeContentHash(),
                                 "deformation deterministic for repeated pose");
                }
                clothesCheck(deformer.stats().updateCount >= 9u,
                             "deformer tracks update counter");
            }
        }
    }
    std::cout << "[ClothesLab][Stress] fitMatrix builds=" << builds
              << " deformUpdates=" << deformUpdates
              << " proportionCases=" << cases.size() << "\n";
    clothesCheck(builds == cases.size() * 4u * garments.size(),
                 "full proportion x fit x garment matrix executed");
}

static void testLayeredOutfitsAndValidation(const GarmentCatalogue& catalogue,
                                            const GarmentFabricLibrary& fabrics) {
    CharacterSkeleton skeleton;
    const auto cases = proportionCases();
    const vector<string> outfitIds = {"outfit.winter", "outfit.urban",
                                      "outfit.formal"};
    size_t loaded = 0, fitted = 0, validated = 0;
    size_t issueTotal = 0, errorTotal = 0, warningTotal = 0;
    for (size_t oi = 0; oi < outfitIds.size(); ++oi) {
        const OutfitDefinition* stored = nullptr;
        {
            static OutfitLibrary library = OutfitLibrary::createBuiltin();
            stored = library.find(outfitIds[oi]);
        }
        clothesCheck(stored != nullptr, "stress outfit exists: " + outfitIds[oi]);
        if (!stored) continue;
        for (size_t ci = 0; ci < cases.size(); ++ci) {
            const auto& pc = cases[ci];
            OutfitRuntime runtime(catalogue, fabrics);
            GarmentBodyMeasurements measurements =
                GarmentBodyMeasurements::fromRestPose(skeleton, pc.proportions);
            measurements.torsoLength *= (ci % 2 == 0) ? 1.04f : 0.96f;
            measurements.sanitize();
            runtime.setBody(measurements);
            string error;
            clothesCheck(runtime.loadOutfit(*stored, true, &error),
                         pc.name + " loads " + outfitIds[oi] + ": " + error);
            clothesCheck(runtime.fitAll(&error),
                         pc.name + " fits " + outfitIds[oi] + ": " + error);
            ++loaded;
            ++fitted;
            for (const GarmentInstanceConfig& cfg : runtime.instances()) {
                const GarmentGeometryTemplate* tpl =
                    runtime.fittedTemplate(cfg.instanceId);
                clothesCheck(tpl && templateFinite(*tpl),
                             pc.name + " " + outfitIds[oi] + " " +
                                 cfg.instanceId + " layered template finite");
                const GarmentMaterialSet* mats = runtime.materials(cfg.instanceId);
                clothesCheck(mats && mats->size() > 0,
                             "layered garment material resolved");
            }
            if (ci < 4u && (oi == 0 || oi == 1)) {
                OutfitValidationReport report = runtime.validate();
                ++validated;
                issueTotal += report.issues.size();
                errorTotal += report.errorCount();
                warningTotal += report.warningCount();
                // Stress validation is diagnostic; we require finite report
                // behavior and that warnings/errors are surfaced rather than
                // silently hidden. The winter/urban reference bodies should not
                // report hard blocking errors.
                if (ci == 0) {
                    clothesCheck(report.errorCount() == 0u,
                                 pc.name + " " + outfitIds[oi] +
                                     " reference body has no blocking errors: " +
                                     report.summary());
                }
            }
            // Layered animation pose stress.
            for (int poseIndex = 0; poseIndex < 3; ++poseIndex) {
                const SkeletonPose pose =
                    poseForIndex(poseIndex, skeleton, 0.1f * poseIndex);
                clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                             pc.name + " " + outfitIds[oi] +
                                 " layered deform: " + error);
                for (const GarmentInstanceConfig& cfg : runtime.instances()) {
                    const GarmentGeometryTemplate* posed =
                        runtime.posedTemplate(cfg.instanceId);
                    clothesCheck(posed && templateFinite(*posed),
                                 pc.name + " " + outfitIds[oi] +
                                     " posed layer finite");
                }
            }
        }
    }
    std::cout << "[ClothesLab][Stress] layered loaded=" << loaded
              << " fitted=" << fitted << " validated=" << validated
              << " issues=" << issueTotal << " errors=" << errorTotal
              << " warnings=" << warningTotal << "\n";
}

static void testUpdateDependenciesAndProfiling(
    const GarmentCatalogue& catalogue, const GarmentFabricLibrary& fabrics) {
    OutfitLibrary outfits = OutfitLibrary::createBuiltin();
    const OutfitDefinition* winter = outfits.find("outfit.winter");
    clothesCheck(winter != nullptr, "winter outfit exists");
    if (!winter) return;
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    GarmentBodyMeasurements body =
        GarmentBodyMeasurements::fromRestPose(skeleton, proportions);
    OutfitRuntime runtime(catalogue, fabrics);
    runtime.setBody(body);
    string error;
    clothesCheck(runtime.loadOutfit(*winter, true, &error),
                 "load winter for dependency test: " + error);
    clothesCheck(runtime.fitAll(&error), "initial winter fit: " + error);
    const uint32_t initialBuilds = runtime.fitBuildCount();
    const uint32_t initialMaterials = runtime.materialBuildCount();
    clothesCheck(initialBuilds + runtime.fitReuseCount() >=
                     winter->instances.size(),
                 "initial fit builds or reuses every winter layer");

    // Pose updates must not rebuild static geometry after the fit is clean.
    for (int step = 0; step < 24; ++step) {
        const SkeletonPose pose =
            poseForIndex(8, skeleton, static_cast<float>(step) * 0.04f);
        clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                     "walking pose deform: " + error);
    }
    clothesCheck(runtime.fitBuildCount() == initialBuilds,
                 "pose-only updates perform zero geometry rebuilds");
    clothesCheck(runtime.deformationUpdateCount() >= 24u,
                 "pose updates tracked through deformation path");
    const GarmentGeometryTemplate* posed =
        runtime.posedTemplate("garment.top.coat.winter");
    clothesCheck(posed && templateFinite(*posed),
                 "walking-deformed layered garment finite");

    // Material-only edit updates materials without rebuilding geometry.
    clothesCheck(runtime.setMaterialColor("garment.top.shirt.classic", "body",
                                          glm::vec3(0.2f, 0.4f, 0.7f), &error),
                 "material colour edit: " + error);
    SkeletonPose pose = poseForIndex(0, skeleton, 0.0f);
    clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                 "deform after material edit: " + error);
    clothesCheck(runtime.fitBuildCount() == initialBuilds,
                 "material-only edit does not rebuild geometry");
    clothesCheck(runtime.materialBuildCount() > initialMaterials,
                 "material refresh observed after material edit");

    // Fit edit only rebuilds affected inner-upper layer and dependants.
    clothesCheck(runtime.setFitProfile("garment.top.shirt.classic",
                                       GarmentFitProfile::Oversized, &error),
                 "fit profile edit: " + error);
    const uint32_t beforeFitEdit = runtime.fitBuildCount();
    clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                 "deform after fit edit: " + error);
    const uint32_t delta = runtime.fitBuildCount() - beforeFitEdit;
    clothesCheck(delta >= 1u && delta <= 4u &&
                     delta < winter->instances.size(),
                 "fit edit rebuilds only affected winter layers (delta=" +
                     std::to_string(delta) + ")");

    // Validation exposes diagnostics and fills profiler counters.
    OutfitValidationReport report = runtime.validate();
    clothesCheck(report.errorCount() + report.warningCount() ==
                     report.issues.size(),
                 "validation report issue counts are consistent");
    const ClothesLabProfiler& profiler = runtime.profiler();
    clothesCheck(profiler.stage(ClothesLabProfileStage::Fitting).calls > 0u,
                 "profiler records fitting calls");
    clothesCheck(profiler.stage(ClothesLabProfileStage::Deformation).calls > 0u,
                 "profiler records deformation calls");
    clothesCheck(profiler.stage(ClothesLabProfileStage::OutfitDependencyUpdate)
                         .calls > 0u,
                 "profiler records outfit dependency updates");
    clothesCheck(profiler.stage(ClothesLabProfileStage::MaterialResolution)
                         .calls > 0u,
                 "profiler records material resolution");
    clothesCheck(profiler.stage(ClothesLabProfileStage::InterGarmentClearance)
                         .calls > 0u,
                 "profiler records inter-garment clearance");
    clothesCheck(profiler.stage(ClothesLabProfileStage::Fitting).totalMs >= 0.0 &&
                     profiler.totalMs() > 0.0,
                 "profiler stage times measured");

    // Controller stages: measurement extraction, catalogue filter, preview,
    // render packing and serialization.
    ClothesLabController controller;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "controller configures for profiler test");
    clothesCheck(controller.updateBodyFromRestPose(skeleton, proportions,
                                                   &error),
                 "measurement extraction sync: " + error);
    controller.setSearchText("jacket");
    (void)controller.visibleEntries();
    controller.clearFilters();
    (void)controller.visibleEntries();
    controller.selectCatalogueEntry("garment.top.jacket.denim");
    clothesCheck(controller.previewSelected(&error), "preview jacket: " + error);
    clothesCheck(controller.composeRender({}, {}, &error),
                 "compose render for profiler");
    clothesCheck(controller.saveCurrentOutfit("outfit.stress.profile",
                                              "Stress Profile", "", true,
                                              &error),
                 "save outfit for serialization profile: " + error);
    const ClothesLabProfiler& cp = controller.profiler();
    clothesCheck(cp.stage(ClothesLabProfileStage::MeasurementExtraction).calls > 0u,
                 "controller records measurement extraction");
    clothesCheck(cp.stage(ClothesLabProfileStage::CatalogueFilter).calls > 0u,
                 "controller records catalogue filtering");
    clothesCheck(cp.stage(ClothesLabProfileStage::PreviewGeneration).calls > 0u,
                 "controller records preview generation");
    clothesCheck(cp.stage(ClothesLabProfileStage::RenderPacking).calls > 0u,
                 "controller records render packing");
    clothesCheck(cp.stage(ClothesLabProfileStage::OutfitSerialization).calls > 0u,
                 "controller records outfit serialization");
    clothesCheck(controller.renderStats().packMilliseconds >= 0.0 &&
                     controller.renderStats().wordCount > 0u,
                 "packed render stats expose measured CPU packing time");
}

static void testSdfQueryStatsAndLodStress(const GarmentCatalogue& catalogue) {
    const GarmentDefinition& denim =
        catalogue.find("garment.top.jacket.denim")->definition;
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    GarmentBodyMeasurements body =
        GarmentBodyMeasurements::fromRestPose(skeleton, proportions);
    GarmentFitParameters fit =
        GarmentBodyFitter::resolveFit(denim, GarmentFitProfile::Regular);
    string error;
    GarmentGeometryTemplate close = GarmentBodyFitter::fitAtDetailLod(
        denim, body, fit, GarmentDetailLod::Close, &error);
    GarmentGeometryTemplate normal = GarmentBodyFitter::fitAtDetailLod(
        denim, body, fit, GarmentDetailLod::Normal, &error);
    GarmentGeometryTemplate distant = GarmentBodyFitter::fitAtDetailLod(
        denim, body, fit, GarmentDetailLod::Distant, &error);
    clothesCheck(templateFinite(close) && templateFinite(normal) &&
                     templateFinite(distant),
                 "denim detail LOD chain builds finite templates");
    clothesCheck(close.primitives.size() > normal.primitives.size() &&
                     normal.primitives.size() > distant.primitives.size(),
                 "denim LOD chain reduces primitives monotonically");
    CharacterSdfQueryStats nearStats;
    const glm::vec3 center = 0.5f * (close.boundsMin + close.boundsMax);
    (void)close.evaluate(center, &nearStats);
    clothesCheck(nearStats.groupsEvaluated > 0u &&
                     nearStats.groupsEvaluated <= close.componentCount(),
                 "SDF evaluation reports bounded group evaluation stats");
    CharacterSdfQueryStats farStats;
    const glm::vec3 farPoint = close.boundsMax + glm::vec3(3.0f);
    (void)close.evaluate(farPoint, &farStats);
    // Exact near/far group counts depend on BVH leaf order and on which
    // group establishes the early-out distance first; verify that a far probe
    // outside the bounds is positive and culls at least one component group
    // instead of evaluating the whole garment.
    clothesCheck(close.evaluate(farPoint) > 0.0f &&
                     (close.componentCount() <= 1u ||
                      farStats.groupsEvaluated < close.componentCount()),
                 "distant SDF probe culls groups outside bounds");
    clothesCheck(close.evaluate(center) == close.evaluate(center),
                 "SDF evaluation deterministic");
    // Evaluated detail components remain valid at all LODs.
    for (const char* group : {"collar", "pocket.chest.left", "panel.yoke"}) {
        clothesCheck(close.groupForComponent(group) != 0 &&
                         normal.groupForComponent(group) != 0 &&
                         distant.groupForComponent(group) != 0,
                     string("LODs preserve major detail group: ") + group);
    }
}

static void testPerformanceValidationScene() {
    geojson::Value scene;
    string error;
    clothesCheck(geojson::parseFile(
                     "assets/clothes/validation/performance-validation.vkscene",
                     scene, error),
                 "performance validation scene parses: " + error);
    string sceneType;
    clothesCheck(documentJsonReadString(scene, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-performance-validation",
                 "performance validation scene type present");
    const geojson::Value* config = documentJsonMember(scene,
                                                      "sceneConfiguration");
    const geojson::Value* validation =
        config ? documentJsonMember(*config, "clothesValidation") : nullptr;
    const geojson::Value* scenarios =
        validation ? documentJsonMember(*validation, "scenarios") : nullptr;
    clothesCheck(scenarios && scenarios->isObject() &&
                     scenarios->object.size() >= 5u,
                 "performance scene lists all five benchmark scenarios");
    const geojson::Value* views =
        validation ? documentJsonMember(*validation, "views") : nullptr;
    clothesCheck(views && views->isArray() && views->array.size() >= 10u,
                 "performance scene lists reproducible validation views");
    const geojson::Value* variants =
        validation ? documentJsonMember(*validation, "proportionVariants")
                   : nullptr;
    clothesCheck(variants && variants->isArray() &&
                     variants->array.size() >= 8u,
                 "performance scene lists proportion stress variants");
}

int main() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    GarmentFabricLibrary fabrics = GarmentFabricLibrary::createBuiltin();
    testFittingAndDeformationMatrix(catalogue);
    testLayeredOutfitsAndValidation(catalogue, fabrics);
    testUpdateDependenciesAndProfiling(catalogue, fabrics);
    testSdfQueryStatsAndLodStress(catalogue);
    testPerformanceValidationScene();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
