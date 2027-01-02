#include "src/core/character/CharacterVisualizationMode.hpp"

#include <cstring>

#include "src/core/character/CharacterBoneId.hpp"

namespace {

constexpr uint64_t kSurfaceMask =
    anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
    anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
    anatomicalLayerBit(AnatomicalLayer::Eye) |
    anatomicalLayerBit(AnatomicalLayer::TeethGums) |
    anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
    anatomicalLayerBit(AnatomicalLayer::Nails) |
    anatomicalLayerBit(AnatomicalLayer::HairClothing);

constexpr uint64_t kFacialMask =
    anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
    anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
    anatomicalLayerBit(AnatomicalLayer::FacialFatCartilage) |
    anatomicalLayerBit(AnatomicalLayer::Eye) |
    anatomicalLayerBit(AnatomicalLayer::TeethGums) |
    anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
    anatomicalLayerBit(AnatomicalLayer::Nails);

constexpr uint64_t kDentalMask =
    anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
    anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
    anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
    anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
    anatomicalLayerBit(AnatomicalLayer::DentalLigament) |
    anatomicalLayerBit(AnatomicalLayer::TeethGums) |
    anatomicalLayerBit(AnatomicalLayer::Bone);

constexpr uint64_t kExtremityMask = kSurfaceMask |
    anatomicalLayerBit(AnatomicalLayer::Muscle) |
    anatomicalLayerBit(AnatomicalLayer::Tendon) |
    anatomicalLayerBit(AnatomicalLayer::Bone) |
    anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);

}  // namespace

