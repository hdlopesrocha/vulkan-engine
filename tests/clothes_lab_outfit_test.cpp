// CPU contract test for Clothes Lab Phase 6 garment layering and outfit
// management: construction, compatibility, layer relationships, inter-garment
// clearance accumulation, incremental fitting, editing operations, saved
// outfits/serialization, cross-character reuse and animation coherence.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/OutfitDefinition.hpp"
#include "src/core/clothing/OutfitLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static bool findIssue(const OutfitValidationReport& report,
                      const std::string& code, const std::string& garmentA = {},
                      const std::string& garmentB = {}) {
    for (const OutfitValidationIssue& issue : report.issues) {
        if (issue.code != code) continue;
        if (!garmentA.empty() && issue.garmentA != garmentA) continue;
        if (!garmentB.empty() && issue.garmentB != garmentB) continue;
        return true;
    }
    return false;
}

static void testOutfitPresetsAndLayerOrder(const GarmentCatalogue& catalogue,
                                           const GarmentFabricLibrary& fabrics) {
    OutfitLibrary outfits = OutfitLibrary::createBuiltin();
    clothesCheck(outfits.size() == 5, "five built-in outfit presets exist");
    for (const char* id : {"outfit.casual", "outfit.winter", "outfit.sport",
                           "outfit.urban", "outfit.formal"})
        clothesCheck(outfits.find(id) != nullptr,
                     string("built-in outfit present: ") + id);
    const OutfitDefinition* casual = outfits.find("outfit.casual");
    const OutfitDefinition* winter = outfits.find("outfit.winter");
    const OutfitDefinition* sport = outfits.find("outfit.sport");
    const OutfitDefinition* urban = outfits.find("outfit.urban");
    const OutfitDefinition* formal = outfits.find("outfit.formal");
    clothesCheck(casual && casual->instances.size() == 4,
                 "casual outfit: T-shirt, jeans, sneakers, belt");
    clothesCheck(winter && winter->instances.size() == 6,
                 "winter outfit: shirt, sweater, coat, trousers, boots, scarf");
    clothesCheck(sport && sport->instances.size() == 3,
                 "sport outfit: shirt, shorts, running shoes");
    clothesCheck(urban && urban->instances.size() == 5,
                 "urban outfit: T-shirt, hoodie, cargo trousers, high-tops, cap");
    clothesCheck(formal && formal->instances.size() == 4,
                 "formal outfit: formal shirt, formal trousers, formal shoes, belt");

    for (const OutfitDefinition* outfit : {casual, winter, sport, urban, formal}) {
        if (!outfit) continue;
        OutfitRuntime runtime(catalogue, fabrics);
        string error;
        OutfitValidationReport report;
        clothesCheck(runtime.loadOutfit(*outfit, true, &error, &report),
                     outfit->id + " loads into runtime: " + error);
        clothesCheck(runtime.instances().size() == outfit->instances.size(),
                     outfit->id + " equips every instance");
        clothesCheck(runtime.fitAll(&error),
                     outfit->id + " fits all garment layers: " + error);
        OutfitValidationReport validation = runtime.validate();
        clothesCheck(validation.valid(),
                     outfit->id + " validates without errors: " +
                         validation.summary());
        for (const GarmentInstanceConfig& config : runtime.instances()) {
            const GarmentGeometryTemplate* fitted =
                runtime.fittedTemplate(config.instanceId);
            clothesCheck(fitted && fitted->valid(),
                         outfit->id + " fitted template valid for " +
                             config.instanceId);
            const GarmentMaterialSet* mats = runtime.materials(config.instanceId);
            clothesCheck(mats && mats->size() > 0,
                         outfit->id + " material set resolved for " +
                             config.instanceId);
        }
    }

    // Casual layer order / replacements / belt relationship.
    OutfitRuntime casualRuntime(catalogue, fabrics);
    string error;
    clothesCheck(casualRuntime.loadOutfit(*casual, true, &error),
                 "casual outfit loads");
    const std::vector<std::string> order = casualRuntime.layerOrder();
    clothesCheck(order.size() == 4, "casual layer order has four garments");
    const auto beltPos = std::find(order.begin(), order.end(),
                                   "garment.acc.belt.classic");
    const auto jeansPos = std::find(order.begin(), order.end(),
                                    "garment.bottom.jeans.regular");
    clothesCheck(beltPos != order.end() && jeansPos != order.end() &&
                     beltPos > jeansPos,
                 "belt sits above trouser waistband in layer order");
    const std::vector<std::string> waistOrder =
        casualRuntime.layerOrderForRegion(GarmentBodyRegion::Waist);
    clothesCheck(!waistOrder.empty() &&
                     waistOrder.back() == "garment.acc.belt.classic",
                 "per-region waist order ends with belt over waistband");
    const std::vector<std::string> torsoOrder =
        casualRuntime.layerOrderForRegion(GarmentBodyRegion::Chest);
    clothesCheck(std::find(torsoOrder.begin(), torsoOrder.end(),
                           "garment.acc.belt.classic") == torsoOrder.end(),
                 "belt not present in chest-region layer order");

    // Replacing T-shirt does not touch trousers/shoes/belt.
    clothesCheck(casualRuntime.replace("garment.top.tshirt.crew",
                                       "garment.top.shirt.classic", true,
                                       &error),
                 "replace T-shirt with shirt: " + error);
    const GarmentInstanceConfig* replaced =
        casualRuntime.instanceConfig("garment.top.tshirt.crew");
    clothesCheck(replaced && replaced->garmentId == "garment.top.shirt.classic" &&
                     casualRuntime.instanceConfig("garment.bottom.jeans.regular") != nullptr &&
                     casualRuntime.instanceConfig("garment.foot.sneaker.low") != nullptr &&
                     casualRuntime.instanceConfig("garment.acc.belt.classic") != nullptr,
                 "replacement updates garment while preserving trousers, shoes and belt");
    clothesCheck(casualRuntime.instances().size() == 4,
                 "replacement keeps outfit instance count stable");
    // Failed replacement leaves unchanged.
    const size_t before = casualRuntime.instances().size();
    clothesCheck(!casualRuntime.replace("garment.bottom.jeans.regular",
                                        "garment.does.not.exist", true, &error),
                 "replace with missing catalogue ID fails");
    clothesCheck(casualRuntime.instances().size() == before &&
                     casualRuntime.instanceConfig("garment.bottom.jeans.regular") != nullptr,
                 "failed replacement leaves active outfit unchanged");

    // Winter: scarf inside/outside collar changes layering order & clearance.
    OutfitRuntime winterRuntime(catalogue, fabrics);
    clothesCheck(winterRuntime.loadOutfit(*winter, true, &error),
                 "winter outfit loads");
    clothesCheck(winterRuntime.fitAll(&error), "winter fits: " + error);
    clothesCheck(winterRuntime.setLayerPriorityOffset(
                     "garment.acc.scarf.wrap", -20, &error),
                 "scarf layer offset applied: " + error);
    const auto neckOrder =
        winterRuntime.layerOrderForRegion(GarmentBodyRegion::Neck);
    const auto scarfIt = std::find(neckOrder.begin(), neckOrder.end(),
                                   "garment.acc.scarf.wrap");
    const auto coatIt = std::find(neckOrder.begin(), neckOrder.end(),
                                  "garment.top.coat.winter");
    clothesCheck(scarfIt != neckOrder.end() && coatIt != neckOrder.end() &&
                     scarfIt < coatIt,
                 "scarf layer offset places scarf beneath coat collar");
    clothesCheck(winterRuntime.fitAll(&error),
                 "winter refits with scarf inside collar: " + error);
    const GarmentFitParameters* coatFit =
        winterRuntime.effectiveFit("garment.top.coat.winter");
    const GarmentFitParameters* scarfFit =
        winterRuntime.effectiveFit("garment.acc.scarf.wrap");
    const GarmentDefinition& coatDef =
        catalogue.find("garment.top.coat.winter")->definition;
    const GarmentFitParameters coatBase = GarmentBodyFitter::resolveFit(
        coatDef, GarmentFitProfile::Loose);
    clothesCheck(coatFit && scarfFit, "effective fits available");
    if (coatFit && scarfFit) {
        clothesCheck(coatFit->shoulderClearance >
                         coatBase.shoulderClearance + 0.004f,
                     "coat collar clearance accounts inner scarf thickness when scarf is inside");
    }
    OutfitValidationReport winterValidation = winterRuntime.validate();
    clothesCheck(winterValidation.valid(),
                 "winter inside-scarf outfit validates: " +
                     winterValidation.summary());
}

