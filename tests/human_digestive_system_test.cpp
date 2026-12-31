// Task 15 CPU contract and benchmark for the complete human digestive system
// and spatial integration with the existing anatomy.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/DigestiveCatalogue.hpp"
#include "src/core/character/DigestiveProfile.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterDigestiveMucosaFilter.hpp"
#include "src/geometry/character/CharacterAnatomyDeformer.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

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
    if (!finiteVec3(p.center) || !std::isfinite(p.radii.x) || p.radii.x <= 0.0f ||
        !std::isfinite(p.radii.y) || p.radii.y <= 0.0f ||
        !std::isfinite(p.radii.z) || p.radii.z <= 0.0f ||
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

static bool isDigestiveLayer(AnatomicalLayer l) {
    return static_cast<uint32_t>(l) >= static_cast<uint32_t>(AnatomicalLayer::OralDigestive) &&
           static_cast<uint32_t>(l) <= static_cast<uint32_t>(AnatomicalLayer::PeritoneumParietal);
}

static const DigestiveStructure* findStruct(
    const std::vector<DigestiveStructure>& s, const char* id) {
    return DigestiveCatalogue::find(s, id);
}

static bool linked(const std::vector<DigestiveStructure>& s, const char* a, const char* b) {
    const DigestiveStructure* x = findStruct(s, a);
    if (!x) return false;
    return x->outletId == b || x->parentId == b;
}

static void testCatalogueConnectivityAndSchema() {
    using K = DigestiveStructureKind;
    const auto s = DigestiveCatalogue::createDefaultHuman();
    std::string error;
    check(DigestiveCatalogue::validate(s, &error),
          "digestive catalogue validates unique ids and references: " + error);
    check(s.size() >= 150u,
          "comprehensive digestive catalogue (" + std::to_string(s.size()) + " structures)");
    std::array<int, kDigestiveStructureKindCount> kinds{};
    std::set<std::string> ids;
    bool unique = true, layersValid = true;
    for (const DigestiveStructure& x : s) {
        if (!ids.insert(x.id).second) unique = false;
        if (static_cast<uint32_t>(x.kind) < kDigestiveStructureKindCount)
            ++kinds[static_cast<size_t>(x.kind)];
        if (static_cast<uint32_t>(x.layer) >= kAnatomicalLayerCount) layersValid = false;
    }
    check(unique && layersValid, "digestive ids unique and all layers valid");
    const auto kc = [&](K k) { return kinds[static_cast<size_t>(k)]; };
    check(kc(K::MouthStructure) >= 4 && kc(K::PalateStructure) >= 3 &&
              kc(K::TongueRegion) >= 4 && kc(K::ToothGroup) == 32 &&
              kc(K::Gingiva) >= 2 && kc(K::SalivaryGland) >= 6 &&
              kc(K::SalivaryDuct) >= 12,
          "oral cavity, palate, tongue regions, 32 teeth, gingiva, 3 paired salivary glands and ducts catalogued");
    check(kc(K::PharynxRegion) >= 3 && kc(K::PharyngealConstrictor) >= 3 &&
              kc(K::EsophagusSegment) >= 3 && kc(K::Sphincter) >= 4 &&
              kc(K::GastroesophagealJunction) >= 2,
          "naso/oro/laryngopharynx, constrictors, oesophageal segments/narrowings, sphincters and GE junction catalogued");
    check(kc(K::StomachRegion) >= 5 && kc(K::StomachCurvature) >= 2 &&
              kc(K::StomachFold) >= 2 && kc(K::StomachOutlet) >= 1,
          "gastric cardia/fundus/body/antrum/pylorus, curvatures, incisure, rugae/lumen catalogued");
    check(kc(K::SmallIntestineSegment) >= 6 && kc(K::SmallIntestineFlexure) >= 1 &&
              kc(K::IntestinalFold) >= 1 && kc(K::IntestinalVillus) >= 1 &&
              kc(K::IntestinalMicrovillus) >= 1 && kc(K::IleocecalJunction) >= 1 &&
              kc(K::Mesentery) >= 4,
          "duodenal 4 parts, DJ flexure, jejunum/ileum, ileocaecal junction, folds/villi/microvilli and mesenteries catalogued");
    check(kc(K::LargeIntestineSegment) >= 5 && kc(K::ColonFlexure) >= 2 &&
              kc(K::Appendix) >= 1 && kc(K::RectumAnalCanal) >= 2 &&
              kc(K::AnalSphincter) >= 2 && kc(K::Haustrum) >= 1 &&
              kc(K::TaeniaColi) >= 3 && kc(K::EpiploicAppendage) >= 1,
          "cecum/appendix/ascending/transverse/descending/sigmoid/rectum/anal canal, flexures, sphincters, haustra/taeniae/epiploic appendages catalogued");
    check(kc(K::LiverLobe) >= 4 && kc(K::LiverSurface) >= 2 &&
              kc(K::LiverLandmark) >= 1 && kc(K::HepaticLobule) >= 1 &&
              kc(K::HepaticDuct) >= 2 && kc(K::BileDuct) >= 3 &&
              kc(K::GallbladderRegion) >= 3,
          "four liver lobes/surfaces/porta/lobules, hepatic ducts, cystic/common bile ducts and gallbladder regions catalogued");
    check(kc(K::PancreasRegion) >= 5 && kc(K::PancreaticDuct) >= 2,
          "pancreatic head/uncinate/neck/body/tail and main/accessory ducts catalogued");
    check(kc(K::PeritoneumMembrane) >= 2 && kc(K::Omentum) >= 4 &&
              kc(K::Mesentery) >= 4 && kc(K::PeritonealSpace) >= 5,
          "parietal/visceral peritoneum, greater/lesser omenta/ligaments, mesenteries and peritoneal spaces catalogued");
    check(kc(K::DigestiveFlowStage) >= 8,
          "oral, oesophageal, gastric, intestinal, colonic, biliary, pancreatic and absorption flow stages catalogued");

    // Canonical tract continuity chain.
    const std::vector<std::pair<const char*, const char*>> links = {
        {"oral.vestibule", "oral.cavity"}, {"oral.cavity", "oropharynx.transition"},
        {"oropharynx.transition", "pharynx.oropharynx"},
        {"pharynx.oropharynx", "pharynx.laryngopharynx"},
        {"pharynx.laryngopharynx", "esophagus.cervical"},
        {"esophagus.cervical", "esophagus.thoracic"},
        {"esophagus.thoracic", "esophagus.abdominal"},
        {"esophagus.abdominal", "ge.junction"}, {"ge.junction", "stomach.cardia"},
        {"stomach.cardia", "stomach.fundus"}, {"stomach.fundus", "stomach.body"},
        {"stomach.body", "stomach.antrum"}, {"stomach.antrum", "stomach.pyloric_canal"},
        {"stomach.pyloric_canal", "stomach.pylorus"},
        {"stomach.pylorus", "duodenum.superior"},
        {"duodenum.superior", "duodenum.descending"},
        {"duodenum.descending", "duodenum.horizontal"},
        {"duodenum.horizontal", "duodenum.ascending"},
        {"duodenum.ascending", "flexure.duodenojejunal"},
        {"flexure.duodenojejunal", "jejunum.loops"},
        {"jejunum.loops", "ileum.loops"}, {"ileum.loops", "junction.ileocecal"},
        {"junction.ileocecal", "colon.cecum"}, {"colon.cecum", "colon.ascending"},
        {"colon.ascending", "flexure.hepatic"},
        {"flexure.hepatic", "colon.transverse"},
        {"colon.transverse", "flexure.splenic"},
        {"flexure.splenic", "colon.descending"},
        {"colon.descending", "colon.sigmoid"}, {"colon.sigmoid", "rectum"},
        {"rectum", "anal.canal"}};
    bool chain = true;
    for (const auto& [a, b] : links)
        if (!linked(s, a, b)) {
            chain = false;
            std::cout << "MISSING digestive link " << a << " -> " << b << "\n";
        }
    check(chain, "oral cavity -> oesophagus -> stomach -> duodenum -> jejunum/ileum -> caecum -> colon -> rectum/anal canal continuity chain");

    check(linked(s, "duct.hepatic_right", "duct.common_hepatic") &&
              linked(s, "duct.hepatic_left", "duct.common_hepatic") &&
              linked(s, "duct.common_hepatic", "duct.common_bile") &&
              linked(s, "duct.cystic", "duct.common_bile") &&
              linked(s, "duct.common_bile", "ampulla.hepatopancreatic") &&
              linked(s, "ampulla.hepatopancreatic", "duodenum.descending") &&
              linked(s, "duct.pancreatic_main", "ampulla.hepatopancreatic") &&
              linked(s, "duct.pancreatic_accessory", "duodenum.descending") &&
              linked(s, "appendix", "colon.cecum"),
          "biliary hepatic/cystic/common bile duct connections to ampulla/duodenum, pancreatic ducts, and appendiceal connection");

    check(static_cast<uint32_t>(AnatomicalLayer::Count) == 62u &&
              static_cast<uint32_t>(CharacterVisualizationMode::Count) == 180u &&
              kCharacterMaterialStyleCount == 64u,
          "schema counts: 62 anatomical layers, 180 modes, 64 material styles");
    bool layerKeys = true;
    std::set<std::string> lkeys;
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        const auto l = static_cast<AnatomicalLayer>(i);
        if (!lkeys.insert(anatomicalLayerKey(l)).second) layerKeys = false;
        AnatomicalLayer parsed;
        if (!anatomicalLayerFromKey(anatomicalLayerKey(l), parsed) || parsed != l)
            layerKeys = false;
    }
    check(layerKeys, "all 62 anatomical layers have unique round-tripping keys");
    bool modeKeys = true;
    std::set<std::string> mkeys;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto m = static_cast<CharacterVisualizationMode>(i);
        if (!mkeys.insert(characterVisualizationModeKey(m)).second) modeKeys = false;
        CharacterVisualizationMode parsed;
        if (!characterVisualizationModeFromKey(characterVisualizationModeKey(m), parsed) ||
            parsed != m)
            modeKeys = false;
    }
    check(modeKeys, "all 180 visualization modes have unique round-tripping keys");
    const auto mask = [](CharacterVisualizationMode m) {
        return characterVisualizationLayerMask(m);
    };
    check((mask(CharacterVisualizationMode::Digestive) &
           anatomicalLayerBit(AnatomicalLayer::Liver)) != 0u &&
              (mask(CharacterVisualizationMode::DigestiveOralCavity) &
               anatomicalLayerBit(AnatomicalLayer::OralDigestive)) != 0u &&
              (mask(CharacterVisualizationMode::DigestiveStomach) &
               anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa)) != 0u &&
              (mask(CharacterVisualizationMode::DigestiveSmallIntestine) &
               anatomicalLayerBit(AnatomicalLayer::PeritoneumMesentery)) != 0u &&
              (mask(CharacterVisualizationMode::DigestiveBiliary) &
               anatomicalLayerBit(AnatomicalLayer::BiliaryTree)) != 0u &&
              (mask(CharacterVisualizationMode::DigestivePancreas) &
               anatomicalLayerBit(AnatomicalLayer::Pancreas)) != 0u &&
              (mask(CharacterVisualizationMode::DigestiveInternalLumens) &
               anatomicalLayerBit(AnatomicalLayer::DigestiveFlow)) != 0u,
          "digestive modes map to organ/tract/accessory/peritoneum/lumen/flow layers");
    bool palette = true;
    for (uint32_t v = 54u; v < 64u; ++v) {
        const auto mapped = characterMaterialShaderStyle(
            static_cast<CharacterMaterialStyle>(v));
        if (static_cast<uint32_t>(mapped) > 34u) palette = false;
    }
    check(palette, "digestive styles 54..63 map to compact 0..34 flat-shader palette families");

    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    check(profile.validate(&error), "default profile with digestive controls validates: " + error);
    auto& d = profile.digestive;
    d.processSpeed = 1.8f;
    d.processPhase = 0.42f;
    d.detailLod = 0.5f;
    d.distensionScale = 1.25f;
    d.oralStageEnabled = false;
    profile.isolatedDigestiveStructure = "stomach.body";
    CharacterAnatomyProfile rt;
    const bool parsed = rt.fromJson(profile.toJson(), &error);
    if (!parsed)
        std::cout << "roundtrip parse failed: " << error << "\n";
    const bool cond1 = parsed &&
        std::abs(rt.digestive.processSpeed - 1.8f) < 1e-4f &&
        std::abs(rt.digestive.processPhase - 0.42f) < 1e-4f &&
        std::abs(rt.digestive.detailLod - 0.5f) < 1e-4f &&
        !rt.digestive.oralStageEnabled &&
        rt.isolatedDigestiveStructure == "stomach.body" &&
        rt.contentHash() == profile.contentHash() &&
        rt.contentHash() != CharacterAnatomyProfile::defaultHuman().contentHash();
    if (!cond1) {
        std::cout << "DBG parsed=" << parsed
                  << " speed=" << rt.digestive.processSpeed
                  << " phase=" << rt.digestive.processPhase
                  << " lod=" << rt.digestive.detailLod
                  << " oral=" << rt.digestive.oralStageEnabled
                  << " iso='" << rt.isolatedDigestiveStructure << "'"
                  << " hashEq=" << (rt.contentHash() == profile.contentHash())
                  << " hashDiff=" << (rt.contentHash() != CharacterAnatomyProfile::defaultHuman().contentHash())
                  << "\n";
    }
    check(cond1,
          "digestive profile controls/isolate serialize, round-trip and affect content hash");
}

