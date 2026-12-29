// CPU contract test for Clothes Lab Phase 7 workspace controller/render packer:
// catalogue browsing/filtering, selection/preview/equip workflows, fit and
// material editing, geometry overrides, outfit library operations, layer and
// display isolation, animation preview poses and packed dynamic-SDF garment
// rendering data.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/ClothesLabController.hpp"
#include "src/app/controllers/ClothesLabRenderPacker.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static bool containsId(const vector<string>& ids, const string& id) {
    return find(ids.begin(), ids.end(), id) != ids.end();
}

static bool findEntryInVisible(
    const vector<const GarmentCatalogueEntry*>& entries,
    const string& id) {
    for (const GarmentCatalogueEntry* entry : entries)
        if (entry && entry->definition.id == id) return true;
    return false;
}

static void testConfigureAndCatalogueBrowsing() {
    ClothesLabController controller;
    clothesCheck(!controller.configured(), "controller starts unconfigured");
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "configure loads casual outfit: " + error);
    clothesCheck(controller.configured(), "controller is configured");
    const uint32_t configuredCatalogueRevision = controller.catalogueRevision();
    clothesCheck(controller.catalogue().size() >= 52,
                 "catalogue contains the 52 registered garments");
    clothesCheck(controller.outfitLibrary().size() >= 5,
                 "built-in outfit presets present");
    clothesCheck(controller.runtime().instances().size() == 4,
                 "configured casual outfit has four garments");
    clothesCheck(controller.selectedGarmentId() ==
                     "garment.top.tshirt.crew",
                 "default selection is the casual T-shirt");

    // Text search filters incrementally and preserves stable IDs/order.
    controller.setSearchText("t-shirt");
    vector<string> ids;
    for (const GarmentCatalogueEntry* entry : controller.visibleEntries())
        ids.push_back(entry->definition.id);
    clothesCheck(!ids.empty() && findEntryInVisible(controller.visibleEntries(),
                                                    "garment.top.tshirt.crew"),
                 "search for t-shirt finds the classic crew T-shirt");
    clothesCheck(is_sorted(ids.begin(), ids.end()),
                 "filtered catalogue results stay ID-sorted");
    clothesCheck(controller.catalogueRevision() == configuredCatalogueRevision,
                 "filtering never rebuilds/re-registers the catalogue");
    const uint32_t filterRevision = controller.filterRevision();
    controller.setSearchText("t-shirt");
    clothesCheck(controller.filterRevision() == filterRevision,
                 "unchanged search text does not invalidate filter cache");

    controller.clearFilters();
    clothesCheck(controller.visibleEntries().size() == controller.catalogue().size(),
                 "clearing filters restores every catalogue entry");

    // Category + subcategory navigation.
    controller.setCategoryFilter(static_cast<int>(GarmentCategory::UpperBody));
    clothesCheck(!controller.visibleEntries().empty(),
                 "upper-body category has entries");
    for (const GarmentCatalogueEntry* entry : controller.visibleEntries())
        clothesCheck(entry->definition.category == GarmentCategory::UpperBody,
                     "category filter restricts entries to upper body");
    controller.setSubcategoryFilter(static_cast<int>(GarmentSubcategory::Hoodie));
    clothesCheck(controller.visibleEntries().size() >= 2,
                 "hoodie subcategory listed");
    for (const GarmentCatalogueEntry* entry : controller.visibleEntries())
        clothesCheck(entry->definition.subcategory == GarmentSubcategory::Hoodie,
                     "subcategory filter restricts entries to hoodies");

    // Fit and material filters.
    controller.clearFilters();
    controller.setFitFilter(static_cast<int>(GarmentFitProfile::Oversized));
    for (const GarmentCatalogueEntry* entry : controller.visibleEntries())
        clothesCheck(entry->definition.supportsFit(GarmentFitProfile::Oversized),
                     "fit filter only keeps garments supporting the profile");
    controller.clearFilters();
    controller.setMaterialFilter("leather");
    clothesCheck(!controller.visibleEntries().empty(),
                 "leather material filter finds compatible entries");
    for (const GarmentCatalogueEntry* entry : controller.visibleEntries()) {
        const auto& mats = entry->compatibleMaterialProfiles;
        clothesCheck(find(mats.begin(), mats.end(), "leather") != mats.end(),
                     "material filter matches compatible material profiles");
    }

    // Empty result handling.
    controller.clearFilters();
    controller.setSearchText("definitely-no-such-garment-xyz");
    clothesCheck(controller.visibleEntries().empty(),
                 "unmatched search yields an explicit empty result");
    controller.clearFilters();

    // Favourites and recent views.
    controller.toggleFavorite("garment.top.hoodie.pullover");
    clothesCheck(controller.isFavorite("garment.top.hoodie.pullover"),
                 "favourite toggled on");
    controller.setFavoritesOnly(true);
    clothesCheck(controller.visibleEntries().size() == 1u &&
                     controller.visibleEntries().front()->definition.id ==
                         "garment.top.hoodie.pullover",
                 "favourites-only filter shows marked garment");
    clothesCheck(controller.recentOnly() == false,
                 "favourites and recent filters are mutually exclusive");
    controller.setRecentOnly(true);
    clothesCheck(controller.favoritesOnly() == false,
                 "enabling recent filter clears favourites-only flag");
    controller.setRecentOnly(false);
    controller.setFavoritesOnly(false);
    controller.clearFilters();
    string previewError;
    clothesCheck(controller.previewGarment("garment.top.tshirt.crew", &previewError),
                 "preview records garment in recent list");
    clothesCheck(controller.previewGarment("garment.top.shirt.classic", &previewError),
                 "preview second garment");
    clothesCheck(controller.recentGarmentIds().size() >= 2 &&
                     controller.recentGarmentIds()[0] ==
                         "garment.top.shirt.classic",
                 "most recently previewed garment listed first");
    controller.setRecentOnly(true);
    clothesCheck(controller.visibleEntries().size() >= 2 &&
                     findEntryInVisible(controller.visibleEntries(),
                                        "garment.top.shirt.classic"),
                 "recent filter lists recently used garments");
    controller.setRecentOnly(false);
    controller.clearFilters();

    // Material filter options are sourced from the actual fabric library.
    vector<string> materials = controller.materialFilterOptions();
    clothesCheck(find(materials.begin(), materials.end(), "cotton") != materials.end() &&
                     find(materials.begin(), materials.end(), "denim") != materials.end() &&
                     find(materials.begin(), materials.end(), "leather") != materials.end(),
                 "material filter options come from fabric library");
    // Prototype inheritance: catalogue pointers returned are actual entries.
    controller.selectCatalogueEntry("garment.top.shirt.classic");
    clothesCheck(controller.selectedEntry() != nullptr &&
                     controller.selectedEntry()->definition.id ==
                         "garment.top.shirt.classic",
                 "selected catalogue entry resolves to registered definition");
    controller.selectCatalogueEntry("garment.nonexistent");
    clothesCheck(!controller.lastError().empty(),
                 "unknown garment selection reports a clear error");
    controller.clearMessage();
}

