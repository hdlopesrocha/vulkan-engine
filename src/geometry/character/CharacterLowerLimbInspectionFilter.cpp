#include "src/geometry/character/CharacterLowerLimbInspectionFilter.hpp"

#include <string>
#include <unordered_set>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterLowerLimbGeometry.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

bool isLowerRegion(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg:
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot:
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::RightFootToes:
            return true;
        default:
            return false;
    }
}

bool isFootRegion(CharacterRegion region) {
    return region == CharacterRegion::LeftFoot ||
           region == CharacterRegion::RightFoot ||
           region == CharacterRegion::LeftFootToes ||
           region == CharacterRegion::RightFootToes;
}

bool contains(const std::string& value, const char* needle) {
    return value.find(needle) != std::string::npos;
}

struct LowerLimbSurfaceSets {
    std::unordered_set<uint32_t> lowerMuscles;
    std::unordered_set<uint32_t> lowerTendons;
    std::unordered_set<uint32_t> lowerLigaments;
    std::unordered_set<uint32_t> lowerFascia;
    std::unordered_set<uint32_t> footTendons;
    std::unordered_set<uint32_t> footLigaments;
    std::unordered_set<uint32_t> footFascia;
    std::unordered_set<uint32_t> hipLigaments;
    std::unordered_set<uint32_t> kneeLigaments;
    std::unordered_set<uint32_t> ankleLigaments;
    std::unordered_set<uint32_t> footArches;
    std::unordered_set<uint32_t> tendons;
    std::unordered_set<uint32_t> fascia;

    LowerLimbSurfaceSets() {
        const auto muscles = MuscleCatalogue::createDefaultHuman();
        for (size_t i = 0; i < muscles.size(); ++i) {
            if (isLowerRegion(muscles[i].region))
                lowerMuscles.insert(CharacterSurfaceGroupId::muscle(
                    static_cast<uint32_t>(i)));
        }
        const auto tendonList = TendonCatalogue::createDefaultHuman();
        for (size_t i = 0; i < tendonList.size(); ++i) {
            const auto& t = tendonList[i];
            const uint32_t g = CharacterSurfaceGroupId::tendon(
                static_cast<uint32_t>(i));
            tendons.insert(g);
            if (isLowerRegion(t.region)) {
                lowerTendons.insert(g);
                if (isFootRegion(t.region)) footTendons.insert(g);
            }
            if (contains(t.id, "achilles") || contains(t.id, "patellar") ||
                contains(t.id, "quadriceps") ||
                contains(t.id, "hamstring") || contains(t.id, "iliopsoas") ||
                contains(t.id, "tibialis") || contains(t.id, "fibularis") ||
                contains(t.id, "extensor_hallucis") ||
                contains(t.id, "extensor_digitorum") ||
                contains(t.id, "flexor_hallucis") ||
                contains(t.id, "flexor_digitorum") ||
                contains(t.id, "plantar"))
                lowerTendons.insert(g);
        }
        const auto fasciaList = FasciaCatalogue::createDefaultHuman();
        for (size_t i = 0; i < fasciaList.size(); ++i) {
            const auto& f = fasciaList[i];
            const bool ligament = f.layer == AnatomicalLayer::LigamentCapsule;
            const uint32_t g = ligament
                ? CharacterSurfaceGroupId::ligament(static_cast<uint32_t>(i))
                : CharacterSurfaceGroupId::fascia(static_cast<uint32_t>(i));
            if (ligament) tendons.erase(g);
            if (!isLowerRegion(f.region) && !contains(f.id, "hip") &&
                !contains(f.id, "femoral") && !contains(f.id, "ischio") &&
                !contains(f.id, "pubofemoral") &&
                !contains(f.id, "patellar") && !contains(f.id, "cruciate") &&
                !contains(f.id, "collateral") && !contains(f.id, "meniscus") &&
                !contains(f.id, "tibiofibular") &&
                !contains(f.id, "talofibular") &&
                !contains(f.id, "calcaneofibular") &&
                !contains(f.id, "deltoid") && !contains(f.id, "plantar") &&
                !contains(f.id, "talar") && !contains(f.id, "tarsal") &&
                !contains(f.id, "lisfranc") && !contains(f.id, "metatarsal") &&
                !contains(f.id, "ankle") && !contains(f.id, "achilles") &&
                !contains(f.id, "retinaculum_leg") &&
                !contains(f.id, "extensor_retinaculum") &&
                !contains(f.id, "flexor_retinaculum_foot"))
                continue;
            if (isLowerRegion(f.region) || contains(f.id, "plantar") ||
                contains(f.id, "achilles") || contains(f.id, "patellar") ||
                contains(f.id, "meniscus") || contains(f.id, "cruciate") ||
                contains(f.id, "talofibular") ||
                contains(f.id, "calcaneofibular") ||
                contains(f.id, "tibiofibular") ||
                contains(f.id, "iliofemoral") ||
                contains(f.id, "pubofemoral") ||
                contains(f.id, "ischiofemoral") ||
                contains(f.id, "ligamentum_teres") ||
                contains(f.id, "acetabular")) {
                if (ligament) {
                    lowerLigaments.insert(g);
                    if (isFootRegion(f.region) || contains(f.id, "plantar") ||
                        contains(f.id, "talar") || contains(f.id, "tarsal") ||
                        contains(f.id, "deltoid") ||
                        contains(f.id, "tibiofibular") ||
                        contains(f.id, "lisfranc"))
                        footLigaments.insert(g);
                    if (contains(f.id, "iliofemoral") ||
                        contains(f.id, "pubofemoral") ||
                        contains(f.id, "ischiofemoral") ||
                        contains(f.id, "ligamentum_teres") ||
                        contains(f.id, "acetabular"))
                        hipLigaments.insert(g);
                    if (contains(f.id, "patellar") ||
                        contains(f.id, "cruciate") ||
                        contains(f.id, "collateral") ||
                        contains(f.id, "meniscus") ||
                        contains(f.id, "popliteal"))
                        kneeLigaments.insert(g);
                    if (contains(f.id, "deltoid") ||
                        contains(f.id, "tibiofibular") ||
                        contains(f.id, "talofibular") ||
                        contains(f.id, "calcaneofibular") ||
                        contains(f.id, "tibiofibular") ||
                        contains(f.id, "spring") ||
                        contains(f.id, "plantar_ligament") ||
                        contains(f.id, "talocalcaneal") ||
                        contains(f.id, "talar") ||
                        contains(f.id, "ankle"))
                        ankleLigaments.insert(g);
                    if (contains(f.id, "plantar") || contains(f.id, "spring") ||
                        contains(f.id, "talar") || contains(f.id, "tarsal") ||
                        contains(f.id, "lisfranc") ||
                        contains(f.id, "metatarsal"))
                        footArches.insert(g);
                } else {
                    lowerFascia.insert(g);
                    if (isFootRegion(f.region) || contains(f.id, "plantar") ||
                        contains(f.id, "achilles") ||
                        contains(f.id, "foot"))
                        footFascia.insert(g);
                }
            }
        }
    }
};

