#pragma once

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/HandParameters.hpp"

// Task 08 named, deterministic rest-space landmarks for the complete
// bilateral upper limbs and hands. All points are in the character rest space
// of the supplied morphology-calibrated CharacterSkeleton (metres, +X
// anatomical left, +Y superior, +Z anterior/palmar). Humeral head centre and
// radius are inherited from Task 04 CharacterShoulderGirdleLandmarks so the
// established glenohumeral relationship stays authoritative.
class CharacterUpperLimbLandmarks {
public:
    struct Digit {
        bool thumb = false;
        CharacterBoneId metacarpal = CharacterBoneId::Root;
        CharacterBoneId proximal = CharacterBoneId::Root;
        CharacterBoneId middle = CharacterBoneId::Root;
        CharacterBoneId distal = CharacterBoneId::Root;
        glm::vec3 cmc{0.0f};
        glm::vec3 mcp{0.0f};
        glm::vec3 pip{0.0f};       // thumb interphalangeal joint
        glm::vec3 dip{0.0f};       // thumb distal phalanx base / tip line
        glm::vec3 fingertip{0.0f};
        glm::vec3 axis{0.0f, -1.0f, 0.0f};
        glm::vec3 metacarpalBaseCenter{0.0f};
        glm::vec3 metacarpalShaftCenter{0.0f};
        glm::vec3 metacarpalHeadCenter{0.0f};
        glm::vec3 proximalBaseCenter{0.0f};
        glm::vec3 proximalHeadCenter{0.0f};
        glm::vec3 middleBaseCenter{0.0f};
        glm::vec3 middleHeadCenter{0.0f};
        glm::vec3 distalBaseCenter{0.0f};
        glm::vec3 distalHeadCenter{0.0f};
        float totalLength = 0.0f;
    };

    struct Side {
        bool left = true;
        int side = 1;       // +1 left, -1 right
        float sx = 1.0f;    // lateral direction sign (left +1, right -1)

        CharacterBoneId humerus = CharacterBoneId::LeftHumerus;
        CharacterBoneId radius = CharacterBoneId::LeftRadius;
        CharacterBoneId ulna = CharacterBoneId::LeftUlna;
        std::array<CharacterBoneId, 8> carpals{};
        std::array<CharacterBoneId, 5> metacarpals{};
        std::array<Digit, 5> digits{};

        // ── Humerus ─────────────────────────────────────────────────────
        glm::vec3 humeralHeadCenter{0.0f};
        float humeralHeadRadius = 0.0215f;
        glm::vec3 anatomicalNeck{0.0f};
        glm::vec3 surgicalNeck{0.0f};
        glm::vec3 greaterTubercle{0.0f};
        glm::vec3 lesserTubercle{0.0f};
        glm::vec3 intertubercularGroove{0.0f};
        glm::vec3 deltoidTuberosity{0.0f};
        glm::vec3 radialGroove{0.0f};
        glm::vec3 shaftTop{0.0f};
        glm::vec3 shaftMid{0.0f};
        glm::vec3 shaftDistal{0.0f};
        glm::vec3 medialSupracondylar{0.0f};
        glm::vec3 lateralSupracondylar{0.0f};
        glm::vec3 medialEpicondyle{0.0f};
        glm::vec3 lateralEpicondyle{0.0f};
        glm::vec3 capitulum{0.0f};
        glm::vec3 trochlea{0.0f};
        glm::vec3 trochlearGroove{0.0f};
        glm::vec3 coronoidFossa{0.0f};
        glm::vec3 radialFossa{0.0f};
        glm::vec3 olecranonFossa{0.0f};
        glm::vec3 elbowCenter{0.0f};
        glm::vec3 elbowAxis{1.0f, 0.0f, 0.0f};