const char* characterVisualizationModeKey(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::Complete: return "complete";
        case CharacterVisualizationMode::Skeleton: return "skeleton";
        case CharacterVisualizationMode::Muscles: return "muscles";
        case CharacterVisualizationMode::Tendons: return "tendons";
        case CharacterVisualizationMode::Fascia: return "fascia";
        case CharacterVisualizationMode::Fat: return "fat";
        case CharacterVisualizationMode::Skin: return "skin";
        case CharacterVisualizationMode::Facial: return "facial";
        case CharacterVisualizationMode::Hand: return "hand";
        case CharacterVisualizationMode::Foot: return "foot";
        case CharacterVisualizationMode::Sdf: return "sdf";
        case CharacterVisualizationMode::SdfNormals: return "sdf-normals";
        case CharacterVisualizationMode::Octree: return "octree";
        case CharacterVisualizationMode::Lod: return "lod";
        case CharacterVisualizationMode::JointDeformation:
            return "joint-deformation";
        case CharacterVisualizationMode::DeepMuscles:
            return "deep-muscles";
        case CharacterVisualizationMode::SuperficialMuscles:
            return "superficial-muscles";
        case CharacterVisualizationMode::Regions:
            return "regions";
        case CharacterVisualizationMode::SkinAlbedo:
            return "skin-albedo";
        case CharacterVisualizationMode::SkinPores:
            return "skin-pores";
        case CharacterVisualizationMode::SkinNormals:
            return "skin-normals";
        case CharacterVisualizationMode::SkinRoughness:
            return "skin-roughness";
        case CharacterVisualizationMode::SkinPigmentation:
            return "skin-pigmentation";
        case CharacterVisualizationMode::SkinSss:
            return "skin-sss";
        case CharacterVisualizationMode::SkinRegions:
            return "skin-regions";
        case CharacterVisualizationMode::Dentition: return "dentition";
        case CharacterVisualizationMode::DentalEnamel:
            return "dental-enamel";
        case CharacterVisualizationMode::DentalDentin:
            return "dental-dentin";
        case CharacterVisualizationMode::DentalPulp: return "dental-pulp";
        case CharacterVisualizationMode::DentalCementum:
            return "dental-cementum";
        case CharacterVisualizationMode::DentalLigament:
            return "dental-ligament";
        case CharacterVisualizationMode::Brain: return "brain";
        case CharacterVisualizationMode::Skull: return "skull";
        case CharacterVisualizationMode::Spine: return "spine";
        case CharacterVisualizationMode::RibCage: return "rib-cage";
        case CharacterVisualizationMode::ShoulderGirdle:
            return "shoulder-girdle";
        case CharacterVisualizationMode::Pelvis: return "pelvis";
        case CharacterVisualizationMode::SkullAndBrain:
            return "skull-brain";
        case CharacterVisualizationMode::SkinSkeleton:
            return "skin-skeleton";
        case CharacterVisualizationMode::SkinMuscles:
            return "skin-muscles";
        case CharacterVisualizationMode::MusclesSkeleton:
            return "muscles-skeleton";
        case CharacterVisualizationMode::IntermediateMuscles:
            return "intermediate-muscles";
        case CharacterVisualizationMode::MuscleOriginsInsertions:
            return "muscle-origins-insertions";
        case CharacterVisualizationMode::MuscleFibers:
            return "muscle-fibers";
        case CharacterVisualizationMode::MuscleLeftRight:
            return "muscle-left-right";
        case CharacterVisualizationMode::MuscleContraction:
            return "muscle-contraction";
        case CharacterVisualizationMode::Ligaments:
            return "ligaments";
        case CharacterVisualizationMode::Aponeuroses:
            return "aponeuroses";
        case CharacterVisualizationMode::DeepFascia:
            return "deep-fascia";
        case CharacterVisualizationMode::SuperficialFascia:
            return "superficial-fascia";
        case CharacterVisualizationMode::ConnectiveTissue:
            return "connective-tissue";
        case CharacterVisualizationMode::ConnectiveAttachments:
            return "connective-attachments";
        case CharacterVisualizationMode::ConnectiveLeftRight:
            return "connective-left-right";
        case CharacterVisualizationMode::ConnectiveIsolation:
            return "connective-isolation";
        case CharacterVisualizationMode::SuperficialAdipose:
            return "superficial-adipose";
        case CharacterVisualizationMode::DeepAdipose:
            return "deep-adipose";
        case CharacterVisualizationMode::DermisLayers:
            return "dermis-layers";
        case CharacterVisualizationMode::EpidermisLayers:
            return "epidermis-layers";
        case CharacterVisualizationMode::SkinAppendages:
            return "skin-appendages";
        case CharacterVisualizationMode::AdiposeOnly:
            return "adipose-only";
        case CharacterVisualizationMode::SkinOnly:
            return "skin-only";
        case CharacterVisualizationMode::SkinCrossSection:
            return "skin-cross-section";
        case CharacterVisualizationMode::Cardiopulmonary:
            return "cardiopulmonary";
        case CharacterVisualizationMode::HeartOnly: return "heart-only";
        case CharacterVisualizationMode::HeartExternal: return "heart-external";
        case CharacterVisualizationMode::HeartChambers: return "heart-chambers";
        case CharacterVisualizationMode::HeartValves: return "heart-valves";
        case CharacterVisualizationMode::HeartLayers: return "heart-layers";
        case CharacterVisualizationMode::HeartConduction: return "heart-conduction";
        case CharacterVisualizationMode::CoronaryArteries: return "coronary-arteries";
        case CharacterVisualizationMode::CoronaryVeins: return "coronary-veins";
        case CharacterVisualizationMode::CoronaryCirculation:
            return "coronary-circulation";
        case CharacterVisualizationMode::PulmonaryCirculation:
            return "pulmonary-circulation";
        case CharacterVisualizationMode::SystemicArteries: return "systemic-arteries";
        case CharacterVisualizationMode::SystemicVeins: return "systemic-veins";
        case CharacterVisualizationMode::LungsOnly: return "lungs-only";
        case CharacterVisualizationMode::LungLobes: return "lung-lobes";
        case CharacterVisualizationMode::BronchialTree: return "bronchial-tree";
        case CharacterVisualizationMode::AlveoliInspection: return "alveoli";
        case CharacterVisualizationMode::PleuraPericardium:
            return "pleura-pericardium";
        case CharacterVisualizationMode::CardiopulmonaryCrossSection:
            return "cardiopulmonary-cross-section";
        case CharacterVisualizationMode::Circulation: return "circulation";
        case CharacterVisualizationMode::Digestive: return "digestive";
        case CharacterVisualizationMode::DigestiveOralCavity: return "digestive-oral-cavity";
        case CharacterVisualizationMode::DigestiveTongue: return "digestive-tongue";
        case CharacterVisualizationMode::DigestiveTeeth: return "digestive-teeth";
        case CharacterVisualizationMode::DigestiveSalivaryGlands: return "digestive-salivary-glands";
        case CharacterVisualizationMode::DigestivePharynxEsophagus: return "digestive-pharynx-esophagus";
        case CharacterVisualizationMode::DigestiveStomach: return "digestive-stomach";
        case CharacterVisualizationMode::DigestiveSmallIntestine: return "digestive-small-intestine";
        case CharacterVisualizationMode::DigestiveLargeIntestine: return "digestive-large-intestine";
        case CharacterVisualizationMode::DigestiveLiver: return "digestive-liver";
        case CharacterVisualizationMode::DigestiveBiliary: return "digestive-biliary";
        case CharacterVisualizationMode::DigestivePancreas: return "digestive-pancreas";
        case CharacterVisualizationMode::DigestivePeritoneumMesentery: return "digestive-peritoneum-mesentery";
        case CharacterVisualizationMode::DigestiveTractOnly: return "digestive-tract-only";
        case CharacterVisualizationMode::DigestiveAccessoryOrgans: return "digestive-accessory-organs";
        case CharacterVisualizationMode::DigestiveInternalLumens: return "digestive-internal-lumens";
        case CharacterVisualizationMode::DigestiveProcess: return "digestive-process";
        case CharacterVisualizationMode::DigestiveCrossSection: return "digestive-cross-section";
        case CharacterVisualizationMode::VertebralColumn: return "vertebral-column";
        case CharacterVisualizationMode::VertebralCervical: return "vertebral-cervical";
        case CharacterVisualizationMode::VertebralThoracic: return "vertebral-thoracic";
        case CharacterVisualizationMode::VertebralLumbar: return "vertebral-lumbar";
        case CharacterVisualizationMode::VertebralSacrumCoccyx: return "vertebral-sacrum-coccyx";
        case CharacterVisualizationMode::VertebralDiscs: return "vertebral-discs";
        case CharacterVisualizationMode::VertebralForamina: return "vertebral-foramina";
        case CharacterVisualizationMode::VertebralCanal: return "vertebral-canal";
        case CharacterVisualizationMode::FacetJoints: return "facet-joints";
        case CharacterVisualizationMode::SpinalLigaments: return "spinal-ligaments";
        case CharacterVisualizationMode::VertebralCrossSection: return "vertebral-cross-section";
        case CharacterVisualizationMode::VertebralContext: return "vertebral-context";
        case CharacterVisualizationMode::ThoracicCage: return "thoracic-cage";
        case CharacterVisualizationMode::ThoracicRibs: return "ribs";
        case CharacterVisualizationMode::ThoracicTrueRibs: return "true-ribs";
        case CharacterVisualizationMode::ThoracicFalseRibs: return "false-ribs";
        case CharacterVisualizationMode::ThoracicFloatingRibs: return "floating-ribs";
        case CharacterVisualizationMode::CostalCartilages: return "costal-cartilages";
        case CharacterVisualizationMode::Sternum: return "sternum";
        case CharacterVisualizationMode::ThoracicArticulations: return "thoracic-articulations";
        case CharacterVisualizationMode::ThoracicLigaments: return "thoracic-ligaments";
        case CharacterVisualizationMode::ThoracicCrossSection: return "thoracic-cross-section";
        case CharacterVisualizationMode::ThoracicContext: return "thoracic-context";
        case CharacterVisualizationMode::PelvicGirdle: return "pelvic-girdle";
        case CharacterVisualizationMode::PelvicLeftHipBone: return "left-hip-bone";
        case CharacterVisualizationMode::PelvicRightHipBone: return "right-hip-bone";
        case CharacterVisualizationMode::PelvicIlium: return "ilium";
        case CharacterVisualizationMode::PelvicIschium: return "ischium";
        case CharacterVisualizationMode::PelvicPubis: return "pubis";
        case CharacterVisualizationMode::PelvicAcetabula: return "acetabula";
        case CharacterVisualizationMode::PelvicObturatorForamina: return "obturator-foramina";
        case CharacterVisualizationMode::SacroiliacJoints: return "sacroiliac-joints";
        case CharacterVisualizationMode::PubicSymphysis: return "pubic-symphysis";
        case CharacterVisualizationMode::PelvicLigaments: return "pelvic-ligaments";
        case CharacterVisualizationMode::PelvicFloor: return "pelvic-floor";
        case CharacterVisualizationMode::PelvicInlet: return "pelvic-inlet";
        case CharacterVisualizationMode::PelvicOutlet: return "pelvic-outlet";
        case CharacterVisualizationMode::PelvicCrossSection: return "pelvic-cross-section";
        case CharacterVisualizationMode::ShoulderGirdleComplete: return "shoulder-girdle-complete";
        case CharacterVisualizationMode::ShoulderLeft: return "left-shoulder-girdle";
        case CharacterVisualizationMode::ShoulderRight: return "right-shoulder-girdle";
        case CharacterVisualizationMode::Clavicles: return "clavicles";
        case CharacterVisualizationMode::Scapulae: return "scapulae";
        case CharacterVisualizationMode::ScapularAnterior: return "scapular-anterior";
        case CharacterVisualizationMode::ScapularPosterior: return "scapular-posterior";
        case CharacterVisualizationMode::ScapularSpine: return "scapular-spine";
        case CharacterVisualizationMode::Acromion: return "acromion";
        case CharacterVisualizationMode::Coracoid: return "coracoid";
        case CharacterVisualizationMode::Glenoid: return "glenoid";
        case CharacterVisualizationMode::SternoclavicularJoints: return "sternoclavicular-joints";
        case CharacterVisualizationMode::AcromioclavicularJoints: return "acromioclavicular-joints";
        case CharacterVisualizationMode::GlenohumeralJoints: return "glenohumeral-joints";
        case CharacterVisualizationMode::CoracoclavicularLigaments: return "coracoclavicular-ligaments";
        case CharacterVisualizationMode::GlenohumeralLigaments: return "glenohumeral-ligaments";
        case CharacterVisualizationMode::ShoulderRotatorCuff: return "rotator-cuff";
        case CharacterVisualizationMode::Scapulothoracic: return "scapulothoracic";
        case CharacterVisualizationMode::ShoulderLandmarks: return "shoulder-landmarks";
        case CharacterVisualizationMode::ShoulderLodComparison: return "shoulder-lod-comparison";
        case CharacterVisualizationMode::UpperLimbsComplete: return "upper-limbs-complete";
        case CharacterVisualizationMode::UpperLimbLeft: return "left-upper-limb";
        case CharacterVisualizationMode::UpperLimbRight: return "right-upper-limb";
        case CharacterVisualizationMode::Humeri: return "humeri";
        case CharacterVisualizationMode::RadiusUlna: return "radius-ulna";
        case CharacterVisualizationMode::ElbowJoints: return "elbow-joints";
        case CharacterVisualizationMode::RadioulnarJoints: return "radioulnar-joints";
        case CharacterVisualizationMode::Carpals: return "carpals";
        case CharacterVisualizationMode::WristJoints: return "wrist-joints";
        case CharacterVisualizationMode::Metacarpals: return "metacarpals";
        case CharacterVisualizationMode::Phalanges: return "phalanges";
        case CharacterVisualizationMode::Thumb: return "thumb";
        case CharacterVisualizationMode::FingerJoints: return "finger-joints";
        case CharacterVisualizationMode::ForearmFlexors: return "forearm-flexors";
        case CharacterVisualizationMode::ForearmExtensors: return "forearm-extensors";
        case CharacterVisualizationMode::IntrinsicHandMuscles: return "intrinsic-hand-muscles";
        case CharacterVisualizationMode::HandTendonsRetinacula: return "hand-tendons-retinacula";
        case CharacterVisualizationMode::CarpalTunnel: return "carpal-tunnel";
        case CharacterVisualizationMode::UpperLimbLigamentsFascia: return "upper-limb-ligaments-fascia";
        case CharacterVisualizationMode::UpperLimbLandmarks: return "upper-limb-landmarks";
        case CharacterVisualizationMode::UpperLimbArticulation: return "upper-limb-articulation";
        case CharacterVisualizationMode::UpperLimbLodComparison: return "upper-limb-lod-comparison";
        case CharacterVisualizationMode::LowerLimbsComplete: return "lower-limbs-complete";
        case CharacterVisualizationMode::LowerLimbLeft: return "left-lower-limb";
        case CharacterVisualizationMode::LowerLimbRight: return "right-lower-limb";
        case CharacterVisualizationMode::Femora: return "femora";
        case CharacterVisualizationMode::PatellaeKnees: return "patellae-knees";
        case CharacterVisualizationMode::TibiaeFibulae: return "tibiae-fibulae";
        case CharacterVisualizationMode::AnkleJoints: return "ankle-joints";
        case CharacterVisualizationMode::TarsalBones: return "tarsal-bones";
        case CharacterVisualizationMode::Metatarsals: return "metatarsals";
        case CharacterVisualizationMode::PhalangesToes: return "phalanges-toes";
        case CharacterVisualizationMode::HipJoints: return "hip-joints";
        case CharacterVisualizationMode::KneeJoints: return "knee-joints";
        case CharacterVisualizationMode::AnkleArticulation: return "ankle-articulation";
        case CharacterVisualizationMode::FootArches: return "foot-arches";
        case CharacterVisualizationMode::FootPlantar: return "foot-plantar";
        case CharacterVisualizationMode::FootDorsal: return "foot-dorsal";
        case CharacterVisualizationMode::LowerLimbLigamentsFascia: return "lower-limb-ligaments-fascia";
        case CharacterVisualizationMode::LowerLimbMuscleAttachments: return "lower-limb-muscle-attachments";
        case CharacterVisualizationMode::LowerLimbTendons: return "lower-limb-tendons";
        case CharacterVisualizationMode::LowerLimbLodComparison: return "lower-limb-lod-comparison";
        case CharacterVisualizationMode::LowerLimbCrossSection: return "lower-limb-cross-section";
        case CharacterVisualizationMode::SkinEumelanin:
            return "skin-eumelanin";
        case CharacterVisualizationMode::SkinPheomelanin:
            return "skin-pheomelanin";
        case CharacterVisualizationMode::SkinBlood: return "skin-blood";
        case CharacterVisualizationMode::SkinCarotenoid:
            return "skin-carotenoid";
        case CharacterVisualizationMode::HairDensity:
            return "hair-density";
        case CharacterVisualizationMode::HairDirection:
            return "hair-direction";
        case CharacterVisualizationMode::HairRoots:
            return "hair-roots";
        case CharacterVisualizationMode::HairPigment:
            return "hair-pigment";
        case CharacterVisualizationMode::HairlineCoverage:
            return "hairline-coverage";
        case CharacterVisualizationMode::HairLod:
            return "hair-lod";
        case CharacterVisualizationMode::Count: break;
    }
    return "unknown";
}

