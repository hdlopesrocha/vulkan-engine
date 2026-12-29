// CPU contract test for Phase 10 Clothes Lab showcase runtime: final scene
// document, four/eight-second deterministic outfit/material/pose/camera
// schedule, all five outfits, loop without accumulating state, interactive
// showcase controls and the 13-step guided walkthrough.
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/app/controllers/ClothesLabController.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static const GarmentInstanceConfig* findConfig(
    const OutfitRuntime& runtime, const string& garmentId) {
    for (const GarmentInstanceConfig& cfg : runtime.instances())
        if (cfg.garmentId == garmentId) return runtime.instanceConfig(cfg.instanceId);
    return nullptr;
}

static void testShowcaseSceneDocuments() {
    for (const char* path : {"assets/scenes/clothes-lab-showcase.vkscene",
                             "assets/scenes/clothes-lab.vkscene"}) {
        geojson::Value scene;
        string error;
        clothesCheck(geojson::parseFile(path, scene, error),
                     string("scene parses: ") + path + " " + error);
        string type;
        clothesCheck(documentJsonReadString(scene, "sceneType", type) &&
                         type == (string(path).find("showcase") != string::npos
                                      ? "clothes-lab-showcase"
                                      : "clothes-lab"),
                     string("scene type matches file: ") + path);
        const geojson::Value* config =
            documentJsonMember(scene, "sceneConfiguration");
        const geojson::Value* clothes =
            config ? documentJsonMember(*config, "clothesLab") : nullptr;
        clothesCheck(clothes && clothes->isObject(),
                     "scene has Clothes Lab configuration block");
        const geojson::Value* character =
            config ? documentJsonMember(*config, "character") : nullptr;
        clothesCheck(character && character->isObject(),
                     "Clothes Lab scene embeds the real human character definition");
    }
    geojson::Value showcase;
    string error;
    clothesCheck(geojson::parseFile(
                     "assets/scenes/clothes-lab-showcase.vkscene", showcase, error),
                 "showcase scene loads");
    const geojson::Value* config =
        documentJsonMember(showcase, "sceneConfiguration");
    const geojson::Value* clothes =
        config ? documentJsonMember(*config, "clothesLab") : nullptr;
    const geojson::Value* show =
        clothes ? documentJsonMember(*clothes, "showcase") : nullptr;
    clothesCheck(show && show->isObject(), "showcase block exists");
    const geojson::Value* beats =
        show ? documentJsonMember(*show, "beats") : nullptr;
    clothesCheck(beats && beats->isArray() && beats->array.size() == 6u,
                 "canonical four-second showcase lists six beats");
    const geojson::Value* outfits =
        show ? documentJsonMember(*show, "outfits") : nullptr;
    clothesCheck(outfits && outfits->isArray() && outfits->array.size() == 5u,
                 "showcase scene lists all five built-in outfits");
    const geojson::Value* videos =
        show ? documentJsonMember(*show, "videoFiles") : nullptr;
    const geojson::Value* canonical =
        videos ? documentJsonMember(*videos, "canonical") : nullptr;
    const geojson::Value* extended =
        videos ? documentJsonMember(*videos, "extended") : nullptr;
    clothesCheck(canonical &&
                     canonical->type == geojson::Value::Type::String &&
                     canonical->string == "clothes_lab_showcase_4s.mp4" &&
                     extended &&
                     extended->type == geojson::Value::Type::String &&
                     extended->string == "clothes_lab_showcase_8s.mp4",
                 "showcase labels canonical 4s and optional extended 8s videos");
    string sceneType;
    clothesCheck(documentJsonReadString(showcase, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-showcase",
                 "showcase scene uses dedicated scene type");
    geojson::Value validation;
    string validationError;
    clothesCheck(geojson::parseFile(
                     "assets/clothes/validation/showcase-validation.vkscene",
                     validation, validationError),
                 "showcase validation recipe parses: " + validationError);
    const geojson::Value* vconfig =
        documentJsonMember(validation, "sceneConfiguration");
    const geojson::Value* vclothes =
        vconfig ? documentJsonMember(*vconfig, "clothesValidation") : nullptr;
    const geojson::Value* checklist =
        vclothes ? documentJsonMember(*vclothes, "captureChecklist") : nullptr;
    clothesCheck(checklist && checklist->isArray() &&
                     checklist->array.size() >= 11u,
                 "showcase validation recipe lists all required visual states");
}

static void testFourSecondShowcaseSchedule() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "controller configures for showcase schedule");
    controller.setShowcaseDuration(4.0);
    clothesCheck(std::abs(controller.showcaseDuration() - 4.0) < 1e-9,
                 "canonical showcase duration is exactly 4.0 s");
    clothesCheck(controller.showcaseOutfitIds().size() == 5u,
                 "interactive showcase exposes all five outfits");

    auto apply = [&](double t) {
        string applyError;
        clothesCheck(controller.applyShowcaseStateAtTime(t, &applyError),
                     "apply showcase at " + to_string(t) + ": " + applyError);
    };
    apply(0.0);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.casual" &&
                     controller.runtime().instances().size() == 4u &&
                     controller.animationPreset() ==
                         ClothesLabAnimationPreset::Idle &&
                     !controller.animationPlaying(),
                 "0.0-0.5 s: casual four-piece outfit, idle pose");
    apply(0.6);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.winter" &&
                     controller.runtime().instances().size() == 6u,
                 "0.5-1.4 s: winter six-layer outfit through real outfit loader");
    apply(1.5);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.urban" &&
                     controller.runtime().instances().size() == 5u,
                 "1.4-2.0 s: urban streetwear outfit loaded");
    apply(2.1);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.urban" &&
                     controller.cameraView() ==
                         ClothesLabCameraView::CloseUpTorso,
                 "2.0-3.0 s: material/construction close-up camera");
    const GarmentInstanceConfig* hoodie =
        findConfig(controller.runtime(), "garment.top.hoodie.pullover");
    const GarmentInstanceConfig* cargo =
        findConfig(controller.runtime(), "garment.bottom.trousers.cargo");
    clothesCheck(hoodie && hoodie->materialOverrides.size() > 0u &&
                     cargo && cargo->materialOverrides.size() > 0u,
                 "material close-up applies real per-instance material edits");
    const GarmentMaterialSet* hoodieMats =
        hoodie ? controller.runtime().materials(hoodie->instanceId) : nullptr;
    const GarmentMaterialSet* cargoMats =
        cargo ? controller.runtime().materials(cargo->instanceId) : nullptr;
    clothesCheck(hoodieMats && hoodieMats->find("body") &&
                     hoodieMats->find("body")->profileId == "knitted" &&
                     std::abs(hoodieMats->find("body")->baseColor.r - 0.10f) <
                         0.02f &&
                     hoodieMats->find("body")->pattern ==
                         GarmentFabricPattern::KnitStitch,
                 "urban hoodie material resolves teal knitted profile/colour/pattern");
    clothesCheck(cargoMats && cargoMats->find("body") &&
                     std::abs(cargoMats->find("body")->baseColor.r - 0.36f) <
                         0.02f &&
                     cargoMats->find("body")->surfaceDetailIntensity > 1.2f &&
                     cargo->geometryOverrides.count("pocket.cargo/flapHeight") ==
                         1u,
                 "urban cargo material + pocket flap detail edit resolves");
    const uint32_t fitBuildsBefore = controller.runtime().fitBuildCount();
    apply(2.6);
    clothesCheck(controller.cameraView() == ClothesLabCameraView::CloseUpWaist &&
                     controller.runtime().fitBuildCount() == fitBuildsBefore,
                 "2.5-3.0 s: waist close-up reuses already-edited urban outfit");
    apply(3.1);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.winter" &&
                     controller.runtime().instances().size() == 6u &&
                     controller.animationPreset() ==
                         ClothesLabAnimationPreset::Walking &&
                     controller.animationPlaying() &&
                     controller.cameraView() == ClothesLabCameraView::Front,
                 "3.0-3.5 s: winter outfit with walking deformation preview");
    const GarmentInstanceConfig* coat =
        findConfig(controller.runtime(), "garment.top.coat.winter");
    const GarmentMaterialSet* coatMats =
        coat ? controller.runtime().materials(coat->instanceId) : nullptr;
    clothesCheck(coatMats && coatMats->find("body") &&
                     coatMats->find("body")->profileId == "wool" &&
                     coatMats->find("body")->baseColor.r < 0.35f &&
                     coat->materialOverrides.empty(),
                 "winter outfit reload clears prior urban material edits");
    apply(3.6);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.winter" &&
                     controller.animationPreset() ==
                         ClothesLabAnimationPreset::Idle &&
                     !controller.animationPlaying() &&
                     controller.cameraView() ==
                         ClothesLabCameraView::ThreeQuarter,
                 "3.5-4.0 s: final wide layered winter composition");
    // Repeated application at an unchanged phase is idempotent.
    const uint64_t hashA =
        controller.runtime().toOutfitDefinition("tmp", "tmp").contentHash();
    const uint32_t buildsA = controller.runtime().fitBuildCount();
    apply(3.6);
    const uint64_t hashB =
        controller.runtime().toOutfitDefinition("tmp", "tmp").contentHash();
    clothesCheck(hashA == hashB &&
                     controller.runtime().fitBuildCount() == buildsA,
                 "unchanged showcase time does not mutate outfit or refit");
    // Jumping backwards re-applies deterministic state.
    apply(0.1);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.casual" &&
                     controller.runtime().instances().size() == 4u,
                 "seeking backwards restores casual outfit deterministically");
    apply(2.1);
    clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.urban" &&
                     findConfig(controller.runtime(),
                                "garment.top.hoodie.pullover")
                         ->materialOverrides.size() > 0u,
                 "seeking into material beat re-applies urban edits");
}

