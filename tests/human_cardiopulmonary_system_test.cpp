// Task 14 CPU contract and benchmark for the complete human cardiopulmonary
// system: four-chamber heart, wall layers, valves/support, conduction,
// coronary circulation, bilateral lungs/lobes/fissures, tracheobronchial and
// alveolar hierarchy, pulmonary and systemic vessels, pleura/pericardium,
// cardiac/respiratory mechanics, circulation flow markers, SDF/Lipschitz/
// CPU-GPU parity and measured performance.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CardiopulmonaryCatalogue.hpp"
#include "src/core/character/CardiopulmonaryProfile.hpp"
#include "src/core/character/CardiopulmonaryStructure.hpp"
#include "src/core/character/CardiopulmonaryStructureKind.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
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
        if (gFailures <= 80) std::cout << "FAIL: " << what << "\n";
    }
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static bool primitiveFinite(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !std::isfinite(p.radii.x) ||
        p.radii.x <= 0.0f || !std::isfinite(p.radii.y) ||
        p.radii.y <= 0.0f || !std::isfinite(p.radii.z) ||
        p.radii.z <= 0.0f || !std::isfinite(p.blendRadius))
        return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0.0f)
            return false;
    }
    return true;
}

static bool isCardiopulmonaryLayer(AnatomicalLayer layer) {
    return static_cast<uint32_t>(layer) >=
           static_cast<uint32_t>(AnatomicalLayer::TracheaBronchi) &&
           static_cast<uint32_t>(layer) <=
           static_cast<uint32_t>(AnatomicalLayer::CirculationFlow);
}

