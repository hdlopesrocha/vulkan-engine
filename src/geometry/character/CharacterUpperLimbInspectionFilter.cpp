#include "src/geometry/character/CharacterUpperLimbInspectionFilter.hpp"

#include <string>
#include <unordered_set>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterUpperLimbGeometry.hpp"

namespace {

bool isUpperLimbRegion(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand:
        case CharacterRegion::LeftThumb:
        case CharacterRegion::RightThumb:
        case CharacterRegion::LeftIndexFinger:
        case CharacterRegion::RightIndexFinger:
        case CharacterRegion::LeftMiddleFinger:
        case CharacterRegion::RightMiddleFinger:
        case CharacterRegion::LeftRingFinger:
        case CharacterRegion::RightRingFinger:
        case CharacterRegion::LeftLittleFinger:
        case CharacterRegion::RightLittleFinger:
            return true;
        default:
            return false;
    }
}

bool contains(const std::string& value, const char* needle) {
    return value.find(needle) != std::string::npos;
}

struct UpperLimbSurfaceSets {
    std::unordered_set<uint32_t> flexorMuscles;
    std::unordered_set<uint32_t> extensorMuscles;
    std::unordered_set<uint32_t> intrinsicMuscles;
    std::unordered_set<uint32_t> upperTendons;
    std::unordered_set<uint32_t> carpalTunnelTendons;
    std::unordered_set<uint32_t> flexorTendons;
    std::unordered_set<uint32_t> extensorTendons;
    std::unordered_set<uint32_t> upperLigaments;
    std::unordered_set<uint32_t> elbowLigaments;
    std::unordered_set<uint32_t> wristLigaments;
    std::unordered_set<uint32_t> radioulnarLigaments;
    std::unordered_set<uint32_t> retinaculaFascia;
    std::unordered_set<uint32_t> carpalTunnelFascia;

    UpperLimbSurfaceSets() {
        const auto muscles = MuscleCatalogue::createDefaultHuman();
        for (size_t i = 0; i < muscles.size(); ++i) {
            const auto& m = muscles[i];
            const uint32_t group = CharacterSurfaceGroupId::muscle(
                static_cast<uint32_t>(i));
            using C = MuscleCompartment;
            if (m.compartment == C::AnteriorArm ||
                m.compartment == C::AnteriorForearmSuperficial ||
                m.compartment == C::AnteriorForearmDeep)
                flexorMuscles.insert(group);
            if (m.compartment == C::PosteriorArm ||
                m.compartment == C::LateralForearm ||
                m.compartment == C::PosteriorForearmSuperficial ||
                m.compartment == C::PosteriorForearmDeep)
                extensorMuscles.insert(group);
            if (m.compartment == C::Thenar ||
                m.compartment == C::Hypothenar ||
                m.compartment == C::IntrinsicHand)
                intrinsicMuscles.insert(group);
        }
        const auto tendons = TendonCatalogue::createDefaultHuman();
        for (size_t i = 0; i < tendons.size(); ++i) {
            const auto& t = tendons[i];
            if (!isUpperLimbRegion(t.region)) continue;
            const uint32_t group = CharacterSurfaceGroupId::tendon(
                static_cast<uint32_t>(i));
            upperTendons.insert(group);
            const bool flexor = contains(t.id, "flexor") ||
                                contains(t.id, "palmaris") ||
                                contains(t.id, "wrist_flexor");
            const bool extensor = contains(t.id, "extensor") ||
                                  contains(t.id, "abductor_pollicis") ||
                                  contains(t.id, "wrist_extensor");
            if (flexor) flexorTendons.insert(group);
            if (extensor) extensorTendons.insert(group);
            if (contains(t.id, "finger_flexor") ||
                contains(t.id, "flexor_digitorum_superficialis") ||
                contains(t.id, "flexor_digitorum_profundus") ||
                contains(t.id, "flexor_pollicis_longus") ||
                contains(t.id, "flexor_carpi_radialis") ||
                contains(t.id, "wrist_flexor_bundle") ||
                contains(t.id, "palmaris_longus"))
                carpalTunnelTendons.insert(group);
        }
        const auto fascia = FasciaCatalogue::createDefaultHuman();
        for (size_t i = 0; i < fascia.size(); ++i) {
            const auto& d = fascia[i];
            if (!isUpperLimbRegion(d.region)) continue;
            const uint32_t group = d.layer == AnatomicalLayer::LigamentCapsule
                ? CharacterSurfaceGroupId::ligament(static_cast<uint32_t>(i))
                : CharacterSurfaceGroupId::fascia(static_cast<uint32_t>(i));
            if (d.layer == AnatomicalLayer::LigamentCapsule) {
                upperLigaments.insert(group);
                if (contains(d.id, "elbow_capsule") ||
                    contains(d.id, "ulnar_collateral") ||
                    contains(d.id, "radial_collateral_ligament") ||
                    contains(d.id, "annular_radius"))
                    elbowLigaments.insert(group);
                if (contains(d.id, "wrist_capsule") ||
                    contains(d.id, "radiocarpal") ||
                    contains(d.id, "intercarpal") ||
                    contains(d.id, "collateral_wrist") ||
                    contains(d.id, "scapholunate") ||
                    contains(d.id, "lunotriquetral") ||
                    contains(d.id, "tfcc"))
                    wristLigaments.insert(group);
                if (contains(d.id, "annular_radius") ||
                    contains(d.id, "quadrate_ligament") ||
                    contains(d.id, "interosseous_membrane_forearm") ||
                    contains(d.id, "tfcc"))
                    radioulnarLigaments.insert(group);
            }
            if (contains(d.id, "retinaculum") ||
                contains(d.id, "palmar_aponeurosis") ||
                contains(d.id, "tendon_sheath_carpal") ||
                contains(d.id, "dorsal_hand_fascia") ||
                contains(d.id, "superficial_fascia_hand"))
                retinaculaFascia.insert(group);
            if (contains(d.id, "flexor_retinaculum") ||
                contains(d.id, "tendon_sheath_carpal") ||
                contains(d.id, "intercarpal_palmar"))
                carpalTunnelFascia.insert(group);
        }
    }
};