const char* characterVisualizationModeDisplayName(
    CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::Complete: return "Complete";
        case CharacterVisualizationMode::Skeleton: return "Skeleton";
        case CharacterVisualizationMode::Muscles: return "Muscles";
        case CharacterVisualizationMode::Tendons: return "Tendons";
        case CharacterVisualizationMode::Fascia: return "Fascia / Ligaments";
        case CharacterVisualizationMode::Fat: return "Fat Distribution";
        case CharacterVisualizationMode::Skin: return "Skin";
        case CharacterVisualizationMode::Facial: return "Facial Anatomy";
        case CharacterVisualizationMode::Hand: return "Hand Anatomy";
        case CharacterVisualizationMode::Foot: return "Foot Anatomy";
        case CharacterVisualizationMode::Sdf: return "SDF Field";
        case CharacterVisualizationMode::SdfNormals: return "SDF Normals";
        case CharacterVisualizationMode::Octree: return "Octree Integration";
        case CharacterVisualizationMode::Lod: return "LOD";
        case CharacterVisualizationMode::JointDeformation:
            return "Joint Deformation";
        case CharacterVisualizationMode::DeepMuscles:
            return "Deep Muscles";
        case CharacterVisualizationMode::SuperficialMuscles:
            return "Superficial Muscles";
        case CharacterVisualizationMode::Regions:
            return "Anatomical Regions";
        case CharacterVisualizationMode::SkinAlbedo:
            return "Skin Albedo";
        case CharacterVisualizationMode::SkinPores:
            return "Skin Pores";
        case CharacterVisualizationMode::SkinNormals:
            return "Skin Normals";
        case CharacterVisualizationMode::SkinRoughness:
            return "Skin Roughness";
        case CharacterVisualizationMode::SkinPigmentation:
            return "Skin Pigmentation";
        case CharacterVisualizationMode::SkinSss:
            return "Skin SSS";
        case CharacterVisualizationMode::SkinRegions:
            return "Skin Regional Parameters";
        case CharacterVisualizationMode::Dentition: return "Dentition";
        case CharacterVisualizationMode::DentalEnamel:
            return "Dental Enamel";
        case CharacterVisualizationMode::DentalDentin:
            return "Dental Dentin";
        case CharacterVisualizationMode::DentalPulp: return "Dental Pulp";
        case CharacterVisualizationMode::DentalCementum:
            return "Dental Cementum";
        case CharacterVisualizationMode::DentalLigament:
            return "Periodontal Ligament";
        case CharacterVisualizationMode::Brain: return "Brain / Cranial";
        case CharacterVisualizationMode::Skull: return "Skull";
        case CharacterVisualizationMode::Spine: return "Spine";
        case CharacterVisualizationMode::RibCage: return "Rib Cage";
        case CharacterVisualizationMode::ShoulderGirdle:
            return "Shoulder Girdle";
        case CharacterVisualizationMode::Pelvis: return "Pelvis";
        case CharacterVisualizationMode::SkullAndBrain:
            return "Skull and Brain";
        case CharacterVisualizationMode::SkinSkeleton:
            return "Skin and Skeleton";
        case CharacterVisualizationMode::SkinMuscles:
            return "Skin and Muscles";
        case CharacterVisualizationMode::MusclesSkeleton:
            return "Muscles and Skeleton";
        case CharacterVisualizationMode::IntermediateMuscles:
            return "Intermediate Muscles";
        case CharacterVisualizationMode::MuscleOriginsInsertions:
            return "Muscle Origins and Insertions";
        case CharacterVisualizationMode::MuscleFibers:
            return "Muscle Fiber Directions";
        case CharacterVisualizationMode::MuscleLeftRight:
            return "Left/Right Muscle Comparison";
        case CharacterVisualizationMode::MuscleContraction:
            return "Muscle Contraction/Relaxation";
        case CharacterVisualizationMode::Ligaments:
            return "Ligaments";
        case CharacterVisualizationMode::Aponeuroses:
            return "Aponeuroses";
        case CharacterVisualizationMode::DeepFascia:
            return "Deep Fascia";
        case CharacterVisualizationMode::SuperficialFascia:
            return "Superficial Fascia";
        case CharacterVisualizationMode::ConnectiveTissue:
            return "Connective Tissue";
        case CharacterVisualizationMode::ConnectiveAttachments:
            return "Connective Attachments";
        case CharacterVisualizationMode::ConnectiveLeftRight:
            return "Connective Left/Right Comparison";
        case CharacterVisualizationMode::ConnectiveIsolation:
            return "Isolated Connective Structure";
        case CharacterVisualizationMode::SuperficialAdipose:
            return "Superficial Subcutaneous Adipose";
        case CharacterVisualizationMode::DeepAdipose:
            return "Deep Subcutaneous Adipose";
        case CharacterVisualizationMode::DermisLayers:
            return "Dermis Layers";
        case CharacterVisualizationMode::EpidermisLayers:
            return "Epidermal Strata";
        case CharacterVisualizationMode::SkinAppendages:
            return "Skin Appendages";
        case CharacterVisualizationMode::AdiposeOnly:
            return "Adipose Tissue Only";
        case CharacterVisualizationMode::SkinOnly:
            return "Skin Only";
        case CharacterVisualizationMode::SkinCrossSection:
            return "Skin and Adipose Cross-Section";
        case CharacterVisualizationMode::Cardiopulmonary:
            return "Complete Cardiopulmonary";
        case CharacterVisualizationMode::HeartOnly: return "Heart Only";
        case CharacterVisualizationMode::HeartExternal: return "Heart External Surface";
        case CharacterVisualizationMode::HeartChambers: return "Heart Chambers";
        case CharacterVisualizationMode::HeartValves: return "Heart Valves";
        case CharacterVisualizationMode::HeartLayers: return "Heart Wall Layers";
        case CharacterVisualizationMode::HeartConduction: return "Cardiac Conduction";
        case CharacterVisualizationMode::CoronaryArteries: return "Coronary Arteries";
        case CharacterVisualizationMode::CoronaryVeins: return "Coronary Veins";
        case CharacterVisualizationMode::CoronaryCirculation:
            return "Coronary Circulation";
        case CharacterVisualizationMode::PulmonaryCirculation:
            return "Pulmonary Circulation";
        case CharacterVisualizationMode::SystemicArteries:
            return "Systemic Arteries";
        case CharacterVisualizationMode::SystemicVeins: return "Systemic Veins";
        case CharacterVisualizationMode::LungsOnly: return "Lungs Only";
        case CharacterVisualizationMode::LungLobes: return "Lung Lobes and Fissures";
        case CharacterVisualizationMode::BronchialTree: return "Bronchial Tree";
        case CharacterVisualizationMode::AlveoliInspection:
            return "Alveoli and Capillaries";
        case CharacterVisualizationMode::PleuraPericardium:
            return "Pleura and Pericardium";
        case CharacterVisualizationMode::CardiopulmonaryCrossSection:
            return "Cardiopulmonary Cross-Section";
        case CharacterVisualizationMode::Circulation:
            return "Circulation Flow";
        case CharacterVisualizationMode::Digestive:
            return "Complete Digestive System";
        case CharacterVisualizationMode::DigestiveOralCavity:
            return "Oral Cavity and Palate";
        case CharacterVisualizationMode::DigestiveTongue:
            return "Tongue Regions";
        case CharacterVisualizationMode::DigestiveTeeth:
            return "Dentition Types";
        case CharacterVisualizationMode::DigestiveSalivaryGlands:
            return "Salivary Glands and Ducts";
        case CharacterVisualizationMode::DigestivePharynxEsophagus:
            return "Pharynx and Oesophagus";
        case CharacterVisualizationMode::DigestiveStomach:
            return "Stomach";
        case CharacterVisualizationMode::DigestiveSmallIntestine:
            return "Small Intestine and Mesentery";
        case CharacterVisualizationMode::DigestiveLargeIntestine:
            return "Large Intestine and Rectum";
        case CharacterVisualizationMode::DigestiveLiver:
            return "Liver";
        case CharacterVisualizationMode::DigestiveBiliary:
            return "Gallbladder and Biliary Tree";
        case CharacterVisualizationMode::DigestivePancreas:
            return "Pancreas and Duodenum";
        case CharacterVisualizationMode::DigestivePeritoneumMesentery:
            return "Peritoneum and Mesenteries";
        case CharacterVisualizationMode::DigestiveTractOnly:
            return "Digestive Tract Only";
        case CharacterVisualizationMode::DigestiveAccessoryOrgans:
            return "Digestive Accessory Organs";
        case CharacterVisualizationMode::DigestiveInternalLumens:
            return "Internal Lumens and Mucosa";
        case CharacterVisualizationMode::DigestiveProcess:
            return "Digestive Process Stages";
        case CharacterVisualizationMode::DigestiveCrossSection:
            return "Digestive Cross-Section";
        case CharacterVisualizationMode::VertebralColumn:
            return "Vertebral Column";
        case CharacterVisualizationMode::VertebralCervical:
            return "Cervical Vertebrae";
        case CharacterVisualizationMode::VertebralThoracic:
            return "Thoracic Vertebrae";
        case CharacterVisualizationMode::VertebralLumbar:
            return "Lumbar Vertebrae";
        case CharacterVisualizationMode::VertebralSacrumCoccyx:
            return "Sacrum and Coccyx";
        case CharacterVisualizationMode::VertebralDiscs:
            return "Intervertebral Discs";
        case CharacterVisualizationMode::VertebralForamina:
            return "Vertebral Foramina";
        case CharacterVisualizationMode::VertebralCanal:
            return "Vertebral Canal";
        case CharacterVisualizationMode::FacetJoints:
            return "Facet Joints and Capsules";
        case CharacterVisualizationMode::SpinalLigaments:
            return "Spinal Ligaments";
        case CharacterVisualizationMode::VertebralCrossSection:
            return "Vertebral Cross-Section";
        case CharacterVisualizationMode::VertebralContext:
            return "Vertebral Column with Thoracic and Pelvic Context";
        case CharacterVisualizationMode::ThoracicCage:
            return "Thoracic Cage";
        case CharacterVisualizationMode::ThoracicRibs:
            return "Ribs";
        case CharacterVisualizationMode::ThoracicTrueRibs:
            return "True Ribs (1-7)";
        case CharacterVisualizationMode::ThoracicFalseRibs:
            return "False Ribs (8-10)";
        case CharacterVisualizationMode::ThoracicFloatingRibs:
            return "Floating Ribs (11-12)";
        case CharacterVisualizationMode::CostalCartilages:
            return "Costal Cartilages";
        case CharacterVisualizationMode::Sternum:
            return "Sternum";
        case CharacterVisualizationMode::ThoracicArticulations:
            return "Thoracic Articulations";
        case CharacterVisualizationMode::ThoracicLigaments:
            return "Thoracic Ligaments";
        case CharacterVisualizationMode::ThoracicCrossSection:
            return "Thoracic Cross-Section";
        case CharacterVisualizationMode::ThoracicContext:
            return "Thoracic Cage with Cardiopulmonary and Shoulder Context";
        case CharacterVisualizationMode::PelvicGirdle:
            return "Complete Pelvic Girdle";
        case CharacterVisualizationMode::PelvicLeftHipBone:
            return "Left Hip Bone";
        case CharacterVisualizationMode::PelvicRightHipBone:
            return "Right Hip Bone";
        case CharacterVisualizationMode::PelvicIlium: return "Ilium";
        case CharacterVisualizationMode::PelvicIschium: return "Ischium";
        case CharacterVisualizationMode::PelvicPubis: return "Pubis";
        case CharacterVisualizationMode::PelvicAcetabula: return "Acetabula";
        case CharacterVisualizationMode::PelvicObturatorForamina:
            return "Obturator Foramina";
        case CharacterVisualizationMode::SacroiliacJoints:
            return "Sacroiliac Joints";
        case CharacterVisualizationMode::PubicSymphysis:
            return "Pubic Symphysis";
        case CharacterVisualizationMode::PelvicLigaments:
            return "Pelvic Ligaments";
        case CharacterVisualizationMode::PelvicFloor:
            return "Pelvic Floor";
        case CharacterVisualizationMode::PelvicInlet:
            return "Pelvic Inlet";
        case CharacterVisualizationMode::PelvicOutlet:
            return "Pelvic Outlet";
        case CharacterVisualizationMode::PelvicCrossSection:
            return "Pelvic Cross-Section";
        case CharacterVisualizationMode::ShoulderGirdleComplete:
            return "Complete Shoulder Girdle";
        case CharacterVisualizationMode::ShoulderLeft:
            return "Left Shoulder Girdle";
        case CharacterVisualizationMode::ShoulderRight:
            return "Right Shoulder Girdle";
        case CharacterVisualizationMode::Clavicles:
            return "Clavicles";
        case CharacterVisualizationMode::Scapulae:
            return "Scapulae";
        case CharacterVisualizationMode::ScapularAnterior:
            return "Scapular Anterior Surface";
        case CharacterVisualizationMode::ScapularPosterior:
            return "Scapular Posterior Surface";
        case CharacterVisualizationMode::ScapularSpine:
            return "Scapular Spine";
        case CharacterVisualizationMode::Acromion:
            return "Acromion";
        case CharacterVisualizationMode::Coracoid:
            return "Coracoid Process";
        case CharacterVisualizationMode::Glenoid:
            return "Glenoid Cavity";
        case CharacterVisualizationMode::SternoclavicularJoints:
            return "Sternoclavicular Joints";
        case CharacterVisualizationMode::AcromioclavicularJoints:
            return "Acromioclavicular Joints";
        case CharacterVisualizationMode::GlenohumeralJoints:
            return "Glenohumeral Joints";
        case CharacterVisualizationMode::CoracoclavicularLigaments:
            return "Coracoclavicular Ligaments";
        case CharacterVisualizationMode::GlenohumeralLigaments:
            return "Glenohumeral Ligaments and Capsule";
        case CharacterVisualizationMode::ShoulderRotatorCuff:
            return "Rotator Cuff";
        case CharacterVisualizationMode::Scapulothoracic:
            return "Scapulothoracic Relationship";
        case CharacterVisualizationMode::ShoulderLandmarks:
            return "Shoulder Girdle Landmarks";
        case CharacterVisualizationMode::ShoulderLodComparison:
            return "Shoulder Girdle LOD Comparison";
        case CharacterVisualizationMode::UpperLimbsComplete:
            return "Complete Upper Limbs";
        case CharacterVisualizationMode::UpperLimbLeft:
            return "Left Upper Limb";
        case CharacterVisualizationMode::UpperLimbRight:
            return "Right Upper Limb";
        case CharacterVisualizationMode::Humeri: return "Humeri";
        case CharacterVisualizationMode::RadiusUlna:
            return "Radius and Ulna";
        case CharacterVisualizationMode::ElbowJoints: return "Elbow Joints";
        case CharacterVisualizationMode::RadioulnarJoints:
            return "Radioulnar Joints";
        case CharacterVisualizationMode::Carpals: return "Carpal Bones";
        case CharacterVisualizationMode::WristJoints: return "Wrist Joints";
        case CharacterVisualizationMode::Metacarpals: return "Metacarpals";
        case CharacterVisualizationMode::Phalanges: return "Phalanges";
        case CharacterVisualizationMode::Thumb: return "Thumb";
        case CharacterVisualizationMode::FingerJoints: return "Finger Joints";
        case CharacterVisualizationMode::ForearmFlexors:
            return "Forearm Flexors and Pronators";
        case CharacterVisualizationMode::ForearmExtensors:
            return "Forearm Extensors and Supinators";
        case CharacterVisualizationMode::IntrinsicHandMuscles:
            return "Intrinsic Hand Muscles";
        case CharacterVisualizationMode::HandTendonsRetinacula:
            return "Hand Tendons and Retinacula";
        case CharacterVisualizationMode::CarpalTunnel:
            return "Carpal Tunnel";
        case CharacterVisualizationMode::UpperLimbLigamentsFascia:
            return "Upper Limb Ligaments and Fascia";
        case CharacterVisualizationMode::UpperLimbLandmarks:
            return "Upper Limb Landmarks";
        case CharacterVisualizationMode::UpperLimbArticulation:
            return "Upper Limb Articulation";
        case CharacterVisualizationMode::UpperLimbLodComparison:
            return "Upper Limb LOD Comparison";
        case CharacterVisualizationMode::LowerLimbsComplete:
            return "Complete Lower Limbs";
        case CharacterVisualizationMode::LowerLimbLeft:
            return "Left Lower Limb";
        case CharacterVisualizationMode::LowerLimbRight:
            return "Right Lower Limb";
        case CharacterVisualizationMode::Femora: return "Femora";
        case CharacterVisualizationMode::PatellaeKnees:
            return "Patellae and Knee Joints";
        case CharacterVisualizationMode::TibiaeFibulae:
            return "Tibiae and Fibulae";
        case CharacterVisualizationMode::AnkleJoints: return "Ankle Joints";
        case CharacterVisualizationMode::TarsalBones: return "Tarsal Bones";
        case CharacterVisualizationMode::Metatarsals: return "Metatarsals";
        case CharacterVisualizationMode::PhalangesToes:
            return "Phalanges and Toes";
        case CharacterVisualizationMode::HipJoints: return "Hip Joints";
        case CharacterVisualizationMode::KneeJoints: return "Knee Joints";
        case CharacterVisualizationMode::AnkleArticulation:
            return "Ankle Articulation";
        case CharacterVisualizationMode::FootArches: return "Foot Arches";
        case CharacterVisualizationMode::FootPlantar: return "Plantar Foot";
        case CharacterVisualizationMode::FootDorsal: return "Dorsal Foot";
        case CharacterVisualizationMode::LowerLimbLigamentsFascia:
            return "Lower Limb Ligaments and Fascia";
        case CharacterVisualizationMode::LowerLimbMuscleAttachments:
            return "Lower Limb Muscle Attachments";
        case CharacterVisualizationMode::LowerLimbTendons:
            return "Lower Limb Tendons";
        case CharacterVisualizationMode::LowerLimbLodComparison:
            return "Lower Limb LOD Comparison";
        case CharacterVisualizationMode::LowerLimbCrossSection:
            return "Lower Limb Cross-Section";
        case CharacterVisualizationMode::SkinEumelanin:
            return "Skin Eumelanin";
        case CharacterVisualizationMode::SkinPheomelanin:
            return "Skin Pheomelanin";
        case CharacterVisualizationMode::SkinBlood:
            return "Skin Blood (Oxy/Deoxy)";
        case CharacterVisualizationMode::SkinCarotenoid:
            return "Skin Carotenoid";
        case CharacterVisualizationMode::HairDensity:
            return "Hair Density";
        case CharacterVisualizationMode::HairDirection:
            return "Hair Fibre Direction";
        case CharacterVisualizationMode::HairRoots:
            return "Hair Root Placement";
        case CharacterVisualizationMode::HairPigment:
            return "Hair Pigment";
        case CharacterVisualizationMode::HairlineCoverage:
            return "Hairline Coverage";
        case CharacterVisualizationMode::HairLod:
            return "Hair LOD";
        case CharacterVisualizationMode::Count: break;
    }
    return "Unknown";
}