static void testPreviewEquipReplaceWorkflow() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "configure for outfit workflow");
    const size_t initialCount = controller.runtime().instances().size();
    const uint64_t initialHash =
        controller.runtime().toOutfitDefinition("tmp", "tmp").contentHash();

    // Select + preview does not mutate the active outfit.
    controller.selectCatalogueEntry("garment.top.hoodie.pullover");
    clothesCheck(controller.previewSelected(&error),
                 "preview selected hoodie: " + error);
    clothesCheck(controller.previewActive() &&
                     controller.previewGarmentId() ==
                         "garment.top.hoodie.pullover",
                 "preview state clearly identifies previewed garment");
    clothesCheck(controller.runtime().instances().size() == initialCount,
                 "preview does not equip or alter active outfit");
    clothesCheck(controller.runtime().toOutfitDefinition("tmp", "tmp").contentHash() ==
                     initialHash,
                 "preview leaves active outfit content byte-identical");
    clothesCheck(controller.previewInstanceConfig() != nullptr,
                 "preview has its own fitted instance config");

    // Preview edits carry over when actually equipping.
    clothesCheck(controller.setSelectedFitProfile(GarmentFitProfile::Loose, &error),
                 "edit preview fit profile: " + error);
    clothesCheck(controller.setSelectedGeometryOverride(
                     "torso", "length", 0.62f, &error),
                 "edit preview geometry: " + error);
    clothesCheck(controller.previewInstanceConfig()->fitProfileExplicit &&
                     controller.previewInstanceConfig()->geometryOverrides.count(
                         "torso/length") == 1u,
                 "preview edits stored on preview config");

    clothesCheck(controller.equipSelected(false, &error),
                 "equip previewed hoodie: " + error);
    clothesCheck(!controller.previewActive(),
                 "successful equip clears preview distinction");
    clothesCheck(controller.runtime().instances().size() == initialCount + 1u,
                 "active outfit gained one garment");
    const string hoodieId = controller.selectedInstanceId();
    clothesCheck(!hoodieId.empty() &&
                     controller.runtime().instanceConfig(hoodieId) != nullptr &&
                     controller.runtime().instanceConfig(hoodieId)->garmentId ==
                         "garment.top.hoodie.pullover",
                 "newly equipped hoodie selected as active instance");
    clothesCheck(controller.runtime().instanceConfig(hoodieId)->fitProfileExplicit &&
                     controller.runtime().instanceConfig(hoodieId)->fitProfile ==
                         GarmentFitProfile::Loose &&
                     controller.runtime().instanceConfig(hoodieId)->geometryOverrides.count(
                         "torso/length") == 1u,
                 "preview fit/geometry edits carry into equipped garment");
    controller.clearMessage();

    // Select equipped T-shirt, preview replacement, replace atomically.
    const string tshirtId = "garment.top.tshirt.crew";
    controller.selectEquippedInstance(tshirtId);
    clothesCheck(controller.selectedInstanceId() == tshirtId,
                 "equipped instance selectable");
    controller.selectCatalogueEntry("garment.top.shirt.classic");
    clothesCheck(controller.previewSelected(&error),
                 "preview replacement shirt");
    clothesCheck(controller.runtime().instanceConfig(tshirtId) != nullptr &&
                     controller.runtime().instanceConfig(tshirtId)->garmentId ==
                         "garment.top.tshirt.crew",
                 "preview does not change equipped T-shirt");
    controller.selectEquippedInstance(tshirtId);
    controller.selectCatalogueEntry("garment.top.shirt.classic");
    clothesCheck(controller.replaceSelectedInstance(false, &error),
                 "replace selected T-shirt with shirt: " + error);
    const GarmentInstanceConfig* replaced =
        controller.runtime().instanceConfig(tshirtId);
    clothesCheck(replaced && replaced->garmentId == "garment.top.shirt.classic",
                 "instance id retained while garment definition replaced");
    clothesCheck(controller.runtime().instances().size() == initialCount + 1u,
                 "replace leaves unrelated garment count unchanged");
    clothesCheck(controller.runtime().instanceConfig("garment.bottom.jeans.regular") &&
                     controller.runtime().instanceConfig("garment.foot.sneaker.low") &&
                     controller.runtime().instanceConfig("garment.acc.belt.classic"),
                 "replace preserves unrelated trousers, shoes and belt");

    // Failed replace with unavailable garment leaves outfit intact.
    controller.selectEquippedInstance(tshirtId);
    controller.selectCatalogueEntry("garment.missing.xyz");
    clothesCheck(!controller.replaceSelectedInstance(false, &error),
                 "replace with missing catalogue garment rejected");
    clothesCheck(controller.runtime().instanceConfig(tshirtId) &&
                     controller.runtime().instanceConfig(tshirtId)->garmentId ==
                         "garment.top.shirt.classic",
                 "failed replace leaves outfit unchanged");
    controller.clearMessage();

    // Failed equip duplicate trousers leaves outfit intact and reports.
    controller.selectCatalogueEntry("garment.bottom.trousers.loose");
    string equipError;
    OutfitValidationReport report;
    clothesCheck(!controller.equipSelected(false, &equipError, &report),
                 "second lower-body garment rejected");
    clothesCheck(report.hasErrors(),
                 "incompatible equip returns structured report");
    const size_t countAfterFail = controller.runtime().instances().size();
    clothesCheck(countAfterFail == initialCount + 1u,
                 "failed equip leaves active outfit unchanged");

    // Hidden > show; remove selected; clear outfit.
    controller.selectEquippedInstance(hoodieId);
    clothesCheck(controller.toggleInstanceVisible(hoodieId),
                 "toggle equipped garment visibility off");
    clothesCheck(!controller.isInstanceVisible(hoodieId),
                 "hidden garment reports invisible");
    clothesCheck(controller.toggleInstanceVisible(hoodieId) &&
                     controller.isInstanceVisible(hoodieId),
                 "toggle restores visibility");
    clothesCheck(controller.removeSelectedInstance(),
                 "remove selected garment succeeds");
    clothesCheck(controller.runtime().instanceConfig(hoodieId) == nullptr,
                 "removed garment absent from runtime");
    clothesCheck(controller.clearOutfit() &&
                     controller.runtime().instances().empty(),
                 "clear outfit removes all garments");
    clothesCheck(controller.visibleActiveInstanceIds().empty(),
                 "empty outfit has no visible active instances");
    clothesCheck(controller.composeRender({}, {}, &error),
                 "compose render with empty body/outfit succeeds");
    clothesCheck(controller.renderWords().empty() &&
                     controller.renderBodies().empty(),
                 "empty outfit produces empty packed render stream");
}