const UpperLimbSurfaceSets& upperLimbSets() {
    static const UpperLimbSurfaceSets sets;
    return sets;
}

}  // namespace

bool characterUpperLimbPrimitiveAllowed(CharacterVisualizationMode mode,
                                        const CharacterPrimitive& primitive) {
    if (!characterVisualizationIsUpperLimbMode(mode)) return true;
    const auto& sets = upperLimbSets();
    const bool boneLayer = primitive.layer == AnatomicalLayer::Bone;
    const bool boneOnly = boneLayer &&
        primitive.style == CharacterMaterialStyle::Bone;
    const bool tendonLayer = primitive.layer == AnatomicalLayer::Tendon;
    const bool ligamentLayer = primitive.layer == AnatomicalLayer::LigamentCapsule;
    const bool fasciaLayer =
        primitive.layer == AnatomicalLayer::FasciaDeep ||
        primitive.layer == AnatomicalLayer::FasciaSuperficial;
    const bool muscleLayer = primitive.layer == AnatomicalLayer::Muscle;
    const bool upperBone = boneLayer &&
        characterBoneIsUpperLimbBone(primitive.bone);
    const int side = characterUpperLimbBoneSide(primitive.bone);
    const bool humerus = CharacterUpperLimbGeometry::isHumerusPrimitive(primitive);
    const bool radius = primitive.bone == CharacterBoneId::LeftRadius ||
                        primitive.bone == CharacterBoneId::RightRadius;
    const bool ulna = primitive.bone == CharacterBoneId::LeftUlna ||
                      primitive.bone == CharacterBoneId::RightUlna;
    const bool radiusOrUlna = radius || ulna;
    const bool carpal = CharacterUpperLimbGeometry::isCarpalPrimitive(primitive);
    const bool metacarpal =
        CharacterUpperLimbGeometry::isMetacarpalPrimitive(primitive);
    const bool phalanx = CharacterUpperLimbGeometry::isPhalanxPrimitive(primitive);
    const bool thumb = CharacterUpperLimbGeometry::isThumbPrimitive(primitive);
    const bool handBone = carpal || metacarpal || phalanx;
    const bool elbowPart =
        characterUpperLimbBoneSide(primitive.bone) != 0 &&
        CharacterUpperLimbGeometry::isElbowJointPart(primitive);
    const bool wristPart =
        characterUpperLimbBoneSide(primitive.bone) != 0 &&
        CharacterUpperLimbGeometry::isWristJointPart(primitive);
    const bool handSoft = boneLayer &&
        CharacterUpperLimbGeometry::isHandJointSoftTissuePart(primitive);
    const bool isTendon = tendonLayer &&
        sets.upperTendons.count(primitive.surfaceGroup) != 0;
    const bool isLigament = ligamentLayer &&
        sets.upperLigaments.count(primitive.surfaceGroup) != 0;
    const bool isFasciaGroup = (ligamentLayer || fasciaLayer) &&
        (sets.retinaculaFascia.count(primitive.surfaceGroup) != 0);
    const bool isFlexorMuscle = muscleLayer &&
        sets.flexorMuscles.count(primitive.surfaceGroup) != 0;
    const bool isExtensorMuscle = muscleLayer &&
        sets.extensorMuscles.count(primitive.surfaceGroup) != 0;
    const bool isIntrinsicMuscle = muscleLayer &&
        sets.intrinsicMuscles.count(primitive.surfaceGroup) != 0;
    const bool isFlexorTendon = tendonLayer &&
        sets.flexorTendons.count(primitive.surfaceGroup) != 0;
    const bool isExtensorTendon = tendonLayer &&
        sets.extensorTendons.count(primitive.surfaceGroup) != 0;
    const bool isCarpalTunnelTendon = tendonLayer &&
        sets.carpalTunnelTendons.count(primitive.surfaceGroup) != 0;
    const bool isCarpalTunnelFascia = (ligamentLayer || fasciaLayer) &&
        sets.carpalTunnelFascia.count(primitive.surfaceGroup) != 0;
    const bool isElbowLigament = ligamentLayer &&
        sets.elbowLigaments.count(primitive.surfaceGroup) != 0;
    const bool isWristLigament = ligamentLayer &&
        sets.wristLigaments.count(primitive.surfaceGroup) != 0;
    const bool isRadioulnarLigament = ligamentLayer &&
        sets.radioulnarLigaments.count(primitive.surfaceGroup) != 0;

    switch (mode) {
        case CharacterVisualizationMode::UpperLimbsComplete:
            return upperBone;
        case CharacterVisualizationMode::UpperLimbLeft:
            return upperBone && side > 0;
        case CharacterVisualizationMode::UpperLimbRight:
            return upperBone && side < 0;
        case CharacterVisualizationMode::Humeri:
            return humerus;
        case CharacterVisualizationMode::RadiusUlna:
            return radiusOrUlna;
        case CharacterVisualizationMode::ElbowJoints:
            return (boneLayer && (humerus || radiusOrUlna)) ||
                   (boneLayer && elbowPart) || isElbowLigament;
        case CharacterVisualizationMode::RadioulnarJoints:
            return radiusOrUlna || elbowPart || wristPart ||
                   isRadioulnarLigament;
        case CharacterVisualizationMode::Carpals:
            return carpal;
        case CharacterVisualizationMode::WristJoints:
            return (boneLayer && (carpal || radiusOrUlna || wristPart)) ||
                   isWristLigament;
        case CharacterVisualizationMode::Metacarpals:
            return metacarpal || (handSoft &&
                (primitive.bone == CharacterBoneId::LeftMetacarpal1 ||
                 primitive.bone == CharacterBoneId::RightMetacarpal1 ||
                 primitive.bone == CharacterBoneId::LeftMetacarpal2 ||
                 primitive.bone == CharacterBoneId::RightMetacarpal2 ||
                 primitive.bone == CharacterBoneId::LeftMetacarpal3 ||
                 primitive.bone == CharacterBoneId::RightMetacarpal3 ||
                 primitive.bone == CharacterBoneId::LeftMetacarpal4 ||
                 primitive.bone == CharacterBoneId::RightMetacarpal4 ||
                 primitive.bone == CharacterBoneId::LeftMetacarpal5 ||
                 primitive.bone == CharacterBoneId::RightMetacarpal5));
        case CharacterVisualizationMode::Phalanges:
            return phalanx || handSoft;
        case CharacterVisualizationMode::Thumb:
            return (thumb && (boneOnly || handSoft || boneLayer)) ||
                   (muscleLayer && isIntrinsicMuscle);
        case CharacterVisualizationMode::FingerJoints:
            return handBone || handSoft;
        case CharacterVisualizationMode::ForearmFlexors:
            return isFlexorMuscle ||
                   (boneLayer && (humerus || radiusOrUlna || handBone)) ||
                   isFlexorTendon;
        case CharacterVisualizationMode::ForearmExtensors:
            return isExtensorMuscle ||
                   (boneLayer && (humerus || radiusOrUlna || handBone)) ||
                   isExtensorTendon;
        case CharacterVisualizationMode::IntrinsicHandMuscles:
            return isIntrinsicMuscle || (boneLayer && handBone);
        case CharacterVisualizationMode::HandTendonsRetinacula:
            return isTendon || isFasciaGroup;
        case CharacterVisualizationMode::CarpalTunnel:
            return carpal || isCarpalTunnelTendon || isCarpalTunnelFascia;
        case CharacterVisualizationMode::UpperLimbLigamentsFascia:
            return isLigament || isFasciaGroup;
        case CharacterVisualizationMode::UpperLimbLandmarks:
            return boneOnly && upperBone;
        case CharacterVisualizationMode::UpperLimbArticulation:
            return (boneLayer && upperBone) ||
                   (boneLayer && (elbowPart || wristPart || handSoft));
        case CharacterVisualizationMode::UpperLimbLodComparison:
            return boneLayer && upperBone;
        default:
            return true;
    }
}