bool characterVisualizationModeFromKey(const char* key,
                                       CharacterVisualizationMode& out) {
    if (!key) return false;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto mode = static_cast<CharacterVisualizationMode>(i);
        if (std::strcmp(key, characterVisualizationModeKey(mode)) == 0) {
            out = mode;
            return true;
        }
    }
    return false;
}

uint64_t characterVisualizationLayerMask(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::Complete:
        case CharacterVisualizationMode::Sdf:
        case CharacterVisualizationMode::SdfNormals:
        case CharacterVisualizationMode::Octree:
        case CharacterVisualizationMode::Lod:
            return kSurfaceMask;
        case CharacterVisualizationMode::Skeleton:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::Muscles:
            return anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::Tendons:
            return anatomicalLayerBit(AnatomicalLayer::Tendon);
        case CharacterVisualizationMode::Fascia:
            return anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::Fat:
            return anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::VisceralFat) |
                   anatomicalLayerBit(AnatomicalLayer::FacialFatCartilage);
        case CharacterVisualizationMode::Skin:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis);
        case CharacterVisualizationMode::Facial:
            return kFacialMask;
        case CharacterVisualizationMode::Hand:
        case CharacterVisualizationMode::Foot:
            return kExtremityMask;
        case CharacterVisualizationMode::JointDeformation:
            return kSurfaceMask |
                   anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::DeepMuscles:
        case CharacterVisualizationMode::SuperficialMuscles:
            return anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::Regions:
            return kSurfaceMask |
                   anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::SkinAlbedo:
        case CharacterVisualizationMode::SkinPores:
        case CharacterVisualizationMode::SkinNormals:
        case CharacterVisualizationMode::SkinRoughness:
        case CharacterVisualizationMode::SkinPigmentation:
        case CharacterVisualizationMode::SkinSss:
        case CharacterVisualizationMode::SkinRegions:
        case CharacterVisualizationMode::SkinEumelanin:
        case CharacterVisualizationMode::SkinPheomelanin:
        case CharacterVisualizationMode::SkinBlood:
        case CharacterVisualizationMode::SkinCarotenoid:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis);
        case CharacterVisualizationMode::HairDensity:
        case CharacterVisualizationMode::HairDirection:
        case CharacterVisualizationMode::HairRoots:
        case CharacterVisualizationMode::HairPigment:
        case CharacterVisualizationMode::HairlineCoverage:
        case CharacterVisualizationMode::HairLod:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::HairClothing);
        case CharacterVisualizationMode::Dentition:
            return kDentalMask;
        case CharacterVisualizationMode::DentalEnamel:
            return anatomicalLayerBit(AnatomicalLayer::DentalEnamel);
        case CharacterVisualizationMode::DentalDentin:
            return anatomicalLayerBit(AnatomicalLayer::DentalDentin);
        case CharacterVisualizationMode::DentalPulp:
            return anatomicalLayerBit(AnatomicalLayer::DentalPulp);
        case CharacterVisualizationMode::DentalCementum:
            return anatomicalLayerBit(AnatomicalLayer::DentalCementum);
        case CharacterVisualizationMode::DentalLigament:
            return anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::Brain:
            return anatomicalLayerBit(AnatomicalLayer::Brain);
        case CharacterVisualizationMode::Skull:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::TeethGums) |
                   anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
                   anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
                   anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
                   anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
                   anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::RibCage:
        case CharacterVisualizationMode::ShoulderGirdle:
        case CharacterVisualizationMode::Pelvis:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::Spine:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::SkullAndBrain:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Brain);
        case CharacterVisualizationMode::SkinSkeleton:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::SkinMuscles:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon);
        case CharacterVisualizationMode::MusclesSkeleton:
            return anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::IntermediateMuscles:
            return anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::MuscleOriginsInsertions:
            return anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::MuscleFibers:
            return anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::MuscleLeftRight:
        case CharacterVisualizationMode::MuscleContraction:
            return anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::Ligaments:
            return anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::Aponeuroses:
        case CharacterVisualizationMode::DeepFascia:
            return anatomicalLayerBit(AnatomicalLayer::FasciaDeep);
        case CharacterVisualizationMode::SuperficialFascia:
            return anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial);
        case CharacterVisualizationMode::ConnectiveTissue:
        case CharacterVisualizationMode::ConnectiveAttachments:
        case CharacterVisualizationMode::ConnectiveLeftRight:
        case CharacterVisualizationMode::ConnectiveIsolation:
            return anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::SuperficialAdipose:
            return anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat);
        case CharacterVisualizationMode::DeepAdipose:
            return anatomicalLayerBit(AnatomicalLayer::DeepSubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::AdiposeSeptum);
        case CharacterVisualizationMode::DermisLayers:
            return anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisPapillary) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisReticular);
        case CharacterVisualizationMode::EpidermisLayers:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisBasale) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisSpinosum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisGranulosum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisLucidum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisCorneum);
        case CharacterVisualizationMode::SkinAppendages:
            return anatomicalLayerBit(AnatomicalLayer::SkinAppendage) |
                   anatomicalLayerBit(AnatomicalLayer::HairClothing) |
                   anatomicalLayerBit(AnatomicalLayer::Nails);
        case CharacterVisualizationMode::AdiposeOnly:
            return anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::DeepSubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::AdiposeSeptum) |
                   anatomicalLayerBit(AnatomicalLayer::VisceralFat) |
                   anatomicalLayerBit(AnatomicalLayer::FacialFatCartilage);
        case CharacterVisualizationMode::SkinOnly:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisPapillary) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisReticular) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisBasale) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisSpinosum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisGranulosum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisLucidum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisCorneum);
        case CharacterVisualizationMode::SkinCrossSection:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisPapillary) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermisReticular) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisBasale) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisSpinosum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisGranulosum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisLucidum) |
                   anatomicalLayerBit(AnatomicalLayer::EpidermisCorneum) |
                   anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::DeepSubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::AdiposeSeptum);
        case CharacterVisualizationMode::Cardiopulmonary:
            return anatomicalLayerBit(AnatomicalLayer::TracheaBronchi) |
                   anatomicalLayerBit(AnatomicalLayer::Bronchioles) |
                   anatomicalLayerBit(AnatomicalLayer::Alveoli) |
                   anatomicalLayerBit(AnatomicalLayer::LungParenchyma) |
                   anatomicalLayerBit(AnatomicalLayer::Pleura) |
                   anatomicalLayerBit(AnatomicalLayer::HeartMyocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEndocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium) |
                   anatomicalLayerBit(AnatomicalLayer::Pericardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartValve) |
                   anatomicalLayerBit(AnatomicalLayer::HeartConduction) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryVein) |
                   anatomicalLayerBit(AnatomicalLayer::PulmonaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::PulmonaryVein) |
                   anatomicalLayerBit(AnatomicalLayer::SystemicArtery) |
                   anatomicalLayerBit(AnatomicalLayer::SystemicVein);
        case CharacterVisualizationMode::HeartOnly:
            return anatomicalLayerBit(AnatomicalLayer::HeartMyocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEndocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium) |
                   anatomicalLayerBit(AnatomicalLayer::Pericardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartValve) |
                   anatomicalLayerBit(AnatomicalLayer::HeartConduction) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryVein);
        case CharacterVisualizationMode::HeartExternal:
            return anatomicalLayerBit(AnatomicalLayer::HeartMyocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryVein);
        case CharacterVisualizationMode::HeartChambers:
            return anatomicalLayerBit(AnatomicalLayer::HeartEndocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartValve);
        case CharacterVisualizationMode::HeartValves:
            return anatomicalLayerBit(AnatomicalLayer::HeartValve);
        case CharacterVisualizationMode::HeartLayers:
            return anatomicalLayerBit(AnatomicalLayer::HeartEndocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartMyocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium);
        case CharacterVisualizationMode::HeartConduction:
            return anatomicalLayerBit(AnatomicalLayer::HeartConduction);
        case CharacterVisualizationMode::CoronaryArteries:
            return anatomicalLayerBit(AnatomicalLayer::CoronaryArtery);
        case CharacterVisualizationMode::CoronaryVeins:
            return anatomicalLayerBit(AnatomicalLayer::CoronaryVein);
        case CharacterVisualizationMode::CoronaryCirculation:
            return anatomicalLayerBit(AnatomicalLayer::CoronaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryVein);
        case CharacterVisualizationMode::PulmonaryCirculation:
            return anatomicalLayerBit(AnatomicalLayer::PulmonaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::PulmonaryVein) |
                   anatomicalLayerBit(AnatomicalLayer::Alveoli);
        case CharacterVisualizationMode::SystemicArteries:
            return anatomicalLayerBit(AnatomicalLayer::SystemicArtery);
        case CharacterVisualizationMode::SystemicVeins:
            return anatomicalLayerBit(AnatomicalLayer::SystemicVein);
        case CharacterVisualizationMode::LungsOnly:
            return anatomicalLayerBit(AnatomicalLayer::LungParenchyma) |
                   anatomicalLayerBit(AnatomicalLayer::Pleura);
        case CharacterVisualizationMode::LungLobes:
            return anatomicalLayerBit(AnatomicalLayer::LungParenchyma);
        case CharacterVisualizationMode::BronchialTree:
            return anatomicalLayerBit(AnatomicalLayer::TracheaBronchi) |
                   anatomicalLayerBit(AnatomicalLayer::Bronchioles);
        case CharacterVisualizationMode::AlveoliInspection:
            return anatomicalLayerBit(AnatomicalLayer::Alveoli);
        case CharacterVisualizationMode::PleuraPericardium:
            return anatomicalLayerBit(AnatomicalLayer::Pleura) |
                   anatomicalLayerBit(AnatomicalLayer::Pericardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium);
        case CharacterVisualizationMode::CardiopulmonaryCrossSection:
            return anatomicalLayerBit(AnatomicalLayer::TracheaBronchi) |
                   anatomicalLayerBit(AnatomicalLayer::Bronchioles) |
                   anatomicalLayerBit(AnatomicalLayer::Alveoli) |
                   anatomicalLayerBit(AnatomicalLayer::LungParenchyma) |
                   anatomicalLayerBit(AnatomicalLayer::Pleura) |
                   anatomicalLayerBit(AnatomicalLayer::HeartMyocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEndocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium) |
                   anatomicalLayerBit(AnatomicalLayer::Pericardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartValve) |
                   anatomicalLayerBit(AnatomicalLayer::HeartConduction) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryVein) |
                   anatomicalLayerBit(AnatomicalLayer::PulmonaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::PulmonaryVein);
        case CharacterVisualizationMode::Circulation:
            return anatomicalLayerBit(AnatomicalLayer::PulmonaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::PulmonaryVein) |
                   anatomicalLayerBit(AnatomicalLayer::SystemicArtery) |
                   anatomicalLayerBit(AnatomicalLayer::SystemicVein) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryArtery) |
                   anatomicalLayerBit(AnatomicalLayer::CoronaryVein) |
                   anatomicalLayerBit(AnatomicalLayer::CirculationFlow);
        case CharacterVisualizationMode::VertebralColumn:
        case CharacterVisualizationMode::VertebralCervical:
        case CharacterVisualizationMode::VertebralThoracic:
        case CharacterVisualizationMode::VertebralLumbar:
        case CharacterVisualizationMode::VertebralSacrumCoccyx:
        case CharacterVisualizationMode::VertebralDiscs:
        case CharacterVisualizationMode::VertebralForamina:
        case CharacterVisualizationMode::VertebralCanal:
        case CharacterVisualizationMode::FacetJoints:
        case CharacterVisualizationMode::VertebralCrossSection:
        case CharacterVisualizationMode::VertebralContext:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::SpinalLigaments:
            return anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::ThoracicCage:
        case CharacterVisualizationMode::ThoracicRibs:
        case CharacterVisualizationMode::ThoracicTrueRibs:
        case CharacterVisualizationMode::ThoracicFalseRibs:
        case CharacterVisualizationMode::ThoracicFloatingRibs:
        case CharacterVisualizationMode::CostalCartilages:
        case CharacterVisualizationMode::Sternum:
        case CharacterVisualizationMode::ThoracicCrossSection:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::ThoracicArticulations:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::ThoracicLigaments:
            return anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::ThoracicContext:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::TracheaBronchi) |
                   anatomicalLayerBit(AnatomicalLayer::LungParenchyma) |
                   anatomicalLayerBit(AnatomicalLayer::Pleura) |
                   anatomicalLayerBit(AnatomicalLayer::HeartMyocardium) |
                   anatomicalLayerBit(AnatomicalLayer::HeartEpicardium) |
                   anatomicalLayerBit(AnatomicalLayer::Pericardium);
        case CharacterVisualizationMode::Digestive:
        case CharacterVisualizationMode::DigestiveProcess:
            return anatomicalLayerBit(AnatomicalLayer::OralDigestive) |
                   anatomicalLayerBit(AnatomicalLayer::SalivaryGlands) |
                   anatomicalLayerBit(AnatomicalLayer::PharynxEsophagus) |
                   anatomicalLayerBit(AnatomicalLayer::Stomach) |
                   anatomicalLayerBit(AnatomicalLayer::SmallIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::LargeIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::Liver) |
                   anatomicalLayerBit(AnatomicalLayer::BiliaryTree) |
                   anatomicalLayerBit(AnatomicalLayer::Pancreas) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveFlow) |
                   anatomicalLayerBit(AnatomicalLayer::TeethGums) |
                   anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
                   anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
                   anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
                   anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
                   anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::DigestiveCrossSection:
            return anatomicalLayerBit(AnatomicalLayer::OralDigestive) |
                   anatomicalLayerBit(AnatomicalLayer::SalivaryGlands) |
                   anatomicalLayerBit(AnatomicalLayer::PharynxEsophagus) |
                   anatomicalLayerBit(AnatomicalLayer::Stomach) |
                   anatomicalLayerBit(AnatomicalLayer::SmallIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::LargeIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::Liver) |
                   anatomicalLayerBit(AnatomicalLayer::BiliaryTree) |
                   anatomicalLayerBit(AnatomicalLayer::Pancreas) |
                   anatomicalLayerBit(AnatomicalLayer::PeritoneumMesentery) |
                   anatomicalLayerBit(AnatomicalLayer::PeritoneumParietal) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveFlow) |
                   anatomicalLayerBit(AnatomicalLayer::TeethGums) |
                   anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
                   anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
                   anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
                   anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
                   anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::DigestiveOralCavity:
            return anatomicalLayerBit(AnatomicalLayer::OralDigestive) |
                   anatomicalLayerBit(AnatomicalLayer::SalivaryGlands) |
                   anatomicalLayerBit(AnatomicalLayer::TeethGums) |
                   anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
                   anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
                   anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
                   anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
                   anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::DigestiveTongue:
            return anatomicalLayerBit(AnatomicalLayer::OralDigestive) |
                   anatomicalLayerBit(AnatomicalLayer::TeethGums);
        case CharacterVisualizationMode::DigestiveTeeth:
            return anatomicalLayerBit(AnatomicalLayer::TeethGums) |
                   anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
                   anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
                   anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
                   anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
                   anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::DigestiveSalivaryGlands:
            return anatomicalLayerBit(AnatomicalLayer::SalivaryGlands);
        case CharacterVisualizationMode::DigestivePharynxEsophagus:
            return anatomicalLayerBit(AnatomicalLayer::PharynxEsophagus);
        case CharacterVisualizationMode::DigestiveStomach:
            return anatomicalLayerBit(AnatomicalLayer::Stomach) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa);
        case CharacterVisualizationMode::DigestiveSmallIntestine:
            return anatomicalLayerBit(AnatomicalLayer::SmallIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa) |
                   anatomicalLayerBit(AnatomicalLayer::PeritoneumMesentery);
        case CharacterVisualizationMode::DigestiveLargeIntestine:
            return anatomicalLayerBit(AnatomicalLayer::LargeIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa);
        case CharacterVisualizationMode::DigestiveLiver:
            return anatomicalLayerBit(AnatomicalLayer::Liver) |
                   anatomicalLayerBit(AnatomicalLayer::BiliaryTree);
        case CharacterVisualizationMode::DigestiveBiliary:
            return anatomicalLayerBit(AnatomicalLayer::BiliaryTree) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa);
        case CharacterVisualizationMode::DigestivePancreas:
            return anatomicalLayerBit(AnatomicalLayer::Pancreas) |
                   anatomicalLayerBit(AnatomicalLayer::SmallIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa);
        case CharacterVisualizationMode::DigestivePeritoneumMesentery:
            return anatomicalLayerBit(AnatomicalLayer::PeritoneumMesentery) |
                   anatomicalLayerBit(AnatomicalLayer::PeritoneumParietal);
        case CharacterVisualizationMode::DigestiveTractOnly:
            return anatomicalLayerBit(AnatomicalLayer::OralDigestive) |
                   anatomicalLayerBit(AnatomicalLayer::PharynxEsophagus) |
                   anatomicalLayerBit(AnatomicalLayer::Stomach) |
                   anatomicalLayerBit(AnatomicalLayer::SmallIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::LargeIntestine) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa) |
                   anatomicalLayerBit(AnatomicalLayer::TeethGums) |
                   anatomicalLayerBit(AnatomicalLayer::DentalEnamel) |
                   anatomicalLayerBit(AnatomicalLayer::DentalDentin) |
                   anatomicalLayerBit(AnatomicalLayer::DentalPulp) |
                   anatomicalLayerBit(AnatomicalLayer::DentalCementum) |
                   anatomicalLayerBit(AnatomicalLayer::DentalLigament);
        case CharacterVisualizationMode::DigestiveAccessoryOrgans:
            return anatomicalLayerBit(AnatomicalLayer::SalivaryGlands) |
                   anatomicalLayerBit(AnatomicalLayer::Liver) |
                   anatomicalLayerBit(AnatomicalLayer::BiliaryTree) |
                   anatomicalLayerBit(AnatomicalLayer::Pancreas);
        case CharacterVisualizationMode::DigestiveInternalLumens:
            return anatomicalLayerBit(AnatomicalLayer::DigestiveMucosa) |
                   anatomicalLayerBit(AnatomicalLayer::DigestiveFlow);
        case CharacterVisualizationMode::PelvicGirdle:
        case CharacterVisualizationMode::PelvicLeftHipBone:
        case CharacterVisualizationMode::PelvicRightHipBone:
        case CharacterVisualizationMode::PelvicIlium:
        case CharacterVisualizationMode::PelvicIschium:
        case CharacterVisualizationMode::PelvicPubis:
        case CharacterVisualizationMode::PelvicAcetabula:
        case CharacterVisualizationMode::PelvicObturatorForamina:
        case CharacterVisualizationMode::PelvicInlet:
        case CharacterVisualizationMode::PelvicOutlet:
        case CharacterVisualizationMode::PelvicCrossSection:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::SacroiliacJoints:
        case CharacterVisualizationMode::PubicSymphysis:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::PelvicLigaments:
            return anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::PelvicFloor:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::ShoulderGirdleComplete:
        case CharacterVisualizationMode::ShoulderLeft:
        case CharacterVisualizationMode::ShoulderRight:
        case CharacterVisualizationMode::Clavicles:
        case CharacterVisualizationMode::Scapulae:
        case CharacterVisualizationMode::ScapularAnterior:
        case CharacterVisualizationMode::ScapularPosterior:
        case CharacterVisualizationMode::ScapularSpine:
        case CharacterVisualizationMode::Acromion:
        case CharacterVisualizationMode::Coracoid:
        case CharacterVisualizationMode::Glenoid:
        case CharacterVisualizationMode::Scapulothoracic:
        case CharacterVisualizationMode::ShoulderLandmarks:
        case CharacterVisualizationMode::ShoulderLodComparison:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::SternoclavicularJoints:
        case CharacterVisualizationMode::AcromioclavicularJoints:
        case CharacterVisualizationMode::GlenohumeralJoints:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::CoracoclavicularLigaments:
        case CharacterVisualizationMode::GlenohumeralLigaments:
            return anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::ShoulderRotatorCuff:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::UpperLimbsComplete:
        case CharacterVisualizationMode::UpperLimbLeft:
        case CharacterVisualizationMode::UpperLimbRight:
        case CharacterVisualizationMode::Humeri:
        case CharacterVisualizationMode::RadiusUlna:
        case CharacterVisualizationMode::ElbowJoints:
        case CharacterVisualizationMode::RadioulnarJoints:
        case CharacterVisualizationMode::Carpals:
        case CharacterVisualizationMode::WristJoints:
        case CharacterVisualizationMode::Metacarpals:
        case CharacterVisualizationMode::Phalanges:
        case CharacterVisualizationMode::Thumb:
        case CharacterVisualizationMode::FingerJoints:
        case CharacterVisualizationMode::UpperLimbLandmarks:
        case CharacterVisualizationMode::UpperLimbArticulation:
        case CharacterVisualizationMode::UpperLimbLodComparison:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::ForearmFlexors:
        case CharacterVisualizationMode::ForearmExtensors:
        case CharacterVisualizationMode::IntrinsicHandMuscles:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon);
        case CharacterVisualizationMode::HandTendonsRetinacula:
        case CharacterVisualizationMode::UpperLimbLigamentsFascia:
            return anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial);
        case CharacterVisualizationMode::CarpalTunnel:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep);
        case CharacterVisualizationMode::LowerLimbsComplete:
        case CharacterVisualizationMode::LowerLimbLeft:
        case CharacterVisualizationMode::LowerLimbRight:
        case CharacterVisualizationMode::Femora:
        case CharacterVisualizationMode::PatellaeKnees:
        case CharacterVisualizationMode::TibiaeFibulae:
        case CharacterVisualizationMode::AnkleJoints:
        case CharacterVisualizationMode::TarsalBones:
        case CharacterVisualizationMode::Metatarsals:
        case CharacterVisualizationMode::PhalangesToes:
        case CharacterVisualizationMode::HipJoints:
        case CharacterVisualizationMode::KneeJoints:
        case CharacterVisualizationMode::AnkleArticulation:
        case CharacterVisualizationMode::LowerLimbLodComparison:
        case CharacterVisualizationMode::LowerLimbCrossSection:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::FootArches:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep);
        case CharacterVisualizationMode::FootPlantar:
        case CharacterVisualizationMode::FootDorsal:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep);
        case CharacterVisualizationMode::LowerLimbLigamentsFascia:
            return anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial);
        case CharacterVisualizationMode::LowerLimbMuscleAttachments:
            return anatomicalLayerBit(AnatomicalLayer::Bone) |
                   anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon);
        case CharacterVisualizationMode::LowerLimbTendons:
            return anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep);
        case CharacterVisualizationMode::Count: break;
    }
    return kSurfaceMask;
}