static void testGeometryAndFitEditing() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "configure for geometry/fit editing");
    // Select the equipped T-shirt so edits act on the active outfit.
    controller.selectEquippedInstance("garment.top.tshirt.crew");
    const GarmentGeometryTemplate* before =
        controller.runtime().fittedTemplate("garment.top.tshirt.crew");
    clothesCheck(before && before->valid(), "baseline fitted T-shirt valid");
    const uint64_t beforeHash = before ? before->computeContentHash() : 0;
    const uint32_t fitBuildsBefore = controller.runtime().fitBuildCount();
    const uint32_t materialBuildsBefore = controller.runtime().materialBuildCount();

    // Contextual controls: upper garment has torso/sleeve, not shoe/pocket.
    vector<ClothesLabGeometryControl> controls =
        controller.selectedGeometryControls();
    clothesCheck(!controls.empty(), "T-shirt exposes contextual geometry controls");
    bool hasTorsoLength = false, hasSleeveLength = false, hasShoeSole = false;
    for (const ClothesLabGeometryControl& control : controls) {
        if (control.componentId == "torso" && control.parameter == "length")
            hasTorsoLength = true;
        if (control.componentId == "sleeve" && control.parameter == "length")
            hasSleeveLength = true;
        if (control.componentId == "sole" ||
            control.label.find("Sole") != string::npos)
            hasShoeSole = true;
    }
    clothesCheck(hasTorsoLength && hasSleeveLength,
                 "T-shirt exposes torso and sleeve length controls");
    clothesCheck(!hasShoeSole, "T-shirt exposes no footwear controls");

    // Geometry override updates actual fitted geometry.
    clothesCheck(controller.setSelectedGeometryOverride(
                     "torso", "length", 0.68f, &error),
                 "set torso length override: " + error);
    clothesCheck(controller.runtime().fitBuildCount() == fitBuildsBefore + 1u,
                 "geometry edit rebuilds fitted garment geometry");
    clothesCheck(controller.runtime().materialBuildCount() == materialBuildsBefore,
                 "geometry edit does not rebuild materials");
    const GarmentGeometryTemplate* after =
        controller.runtime().fittedTemplate("garment.top.tshirt.crew");
    clothesCheck(after && after->valid() &&
                     after->computeContentHash() != beforeHash,
                 "geometry override changes fitted template content");
    clothesCheck(controller.runtime().effectiveDefinition(
                     "garment.top.tshirt.crew").findComponent("torso")
                     ->parameter("length", 0.58f) == 0.68f,
                 "effective definition reflects geometry override");
    controls = controller.selectedGeometryControls();
    bool markedOverride = false;
    for (const ClothesLabGeometryControl& control : controls)
        if (control.componentId == "torso" &&
            control.parameter == "length" && control.overridden)
            markedOverride = true;
    clothesCheck(markedOverride, "geometry control reports overridden state");
    clothesCheck(!controller.setSelectedGeometryOverride(
                     "torso", "notRealParameter", 1.0f, &error),
                 "invalid geometry parameter rejected");
    clothesCheck(!controller.setSelectedGeometryOverride(
                     "noSuchComponent", "length", 1.0f, &error),
                 "invalid geometry component rejected");
    clothesCheck(!controller.setSelectedGeometryOverride(
                     "torso", "length", std::nanf(""), &error),
                 "non-finite geometry value rejected");
    // Reset geometry only restores geometry, keeping fit/material edits.
    clothesCheck(controller.setSelectedFitProfile(GarmentFitProfile::Loose, &error),
                 "set fit profile before geometry reset");
    clothesCheck(controller.setSelectedMaterialColor(
                     "body", glm::vec3(0.2f, 0.5f, 0.8f), &error),
                 "set colour before geometry reset");
    clothesCheck(controller.resetSelectedGeometry(&error),
                 "reset geometry overrides: " + error);
    clothesCheck(controller.runtime().effectiveDefinition(
                     "garment.top.tshirt.crew").findComponent("torso")
                     ->parameter("length", 0.58f) != 0.68f,
                 "geometry reset restores component default");
    clothesCheck(controller.runtime().instanceConfig("garment.top.tshirt.crew")
                     ->fitProfileExplicit &&
                     controller.runtime().instanceConfig("garment.top.tshirt.crew")
                         ->fitProfile == GarmentFitProfile::Loose,
                 "geometry reset preserves fit profile");
    clothesCheck(controller.selectedMaterials()->find("body")->baseColor.b > 0.7f,
                 "geometry reset preserves material colour");

    // Fit editing changes fitted geometry and effective fit.
    const GarmentFitParameters* fit = controller.selectedEffectiveFit();
    clothesCheck(fit != nullptr, "effective fit available");
    const float chestBefore = fit ? fit->chestClearance : 0.0f;
    clothesCheck(controller.setSelectedFitOverride(
                     "chestClearance", 0.045f, &error),
                 "set chest clearance override: " + error);
    const GarmentFitParameters* fitAfter = controller.selectedEffectiveFit();
    clothesCheck(fitAfter && fitAfter->chestClearance >
                                 chestBefore + 0.005f,
                 "fit override increases effective chest clearance");
    clothesCheck(!controller.setSelectedFitOverride(
                     "bogusFitParam", 1.0f, &error),
                 "invalid fit override key rejected");
    clothesCheck(controller.setSelectedFitProfile(
                     GarmentFitProfile::Regular, &error),
                 "restore regular fit profile");
    clothesCheck(controller.resetSelectedFit(&error),
                 "reset fit clears explicit profile and overrides: " + error);
    const GarmentInstanceConfig* config =
        controller.runtime().instanceConfig("garment.top.tshirt.crew");
    clothesCheck(config && !config->fitProfileExplicit &&
                     config->fitOverrides.empty(),
                 "fit reset clears only fit fields");
    clothesCheck(config && !config->geometryOverrides.empty() == false,
                 "fit reset leaves geometry reset state untouched");
    clothesCheck(config && !config->materialOverrides.empty(),
                 "fit reset preserves material overrides");

    // Material editing: no geometry rebuild, material set updates.
    const uint32_t fitCount = controller.runtime().fitBuildCount();
    const uint32_t matCount = controller.runtime().materialBuildCount();
    const uint32_t updateBefore = controller.runtime().materialUpdateCount();
    clothesCheck(controller.setSelectedMaterialProfile("body", "linen", &error),
                 "material profile edit: " + error);
    clothesCheck(controller.setSelectedMaterialColor(
                     "body", glm::vec3(0.18f, 0.32f, 0.68f), &error),
                 "material colour edit");
    clothesCheck(controller.setSelectedMaterialRoughness("body", 0.62f, &error),
                 "material roughness edit");
    clothesCheck(controller.setSelectedMaterialSurfaceDetail("body", 1.35f, &error),
                 "material surface detail edit");
    clothesCheck(controller.setSelectedMaterialTextileScale("body", 190.0f, &error),
                 "material textile scale edit");
    clothesCheck(controller.setSelectedMaterialBumpStrength("body", 0.45f, &error),
                 "material bump strength edit");
    clothesCheck(controller.setSelectedMaterialNormalStrength("body", 0.55f, &error),
                 "material normal strength edit");
    clothesCheck(controller.setSelectedMaterialPattern(
                     "body", GarmentFabricPattern::KnitStitch, &error),
                 "material pattern edit");
    clothesCheck(controller.setSelectedMaterialWearEnabled("body", false, &error),
                 "material wear toggle");
    clothesCheck(controller.runtime().fitBuildCount() == fitCount,
                 "material-only edits never rebuild geometry");
    clothesCheck(controller.runtime().materialBuildCount() >= matCount &&
                     controller.runtime().materialUpdateCount() > updateBefore,
                 "material-only edits rebuild material data without geometry");
    const GarmentFabricMaterial* material =
        controller.selectedMaterials()->find("body");
    clothesCheck(material && material->profileId == "linen" &&
                     std::abs(material->baseColor.b - 0.68f) < 0.01f &&
                     std::abs(material->roughness - 0.62f) < 0.01f &&
                     std::abs(material->surfaceDetailIntensity - 1.35f) < 0.01f &&
                     std::abs(material->weaveScale - 190.0f) < 1.0f &&
                     std::abs(material->bumpStrength - 0.45f) < 0.01f &&
                     std::abs(material->normalStrength - 0.55f) < 0.01f &&
                     material->pattern == GarmentFabricPattern::KnitStitch &&
                     !material->wearEnabled,
                 "edited material fields resolved into material set");
    clothesCheck(!controller.setSelectedMaterialProfile(
                     "body", "not-a-fabric", &error),
                 "unknown fabric profile rejected");
    clothesCheck(!controller.setSelectedMaterialColor(
                     "body", glm::vec3(1.5f, 0.0f, 0.0f), &error),
                 "out-of-range material colour rejected");
    clothesCheck(!controller.setSelectedMaterialRoughness(
                     "body", 2.0f, &error),
                 "out-of-range roughness rejected");
    clothesCheck(controller.colorSwatches().size() >= 6u,
                 "predefined colour swatches available");
    clothesCheck(controller.resetSelectedAppearance(&error),
                 "reset appearance: " + error);
    clothesCheck(controller.runtime().instanceConfig("garment.top.tshirt.crew")
                     ->materialOverrides.empty(),
                 "reset appearance clears only material overrides");
    // Reset one garment defaults does not affect unrelated garments.
    clothesCheck(controller.setSelectedGeometryOverride(
                     "torso", "widthScale", 1.15f, &error),
                 "set geometry on T-shirt");
    clothesCheck(controller.setSelectedFitProfile(GarmentFitProfile::Loose, &error),
                 "set fit on T-shirt");
    controller.selectEquippedInstance("garment.bottom.jeans.regular");
    clothesCheck(controller.setSelectedMaterialColor(
                     "body", glm::vec3(0.1f, 0.15f, 0.3f), &error),
                 "edit jeans colour");
    controller.selectEquippedInstance("garment.top.tshirt.crew");
    clothesCheck(controller.resetSelectedGarmentDefaults(&error),
                 "reset T-shirt defaults: " + error);
    const GarmentInstanceConfig* resetTee =
        controller.runtime().instanceConfig("garment.top.tshirt.crew");
    clothesCheck(resetTee && resetTee->fitOverrides.empty() &&
                     resetTee->geometryOverrides.empty() &&
                     resetTee->materialOverrides.empty() &&
                     !resetTee->fitProfileExplicit,
                 "reset garment clears fit/geometry/appearance for that garment");
    clothesCheck(controller.runtime().instanceConfig("garment.bottom.jeans.regular")
                     ->materialOverrides.size() > 0u,
                 "reset garment leaves unrelated jeans config untouched");

    // Contextual controls for non-sleeved accessory have no sleeve entries.
    controller.selectCatalogueEntry("garment.acc.belt.classic");
    clothesCheck(controller.previewSelected(&error),
                 "preview belt for contextual controls");
    controls = controller.selectedGeometryControls();
    bool beltHasSleeve = false, beltHasBand = false;
    for (const ClothesLabGeometryControl& control : controls) {
        if (control.label.find("Sleeve") != string::npos) beltHasSleeve = true;
        if (control.componentId == "band" &&
            control.parameter == "height") beltHasBand = true;
    }
    clothesCheck(!beltHasSleeve && beltHasBand,
                 "belt exposes band controls and no sleeve controls");
    clothesCheck(controller.previewInstanceConfig() &&
                     controller.selectedMaterials() != nullptr,
                 "preview materials available for appearance editing");
}