static int countLayer(const std::vector<CharacterPrimitive>& all, AnatomicalLayer l) {
    int c = 0;
    for (const CharacterPrimitive& p : all)
        if (p.layer == l) ++c;
    return c;
}

static std::vector<glm::vec3> digestPrimitiveSamples(
    const CharacterPrimitive& p) {
    std::vector<glm::vec3> out;
    if (!p.sweep.empty()) {
        for (const CharacterSweepSample& sm : p.sweep) {
            const glm::vec3 wp = p.center + sm.position;
            out.push_back(wp);
            out.push_back(wp + sm.normal * sm.radii.y);
            out.push_back(wp - sm.normal * sm.radii.y);
        }
    } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const glm::quat q = glm::normalize(p.rotation);
        const glm::vec3 axis = q * glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 sideX = q * glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 sideZ = q * glm::vec3(0.0f, 0.0f, 1.0f);
        const float half = p.radii.z;
        for (const float sign : {-1.0f, 1.0f}) {
            const glm::vec3 c = p.center + axis * (sign * half);
            const float r = sign < 0.0f ? p.radii.x : p.radii.y;
            out.push_back(c);
            out.push_back(c + sideX * r);
            out.push_back(c - sideX * r);
            out.push_back(c + sideZ * r);
            out.push_back(c - sideZ * r);
        }
        out.push_back(p.center);
    } else {
        out.push_back(p.center);
        // Axis, face-diagonal and edge-diagonal directions give a dense
        // surface sample set for contact/overlap tests between ellipsoids.
        const float d = 0.57735027f;
        const float e = 0.70710678f;
        const std::array<glm::vec3, 26> dirs = {{
            {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},
            {d,d,d},{d,d,-d},{d,-d,d},{d,-d,-d},
            {-d,d,d},{-d,d,-d},{-d,-d,d},{-d,-d,-d},
            {e,e,0},{e,-e,0},{-e,e,0},{-e,-e,0},
            {e,0,e},{e,0,-e},{-e,0,e},{-e,0,-e},
            {0,e,e},{0,e,-e},{0,-e,e},{0,-e,-e}}};
        for (const glm::vec3& dir : dirs)
            out.push_back(p.center + p.rotation * (dir * p.radii));
    }
    return out;
}

