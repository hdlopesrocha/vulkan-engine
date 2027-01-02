// Task 13 CPU contract and benchmark for the complete human integumentary
// system: superficial/deep adipose compartments and septa, dermis papillary/
// reticular, epidermis strata (basale/spinosum/granulosum/lucidum/corneum),
// skin appendage foundations, regional body-composition controls, SDF /
// Lipschitz / CPU-GPU packed parity and measured performance.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AdiposeCompartmentCatalogue.hpp"
#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/BodyTypePreset.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FatDistribution.hpp"
#include "src/core/character/SkinAppendageCatalogue.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterAnatomyDeformer.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << what << "\n";
    }
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static bool primitiveFinite(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !std::isfinite(p.radii.x) ||
        p.radii.x <= 0.0f || !std::isfinite(p.radii.y) ||
        p.radii.y <= 0.0f || !std::isfinite(p.radii.z) || p.radii.z <= 0.0f ||
        !std::isfinite(p.blendRadius))
        return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0.0f)
            return false;
    }
    return true;
}

static void testInventoryControlsAndVisualization() {
    const auto compartments = AdiposeCompartmentCatalogue::createDefaultHuman();
    const auto appendages = SkinAppendageCatalogue::createDefaultHuman();
    std::string error;
    check(AdiposeCompartmentCatalogue::validate(compartments, &error),
          "adipose compartment catalogue validates: " + error);
    check(SkinAppendageCatalogue::validate(appendages, &error),
          "skin appendage catalogue validates: " + error);
    check(compartments.size() >= 32u,
          "regional superficial/deep adipose compartments comprehensive (" +
              std::to_string(compartments.size()) + ")");
    check(appendages.size() >= 40u,
          "regional hair/sebaceous/eccrine/apocrine/nail appendage inventory (" +
              std::to_string(appendages.size()) + ")");

    std::set<std::string> ids;
    bool unique = true, fasciaRefs = true;
    std::set<std::string> regionsSeen;
    float minSuperficial = 1e9f, maxSuperficial = 0.0f;
    float minDeep = 1e9f, maxDeep = 0.0f;
    for (const AdiposeCompartment& c : compartments) {
        if (!ids.insert(c.id).second) unique = false;
        if (c.associatedFascia.empty()) fasciaRefs = false;
        regionsSeen.insert(characterRegionId(c.region));
        minSuperficial = std::min(minSuperficial, c.superficialFactor);
        maxSuperficial = std::max(maxSuperficial, c.superficialFactor);
        minDeep = std::min(minDeep, c.deepFactor);
        maxDeep = std::max(maxDeep, c.deepFactor);
    }
    int appendageTypes[static_cast<size_t>(SkinAppendageType::Count)] = {};
    std::set<std::string> appendageRegions;
    for (const SkinAppendage& a : appendages) {
        if (!ids.insert(a.id).second) unique = false;
        if (static_cast<uint32_t>(a.type) <
            static_cast<uint32_t>(SkinAppendageType::Count))
            ++appendageTypes[static_cast<size_t>(a.type)];
        appendageRegions.insert(characterRegionId(a.region));
    }
    check(unique, "adipose and appendage IDs are globally unique");
    check(regionsSeen.size() >= 12u && appendageRegions.size() >= 10u,
          "adipose and appendage regional coverage spans head/neck/trunk/pelvis/limbs/feet (" +
              std::to_string(regionsSeen.size()) + "/" +
              std::to_string(appendageRegions.size()) + " regions)");
    check(fasciaRefs && maxSuperficial > minSuperficial * 2.0f &&
              maxDeep > minDeep * 2.0f,
          "regional adipose compartments have distinct superficial/deep thickness and fascia boundaries");
    bool allAppendageTypes = true;
    for (int count : appendageTypes)
        if (count <= 0) allAppendageTypes = false;
    check(allAppendageTypes,
          "hair follicles, sebaceous, eccrine, apocrine and nail bed/fold appendages all represented");
    const SkinAppendage* scalp = SkinAppendageCatalogue::find(
        appendages, "appendage.hair.scalp.midline");
    const SkinAppendage* limb = SkinAppendageCatalogue::find(
        appendages, "appendage.hair.forearm.left");
    const SkinAppendage* palm = SkinAppendageCatalogue::find(
        appendages, "appendage.eccrine.palm.left");
    const SkinAppendage* trunkEccrine = SkinAppendageCatalogue::find(
        appendages, "appendage.eccrine.trunk");
    const SkinAppendage* axillaApo = SkinAppendageCatalogue::find(
        appendages, "appendage.apocrine.axilla");
    check(scalp && limb && palm && trunkEccrine && axillaApo &&
              scalp->densityPerCm2 > limb->densityPerCm2 * 5.0f &&
              palm->densityPerCm2 > trunkEccrine->densityPerCm2 * 2.0f &&
              !palm->hairBearing && axillaApo->depthMm > 2.0f,
          "appendage density/depth/orientation are region-specific (scalp vs limb, palm vs trunk, apocrine depth)");

    check(kAnatomicalLayerCount == 62u,
          "49 anatomical layers after Task 13 and Task 14 cardiopulmonary/vascular layers");
    const char* newLayerKeys[] = {
        "layer.fat.deep.subcutaneous", "layer.fat.septum",
        "layer.skin.dermis.papillary", "layer.skin.dermis.reticular",
        "layer.skin.epidermis.basale", "layer.skin.epidermis.spinosum",
        "layer.skin.epidermis.granulosum", "layer.skin.epidermis.lucidum",
        "layer.skin.epidermis.corneum", "layer.skin.appendage"};
    bool newLayersRoundTrip = true;
    for (const char* key : newLayerKeys) {
        AnatomicalLayer layer = AnatomicalLayer::Bone;
        if (!anatomicalLayerFromKey(key, layer) ||
            std::string(anatomicalLayerKey(layer)) != key ||
            std::string(anatomicalLayerDisplayName(layer)) == "Unknown")
            newLayersRoundTrip = false;
    }
    check(newLayersRoundTrip, "all new adipose/skin layer keys and display names round-trip");

    check(characterVisualizationLayerMask(
              CharacterVisualizationMode::SuperficialAdipose) ==
              anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::DeepAdipose) ==
                  (anatomicalLayerBit(AnatomicalLayer::DeepSubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::AdiposeSeptum)) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::DermisLayers) ==
                  (anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisPapillary) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisReticular)) &&
              (characterVisualizationLayerMask(
                  CharacterVisualizationMode::EpidermisLayers) &
               anatomicalLayerBit(AnatomicalLayer::EpidermisCorneum)) != 0u &&
              (characterVisualizationLayerMask(
                  CharacterVisualizationMode::SkinAppendages) &
               anatomicalLayerBit(AnatomicalLayer::SkinAppendage)) != 0u &&
              kCharacterVisualizationModeCount == 211u,
          "integumentary/adipose visualization modes map to layers (211 modes total including hair diagnostics)");

    // Controls, presets, serialization/hash.
    CharacterAnatomyProfile base = CharacterAnatomyProfile::defaultHuman();
    check(base.validate(&error), "default integumentary profile validates: " + error);
    check(base.fat.deepSubcutaneous > 0.0f &&
              base.fat.superficialFraction > 0.0f &&
              base.fat.septaDensity > 0.0f &&
              base.skin.stratumCorneumFraction > 0.0f &&
              base.skin.papillaryDermisFraction > 0.0f &&
              base.skin.hairFollicleDensity > 0.0f,
          "superficial/deep adipose, septa, stratum and appendage controls exist");
    const float apoThick = base.fat.regionThickness(CharacterRegion::Abdomen);
    const float glutThick = base.fat.regionThickness(CharacterRegion::Pelvis);
    const float faceThick = base.fat.regionThickness(CharacterRegion::Face);
    const float neckThick = base.fat.regionThickness(CharacterRegion::Neck);
    check(apoThick > faceThick * 1.8f && glutThick > faceThick * 1.5f &&
              std::isfinite(neckThick),
          "regional fat thickness differs across abdomen, gluteal, face and neck");

    CharacterAnatomyProfile edited = base;
    edited.fat.deepSubcutaneous = 0.82f;
    edited.fat.superficialFraction = 0.42f;
    edited.fat.septaDensity = 0.88f;
    edited.skin.stratumCorneumFraction = 0.50f;
    edited.skin.papillaryDermisFraction = 0.35f;
    edited.skin.hairFollicleDensity = 0.72f;
    edited.skin.sebaceousGlandDensity = 0.61f;
    edited.skin.eccrineGlandDensity = 0.80f;
    edited.skin.apocrineGlandDensity = 0.34f;
    check(edited.validate(&error), "edited integumentary controls validate: " + error);
    CharacterAnatomyProfile roundtrip;
    check(roundtrip.fromJson(edited.toJson(), &error) &&
              std::abs(roundtrip.fat.deepSubcutaneous - 0.82f) < 1e-4f &&
              std::abs(roundtrip.fat.superficialFraction - 0.42f) < 1e-4f &&
              std::abs(roundtrip.fat.septaDensity - 0.88f) < 1e-4f &&
              std::abs(roundtrip.skin.stratumCorneumFraction - 0.50f) < 1e-4f &&
              std::abs(roundtrip.skin.papillaryDermisFraction - 0.35f) < 1e-4f &&
              std::abs(roundtrip.skin.hairFollicleDensity - 0.72f) < 1e-4f &&
              std::abs(roundtrip.skin.apocrineGlandDensity - 0.34f) < 1e-4f &&
              roundtrip.contentHash() == edited.contentHash() &&
              edited.contentHash() != base.contentHash(),
          "new adipose/skin controls serialize, round-trip and participate in the profile hash");

    // Epidermal/dermal thickness hierarchy: thick palms/soles with lucidum,
    // thin non-glabrous skin without lucidum.
    const float palmBasale = base.skin.stratumThicknessMm(
        CharacterRegion::LeftHand, 0u);
    const float palmCorneum = base.skin.stratumThicknessMm(
        CharacterRegion::LeftHand, 4u);
    const float palmLucidum = base.skin.stratumThicknessMm(
        CharacterRegion::LeftHand, 3u);
    const float armLucidum = base.skin.stratumThicknessMm(
        CharacterRegion::LeftForearm, 3u);
    const float papMm = base.skin.papillaryDermisMm(CharacterRegion::Abdomen);
    const float retMm = base.skin.reticularDermisMm(CharacterRegion::Abdomen);
    check(palmBasale > 0.0f && palmCorneum > 0.0f &&
              palmLucidum > 0.0f && armLucidum == 0.0f &&
              papMm > 0.0f && retMm > papMm &&
              std::abs(papMm + retMm -
                       base.skin.dermisThicknessMm *
                       base.skin.regionThicknessScale(CharacterRegion::Abdomen)) < 1e-4f,
          "epidermal strata distinguish thick palms/soles with lucidum from thin skin; papillary/reticular dermis partition thickness");

    // Deterministic body-composition presets.
    std::array<BodyTypePreset, 3> presets = {
        BodyTypePreset::VeryLean, BodyTypePreset::Average,
        BodyTypePreset::Obese};
    float deepValues[3] = {}, septaValues[3] = {};
    for (int i = 0; i < 3; ++i) {
        CharacterAnatomyProfile p = base;
        p.applyBodyType(presets[static_cast<size_t>(i)]);
        p.sanitize();
        check(p.validate(&error), "body composition preset validates");
        deepValues[i] = p.fat.deepSubcutaneous;
        septaValues[i] = p.fat.septaDensity;
    }
    check(deepValues[0] < deepValues[1] && deepValues[1] < deepValues[2] &&
              septaValues[0] < septaValues[1] && septaValues[1] < septaValues[2],
          "deterministic body-composition presets vary deep adipose and septa distribution");
}