static void testInventoryConnectivityAndVisualization() {
    const auto structures = CardiopulmonaryCatalogue::createDefaultHuman();
    std::string error;
    check(CardiopulmonaryCatalogue::validate(structures, &error),
          "cardiopulmonary catalogue validates (unique ids and known references): " +
              error);
    check(structures.size() >= 150u,
          "comprehensive cardiopulmonary/vascular structure catalogue (" +
              std::to_string(structures.size()) + " structures)");

    std::array<int, kCardiopulmonaryStructureKindCount> kindCounts{};
    std::set<std::string> ids;
    bool unique = true, layersValid = true;
    for (const CardiopulmonaryStructure& s : structures) {
        if (!ids.insert(s.id).second) unique = false;
        if (static_cast<uint32_t>(s.kind) < kCardiopulmonaryStructureKindCount)
            ++kindCounts[static_cast<size_t>(s.kind)];
        if (static_cast<uint32_t>(s.layer) >= kAnatomicalLayerCount)
            layersValid = false;
    }
    check(unique && layersValid, "cardiopulmonary structure ids are unique and layers valid");

    const auto countKind = [&](CardiopulmonaryStructureKind k) {
        return kindCounts[static_cast<size_t>(k)];
    };
    check(countKind(CardiopulmonaryStructureKind::HeartChamber) >= 6 &&
              countKind(CardiopulmonaryStructureKind::HeartWallLayer) >= 3 &&
              countKind(CardiopulmonaryStructureKind::HeartValve) >= 4 &&
              countKind(CardiopulmonaryStructureKind::HeartConduction) >= 6 &&
              countKind(CardiopulmonaryStructureKind::CoronaryArtery) >= 8 &&
              countKind(CardiopulmonaryStructureKind::CoronaryVein) >= 4,
          "four chambers/auricles, wall layers, valves, conduction and coronaries catalogued");
    check(countKind(CardiopulmonaryStructureKind::LungLobe) >= 6 &&
              countKind(CardiopulmonaryStructureKind::LungFissure) >= 3 &&
              countKind(CardiopulmonaryStructureKind::AirwayTrachea) >= 2 &&
              countKind(CardiopulmonaryStructureKind::AirwayBronchus) >= 22 &&
              countKind(CardiopulmonaryStructureKind::AirwayBronchiole) >= 10 &&
              countKind(CardiopulmonaryStructureKind::AlveolarStructure) >= 15 &&
              countKind(CardiopulmonaryStructureKind::AlveolarCapillary) >= 5,
          "right three lobes/left two lobes+lingula, fissures, trachea/carina, lobar/segmental bronchi, bronchioles, alveolar ducts/sacs/alveoli/capillaries");
    check(countKind(CardiopulmonaryStructureKind::PulmonaryArtery) >= 10 &&
              countKind(CardiopulmonaryStructureKind::PulmonaryVein) >= 6 &&
              countKind(CardiopulmonaryStructureKind::SystemicArtery) >= 30 &&
              countKind(CardiopulmonaryStructureKind::SystemicVein) >= 30 &&
              countKind(CardiopulmonaryStructureKind::PleuraPericardium) >= 8,
          "pulmonary arteries/veins, systemic arterial/venous trees and pleura/pericardium catalogued");
    check(countKind(CardiopulmonaryStructureKind::HeartSupport) >= 12 &&
              countKind(CardiopulmonaryStructureKind::SystemicCapillary) >= 2,
          "septa/trabeculae/papillary/chordae/fibrous skeleton and systemic capillary beds catalogued");

    // Required named structures and explicit flow/airway hierarchy.
    const char* required[] = {
        "heart.chamber.ra", "heart.chamber.rv", "heart.chamber.la", "heart.chamber.lv",
        "heart.wall.endocardium", "heart.wall.myocardium", "heart.wall.epicardium",
        "pericardium.fibrous", "pericardium.serous_parietal", "pericardium.cavity",
        "pericardium.serous_visceral", "valve.tricuspid", "valve.pulmonary",
        "valve.mitral", "valve.aortic", "valve.fibrous_skeleton",
        "conduction.sa_node", "conduction.av_node", "conduction.av_bundle",
        "conduction.right_bundle", "conduction.left_bundle", "conduction.purkinje",
        "coronary.lca", "coronary.lad", "coronary.circumflex", "coronary.rca",
        "coronary.vein.great", "coronary.vein.middle", "coronary.vein.small",
        "coronary.sinus", "lung.right.upper", "lung.right.middle", "lung.right.lower",
        "lung.left.upper", "lung.left.lower", "lung.left.lingula",
        "fissure.right.horizontal", "fissure.right.oblique", "fissure.left.oblique",
        "airway.trachea", "airway.carina", "airway.main.right", "airway.main.left",
        "airway.lobar.right_upper", "airway.lobar.right_middle", "airway.lobar.right_lower",
        "airway.lobar.left_upper", "airway.lobar.left_lower",
        "airway.seg.right_upper_apical", "airway.seg.left_lower_posterior_basal",
        "airway.bronchiole.terminal.right_upper", "airway.bronchiole.respiratory.left_lower",
        "alveolar.duct.right_upper", "alveolar.sac.left_lower",
        "alveolar.alveoli.right_middle", "alveolar.capillary.left_upper",
        "pleura.right.upper", "pleura.left.lower",
        "pulmonary.trunk", "pulmonary.artery.right", "pulmonary.artery.left",
        "pulmonary.vein.right_superior", "pulmonary.vein.left_inferior",
        "aorta.root", "aorta.ascending", "aorta.arch", "aorta.descending_thoracic",
        "aorta.descending_abdominal", "aorta.brachiocephalic",
        "artery.right_common_carotid", "artery.left_subclavian",
        "artery.femoral.left", "artery.tibial.right",
        "vena.cava.superior", "vena.cava.inferior", "vena.jugular.internal.left",
        "vena.azygos", "vena.hepatic", "vena.renal.right",
        "vena.common_iliac.left", "vena.saphenous.great.right",
        "vena.renal.left",
    };
    bool allPresent = true;
    for (const char* id : required)
        if (!CardiopulmonaryCatalogue::find(structures, id)) allPresent = false;
    check(allPresent, "all required heart/lung/airway/coronary/pulmonary/systemic structures present");

    // Explicit circulation chain: RA -> tricuspid -> RV -> pulmonary ->
    // lungs -> pulmonary veins -> LA -> mitral -> LV -> aorta -> systemic ->
    // venous return -> RA.
    const char* pulmonaryChain[] = {
        "heart.chamber.ra", "valve.tricuspid", "heart.chamber.rv",
        "valve.pulmonary", "pulmonary.trunk", "pulmonary.artery.right",
        "pulmonary.arteriole.right", "pulmonary.capillary.right",
        "pulmonary.venule.right", "pulmonary.vein.right_superior",
        "heart.chamber.la", "valve.mitral", "heart.chamber.lv",
        "valve.aortic", "aorta.root", "aorta.ascending", "aorta.arch",
        "aorta.descending_thoracic", "aorta.descending_abdominal",
        "artery.common_iliac.right", "artery.external_iliac.right",
        "artery.femoral.right", "capillary.systemic.lower",
        "vena.femoral.right", "vena.external_iliac.right",
        "vena.common_iliac.right", "vena.cava.inferior", "heart.chamber.ra"};
    bool chainValid = true;
    for (size_t i = 0; i + 1 < sizeof(pulmonaryChain) / sizeof(pulmonaryChain[0]); ++i) {
        const auto* a = CardiopulmonaryCatalogue::find(structures, pulmonaryChain[i]);
        const auto* b = CardiopulmonaryCatalogue::find(structures, pulmonaryChain[i + 1]);
        if (!a || !b) { chainValid = false; break; }
        const bool direct = a->outletId == b->id || b->inletId == a->id ||
            b->outletId == a->id || a->inletId == b->id ||
            a->parentId == b->id || b->parentId == a->id;
        if (!direct) { chainValid = false; break; }
    }
    check(chainValid,
          "pulmonary/systemic circulation chain connects chambers, valves, lungs and great vessels");
    const auto* lvStruct = CardiopulmonaryCatalogue::find(structures, "heart.chamber.lv");
    const auto* rvStruct = CardiopulmonaryCatalogue::find(structures, "heart.chamber.rv");
    const auto* laStruct = CardiopulmonaryCatalogue::find(structures, "heart.chamber.la");
    const auto* raStruct = CardiopulmonaryCatalogue::find(structures, "heart.chamber.ra");
    check(lvStruct && rvStruct && laStruct && raStruct &&
              lvStruct->wallThicknessMm > rvStruct->wallThicknessMm * 1.5f &&
              lvStruct->wallThicknessMm > laStruct->wallThicknessMm * 2.0f &&
              lvStruct->wallThicknessMm > raStruct->wallThicknessMm * 2.0f,
          "left ventricular myocardial wall is substantially thicker than right ventricular and atrial walls");
    const auto* trachea = CardiopulmonaryCatalogue::find(structures, "airway.trachea");
    const auto* carina = CardiopulmonaryCatalogue::find(structures, "airway.carina");
    const auto* mainR = CardiopulmonaryCatalogue::find(structures, "airway.main.right");
    const auto* seg = CardiopulmonaryCatalogue::find(structures, "airway.seg.right_upper_apical");
    const auto* term = CardiopulmonaryCatalogue::find(structures, "airway.bronchiole.terminal.right_upper");
    const auto* alv = CardiopulmonaryCatalogue::find(structures, "alveolar.alveoli.right_upper");
    check(trachea && carina && mainR && seg && term && alv &&
              trachea->outletId == "airway.carina" &&
              mainR->parentId == "airway.carina" &&
              seg->parentId == "airway.lobar.right_upper" &&
              term->parentId != "" && alv->parentId != "",
          "trachea->carina->main/lobar/segmental->bronchiole->alveolar hierarchy connected");

    check(kAnatomicalLayerCount == 62u,
          "62 anatomical layers after appending 18 cardiopulmonary/vascular and 12 digestive layers");
    const std::array<const char*, 18> newLayerKeys = {
        "layer.airway.trachea_bronchi", "layer.airway.bronchioles",
        "layer.lung.alveoli", "layer.lung.parenchyma", "layer.lung.pleura",
        "layer.heart.myocardium", "layer.heart.endocardium",
        "layer.heart.epicardium", "layer.heart.pericardium",
        "layer.heart.valve", "layer.heart.conduction",
        "layer.vessel.coronary_artery", "layer.vessel.coronary_vein",
        "layer.vessel.pulmonary_artery", "layer.vessel.pulmonary_vein",
        "layer.vessel.systemic_artery", "layer.vessel.systemic_vein",
        "layer.circulation.flow"};
    bool layerKeysOk = true;
    for (const char* key : newLayerKeys) {
        AnatomicalLayer l = AnatomicalLayer::Bone;
        if (!anatomicalLayerFromKey(key, l) ||
            std::string(anatomicalLayerKey(l)) != key ||
            std::string(anatomicalLayerDisplayName(l)) == "Unknown")
            layerKeysOk = false;
    }
    check(layerKeysOk, "all cardiopulmonary/vascular layer keys and names round-trip");

    const auto mask = [](CharacterVisualizationMode m) {
        return characterVisualizationLayerMask(m);
    };
    check(kCharacterVisualizationModeCount == 158u &&
              (mask(CharacterVisualizationMode::HeartChambers) &
               anatomicalLayerBit(AnatomicalLayer::HeartEndocardium)) != 0u &&
              (mask(CharacterVisualizationMode::HeartValves) &
               anatomicalLayerBit(AnatomicalLayer::HeartValve)) != 0u &&
              (mask(CharacterVisualizationMode::HeartConduction) &
               anatomicalLayerBit(AnatomicalLayer::HeartConduction)) != 0u &&
              (mask(CharacterVisualizationMode::CoronaryCirculation) &
               anatomicalLayerBit(AnatomicalLayer::CoronaryArtery)) != 0u &&
              (mask(CharacterVisualizationMode::BronchialTree) &
               anatomicalLayerBit(AnatomicalLayer::Bronchioles)) != 0u &&
              (mask(CharacterVisualizationMode::AlveoliInspection) &
               anatomicalLayerBit(AnatomicalLayer::Alveoli)) != 0u &&
              (mask(CharacterVisualizationMode::SystemicArteries) &
               anatomicalLayerBit(AnatomicalLayer::SystemicArtery)) != 0u &&
              (mask(CharacterVisualizationMode::SystemicVeins) &
               anatomicalLayerBit(AnatomicalLayer::SystemicVein)) != 0u &&
              (mask(CharacterVisualizationMode::Circulation) &
               anatomicalLayerBit(AnatomicalLayer::CirculationFlow)) != 0u &&
              (mask(CharacterVisualizationMode::PleuraPericardium) &
               anatomicalLayerBit(AnatomicalLayer::Pericardium)) != 0u,
          "cardiopulmonary visualization modes map to their tissue/hierarchy layers (82 modes)");

    // Controls, profile serialization and hash.
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    check(profile.validate(&error), "default profile with cardiopulmonary controls validates: " + error);
    auto& cp = profile.cardiopulmonary;
    cp.cardiacPhaseOffset = 0.25f;
    cp.respiratoryPhaseOffset = 0.75f;
    cp.cardiacContractionScale = 0.8f;
    cp.respiratoryExpansionScale = 0.7f;
    cp.valveExcursionScale = 0.9f;
    cp.flowSpeed = 1.5f;
    cp.flowPulseDensity = 0.8f;
    cp.alveolarLod = 0.5f;
    profile.heartbeatRateHz = 1.6f;
    profile.breathingRateHz = 0.35f;
    profile.isolatedCardiopulmonaryStructure = "heart.chamber.lv";
    check(profile.validate(&error), "edited cardiopulmonary controls validate: " + error);
    CharacterAnatomyProfile roundtrip;
    check(roundtrip.fromJson(profile.toJson(), &error) &&
              std::abs(roundtrip.cardiopulmonary.cardiacPhaseOffset - 0.25f) < 1e-4f &&
              std::abs(roundtrip.cardiopulmonary.respiratoryPhaseOffset - 0.75f) < 1e-4f &&
              std::abs(roundtrip.cardiopulmonary.flowSpeed - 1.5f) < 1e-4f &&
              std::abs(roundtrip.cardiopulmonary.alveolarLod - 0.5f) < 1e-4f &&
              roundtrip.isolatedCardiopulmonaryStructure == "heart.chamber.lv" &&
              roundtrip.contentHash() == profile.contentHash() &&
              profile.contentHash() != CharacterAnatomyProfile::defaultHuman().contentHash(),
          "cardiopulmonary controls serialize, round-trip and participate in profile hash");
}