static void testShowcasePlaybackLoopAndControls() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "controller configures for showcase playback");
    controller.startShowcase();
    clothesCheck(controller.showcasePlaying() &&
                     std::abs(controller.showcaseTime()) < 1e-6 &&
                     controller.showcaseCurrentOutfitId() == "outfit.casual",
                 "Start Demo begins at t=0 casual");
    controller.advanceShowcase(0.7f);
    clothesCheck(std::abs(controller.showcaseTime() - 0.7) < 1e-4 &&
                     controller.showcaseCurrentOutfitId() == "outfit.winter",
                 "advancing 0.7 s reaches winter beat");
    controller.pauseShowcase();
    const double pausedTime = controller.showcaseTime();
    controller.advanceShowcase(1.0f);
    clothesCheck(!controller.showcasePlaying() &&
                     std::abs(controller.showcaseTime() - pausedTime) < 1e-9,
                 "pause freezes showcase time");
    controller.restartShowcase();
    clothesCheck(controller.showcasePlaying() &&
                     std::abs(controller.showcaseTime()) < 1e-6 &&
                     controller.showcaseCurrentOutfitId() == "outfit.casual",
                 "restart resets to t=0 and resumes playing");
    // Loop wrap restores fresh state without accumulated material edits.
    controller.setShowcaseDuration(2.0);
    controller.restartShowcase();
    controller.advanceShowcase(1.15f);  // scaled urban beat by ~1.15s?
    controller.advanceShowcase(1.0f);   // wraps past 2.0 s back to ~0.15 s
    clothesCheck(controller.showcaseTime() < 0.5 &&
                     controller.showcaseCurrentOutfitId() == "outfit.casual",
                 "playback wraps deterministically back to casual intro");
    clothesCheck(findConfig(controller.runtime(),
                            "garment.top.hoodie.pullover") == nullptr,
                 "loop wrap clears prior outfit/material state");
    controller.pauseShowcase();
    controller.setShowcaseDuration(4.0);

    // Interactive outfit selector pauses showcase and loads real outfit.
    controller.startShowcase();
    clothesCheck(controller.showcaseOutfit("outfit.formal", &error),
                 "interactive showcase outfit selection: " + error);
    clothesCheck(!controller.showcasePlaying() &&
                     controller.showcaseCurrentOutfitId() == "outfit.formal" &&
                     controller.runtime().instances().size() == 4u,
                 "selecting Formal loads formal outfit and pauses cinematic");
    for (const string& id : controller.showcaseOutfitIds()) {
        clothesCheck(controller.outfitLibrary().find(id) != nullptr,
                     "showcase outfit library entry exists: " + id);
    }
}

