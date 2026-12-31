#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"

namespace {

constexpr float kPi = glm::pi<float>();
constexpr float kBodyW[] = {0.019f, 0.020f, 0.021f, 0.022f, 0.023f, 0.025f,
                            0.026f, 0.027f, 0.028f, 0.029f, 0.030f, 0.031f,
                            0.032f, 0.033f, 0.034f, 0.035f, 0.036f, 0.037f,
                            0.039f, 0.041f, 0.043f, 0.045f, 0.047f};
constexpr float kBodyD[] = {0.014f, 0.014f, 0.015f, 0.015f, 0.016f, 0.017f,
                            0.018f, 0.019f, 0.020f, 0.021f, 0.022f, 0.023f,
                            0.024f, 0.025f, 0.026f, 0.027f, 0.028f, 0.029f,
                            0.030f, 0.031f, 0.032f, 0.034f, 0.036f};
constexpr float kBodyH[] = {0.0155f, 0.0160f, 0.0165f, 0.0165f, 0.0165f, 0.0160f,
                            0.0210f, 0.0215f, 0.0220f, 0.0220f, 0.0225f, 0.0225f,
                            0.0230f, 0.0230f, 0.0235f, 0.0235f, 0.0240f, 0.0240f,
                            0.0215f, 0.0220f, 0.0225f, 0.0225f, 0.0230f};

CharacterPelvicGirdleLandmarks::Frame makeFrame(const glm::vec3& center,
                                                const glm::vec3& upHint) {
    CharacterPelvicGirdleLandmarks::Frame f;
    f.center = center;
    glm::vec3 y = upHint;
    if (glm::length(y) < 1.0e-6f) y = glm::vec3(0.0f, 1.0f, 0.0f);
    y = glm::normalize(y);
    glm::vec3 z(0.0f, 0.0f, 1.0f);
    z -= y * glm::dot(z, y);
    if (glm::length(z) < 1.0e-4f) {
        z = glm::vec3(1.0f, 0.0f, 0.0f);
        z -= y * glm::dot(z, y);
    }
    z = glm::normalize(z);
    f.x = glm::normalize(glm::cross(y, z));
    f.y = y;
    f.z = z;
    f.rotation = glm::normalize(glm::quat_cast(glm::mat3(f.x, f.y, f.z)));
    return f;
}

}  // namespace

glm::vec3 CharacterPelvicGirdleLandmarks::sacrumPoint(
    const Layout& layout, float t, float lateralOffset,
    float anteriorOffset) {
    const Frame& sf = layout.sacrumFrame;
    const glm::vec3 base = glm::mix(layout.sacrumTop, layout.sacrumApex,
                                    std::clamp(t, 0.0f, 1.0f));
    const float bow = -0.004f * layout.scale *
                      std::sin(kPi * std::clamp(t, 0.0f, 1.0f));
    return base + sf.x * lateralOffset + sf.z * (bow + anteriorOffset);
}

