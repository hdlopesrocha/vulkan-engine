#include "src/geometry/character/CharacterThoracicInspectionFilter.hpp"

#include <string>
#include <unordered_set>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

bool isThoracicLigamentId(const std::string& id) {
    return id.find("costovertebral_ligament") != std::string::npos ||
           id.find("radiate_rib_ligament") != std::string::npos ||
           id.find("intra_articular_rib_head_ligament") != std::string::npos ||
           id.find("costotransverse_ligament") != std::string::npos ||
           id.find("lateral_costotransverse_ligament") != std::string::npos ||
           id.find("superior_costotransverse_ligament") != std::string::npos ||
           id.find("first_sternocostal_joint") != std::string::npos ||
           id.find("sternocostal_radiate_ligament") != std::string::npos ||
           id.find("interchondral_ligament") != std::string::npos ||
           id.find("costoxiphoid_ligament") != std::string::npos ||
           id.find("manubriosternal_ligament") != std::string::npos ||
           id.find("xiphisternal_ligament") != std::string::npos;
}

struct ThoracicLigamentGroups {
    std::unordered_set<uint32_t> all;
    ThoracicLigamentGroups() {
        const auto fascia = FasciaCatalogue::createDefaultHuman();
        for (size_t i = 0; i < fascia.size(); ++i) {
            if (fascia[i].layer != AnatomicalLayer::LigamentCapsule) continue;
            if (!isThoracicLigamentId(fascia[i].id)) continue;
            all.insert(CharacterSurfaceGroupId::ligament(
                static_cast<uint32_t>(i)));
        }
    }
};

const ThoracicLigamentGroups& thoracicLigamentGroups() {
    static const ThoracicLigamentGroups groups;
    return groups;
}

bool isCardiopulmonaryContextLayer(AnatomicalLayer layer) {
    switch (layer) {
        case AnatomicalLayer::TracheaBronchi:
        case AnatomicalLayer::LungParenchyma:
        case AnatomicalLayer::Pleura:
        case AnatomicalLayer::HeartMyocardium:
        case AnatomicalLayer::HeartEpicardium:
        case AnatomicalLayer::Pericardium:
            return true;
        default:
            return false;
    }
}

bool isThoracicAxialContextBone(CharacterBoneId bone) {
    return characterBoneIsThoracicCageBone(bone) ||
           characterBoneIsThoracicVertebra(bone) ||
           bone == CharacterBoneId::Chest ||
           bone == CharacterBoneId::LeftClavicle ||
           bone == CharacterBoneId::RightClavicle ||
           bone == CharacterBoneId::LeftScapula ||
           bone == CharacterBoneId::RightScapula;
}

}  // namespace

bool characterThoracicPrimitiveAllowed(CharacterVisualizationMode mode,
                                       const CharacterPrimitive& p) {
    if (!characterVisualizationIsThoracicMode(mode)) return true;
    const bool boneLayer = p.layer == AnatomicalLayer::Bone;
    const bool ligLayer = p.layer == AnatomicalLayer::LigamentCapsule;
    const bool cageBone = characterBoneIsThoracicCageBone(p.bone);
    const bool ribBone = characterBoneIsRib(p.bone);
    const bool thoracicLig =
        ligLayer && thoracicLigamentGroups().all.count(p.surfaceGroup) != 0;
    switch (mode) {
        case CharacterVisualizationMode::ThoracicCage:
        case CharacterVisualizationMode::ThoracicCrossSection:
            return boneLayer && cageBone;
        case CharacterVisualizationMode::ThoracicRibs:
            return boneLayer && ribBone &&
                   p.style == CharacterMaterialStyle::Bone;
        case CharacterVisualizationMode::ThoracicTrueRibs:
            return boneLayer && characterBoneIsTrueRib(p.bone) &&
                   p.style == CharacterMaterialStyle::Bone;
        case CharacterVisualizationMode::ThoracicFalseRibs:
            return boneLayer && characterBoneIsFalseRib(p.bone) &&
                   p.style == CharacterMaterialStyle::Bone;
        case CharacterVisualizationMode::ThoracicFloatingRibs:
            return boneLayer && characterBoneIsFloatingRib(p.bone) &&
                   p.style == CharacterMaterialStyle::Bone;
        case CharacterVisualizationMode::CostalCartilages:
            return boneLayer && ribBone &&
                   p.style == CharacterMaterialStyle::Cartilage;
        case CharacterVisualizationMode::Sternum:
            return boneLayer && p.bone == CharacterBoneId::Sternum;
        case CharacterVisualizationMode::ThoracicArticulations:
            return (boneLayer &&
                    (cageBone || characterBoneIsThoracicVertebra(p.bone))) ||
                   thoracicLig;
        case CharacterVisualizationMode::ThoracicLigaments:
            return thoracicLig;
        case CharacterVisualizationMode::ThoracicContext:
            if (boneLayer) return isThoracicAxialContextBone(p.bone);
            if (ligLayer) return thoracicLig ||
                                 p.bone == CharacterBoneId::Spine ||
                                 characterBoneIsVertebra(p.bone) ||
                                 characterBoneIsThoracicCageBone(p.bone);
            return isCardiopulmonaryContextLayer(p.layer);
        default:
            return true;
    }
}