static void testEightSecondExtendedSchedule() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "controller configures for extended showcase");
    controller.setShowcaseDuration(8.0);
    set<string> seenOutfits;
    const double times[] = {0.1, 1.0, 1.7, 2.4, 3.3, 4.5, 5.4, 6.5, 7.5};
    for (double t : times) {
        clothesCheck(controller.applyShowcaseStateAtTime(t, &error),
                     "extended beat applies at " + to_string(t) + ": " +
                         error);
        if (!controller.showcaseCurrentOutfitId().empty())
            seenOutfits.insert(controller.showcaseCurrentOutfitId());
        if (std::abs(t - 1.0) < 1e-6)
            clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.sport" &&
                             controller.runtime().instances().size() == 3u,
                         "extended 1.0 s beat shows Sportswear");
        if (std::abs(t - 1.7) < 1e-6)
            clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.formal",
                         "extended 1.7 s beat shows Formal");
        if (std::abs(t - 4.5) < 1e-6)
            clothesCheck(controller.showcaseCurrentOutfitId() == "outfit.winter" &&
                             controller.runtime().instances().size() == 6u,
                         "extended 4.5 s beat shows Winter");
        if (std::abs(t - 5.4) < 1e-6) {
            const GarmentInstanceConfig* coat =
                findConfig(controller.runtime(), "garment.top.coat.winter");
            clothesCheck(coat &&
                             coat->geometryOverrides.count("collar/lapelWidth") ==
                                 1u &&
                             coat->materialOverrides.size() > 0u,
                         "extended winter detail beat edits coat material/lapel");
        }
        if (std::abs(t - 6.5) < 1e-6)
            clothesCheck(controller.animationPreset() ==
                             ClothesLabAnimationPreset::Walking &&
                             controller.animationPlaying(),
                         "extended 6.5 s beat walks in layered winter outfit");
        if (std::abs(t - 7.5) < 1e-6)
            clothesCheck(controller.animationPreset() ==
                             ClothesLabAnimationPreset::Idle &&
                             !controller.animationPlaying(),
                         "extended 7.5 s beat holds final wide outfit");
    }
    clothesCheck(seenOutfits.size() == 5u &&
                     seenOutfits.count("outfit.casual") &&
                     seenOutfits.count("outfit.winter") &&
                     seenOutfits.count("outfit.sport") &&
                     seenOutfits.count("outfit.urban") &&
                     seenOutfits.count("outfit.formal"),
                 "extended 8 s edit demonstrates all five actual outfits");
}