        // ── Radius ──────────────────────────────────────────────────────
        glm::vec3 radialHead{0.0f};
        glm::vec3 radialFovea{0.0f};
        glm::vec3 radialCircumference{0.0f};
        glm::vec3 radialNeck{0.0f};
        glm::vec3 radialTuberosity{0.0f};
        std::array<glm::vec3, 5> radialShaft{};
        glm::vec3 radialInterosseousBorder{0.0f};
        glm::vec3 radialDistalExpansion{0.0f};
        glm::vec3 radialUlnarNotch{0.0f};
        glm::vec3 radialStyloid{0.0f};
        glm::vec3 radiocarpalSurface{0.0f};

        // ── Ulna ────────────────────────────────────────────────────────
        glm::vec3 ulnarOlecranon{0.0f};
        glm::vec3 ulnarProximalBody{0.0f};
        glm::vec3 ulnarTrochlearNotch{0.0f};
        glm::vec3 ulnarCoronoid{0.0f};
        glm::vec3 ulnarRadialNotch{0.0f};
        glm::vec3 ulnarTuberosity{0.0f};
        std::array<glm::vec3, 5> ulnarShaft{};
        glm::vec3 ulnarInterosseousBorder{0.0f};
        glm::vec3 ulnarDistalHead{0.0f};
        glm::vec3 ulnarStyloid{0.0f};
        glm::vec3 ulnarDistalRadioulnarSurface{0.0f};

        // ── Elbow / radioulnar joints ───────────────────────────────────
        glm::vec3 humeroulnarCenter{0.0f};
        glm::vec3 humeroradialCenter{0.0f};
        glm::vec3 proximalRadioulnarCenter{0.0f};
        glm::vec3 distalRadioulnarCenter{0.0f};
        float humeroulnarGap = 0.0012f;
        float humeroradialGap = 0.0012f;
        float proximalRadioulnarGap = 0.0010f;
        float distalRadioulnarGap = 0.0010f;

        // ── Carpus and wrist ────────────────────────────────────────────
        std::array<glm::vec3, 8> carpalCenters{}; // scaphoid..hamate
        glm::vec3 scaphoidTubercle{0.0f};
        glm::vec3 scaphoidWaist{0.0f};
        glm::vec3 lunateProximal{0.0f};
        glm::vec3 lunateDistal{0.0f};
        glm::vec3 triquetrumDistal{0.0f};
        glm::vec3 pisiformCenter{0.0f};
        glm::vec3 trapeziumSaddle{0.0f};
        glm::vec3 trapeziumRidge{0.0f};
        glm::vec3 trapezoidDistal{0.0f};
        glm::vec3 capitateHead{0.0f};
        glm::vec3 capitateBody{0.0f};
        glm::vec3 hamateHook{0.0f};
        glm::vec3 hamateBody{0.0f};
        glm::vec3 proximalCarpalRowCenter{0.0f};
        glm::vec3 distalCarpalRowCenter{0.0f};
        glm::vec3 wristCenter{0.0f};
        glm::vec3 radiocarpalJointCenter{0.0f};
        glm::vec3 midcarpalJointCenter{0.0f};
        glm::vec3 carpalTunnelCenter{0.0f};
        glm::vec3 flexorRetinaculumRadial{0.0f};
        glm::vec3 flexorRetinaculumUlnar{0.0f};
        glm::vec3 extensorRetinaculumRadial{0.0f};
        glm::vec3 extensorRetinaculumUlnar{0.0f};
        glm::vec3 palmarAponeurosisProximal{0.0f};
        glm::vec3 palmarAponeurosisDistal{0.0f};
        glm::vec3 palmCenter{0.0f};
        glm::vec3 dorsalHandCenter{0.0f};
        float radiocarpalGap = 0.0012f;
        float midcarpalGap = 0.0010f;
        float cmcGap = 0.0010f;
        float mcpGap = 0.0010f;
        float pipGap = 0.0008f;
        float dipGap = 0.0008f;