static void testOutfitLibraryAndLayers() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "configure for library/layer test");
    const auto tempDir =
        std::filesystem::temp_directory_path() / "clothes_lab_phase7_outfits";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    clothesCheck(controller.saveCurrentOutfit("outfit.lab.custom",
                                              "Lab Custom",
                                              "Saved from editor", false,
                                              &error),
                 "save current outfit into library: " + error);
    clothesCheck(controller.outfitLibrary().find("outfit.lab.custom") != nullptr,
                 "saved outfit found in library");
    clothesCheck(!controller.saveCurrentOutfit("outfit.lab.custom",
                                               "Duplicate", "", false, &error),
                 "saving same ID without overwrite rejected");
    clothesCheck(controller.saveCurrentOutfit("outfit.lab.custom",
                                              "Lab Custom Edited", "", true,
                                              &error),
                 "overwrite existing saved outfit succeeds");
    clothesCheck(controller.outfitLibrary().find("outfit.lab.custom")->name ==
                     "Lab Custom Edited",
                 "overwritten outfit metadata updated");

    clothesCheck(controller.duplicateOutfit("outfit.casual", "outfit.lab.clone",
                                            "Casual Clone", &error),
                 "duplicate outfit: " + error);
    const uint64_t originalHash =
        controller.outfitLibrary().find("outfit.casual")->contentHash();
    // Edit active outfit after duplicating, then verify original preset is intact.
    controller.selectEquippedInstance("garment.top.tshirt.crew");
    clothesCheck(controller.setSelectedMaterialColor(
                     "body", glm::vec3(0.9f, 0.2f, 0.2f), &error),
                 "edit active outfit before checking clone");
    clothesCheck(controller.outfitLibrary().find("outfit.casual")->contentHash() ==
                     originalHash,
                 "editing active runtime does not mutate saved preset");
    clothesCheck(controller.saveCurrentOutfit("outfit.lab.saved",
                                              "Saved Red", "", false, &error),
                 "save edited outfit");
    // Save/reload directory roundtrip.
    clothesCheck(controller.saveOutfitsToDirectory(tempDir.string(), &error),
                 "save outfit library directory: " + error);
    clothesCheck(std::filesystem::exists(tempDir / "outfit.lab.saved.vkoutfit"),
                 "saved outfit .vkoutfit file exists");
    controller.resetOutfitLibraryDefaults();
    clothesCheck(controller.outfitLibrary().find("outfit.lab.saved") == nullptr,
                 "reset defaults removes custom saved outfits");
    clothesCheck(controller.loadOutfitsFromDirectory(tempDir.string(), &error),
                 "load outfit library from directory: " + error);
    clothesCheck(controller.outfitLibrary().find("outfit.lab.saved") != nullptr &&
                     controller.outfitLibrary().find("outfit.lab.clone") != nullptr,
                 "directory reload preserves saved outfits");

    // Load saved red outfit and verify reconstructed overrides.
    clothesCheck(controller.loadSavedOutfit("outfit.lab.saved", true, &error),
                 "load saved outfit: " + error);
    const GarmentMaterialSet* loadedMats =
        controller.runtime().materials("garment.top.tshirt.crew");
    clothesCheck(loadedMats && loadedMats->find("body") &&
                     loadedMats->find("body")->baseColor.r > 0.85f,
                 "loaded outfit restores material override");
    clothesCheck(controller.renameOutfit("outfit.lab.saved", "Saved Red Renamed",
                                         &error),
                 "rename saved outfit: " + error);
    clothesCheck(controller.outfitLibrary().find("outfit.lab.saved")->name ==
                     "Saved Red Renamed",
                 "renamed outfit name persisted");
    clothesCheck(controller.deleteOutfit("outfit.lab.clone"),
                 "delete saved outfit");
    clothesCheck(controller.outfitLibrary().find("outfit.lab.clone") == nullptr,
                 "deleted outfit removed");
    clothesCheck(!controller.loadSavedOutfit("outfit.lab.clone", true, &error),
                 "loading deleted outfit fails gracefully");
    // Failed load with incompatible outfit leaves active runtime untouched.
    const uint64_t activeHash =
        controller.runtime().toOutfitDefinition("active", "active").contentHash();
    OutfitDefinition broken = *controller.outfitLibrary().find("outfit.casual");
    broken.id = "outfit.lab.broken";
    broken.name = "Broken";
    // Add an invalid garment ID directly via library? add validates only keys;
    // outfit definition validate passes, runtime load rejects unknown catalogue.
    broken.instances[0].garmentId = "garment.missing.inst";
    OutfitLibrary& mutableLib =
        const_cast<OutfitLibrary&>(controller.outfitLibrary());
    clothesCheck(mutableLib.add(broken, false, &error),
                 "broken outfit accepted as data-only library entry");
    clothesCheck(!controller.loadSavedOutfit("outfit.lab.broken", true, &error),
                 "loading outfit with missing catalogue garment rejected");
    clothesCheck(controller.runtime().toOutfitDefinition("active", "active")
                     .contentHash() == activeHash,
                 "failed outfit load leaves active runtime unchanged");
    std::filesystem::remove_all(tempDir, ec);

    // Layer inspection modes filter only transiently.
    clothesCheck(controller.loadSavedOutfit("outfit.winter", true, &error),
                 "load winter outfit for layer tests");
    const auto& instances = controller.runtime().instances();
    clothesCheck(instances.size() == 6,
                 "winter outfit has six equipped garments");
    clothesCheck(controller.visibleActiveInstanceIds().size() == 6,
                 "full outfit renders all six garments");
    const string shirtId = "garment.top.shirt.classic";
    const string sweaterId = "garment.top.sweater.crew";
    const string coatId = "garment.top.coat.winter";
    const string trousersId = "garment.bottom.trousers.straight";
    const string bootsId = "garment.foot.boot.ankle";
    const string scarfId = "garment.acc.scarf.wrap";
    controller.selectEquippedInstance(coatId);
    controller.setLayerMode(ClothesLabLayerMode::HideInnerLayers);
    vector<string> visible = controller.visibleActiveInstanceIds();
    clothesCheck(!containsId(visible, shirtId) &&
                     !containsId(visible, sweaterId) &&
                     containsId(visible, coatId) &&
                     containsId(visible, trousersId) &&
                     containsId(visible, bootsId) &&
                     containsId(visible, scarfId),
                 "hide-inner hides base/inner/mid layers but keeps outer/lower/foot/accessories");
    controller.setLayerMode(ClothesLabLayerMode::HideOuterLayers);
    visible = controller.visibleActiveInstanceIds();
    clothesCheck(!containsId(visible, coatId) &&
                     containsId(visible, shirtId) &&
                     containsId(visible, sweaterId),
                 "hide-outer hides outer-layer coat");
    controller.setLayerMode(ClothesLabLayerMode::ShowOnlySelected);
    visible = controller.visibleActiveInstanceIds();
    clothesCheck(visible.size() == 1u && visible[0] == coatId,
                 "show-only-selected isolates selected coat");
    controller.setLayerMode(ClothesLabLayerMode::RevealBody);
    clothesCheck(controller.visibleActiveInstanceIds().empty(),
                 "reveal-body hides all active garments");
    controller.setLayerMode(ClothesLabLayerMode::FullOutfit);
    clothesCheck(controller.runtime().instances().size() == 6u,
                 "layer isolation never deletes garments from runtime");
    controller.selectEquippedInstance(coatId);
    clothesCheck(controller.toggleInstanceVisible(coatId),
                 "hide individual coat");
    visible = controller.visibleActiveInstanceIds();
    clothesCheck(!containsId(visible, coatId) &&
                     containsId(visible, shirtId),
                 "individual hide affects only that layer");
    controller.toggleInstanceVisible(coatId);

    // Display modes and packed render state.
    CharacterSkeleton skeleton;
    SkeletonPose restPose;
    BodyProportions proportions;
    clothesCheck(controller.composeRender({}, {}, &error),
                 "compose render normal with empty base stream");
    clothesCheck(controller.renderStats().garmentBodyCount == 6u &&
                     !controller.renderWords().empty(),
                 "normal render composes garment stream");
    // Build a small fake base body/word stream to verify base preservation.
    DynamicSdfBodyGpu baseBody{};
    baseBody.boundsMin = glm::vec4(-1.0f, 0.0f, -1.0f, 1.0f);
    baseBody.boundsMax = glm::vec4(1.0f, 2.0f, 1.0f, 1.0f);
    baseBody.meta = glm::uvec4(123u, 0u, 0u, DynamicSdfBodyGpu::kBox);
    vector<DynamicSdfBodyGpu> baseBodies = {baseBody};
    vector<glm::vec4> baseWords = {glm::vec4(1.0f, 2.0f, 3.0f, 4.0f)};
    clothesCheck(controller.composeRender(baseBodies, baseWords, &error),
                 "compose normal render with base character stream");
    const ClothesLabRenderStats stats = controller.renderStats();
    clothesCheck(stats.baseBodyCount == 1u &&
                     stats.garmentBodyCount == 6u &&
                     stats.primitiveCount > 0u &&
                     stats.fabricRecordCount > 0u,
                 "packed render includes base body and six garment fields");
    clothesCheck(controller.renderBodies().size() == 7u,
                 "one dynamic body record added per visible garment");
    clothesCheck(controller.renderWords().size() >= 2u &&
                     controller.renderWords()[0] == baseWords[0],
                 "base character words preserved at start of packed stream");
    bool allGarmentFlagged = true;
    std::set<uint32_t> tableOffsets;
    for (size_t i = 1; i < controller.renderBodies().size(); ++i) {
        const DynamicSdfBodyGpu& body = controller.renderBodies()[i];
        if (body.meta.w != DynamicSdfBodyGpu::kCharacterField ||
            body.meta.y != 1u) {
            allGarmentFlagged = false;
            break;
        }
        const uint32_t table = static_cast<uint32_t>(body.cutMax.z + 0.5f);
        tableOffsets.insert(table);
        if (table + 6u > controller.renderWords().size()) allGarmentFlagged = false;
    }
    clothesCheck(allGarmentFlagged && tableOffsets.size() == 6u,
                 "all garment bodies carry garment flag and distinct fabric tables");
    // Fabric table contains the edited urban material record (dark/colored).
    bool foundFabricTable = false;
    for (uint32_t offset : tableOffsets) {
        if (offset + 5u < controller.renderWords().size()) {
            const glm::vec4& colorRough = controller.renderWords()[offset];
            if (colorRough.w > 0.02f && colorRough.w < 1.0f)
                foundFabricTable = true;
        }
    }
    clothesCheck(foundFabricTable, "fabric records contain valid colour/roughness");
    // CPU parity: decode each garment body's packed field with the existing
    // CharacterSdfModel packed-word decoder and compare to fitted template.
    bool parityOk = true;
    for (const std::string& id : controller.visibleActiveInstanceIds()) {
        const GarmentGeometryTemplate* tpl =
            controller.runtime().posedTemplate(id);
        if (!tpl || !tpl->valid()) tpl = controller.runtime().fittedTemplate(id);
        if (!tpl || !tpl->valid()) { parityOk = false; break; }
        // Find matching body by seed order/instance; verify at bounds center.
        const glm::vec3 sample = 0.5f * (tpl->boundsMin + tpl->boundsMax);
        bool foundMatching = false;
        for (size_t bi = 1; bi < controller.renderBodies().size(); ++bi) {
            const DynamicSdfBodyGpu& body = controller.renderBodies()[bi];
            if (std::abs(body.boundsMin.x - tpl->boundsMin.x) > 1e-4f ||
                std::abs(body.boundsMax.y - tpl->boundsMax.y) > 1e-4f)
                continue;
            CharacterSdfPackedField field;
            field.valid = true;
            field.primitiveOffset = static_cast<uint32_t>(body.cutMin.x + 0.5f);
            field.sweepOffset = static_cast<uint32_t>(body.cutMin.y + 0.5f);
            field.primitiveNodeOffset = static_cast<uint32_t>(body.cutMin.z + 0.5f);
            field.groupOffset = static_cast<uint32_t>(body.cutMin.w + 0.5f);
            field.groupNodeOffset = static_cast<uint32_t>(body.cutMax.x + 0.5f);
            field.groupRoot = static_cast<uint32_t>(body.cutMax.y + 0.5f);
            field.groupNodeCount = static_cast<uint32_t>(body.cutMax.w + 0.5f);
            field.primitiveCount = static_cast<uint32_t>(body.shape.x + 0.5f);
            field.sweepCount = static_cast<uint32_t>(body.shape.y + 0.5f);
            field.primitiveNodeCount = static_cast<uint32_t>(body.shape.z + 0.5f);
            field.groupCount = static_cast<uint32_t>(body.shape.w + 0.5f);
            const float packedD = CharacterSdfModel::evaluatePackedWords(
                controller.renderWords(), field, sample,
                kAllAnatomicalLayersMask);
            const float tplD = tpl->evaluate(sample);
            if (!std::isfinite(packedD) ||
                std::abs(packedD - tplD) > 2.0e-3f) {
                parityOk = false;
                break;
            }
            foundMatching = true;
            break;
        }
        if (!foundMatching) parityOk = false;
    }
    clothesCheck(parityOk,
                 "packed garment fields evaluate identically through existing word decoder");

    controller.setDisplayMode(ClothesLabDisplayMode::BodyOnly);
    clothesCheck(controller.composeRender(baseBodies, baseWords, &error),
                 "compose body-only render");
    clothesCheck(controller.renderStats().garmentBodyCount == 0u &&
                     controller.renderBodies().size() == 1u,
                 "body-only mode renders only character body");
    controller.setDisplayMode(ClothesLabDisplayMode::GarmentOnly);
    clothesCheck(controller.composeRender(baseBodies, baseWords, &error),
                 "compose garment-only render");
    clothesCheck(controller.renderStats().baseBodyCount == 0u &&
                     controller.renderStats().garmentBodyCount == 6u,
                 "garment-only mode omits body and keeps garments");
    controller.setDisplayMode(ClothesLabDisplayMode::Normal);

    // Preview overlay is packed as a distinct preview body.
    controller.selectCatalogueEntry("garment.top.sweater.crew");
    clothesCheck(controller.previewSelected(&error),
                 "preview sweater for render check");
    clothesCheck(controller.composeRender(baseBodies, baseWords, &error),
                 "compose render with preview overlay");
    clothesCheck(controller.renderStats().previewBodyCount == 1u &&
                     controller.renderStats().garmentBodyCount == 6u,
                 "preview adds one preview body without changing active garments");
    controller.setDisplayMode(ClothesLabDisplayMode::BodyOnly);
    clothesCheck(controller.composeRender(baseBodies, baseWords, &error),
                 "compose body-only with preview");
    clothesCheck(controller.renderStats().previewBodyCount == 0u,
                 "body-only mode excludes preview garment");
    controller.setDisplayMode(ClothesLabDisplayMode::Normal);

    // Camera views, character rotation and serialized scene records.
    const uint32_t serial = controller.cameraRequestSerial();
    controller.requestCameraView(ClothesLabCameraView::CloseUpTorso);
    clothesCheck(controller.cameraView() == ClothesLabCameraView::CloseUpTorso &&
                     controller.cameraRequestSerial() == serial + 1u,
                 "camera view requests bump serial for app application");
    controller.setCharacterRotationDeg(390.0f);
    clothesCheck(std::abs(controller.characterRotationDeg() - 30.0f) < 1e-3f,
                 "character rotation normalised to (-180, 180]");
}