static void testWalkthroughThirteenSteps() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "controller configures for walkthrough");
    clothesCheck(controller.startWalkthrough(&error),
                 "walkthrough starts: " + error);
    clothesCheck(controller.walkthroughActive() &&
                     controller.walkthroughStep() == 0 &&
                     controller.runtime().instances().size() == 4u,
                 "walkthrough starts at step 0 with casual outfit");
    clothesCheck(ClothesLabController::kWalkthroughStepCount == 13,
                 "walkthrough documents 13 required steps");
    for (int step = 0; step < ClothesLabController::kWalkthroughStepCount;
         ++step) {
        clothesCheck(ClothesLabController::walkthroughStepTitle(step) !=
                         nullptr &&
                         string(ClothesLabController::walkthroughStepTitle(step))
                             .size() > 0u &&
                         string(ClothesLabController::walkthroughStepDescription(
                                    step)).size() > 10u,
                     "walkthrough step has title/description: " +
                         to_string(step));
        string stepError;
        clothesCheck(controller.runWalkthroughStep(step, &stepError),
                     "walkthrough step " + to_string(step) + " runs: " +
                         stepError);
        if (step == 1) {
            clothesCheck(controller.categoryFilter() ==
                             static_cast<int>(GarmentCategory::UpperBody),
                         "walkthrough step 2 filters upper-body category");
        }
        if (step == 2) {
            clothesCheck(controller.searchText() == "jacket",
                         "walkthrough step 3 searches for jacket");
        }
        if (step == 3) {
            clothesCheck(controller.previewActive() &&
                             controller.previewGarmentId() ==
                                 "garment.top.jacket.denim" &&
                             controller.runtime().instances().size() == 4u,
                         "walkthrough step 4 previews denim jacket without changing outfit");
        }
        if (step == 4) {
            const GarmentInstanceConfig* jacket =
                findConfig(controller.runtime(), "garment.top.jacket.denim");
            clothesCheck(jacket != nullptr &&
                             !controller.previewActive() &&
                             controller.selectedInstanceId() ==
                                 jacket->instanceId,
                         "walkthrough step 5 equips real jacket instance");
        }
        if (step == 5) {
            const GarmentInstanceConfig* jacket =
                findConfig(controller.runtime(), "garment.top.jacket.denim");
            clothesCheck(jacket && jacket->fitProfileExplicit &&
                             jacket->fitProfile == GarmentFitProfile::Loose,
                         "walkthrough step 6 changes jacket fit to Loose");
        }
        if (step == 6) {
            const GarmentInstanceConfig* jacket =
                findConfig(controller.runtime(), "garment.top.jacket.denim");
            bool hasClearance = false;
            for (const auto& [key, value] : jacket->fitOverrides)
                if (key == "chestClearance" && std::abs(value - 0.042f) < 1e-4f)
                    hasClearance = true;
            clothesCheck(hasClearance,
                         "walkthrough step 7 adjusts physical chest clearance");
        }
        if (step == 7) {
            const GarmentMaterialSet* mats =
                controller.runtime().materials("garment.top.jacket.denim");
            clothesCheck(mats && mats->find("body") &&
                             mats->find("body")->profileId == "denim" &&
                             mats->find("body")->baseColor.b > 0.3f,
                         "walkthrough step 8 changes jacket fabric and colour");
        }
        if (step == 8) {
            const GarmentInstanceConfig* sweater =
                findConfig(controller.runtime(), "garment.top.sweater.crew");
            clothesCheck(sweater != nullptr &&
                             findConfig(controller.runtime(),
                                        "garment.top.jacket.denim") != nullptr,
                         "walkthrough step 9 adds a mid layer while keeping jacket");
        }
        if (step == 9) {
            clothesCheck(controller.layerMode() ==
                                 ClothesLabLayerMode::ShowOnlySelected &&
                             controller.selectedInstanceId() ==
                                 "garment.top.jacket.denim",
                         "walkthrough step 10 isolates selected jacket layer");
        }
        if (step == 10) {
            clothesCheck(controller.layerMode() ==
                                 ClothesLabLayerMode::FullOutfit &&
                             controller.animationPreset() ==
                                 ClothesLabAnimationPreset::TorsoRotation,
                         "walkthrough step 11 restores outfit and previews pose");
        }
        if (step == 11) {
            clothesCheck(controller.outfitLibrary().find(
                             "outfit.walkthrough.completed") != nullptr,
                         "walkthrough step 12 saves complete outfit in library");
        }
        if (step == 12) {
            const GarmentInstanceConfig* jacket =
                findConfig(controller.runtime(), "garment.top.jacket.denim");
            const GarmentMaterialSet* mats = jacket
                ? controller.runtime().materials(jacket->instanceId) : nullptr;
            clothesCheck(jacket && jacket->fitProfileExplicit &&
                             jacket->fitProfile == GarmentFitProfile::Loose &&
                             jacket->fitOverrides.count("chestClearance") == 1u &&
                             mats && mats->find("body") &&
                             mats->find("body")->profileId == "denim" &&
                             findConfig(controller.runtime(),
                                        "garment.top.sweater.crew") != nullptr,
                         "walkthrough step 13 reloads saved outfit with edits/layers");
        }
    }
    clothesCheck(controller.walkthroughStep() == 12,
                 "walkthrough ends on last step");
    // Navigation / pause / restart / skip controls.
    clothesCheck(controller.walkthroughPrevious() &&
                     controller.walkthroughStep() == 11,
                 "walkthrough previous moves back one step");
    controller.setWalkthroughStep(4);
    string nextError;
    clothesCheck(controller.walkthroughNext(&nextError) &&
                     controller.walkthroughStep() == 5,
                 "walkthrough next runs current step and advances: " + nextError);
    controller.setWalkthroughPaused(true);
    clothesCheck(controller.walkthroughPaused(),
                 "walkthrough can be paused");
    controller.setWalkthroughPaused(false);
    clothesCheck(!controller.walkthroughPaused(),
                 "walkthrough can be resumed");
    clothesCheck(controller.restartWalkthrough(&error) &&
                     controller.walkthroughStep() == 0,
                 "walkthrough restart resets to step 1");
    controller.exitWalkthrough();
    clothesCheck(!controller.walkthroughActive(),
                 "walkthrough can be skipped/exited freely");
    // Workspace still usable independently after exit.
    controller.selectCatalogueEntry("garment.top.tshirt.vneck");
    clothesCheck(controller.previewSelected(&error) &&
                     controller.previewActive(),
                 "workspace remains usable after walkthrough exit");
}

int main() {
    testShowcaseSceneDocuments();
    testFourSecondShowcaseSchedule();
    testShowcasePlaybackLoopAndControls();
    testEightSecondExtendedSchedule();
    testWalkthroughThirteenSteps();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
