#include "src/geometry/character/CharacterPelvicInspectionFilter.hpp"

#include <string>
#include <unordered_set>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterPelvicGirdleGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

bool isSacroiliacLigamentId(const std::string& id) {
    return id.find("sacroiliac_anterior_ligament") != std::string::npos ||
           id.find("sacroiliac_posterior_ligament") != std::string::npos ||
           id.find("sacroiliac_interosseous_ligament") != std::string::npos;
}

bool isPubicLigamentId(const std::string& id) {
    return id.find("superior_pubic_ligament") != std::string::npos ||
           id.find("arcuate_pubic_ligament") != std::string::npos;
}

bool isPelvicLigamentId(const std::string& id) {
    return isSacroiliacLigamentId(id) || isPubicLigamentId(id) ||
           id.find("sacrotuberous_ligament") != std::string::npos ||
           id.find("sacrospinous_ligament") != std::string::npos ||
           id.find("iliolumbar_ligament") != std::string::npos ||
           id.find("inguinal_ligament") != std::string::npos ||
           id.find("iliofemoral_ligament") != std::string::npos ||
           id.find("pubofemoral_ligament") != std::string::npos ||
           id.find("ischiofemoral_ligament") != std::string::npos ||
           id.find("ligamentum_teres_femur") != std::string::npos ||
           id.find("transverse_acetabular_ligament") != std::string::npos;
}

struct PelvicSurfaceSets {
    std::unordered_set<uint32_t> allLigaments;
    std::unordered_set<uint32_t> sacroiliacLigaments;
    std::unordered_set<uint32_t> pubicLigaments;
    std::unordered_set<uint32_t> pelvicFloorMuscles;
    PelvicSurfaceSets() {
        const auto fascia = FasciaCatalogue::createDefaultHuman();
        for (size_t i = 0; i < fascia.size(); ++i) {
            if (fascia[i].layer != AnatomicalLayer::LigamentCapsule) continue;
            if (!isPelvicLigamentId(fascia[i].id)) continue;
            const uint32_t group = CharacterSurfaceGroupId::ligament(
                static_cast<uint32_t>(i));
            allLigaments.insert(group);
            if (isSacroiliacLigamentId(fascia[i].id))
                sacroiliacLigaments.insert(group);
            if (isPubicLigamentId(fascia[i].id))
                pubicLigaments.insert(group);
        }
        const auto muscles = MuscleCatalogue::createDefaultHuman();
        for (size_t i = 0; i < muscles.size(); ++i) {
            const std::string& id = muscles[i].id;
            const bool floor =
                id.find("muscle.puborectalis.") != std::string::npos ||
                id.find("muscle.pubococcygeus.") != std::string::npos ||
                id.find("muscle.iliococcygeus.") != std::string::npos ||
                id.find("muscle.coccygeus.") != std::string::npos ||
                id.find("muscle.obturator_internus.") != std::string::npos ||
                id.find("muscle.piriformis.") != std::string::npos;
            if (floor)
                pelvicFloorMuscles.insert(
                    CharacterSurfaceGroupId::muscle(static_cast<uint32_t>(i)));
        }
    }
};

const PelvicSurfaceSets& pelvicSurfaceSets() {
    static const PelvicSurfaceSets sets;
    return sets;
}


}  // namespace

bool characterPelvicPrimitiveAllowed(CharacterVisualizationMode mode,
                                     const CharacterPrimitive& primitive) {
    if (!characterVisualizationIsPelvicMode(mode)) return true;
    const auto& sets = pelvicSurfaceSets();
    const bool boneLayer = primitive.layer == AnatomicalLayer::Bone;
    const bool ligLayer = primitive.layer == AnatomicalLayer::LigamentCapsule;
    const bool muscleLayer = primitive.layer == AnatomicalLayer::Muscle;
    const CharacterBoneId bone = primitive.bone;
    const bool pelvicBone = characterBoneIsPelvicGirdleBone(bone);
    const bool hipBone = characterBoneIsHipBone(bone);
    const int hipSide = characterHipBoneSide(bone);
    const bool pelvicLig =
        ligLayer && sets.allLigaments.count(primitive.surfaceGroup) != 0;
    const bool siLig =
        ligLayer && sets.sacroiliacLigaments.count(primitive.surfaceGroup) != 0;
    const bool pubicLig =
        ligLayer && sets.pubicLigaments.count(primitive.surfaceGroup) != 0;
    const bool floorMuscle =
        muscleLayer &&
        sets.pelvicFloorMuscles.count(primitive.surfaceGroup) != 0;
    switch (mode) {
        case CharacterVisualizationMode::PelvicGirdle:
        case CharacterVisualizationMode::PelvicInlet:
        case CharacterVisualizationMode::PelvicOutlet:
        case CharacterVisualizationMode::PelvicCrossSection:
            return boneLayer &&
                   (pelvicBone || bone == CharacterBoneId::Sacrum ||
                    bone == CharacterBoneId::Coccyx);
        case CharacterVisualizationMode::PelvicLeftHipBone:
            return boneLayer && hipSide > 0;
        case CharacterVisualizationMode::PelvicRightHipBone:
            return boneLayer && hipSide < 0;
        case CharacterVisualizationMode::PelvicIlium:
            return boneLayer && characterBoneIsIlium(bone);
        case CharacterVisualizationMode::PelvicIschium:
            return boneLayer && characterBoneIsIschium(bone);
        case CharacterVisualizationMode::PelvicPubis:
            return boneLayer && characterBoneIsPubis(bone);
        case CharacterVisualizationMode::PelvicAcetabula:
            return boneLayer && hipBone &&
                   CharacterPelvicGirdleGeometry::isAcetabularPart(primitive);
        case CharacterVisualizationMode::PelvicObturatorForamina:
            return boneLayer &&
                   (characterBoneIsIschium(bone) ||
                    characterBoneIsPubis(bone));
        case CharacterVisualizationMode::SacroiliacJoints:
            return (boneLayer &&
                    (characterBoneIsIlium(bone) ||
                     bone == CharacterBoneId::Sacrum ||
                     bone == CharacterBoneId::Coccyx)) ||
                   siLig;
        case CharacterVisualizationMode::PubicSymphysis:
            return (boneLayer &&
                    (characterBoneIsPubis(bone) ||
                     bone == CharacterBoneId::Pelvis)) ||
                   pubicLig;
        case CharacterVisualizationMode::PelvicLigaments:
            return pelvicLig;
        case CharacterVisualizationMode::PelvicFloor:
            return floorMuscle ||
                   (boneLayer &&
                    (pelvicBone || bone == CharacterBoneId::Sacrum ||
                     bone == CharacterBoneId::Coccyx));
        default:
            return true;
    }
}
