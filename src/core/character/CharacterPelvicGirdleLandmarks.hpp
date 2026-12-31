#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"

class CharacterSkeleton;
class CharacterAnatomyProfile;

// Rest-space anatomical landmarks shared by the Task 07 analytical pelvic
// girdle geometry builder and the connective-tissue catalogue. All positions
// are in the calibrated character rest space (+x anatomical left, +y
// superior, +z anterior, metres). The sacral frame and L5/S1 relation mirror
// the Task 05 vertebral builder tables exactly; the layout is deterministic
// and profile-aware (pelvic width/depth, inlet/outlet, subpubic angle, iliac
// flare, sacrum width/length/tilt, acetabular spacing/anteversion, robusticity,
// stature, bounded asymmetry and deterministic variation seed).
class CharacterPelvicGirdleLandmarks {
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
        CharacterBoneId ilium = CharacterBoneId::LeftIlium;
        CharacterBoneId ischium = CharacterBoneId::LeftIschium;
        CharacterBoneId pubis = CharacterBoneId::LeftPubis;

        // Hip / acetabular region. The acetabular cavity is centred on the
        // existing femoral-head centre; the outer bone block lies medial to
        // it and is excavated by a conservative subtractive ellipsoid.
        glm::vec3 hipJoint{0.0f};
        glm::vec3 femoralHeadCenter{0.0f};
        float femoralHeadRadius = 0.0228f;
        glm::vec3 acetabulumCenter{0.0f};
        glm::vec3 acetabulumOuterCenter{0.0f};
        glm::vec3 acetabulumOuterRadii{0.026f, 0.031f, 0.030f};
        glm::vec3 acetabulumCutRadii{0.0235f, 0.0265f, 0.026f};
        glm::vec3 acetabulumNotchCutRadii{0.010f, 0.0065f, 0.007f};
        glm::quat acetabulumRotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 acetabularNotch{0.0f};
        glm::vec3 acetabularSuperiorRim{0.0f};
        glm::vec3 acetabularAnteriorRim{0.0f};
        glm::vec3 acetabularPosteriorRim{0.0f};
        glm::vec3 acetabularInferiorPubisRim{0.0f};
        glm::vec3 acetabularInferiorIschiumRim{0.0f};

        // Ilium: flared curved wing, crest, spines, fossa, auricular and
        // tuberosity regions, iliac body.
        glm::vec3 wingCenter{0.0f};
        glm::quat wingRotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 wingNormal{1.0f, 0.0f, 0.0f};
        glm::vec3 wingUp{0.0f, 1.0f, 0.0f};
        glm::vec3 wingWidthAxis{0.0f, 0.0f, 1.0f};
        glm::vec3 wingHalfExtents{0.040f, 0.052f, 0.0075f};
        glm::vec3 asis{0.0f};
        glm::vec3 aiis{0.0f};
        glm::vec3 psis{0.0f};
        glm::vec3 piis{0.0f};
        glm::vec3 crestAnterior{0.0f};
        glm::vec3 crestTubercle{0.0f};
        glm::vec3 crestPosterior{0.0f};
        glm::vec3 iliacTubercle{0.0f};
        glm::vec3 iliacFossa{0.0f};
        glm::vec3 glutealSurface{0.0f};
        glm::vec3 iliacBodyCenter{0.0f};
        glm::vec3 auricularCenter{0.0f};
        glm::quat auricularRotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 auricularRadii{0.011f, 0.032f, 0.020f};
        glm::vec3 iliacTuberosity{0.0f};

        // Arcuate line / pelvic brim.
        glm::vec3 arcuateStart{0.0f};
        glm::vec3 arcuateMid{0.0f};
        glm::vec3 arcuateEnd{0.0f};
        glm::vec3 iliopubicEminence{0.0f};

        // Ischium.
        glm::vec3 ischiumBody{0.0f};
        glm::vec3 ischialSpine{0.0f};
        glm::vec3 ischialTuberosity{0.0f};
        glm::vec3 inferiorRamusJunction{0.0f};
        glm::vec3 greaterSciaticNotch{0.0f};
        glm::vec3 lesserSciaticNotch{0.0f};

        // Pubis.
        glm::vec3 pubicBodyCenter{0.0f};
        glm::vec3 pubicCrest{0.0f};
        glm::vec3 pubicTubercle{0.0f};
        glm::vec3 symphysisSurface{0.0f};
        glm::vec3 inferiorPubis{0.0f};
        glm::vec3 superiorRamusStart{0.0f};
        glm::vec3 superiorRamusMid{0.0f};
        glm::vec3 superiorRamusEnd{0.0f};
        glm::vec3 pectenMid{0.0f};
        glm::vec3 obturatorCenter{0.0f};
        glm::vec3 obturatorSuperior{0.0f};
        glm::vec3 obturatorInferior{0.0f};
        glm::vec3 obturatorMedial{0.0f};
        glm::vec3 obturatorLateral{0.0f};
    };

    struct Layout {
        float stature = 1.75f;
        float base = 1.0f;
        float robust = 1.0f;
        float scale = 1.0f;
        float px = 1.0f;
        float zD = 1.0f;
        float pelW = 1.0f;
        float pelD = 1.0f;
        float sacW = 1.0f;
        float sacL = 1.0f;
        float sacTiltDeg = 36.0f;
        float iliacFlareDeg = 16.0f;
        float subpubicAngleDeg = 80.0f;
        float acetabularAnteversionDeg = 20.0f;
        float inletApM = 0.120f;
        float inletTransM = 0.126f;
        float outletApM = 0.104f;
        float outletTransM = 0.100f;
        float asymmetry = 0.0f;
        uint32_t variationSeed = 1u;
        glm::vec3 pelvisCenter{0.0f, 0.914f, 0.0f};
        glm::vec3 symphysisCenter{0.0f};
        glm::vec3 symphysisTop{0.0f};
        glm::vec3 symphysisBottom{0.0f};
        glm::vec3 sacrumTop{0.0f};
        glm::vec3 sacrumApex{0.0f};
        glm::vec3 sacralPromontory{0.0f};
        Frame sacrumFrame;
        float sacrumAlarSpan = 0.0f;
        float sacrumLength = 0.0f;
        glm::vec3 sacrumAuricularLeft{0.0f};
        glm::vec3 sacrumAlaLeft{0.0f};
        glm::vec3 sacrumPosteriorSuperiorLeft{0.0f};
        glm::vec3 sacrumPosteriorLowerLeft{0.0f};
        glm::vec3 l5TransverseLeft{0.0f};
        glm::vec3 inletPosterior{0.0f};
        glm::vec3 inletAnterior{0.0f};
        glm::vec3 inletLeft{0.0f};
        glm::vec3 inletRight{0.0f};
        glm::vec3 inletCenter{0.0f};
        glm::vec3 outletPosterior{0.0f};
        glm::vec3 outletAnterior{0.0f};
        glm::vec3 outletLeft{0.0f};
        glm::vec3 outletRight{0.0f};
        glm::vec3 outletCenter{0.0f};
        std::array<Side, 2> sides{};
    };

    static Layout build(const CharacterSkeleton& skeleton,
                        const CharacterAnatomyProfile& profile);
    static glm::vec3 sacrumPoint(const Layout& layout, float t,
                                 float lateralOffset, float anteriorOffset);
    static glm::vec3 mirrorX(const glm::vec3& p) {
        return glm::vec3(-p.x, p.y, p.z);
    }
};