static void testCompatibilityAndEditing(const GarmentCatalogue& catalogue,
                                        const GarmentFabricLibrary& fabrics) {
    OutfitRuntime runtime(catalogue, fabrics);
    string error;
    OutfitValidationReport report;
    // Equip base casual pieces.
    clothesCheck(runtime.equip("garment.top.tshirt.crew", "", nullptr, false,
                               &error),
                 "equip T-shirt");
    clothesCheck(runtime.equip("garment.bottom.jeans.regular", "", nullptr,
                               false, &error),
                 "equip jeans");
    // Incompatible duplicate lower body rejected without partial state.
    clothesCheck(!runtime.equip("garment.bottom.trousers.loose", "", nullptr,
                                false, &error),
                 "second lower-body garment rejected");
    clothesCheck(runtime.instances().size() == 2,
                 "failed equip leaves outfit unchanged");
    // Two T-shirts same slot incompatible.
    clothesCheck(!runtime.equip("garment.top.tshirt.vneck", "", nullptr, false,
                                &error),
                 "second T-shirt in same layer rejected");
    // Different upper subcategory same layer: allowed with adjustment warning.
    OutfitValidationReport shirtReport;
    clothesCheck(runtime.equip("garment.top.shirt.classic", "", nullptr, false,
                               &error, &shirtReport),
                 "shirt layered on same class T-shirt allowed with adjustment: " +
                     error);
    clothesCheck(!shirtReport.issues.empty(),
                 "same-layer adjustment warning reported");
    // T-shirt + hoodie allowed.
    OutfitValidationReport hoodieReport;
    clothesCheck(runtime.equip("garment.top.hoodie.pullover", "", nullptr,
                               false, &error, &hoodieReport),
                 "hoodie layers over shirt/T-shirt: " + error);
    clothesCheck(hoodieReport.issues.empty() ||
                     hoodieReport.valid(),
                 "hoodie allowed with no blocking issue");
    // Scarf allowed with adjustment; belt allowed; gloves allowed.
    OutfitValidationReport scarfReport;
    GarmentInstanceConfig beltConfig;
    beltConfig.instanceId = "belt";
    beltConfig.garmentId = "garment.acc.belt.classic";
    clothesCheck(runtime.equipConfig(beltConfig, false, &error, &report),
                 "belt equips with trousers: " + error);
    GarmentInstanceConfig scarfConfig;
    scarfConfig.instanceId = "scarf";
    scarfConfig.garmentId = "garment.acc.scarf.wrap";
    clothesCheck(runtime.equipConfig(scarfConfig, false, &error, &scarfReport),
                 "scarf equips with outerwear");
    clothesCheck(findIssue(scarfReport, "layering_adjustment", "scarf"),
                 "scarf/collar adjustment warning reported");
    GarmentInstanceConfig hatConfig;
    hatConfig.instanceId = "cap";
    hatConfig.garmentId = "garment.acc.cap.baseball";
    OutfitValidationReport hatReport;
    clothesCheck(runtime.equipConfig(hatConfig, false, &error, &hatReport),
                 "cap equips over hoodie with adjustment");
    clothesCheck(findIssue(hatReport, "layering_adjustment", "cap"),
                 "cap/hood adjustment warning reported");
    GarmentInstanceConfig gloveConfig;
    gloveConfig.instanceId = "gloves";
    gloveConfig.garmentId = "garment.acc.glove.classic";
    clothesCheck(runtime.equipConfig(gloveConfig, false, &error),
                 "gloves equip with sleeves");
    // Second accessory on same region rejected (second scarf).
    GarmentInstanceConfig scarf2 = scarfConfig;
    scarf2.instanceId = "scarf2";
    clothesCheck(!runtime.equipConfig(scarf2, false, &error),
                 "second scarf on same neck region rejected");
    // Two footwear conflict.
    GarmentInstanceConfig shoe1;
    shoe1.instanceId = "shoe1";
    shoe1.garmentId = "garment.foot.sneaker.low";
    GarmentInstanceConfig shoe2;
    shoe2.instanceId = "shoe2";
    shoe2.garmentId = "garment.foot.boot.ankle";
    clothesCheck(runtime.equipConfig(shoe1, false, &error),
                 "first footwear equips");
    OutfitValidationReport shoeReport;
    clothesCheck(!runtime.equipConfig(shoe2, false, &error, &shoeReport),
                 "second footwear rejected");
    clothesCheck(shoeReport.hasErrors(),
                 "footwear conflict reports error");
    // Outer over outer requires confirmation.
    OutfitRuntime outerRuntime(catalogue, fabrics);
    clothesCheck(outerRuntime.equip("garment.top.jacket.leather"),
                 "leather jacket equips");
    OutfitValidationReport confirmReport;
    clothesCheck(!outerRuntime.equip("garment.top.coat.winter", "", nullptr,
                                     false, &error, &confirmReport) &&
                     confirmReport.hasErrors() == false &&
                     findIssue(confirmReport, "layering_confirmation"),
                 "outer over outer reports requires-confirmation warning");
    // Explicit confirmRisk true allows it.
    clothesCheck(outerRuntime.equip("garment.top.coat.winter", "", nullptr,
                                    true, &error),
                 "outer over outer equips with confirmation: " + error);
    clothesCheck(outerRuntime.instances().size() == 2,
                 "confirmed outer combination present");
    // Compatibility query API statuses.
    OutfitRuntime compatRuntime(catalogue, fabrics);
    compatRuntime.equip("garment.top.tshirt.crew");
    compatRuntime.equip("garment.top.hoodie.pullover");
    std::string reason, region;
    clothesCheck(compatRuntime.pairCompatibility("garment.top.tshirt.crew",
                                                 "garment.top.hoodie.pullover",
                                                 &reason, &region) ==
                     OutfitCompatibilityStatus::Allowed,
                 "T-shirt under hoodie compatibility Allowed");
    compatRuntime.equip("garment.bottom.jeans.regular");
    clothesCheck(compatRuntime.pairCompatibility("garment.top.tshirt.crew",
                                                 "garment.bottom.jeans.regular",
                                                 &reason, &region) ==
                     OutfitCompatibilityStatus::Allowed,
                 "T-shirt with jeans compatibility Allowed");

    // Fit/material editing operations + reset defaults + error recovery.
    OutfitRuntime editRuntime(catalogue, fabrics);
    clothesCheck(editRuntime.equip("garment.top.tshirt.crew"), "edit T-shirt equips");
    clothesCheck(editRuntime.equip("garment.top.hoodie.pullover"),
                 "edit hoodie equips");
    clothesCheck(editRuntime.equip("garment.bottom.jeans.regular"),
                 "edit jeans equips");
    clothesCheck(editRuntime.fitAll(&error), "edit outfit fits: " + error);
    clothesCheck(editRuntime.setFitProfile("garment.top.tshirt.crew",
                                           GarmentFitProfile::Oversized, &error),
                 "set fit profile on T-shirt: " + error);
    clothesCheck(editRuntime.setFitOverride("garment.top.tshirt.crew",
                                            "fabricThickness", 0.003f, &error),
                 "set fit override on T-shirt: " + error);
    clothesCheck(editRuntime.setFitOverride("garment.top.tshirt.crew",
                                            "badKey", 1.0f, &error) == false,
                 "invalid fit override key rejected");
    clothesCheck(editRuntime.setFitOverride("garment.top.hoodie.pullover",
                                            "fabricThickness", std::nanf(""),
                                            &error) == false,
                 "non-finite fit override rejected");
    clothesCheck(editRuntime.setMaterialProfile("garment.top.tshirt.crew",
                                                "body", "linen", &error),
                 "set garment material profile: " + error);
    clothesCheck(editRuntime.setMaterialColor("garment.top.tshirt.crew",
                                              "body", glm::vec3(0.2f, 0.3f, 0.6f),
                                              &error),
                 "set garment material colour: " + error);
    clothesCheck(editRuntime.setMaterialRoughness("garment.top.tshirt.crew",
                                                  "body", 0.55f, &error),
                 "set garment roughness: " + error);
    clothesCheck(editRuntime.setMaterialSurfaceDetail(
                     "garment.top.tshirt.crew", "body", 1.3f, &error),
                 "set garment surface detail: " + error);
    clothesCheck(editRuntime.setMaterialTextileScale(
                     "garment.top.tshirt.crew", "body", 210.0f, &error),
                 "set garment textile scale: " + error);
    clothesCheck(editRuntime.setMaterialPattern(
                     "garment.top.tshirt.crew", "body",
                     GarmentFabricPattern::KnitStitch, &error),
                 "set garment fabric pattern: " + error);
    clothesCheck(editRuntime.setMaterialWearEnabled(
                     "garment.top.tshirt.crew", "body", false, &error),
                 "disable garment wear: " + error);
    clothesCheck(!editRuntime.setMaterialProfile(
                     "garment.top.tshirt.crew", "body", "unknown-fabric",
                     &error),
                 "unknown fabric profile rejected");
    clothesCheck(!editRuntime.setMaterialProfile(
                     "garment.top.tshirt.crew", "missing-slot", "denim",
                     &error),
                 "unknown material slot rejected");
    clothesCheck(!editRuntime.setMaterialColor(
                     "garment.top.tshirt.crew", "body",
                     glm::vec3(2.0f, 0.0f, 0.0f), &error),
                 "out-of-range material colour rejected");
    clothesCheck(editRuntime.fitAll(&error), "edited outfit fits: " + error);
    const GarmentMaterialSet* teeMaterials =
        editRuntime.materials("garment.top.tshirt.crew");
    clothesCheck(teeMaterials && teeMaterials->find("body") &&
                     teeMaterials->find("body")->profileId == "linen" &&
                     teeMaterials->find("body")->pattern ==
                         GarmentFabricPattern::KnitStitch,
                 "material overrides resolved into garment material set");
    clothesCheck(editRuntime.setMaterialColor("garment.top.tshirt.crew",
                                              "body", glm::vec3(0.9f, 0.1f, 0.1f),
                                              &error) &&
                     editRuntime.fitAll(&error),
                 "material-only edit refits without error");
    const uint64_t originalDefHash =
        catalogue.find("garment.top.hoodie.pullover")->definition.contentHash();
    (void)originalDefHash;
    clothesCheck(editRuntime.resetGarmentDefaults("garment.top.hoodie.pullover",
                                                  &error),
                 "reset single garment defaults: " + error);
    clothesCheck(editRuntime.instanceConfig("garment.top.hoodie.pullover")->fitOverrides.empty() &&
                     editRuntime.instanceConfig("garment.top.hoodie.pullover")->materialOverrides.empty(),
                 "reset clears only targeted garment overrides");
    clothesCheck(editRuntime.instanceConfig("garment.top.tshirt.crew")->materialOverrides.size() > 0,
                 "reset one garment does not reset unrelated garment config");
    clothesCheck(editRuntime.remove("garment.bottom.jeans.regular"),
                 "remove garment");
    clothesCheck(editRuntime.instanceConfig("garment.bottom.jeans.regular") == nullptr &&
                     editRuntime.instanceConfig("garment.top.tshirt.crew") != nullptr,
                 "remove affects only targeted garment");
    editRuntime.clear();
    clothesCheck(editRuntime.instances().empty(), "clear removes all garments");
}