static void testGeometryDeformationSdfPerformance() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    const auto tBuild0 = Clock::now();
    std::vector<CharacterPrimitive> all;
    for (int i = 0; i < 3; ++i)
        all = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const double buildMs = ms(tBuild0) / 3.0;
    std::array<int, kAnatomicalLayerCount> counts{};
    bool finite = true;
    for (const CharacterPrimitive& p : all) {
        if (!primitiveFinite(p)) finite = false;
        ++counts[static_cast<size_t>(p.layer)];
    }
    check(finite, "all integumentary/adipose primitives are finite with positive radii");
    const AnatomicalLayer requiredLayers[] = {
        AnatomicalLayer::SubcutaneousFat,
        AnatomicalLayer::DeepSubcutaneousFat,
        AnatomicalLayer::AdiposeSeptum,
        AnatomicalLayer::SkinDermis,
        AnatomicalLayer::SkinDermisPapillary,
        AnatomicalLayer::SkinDermisReticular,
        AnatomicalLayer::SkinEpidermis,
        AnatomicalLayer::EpidermisBasale,
        AnatomicalLayer::EpidermisSpinosum,
        AnatomicalLayer::EpidermisGranulosum,
        AnatomicalLayer::EpidermisLucidum,
        AnatomicalLayer::EpidermisCorneum,
        AnatomicalLayer::SkinAppendage};
    bool allLayersPresent = true;
    for (AnatomicalLayer l : requiredLayers) {
        const int c = counts[static_cast<size_t>(l)];
        if (c <= 0) {
            allLayersPresent = false;
            std::cout << "MISSING layer primitives: "
                      << anatomicalLayerKey(l) << "\n";
        }
    }
    check(allLayersPresent,
          "builder emits superficial/deep adipose, septa, papillary/reticular dermis, all epidermal strata and appendages");

    // Reverse index/normalization of appendage density and regional geometry.
    int appendageRegions = 0;
    CharacterRegion lastRegion = CharacterRegion::LeftEye;
    std::set<int> regionIds;
    int hairStyle = 0, glandStyle = 0;
    for (const CharacterPrimitive& p : all) {
        if (p.layer != AnatomicalLayer::SkinAppendage) continue;
        regionIds.insert(static_cast<int>(p.region));
        if (p.style == CharacterMaterialStyle::Hair) ++hairStyle;
        if (p.style == CharacterMaterialStyle::Fat) ++glandStyle;
    }
    appendageRegions = static_cast<int>(regionIds.size());
    (void)lastRegion;
    check(appendageRegions >= 8 && hairStyle > 0 && glandStyle > 0,
          "appendage primitives cover multiple regions with hair and gland styles");

    // Deterministic fat distribution presets expand regional skin/adipose
    // silhouettes while leaving underlying bone/muscle geometry untouched.
    CharacterAnatomyProfile lean = profile, average = profile, obese = profile;
    lean.fat.applyPreset(BodyTypePreset::VeryLean);
    average.fat.applyPreset(BodyTypePreset::Average);
    obese.fat.applyPreset(BodyTypePreset::Obese);
    const auto leanPrims = CharacterAnatomyBuilder::buildAll(skeleton, lean);
    const auto averagePrims = CharacterAnatomyBuilder::buildAll(skeleton, average);
    const auto obesePrims = CharacterAnatomyBuilder::buildAll(skeleton, obese);
    auto boundsFor = [](const std::vector<CharacterPrimitive>& list,
                        std::initializer_list<AnatomicalLayer> layers,
                        CharacterRegion region) {
        glm::vec3 mn(1e30f), mx(-1e30f);
        for (const CharacterPrimitive& p : list) {
            if (p.region != region) continue;
            bool use = false;
            for (AnatomicalLayer l : layers)
                if (p.layer == l) use = true;
            if (!use) continue;
            const float radial = std::max(p.radii.x, p.radii.y);
            const glm::vec3 r = p.kind == CharacterPrimitiveKind::SweptTube
                ? glm::vec3(radial) : p.radii;
            mn = glm::min(mn, p.center - r);
            mx = glm::max(mx, p.center + r);
        }
        return std::pair<glm::vec3, glm::vec3>{mn, mx};
    };
    const auto leanAbd = boundsFor(leanPrims,
        {AnatomicalLayer::SkinEpidermis, AnatomicalLayer::SubcutaneousFat,
         AnatomicalLayer::DeepSubcutaneousFat}, CharacterRegion::Abdomen);
    const auto obeseAbd = boundsFor(obesePrims,
        {AnatomicalLayer::SkinEpidermis, AnatomicalLayer::SubcutaneousFat,
         AnatomicalLayer::DeepSubcutaneousFat}, CharacterRegion::Abdomen);
    const auto leanThigh = boundsFor(leanPrims,
        {AnatomicalLayer::SkinEpidermis, AnatomicalLayer::SubcutaneousFat,
         AnatomicalLayer::DeepSubcutaneousFat}, CharacterRegion::LeftThigh);
    const auto obeseThigh = boundsFor(obesePrims,
        {AnatomicalLayer::SkinEpidermis, AnatomicalLayer::SubcutaneousFat,
         AnatomicalLayer::DeepSubcutaneousFat}, CharacterRegion::LeftThigh);
    check(obeseAbd.second.z > leanAbd.second.z + 0.01f &&
              obeseThigh.second.x > leanThigh.second.x + 0.004f,
          "adipose body-composition changes expand abdominal and thigh silhouettes regionally");

    auto sameLayerGeometry = [](const std::vector<CharacterPrimitive>& a,
                                const std::vector<CharacterPrimitive>& b,
                                AnatomicalLayer layer) {
        std::vector<const CharacterPrimitive*> fa, fb;
        for (const auto& p : a) if (p.layer == layer) fa.push_back(&p);
        for (const auto& p : b) if (p.layer == layer) fb.push_back(&p);
        if (fa.size() != fb.size()) return false;
        for (size_t i = 0; i < fa.size(); ++i) {
            if (glm::length(fa[i]->center - fb[i]->center) > 1e-6f ||
                glm::length(fa[i]->radii - fb[i]->radii) > 1e-6f)
                return false;
        }
        return true;
    };
    check(sameLayerGeometry(leanPrims, averagePrims, AnatomicalLayer::Bone) &&
              sameLayerGeometry(leanPrims, obesePrims, AnatomicalLayer::Bone) &&
              sameLayerGeometry(leanPrims, averagePrims, AnatomicalLayer::Muscle) &&
              sameLayerGeometry(leanPrims, obesePrims, AnatomicalLayer::Muscle),
          "fat distribution changes never scale underlying bone or muscle primitives");

    // Deformation stability under articulated pose.
    SkeletonPose pose;
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(glm::radians(75.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftHip)] =
        glm::angleAxis(glm::radians(55.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] =
        glm::angleAxis(glm::radians(80.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto posedPrims = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, pose, nullptr, 0.0f, 0.0f);
    std::array<int, kAnatomicalLayerCount> posedCounts{};
    bool posedFinite = true;
    for (const CharacterPrimitive& p : posedPrims) {
        if (!primitiveFinite(p)) posedFinite = false;
        ++posedCounts[static_cast<size_t>(p.layer)];
    }
    // Joint-flexion skin folds may add epidermal crease primitives, but all
    // underlying and new integumentary/adipose layer counts stay stable.
    bool countsStable = posedCounts[static_cast<size_t>(
        AnatomicalLayer::SkinEpidermis)] >= counts[static_cast<size_t>(
        AnatomicalLayer::SkinEpidermis)];
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        if (static_cast<AnatomicalLayer>(i) ==
            AnatomicalLayer::SkinEpidermis) continue;
        if (posedCounts[i] != counts[i]) countsStable = false;
    }
    check(posedFinite && countsStable,
          "articulated pose preserves integumentary/adipose layer counts (plus joint-fold skin) with finite deformation");

    // SDF/Lipschitz/CPU-GPU parity and memory/performance.
    std::vector<CharacterPrimitive> skinAdipose;
    for (const CharacterPrimitive& p : all) {
        if (p.layer == AnatomicalLayer::SubcutaneousFat ||
            p.layer == AnatomicalLayer::DeepSubcutaneousFat ||
            p.layer == AnatomicalLayer::AdiposeSeptum ||
            p.layer == AnatomicalLayer::SkinEpidermis ||
            p.layer == AnatomicalLayer::SkinDermis ||
            p.layer == AnatomicalLayer::SkinDermisPapillary ||
            p.layer == AnatomicalLayer::SkinDermisReticular ||
            p.layer == AnatomicalLayer::EpidermisBasale ||
            p.layer == AnatomicalLayer::EpidermisSpinosum ||
            p.layer == AnatomicalLayer::EpidermisGranulosum ||
            p.layer == AnatomicalLayer::EpidermisLucidum ||
            p.layer == AnatomicalLayer::EpidermisCorneum ||
            p.layer == AnatomicalLayer::SkinAppendage)
            skinAdipose.push_back(p);
    }
    CharacterSdfModel model;
    const auto tM0 = Clock::now();
    model.build(skinAdipose);
    const double modelMs = ms(tM0);
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tP0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tP0);
    const uint32_t mask =
        anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat) |
        anatomicalLayerBit(AnatomicalLayer::DeepSubcutaneousFat) |
        anatomicalLayerBit(AnatomicalLayer::AdiposeSeptum) |
        anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
        anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
        anatomicalLayerBit(AnatomicalLayer::SkinDermisPapillary) |
        anatomicalLayerBit(AnatomicalLayer::SkinDermisReticular) |
        anatomicalLayerBit(AnatomicalLayer::EpidermisBasale) |
        anatomicalLayerBit(AnatomicalLayer::EpidermisSpinosum) |
        anatomicalLayerBit(AnatomicalLayer::EpidermisGranulosum) |
        anatomicalLayerBit(AnatomicalLayer::EpidermisLucidum) |
        anatomicalLayerBit(AnatomicalLayer::EpidermisCorneum) |
        anatomicalLayerBit(AnatomicalLayer::SkinAppendage);
    bool parity = true, lipschitz = true, finiteSdf = true;
    for (size_t i = 0; i < skinAdipose.size(); i += 29u) {
        const CharacterPrimitive& p = skinAdipose[i];
        const glm::vec3 probe = p.center + glm::vec3(
            p.radii.x * 0.2f, p.radii.y * 0.2f, 0.0f);
        const float direct = model.evaluate(probe, mask);
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, probe, mask);
        if (!std::isfinite(direct) || !std::isfinite(packed) ||
            std::abs(direct - packed) > 4.0e-4f)
            parity = false;
        if (!std::isfinite(direct)) finiteSdf = false;
        const float step = 0.0008f;
        const glm::vec3 d = glm::normalize(glm::vec3(0.3f, 0.7f, 0.5f));
        const float f0 = model.evaluate(p.center, mask);
        const float f1 = model.evaluate(p.center + d * step, mask);
        if (!std::isfinite(f0) || !std::isfinite(f1) ||
            std::abs(f1 - f0) > step * 1.30f + 4.0e-5f)
            lipschitz = false;
    }
    check(field.valid && parity && finiteSdf,
          "integumentary/adipose SDF packs GPU words with CPU/GPU parity and finite distances");
    check(lipschitz,
          "integumentary/adipose SDF respects conservative Lipschitz bounds");
    check(words.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "integumentary/adipose field fits the expanded 4 MiB word budget");

    // Full posed anatomy field memory + deformer timing.
    CharacterAnatomyDeformer deformer;
    deformer.configure(skeleton, profile);
    const auto tD0 = Clock::now();
    deformer.update(pose, nullptr, 0.0f, 0.0f, true);
    const double deformerMs = ms(tD0);
    CharacterSdfModel fullModel;
    fullModel.build(deformer.primitives());
    std::vector<glm::vec4> fullWords;
    CharacterSdfPackedField fullField;
    fullModel.packGpuWords(fullWords, fullField);
    check(fullField.valid &&
              fullWords.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "complete posed integumentary anatomy fits the 4 MiB / 262,144-vec4 capacity (" +
              std::to_string(fullWords.size()) + " words)");

    const auto tE0 = Clock::now();
    double acc = 0.0;
    int samples = 0;
    for (int rep = 0; rep < 6; ++rep)
        for (size_t i = 0; i < skinAdipose.size(); i += 19u) {
            acc += model.evaluate(skinAdipose[i].center, mask);
            ++samples;
        }
    const double evalUs = ms(tE0) * 1000.0 / std::max(samples, 1);
    check(std::isfinite(acc) && evalUs > 0.0,
          "integumentary SDF query timing measured");

    std::cout << "[IntegumentaryBenchmark] totalPrimitives=" << all.size()
              << " skinAdiposePrimitives=" << skinAdipose.size()
              << " deepFat=" << counts[static_cast<size_t>(AnatomicalLayer::DeepSubcutaneousFat)]
              << " septa=" << counts[static_cast<size_t>(AnatomicalLayer::AdiposeSeptum)]
              << " dermisPap=" << counts[static_cast<size_t>(AnatomicalLayer::SkinDermisPapillary)]
              << " dermisRet=" << counts[static_cast<size_t>(AnatomicalLayer::SkinDermisReticular)]
              << " epidermisStrata="
              << (counts[static_cast<size_t>(AnatomicalLayer::EpidermisBasale)] +
                  counts[static_cast<size_t>(AnatomicalLayer::EpidermisSpinosum)] +
                  counts[static_cast<size_t>(AnatomicalLayer::EpidermisGranulosum)] +
                  counts[static_cast<size_t>(AnatomicalLayer::EpidermisLucidum)] +
                  counts[static_cast<size_t>(AnatomicalLayer::EpidermisCorneum)])
              << " appendages=" << counts[static_cast<size_t>(AnatomicalLayer::SkinAppendage)]
              << " skinFieldWords=" << words.size()
              << " skinFieldBytes=" << words.size() * sizeof(glm::vec4)
              << " fullWords=" << fullWords.size()
              << " fullBytes=" << fullWords.size() * sizeof(glm::vec4)
              << " buildAllAvgMs=" << buildMs
              << " skinModelMs=" << modelMs
              << " packMs=" << packMs
              << " deformerUpdateMs=" << deformerMs
              << " sdfQueryUs=" << evalUs << "\n";
}

int main() {
    testInventoryControlsAndVisualization();
    testGeometryDeformationSdfPerformance();
    std::cout << "human_integumentary_system_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
