#include "src/geometry/character/CharacterVertebralInspectionFilter.hpp"

#include <unordered_set>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

bool isSpineLigamentId(const std::string& id) {
    return id.find("all_spine") != std::string::npos ||
           id.find("pll_spine") != std::string::npos ||
           id.find("ligamentum_flavum") != std::string::npos ||
           id.find("supraspinous") != std::string::npos ||
           id.find("interspinous") != std::string::npos ||
           id.find("nuchal_ligament") != std::string::npos ||
           id.find("transverse_atlas") != std::string::npos ||
           id.find("apical_dens") != std::string::npos ||
           id.find("tectorial_membrane") != std::string::npos ||
           id.find("alar_ligament") != std::string::npos ||
           id.find("atlanto_occipital") != std::string::npos ||
           id.find("atlantoaxial_ligament") != std::string::npos ||
           id.find("intertransverse") != std::string::npos ||
           id.find("facet_joint_capsule") != std::string::npos ||
           id.find("costovertebral_ligament") != std::string::npos ||
           id.find("costotransverse_ligament") != std::string::npos ||
           id.find("radiate_rib_ligament") != std::string::npos ||
           id.find("sacroiliac") != std::string::npos ||
           id.find("sacrotuberous") != std::string::npos ||
           id.find("sacrospinous") != std::string::npos ||
           id.find("iliolumbar_ligament") != std::string::npos;
}

bool isAxialSpineLigamentId(const std::string& id) {
    // True spinal-column ligaments; costovertebral/costotransverse/radiate rib
    // ligaments and sacroiliac/sacrotuberous/sacrospinous/iliolumbar ligaments
    // are shown with their rib/pelvic context so they never float detached.
    return id.find("costovertebral") == std::string::npos &&
           id.find("costotransverse") == std::string::npos &&
           id.find("radiate_rib") == std::string::npos &&
           id.find("sacroiliac") == std::string::npos &&
           id.find("sacrotuberous") == std::string::npos &&
           id.find("sacrospinous") == std::string::npos &&
           id.find("iliolumbar") == std::string::npos;
}

struct SpineLigamentGroups {
    std::unordered_set<uint32_t> all;
    std::unordered_set<uint32_t> axial;
    std::unordered_set<uint32_t> facetCapsules;
    SpineLigamentGroups() {
        const auto fascia = FasciaCatalogue::createDefaultHuman();
        for (size_t i = 0; i < fascia.size(); ++i) {
            const FasciaDefinition& def = fascia[i];
            if (def.layer != AnatomicalLayer::LigamentCapsule) continue;
            if (!isSpineLigamentId(def.id)) continue;
            const uint32_t group = CharacterSurfaceGroupId::ligament(
                static_cast<uint32_t>(i));
            all.insert(group);
            if (isAxialSpineLigamentId(def.id)) axial.insert(group);
            if (def.id.find("facet_joint_capsule") != std::string::npos)
                facetCapsules.insert(group);
        }
    }
};

const SpineLigamentGroups& spineLigamentGroups() {
    static const SpineLigamentGroups groups;
    return groups;
}

bool isCervicalBone(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return (v >= static_cast<uint32_t>(CharacterBoneId::Cervical1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Cervical3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Cervical4) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Cervical7));
}
bool isThoracicBone(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return (v >= static_cast<uint32_t>(CharacterBoneId::Thoracic1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Thoracic3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Thoracic4) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Thoracic12));
}
bool isLumbarBone(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return (v >= static_cast<uint32_t>(CharacterBoneId::Lumbar1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Lumbar3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Lumbar4) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Lumbar5));
}

}  // namespace

bool characterVertebralPrimitiveAllowed(CharacterVisualizationMode mode,
                                        const CharacterPrimitive& p) {
    if (!characterVisualizationIsVertebralMode(mode)) return true;
    const auto& lig = spineLigamentGroups();
    const bool boneLayer = p.layer == AnatomicalLayer::Bone;
    const bool ligLayer = p.layer == AnatomicalLayer::LigamentCapsule;
    const bool vertebraBone = characterBoneIsVertebra(p.bone);
    const bool spineLig = ligLayer && lig.all.count(p.surfaceGroup) != 0;
    const bool axialLig = ligLayer && lig.axial.count(p.surfaceGroup) != 0;
    const bool facetLig =
        ligLayer && lig.facetCapsules.count(p.surfaceGroup) != 0;
    const bool cartilageDisc =
        boneLayer &&
        (p.style == CharacterMaterialStyle::Cartilage ||
         p.style == CharacterMaterialStyle::NucleusPulposus) &&
        vertebraBone && p.bone != CharacterBoneId::Coccyx;
    switch (mode) {
        case CharacterVisualizationMode::VertebralColumn:
            return boneLayer && vertebraBone;
        case CharacterVisualizationMode::VertebralCervical:
            return boneLayer && isCervicalBone(p.bone);
        case CharacterVisualizationMode::VertebralThoracic:
            return (boneLayer && isThoracicBone(p.bone)) ||
                   (cartilageDisc && p.bone == CharacterBoneId::Cervical7);
        case CharacterVisualizationMode::VertebralLumbar:
            return (boneLayer && isLumbarBone(p.bone)) ||
                   (cartilageDisc && p.bone == CharacterBoneId::Thoracic12);
        case CharacterVisualizationMode::VertebralSacrumCoccyx:
            return (boneLayer && (p.bone == CharacterBoneId::Sacrum ||
                                  p.bone == CharacterBoneId::Coccyx)) ||
                   (cartilageDisc && p.bone == CharacterBoneId::Lumbar5);
        case CharacterVisualizationMode::VertebralDiscs:
            return cartilageDisc;
        case CharacterVisualizationMode::VertebralForamina:
            return boneLayer && vertebraBone;
        case CharacterVisualizationMode::VertebralCanal:
            return boneLayer && vertebraBone;
        case CharacterVisualizationMode::FacetJoints:
            return (boneLayer && vertebraBone &&
                    p.style == CharacterMaterialStyle::Bone) ||
                   facetLig;
        case CharacterVisualizationMode::SpinalLigaments:
            return axialLig;
        case CharacterVisualizationMode::VertebralCrossSection:
            return boneLayer && vertebraBone;
        case CharacterVisualizationMode::VertebralContext:
            return boneLayer || spineLig;
        default:
            return true;
    }
}