bool characterVisualizationBoneAllowed(CharacterVisualizationMode mode,
                                       uint32_t boneId) {
    if (characterVisualizationIsShoulderMode(mode)) return true;
    if (characterVisualizationIsUpperLimbMode(mode)) return true;
    if (characterVisualizationIsLowerLimbMode(mode)) return true;
    const auto bone = static_cast<CharacterBoneId>(boneId);
    switch (mode) {
        case CharacterVisualizationMode::Skull:
        case CharacterVisualizationMode::SkullAndBrain:
            return bone == CharacterBoneId::Skull ||
                   bone == CharacterBoneId::Mandible ||
                   (bone >= CharacterBoneId::Frontal &&
                    bone <= CharacterBoneId::RightStapes) ||
                   bone == CharacterBoneId::Hyoid;
        case CharacterVisualizationMode::Spine:
            return bone == CharacterBoneId::Spine ||
                   (bone >= CharacterBoneId::Cervical1 &&
                    bone <= CharacterBoneId::Thoracic3) ||
                   (bone >= CharacterBoneId::Coccyx &&
                    bone <= CharacterBoneId::Lumbar5) ||
                   bone == CharacterBoneId::Lumbar1 ||
                   bone == CharacterBoneId::Lumbar2 ||
                   bone == CharacterBoneId::Lumbar3 ||
                   bone == CharacterBoneId::Sacrum;
        case CharacterVisualizationMode::RibCage:
            return bone == CharacterBoneId::Sternum ||
                   bone == CharacterBoneId::LeftRibsUpper ||
                   bone == CharacterBoneId::LeftRibsLower ||
                   bone == CharacterBoneId::RightRibsUpper ||
                   bone == CharacterBoneId::RightRibsLower ||
                   (bone >= CharacterBoneId::LeftRib1 &&
                    bone <= CharacterBoneId::RightRib12);
        case CharacterVisualizationMode::ShoulderGirdle:
            return bone == CharacterBoneId::LeftClavicle ||
                   bone == CharacterBoneId::RightClavicle ||
                   bone == CharacterBoneId::LeftScapula ||
                   bone == CharacterBoneId::RightScapula ||
                   bone == CharacterBoneId::LeftHumerus ||
                   bone == CharacterBoneId::RightHumerus ||
                   bone == CharacterBoneId::Sternum;
        case CharacterVisualizationMode::Pelvis:
            return bone == CharacterBoneId::Pelvis ||
                   bone == CharacterBoneId::Sacrum ||
                   bone == CharacterBoneId::Coccyx ||
                   bone == CharacterBoneId::LeftIlium ||
                   bone == CharacterBoneId::RightIlium ||
                   bone == CharacterBoneId::LeftIschium ||
                   bone == CharacterBoneId::RightIschium ||
                   bone == CharacterBoneId::LeftPubis ||
                   bone == CharacterBoneId::RightPubis ||
                   bone == CharacterBoneId::LeftFemur ||
                   bone == CharacterBoneId::RightFemur;
        case CharacterVisualizationMode::VertebralColumn:
        case CharacterVisualizationMode::VertebralForamina:
        case CharacterVisualizationMode::VertebralCanal:
        case CharacterVisualizationMode::FacetJoints:
        case CharacterVisualizationMode::SpinalLigaments:
        case CharacterVisualizationMode::VertebralCrossSection:
            return bone == CharacterBoneId::Spine ||
                   characterBoneIsVertebra(bone);
        case CharacterVisualizationMode::VertebralCervical:
            return (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::Cervical1) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::Cervical3)) ||
                   (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::Cervical4) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::Cervical7));
        case CharacterVisualizationMode::VertebralThoracic:
            return (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::Thoracic1) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::Thoracic3)) ||
                   (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::Thoracic4) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::Thoracic12));
        case CharacterVisualizationMode::VertebralLumbar:
            return (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::Lumbar1) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::Lumbar3)) ||
                   (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::Lumbar4) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::Lumbar5));
        case CharacterVisualizationMode::VertebralSacrumCoccyx:
            return bone == CharacterBoneId::Sacrum ||
                   bone == CharacterBoneId::Coccyx;
        case CharacterVisualizationMode::VertebralDiscs:
            return characterBoneIsVertebra(bone) &&
                   bone != CharacterBoneId::Coccyx;
        case CharacterVisualizationMode::VertebralContext:
            return bone == CharacterBoneId::Spine ||
                   characterBoneIsVertebra(bone) ||
                   bone == CharacterBoneId::Sternum ||
                   bone == CharacterBoneId::LeftRibsUpper ||
                   bone == CharacterBoneId::LeftRibsLower ||
                   bone == CharacterBoneId::RightRibsUpper ||
                   bone == CharacterBoneId::RightRibsLower ||
                   (static_cast<uint32_t>(bone) >=
                        static_cast<uint32_t>(CharacterBoneId::LeftRib1) &&
                    static_cast<uint32_t>(bone) <=
                        static_cast<uint32_t>(CharacterBoneId::RightRib12)) ||
                   bone == CharacterBoneId::Pelvis ||
                   bone == CharacterBoneId::LeftIlium ||
                   bone == CharacterBoneId::RightIlium ||
                   bone == CharacterBoneId::LeftIschium ||
                   bone == CharacterBoneId::RightIschium ||
                   bone == CharacterBoneId::LeftPubis ||
                   bone == CharacterBoneId::RightPubis;
        case CharacterVisualizationMode::ThoracicCage:
        case CharacterVisualizationMode::ThoracicCrossSection:
            return characterBoneIsThoracicCageBone(bone);
        case CharacterVisualizationMode::ThoracicRibs:
            return characterBoneIsRib(bone);
        case CharacterVisualizationMode::ThoracicTrueRibs:
            return characterBoneIsTrueRib(bone);
        case CharacterVisualizationMode::ThoracicFalseRibs:
            return characterBoneIsFalseRib(bone);
        case CharacterVisualizationMode::ThoracicFloatingRibs:
            return characterBoneIsFloatingRib(bone);
        case CharacterVisualizationMode::CostalCartilages:
            return characterBoneIsRib(bone);
        case CharacterVisualizationMode::Sternum:
            return bone == CharacterBoneId::Sternum;
        case CharacterVisualizationMode::ThoracicArticulations:
        case CharacterVisualizationMode::ThoracicLigaments:
            return characterBoneIsThoracicCageBone(bone) ||
                   characterBoneIsThoracicVertebra(bone);
        case CharacterVisualizationMode::ThoracicContext:
            return characterBoneIsThoracicCageBone(bone) ||
                   characterBoneIsThoracicVertebra(bone) ||
                   bone == CharacterBoneId::Chest ||
                   bone == CharacterBoneId::LeftClavicle ||
                   bone == CharacterBoneId::RightClavicle ||
                   bone == CharacterBoneId::LeftScapula ||
                   bone == CharacterBoneId::RightScapula;
        case CharacterVisualizationMode::PelvicGirdle:
        case CharacterVisualizationMode::PelvicInlet:
        case CharacterVisualizationMode::PelvicOutlet:
        case CharacterVisualizationMode::PelvicCrossSection:
            return characterBoneIsPelvicGirdleBone(bone) ||
                   bone == CharacterBoneId::Sacrum ||
                   bone == CharacterBoneId::Coccyx;
        case CharacterVisualizationMode::PelvicLeftHipBone:
            return characterHipBoneSide(bone) > 0;
        case CharacterVisualizationMode::PelvicRightHipBone:
            return characterHipBoneSide(bone) < 0;
        case CharacterVisualizationMode::PelvicIlium:
            return characterBoneIsIlium(bone);
        case CharacterVisualizationMode::PelvicIschium:
            return characterBoneIsIschium(bone);
        case CharacterVisualizationMode::PelvicPubis:
            return characterBoneIsPubis(bone);
        case CharacterVisualizationMode::PelvicAcetabula:
            return characterBoneIsHipBone(bone);
        case CharacterVisualizationMode::PelvicObturatorForamina:
            return characterBoneIsIschium(bone) ||
                   characterBoneIsPubis(bone);
        case CharacterVisualizationMode::SacroiliacJoints:
            return characterBoneIsIlium(bone) ||
                   bone == CharacterBoneId::Sacrum ||
                   bone == CharacterBoneId::Coccyx;
        case CharacterVisualizationMode::PubicSymphysis:
            return characterBoneIsPubis(bone) ||
                   bone == CharacterBoneId::Pelvis;
        case CharacterVisualizationMode::PelvicLigaments:
        case CharacterVisualizationMode::PelvicFloor:
            return true;
        default:
            return true;
    }
}

