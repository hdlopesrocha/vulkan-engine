#include "src/geometry/character/CharacterShoulderInspectionFilter.hpp"

#include <string>
#include <unordered_set>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterShoulderGirdleGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

bool isShoulderLigamentId(const std::string& id) {
    return id.find("shoulder_capsule") != std::string::npos ||
           id.find("acromioclavicular") != std::string::npos ||
           id.find("coracoclavicular") != std::string::npos ||
           id.find("coracoacromial") != std::string::npos ||
           id.find("coracohumeral") != std::string::npos ||
           id.find("glenohumeral") != std::string::npos ||
           id.find("sternoclavicular") != std::string::npos ||
           id.find("costoclavicular") != std::string::npos ||
           id.find("interclavicular") != std::string::npos ||
           id.find("superior_transverse_scapular") != std::string::npos;
}

bool isCoracoclavicularLigamentId(const std::string& id) {
    return id.find("coracoclavicular_conoid") != std::string::npos ||
           id.find("coracoclavicular_trapezoid") != std::string::npos;
}

bool isGlenohumeralLigamentId(const std::string& id) {
    return id.find("shoulder_capsule") != std::string::npos ||
           id.find("coracohumeral_ligament") != std::string::npos ||
           id.find("glenohumeral_superior_ligament") != std::string::npos ||
           id.find("glenohumeral_middle_ligament") != std::string::npos ||
           id.find("glenohumeral_inferior_ligament") != std::string::npos;
}

bool isScLigamentId(const std::string& id) {
    return id.find("sternoclavicular_anterior_ligament") != std::string::npos ||
           id.find("sternoclavicular_posterior_ligament") != std::string::npos ||
           id.find("costoclavicular_ligament") != std::string::npos ||
           id.find("interclavicular_ligament") != std::string::npos;
}

bool isAcLigamentId(const std::string& id) {
    return id.find("acromioclavicular_ligament") != std::string::npos ||
           id.find("acromioclavicular_inferior_ligament") != std::string::npos ||
           isCoracoclavicularLigamentId(id);
}

struct ShoulderSurfaceSets {
    std::unordered_set<uint32_t> allLigaments;
    std::unordered_set<uint32_t> coracoclavicular;
    std::unordered_set<uint32_t> glenohumeral;
    std::unordered_set<uint32_t> scLigaments;
    std::unordered_set<uint32_t> acLigaments;
    std::unordered_set<uint32_t> rotatorCuff;
    ShoulderSurfaceSets() {
        const auto fascia = FasciaCatalogue::createDefaultHuman();
        for (size_t i = 0; i < fascia.size(); ++i) {
            if (fascia[i].layer != AnatomicalLayer::LigamentCapsule) continue;
            if (!isShoulderLigamentId(fascia[i].id)) continue;
            const uint32_t group = CharacterSurfaceGroupId::ligament(
                static_cast<uint32_t>(i));
            allLigaments.insert(group);
            if (isCoracoclavicularLigamentId(fascia[i].id))
                coracoclavicular.insert(group);
            if (isGlenohumeralLigamentId(fascia[i].id))
                glenohumeral.insert(group);
            if (isScLigamentId(fascia[i].id))
                scLigaments.insert(group);
            if (isAcLigamentId(fascia[i].id))
                acLigaments.insert(group);
        }
        const auto muscles = MuscleCatalogue::createDefaultHuman();
        for (size_t i = 0; i < muscles.size(); ++i) {
            const std::string& id = muscles[i].id;
            if (id.find("muscle.supraspinatus.") != std::string::npos ||
                id.find("muscle.infraspinatus.") != std::string::npos ||
                id.find("muscle.subscapularis.") != std::string::npos ||
                id.find("muscle.teres_minor.") != std::string::npos) {
                rotatorCuff.insert(CharacterSurfaceGroupId::muscle(
                    static_cast<uint32_t>(i)));
            }
        }
    }
};

const ShoulderSurfaceSets& shoulderSurfaceSets() {
    static const ShoulderSurfaceSets sets;
    return sets;
}

bool isGlenoidPart(const CharacterPrimitive& p) {
    switch (static_cast<ShoulderPart>(p.surfaceSubId)) {
        case ShoulderPart::GlenoidOuter:
        case ShoulderPart::GlenoidCut:
        case ShoulderPart::GlenoidRim:
        case ShoulderPart::GlenoidTubercle:
        case ShoulderPart::GlenoidNeck:
        case ShoulderPart::GlenoidCartilage:
        case ShoulderPart::GlenoidLabrum:
            return true;
        default:
            return false;
    }
}

}  // namespace

