#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"

class CharacterSkeleton;
class CharacterAnatomyProfile;

// Rest-space anatomical landmarks shared by the Task 04 analytical shoulder
// girdle geometry builder, the connective-tissue catalogue and the shoulder
// articulation helpers. All positions are in the calibrated character rest
// space (+x anatomical left, +y superior, +z anterior, metres). The layout is
// deterministic and profile-aware (stature, robusticity, shoulder breadth,
// clavicle length, bounded asymmetry and deterministic variation seed), and it
// consumes the authoritative Task 06 manubrium/first-rib reference layout and
// the existing (unchanged) humeral-head centre/radius from the skeleton.
class CharacterShoulderGirdleLandmarks {
public:
    struct Frame {
        glm::vec3 center{0.0f};
        glm::vec3 x{1.0f, 0.0f, 0.0f};
        glm::vec3 y{0.0f, 1.0f, 0.0f};
        glm::vec3 z{0.0f, 0.0f, 1.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct Side {
        bool left = true;
        int side = 1;
        float sx = 1.0f;
        CharacterBoneId clavicle = CharacterBoneId::LeftClavicle;
        CharacterBoneId scapula = CharacterBoneId::LeftScapula;

        // ── Clavicle ────────────────────────────────────────────────────
        glm::vec3 sternalEnd{0.0f};      // centre of medial (sternal) extremity
        glm::vec3 sternalFacet{0.0f};    // medial articular surface centre
        glm::vec3 acromialEnd{0.0f};     // centre of lateral (acromial) extremity
        glm::vec3 acromialFacet{0.0f};   // lateral articular surface centre
        std::array<glm::vec3, 7> clavicleShaft{};
        std::array<float, 7> clavicleWidth{};
        std::array<float, 7> clavicleThickness{};
        glm::vec3 clavicleMidShaft{0.0f};
        glm::vec3 medialThirdMid{0.0f};
        glm::vec3 lateralThirdMid{0.0f};
        glm::vec3 superiorSurfaceMid{0.0f};
        glm::vec3 inferiorSurfaceMid{0.0f};
        glm::vec3 conoidTubercle{0.0f};
        glm::vec3 trapezoidLineStart{0.0f};
        glm::vec3 trapezoidLineMid{0.0f};
        glm::vec3 trapezoidLineEnd{0.0f};
        glm::vec3 subclavianGrooveStart{0.0f};
        glm::vec3 subclavianGrooveCenter{0.0f};
        glm::vec3 subclavianGrooveEnd{0.0f};
        glm::vec3 costoclavicularImpression{0.0f};
        float clavicleArcLength = 0.0f;
        float clavicleSagitta = 0.0f;

        // Sternoclavicular joint.
        glm::vec3 scJointCenter{0.0f};
        glm::vec3 scManubriumFacet{0.0f};
        glm::vec3 scDiscCenter{0.0f};
        glm::vec3 scCostalTubercle{0.0f};
        glm::vec3 firstRibShaftContact{0.0f};
        glm::vec3 firstRibCartilageContact{0.0f};

        // ── Scapula ─────────────────────────────────────────────────────
        glm::vec3 superiorAngle{0.0f};
        glm::vec3 inferiorAngle{0.0f};
        glm::vec3 medialBorderSuperior{0.0f};
        glm::vec3 medialBorderMid{0.0f};
        glm::vec3 medialBorderInferior{0.0f};
        glm::vec3 lateralBorderSuperior{0.0f};
        glm::vec3 lateralBorderMid{0.0f};
        glm::vec3 lateralBorderInferior{0.0f};
        glm::vec3 superiorBorderMedial{0.0f};
        glm::vec3 superiorBorderMid{0.0f};
        glm::vec3 superiorBorderLateral{0.0f};
        glm::vec3 suprascapularNotch{0.0f};
        glm::vec3 spinoglenoidNotch{0.0f};
        std::array<glm::vec3, 6> bodyStations{};
        std::array<float, 6> bodyWidth{};
        std::array<float, 6> bodyThickness{};
        glm::vec3 scapularBodyCenter{0.0f};
        glm::vec3 subscapularFossaCenter{0.0f};
        glm::vec3 supraspinousFossaCenter{0.0f};
        glm::vec3 infraspinousFossaCenter{0.0f};
        glm::vec3 anteriorSurfaceCenter{0.0f};
        glm::vec3 posteriorSurfaceCenter{0.0f};
        glm::vec3 scapulaAnteriorNormal{0.0f, 0.0f, 1.0f};
        glm::vec3 scapulaPosteriorNormal{0.0f, 0.0f, -1.0f};

        // Spine and acromion.
        glm::vec3 spineMedialRoot{0.0f};
        glm::vec3 spineMid{0.0f};
        glm::vec3 spineLateralRoot{0.0f};
        glm::vec3 acromialAngle{0.0f};
        glm::vec3 acromionBase{0.0f};
        glm::vec3 acromionCenter{0.0f};
        glm::vec3 acromionTip{0.0f};
        glm::vec3 acromionFacet{0.0f};
        std::array<glm::vec3, 5> acromionStations{};
        std::array<float, 5> acromionWidth{};
        std::array<float, 5> acromionThickness{};

        // Coracoid process.
        glm::vec3 coracoidBase{0.0f};
        glm::vec3 coracoidBend{0.0f};
        glm::vec3 coracoidTip{0.0f};
        glm::vec3 coracoidConoidAttachment{0.0f};
        glm::vec3 coracoidTrapezoidAttachment{0.0f};
        glm::vec3 coracoidCoracoacromialAttachment{0.0f};

        // Acromioclavicular joint.
        glm::vec3 acJointCenter{0.0f};
        glm::vec3 acDiscCenter{0.0f};

        // Glenoid / glenohumeral joint (humeral head is authoritative).
        glm::vec3 humeralHeadCenter{0.0f};
        float humeralHeadRadius = 0.0215f;
        glm::vec3 glenoidNormal{0.0f, 0.0f, 1.0f};
        glm::vec3 glenoidUp{0.0f, 1.0f, 0.0f};
        glm::vec3 glenoidSide{1.0f, 0.0f, 0.0f};
        glm::quat glenoidRotation{1.0f, 0.0f, 0.0f, 0.0f};
        Frame glenoidFrame;
        glm::vec3 glenoidOuterCenter{0.0f};
        glm::vec3 glenoidOuterRadii{0.030f, 0.036f, 0.032f};
        glm::vec3 glenoidCutRadii{0.0245f, 0.0270f, 0.0255f};
        glm::vec3 glenoidCenter{0.0f};       // articular surface centre
        glm::vec3 glenoidSocketCenter{0.0f}; // humeral-head centred socket centre
        glm::vec3 glenoidNeck{0.0f};
        glm::vec3 glenoidSuperiorRim{0.0f};
        glm::vec3 glenoidInferiorRim{0.0f};
        glm::vec3 glenoidAnteriorRim{0.0f};
        glm::vec3 glenoidPosteriorRim{0.0f};
        glm::vec3 supraglenoidTubercle{0.0f};
        glm::vec3 infraglenoidTubercle{0.0f};
        glm::vec3 ghJointCenter{0.0f};
        float glenoidDepth = 0.0f;
        float ghJointGap = 0.0f;

        // Scapulothoracic gliding relationship (no synovial connection).
        glm::vec3 scapulothoracicContactPoint{0.0f};
        glm::vec3 scapulothoracicThoracicPoint{0.0f};
        float scapulothoracicGap = 0.0f;

        // Muscle/ligament attachment landmarks.
        glm::vec3 trapeziusInsertion{0.0f};
        glm::vec3 levatorScapulaeInsertion{0.0f};
        glm::vec3 rhomboidMinorInsertion{0.0f};
        glm::vec3 rhomboidMajorInsertion{0.0f};
        glm::vec3 serratusAnteriorInsertionSuperior{0.0f};
        glm::vec3 serratusAnteriorInsertionMid{0.0f};
        glm::vec3 serratusAnteriorInsertionInferior{0.0f};
        glm::vec3 pectoralisMinorInsertion{0.0f};
        glm::vec3 deltoidClavicleOrigin{0.0f};
        glm::vec3 deltoidAcromionOrigin{0.0f};
        glm::vec3 supraspinatusOrigin{0.0f};
        glm::vec3 infraspinatusOrigin{0.0f};
        glm::vec3 teresMinorOrigin{0.0f};
        glm::vec3 subscapularisOrigin{0.0f};
        glm::vec3 teresMajorOrigin{0.0f};
        glm::vec3 pectoralisMajorClavicleOrigin{0.0f};
        glm::vec3 pectoralisMinorOrigin{0.0f};
        glm::vec3 serratusAnteriorOrigin{0.0f};
        glm::vec3 deltoidSpineOrigin{0.0f};
        glm::vec3 bicepsLongHeadOrigin{0.0f};
        glm::vec3 bicepsShortHeadOrigin{0.0f};
        glm::vec3 coracobrachialisOrigin{0.0f};
        glm::vec3 tricepsLongHeadOrigin{0.0f};
        // Humeral attachment footprints (the humerus itself is unchanged).
        glm::vec3 greaterTubercle{0.0f};
        glm::vec3 lesserTubercle{0.0f};
        glm::vec3 deltoidTuberosity{0.0f};
        glm::vec3 deltoidInsertion{0.0f};
        glm::vec3 supraspinatusInsertion{0.0f};
        glm::vec3 infraspinatusInsertion{0.0f};
        glm::vec3 teresMinorInsertion{0.0f};
        glm::vec3 subscapularisInsertion{0.0f};
        glm::vec3 teresMajorInsertion{0.0f};
        glm::vec3 pectoralisMajorInsertion{0.0f};
        glm::vec3 latissimusDorsiInsertion{0.0f};
        glm::vec3 coracobrachialisInsertion{0.0f};
    };

    struct Layout {
        float stature = 1.75f;
        float base = 1.0f;
        float robust = 1.0f;
        float scale = 1.0f;
        float shoulderW = 1.0f;
        float clavL = 1.0f;
        float asymmetry = 0.0f;
        uint32_t variationSeed = 1u;
        glm::vec3 sternumRest{0.0f};
        float manubriumTop = 0.0f;
        float manubriumBottom = 0.0f;
        float manubriumHalfW = 0.0f;
        float sternumZ = 0.0f;
        float depthScale = 1.0f;
        glm::vec3 suprasternalNotch{0.0f};
        glm::vec3 scJointLeft{0.0f};
        std::array<Side, 2> sides{};
    };

    static Layout build(const CharacterSkeleton& skeleton,
                        const CharacterAnatomyProfile& profile);
    static glm::vec3 mirrorX(const glm::vec3& p) {
        return glm::vec3(-p.x, p.y, p.z);
    }
    // Query API: resolve a stable landmark key (e.g. "left.acromion",
    // "right.sc_joint", "suprasternal_notch") to a rest-space point.
    static bool landmarkPoint(const Layout& layout, const char* key,
                              glm::vec3& out);
    static std::vector<std::string> landmarkKeys();
};