static std::vector<const CharacterPrimitive*> groupPrimitives(
    const std::vector<CharacterPrimitive>& all, AnatomicalLayer layer,
    uint32_t group = 0, bool matchGroup = false) {
    std::vector<const CharacterPrimitive*> out;
    for (const CharacterPrimitive& p : all) {
        if (p.layer != layer) continue;
        if (matchGroup && p.surfaceGroup != group) continue;
        out.push_back(&p);
    }
    return out;
}

static glm::vec3 boundsSize(const std::vector<const CharacterPrimitive*>& list) {
    if (list.empty()) return glm::vec3(0.0f);
    glm::vec3 mn(1e30f), mx(-1e30f);
    for (const CharacterPrimitive* p : list) {
        const float r = std::max(p->radii.x, std::max(p->radii.y, p->radii.z));
        mn = glm::min(mn, p->center - glm::vec3(r));
        mx = glm::max(mx, p->center + glm::vec3(r));
    }
    return mx - mn;
}

static void testGeometryMotionSdfAndPerformance() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    profile.cardiopulmonary.cardiacAnimationEnabled = false;
    profile.cardiopulmonary.respiratoryAnimationEnabled = false;
    profile.cardiopulmonary.circulationFlowEnabled = true;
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
        if (static_cast<uint32_t>(p.layer) < kAnatomicalLayerCount)
            ++counts[static_cast<size_t>(p.layer)];
    }
    check(finite, "all cardiopulmonary/vascular primitives are finite with positive radii");

    const std::array<AnatomicalLayer, 18> required = {
        AnatomicalLayer::TracheaBronchi, AnatomicalLayer::Bronchioles,
        AnatomicalLayer::Alveoli, AnatomicalLayer::LungParenchyma,
        AnatomicalLayer::Pleura, AnatomicalLayer::HeartMyocardium,
        AnatomicalLayer::HeartEndocardium, AnatomicalLayer::HeartEpicardium,
        AnatomicalLayer::Pericardium, AnatomicalLayer::HeartValve,
        AnatomicalLayer::HeartConduction, AnatomicalLayer::CoronaryArtery,
        AnatomicalLayer::CoronaryVein, AnatomicalLayer::PulmonaryArtery,
        AnatomicalLayer::PulmonaryVein, AnatomicalLayer::SystemicArtery,
        AnatomicalLayer::SystemicVein, AnatomicalLayer::CirculationFlow};
    bool allLayers = true;
    for (AnatomicalLayer l : required) {
        if (counts[static_cast<size_t>(l)] <= 0) {
            allLayers = false;
            std::cout << "MISSING cardiopulmonary layer: " << anatomicalLayerKey(l) << "\n";
        }
    }
    check(allLayers,
          "builder emits tracheobronchial, alveolar, lobar, pleural, heart wall/chamber/valve/conduction/pericardium, coronary, pulmonary/systemic and flow layers");

    const auto structures = CardiopulmonaryCatalogue::createDefaultHuman();
    const auto structGroup = [&](const char* id) -> uint32_t {
        const int idx = CardiopulmonaryCatalogue::indexOf(structures, id);
        return idx >= 0 ? 4000u + static_cast<uint32_t>(idx) : 0u;
    };
    const auto groupCount = [&](const char* id) {
        const uint32_t g = structGroup(id);
        int c = 0;
        for (const CharacterPrimitive& p : all)
            if (p.surfaceGroup == g) ++c;
        return c;
    };
    check(groupCount("heart.chamber.ra") > 0 && groupCount("heart.chamber.rv") > 0 &&
              groupCount("heart.chamber.la") > 0 && groupCount("heart.chamber.lv") > 0 &&
              groupCount("heart.wall.myocardium") > 0 &&
              groupCount("heart.wall.endocardium") > 0 &&
              groupCount("heart.wall.epicardium") > 0 &&
              groupCount("heart.septum.interventricular") > 0 &&
              groupCount("heart.moderator_band") > 0 &&
              groupCount("heart.papillary.rv") > 0 && groupCount("heart.papillary.lv") > 0 &&
              groupCount("heart.chordae.rv") > 0 && groupCount("heart.chordae.lv") > 0,
          "four chambers, wall layers, interventricular septum, moderator band, papillary muscles and chordae have geometry");
    check(groupCount("valve.tricuspid") > 0 && groupCount("valve.pulmonary") > 0 &&
              groupCount("valve.mitral") > 0 && groupCount("valve.aortic") > 0 &&
              groupCount("valve.fibrous_skeleton") > 0 &&
              groupCount("valve.tricuspid.annulus") > 0 &&
              groupCount("valve.mitral.annulus") > 0 &&
              groupCount("valve.aortic.annulus") > 0 &&
              groupCount("valve.pulmonary.annulus") > 0,
          "tricuspid/pulmonary/mitral/aortic valve leaflets, annuli and fibrous skeleton have geometry");
    check(groupCount("conduction.sa_node") > 0 && groupCount("conduction.av_node") > 0 &&
              groupCount("conduction.av_bundle") > 0 &&
              groupCount("conduction.right_bundle") > 0 &&
              groupCount("conduction.left_bundle") > 0 &&
              groupCount("conduction.purkinje") > 4,
          "SA/AV nodes, His bundle, right/left bundle branches and Purkinje network geometry present");
    check(groupCount("coronary.lca") > 0 && groupCount("coronary.lad") > 0 &&
              groupCount("coronary.circumflex") > 0 && groupCount("coronary.rca") > 0 &&
              groupCount("coronary.vein.great") > 0 &&
              groupCount("coronary.vein.middle") > 0 &&
              groupCount("coronary.vein.small") > 0 &&
              groupCount("coronary.sinus") > 0,
          "coronary arteries (LCA/LAD/circumflex/RCA branches) and cardiac veins/sinus geometry present");
    check(groupCount("lung.right.upper") > 0 && groupCount("lung.right.middle") > 0 &&
              groupCount("lung.right.lower") > 0 && groupCount("lung.left.upper") > 0 &&
              groupCount("lung.left.lower") > 0 && groupCount("lung.left.lingula") > 0 &&
              groupCount("fissure.right.horizontal") > 0 &&
              groupCount("fissure.right.oblique") > 0 &&
              groupCount("fissure.left.oblique") > 0 &&
              groupCount("pleura.right.upper") > 0 && groupCount("pleura.left.lower") > 0 &&
              groupCount("pericardium.fibrous") > 0 &&
              groupCount("pericardium.serous_parietal") > 0,
          "right three lobes, left two lobes+lingula, fissures and pleura/pericardium shells have geometry");
    check(groupCount("airway.trachea") > 0 && groupCount("airway.carina") > 0 &&
              groupCount("airway.main.right") > 0 && groupCount("airway.main.left") > 0 &&
              groupCount("airway.lobar.right_upper") > 0 &&
              groupCount("airway.seg.right_upper_apical") > 0 &&
              groupCount("airway.seg.left_lower_posterior_basal") > 0 &&
              groupCount("airway.bronchiole.terminal.right_upper") > 0 &&
              groupCount("airway.bronchiole.respiratory.left_lower") > 0 &&
              groupCount("alveolar.alveoli.right_upper") > 0 &&
              groupCount("alveolar.capillary.left_lower") > 0,
          "trachea/carina, main/lobar/segmental bronchi, bronchioles, alveoli, septa and alveolar-capillary geometry present");
    check(groupCount("pulmonary.trunk") > 0 && groupCount("pulmonary.artery.right") > 0 &&
              groupCount("pulmonary.artery.left") > 0 &&
              groupCount("pulmonary.vein.right_superior") > 0 &&
              groupCount("pulmonary.vein.left_inferior") > 0 &&
              groupCount("aorta.arch") > 0 && groupCount("aorta.descending_abdominal") > 0 &&
              groupCount("artery.right_common_carotid") > 0 &&
              groupCount("artery.femoral.left") > 0 &&
              groupCount("artery.tibial.right") > 0 &&
              groupCount("vena.cava.superior") > 0 && groupCount("vena.cava.inferior") > 0 &&
              groupCount("vena.jugular.internal.left") > 0 &&
              groupCount("vena.hepatic") > 0 && groupCount("vena.renal.left") > 0,
          "pulmonary trunk/arteries/veins and connected systemic arterial/venous great-vessel and limb trees have geometry");

    // Thoracic spatial integration: lungs/heart/airways stay inside thoracic
    // bounds and heart is left-sided with apex inferior to base.
    glm::vec3 heartMin(1e30f), heartMax(-1e30f), lungMin(1e30f), lungMax(-1e30f);
    bool thoraxFinite = true;
    for (const CharacterPrimitive& p : all) {
        if (!isCardiopulmonaryLayer(p.layer)) continue;
        if (p.layer == AnatomicalLayer::HeartMyocardium ||
            p.layer == AnatomicalLayer::HeartEndocardium ||
            p.layer == AnatomicalLayer::HeartEpicardium) {
            const float r = std::max(p.radii.x, std::max(p.radii.y, p.radii.z));
            heartMin = glm::min(heartMin, p.center - glm::vec3(r));
            heartMax = glm::max(heartMax, p.center + glm::vec3(r));
        }
        if (p.layer == AnatomicalLayer::LungParenchyma) {
            const float r = std::max(p.radii.x, std::max(p.radii.y, p.radii.z));
            lungMin = glm::min(lungMin, p.center - glm::vec3(r));
            lungMax = glm::max(lungMax, p.center + glm::vec3(r));
        }
    }
    check(thoraxFinite &&
              heartMin.x > -0.15f && heartMax.x < 0.16f &&
              heartMin.y > 1.18f && heartMax.y < 1.48f &&
              heartMin.z > -0.11f && heartMax.z < 0.15f &&
              lungMin.x > -0.16f && lungMax.x < 0.16f &&
              lungMin.y > 1.08f && lungMax.y < 1.48f &&
              lungMin.z > -0.10f && lungMax.z < 0.15f &&
              heartMax.x > -heartMin.x + 0.01f,
          "heart and lungs are spatially integrated inside the thoracic cage with left-sided heart orientation");

    // Cardiac and respiratory mechanics: deterministic phase response,
    // contraction/expansion and valve/flow motion.
    CharacterAnatomyProfile p0 = profile, p1 = profile;
    p0.cardiopulmonary.cardiacAnimationEnabled = true;
    p0.cardiopulmonary.respiratoryAnimationEnabled = true;
    p1.cardiopulmonary = p0.cardiopulmonary;
    p0.cardiopulmonary.cardiacPhaseOffset = 0.0f;
    p0.cardiopulmonary.respiratoryPhaseOffset = 0.0f;
    p1.cardiopulmonary.cardiacPhaseOffset = 0.5f;
    p1.cardiopulmonary.respiratoryPhaseOffset = 0.5f;
    p0.cardiopulmonary.circulationFlowEnabled = true;
    p1.cardiopulmonary.circulationFlowEnabled = true;
    const auto build0 = CharacterAnatomyBuilder::buildAll(
        skeleton, p0, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto build0b = CharacterAnatomyBuilder::buildAll(
        skeleton, p0, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto build1 = CharacterAnatomyBuilder::buildAll(
        skeleton, p1, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto sameBuild = [](const std::vector<CharacterPrimitive>& a,
                              const std::vector<CharacterPrimitive>& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (glm::length(a[i].center - b[i].center) > 1e-6f ||
                glm::length(a[i].radii - b[i].radii) > 1e-6f ||
                a[i].surfaceGroup != b[i].surfaceGroup ||
                a[i].layer != b[i].layer)
                return false;
        }
        return true;
    };
    check(sameBuild(build0, build0b),
          "cardiopulmonary animation is deterministic for identical rate/phase/time inputs");
    const auto lv0 = groupPrimitives(build0, AnatomicalLayer::HeartEndocardium,
                                     structGroup("heart.chamber.lv"), true);
    const auto lv1 = groupPrimitives(build1, AnatomicalLayer::HeartEndocardium,
                                     structGroup("heart.chamber.lv"), true);
    const glm::vec3 lvSize0 = boundsSize(lv0), lvSize1 = boundsSize(lv1);
    const float lvDelta = std::abs(lvSize0.x - lvSize1.x) +
                          std::abs(lvSize0.y - lvSize1.y) +
                          std::abs(lvSize0.z - lvSize1.z);
    const auto lungs0 = groupPrimitives(build0, AnatomicalLayer::LungParenchyma);
    const auto lungs1 = groupPrimitives(build1, AnatomicalLayer::LungParenchyma);
    const glm::vec3 lungSize0 = boundsSize(lungs0), lungSize1 = boundsSize(lungs1);
    const float lungDelta = glm::length(lungSize1 - lungSize0);
    const auto valves0 = groupPrimitives(build0, AnatomicalLayer::HeartValve);
    const auto valves1 = groupPrimitives(build1, AnatomicalLayer::HeartValve);
    bool valveMoved = valves0.size() == valves1.size() && !valves0.empty();
    if (valveMoved) {
        float move = 0.0f;
        for (size_t i = 0; i < valves0.size(); ++i) {
            move += glm::length(valves0[i]->center - valves1[i]->center);
            move += glm::length(valves0[i]->radii - valves1[i]->radii);
        }
        valveMoved = move > 1e-4f;
    }
    const auto flow0 = groupPrimitives(build0, AnatomicalLayer::CirculationFlow);
    const auto flow1 = groupPrimitives(build1, AnatomicalLayer::CirculationFlow);
    bool flowMoved = flow0.size() == flow1.size() && !flow0.empty();
    if (flowMoved) {
        float move = 0.0f;
        for (size_t i = 0; i < flow0.size(); ++i)
            move += glm::length(flow0[i]->center - flow1[i]->center);
        flowMoved = move > 1e-4f;
    }
    check(lvDelta > 1.0e-4f && lungDelta > 1.0e-4f,
          "cardiac phase changes left-ventricular chamber volume and respiratory phase expands/contracts lungs");
    check(valveMoved, "cardiac phase moves valve leaflets/cusps (opening/closing excursion)");
    check(flowMoved, "circulation flow markers advance along vessel routes with the cardiac cycle");

    // LOD: reduced alveolar detail emits fewer primitives.
    CharacterAnatomyProfile lodLow = profile, lodHigh = profile;
    lodLow.cardiopulmonary.alveolarLod = 0.3f;
    lodHigh.cardiopulmonary.alveolarLod = 1.0f;
    lodLow.cardiopulmonary.circulationFlowEnabled = false;
    lodHigh.cardiopulmonary.circulationFlowEnabled = false;
    const auto lowPrims = CharacterAnatomyBuilder::buildAll(
        skeleton, lodLow, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto highPrims = CharacterAnatomyBuilder::buildAll(
        skeleton, lodHigh, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto alvLow = groupPrimitives(lowPrims, AnatomicalLayer::Alveoli);
    const auto alvHigh = groupPrimitives(highPrims, AnatomicalLayer::Alveoli);
    check(alvLow.size() < alvHigh.size(),
          "alveolar LOD reduces microscopic alveolar geometry (" +
              std::to_string(alvLow.size()) + " < " + std::to_string(alvHigh.size()) + ")");

    // SDF/Lipschitz/CPU-GPU packed parity and budget.
    std::vector<CharacterPrimitive> cardiopulmonary;
    for (const CharacterPrimitive& p : all) {
        if (isCardiopulmonaryLayer(p.layer) &&
            p.layer != AnatomicalLayer::CirculationFlow)
            cardiopulmonary.push_back(p);
    }
    CharacterSdfModel model;
    const auto tM0 = Clock::now();
    model.build(cardiopulmonary);
    const double modelMs = ms(tM0);
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tP0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tP0);
    uint64_t mask = 0u;
    for (AnatomicalLayer l : required) mask |= anatomicalLayerBit(l);
    bool parity = true, lipschitz = true;
    for (size_t i = 0; i < cardiopulmonary.size(); i += 23u) {
        const CharacterPrimitive& p = cardiopulmonary[i];
        const glm::vec3 probe = p.center + glm::vec3(
            p.radii.x * 0.15f, p.radii.y * 0.15f, 0.0f);
        const float direct = model.evaluate(probe, mask);
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, probe, mask);
        if (!std::isfinite(direct) || !std::isfinite(packed) ||
            std::abs(direct - packed) > 4.0e-4f)
            parity = false;
        const float step = 0.0008f;
        const glm::vec3 d = glm::normalize(glm::vec3(0.3f, 0.7f, 0.5f));
        const float f0 = model.evaluate(p.center, mask);
        const float f1 = model.evaluate(p.center + d * step, mask);
        if (!std::isfinite(f0) || !std::isfinite(f1) ||
            std::abs(f1 - f0) > step * 1.35f + 4.0e-5f)
            lipschitz = false;
    }
    // Style attribution parity: representative new layers must preserve
    // their distinct material styles through the grouped SDF model.
    CharacterMaterialStyle lungStyle = CharacterMaterialStyle::Skin;
    AnatomicalLayer lungLayer = AnatomicalLayer::Bone;
    uint32_t lungGroup = 0u;
    const CharacterPrimitive* lungProbe = nullptr;
    for (const CharacterPrimitive& p : cardiopulmonary)
        if (p.layer == AnatomicalLayer::LungParenchyma) { lungProbe = &p; break; }
    if (lungProbe) {
        model.evaluateWithLayerAndStyle(lungProbe->center,
                                        anatomicalLayerBit(lungProbe->layer),
                                        lungLayer, lungStyle, lungGroup);
    }
    CharacterMaterialStyle heartStyle = CharacterMaterialStyle::Skin;
    AnatomicalLayer heartLayer = AnatomicalLayer::Bone;
    uint32_t heartGroup = 0u;
    const CharacterPrimitive* heartProbe = nullptr;
    for (const CharacterPrimitive& p : cardiopulmonary)
        if (p.layer == AnatomicalLayer::HeartEndocardium) { heartProbe = &p; break; }
    if (heartProbe) {
        model.evaluateWithLayerAndStyle(heartProbe->center,
                                        anatomicalLayerBit(heartProbe->layer),
                                        heartLayer, heartStyle, heartGroup);
    }
    CharacterMaterialStyle packedLungStyle = CharacterMaterialStyle::Skin;
    CharacterMaterialStyle packedHeartStyle = CharacterMaterialStyle::Skin;
    if (lungProbe) {
        CharacterSdfModel::evaluatePackedWords(
            words, field, lungProbe->center,
            anatomicalLayerBit(lungProbe->layer), &packedLungStyle);
    }
    if (heartProbe) {
        CharacterSdfModel::evaluatePackedWords(
            words, field, heartProbe->center,
            anatomicalLayerBit(heartProbe->layer), &packedHeartStyle);
    }
    check(lungProbe && heartProbe &&
              (lungStyle == CharacterMaterialStyle::LungParenchyma ||
               lungStyle == CharacterMaterialStyle::Bronchus) &&
              heartStyle == CharacterMaterialStyle::Endocardium &&
              packedLungStyle == lungStyle && packedHeartStyle == heartStyle,
          "cardiopulmonary SDF preserves distinct lung/heart material style attribution in CPU and packed GPU words (" +
              std::to_string(static_cast<uint32_t>(lungStyle)) + "/" +
              std::to_string(static_cast<uint32_t>(heartStyle)) + ")");
    bool paletteOk = true;
    for (uint32_t v = 35u; v < 64u; ++v) {
        const auto mapped = characterMaterialShaderStyle(
            static_cast<CharacterMaterialStyle>(v));
        if (static_cast<uint32_t>(mapped) > 34u) paletteOk = false;
    }
    check(paletteOk,
          "Task 14/15 GPU palette aliases map every new style onto the compact 0..34 flat-shade palette");
    check(field.valid && parity,
          "cardiopulmonary SDF packs GPU words with CPU/GPU parity and finite distances");
    check(lipschitz, "cardiopulmonary SDF respects conservative Lipschitz bounds");
    check(words.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "cardiopulmonary field fits the 4 MiB combined-field budget");

    // Deformer posed update, full field size and CPU timings.
    CharacterAnatomyDeformer deformer;
    deformer.configure(skeleton, profile);
    const auto tD0 = Clock::now();
    deformer.update(SkeletonPose{}, nullptr, 0.0f, 0.0f, true);
    const double deformerMs = ms(tD0);
    CharacterSdfModel fullModel;
    fullModel.build(deformer.primitives());
    std::vector<glm::vec4> fullWords;
    CharacterSdfPackedField fullField;
    fullModel.packGpuWords(fullWords, fullField);
    check(fullField.valid &&
              fullWords.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "complete posed anatomy with cardiopulmonary system fits the 4 MiB / 262,144-vec4 capacity (" +
              std::to_string(fullWords.size()) + " words)");

    const auto tE0 = Clock::now();
    double acc = 0.0;
    int samples = 0;
    for (int rep = 0; rep < 6; ++rep)
        for (size_t i = 0; i < cardiopulmonary.size(); i += 17u) {
            acc += model.evaluate(cardiopulmonary[i].center, mask);
            ++samples;
        }
    const double evalUs = ms(tE0) * 1000.0 / std::max(samples, 1);
    check(std::isfinite(acc) && evalUs > 0.0,
          "cardiopulmonary SDF query timing measured");

    std::cout << "[CardiopulmonaryBenchmark] totalPrimitives=" << all.size()
              << " cardiopulmonaryPrimitives=" << cardiopulmonary.size()
              << " heart=" << (counts[static_cast<size_t>(AnatomicalLayer::HeartMyocardium)] +
                               counts[static_cast<size_t>(AnatomicalLayer::HeartEndocardium)] +
                               counts[static_cast<size_t>(AnatomicalLayer::HeartEpicardium)] +
                               counts[static_cast<size_t>(AnatomicalLayer::Pericardium)] +
                               counts[static_cast<size_t>(AnatomicalLayer::HeartValve)] +
                               counts[static_cast<size_t>(AnatomicalLayer::HeartConduction)] +
                               counts[static_cast<size_t>(AnatomicalLayer::CoronaryArtery)] +
                               counts[static_cast<size_t>(AnatomicalLayer::CoronaryVein)])
              << " lungs=" << (counts[static_cast<size_t>(AnatomicalLayer::LungParenchyma)] +
                               counts[static_cast<size_t>(AnatomicalLayer::Pleura)] +
                               counts[static_cast<size_t>(AnatomicalLayer::TracheaBronchi)] +
                               counts[static_cast<size_t>(AnatomicalLayer::Bronchioles)] +
                               counts[static_cast<size_t>(AnatomicalLayer::Alveoli)])
              << " pulmonaryVessels="
              << (counts[static_cast<size_t>(AnatomicalLayer::PulmonaryArtery)] +
                  counts[static_cast<size_t>(AnatomicalLayer::PulmonaryVein)])
              << " systemicArteries=" << counts[static_cast<size_t>(AnatomicalLayer::SystemicArtery)]
              << " systemicVeins=" << counts[static_cast<size_t>(AnatomicalLayer::SystemicVein)]
              << " flowMarkers=" << counts[static_cast<size_t>(AnatomicalLayer::CirculationFlow)]
              << " cpWords=" << words.size()
              << " cpBytes=" << words.size() * sizeof(glm::vec4)
              << " fullWords=" << fullWords.size()
              << " fullBytes=" << fullWords.size() * sizeof(glm::vec4)
              << " buildAllAvgMs=" << buildMs
              << " cpModelMs=" << modelMs
              << " packMs=" << packMs
              << " deformerUpdateMs=" << deformerMs
              << " sdfQueryUs=" << evalUs << "\n";
}

int main() {
    testInventoryConnectivityAndVisualization();
    testGeometryMotionSdfAndPerformance();
    std::cout << "human_cardiopulmonary_system_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