bool characterVisualizationIsVertebralMode(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::VertebralColumn:
        case CharacterVisualizationMode::VertebralCervical:
        case CharacterVisualizationMode::VertebralThoracic:
        case CharacterVisualizationMode::VertebralLumbar:
        case CharacterVisualizationMode::VertebralSacrumCoccyx:
        case CharacterVisualizationMode::VertebralDiscs:
        case CharacterVisualizationMode::VertebralForamina:
        case CharacterVisualizationMode::VertebralCanal:
        case CharacterVisualizationMode::FacetJoints:
        case CharacterVisualizationMode::SpinalLigaments:
        case CharacterVisualizationMode::VertebralCrossSection:
        case CharacterVisualizationMode::VertebralContext:
            return true;
        default:
            return false;
    }
}

bool characterVisualizationIsThoracicMode(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::ThoracicCage:
        case CharacterVisualizationMode::ThoracicRibs:
        case CharacterVisualizationMode::ThoracicTrueRibs:
        case CharacterVisualizationMode::ThoracicFalseRibs:
        case CharacterVisualizationMode::ThoracicFloatingRibs:
        case CharacterVisualizationMode::CostalCartilages:
        case CharacterVisualizationMode::Sternum:
        case CharacterVisualizationMode::ThoracicArticulations:
        case CharacterVisualizationMode::ThoracicLigaments:
        case CharacterVisualizationMode::ThoracicCrossSection:
        case CharacterVisualizationMode::ThoracicContext:
            return true;
        default:
            return false;
    }
}