static void testClearanceAndIncrementalFitting(
    const GarmentCatalogue& catalogue, const GarmentFabricLibrary& fabrics) {
    OutfitRuntime runtime(catalogue, fabrics);
    string error;
    clothesCheck(runtime.equip("garment.top.tshirt.oversized", "tee"),
                 "equip inner oversized tee");
    clothesCheck(runtime.equip("garment.top.hoodie.pullover", "hoodie"),
                 "equip outer hoodie");
    clothesCheck(runtime.equip("garment.bottom.jeans.regular", "jeans"),
                 "equip jeans");
    clothesCheck(runtime.equip("garment.foot.sneaker.low", "shoes"),
                 "equip shoes");
    clothesCheck(runtime.fitAll(&error), "layered outfit fits: " + error);
    const GarmentFitParameters* teeFit = runtime.effectiveFit("tee");
    const GarmentFitParameters* hoodieFit = runtime.effectiveFit("hoodie");
    const GarmentDefinition& teeDef =
        catalogue.find("garment.top.tshirt.oversized")->definition;
    const GarmentDefinition& hoodieDef =
        catalogue.find("garment.top.hoodie.pullover")->definition;
    const GarmentFitParameters teeBase = GarmentBodyFitter::resolveFit(
        teeDef, teeDef.defaultFitProfile);
    const GarmentFitParameters hoodieBase = GarmentBodyFitter::resolveFit(
        hoodieDef, hoodieDef.defaultFitProfile);
    clothesCheck(teeFit && hoodieFit, "effective layer fits exposed");
    if (teeFit && hoodieFit) {
        clothesCheck(std::abs(teeFit->chestClearance - teeBase.chestClearance) < 1e-4f &&
                         std::abs(teeFit->easeAllowance - teeBase.easeAllowance) < 1e-4f,
                     "inner oversized T-shirt keeps its own fit profile");
        clothesCheck(hoodieFit->chestClearance > hoodieBase.chestClearance + 0.01f,
                     "outer hoodie expands to account inner oversized envelope");
        clothesCheck(hoodieFit->upperArmClearance > hoodieBase.upperArmClearance,
                     "outer hoodie sleeve clearance accounts inner oversized sleeve");
    }
    OutfitValidationReport validation = runtime.validate();
    clothesCheck(validation.valid(),
                 "layered outfit validates without errors: " +
                     validation.summary());

    // Material-only edit does not rebuild geometry.
    const uint32_t fitBuildsBefore = runtime.fitBuildCount();
    clothesCheck(runtime.setMaterialColor("tee", "body",
                                          glm::vec3(0.8f, 0.2f, 0.2f), &error),
                 "colour edit succeeds");
    clothesCheck(runtime.fitAll(&error), "fit after colour edit");
    clothesCheck(runtime.fitBuildCount() == fitBuildsBefore,
                 "material colour change does not rebuild any garment geometry");
    const uint32_t materialBuildsAfterColor = runtime.materialBuildCount();
    clothesCheck(runtime.materialUpdateCount() > 0u,
                 "material update counter tracks colour edit");

    // Fit change on one garment rebuilds only that garment.
    clothesCheck(runtime.setFitProfile("shoes", GarmentFitProfile::Loose, &error),
                 "shoe fit profile change succeeds");
    const uint32_t buildsBeforeShoe = runtime.fitBuildCount();
    clothesCheck(runtime.fitAll(&error), "fit after shoe change");
    clothesCheck(runtime.fitBuildCount() == buildsBeforeShoe + 1u,
                 "shoe fit change rebuilds only shoes");
    clothesCheck(runtime.materialBuildCount() == materialBuildsAfterColor,
                 "shoe fit change does not rebuild unchanged materials");

    // Changing inner T-shirt fit profile rebuilds tee and dependent hoodie,
    // not jeans/shoes.
    clothesCheck(runtime.setFitProfile("tee", GarmentFitProfile::Fitted,
                                       &error),
                 "tee fit profile change succeeds");
    const uint32_t buildsBeforeTee = runtime.fitBuildCount();
    clothesCheck(runtime.fitAll(&error), "fit after tee profile change");
    const uint32_t teeDelta = runtime.fitBuildCount() - buildsBeforeTee;
    clothesCheck(teeDelta >= 1u && teeDelta <= 2u,
                 "tee profile change rebuilds only tee and dependent outer layer (delta=" +
                     std::to_string(teeDelta) + ")");

    // Unchanged body/setup reuses cached fitted templates.
    const uint32_t buildsBeforeReuse = runtime.fitBuildCount();
    const uint32_t reuseBefore = runtime.fitReuseCount();
    clothesCheck(runtime.fitAll(&error), "repeat fitAll");
    clothesCheck(runtime.fitBuildCount() == buildsBeforeReuse &&
                     runtime.fitReuseCount() > reuseBefore,
                 "unchanged fitAll reuses cached templates");

    // Changing body proportions invalidates fit cache and updates all layers.
    GarmentBodyMeasurements wider =
        GarmentBodyMeasurements::fromRestPose(CharacterSkeleton{},
                                              BodyProportions{});
    wider.chestWidth += 0.06f;
    wider.hipWidth += 0.05f;
    wider.height = 1.86f;
    wider.sanitize();
    runtime.setBody(wider);
    const uint32_t buildsBeforeBody = runtime.fitBuildCount();
    clothesCheck(runtime.fitAll(&error), "fit after body proportion change: " + error);
    clothesCheck(runtime.fitBuildCount() >= buildsBeforeBody + 3u,
                 "body proportion change refits affected garments");
    OutfitValidationReport bodyValidation = runtime.validate();
    clothesCheck(bodyValidation.valid(),
                 "layered outfit validates on changed body proportions: " +
                     bodyValidation.summary());

    // Cache reuse on repeated identical body call.
    const uint32_t buildsAfterBody = runtime.fitBuildCount();
    runtime.setBody(wider);
    clothesCheck(runtime.fitAll(&error) &&
                     runtime.fitBuildCount() == buildsAfterBody,
                 "identical body update reuses cached fit");
}