const LowerLimbSurfaceSets& lowerSets() {
    static const LowerLimbSurfaceSets sets;
    return sets;
}

}  // namespace

bool characterLowerLimbPrimitiveAllowed(CharacterVisualizationMode mode,
                                        const CharacterPrimitive& p) {
    if (!characterVisualizationIsLowerLimbMode(mode)) return true;
    const auto& sets = lowerSets();
    const bool boneLayer = p.layer == AnatomicalLayer::Bone;
    const bool boneStyle = boneLayer &&
        p.style == CharacterMaterialStyle::Bone;
    const bool cartilage = boneLayer &&
        p.style == CharacterMaterialStyle::Cartilage;
    const bool tendon = p.layer == AnatomicalLayer::Tendon;
    const bool ligament = p.layer == AnatomicalLayer::LigamentCapsule;
    const bool fascia = p.layer == AnatomicalLayer::FasciaDeep ||
                        p.layer == AnatomicalLayer::FasciaSuperficial;
    const bool muscle = p.layer == AnatomicalLayer::Muscle;
    const bool lowerBone = boneLayer &&
        characterBoneIsLowerLimbBone(p.bone);
    const int side = characterLowerLimbBoneSide(p.bone);
    const bool femur = CharacterLowerLimbGeometry::isFemurPrimitive(p);
    const bool patella = CharacterLowerLimbGeometry::isPatellaPrimitive(p);
    const bool tibia = CharacterLowerLimbGeometry::isTibiaPrimitive(p);
    const bool fibula = CharacterLowerLimbGeometry::isFibulaPrimitive(p);
    const bool tarsal = CharacterLowerLimbGeometry::isTarsalPrimitive(p);
    const bool metatarsal = CharacterLowerLimbGeometry::isMetatarsalPrimitive(p);
    const bool phalanx = CharacterLowerLimbGeometry::isFootPhalanxPrimitive(p);
    const bool footBone = tarsal || metatarsal || phalanx;
    const bool isTendon = tendon && sets.lowerTendons.count(p.surfaceGroup);
    const bool isFootTendon = tendon && sets.footTendons.count(p.surfaceGroup);
    const bool isLigament = ligament && sets.lowerLigaments.count(p.surfaceGroup);
    const bool isFascia = fascia && sets.lowerFascia.count(p.surfaceGroup);
    const bool isFootLigament = ligament &&
        sets.footLigaments.count(p.surfaceGroup);
    const bool isFootFascia = fascia && sets.footFascia.count(p.surfaceGroup);
    const bool isMuscle = muscle && sets.lowerMuscles.count(p.surfaceGroup);
    const bool hipLigament = ligament &&
        sets.hipLigaments.count(p.surfaceGroup);
    const bool kneeLigament = ligament &&
        sets.kneeLigaments.count(p.surfaceGroup);
    const bool ankleLigament = ligament &&
        sets.ankleLigaments.count(p.surfaceGroup);
    const bool arch = sets.footArches.count(p.surfaceGroup) != 0;
    const auto part = static_cast<LowerLimbPart>(p.surfaceSubId);
    const bool hipPart = CharacterLowerLimbGeometry::isHipJointPart(p);
    const bool kneePart = CharacterLowerLimbGeometry::isKneeJointPart(p);
    const bool anklePart = CharacterLowerLimbGeometry::isAnkleJointPart(p);
    const bool footJoint = CharacterLowerLimbGeometry::isFootJointSoftTissuePart(p);
    const bool kneeBone = patella || kneePart ||
        (femur && (part == LowerLimbPart::FemurMedialCondyle ||
                   part == LowerLimbPart::FemurLateralCondyle ||
                   part == LowerLimbPart::FemurEpicondyle ||
                   part == LowerLimbPart::FemurPatellarSurface ||
                   part == LowerLimbPart::FemurIntercondylarFossa)) ||
        (tibia && (part == LowerLimbPart::TibiaCondyle ||
                   part == LowerLimbPart::TibiaPlateau ||
                   part == LowerLimbPart::TibiaEminence));
    switch (mode) {
        case CharacterVisualizationMode::LowerLimbsComplete:
            return lowerBone;
        case CharacterVisualizationMode::LowerLimbLeft:
            return lowerBone && side > 0;
        case CharacterVisualizationMode::LowerLimbRight:
            return lowerBone && side < 0;
        case CharacterVisualizationMode::Femora:
            return femur;
        case CharacterVisualizationMode::PatellaeKnees:
            return kneeBone || kneeLigament;
        case CharacterVisualizationMode::TibiaeFibulae:
            return tibia || fibula;
        case CharacterVisualizationMode::AnkleJoints:
            return anklePart || ankleLigament ||
                   (tarsal && p.bone == (side > 0
                        ? CharacterBoneId::LeftTalus
                        : CharacterBoneId::RightTalus));
        case CharacterVisualizationMode::TarsalBones:
            return tarsal || (cartilage && footJoint);
        case CharacterVisualizationMode::Metatarsals:
            return metatarsal || (boneLayer && footJoint &&
                p.bone != CharacterBoneId::Root &&
                characterBoneIsMetatarsal(p.bone));
        case CharacterVisualizationMode::PhalangesToes:
            return phalanx || (footJoint && boneLayer);
        case CharacterVisualizationMode::HipJoints:
            return hipPart ||
                   (boneLayer && characterBoneIsPelvicGirdleBone(p.bone)) ||
                   (femur && (part == LowerLimbPart::FemurHead ||
                              part == LowerLimbPart::FemurFovea ||
                              part == LowerLimbPart::FemurNeck ||
                              part == LowerLimbPart::FemurGreaterTrochanter ||
                              part == LowerLimbPart::FemurLesserTrochanter)) ||
                   hipLigament;
        case CharacterVisualizationMode::KneeJoints:
            return kneeBone || kneeLigament;
        case CharacterVisualizationMode::AnkleArticulation:
            return anklePart || ankleLigament || tarsal;
        case CharacterVisualizationMode::FootArches:
            return footBone || isFootFascia || isFootLigament || arch;
        case CharacterVisualizationMode::FootPlantar:
            return footBone || isFootTendon || isFootFascia || isFootLigament;
        case CharacterVisualizationMode::FootDorsal:
            return footBone || isFootTendon || isFootLigament || isFootFascia;
        case CharacterVisualizationMode::LowerLimbLigamentsFascia:
            return isLigament || isFascia;
        case CharacterVisualizationMode::LowerLimbMuscleAttachments:
            return lowerBone || isMuscle || isTendon;
        case CharacterVisualizationMode::LowerLimbTendons:
            return isTendon || isLigament || isFascia;
        case CharacterVisualizationMode::LowerLimbLodComparison:
            return lowerBone;
        case CharacterVisualizationMode::LowerLimbCrossSection:
            return lowerBone;
        default:
            return true;
    }
    (void)boneStyle;
}