uint32_t characterVisualizationSkinInspectionMode(
    CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::SkinAlbedo: return 1u;
        case CharacterVisualizationMode::SkinPores: return 2u;
        case CharacterVisualizationMode::SkinNormals: return 3u;
        case CharacterVisualizationMode::SkinRoughness: return 4u;
        case CharacterVisualizationMode::SkinPigmentation: return 5u;
        case CharacterVisualizationMode::SkinSss: return 6u;
        case CharacterVisualizationMode::SkinRegions: return 7u;
        case CharacterVisualizationMode::SkinEumelanin: return 8u;
        case CharacterVisualizationMode::SkinPheomelanin: return 9u;
        case CharacterVisualizationMode::SkinBlood: return 10u;
        case CharacterVisualizationMode::SkinCarotenoid: return 11u;
        default: return 0u;
    }
}

uint32_t characterVisualizationHairInspectionMode(
    CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::HairDensity: return 1u;
        case CharacterVisualizationMode::HairDirection: return 2u;
        case CharacterVisualizationMode::HairRoots: return 3u;
        case CharacterVisualizationMode::HairPigment: return 4u;
        case CharacterVisualizationMode::HairlineCoverage: return 5u;
        case CharacterVisualizationMode::HairLod: return 6u;
        default: return 0u;
    }
}