static void testOutfitSerializationAndCloning(
    const GarmentCatalogue& catalogue, const GarmentFabricLibrary& fabrics) {
    OutfitLibrary library = OutfitLibrary::createBuiltin();
    const OutfitDefinition* casual = library.find("outfit.casual");
    clothesCheck(casual != nullptr, "casual outfit exists");
    string error;
    OutfitDefinition clone;
    clothesCheck(library.duplicate("outfit.casual", "outfit.casual.lab",
                                   "Casual Lab Variant", &error),
                 "duplicate outfit succeeds: " + error);
    clone = *library.find("outfit.casual.lab");
    clothesCheck(clone.id == "outfit.casual.lab" &&
                     clone.instances.size() == casual->instances.size(),
                 "cloned outfit preserves garments with new id");
    // Modify clone independently.
    for (GarmentInstanceConfig& config : clone.instances) {
        if (config.garmentId == "garment.top.tshirt.crew") {
            config.fitProfile = GarmentFitProfile::Oversized;
            config.fitProfileExplicit = true;
            config.fitOverrides["chestClearance"] = 0.025f;
            GarmentMaterialOverride override;
            override.slot = "body";
            override.profile = "linen";
            override.hasBaseColor = true;
            override.baseColor = glm::vec3(0.2f, 0.4f, 0.7f);
            override.roughness = 0.6f;
            override.surfaceDetail = 1.2f;
            override.textileScale = 180.0f;
            override.pattern = "plain_weave";
            override.wearEnabled = 0;
            config.materialOverrides.push_back(override);
        }
        if (config.garmentId == "garment.bottom.jeans.regular")
            config.layerPriorityOffset = 5;
    }
    clothesCheck(clone.validate(&error), "modified clone validates: " + error);
    clothesCheck(library.add(clone, true, &error),
                 "modified clone stored in library: " + error);
    const OutfitDefinition* original = library.find("outfit.casual");
    clothesCheck(original && original->contentHash() != clone.contentHash(),
                 "clone modification does not change original outfit");
    for (const GarmentInstanceConfig& config : original->instances) {
        if (config.garmentId == "garment.top.tshirt.crew")
            clothesCheck(!config.fitProfileExplicit &&
                             config.materialOverrides.empty() &&
                             config.fitOverrides.empty(),
                         "original outfit instance config remains unchanged");
    }

    // JSON round-trip + forbidden transient state rejection.
    const std::string serialized = clone.serialize();
    OutfitDefinition restored;
    clothesCheck(restored.deserialize(serialized, &error),
                 "outfit JSON round-trip: " + error);
    clothesCheck(restored.id == clone.id && restored.name == clone.name &&
                     restored.instances.size() == clone.instances.size(),
                 "outfit round-trip preserves metadata/instances");
    clothesCheck(restored.contentHash() == clone.contentHash(),
                 "outfit round-trip content hash stable");
    const std::string future =
        "{\"format\":\"vulkan-outfit\",\"version\":2,\"metadata\":"
        "{\"id\":\"x\",\"name\":\"X\"},\"instances\":[]}";
    clothesCheck(!restored.deserialize(future, &error),
                 "future outfit document version rejected");
    const std::string forbidden =
        "{\"format\":\"vulkan-outfit\",\"version\":1,\"metadata\":"
        "{\"id\":\"x\",\"name\":\"X\"},\"instances\":[],"
        "\"gpu_buffers\":[]}";
    clothesCheck(!restored.deserialize(forbidden, &error),
                 "outfit document rejects transient GPU state");

    // Directory save/load + rename/delete/reset default.
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "clothes_lab_phase6_outfits";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    clothesCheck(library.saveDirectory(dir.string(), &error),
                 "outfit library saves .vkoutfit files: " + error);
    OutfitLibrary loaded;
    clothesCheck(loaded.loadDirectory(dir.string(), &error),
                 "outfit library loads .vkoutfit directory: " + error);
    clothesCheck(loaded.size() == library.size(),
                 "saved outfit count preserved");
    clothesCheck(loaded.find("outfit.casual.lab") &&
                     loaded.find("outfit.casual.lab")->contentHash() ==
                         clone.contentHash(),
                 "saved clone round-trips exactly");
    clothesCheck(loaded.rename("outfit.casual", "Casual Renamed", &error),
                 "rename outfit succeeds");
    clothesCheck(loaded.find("outfit.casual")->name == "Casual Renamed",
                 "renamed outfit name updated");
    clothesCheck(loaded.remove("outfit.casual.lab"),
                 "delete outfit succeeds");
    clothesCheck(loaded.find("outfit.casual.lab") == nullptr,
                 "deleted outfit removed");
    loaded.resetDefaults();
    clothesCheck(loaded.size() == 5 &&
                     loaded.find("outfit.casual.lab") == nullptr &&
                     loaded.find("outfit.casual")->name == "Everyday Casual",
                 "reset defaults restores built-in presets");
    std::filesystem::remove_all(dir, ec);

    // Atomic invalid loads leave active outfit intact.
    OutfitRuntime runtime(catalogue, fabrics);
    clothesCheck(runtime.loadOutfit(*casual, true, &error),
                 "runtime loads valid casual outfit");
    const size_t baselineCount = runtime.instances().size();
    OutfitDefinition broken = clone;
    broken.instances[0].garmentId = "garment.missing.entry";
    clothesCheck(!runtime.loadOutfit(broken, true, &error),
                 "outfit with missing garment ID rejected");
    clothesCheck(runtime.instances().size() == baselineCount,
                 "failed outfit load leaves active outfit unchanged");
    broken = clone;
    broken.instances[0].fitOverrides["notARealParameter"] = 1.0f;
    clothesCheck(!runtime.loadOutfit(broken, true, &error),
                 "outfit with invalid fit override rejected");
    broken = clone;
    if (broken.instances[0].materialOverrides.empty()) {
        GarmentMaterialOverride badMaterial;
        badMaterial.slot = "body";
        badMaterial.profile = "unknown_fabric_xyz";
        broken.instances[0].materialOverrides.push_back(badMaterial);
    } else {
        broken.instances[0].materialOverrides[0].profile = "unknown_fabric_xyz";
    }
    clothesCheck(!runtime.loadOutfit(broken, true, &error),
                 "outfit with unknown fabric profile rejected");
    broken = clone;
    broken.instances[0].fitProfile = static_cast<GarmentFitProfile>(99);
    broken.instances[0].fitProfileExplicit = true;
    clothesCheck(!runtime.loadOutfit(broken, true, &error),
                 "outfit with invalid fit profile rejected");
    broken = clone;
    GarmentInstanceConfig duplicate = broken.instances[0];
    duplicate.instanceId = broken.instances[1].instanceId;
    broken.instances.push_back(duplicate);
    clothesCheck(!runtime.loadOutfit(broken, true, &error),
                 "outfit with duplicate instance IDs rejected");
    // Load modified clone into runtime and verify overrides reconstructed.
    OutfitValidationReport report;
    clothesCheck(runtime.loadOutfit(clone, true, &error, &report),
                 "modified clone loads into runtime: " + error);
    const GarmentInstanceConfig* teeConfig =
        runtime.instanceConfig("garment.top.tshirt.crew");
    clothesCheck(teeConfig && teeConfig->fitProfileExplicit &&
                     teeConfig->fitProfile == GarmentFitProfile::Oversized &&
                     teeConfig->materialOverrides.size() == 1 &&
                     teeConfig->materialOverrides[0].profile == "linen",
                 "outfit reconstruction preserves fit/material overrides");
    clothesCheck(runtime.fitAll(&error), "reconstructed clone fits: " + error);
    const GarmentMaterialSet* mats =
        runtime.materials("garment.top.tshirt.crew");
    clothesCheck(mats && mats->find("body") &&
                     mats->find("body")->profileId == "linen" &&
                     mats->find("body")->wearEnabled == false,
                 "reconstructed outfit material overrides applied");
}

