// Task 15 CPU contract and benchmark for the complete human digestive system
// and spatial integration with the existing anatomy.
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
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/DigestiveCatalogue.hpp"
#include "src/core/character/DigestiveProfile.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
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
              static_cast<uint32_t>(CharacterVisualizationMode::Count) == 100u &&
              kCharacterMaterialStyleCount == 64u,
          "schema counts: 62 anatomical layers, 100 modes, 64 material styles");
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
    check(modeKeys, "all 100 visualization modes have unique round-tripping keys");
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