bool characterVisualizationIsShoulderMode(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::ShoulderGirdleComplete:
        case CharacterVisualizationMode::ShoulderLeft:
        case CharacterVisualizationMode::ShoulderRight:
        case CharacterVisualizationMode::Clavicles:
        case CharacterVisualizationMode::Scapulae:
        case CharacterVisualizationMode::ScapularAnterior:
        case CharacterVisualizationMode::ScapularPosterior:
        case CharacterVisualizationMode::ScapularSpine:
        case CharacterVisualizationMode::Acromion:
        case CharacterVisualizationMode::Coracoid:
        case CharacterVisualizationMode::Glenoid:
        case CharacterVisualizationMode::SternoclavicularJoints:
        case CharacterVisualizationMode::AcromioclavicularJoints:
        case CharacterVisualizationMode::GlenohumeralJoints:
        case CharacterVisualizationMode::CoracoclavicularLigaments:
        case CharacterVisualizationMode::GlenohumeralLigaments:
        case CharacterVisualizationMode::ShoulderRotatorCuff:
        case CharacterVisualizationMode::Scapulothoracic:
        case CharacterVisualizationMode::ShoulderLandmarks:
        case CharacterVisualizationMode::ShoulderLodComparison:
            return true;
        default:
            return false;
    }
}

bool characterVisualizationIsPelvicMode(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::PelvicGirdle:
        case CharacterVisualizationMode::PelvicLeftHipBone:
        case CharacterVisualizationMode::PelvicRightHipBone:
        case CharacterVisualizationMode::PelvicIlium:
        case CharacterVisualizationMode::PelvicIschium:
        case CharacterVisualizationMode::PelvicPubis:
        case CharacterVisualizationMode::PelvicAcetabula:
        case CharacterVisualizationMode::PelvicObturatorForamina:
        case CharacterVisualizationMode::SacroiliacJoints:
        case CharacterVisualizationMode::PubicSymphysis:
        case CharacterVisualizationMode::PelvicLigaments:
        case CharacterVisualizationMode::PelvicFloor:
        case CharacterVisualizationMode::PelvicInlet:
        case CharacterVisualizationMode::PelvicOutlet:
        case CharacterVisualizationMode::PelvicCrossSection:
            return true;
        default:
            return false;
    }
}

bool characterVisualizationIsUpperLimbMode(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::UpperLimbsComplete:
        case CharacterVisualizationMode::UpperLimbLeft:
        case CharacterVisualizationMode::UpperLimbRight:
        case CharacterVisualizationMode::Humeri:
        case CharacterVisualizationMode::RadiusUlna:
        case CharacterVisualizationMode::ElbowJoints:
        case CharacterVisualizationMode::RadioulnarJoints:
        case CharacterVisualizationMode::Carpals:
        case CharacterVisualizationMode::WristJoints:
        case CharacterVisualizationMode::Metacarpals:
        case CharacterVisualizationMode::Phalanges:
        case CharacterVisualizationMode::Thumb:
        case CharacterVisualizationMode::FingerJoints:
        case CharacterVisualizationMode::ForearmFlexors:
        case CharacterVisualizationMode::ForearmExtensors:
        case CharacterVisualizationMode::IntrinsicHandMuscles:
        case CharacterVisualizationMode::HandTendonsRetinacula:
        case CharacterVisualizationMode::CarpalTunnel:
        case CharacterVisualizationMode::UpperLimbLigamentsFascia:
        case CharacterVisualizationMode::UpperLimbLandmarks:
        case CharacterVisualizationMode::UpperLimbArticulation:
        case CharacterVisualizationMode::UpperLimbLodComparison:
            return true;
        default:
            return false;
    }
}

bool characterVisualizationIsLowerLimbMode(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::LowerLimbsComplete:
        case CharacterVisualizationMode::LowerLimbLeft:
        case CharacterVisualizationMode::LowerLimbRight:
        case CharacterVisualizationMode::Femora:
        case CharacterVisualizationMode::PatellaeKnees:
        case CharacterVisualizationMode::TibiaeFibulae:
        case CharacterVisualizationMode::AnkleJoints:
        case CharacterVisualizationMode::TarsalBones:
        case CharacterVisualizationMode::Metatarsals:
        case CharacterVisualizationMode::PhalangesToes:
        case CharacterVisualizationMode::HipJoints:
        case CharacterVisualizationMode::KneeJoints:
        case CharacterVisualizationMode::AnkleArticulation:
        case CharacterVisualizationMode::FootArches:
        case CharacterVisualizationMode::FootPlantar:
        case CharacterVisualizationMode::FootDorsal:
        case CharacterVisualizationMode::LowerLimbLigamentsFascia:
        case CharacterVisualizationMode::LowerLimbMuscleAttachments:
        case CharacterVisualizationMode::LowerLimbTendons:
        case CharacterVisualizationMode::LowerLimbLodComparison:
        case CharacterVisualizationMode::LowerLimbCrossSection:
            return true;
        default:
            return false;
    }
}