static void testCrossCharacterAndAnimation(
    const GarmentCatalogue& catalogue, const GarmentFabricLibrary& fabrics) {
    OutfitLibrary library = OutfitLibrary::createBuiltin();
    const OutfitDefinition* urban = library.find("outfit.urban");
    clothesCheck(urban != nullptr, "urban outfit exists");
    OutfitRuntime runtime(catalogue, fabrics);
    string error;
    clothesCheck(runtime.loadOutfit(*urban, true, &error),
                 "urban outfit loads: " + error);
    const size_t count = runtime.instances().size();
    // Different character proportions: selections/materials preserved.
    CharacterSkeleton skeleton;
    BodyProportions shortBroad;
    shortBroad.height = 1.62f;
    shortBroad.shoulderWidth = 0.48f;
    shortBroad.chestWidth = 0.36f;
    shortBroad.waistWidth = 0.34f;
    shortBroad.hipWidth = 0.40f;
    shortBroad.legLengthScale = 0.90f;
    shortBroad.armLengthScale = 0.92f;
    shortBroad.sanitize();
    GarmentBodyMeasurements body =
        GarmentBodyMeasurements::fromRestPose(skeleton, shortBroad);
    runtime.setBody(body);
    clothesCheck(runtime.fitAll(&error),
                 "outfit fits short/broad character: " + error);
    clothesCheck(runtime.instances().size() == count,
                 "cross-character fitting preserves equipped garments");
    for (const GarmentInstanceConfig& config : runtime.instances()) {
        const GarmentGeometryTemplate* fitted =
            runtime.fittedTemplate(config.instanceId);
        clothesCheck(fitted && fitted->valid(),
                     "cross-character fitted garment valid: " +
                         config.instanceId);
    }
    OutfitValidationReport crossReport = runtime.validate();
    clothesCheck(crossReport.valid(),
                 "cross-character outfit validates: " + crossReport.summary());
    // Same outfit deterministic across independent runtimes.
    OutfitRuntime runtime2(catalogue, fabrics);
    runtime2.setBody(body);
    runtime2.loadOutfit(*urban, true, &error);
    runtime2.fitAll(&error);
    for (const GarmentInstanceConfig& config : runtime.instances()) {
        const GarmentGeometryTemplate* a =
            runtime.fittedTemplate(config.instanceId);
        const GarmentGeometryTemplate* b =
            runtime2.fittedTemplate(config.instanceId);
        clothesCheck(a && b && a->valid() && b->valid() &&
                         a->computeContentHash() == b->computeContentHash(),
                     "deterministic cross-character fit: " + config.instanceId);
    }

    // Layered animation: all garments deform coherently and deterministically.
    SkeletonPose pose;
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(glm::radians(55.0f), glm::vec3(0, 0, 1));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightShoulder)] =
        glm::angleAxis(glm::radians(-40.0f), glm::vec3(0, 0, 1));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(glm::radians(-65.0f), glm::vec3(1, 0, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
        glm::angleAxis(glm::radians(18.0f), glm::vec3(0, 1, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftHip)] =
        glm::angleAxis(glm::radians(-45.0f), glm::vec3(1, 0, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] =
        glm::angleAxis(glm::radians(60.0f), glm::vec3(1, 0, 0));
    clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                 "layered outfit deforms together: " + error);
    for (const GarmentInstanceConfig& config : runtime.instances()) {
        const GarmentGeometryTemplate* posed =
            runtime.posedTemplate(config.instanceId);
        clothesCheck(posed && posed->valid(),
                     "posed layered garment valid: " + config.instanceId);
        if (!posed) continue;
        bool finite = std::isfinite(posed->boundsMin.x) &&
                      std::isfinite(posed->boundsMax.y);
        for (const CharacterPrimitive& p : posed->primitives) {
            if (!std::isfinite(p.center.x) || p.radii.x <= 0.0f)
                finite = false;
        }
        clothesCheck(finite, "posed layered garment finite: " +
                                 config.instanceId);
    }
    const GarmentGeometryTemplate* teePosed =
        runtime.posedTemplate("garment.top.tshirt.oversized");
    clothesCheck(teePosed != nullptr, "T-shirt posed template exists");
    const uint64_t teePosedHash = teePosed ? teePosed->computeContentHash() : 0;
    clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                 "repeated layered deformation succeeds");
    const GarmentGeometryTemplate* teePosed2 =
        runtime.posedTemplate("garment.top.tshirt.oversized");
    clothesCheck(teePosed2 && teePosedHash != 0 &&
                     teePosed2->computeContentHash() == teePosedHash,
                 "layered deformation deterministic across repeated updates");
}