bool characterShoulderPrimitiveAllowed(CharacterVisualizationMode mode,
                                       const CharacterPrimitive& primitive) {
    if (!characterVisualizationIsShoulderMode(mode)) return true;
    const auto& sets = shoulderSurfaceSets();
    const bool boneLayer = primitive.layer == AnatomicalLayer::Bone;
    const bool ligLayer = primitive.layer == AnatomicalLayer::LigamentCapsule;
    const bool muscleLayer = primitive.layer == AnatomicalLayer::Muscle;
    const CharacterBoneId bone = primitive.bone;
    const bool shoulderBone = characterBoneIsShoulderGirdleBone(bone);
    const bool clavicle = characterBoneIsClavicle(bone);
    const bool scapula = characterBoneIsScapula(bone);
    const int side = characterShoulderBoneSide(bone);
    const bool isHumerus = bone == CharacterBoneId::LeftHumerus ||
                           bone == CharacterBoneId::RightHumerus;
    const bool isAxialContext =
        bone == CharacterBoneId::Sternum ||
        bone == CharacterBoneId::LeftRib1 ||
        bone == CharacterBoneId::RightRib1 ||
        bone == CharacterBoneId::LeftRib2 ||
        bone == CharacterBoneId::RightRib2;
    const bool allLig = ligLayer &&
        sets.allLigaments.count(primitive.surfaceGroup) != 0;
    const bool ccLig = ligLayer &&
        sets.coracoclavicular.count(primitive.surfaceGroup) != 0;
    const bool ghLig = ligLayer &&
        sets.glenohumeral.count(primitive.surfaceGroup) != 0;
    const bool scLig = ligLayer &&
        sets.scLigaments.count(primitive.surfaceGroup) != 0;
    const bool acLig = ligLayer &&
        sets.acLigaments.count(primitive.surfaceGroup) != 0;
    const bool rcMuscle = muscleLayer &&
        sets.rotatorCuff.count(primitive.surfaceGroup) != 0;
    const auto part = static_cast<ShoulderPart>(primitive.surfaceSubId);
    const bool spinePart = part == ShoulderPart::ScapularSpine ||
                           part == ShoulderPart::Acromion;
    switch (mode) {
        case CharacterVisualizationMode::ShoulderGirdleComplete:
            return (boneLayer && (shoulderBone || isHumerus ||
                                  isAxialContext));
        case CharacterVisualizationMode::ShoulderLeft:
            return boneLayer && side > 0;
        case CharacterVisualizationMode::ShoulderRight:
            return boneLayer && side < 0;
        case CharacterVisualizationMode::Clavicles:
            return boneLayer && clavicle;
        case CharacterVisualizationMode::Scapulae:
            return boneLayer && scapula;
        case CharacterVisualizationMode::ScapularAnterior:
            return boneLayer && scapula &&
                   part != ShoulderPart::ScapularSpine &&
                   part != ShoulderPart::Acromion &&
                   part != ShoulderPart::InfraspinousFossaCut &&
                   part != ShoulderPart::SupraspinousFossaCut &&
                   !CharacterShoulderGirdleGeometry::isJointSoftTissuePart(
                       primitive);
        case CharacterVisualizationMode::ScapularPosterior:
            return boneLayer && scapula &&
                   part != ShoulderPart::SubscapularFossaCut &&
                   part != ShoulderPart::GlenoidCartilage &&
                   part != ShoulderPart::GlenoidLabrum;
        case CharacterVisualizationMode::ScapularSpine:
            return boneLayer && scapula && spinePart;
        case CharacterVisualizationMode::Acromion:
            return boneLayer && scapula &&
                   (part == ShoulderPart::Acromion ||
                    part == ShoulderPart::AcromioclavicularCartilage);
        case CharacterVisualizationMode::Coracoid:
            return boneLayer && scapula &&
                   CharacterShoulderGirdleGeometry::isCoracoidPart(primitive);
        case CharacterVisualizationMode::Glenoid:
            return (boneLayer && scapula && isGlenoidPart(primitive)) ||
                   (boneLayer && isHumerus);
        case CharacterVisualizationMode::SternoclavicularJoints:
            return (boneLayer &&
                    (clavicle || bone == CharacterBoneId::Sternum ||
                     bone == CharacterBoneId::LeftRib1 ||
                     bone == CharacterBoneId::RightRib1)) ||
                   scLig;
        case CharacterVisualizationMode::AcromioclavicularJoints:
            return (boneLayer &&
                    (clavicle ||
                     (scapula && (part == ShoulderPart::Acromion ||
                                  part == ShoulderPart::AcromioclavicularCartilage)))) ||
                   acLig;
        case CharacterVisualizationMode::GlenohumeralJoints:
            return (boneLayer &&
                    isHumerus) ||
                   (boneLayer && scapula && isGlenoidPart(primitive)) ||
                   ghLig;
        case CharacterVisualizationMode::CoracoclavicularLigaments:
            return ccLig;
        case CharacterVisualizationMode::GlenohumeralLigaments:
            return ghLig;
        case CharacterVisualizationMode::ShoulderRotatorCuff:
            return (boneLayer &&
                    (scapula || isHumerus)) || rcMuscle;
        case CharacterVisualizationMode::Scapulothoracic:
            return boneLayer &&
                   (scapula || characterBoneIsRib(bone) ||
                    characterBoneIsThoracicVertebra(bone) ||
                    bone == CharacterBoneId::Sternum ||
                    bone == CharacterBoneId::Chest);
        case CharacterVisualizationMode::ShoulderLandmarks:
            return boneLayer && (shoulderBone || isAxialContext);
        case CharacterVisualizationMode::ShoulderLodComparison:
            return boneLayer && shoulderBone;
        default:
            return true;
    }
    (void)allLig;
}