        // ── Muscle/tendon attachment landmarks ──────────────────────────
        glm::vec3 bicepsRadialTuberosity{0.0f};
        glm::vec3 brachialisUlnarTuberosity{0.0f};
        glm::vec3 tricepsOlecranonInsertion{0.0f};
        glm::vec3 commonFlexorOrigin{0.0f};
        glm::vec3 commonExtensorOrigin{0.0f};
        glm::vec3 brachioradialisOrigin{0.0f};
        glm::vec3 brachioradialisInsertion{0.0f};
        glm::vec3 pronatorTeresOrigin{0.0f};
        glm::vec3 pronatorTeresInsertion{0.0f};
        glm::vec3 pronatorQuadratusOrigin{0.0f};
        glm::vec3 pronatorQuadratusInsertion{0.0f};
        glm::vec3 supinatorOrigin{0.0f};
        glm::vec3 supinatorInsertion{0.0f};
        glm::vec3 flexorCarpiRadialisOrigin{0.0f};
        glm::vec3 flexorCarpiRadialisInsertion{0.0f};
        glm::vec3 palmarisLongusOrigin{0.0f};
        glm::vec3 palmarisLongusInsertion{0.0f};
        glm::vec3 flexorCarpiUlnarisOrigin{0.0f};
        glm::vec3 flexorCarpiUlnarisInsertion{0.0f};
        glm::vec3 flexorDigitorumSuperficialisOrigin{0.0f};
        glm::vec3 flexorDigitorumSuperficialisInsertion{0.0f};
        glm::vec3 flexorDigitorumProfundusOrigin{0.0f};
        glm::vec3 flexorDigitorumProfundusInsertion{0.0f};
        glm::vec3 flexorPollicisLongusOrigin{0.0f};
        glm::vec3 flexorPollicisLongusInsertion{0.0f};
        glm::vec3 extensorCarpiRadialisLongusOrigin{0.0f};
        glm::vec3 extensorCarpiRadialisLongusInsertion{0.0f};
        glm::vec3 extensorCarpiRadialisBrevisOrigin{0.0f};
        glm::vec3 extensorCarpiRadialisBrevisInsertion{0.0f};
        glm::vec3 extensorDigitorumOrigin{0.0f};
        glm::vec3 extensorDigitorumInsertion{0.0f};
        glm::vec3 extensorDigitiMinimiOrigin{0.0f};
        glm::vec3 extensorDigitiMinimiInsertion{0.0f};
        glm::vec3 extensorCarpiUlnarisOrigin{0.0f};
        glm::vec3 extensorCarpiUlnarisInsertion{0.0f};
        glm::vec3 abductorPollicisLongusOrigin{0.0f};
        glm::vec3 abductorPollicisLongusInsertion{0.0f};
        glm::vec3 extensorPollicisBrevisOrigin{0.0f};
        glm::vec3 extensorPollicisBrevisInsertion{0.0f};
        glm::vec3 extensorPollicisLongusOrigin{0.0f};
        glm::vec3 extensorPollicisLongusInsertion{0.0f};
        glm::vec3 extensorIndicisOrigin{0.0f};
        glm::vec3 extensorIndicisInsertion{0.0f};
        glm::vec3 thenarOrigin{0.0f};
        glm::vec3 thenarInsertion{0.0f};
        glm::vec3 hypothenarOrigin{0.0f};
        glm::vec3 hypothenarInsertion{0.0f};
        glm::vec3 adductorPollicisOrigin{0.0f};
        glm::vec3 adductorPollicisInsertion{0.0f};
    };

    struct Layout {
        float stature = 1.75f;
        float base = 1.0f;
        float robust = 1.0f;
        float scale = 1.0f;
        glm::vec3 sternumRest{0.0f};
        std::array<Side, 2> sides{};
    };

    static Layout build(const CharacterSkeleton& skeleton,
                        const CharacterAnatomyProfile& profile);

    // Resolve a stable named landmark (e.g. "left.humerus.head",
    // "right.thumb.mcp", "left.carpal.scaphoid", "left.wrist.radiocarpal").
    static bool landmarkPoint(const Layout& layout, const char* key,
                              glm::vec3& out);
    static std::vector<std::string> landmarkKeys();
};