static void testOutfitValidationScene() {
    geojson::Value scene;
    string error;
    clothesCheck(geojson::parseFile(
                     "assets/clothes/validation/outfit-validation.vkscene",
                     scene, error),
                 "outfit validation scene parses: " + error);
    string sceneType;
    clothesCheck(documentJsonReadString(scene, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-outfit-validation",
                 "outfit validation scene type present");
    const geojson::Value* config = documentJsonMember(scene,
                                                      "sceneConfiguration");
    const geojson::Value* validation =
        config ? documentJsonMember(*config, "clothesValidation") : nullptr;
    clothesCheck(validation && validation->isObject(),
                 "outfit validation scene carries clothesValidation block");
    const geojson::Value* outfits =
        validation ? documentJsonMember(*validation, "outfits") : nullptr;
    clothesCheck(outfits && outfits->isArray() && outfits->array.size() >= 5,
                 "outfit validation scene lists five complete outfits");
    const geojson::Value* views =
        validation ? documentJsonMember(*validation, "views") : nullptr;
    clothesCheck(views && views->isArray() && views->array.size() >= 5,
                 "outfit validation scene lists boundary/close-up views");
}

int main() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    GarmentFabricLibrary fabrics = GarmentFabricLibrary::createBuiltin();
    testOutfitPresetsAndLayerOrder(catalogue, fabrics);
    testCompatibilityAndEditing(catalogue, fabrics);
    testClearanceAndIncrementalFitting(catalogue, fabrics);
    testOutfitSerializationAndCloning(catalogue, fabrics);
    testCrossCharacterAndAnimation(catalogue, fabrics);
    testOutfitValidationScene();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