static void testAnimationAndBodySync() {
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.urban", "", &error),
                 "configure for animation/body test");
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    GarmentBodyMeasurements body =
        GarmentBodyMeasurements::fromRestPose(skeleton, proportions);
    clothesCheck(controller.updateBody(body, &error),
                 "body sync with default measurements: " + error);
    const uint32_t fitBuildsBefore = controller.runtime().fitBuildCount();
    clothesCheck(controller.updateBody(body, &error),
                 "identical body sync succeeds");
    clothesCheck(controller.runtime().fitBuildCount() == fitBuildsBefore,
                 "identical body sync refits no garment");
    GarmentBodyMeasurements wider = body;
    wider.chestWidth += 0.05f;
    wider.hipWidth += 0.04f;
    wider.sanitize();
    clothesCheck(controller.updateBody(wider, &error),
                 "wider body sync: " + error);
    clothesCheck(controller.runtime().fitBuildCount() > fitBuildsBefore,
                 "body proportion update refits affected garments");
    clothesCheck(controller.bodyRevision() == 1u,
                 "body revision increments only on real changes");

    SkeletonPose pose;
    clothesCheck(controller.updatePose(skeleton, pose, &error),
                 "update outfit deformation at rest pose: " + error);
    // All animation presets generate finite, deterministic poses and deform.
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(ClothesLabAnimationPreset::Count); ++i) {
        const auto preset = static_cast<ClothesLabAnimationPreset>(i);
        controller.setAnimationPreset(preset);
        SkeletonPose out;
        controller.computePreviewPose(skeleton, pose, 0.35, out);
        bool finite = true;
        for (const glm::quat& q : out.localRotations)
            if (!std::isfinite(q.w) || !std::isfinite(q.x)) finite = false;
        clothesCheck(finite, std::string("finite pose for ") +
                                 clothesLabAnimationPresetDisplayName(preset));
        clothesCheck(controller.updatePose(skeleton, out, &error),
                     std::string("deformed outfit for ") +
                         clothesLabAnimationPresetDisplayName(preset) +
                         ": " + error);
        for (const GarmentInstanceConfig& config :
             controller.runtime().instances()) {
            const GarmentGeometryTemplate* posed =
                controller.runtime().posedTemplate(config.instanceId);
            clothesCheck(posed && posed->valid(),
                         std::string("valid posed garment for ") +
                             clothesLabAnimationPresetDisplayName(preset));
        }
        SkeletonPose out2;
        controller.computePreviewPose(skeleton, pose, 0.35, out2);
        uint64_t hashA = 0, hashB = 0;
        for (size_t bi = 0; bi < kCharacterBoneCount; ++bi) {
            hashA = hashA * 1315423911ull + static_cast<uint64_t>(
                std::llround(out.localRotations[bi].w * 1e5f));
            hashB = hashB * 1315423911ull + static_cast<uint64_t>(
                std::llround(out2.localRotations[bi].w * 1e5f));
        }
        clothesCheck(hashA == hashB,
                     std::string("deterministic pose for ") +
                         clothesLabAnimationPresetDisplayName(preset));
    }
    // Walking time advances in-place and playing loops.
    controller.setAnimationPreset(ClothesLabAnimationPreset::Walking);
    controller.setAnimationPlaying(true);
    clothesCheck(controller.animationPlaying(), "animation playback active");
    const double t0 = controller.animationTime();
    controller.advanceAnimation(0.5f);
    clothesCheck(std::abs(controller.animationTime() - (t0 + 0.5)) < 1e-5,
                 "animation time advances while playing");
    SkeletonPose walkA, walkB;
    controller.computePreviewPose(skeleton, pose, 0.0, walkA);
    controller.computePreviewPose(skeleton, pose, 0.5, walkB);
    clothesCheck(std::abs(walkA.localRotations[static_cast<size_t>(
                     CharacterBoneId::LeftHip)].w -
                 walkB.localRotations[static_cast<size_t>(
                     CharacterBoneId::LeftHip)].w) > 1.0e-4f,
                 "walking evaluates different leg poses over time");
    clothesCheck(std::abs(walkA.rootPosition.z) < 1e-5f &&
                     std::abs(walkB.rootPosition.z) < 1e-5f,
                 "walking preview stays in place for inspection");
    controller.setAnimationPlaying(false);
    const double pausedAt = controller.animationTime();
    controller.advanceAnimation(1.0f);
    clothesCheck(std::abs(controller.animationTime() - pausedAt) < 1e-6,
                 "paused animation does not advance");
    controller.seekAnimation(1.25);
    clothesCheck(std::abs(controller.animationTime() - 1.25) < 1e-6,
                 "animation seek sets exact time");
    controller.resetAnimation();
    clothesCheck(controller.animationTime() == 0.0 &&
                     !controller.animationPlaying(),
                 "animation reset returns to time zero paused");
    controller.setAnimationPreset(ClothesLabAnimationPreset::ArmsRaised);
    controller.setCharacterRotationDeg(45.0f);
    SkeletonPose rotated;
    controller.computePreviewPose(skeleton, pose, 0.0, rotated);
    const float yaw = glm::degrees(2.0f * std::atan2(rotated.rootRotation.y,
                                                     rotated.rootRotation.w));
    clothesCheck(std::abs(yaw - 45.0f) < 1.0f,
                 "character rotation applied to pose root orientation");
}

int main() {
    testConfigureAndCatalogueBrowsing();
    testPreviewEquipReplaceWorkflow();
    testGeometryAndFitEditing();
    testOutfitLibraryAndLayers();
    testAnimationAndBodySync();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