struct DigestiveGroupGeometry {
    std::map<std::string, std::vector<CharacterPrimitive>> prims;
    mutable std::map<std::string, CharacterSdfModel> models;
    mutable std::set<std::string> built;
    mutable std::map<std::string, CharacterSdfModel> solidModels;
    mutable std::set<std::string> solidBuilt;
    uint64_t mask = kAllAnatomicalLayersMask;

    DigestiveGroupGeometry(const std::vector<CharacterPrimitive>& dig,
                           const std::vector<DigestiveStructure>& structures) {
        for (const CharacterPrimitive& p : dig) {
            if (p.surfaceGroup < CharacterSurfaceGroupId::kDigestiveBase) continue;
            const size_t idx =
                static_cast<size_t>(p.surfaceGroup -
                                    CharacterSurfaceGroupId::kDigestiveBase);
            if (idx >= structures.size()) continue;
            prims[structures[idx].id].push_back(p);
        }
    }
    bool has(const char* id) const {
        auto it = prims.find(id);
        return it != prims.end() && !it->second.empty();
    }
    float sdf(const char* id, const glm::vec3& p) const {
        auto it = prims.find(id);
        if (it == prims.end()) return 1.0e9f;
        if (built.insert(id).second)
            models[id].build(it->second, 1.0f);
        return models.at(id).evaluate(p, mask);
    }
    // Solid (additive-only) SDF: ignores lumen subtraction so wall/shell
    // contact and organ-clearance checks test the outer anatomical surfaces.
    float solidSdf(const char* id, const glm::vec3& p) const {
        auto it = prims.find(id);
        if (it == prims.end()) return 1.0e9f;
        if (solidBuilt.insert(id).second) {
            std::vector<CharacterPrimitive> solid;
            for (const CharacterPrimitive& p0 : it->second)
                if (!p0.subtractive) solid.push_back(p0);
            solidModels[id].build(solid, 1.0f);
        }
        return solidModels.at(id).evaluate(p, mask);
    }
    glm::vec3 center(const char* id) const {
        auto it = prims.find(id);
        if (it == prims.end()) return glm::vec3(0.0f);
        glm::vec3 sum(0.0f);
        for (const CharacterPrimitive& p : it->second) sum += p.center;
        return sum / static_cast<float>(it->second.size());
    }
    std::vector<glm::vec3> samples(const char* id) const {
        std::vector<glm::vec3> out;
        auto it = prims.find(id);
        if (it == prims.end()) return out;
        for (const CharacterPrimitive& p : it->second) {
            const auto s = digestPrimitiveSamples(p);
            out.insert(out.end(), s.begin(), s.end());
        }
        return out;
    }
    float minSdfOfOtherAt(const char* other, const char* source) const {
        float m = 1.0e9f;
        for (const glm::vec3& p : samples(source))
            m = std::min(m, sdf(other, p));
        return m;
    }
    float minSolidSdfOfOtherAt(const char* other, const char* source) const {
        float m = 1.0e9f;
        for (const glm::vec3& p : samples(source))
            m = std::min(m, solidSdf(other, p));
        return m;
    }
};