CharacterPelvicGirdleLandmarks::Layout
CharacterPelvicGirdleLandmarks::build(const CharacterSkeleton& skeleton,
                                      const CharacterAnatomyProfile& profile) {
    Layout out;
    const auto& restWorld = skeleton.restWorld();
    const auto rest = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };
    const auto& morph = profile.skeletal;
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float robust = std::clamp(morph.robusticity, 0.80f, 1.20f);
    const float s = base * std::pow(robust, 0.35f);
    const float px = base * morph.pelvicWidthScale;
    const float zD = base * morph.pelvicDepthScale;
    const float asym = std::clamp(morph.asymmetry, -1.0f, 1.0f);
    const float flare = glm::radians(std::clamp(morph.iliacFlareDeg, 4.0f, 28.0f));
    const float flareFrac = (std::clamp(morph.iliacFlareDeg, 4.0f, 28.0f) - 16.0f) / 12.0f;
    const float halfSubpubic = 0.5f * glm::radians(
        std::clamp(morph.subpubicAngleDeg, 55.0f, 110.0f));
    const float seedPhase = static_cast<float>(morph.variationSeed % 97u);

    out.stature = stature;
    out.base = base;
    out.robust = robust;
    out.scale = s;
    out.px = px;
    out.zD = zD;
    out.pelW = morph.pelvicWidthScale;
    out.pelD = morph.pelvicDepthScale;
    out.sacW = morph.sacrumWidthScale;
    out.sacL = morph.sacrumLengthScale;
    out.sacTiltDeg = std::clamp(morph.sacrumTiltDeg, 20.0f, 55.0f);
    out.iliacFlareDeg = std::clamp(morph.iliacFlareDeg, 4.0f, 28.0f);
    out.subpubicAngleDeg = std::clamp(morph.subpubicAngleDeg, 55.0f, 110.0f);
    out.acetabularAnteversionDeg =
        std::clamp(morph.acetabularAnteversionDeg, 5.0f, 35.0f);
    out.inletApM = morph.pelvicInletApM(stature);
    out.inletTransM = morph.pelvicInletTransverseM(stature);
    out.outletApM = morph.pelvicOutletApM(stature);
    out.outletTransM = morph.pelvicOutletTransverseM(stature);
    out.asymmetry = asym;
    out.variationSeed = morph.variationSeed;

    const glm::vec3 pelvisCenter = rest(CharacterBoneId::Pelvis);
    out.pelvisCenter = pelvisCenter;
    const float symY = pelvisCenter.y - 0.040f * base;
    const float symZ = 0.060f * zD;
    out.symphysisCenter = glm::vec3(0.0f, symY, symZ + 0.006f * zD);
    out.symphysisTop = glm::vec3(0.0f, symY + 0.016f * base, symZ + 0.008f * zD);
    out.symphysisBottom = glm::vec3(0.0f, symY - 0.020f * base,
                                    symZ + 0.002f * zD);

    // Task 05 L5 frame and sacrum base reconstruction (identical formulas).
    const glm::vec3 l4 = rest(CharacterBoneId::Lumbar4);
    const glm::vec3 l5 = rest(CharacterBoneId::Lumbar5);
    const Frame l5Frame = makeFrame(l5, l4 - l5);
    const float l5H = kBodyH[22] * s;
    const float discH5S = 0.0090f * s;
    out.sacrumTop = l5Frame.center - l5Frame.y * (0.5f * l5H + discH5S);
    const float sl = morph.sacrumLengthM(stature);
    const float sw = morph.sacrumWidthM(stature) * 0.90f;
    const float tilt = glm::radians(out.sacTiltDeg);
    out.sacrumApex = out.sacrumTop +
        glm::vec3(0.0f, -sl * std::cos(tilt), -sl * std::sin(tilt));
    const glm::vec3 sacrumAxis = glm::normalize(out.sacrumTop - out.sacrumApex);
    out.sacrumFrame = makeFrame(0.5f * (out.sacrumTop + out.sacrumApex),
                                sacrumAxis);
    const Frame& sf = out.sacrumFrame;
    out.sacrumLength = sl;
    out.sacrumAlarSpan = sw;
    out.sacralPromontory = out.sacrumTop + sf.y * (0.002f * s) +
                           sf.z * (0.0025f * s);
    out.sacrumAuricularLeft = out.sacrumTop + sf.x * (0.49f * sw) -
        sf.y * (0.022f * s) - sf.z * (0.004f * s);
    out.sacrumAlaLeft = out.sacrumTop + sf.x * (0.36f * sw) -
        sf.y * (0.010f * s) + sf.z * (0.006f * s);
    out.sacrumPosteriorSuperiorLeft = sacrumPoint(out, 0.10f, 0.28f * sw,
                                                  -0.018f * s) -
                                      sf.z * (0.010f * s);
    out.sacrumPosteriorLowerLeft = sacrumPoint(out, 0.72f, 0.12f * sw,
                                               -0.015f * s) -
                                   sf.z * (0.008f * s);
    // Task 05 L5 transverse process tip for the iliolumbar ligament.
    const float canalR = 0.0068f * s;
    const float pedicleR = 0.0045f * s;
    const float pillarX = canalR + pedicleR * 0.85f;
    const float transLen = 0.030f * s * (0.92f + 0.030f * 5.0f);
    const float canalZ = -(0.5f * 0.036f * s + canalR + 0.0012f * s);
    out.l5TransverseLeft = l5Frame.center +
        l5Frame.x * (pillarX + transLen) + l5Frame.z * (canalZ + 0.010f * s);

    const float hipX = std::abs(rest(CharacterBoneId::LeftHip).x);
    const float hipY = rest(CharacterBoneId::LeftHip).y;
    const float ischialHalf =
        0.5f * morph.ischialTuberositySpacingM(stature);
    const float ramusDrop = ischialHalf / std::max(0.15f, std::tan(halfSubpubic));
    const float tuberY = symY - ramusDrop;
    const float tuberZ = symZ - 0.036f * zD;

    for (int si = 0; si < 2; ++si) {
        const bool left = si == 0;
        Side& side = out.sides[static_cast<size_t>(si)];
        side = Side{};
        side.left = left;
        side.side = left ? 1 : -1;
        const float sx = static_cast<float>(side.side);
        side.sx = sx;
        side.ilium = left ? CharacterBoneId::LeftIlium
                          : CharacterBoneId::RightIlium;
        side.ischium = left ? CharacterBoneId::LeftIschium
                            : CharacterBoneId::RightIschium;
        side.pubis = left ? CharacterBoneId::LeftPubis
                          : CharacterBoneId::RightPubis;
        const float asymFactor = 1.0f + sx * asym * 0.025f;
        const float seedWave = 1.0f + 0.004f *
            std::sin(1.31f * static_cast<float>(sx) + 0.73f * seedPhase);

        side.hipJoint = glm::vec3(sx * hipX, hipY, 0.0f);
        side.femoralHeadCenter = side.hipJoint +
            glm::vec3(-sx * 0.004f * base, 0.004f * base, 0.0f);
        side.femoralHeadRadius =
            0.5f * morph.femoralHeadDiameterM(stature) *
            std::pow(robust, 0.15f);
        const float headR = side.femoralHeadRadius;
        side.acetabulumCenter = side.femoralHeadCenter;
        side.acetabulumOuterCenter = side.femoralHeadCenter +
            glm::vec3(-sx * headR * 0.53f, 0.0f, 0.0f);
        side.acetabulumOuterRadii = glm::vec3(
            headR * 1.18f, headR * 1.38f, headR * 1.34f);
        side.acetabulumCutRadii = glm::vec3(
            headR * 1.035f, headR * 1.17f, headR * 1.15f);
        side.acetabulumNotchCutRadii = glm::vec3(
            headR * 0.44f, headR * 0.29f, headR * 0.31f);
        side.acetabulumRotation = glm::angleAxis(
            sx * glm::radians(out.acetabularAnteversionDeg - 20.0f) * 0.35f,
            glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::vec3& hc = side.femoralHeadCenter;
        side.acetabularNotch = hc +
            glm::vec3(sx * headR * 0.28f, -headR * 1.46f, 0.0f);
        side.acetabularSuperiorRim = hc +
            glm::vec3(sx * headR * 0.20f, headR * 1.17f, 0.0f);
        side.acetabularAnteriorRim = hc +
            glm::vec3(sx * headR * 0.20f, 0.0045f * base, headR * 1.23f);
        side.acetabularPosteriorRim = hc +
            glm::vec3(sx * headR * 0.20f, -0.005f * base, -headR * 1.27f);
        side.acetabularInferiorPubisRim = hc +
            glm::vec3(sx * headR * 0.20f, -headR * 1.10f, headR * 0.38f);
        side.acetabularInferiorIschiumRim = hc +
            glm::vec3(sx * headR * 0.20f, -headR * 1.10f, -headR * 0.38f);

        // Ilium wing orientation and landmarks.
        // Orient the iliac wing blade obliquely (posterolateral normal), so
        // its broad mediolateral/vertical surface flares visibly from both
        // anterior and lateral views instead of appearing edge-on.
        const glm::vec3 zInit(sx * 0.48f, 0.0f, -0.88f);
        const glm::vec3 yHint(sx * (0.18f + 0.11f * flareFrac), 1.0f, -0.05f);
        const glm::vec3 wingNormal = glm::normalize(zInit);
        glm::vec3 wingUp = glm::normalize(yHint);
        wingUp -= wingNormal * glm::dot(wingUp, wingNormal);
        wingUp = glm::normalize(wingUp);
        const glm::vec3 wingWidth = glm::normalize(glm::cross(wingUp, wingNormal));
        side.wingNormal = wingNormal;
        side.wingUp = wingUp;
        side.wingWidthAxis = wingWidth;
        side.wingRotation = glm::normalize(glm::quat_cast(
            glm::mat3(wingWidth, wingUp, wingNormal)));
        side.wingCenter = glm::vec3(
            sx * (0.070f * px + 0.010f * base * flareFrac * 0.75f) * asymFactor,
            pelvisCenter.y + 0.050f * base,
            -0.008f * zD);
        side.wingHalfExtents = glm::vec3(
            0.0355f * px * (0.96f + 0.04f * seedWave),
            0.050f * base,
            0.0075f * px * (0.85f + 0.15f * robust));

        const float sinFlare = std::sin(flare);
        side.asis = glm::vec3(
            sx * (0.058f * px + 0.016f * base * sinFlare * 2.5f) * asymFactor,
            pelvisCenter.y + (0.104f + 0.004f * (seedWave - 1.0f) * 25.0f) * base,
            0.038f * zD);
        side.crestTubercle = glm::vec3(
            sx * (0.088f * px + 0.020f * base * sinFlare * 2.0f) * asymFactor,
            pelvisCenter.y + 0.116f * base,
            0.004f * zD);
        side.psis = glm::vec3(
            sx * 0.070f * px * asymFactor,
            pelvisCenter.y + 0.088f * base,
            -0.062f * zD);
        side.crestAnterior = glm::mix(side.asis, side.crestTubercle, 0.5f) +
            glm::vec3(0.0f, 0.005f * base, 0.006f * zD);
        side.crestPosterior = glm::mix(side.crestTubercle, side.psis, 0.5f) +
            glm::vec3(0.0f, 0.004f * base, -0.003f * zD);
        side.iliacTubercle = glm::mix(side.crestTubercle,
                                      side.crestPosterior, 0.42f) +
            wingNormal * (0.003f * base) +
            glm::vec3(0.0f, 0.001f * base, 0.0f);
        side.aiis = side.asis +
            glm::vec3(sx * 0.003f * base, -0.028f * base, 0.003f * zD);
        side.piis = side.psis +
            glm::vec3(sx * 0.002f * base, -0.022f * base, 0.004f * zD);
        side.iliacFossa = side.wingCenter -
            wingNormal * (side.wingHalfExtents.z * 0.95f) -
            wingUp * (0.012f * base);
        side.glutealSurface = side.wingCenter +
            wingNormal * (side.wingHalfExtents.z * 0.95f) +
            wingUp * (0.010f * base);
        side.iliacBodyCenter = glm::mix(
            side.wingCenter - wingUp * (0.042f * base),
            side.acetabulumOuterCenter +
                glm::vec3(-sx * 0.002f * base, 0.010f * base, 0.0f),
            0.5f);

        const glm::vec3 sacAurLeft = out.sacrumAuricularLeft;
        const glm::vec3 sacAur = sx > 0.0f ? sacAurLeft : mirrorX(sacAurLeft);
        side.auricularCenter = sacAur +
            glm::vec3(sx * 0.007f * base, -0.001f * base, 0.0f);
        const glm::quat sfRot = left
            ? sf.rotation
            : glm::normalize(glm::quat(sf.rotation.w, sf.rotation.x,
                                       -sf.rotation.y, -sf.rotation.z));
        side.auricularRotation = sfRot *
            glm::angleAxis(sx * 0.18f, glm::vec3(0.0f, 1.0f, 0.0f));
        side.auricularRadii = glm::vec3(
            0.0145f * base, 0.032f * base * (sl / 0.108f),
            0.020f * base);
        side.iliacTuberosity = side.auricularCenter +
            glm::vec3(sx * 0.004f * base, 0.004f * base, -0.018f * zD);

        side.iliopubicEminence = glm::vec3(
            sx * (hipX - 0.020f * px),
            hipY + 0.008f * base,
            0.024f * zD);
        const glm::vec3 sacAla = sx > 0.0f ? out.sacrumAlaLeft
                                           : mirrorX(out.sacrumAlaLeft);
        side.arcuateStart = sacAla +
            glm::vec3(sx * 0.008f * base, -0.020f * base, 0.018f * zD);
        side.arcuateEnd = side.iliopubicEminence;
        side.arcuateMid = glm::mix(side.arcuateStart, side.arcuateEnd, 0.52f) +
            glm::vec3(sx * 0.004f * base, 0.003f * base, 0.003f * zD);

        side.pubicBodyCenter = glm::vec3(
            sx * 0.016f * px, symY, symZ + 0.006f * zD);
        side.symphysisSurface = glm::vec3(
            sx * 0.007f * px, symY, symZ + 0.006f * zD);
        side.pubicCrest = side.pubicBodyCenter +
            glm::vec3(sx * 0.001f * base, 0.016f * base, 0.004f * zD);
        side.pubicTubercle = glm::vec3(
            sx * 0.026f * px, symY + 0.004f * base, symZ + 0.014f * zD);
        side.inferiorPubis = side.pubicBodyCenter +
            glm::vec3(sx * 0.006f * px, -0.016f * base, -0.004f * zD);
        side.superiorRamusStart = side.pubicBodyCenter +
            glm::vec3(sx * 0.006f * px, 0.012f * base, 0.002f * zD);
        side.superiorRamusMid = glm::mix(
            side.superiorRamusStart, side.iliopubicEminence, 0.52f) +
            glm::vec3(0.0f, 0.003f * base, 0.004f * zD);
        side.superiorRamusEnd = side.acetabularAnteriorRim;
        side.pectenMid = glm::mix(side.pubicTubercle,
                                  side.iliopubicEminence, 0.52f) +
            glm::vec3(0.0f, 0.002f * base, 0.002f * zD);

        side.ischiumBody = glm::vec3(
            sx * (hipX - 0.004f * px),
            hipY - 0.036f * base,
            -0.010f * zD);
        side.ischialSpine = glm::vec3(
            sx * 0.040f * px,
            tuberY + 0.032f * base,
            tuberZ - 0.020f * zD);
        side.ischialTuberosity = glm::vec3(
            sx * (ischialHalf + 0.005f * base) * asymFactor, tuberY, tuberZ);
        side.inferiorRamusJunction = glm::mix(
            side.inferiorPubis, side.ischialTuberosity, 0.42f) +
            glm::vec3(0.0f, -0.004f * base, -0.002f * zD);

        side.greaterSciaticNotch = glm::vec3(
            sx * 0.052f * px,
            pelvisCenter.y - 0.048f * base,
            -0.052f * zD);
        side.lesserSciaticNotch = glm::vec3(
            sx * 0.045f * px,
            tuberY + 0.016f * base,
            tuberZ - 0.030f * zD);

        side.obturatorCenter = glm::vec3(
            sx * 0.036f * px,
            symY - 0.012f * base,
            symZ - 0.018f * zD);
        side.obturatorSuperior = side.obturatorCenter +
            glm::vec3(0.0f, 0.018f * base, 0.006f * zD);
        side.obturatorInferior = side.obturatorCenter -
            glm::vec3(0.0f, 0.018f * base, 0.008f * zD);
        side.obturatorMedial = side.obturatorCenter -
            glm::vec3(sx * 0.014f * px, 0.0f, 0.0f);
        side.obturatorLateral = side.obturatorCenter +
            glm::vec3(sx * 0.014f * px, 0.0f, 0.0f);
    }

    // Inlet and outlet planes (measurable bilateral landmarks).
    out.inletPosterior = out.sacralPromontory;
    out.inletAnterior = out.symphysisTop;
    out.inletLeft = out.sides[0].arcuateMid;
    out.inletRight = mirrorX(out.inletLeft);
    out.inletCenter = 0.25f * (out.inletPosterior + out.inletAnterior +
                               out.inletLeft + out.inletRight);
    const glm::vec3 coccyxRest = rest(CharacterBoneId::Coccyx);
    out.outletPosterior = coccyxRest +
        glm::vec3(0.0f, -0.012f * base, -0.010f * zD);
    out.outletAnterior = out.symphysisBottom;
    out.outletLeft = out.sides[0].ischialTuberosity;
    out.outletRight = mirrorX(out.outletLeft);
    out.outletCenter = 0.25f * (out.outletPosterior + out.outletAnterior +
                                out.outletLeft + out.outletRight);
    return out;
}