static void testGeometrySpatialAnimationAndPerformance() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    profile.cardiopulmonary.cardiacAnimationEnabled = false;
    profile.cardiopulmonary.respiratoryAnimationEnabled = false;
    profile.digestive.processAnimationEnabled = false;
    profile.digestive.detailLod = 1.0f;
    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    const auto t0 = Clock::now();
    std::vector<CharacterPrimitive> all;
    for (int i = 0; i < 3; ++i)
        all = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const double buildMs = ms(t0) / 3.0;
    std::array<int, kAnatomicalLayerCount> counts{};
    std::vector<CharacterPrimitive> dig;
    bool finite = true;
    for (const CharacterPrimitive& p : all) {
        if (!primitiveFinite(p)) finite = false;
        if (static_cast<uint32_t>(p.layer) < kAnatomicalLayerCount)
            ++counts[static_cast<uint32_t>(p.layer)];
        if (isDigestiveLayer(p.layer)) dig.push_back(p);
    }
    check(finite && !dig.empty(), "all digestive primitives are finite with positive radii");
    const std::array<AnatomicalLayer, 13> required = {
        AnatomicalLayer::OralDigestive, AnatomicalLayer::SalivaryGlands,
        AnatomicalLayer::PharynxEsophagus, AnatomicalLayer::Stomach,
        AnatomicalLayer::SmallIntestine, AnatomicalLayer::LargeIntestine,
        AnatomicalLayer::Liver, AnatomicalLayer::BiliaryTree,
        AnatomicalLayer::Pancreas, AnatomicalLayer::PeritoneumMesentery,
        AnatomicalLayer::DigestiveMucosa, AnatomicalLayer::DigestiveFlow,
        AnatomicalLayer::PeritoneumParietal};
    bool allLayers = true;
    for (AnatomicalLayer l : required)
        if (counts[static_cast<uint32_t>(l)] <= 0) {
            allLayers = false;
            std::cout << "MISSING digestive layer: " << anatomicalLayerKey(l) << "\n";
        }
    check(allLayers,
          "builder emits oral, salivary, pharynx/oesophagus, stomach, small/large intestine, liver, biliary, pancreas, peritoneum/mesentery, mucosa and flow layers");

    const auto structures = DigestiveCatalogue::createDefaultHuman();
    const auto groupCount = [&](const char* id) {
        const int idx = DigestiveCatalogue::indexOf(structures, id);
        if (idx < 0) return 0;
        const uint32_t g = CharacterSurfaceGroupId::kDigestiveBase +
                           static_cast<uint32_t>(idx);
        int c = 0;
        for (const CharacterPrimitive& p : dig)
            if (p.surfaceGroup == g) ++c;
        return c;
    };
    const char* major[] = {
        "oral.vestibule", "oral.cavity", "palate.hard", "palate.soft",
        "tongue.body", "tongue.root", "gland.parotid.left",
        "gland.submandibular.right", "duct.parotid.left", "pharynx.oropharynx",
        "constrictor.middle", "esophagus.thoracic", "sphincter.upper_esophagus",
        "ge.junction", "stomach.cardia", "stomach.fundus", "stomach.body",
        "stomach.antrum", "stomach.pylorus", "curvature.greater",
        "rugae.gastric", "duodenum.descending", "flexure.duodenojejunal",
        "jejunum.loops", "ileum.loops", "villi.intestinal", "microvilli.intestinal",
        "colon.cecum", "appendix", "colon.ascending", "colon.transverse",
        "colon.descending", "colon.sigmoid", "rectum", "anal.canal",
        "sphincter.anal_external", "haustra.colon", "taenia.coli.anterior",
        "liver.right_lobe", "liver.left_lobe", "liver.caudate_lobe",
        "liver.quadrate_lobe", "lobule.hepatic", "gallbladder.body",
        "duct.hepatic_right", "duct.common_bile", "ampulla.hepatopancreatic",
        "pancreas.head", "pancreas.body", "pancreas.tail",
        "duct.pancreatic_main", "peritoneum.parietal", "omentum.greater",
        "mesentery.proper", "mesocolon.transverse", "epiploic.appendages"};
    bool majorGeom = true;
    for (const char* id : major)
        if (groupCount(id) <= 0) {
            majorGeom = false;
            std::cout << "MISSING digestive geometry group: " << id << "\n";
        }
    check(majorGeom, "every major digestive organ/region/duct/mesentery structure has SDF geometry");

    const auto boundsCenter = [&](AnatomicalLayer l) {
        glm::vec3 mn(1e30f), mx(-1e30f);
        for (const CharacterPrimitive& p : dig)
            if (p.layer == l) {
                const float r = std::max(p.radii.x, std::max(p.radii.y, p.radii.z));
                mn = glm::min(mn, p.center - glm::vec3(r));
                mx = glm::max(mx, p.center + glm::vec3(r));
            }
        return (mn + mx) * 0.5f;
    };
    const glm::vec3 liverC = boundsCenter(AnatomicalLayer::Liver);
    const glm::vec3 stomachC = boundsCenter(AnatomicalLayer::Stomach);
    const glm::vec3 largeC = boundsCenter(AnatomicalLayer::LargeIntestine);
    const auto centerOfGroup = [&](const char* id) {
        const int idx = DigestiveCatalogue::indexOf(structures, id);
        const uint32_t g = CharacterSurfaceGroupId::kDigestiveBase + static_cast<uint32_t>(idx);
        glm::vec3 sum(0.0f); int n = 0;
        for (const CharacterPrimitive& p : dig)
            if (p.surfaceGroup == g) { sum += p.center; ++n; }
        return n > 0 ? sum / static_cast<float>(n) : glm::vec3(0.0f);
    };
    const glm::vec3 rightLobe = centerOfGroup("liver.right_lobe");
    const glm::vec3 leftLobe = centerOfGroup("liver.left_lobe");
    const glm::vec3 asc = centerOfGroup("colon.ascending");
    const glm::vec3 desc = centerOfGroup("colon.descending");
    const glm::vec3 cecum = centerOfGroup("colon.cecum");
    const glm::vec3 appendix = centerOfGroup("appendix");
    const glm::vec3 mouthC = boundsCenter(AnatomicalLayer::OralDigestive);
    bool lrOk = rightLobe.x < leftLobe.x && asc.x < 0.0f && desc.x > 0.0f &&
                cecum.x < 0.0f && appendix.x < 0.0f && stomachC.x > 0.0f &&
                rightLobe.y > asc.y - 0.09f && mouthC.y > 1.50f &&
                stomachC.y > 1.03f && liverC.y > 1.05f &&
                largeC.y > 0.84f && largeC.y < 1.20f;
    check(lrOk, "digestive organs preserve anatomical right/left, superior/inferior and oral/abdominal/pelvic placement");
    bool insideBody = true;
    for (const CharacterPrimitive& p : dig) {
        bool bad = false;
        if (p.region == CharacterRegion::Mouth && (std::abs(p.center.x) > 0.08f ||
            p.center.y < 1.49f || p.center.y > 1.66f || p.center.z < -0.04f ||
            p.center.z > 0.11f)) bad = true;
        if ((p.region == CharacterRegion::Abdomen || p.region == CharacterRegion::Pelvis) &&
            (std::abs(p.center.x) > 0.16f || p.center.y < 0.80f || p.center.y > 1.22f ||
             p.center.z < -0.10f || p.center.z > 0.12f)) bad = true;
        if (bad) {
            insideBody = false;
            std::cout << "OUTSIDE BODY region=" << static_cast<int>(p.region)
                      << " center=(" << p.center.x << "," << p.center.y
                      << "," << p.center.z << ")\n";
        }
    }
    check(insideBody, "oral and abdominal/pelvic digestive geometry stays inside the calibrated body envelope");
    const auto dOf = [&](const char* a, const char* b) {
        return glm::length(centerOfGroup(a) - centerOfGroup(b));
    };
    check(dOf("gallbladder.body", "liver.right_lobe") < 0.09f &&
              dOf("pancreas.head", "duodenum.descending") < 0.05f &&
              dOf("ampulla.hepatopancreatic", "duodenum.descending") < 0.05f &&
              dOf("appendix", "colon.cecum") < 0.05f &&
              dOf("stomach.pylorus", "duodenum.superior") < 0.05f,
          "gallbladder-liver, pancreas/ampulla-duodenum, appendix-caecum and pylorus-duodenum relations are spatially coherent");

    // LOD transitions: mucosal/villous detail drops at coarse LOD.
    CharacterAnatomyProfile low = profile;
    low.digestive.detailLod = 0.25f;
    const auto lowAll = CharacterAnatomyBuilder::buildAll(
        skeleton, low, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    CharacterAnatomyProfile mid = profile;
    mid.digestive.detailLod = 0.5f;
    const auto midAll = CharacterAnatomyBuilder::buildAll(
        skeleton, mid, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const int lowMuc = countLayer(lowAll, AnatomicalLayer::DigestiveMucosa);
    const int midMuc = countLayer(midAll, AnatomicalLayer::DigestiveMucosa);
    const int hiMuc = countLayer(all, AnatomicalLayer::DigestiveMucosa);
    check(lowMuc < midMuc && midMuc < hiMuc && lowMuc > 0,
          "mucosal/villous/internal detail scales monotonically with digestive LOD (" +
              std::to_string(lowMuc) + " < " + std::to_string(midMuc) + " < " +
              std::to_string(hiMuc) + ")");

    // Distension changes gastric geometry deterministically.
    CharacterAnatomyProfile dist = profile;
    dist.digestive.distensionScale = 1.4f;
    const auto distAll = CharacterAnatomyBuilder::buildAll(
        skeleton, dist, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const int hiStomach = countLayer(all, AnatomicalLayer::Stomach);
    const int distStomach = countLayer(distAll, AnatomicalLayer::Stomach);
    glm::vec3 stomR(0.0f), distR(0.0f);
    int nStom = 0, nDist = 0;
    for (const auto& p : all) if (p.layer == AnatomicalLayer::Stomach) { stomR += p.radii; ++nStom; }
    for (const auto& p : distAll) if (p.layer == AnatomicalLayer::Stomach) { distR += p.radii; ++nDist; }
    check(hiStomach == distStomach && nStom > 0 && nDist > 0 &&
              glm::length(distR / static_cast<float>(nDist)) >
                  glm::length(stomR / static_cast<float>(nStom)),
          "gastric distension scales outer stomach primitives deterministically");

    // Deterministic process animation stages: phase changes marker positions,
    // stage toggles remove only their flow markers.
    CharacterAnatomyProfile anim = profile;
    anim.digestive.processAnimationEnabled = true;
    anim.digestive.processPhase = 0.05f;
    anim.digestive.processSpeed = 1.0f;
    const auto a0 = CharacterAnatomyBuilder::buildAll(
        skeleton, anim, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    anim.digestive.processPhase = 0.36f;
    const auto a1 = CharacterAnatomyBuilder::buildAll(
        skeleton, anim, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto flowPos = [&](const std::vector<CharacterPrimitive>& v, const char* id) {
        const int idx = DigestiveCatalogue::indexOf(structures, id);
        const uint32_t g = CharacterSurfaceGroupId::kDigestiveBase + static_cast<uint32_t>(idx);
        for (const auto& p : v)
            if (p.surfaceGroup == g && p.layer == AnatomicalLayer::DigestiveFlow)
                return p.center;
        return glm::vec3(1.0e30f);
    };
    const glm::vec3 es0 = flowPos(a0, "flow.esophageal_bolus");
    const glm::vec3 es1 = flowPos(a1, "flow.esophageal_bolus");
    const glm::vec3 gas0 = flowPos(a0, "flow.gastric_chyme");
    const glm::vec3 gas1 = flowPos(a1, "flow.gastric_chyme");
    check(glm::length(es0 - es1) > 1.0e-4f && glm::length(gas0 - gas1) > 1.0e-4f,
          "deterministic digestive phase changes oesophageal and gastric flow marker positions");
    CharacterAnatomyProfile stage = anim;
    stage.digestive.processPhase = 0.36f;
    stage.digestive.oralStageEnabled = false;
    stage.digestive.esophagealStageEnabled = false;
    stage.digestive.gastricStageEnabled = false;
    stage.digestive.intestinalStageEnabled = false;
    stage.digestive.colonicStageEnabled = false;
    stage.digestive.biliaryStageEnabled = false;
    const auto noStage = CharacterAnatomyBuilder::buildAll(
        skeleton, stage, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    check(countLayer(a1, AnatomicalLayer::DigestiveFlow) >
              countLayer(noStage, AnatomicalLayer::DigestiveFlow) &&
              countLayer(noStage, AnatomicalLayer::DigestiveFlow) == 0,
          "stage enables gate all digestive flow markers; disabled stages emit none");

    // SDF sign, conservative Lipschitz, normals, style parity and packed GPU words.
    CharacterSdfModel model;
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tModel0 = Clock::now();
    model.build(dig, 1.0f);
    const double modelMs = ms(tModel0);
    const auto tPack0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tPack0);
    const auto mask = anatomicalLayerBit(AnatomicalLayer::Liver) |
                      anatomicalLayerBit(AnatomicalLayer::Stomach) |
                      anatomicalLayerBit(AnatomicalLayer::SmallIntestine) |
                      anatomicalLayerBit(AnatomicalLayer::LargeIntestine) |
                      anatomicalLayerBit(AnatomicalLayer::Pancreas) |
                      anatomicalLayerBit(AnatomicalLayer::OralDigestive);
    const float dLiver = model.evaluate({-0.070f, 1.135f, 0.025f}, mask);
    const float dFar = model.evaluate({0.0f, 1.60f, 0.20f}, mask);
    check(model.valid() && dFar > 0.02f && std::isfinite(dLiver),
          "digestive SDF signs are finite inside organs and positive outside the body");
    bool lipschitz = true, parity = true;
    for (size_t i = 0; i < dig.size(); i += 11u) {
        const CharacterPrimitive& p = dig[i];
        const glm::vec3 probe = p.center + glm::vec3(0.0005f, 0.0003f, 0.0f);
        const float f0 = model.evaluate(probe, mask);
        const glm::vec3 dir = glm::normalize(glm::vec3(0.3f, 0.7f, 0.5f));
        const float f1 = model.evaluate(probe + dir * 0.0008f, mask);
        const float f0p = CharacterSdfModel::evaluatePackedWords(
            words, field, probe, mask);
        const float f1p = CharacterSdfModel::evaluatePackedWords(
            words, field, probe + dir * 0.0008f, mask);
        if (!std::isfinite(f0) || !std::isfinite(f1) ||
            std::abs(f1 - f0) > 0.0008f * 1.35f + 4.0e-5f)
            lipschitz = false;
        if (!std::isfinite(f0p) || std::abs(f0 - f0p) > 4.0e-4f ||
            !std::isfinite(f1p) || std::abs(f1 - f1p) > 4.0e-4f)
            parity = false;
    }
    check(lipschitz, "digestive subset SDF is conservative/Lipschitz under finite probes");
    check(parity, "digestive CPU field and packed GPU-word evaluation agree within tolerance");
    glm::vec3 n(0.0f);
    const bool normalOk = model.evaluateNormal({-0.070f, 1.135f, 0.025f}, n, mask) &&
                          finiteVec3(n) && std::abs(glm::length(n) - 1.0f) < 0.05f;
    check(normalOk, "digestive SDF normals are stable finite unit vectors");

    const auto liverPrim = std::find_if(dig.begin(), dig.end(), [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Liver;
    });
    CharacterMaterialStyle liverStyle = CharacterMaterialStyle::Skin;
    AnatomicalLayer liverOutLayer = AnatomicalLayer::Bone;
    uint32_t liverGroup = 0u;
    CharacterMaterialStyle packedStyle = CharacterMaterialStyle::Skin;
    if (liverPrim != dig.end()) {
        model.evaluateWithLayerAndStyle(liverPrim->center,
                                        anatomicalLayerBit(liverPrim->layer),
                                        liverOutLayer, liverStyle, liverGroup);
        CharacterSdfModel::evaluatePackedWords(words, field, liverPrim->center,
                                               anatomicalLayerBit(liverPrim->layer),
                                               &packedStyle);
    }
    check(liverPrim != dig.end() &&
              liverStyle == CharacterMaterialStyle::Liver &&
              packedStyle == CharacterMaterialStyle::Liver,
          "digestive SDF preserves liver material style attribution in CPU and packed GPU words");

    // Repeated deformer update timing and SDF query timing.
    CharacterAnatomyDeformer deformer;
    deformer.configure(skeleton, profile);
    const auto tDef0 = Clock::now();
    for (int i = 0; i < 3; ++i)
        deformer.update(SkeletonPose{}, nullptr, 0.0f, 0.0f, i == 0);
    const double deformerMs = ms(tDef0) / 3.0;
    const auto tQ0 = Clock::now();
    float acc = 0.0f;
    for (int i = 0; i < 256; ++i) {
        const float t = static_cast<float>(i) / 256.0f;
        acc += model.evaluate({-0.07f + 0.01f * t, 1.13f, 0.025f}, mask);
    }
    const double evalUs = ms(tQ0) * 1000.0 / 256.0;
    check(std::isfinite(acc) && evalUs > 0.0, "digestive SDF query timing measured");

    // ── AIB-02 anatomical validation checks ────────────────────────────
    const DigestiveGroupGeometry geom(dig, structures);

    // Diaphragmatic hiatus metadata/geometry must match the thoracic
    // oesophagus layer and visibly intersect the oesophagus crossing.
    const DigestiveStructure* hiatus = findStruct(structures, "hiatus.diaphragmatic");
    check(hiatus && hiatus->region == CharacterRegion::Thorax &&
              hiatus->bone == CharacterBoneId::Chest &&
              hiatus->layer == AnatomicalLayer::PharynxEsophagus,
          "diaphragmatic hiatus metadata places the T10 passage in the thoracic/chest oesophageal system");
    bool hiatusLayerOk = geom.has("hiatus.diaphragmatic");
    bool hiatusGeomMetaOk = hiatusLayerOk;
    if (hiatusLayerOk) {
        for (const CharacterPrimitive& p : geom.prims.at("hiatus.diaphragmatic"))
            if (p.layer != AnatomicalLayer::PharynxEsophagus ||
                p.region != CharacterRegion::Thorax ||
                p.bone != CharacterBoneId::Chest)
                hiatusGeomMetaOk = false;
    }
    check(hiatusGeomMetaOk &&
              std::min(geom.minSolidSdfOfOtherAt("esophagus.thoracic",
                                                 "hiatus.diaphragmatic"),
                       geom.minSolidSdfOfOtherAt("hiatus.diaphragmatic",
                                                 "esophagus.thoracic")) < 0.002f,
          "diaphragmatic hiatus shares the oesophagus layer/region and geometrically intersects the thoracic oesophagus");

    // Oesophageal physiological narrowings must indent the wall without
    // transecting the outer PharynxEsophagus tube.
    {
        auto dgGrp = [&](const char* id) {
            const int idx = DigestiveCatalogue::indexOf(structures, id);
            return idx >= 0 ? CharacterSurfaceGroupId::kDigestiveBase +
                                  static_cast<uint32_t>(idx) : 0u;
        };
        CharacterSdfModel cervModel, thorModel;
        std::vector<CharacterPrimitive> v;
        for (const CharacterPrimitive& p : dig)
            if (p.surfaceGroup == dgGrp("esophagus.cervical") &&
                p.layer == AnatomicalLayer::PharynxEsophagus)
                v.push_back(p);
        cervModel.build(v, 1.0f);
        v.clear();
        for (const CharacterPrimitive& p : dig)
            if (p.surfaceGroup == dgGrp("esophagus.thoracic") &&
                p.layer == AnatomicalLayer::PharynxEsophagus)
                v.push_back(p);
        thorModel.build(v, 1.0f);
        const uint64_t mask = anatomicalLayerBit(AnatomicalLayer::PharynxEsophagus);
        struct NotchCheck { const CharacterSdfModel* model; glm::vec3 axis; glm::vec3 dir; };
        const NotchCheck notches[] = {
            {&cervModel, {0.003f, 1.455f, 0.001f}, {1, 0, 0}},
            {&thorModel, {-0.004f, 1.385f, -0.015f}, {0, 0, 1}},
            {&thorModel, {-0.006f, 1.315f, -0.020f}, {-1, 0, 0}},
            {&thorModel, {-0.004f, 1.245f, -0.015f}, {0, 0, 1}}};
        bool notchOk = true;
        for (const NotchCheck& n : notches) {
            if (!(n.model->evaluate(n.axis, mask) < 0.0f)) notchOk = false;
            if (!(n.model->evaluate(n.axis + n.dir * 0.006f, mask) > 0.0f))
                notchOk = false;
            if (!(n.model->evaluate(n.axis - n.dir * 0.006f, mask) < 0.0f))
                notchOk = false;
        }
        check(notchOk,
              "oesophageal physiological narrowings indent the outer wall as eccentric subtractive notches without transecting the tube");
    }

    // Accessory pancreatic duct must end at the minor duodenal papilla
    // (superior to the ampulla), not at the major ampulla.
    bool accessoryOk = geom.has("duct.pancreatic_accessory");
    glm::vec3 accessoryEnd(0.0f), accessoryStart(0.0f);
    if (accessoryOk) {
        const auto& ap = geom.prims.at("duct.pancreatic_accessory").front();
        accessoryOk = !ap.sweep.empty();
        if (accessoryOk) {
            accessoryStart = ap.center + ap.sweep.front().position;
            accessoryEnd = ap.center + ap.sweep.back().position;
        }
    }
    const glm::vec3 ampulla = geom.center("ampulla.hepatopancreatic");
    check(accessoryOk &&
              std::abs(geom.sdf("duodenum.descending", accessoryEnd)) < 0.012f &&
              geom.sdf("duodenum.descending", accessoryEnd) < 0.0f &&
              accessoryEnd.y > ampulla.y + 0.015f &&
              glm::length(accessoryEnd - ampulla) > 0.015f &&
              geom.sdf("duct.pancreatic_main", accessoryStart) < 0.006f,
          "accessory pancreatic duct connects to the main duct and opens at the minor papilla superior to the ampulla/duodenal descending part");

    // Duodenal C-loop wraps the pancreatic head anatomically.
    const glm::vec3 phead = geom.center("pancreas.head");
    const glm::vec3 dDesc = geom.center("duodenum.descending");
    const glm::vec3 dHoriz = geom.center("duodenum.horizontal");
    const glm::vec3 dAsc = geom.center("duodenum.ascending");
    const glm::vec3 dSup = geom.center("duodenum.superior");
    check(dDesc.x < phead.x - 0.008f && dAsc.x > phead.x + 0.030f &&
              dHoriz.y < phead.y - 0.010f && dSup.y > phead.y + 0.010f,
          "four duodenal parts form a C-loop around the pancreatic head (descending right/lateral, horizontal inferior, ascending left, superior superior)");

    // Colon laterality/flexure heights/overlap with liver, stomach and pancreas.
    const glm::vec3 hepaticF = geom.center("flexure.hepatic");
    const glm::vec3 splenicF = geom.center("flexure.splenic");
    check(hepaticF.x < -0.060f && splenicF.x > 0.090f &&
              splenicF.y > hepaticF.y + 0.010f && splenicF.z < hepaticF.z,
          "hepatic flexure is right-sided/lower/anterior and splenic flexure is left-sided/higher/more posterior");
    float minTransStomach = 1.0e9f, minTransLiver = 1.0e9f, minTransPancreas = 1.0e9f;
    for (const glm::vec3& p : geom.samples("colon.transverse")) {
        minTransStomach = std::min(minTransStomach,
            std::min(geom.solidSdf("stomach.body", p), geom.solidSdf("stomach.fundus", p)));
        minTransLiver = std::min(minTransLiver,
            std::min(geom.solidSdf("liver.left_lobe", p), geom.solidSdf("liver.right_lobe", p)));
        minTransPancreas = std::min(minTransPancreas,
            std::min(geom.solidSdf("pancreas.body", p), geom.solidSdf("pancreas.tail", p)));
    }
    check(minTransStomach > -0.006f && minTransLiver > -0.006f &&
              minTransPancreas > -0.006f,
          "transverse colon does not interpenetrate the stomach, liver or pancreas (min SDFs " +
              std::to_string(minTransStomach) + "/" + std::to_string(minTransLiver) +
              "/" + std::to_string(minTransPancreas) + ")");
    check(geom.solidSdf("liver.right_lobe", hepaticF) > -0.004f &&
              geom.solidSdf("stomach.body", splenicF) > -0.004f &&
              geom.solidSdf("stomach.fundus", splenicF) > -0.004f,
          "hepatic flexure clears the right liver lobe and splenic flexure clears the stomach body/fundus");
    float minMesocolonStomach = 1.0e9f, minMesocolonLiver = 1.0e9f;
    for (const glm::vec3& p : geom.samples("mesocolon.transverse")) {
        minMesocolonStomach = std::min(minMesocolonStomach,
            std::min(geom.solidSdf("stomach.body", p), geom.solidSdf("stomach.fundus", p)));
        minMesocolonLiver = std::min(minMesocolonLiver,
            std::min(geom.solidSdf("liver.left_lobe", p), geom.solidSdf("liver.right_lobe", p)));
    }
    check(minMesocolonStomach > -0.006f && minMesocolonLiver > -0.006f,
          "transverse mesocolon clears the stomach and liver");

    // Consecutive tract and duct geometry must touch (no hidden gaps).
    const std::vector<std::pair<const char*, const char*>> geomLinks = {
        {"oral.vestibule","oral.cavity"},{"oral.cavity","oropharynx.transition"},
        {"oropharynx.transition","pharynx.oropharynx"},
        {"pharynx.oropharynx","pharynx.laryngopharynx"},
        {"pharynx.laryngopharynx","esophagus.cervical"},
        {"esophagus.cervical","esophagus.thoracic"},
        {"esophagus.thoracic","esophagus.abdominal"},
        {"esophagus.abdominal","ge.junction"},{"ge.junction","stomach.cardia"},
        {"stomach.cardia","stomach.fundus"},{"stomach.fundus","stomach.body"},
        {"stomach.body","stomach.antrum"},{"stomach.antrum","stomach.pyloric_canal"},
        {"stomach.pyloric_canal","stomach.pylorus"},
        {"stomach.pylorus","duodenum.superior"},
        {"duodenum.superior","duodenum.descending"},
        {"duodenum.descending","duodenum.horizontal"},
        {"duodenum.horizontal","duodenum.ascending"},
        {"duodenum.ascending","flexure.duodenojejunal"},
        {"flexure.duodenojejunal","jejunum.loops"},
        {"jejunum.loops","ileum.loops"},{"ileum.loops","junction.ileocecal"},
        {"junction.ileocecal","colon.cecum"},{"colon.cecum","colon.ascending"},
        {"colon.ascending","flexure.hepatic"},{"flexure.hepatic","colon.transverse"},
        {"colon.transverse","flexure.splenic"},{"flexure.splenic","colon.descending"},
        {"colon.descending","colon.sigmoid"},{"colon.sigmoid","rectum"},
        {"rectum","anal.canal"},
        {"duct.hepatic_right","duct.common_hepatic"},
        {"duct.hepatic_left","duct.common_hepatic"},
        {"duct.common_hepatic","duct.common_bile"},
        {"duct.cystic","duct.common_bile"},
        {"duct.common_bile","ampulla.hepatopancreatic"},
        {"ampulla.hepatopancreatic","duodenum.descending"},
        {"duct.pancreatic_main","ampulla.hepatopancreatic"},
        {"duct.pancreatic_accessory","duodenum.descending"},
        {"appendix","colon.cecum"},
        {"colon.transverse","mesocolon.transverse"},
        {"colon.sigmoid","mesocolon.sigmoid"},
        {"mesentery.root","mesentery.proper"}};
    bool geomContinuous = true;
    std::string firstGap;
    for (const auto& [a, b] : geomLinks) {
        if (!geom.has(a) || !geom.has(b)) {
            geomContinuous = false;
            if (firstGap.empty()) firstGap = std::string("missing ") + a + "/" + b;
            continue;
        }
        const float ab = geom.minSolidSdfOfOtherAt(b, a);
        const float ba = geom.minSolidSdfOfOtherAt(a, b);
        if (std::min(ab, ba) > 0.0015f) {
            geomContinuous = false;
            if (firstGap.empty())
                firstGap = std::string(a) + "->" + b + " gap=" +
                           std::to_string(std::min(ab, ba));
        }
    }
    check(geomContinuous,
          "consecutive digestive tract/duct structures geometrically touch/overlap (no unintended gaps)" +
              (firstGap.empty() ? std::string() : " [" + firstGap + "]"));

    // Hollow organ lumens are genuine subtractive cavities with intact walls.
    check(geom.sdf("stomach.fundus", {0.072f, 1.155f, 0.020f}) > 0.0f &&
              geom.sdf("stomach.body", {0.053f, 1.112f, 0.028f}) > 0.0f &&
              geom.sdf("stomach.antrum", {0.018f, 1.080f, 0.032f}) > 0.0f &&
              geom.sdf("stomach.fundus", {0.107f, 1.155f, 0.020f}) < 0.0f &&
              geom.sdf("stomach.body", {0.085f, 1.112f, 0.028f}) < 0.0f &&
              geom.sdf("stomach.antrum", {0.041f, 1.080f, 0.032f}) < 0.0f &&
              geom.sdf("oral.cavity", {0.0f, 1.552f, 0.048f}) > 0.0f &&
              geom.sdf("oral.cavity", {0.0f, 1.552f, 0.067f}) < 0.0f &&
              geom.sdf("gallbladder.fundus", {-0.041f, 1.091f, 0.056f}) > 0.0f &&
              geom.sdf("gallbladder.fundus", {-0.029f, 1.091f, 0.056f}) < 0.0f,
          "stomach, oral cavity and gallbladder preserve hollow lumens and closed walls (subtractive cavities)");

    // Mesenteric root/sheet organization: root must contact mesentery proper.
    check(geom.has("mesentery.root") && geom.has("mesentery.proper") &&
              std::min(geom.minSolidSdfOfOtherAt("mesentery.proper",
                                                 "mesentery.root"),
                       geom.minSolidSdfOfOtherAt("mesentery.root",
                                                 "mesentery.proper")) < 0.002f,
          "mesenteric root is geometrically continuous with the mesentery proper fan");

    // Distension keeps curvatures/rugae attached across low/default/high states.
    CharacterAnatomyProfile lowDist = profile;
    lowDist.digestive.distensionScale = 0.5f;
    const auto lowDistAll = CharacterAnatomyBuilder::buildAll(
        skeleton, lowDist, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    CharacterAnatomyProfile highDist = profile;
    highDist.digestive.distensionScale = 1.5f;
    const auto highDistAll = CharacterAnatomyBuilder::buildAll(
        skeleton, highDist, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const DigestiveGroupGeometry lowDistGeom(lowDistAll, structures);
    const DigestiveGroupGeometry highDistGeom(highDistAll, structures);
    bool distOk = true;
    for (const auto* g : {&geom, &lowDistGeom, &highDistGeom}) {
        if (!g->has("curvature.lesser") || !g->has("curvature.greater") ||
            !g->has("rugae.gastric")) {
            distOk = false;
            continue;
        }
        for (const auto& [a, b] : std::vector<std::pair<const char*, const char*>>{
                 {"curvature.lesser", "stomach.cardia"},
                 {"curvature.greater", "stomach.pylorus"},
                 {"curvature.lesser", "stomach.pylorus"}}) {
            if (g->minSolidSdfOfOtherAt(b, a) > 0.008f) distOk = false;
        }
        for (const glm::vec3& p : g->samples("rugae.gastric")) {
            const float d = std::min({g->solidSdf("stomach.body", p),
                                      g->solidSdf("stomach.antrum", p),
                                      g->solidSdf("stomach.fundus", p)});
            if (d > 0.002f) distOk = false;
        }
    }
    check(distOk &&
              std::abs(lowDistGeom.center("curvature.greater").x -
                       highDistGeom.center("curvature.greater").x) > 0.02f,
          "gastric curvatures/rugae remain attached to cardia/pylorus across distension 0.5--1.5 and scale with gastric volume");

    // LOD only changes internal mucosal detail; non-mucosa geometry and repeated
    // deterministic builds are unchanged.
    bool nonMucosaStable = true;
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        const auto l = static_cast<AnatomicalLayer>(i);
        if (l == AnatomicalLayer::DigestiveMucosa) continue;
        int cLow = 0, cMid = 0, cHigh = 0;
        for (const auto& p : lowAll) if (p.layer == l) ++cLow;
        for (const auto& p : midAll) if (p.layer == l) ++cMid;
        for (const auto& p : all) if (p.layer == l) ++cHigh;
        if (cLow != cHigh || cMid != cHigh) nonMucosaStable = false;
    }
    const auto repeatAll = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    bool deterministic = repeatAll.size() == all.size();
    if (deterministic) {
        for (size_t i = 0; i < all.size(); ++i) {
            if (glm::length(repeatAll[i].center - all[i].center) > 1.0e-6f ||
                glm::length(repeatAll[i].radii - all[i].radii) > 1.0e-6f ||
                repeatAll[i].layer != all[i].layer ||
                repeatAll[i].surfaceGroup != all[i].surfaceGroup) {
                deterministic = false;
                break;
            }
        }
    }
    check(nonMucosaStable && deterministic,
          "digestive LOD changes only DigestiveMucosa detail and repeated builds are deterministic");

    // Organ-focused modes must filter shared DigestiveMucosa groups.
    auto dgGroup = [&](const char* id) {
        const int idx = DigestiveCatalogue::indexOf(structures, id);
        return idx >= 0 ? CharacterSurfaceGroupId::kDigestiveBase +
                              static_cast<uint32_t>(idx) : 0u;
    };
    check(characterVisualizationDigestiveMucosaAllowed(
              CharacterVisualizationMode::DigestiveStomach, dgGroup("stomach.cavity")) &&
              !characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestiveStomach, dgGroup("colon.ascending")) &&
              characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestiveBiliary, dgGroup("duct.common_bile")) &&
              !characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestiveBiliary, dgGroup("stomach.cavity")) &&
              characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestivePancreas, dgGroup("duct.pancreatic_main")) &&
              !characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestivePancreas, dgGroup("lobule.hepatic")) &&
              characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestiveLargeIntestine, dgGroup("colon.transverse")) &&
              !characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestiveLargeIntestine, dgGroup("duodenum.descending")) &&
              characterVisualizationDigestiveMucosaAllowed(
                  CharacterVisualizationMode::DigestiveInternalLumens, dgGroup("stomach.cavity")),
          "organ-focused digestive modes show only their own mucosal/internal groups (biliary/pancreas/stomach/colon isolated from unrelated mucosal shells)");

    // Cross-section cutaway region intersects the target organ groups.
    const glm::vec3 cutCenter(-0.010f, 1.075f, 0.070f);
    const glm::vec3 cutRadii(0.088f, 0.078f, 0.050f);
    int cutHits = 0;
    for (const char* id : {"stomach.body", "liver.right_lobe", "pancreas.body",
                           "jejunum.loops", "colon.transverse", "omentum.greater"}) {
        glm::vec3 mn(1.0e9f), mx(-1.0e9f);
        for (const glm::vec3& p : geom.samples(id)) {
            mn = glm::min(mn, p); mx = glm::max(mx, p);
        }
        glm::vec3 q = glm::clamp(cutCenter, mn, mx);
        const glm::vec3 d = (q - cutCenter) / cutRadii;
        if (glm::dot(d, d) <= 1.0f) ++cutHits;
    }
    check(cutHits >= 5,
          "digestive cross-section cutaway ellipsoid intersects stomach, liver, pancreas, small bowel, transverse colon and omentum (" +
              std::to_string(cutHits) + "/6)");

    // Digestive integration preserves cardiopulmonary/musculoskeletal layers.
    check(countLayer(all, AnatomicalLayer::TracheaBronchi) > 0 &&
              countLayer(all, AnatomicalLayer::LungParenchyma) > 0 &&
              countLayer(all, AnatomicalLayer::HeartMyocardium) > 0 &&
              countLayer(all, AnatomicalLayer::Muscle) > 0 &&
              countLayer(all, AnatomicalLayer::SkinEpidermis) > 0 &&
              countLayer(all, AnatomicalLayer::Bone) > 0,
          "full digestive build coexists with cardiopulmonary, muscular, skin and skeletal layers");

    std::cout << "[DigestiveBenchmark] totalPrimitives=" << all.size()
              << " digestivePrimitives=" << dig.size()
              << " oral=" << (counts[static_cast<size_t>(AnatomicalLayer::OralDigestive)] +
                              counts[static_cast<size_t>(AnatomicalLayer::SalivaryGlands)])
              << " upperTract=" << (counts[static_cast<size_t>(AnatomicalLayer::PharynxEsophagus)] +
                                    counts[static_cast<size_t>(AnatomicalLayer::Stomach)])
              << " smallIntestine=" << counts[static_cast<size_t>(AnatomicalLayer::SmallIntestine)]
              << " largeIntestine=" << counts[static_cast<size_t>(AnatomicalLayer::LargeIntestine)]
              << " liverBiliary=" << (counts[static_cast<size_t>(AnatomicalLayer::Liver)] +
                                      counts[static_cast<size_t>(AnatomicalLayer::BiliaryTree)])
              << " pancreas=" << counts[static_cast<size_t>(AnatomicalLayer::Pancreas)]
              << " peritoneum=" << counts[static_cast<size_t>(AnatomicalLayer::PeritoneumMesentery)]
              << " mucosa=" << hiMuc
              << " flow=" << counts[static_cast<size_t>(AnatomicalLayer::DigestiveFlow)]
              << " digWords=" << words.size()
              << " digBytes=" << words.size() * sizeof(glm::vec4)
              << " buildAllAvgMs=" << buildMs
              << " digModelMs=" << modelMs
              << " packMs=" << packMs
              << " deformerUpdateMs=" << deformerMs
              << " sdfQueryUs=" << evalUs << "\n";
}

int main() {
    testCatalogueConnectivityAndSchema();
    testGeometrySpatialAnimationAndPerformance();
    std::cout << "human_digestive_system_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
