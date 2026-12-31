#include "src/core/character/CharacterUpperLimbLandmarks.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float l = glm::length(v);
    if (!std::isfinite(l) || l < 1.0e-7f) return fallback;
    return v / l;
}

float fingerLengthScale(const HandParameters& hand, size_t digit) {
    const float value = hand.fingers[digit].lengthScale;
    return std::isfinite(value) ? std::clamp(value, 0.70f, 1.40f) : 1.0f;
}

}  // namespace

CharacterUpperLimbLandmarks::Layout CharacterUpperLimbLandmarks::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    Layout out;
    const auto restWorld = skeleton.restWorld();
    const auto rest = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };
    const auto& morph = profile.skeletal;
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float robust = std::clamp(morph.robusticity, 0.80f, 1.20f);
    out.stature = stature;
    out.base = base;
    out.robust = robust;
    out.scale = base * std::pow(robust, 0.35f);
    out.sternumRest = rest(CharacterBoneId::Sternum);
    const auto shoulder = CharacterShoulderGirdleLandmarks::build(skeleton,
                                                                  profile);
    const float rs = base * std::pow(robust, 0.45f); // long-bone radial scale
    const float hs = base * (0.90f + 0.10f * robust); // hand bone scale

    for (int si = 0; si < 2; ++si) {
        const bool left = si == 0;
        Side& s = out.sides[static_cast<size_t>(si)];
        s = Side{};
        s.left = left;
        s.side = left ? 1 : -1;
        const float sx = static_cast<float>(s.side);
        s.sx = sx;
        const auto& sh = shoulder.sides[static_cast<size_t>(si)];
        s.humerus = left ? CharacterBoneId::LeftHumerus
                         : CharacterBoneId::RightHumerus;
        s.radius = left ? CharacterBoneId::LeftRadius
                        : CharacterBoneId::RightRadius;
        s.ulna = left ? CharacterBoneId::LeftUlna
                      : CharacterBoneId::RightUlna;
        s.carpals = {left ? CharacterBoneId::LeftScaphoid
                          : CharacterBoneId::RightScaphoid,
                     left ? CharacterBoneId::LeftLunate
                          : CharacterBoneId::RightLunate,
                     left ? CharacterBoneId::LeftTriquetrum
                          : CharacterBoneId::RightTriquetrum,
                     left ? CharacterBoneId::LeftPisiform
                          : CharacterBoneId::RightPisiform,
                     left ? CharacterBoneId::LeftTrapezium
                          : CharacterBoneId::RightTrapezium,
                     left ? CharacterBoneId::LeftTrapezoid
                          : CharacterBoneId::RightTrapezoid,
                     left ? CharacterBoneId::LeftCapitate
                          : CharacterBoneId::RightCapitate,
                     left ? CharacterBoneId::LeftHamate
                          : CharacterBoneId::RightHamate};
        s.metacarpals = {
            left ? CharacterBoneId::LeftMetacarpal1
                 : CharacterBoneId::RightMetacarpal1,
            left ? CharacterBoneId::LeftMetacarpal2
                 : CharacterBoneId::RightMetacarpal2,
            left ? CharacterBoneId::LeftMetacarpal3
                 : CharacterBoneId::RightMetacarpal3,
            left ? CharacterBoneId::LeftMetacarpal4
                 : CharacterBoneId::RightMetacarpal4,
            left ? CharacterBoneId::LeftMetacarpal5
                 : CharacterBoneId::RightMetacarpal5};

        const glm::vec3 shoulderRest = rest(left ? CharacterBoneId::LeftShoulder
                                                 : CharacterBoneId::RightShoulder);
        const glm::vec3 elbowRest = rest(left ? CharacterBoneId::LeftElbow
                                              : CharacterBoneId::RightElbow);
        const glm::vec3 wristRest = rest(left ? CharacterBoneId::LeftWrist
                                              : CharacterBoneId::RightWrist);
        const glm::vec3 radiusRest = rest(s.radius);
        const glm::vec3 ulnaRest = rest(s.ulna);

        // ── Humerus ─────────────────────────────────────────────────────
        s.humeralHeadCenter = sh.humeralHeadCenter;
        s.humeralHeadRadius = sh.humeralHeadRadius;
        s.greaterTubercle = sh.greaterTubercle;
        s.lesserTubercle = sh.lesserTubercle;
        s.deltoidTuberosity = sh.deltoidTuberosity;
        s.shaftTop = shoulderRest +
            glm::vec3(sx * 0.004f * base, -0.040f * base, 0.0f);
        s.shaftMid = glm::mix(shoulderRest, elbowRest, 0.56f) +
            glm::vec3(sx * 0.001f * base, 0.0f, -0.002f * base);
        s.shaftDistal = elbowRest +
            glm::vec3(-sx * 0.002f * base, 0.020f * base, 0.0f);
        s.anatomicalNeck = glm::mix(s.humeralHeadCenter, s.shaftTop, 0.36f);
        s.surgicalNeck = s.humeralHeadCenter +
            glm::vec3(sx * 0.001f * base, -0.026f * base, 0.0f);
        s.intertubercularGroove = glm::mix(
            s.greaterTubercle, s.lesserTubercle, 0.52f) +
            glm::vec3(0.0f, -0.002f * base, 0.010f * base);
        s.radialGroove = glm::mix(s.shaftTop, elbowRest, 0.62f) +
            glm::vec3(sx * 0.0075f * base, 0.0f, -0.0085f * base);
        s.lateralSupracondylar = glm::mix(shoulderRest, elbowRest, 0.86f) +
            glm::vec3(sx * 0.010f * base, 0.0f, 0.0f);
        s.medialSupracondylar = glm::mix(shoulderRest, elbowRest, 0.86f) +
            glm::vec3(-sx * 0.010f * base, 0.0f, 0.0f);
        s.elbowCenter = elbowRest;
        s.medialEpicondyle = elbowRest +
            glm::vec3(-sx * 0.023f * base, 0.007f * base, -0.001f * base);
        s.lateralEpicondyle = elbowRest +
            glm::vec3(sx * 0.029f * base, 0.011f * base, 0.0f);
        s.capitulum = elbowRest +
            glm::vec3(sx * 0.016f * base, 0.012f * base, 0.006f * base);
        s.trochlea = elbowRest +
            glm::vec3(-sx * 0.007f * base, 0.012f * base, 0.002f * base);
        s.trochlearGroove = s.trochlea +
            glm::vec3(0.0f, -0.001f * base, 0.008f * base);
        s.coronoidFossa = elbowRest +
            glm::vec3(-sx * 0.007f * base, 0.012f * base, 0.016f * base);
        s.radialFossa = elbowRest +
            glm::vec3(sx * 0.015f * base, 0.016f * base, 0.014f * base);
        s.olecranonFossa = elbowRest +
            glm::vec3(-sx * 0.002f * base, 0.010f * base, -0.015f * base);
        s.elbowAxis = glm::normalize(glm::vec3(1.0f, 0.0f, 0.0f));

        // ── Radius ──────────────────────────────────────────────────────
        s.radialHead = radiusRest +
            glm::vec3(-sx * 0.0110f * base, 0.0015f * base, 0.0f);
        const float radialHeadHalfY = 0.0045f * rs;
        s.radialFovea = s.radialHead +
            glm::vec3(0.0f, radialHeadHalfY, 0.0f);
        s.radialCircumference = s.radialHead +
            glm::vec3(sx * 0.0105f * rs, 0.0f, 0.001f * base);
        s.radialNeck = s.radialHead +
            glm::vec3(-sx * 0.001f * base, -0.021f * base, 0.0f);
        s.radialTuberosity = s.radialHead +
            glm::vec3(-sx * 0.0070f * base, -0.027f * base,
                      0.010f * base);
        s.radialDistalExpansion = wristRest +
            glm::vec3(sx * 0.0115f * base, -0.007f * base, 0.002f * base);
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i) / 4.0f;
            glm::vec3 p = glm::mix(s.radialHead, s.radialDistalExpansion, t);
            p.x += sx * 0.0038f * base *
                   std::sin(glm::pi<float>() * t);
            p.z += 0.0018f * base * std::sin(glm::pi<float>() * t);
            s.radialShaft[static_cast<size_t>(i)] = p;
        }
        s.radialInterosseousBorder = glm::mix(
            s.radialHead, s.radialDistalExpansion, 0.54f) -
            glm::vec3(sx * 0.0065f * base, 0.0f, 0.0f);
        s.radialUlnarNotch = s.radialDistalExpansion +
            glm::vec3(-sx * 0.0110f * rs, 0.0f, 0.0f);
        s.radialStyloid = s.radialDistalExpansion +
            glm::vec3(sx * 0.0110f * base, -0.0110f * base,
                      0.0010f * base);
        s.radiocarpalSurface = s.radialDistalExpansion +
            glm::vec3(0.0f, -0.0085f * rs, 0.0010f * base);

        // ── Ulna ────────────────────────────────────────────────────────
        s.ulnarOlecranon = elbowRest +
            glm::vec3(-sx * 0.004f * base, 0.020f * base, -0.014f * base);
        s.ulnarProximalBody = ulnaRest +
            glm::vec3(sx * 0.004f * base, 0.0015f * base, 0.0f);
        s.ulnarCoronoid = ulnaRest +
            glm::vec3(sx * 0.008f * base, -0.006f * base,
                      0.010f * base);
        s.ulnarRadialNotch = s.ulnarProximalBody;
        s.ulnarTuberosity = ulnaRest +
            glm::vec3(sx * 0.0035f * base, -0.022f * base,
                      0.010f * base);
        s.ulnarDistalHead = wristRest +
            glm::vec3(-sx * 0.008f * base, -0.007f * base,
                      -0.003f * base);
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i) / 4.0f;
            glm::vec3 p = glm::mix(ulnaRest, s.ulnarDistalHead, t);
            p.x -= sx * 0.0020f * base *
                   std::sin(glm::pi<float>() * t);
            p.z -= 0.0012f * base * std::sin(glm::pi<float>() * t);
            s.ulnarShaft[static_cast<size_t>(i)] = p;
        }
        s.ulnarInterosseousBorder = glm::mix(
            ulnaRest, s.ulnarDistalHead, 0.54f) +
            glm::vec3(sx * 0.0060f * base, 0.0f, 0.0f);
        s.ulnarStyloid = s.ulnarDistalHead +
            glm::vec3(-sx * 0.0060f * base, -0.014f * base,
                      -0.003f * base);
        s.ulnarDistalRadioulnarSurface = s.ulnarDistalHead +
            glm::vec3(sx * 0.0075f * rs, 0.0f, 0.0f);

        // ── Elbow and radioulnar joint centres / gaps ──────────────────
        s.humeroulnarGap = 0.0014f * base;
        s.humeroradialGap = 0.0014f * base;
        s.proximalRadioulnarGap = 0.0010f * base;
        s.distalRadioulnarGap = 0.0010f * base;
        {
            const glm::vec3 dir = safeNormalize(
                s.capitulum - s.radialFovea, glm::vec3(0.0f, -1.0f, 0.0f));
            const float d = glm::length(s.capitulum - s.radialFovea);
            const float gap = std::max(0.0006f * base,
                                       d - 0.0090f * rs);
            s.humeroradialCenter = s.radialFovea + dir * (gap * 0.5f);
            s.humeroradialGap = gap;
        }
        {
            const glm::vec3 dir = safeNormalize(
                s.ulnarProximalBody - s.trochlea,
                glm::vec3(0.0f, -1.0f, 0.0f));
            const float d = glm::length(s.ulnarProximalBody - s.trochlea);
            const float gap = std::max(0.0006f * base,
                                       d - 0.0170f * rs);
            s.humeroulnarCenter =
                s.trochlea + dir * (0.0100f * rs + gap * 0.5f);
            s.humeroulnarGap = gap;
            s.ulnarTrochlearNotch =
                s.ulnarProximalBody - dir * (0.0070f * rs);
        }
        {
            const glm::vec3 dir = safeNormalize(
                s.radialHead - s.ulnarProximalBody,
                glm::vec3(1.0f, 0.0f, 0.0f));
            const float d = glm::length(s.radialHead - s.ulnarProximalBody);
            const float gap = std::max(0.0005f * base,
                                       d - 0.0185f * rs);
            s.proximalRadioulnarCenter =
                s.ulnarProximalBody + dir * (0.0085f * rs + gap * 0.5f);
            s.proximalRadioulnarGap = gap;
            s.ulnarRadialNotch =
                s.ulnarProximalBody + dir * (0.0085f * rs);
        }
        s.distalRadioulnarCenter = glm::mix(
            s.radialUlnarNotch, s.ulnarDistalRadioulnarSurface, 0.5f);
        s.distalRadioulnarGap = glm::length(
            s.radialUlnarNotch - s.ulnarDistalRadioulnarSurface);

        // ── Carpus ──────────────────────────────────────────────────────
        for (int i = 0; i < 8; ++i)
            s.carpalCenters[static_cast<size_t>(i)] =
                rest(s.carpals[static_cast<size_t>(i)]);
        const glm::vec3& scaph = s.carpalCenters[0];
        const glm::vec3& lun = s.carpalCenters[1];
        const glm::vec3& triq = s.carpalCenters[2];
        const glm::vec3& pis = s.carpalCenters[3];
        const glm::vec3& trap = s.carpalCenters[4];
        const glm::vec3& trapz = s.carpalCenters[5];
        const glm::vec3& cap = s.carpalCenters[6];
        const glm::vec3& ham = s.carpalCenters[7];
        s.scaphoidTubercle = scaph +
            glm::vec3(sx * 0.0065f * base, 0.0020f * base,
                      0.0075f * base);
        s.scaphoidWaist = scaph +
            glm::vec3(-sx * 0.0020f * base, -0.0010f * base,
                      -0.0020f * base);
        s.lunateProximal = lun +
            glm::vec3(0.0f, 0.0030f * base, 0.0010f * base);
        s.lunateDistal = lun +
            glm::vec3(0.0f, -0.0030f * base, 0.0f);
        s.triquetrumDistal = triq +
            glm::vec3(0.0f, -0.0030f * base, 0.0015f * base);
        s.pisiformCenter = pis;
        s.capitateBody = cap;
        s.capitateHead = cap +
            glm::vec3(0.0f, 0.0035f * base, 0.0015f * base);
        s.hamateBody = ham;
        s.hamateHook = ham +
            glm::vec3(-sx * 0.0030f * base, 0.0010f * base,
                      0.0095f * base);
        s.trapeziumRidge = trap +
            glm::vec3(sx * 0.0010f * base, 0.0020f * base,
                      0.0070f * base);
        s.trapezoidDistal = trapz +
            glm::vec3(0.0f, -0.0030f * base, 0.0010f * base);
        s.proximalCarpalRowCenter = (scaph + lun + triq) / 3.0f;
        s.distalCarpalRowCenter = (trap + trapz + cap + ham) / 4.0f;
        s.wristCenter = wristRest;
        {
            const glm::vec3 carpalProximal =
                glm::mix(scaph, lun, 0.5f) +
                glm::vec3(0.0f, 0.0065f * rs, 0.0010f * base);
            s.radiocarpalJointCenter = glm::mix(
                s.radiocarpalSurface, carpalProximal, 0.5f);
            s.radiocarpalGap = glm::length(
                s.radiocarpalSurface - carpalProximal);
        }
        s.midcarpalJointCenter = glm::mix(
            s.proximalCarpalRowCenter, s.distalCarpalRowCenter, 0.5f);
        s.flexorRetinaculumRadial = s.scaphoidTubercle;
        s.flexorRetinaculumUlnar = glm::mix(
            s.hamateHook, s.pisiformCenter, 0.35f);
        s.carpalTunnelCenter = glm::mix(
            s.flexorRetinaculumRadial, s.flexorRetinaculumUlnar, 0.45f) +
            glm::vec3(0.0f, -0.0020f * base, 0.0030f * base);
        s.extensorRetinaculumRadial = s.radialStyloid +
            glm::vec3(-sx * 0.0030f * base, -0.0020f * base,
                      -0.0060f * base);
        s.extensorRetinaculumUlnar = s.ulnarStyloid +
            glm::vec3(sx * 0.0020f * base, 0.0020f * base,
                      -0.0040f * base);

        // ── Digits and hand ─────────────────────────────────────────────
        const CharacterBoneId thumbProx =
            left ? CharacterBoneId::LeftThumbProximal
                 : CharacterBoneId::RightThumbProximal;
        const CharacterBoneId thumbDist =
            left ? CharacterBoneId::LeftThumbDistal
                 : CharacterBoneId::RightThumbDistal;
        const CharacterBoneId indexProx =
            left ? CharacterBoneId::LeftIndexProximal
                 : CharacterBoneId::RightIndexProximal;
        const CharacterBoneId indexMid =
            left ? CharacterBoneId::LeftIndexMiddle
                 : CharacterBoneId::RightIndexMiddle;
        const CharacterBoneId indexDist =
            left ? CharacterBoneId::LeftIndexDistal
                 : CharacterBoneId::RightIndexDistal;
        const CharacterBoneId middleProx =
            left ? CharacterBoneId::LeftMiddleProximal
                 : CharacterBoneId::RightMiddleProximal;
        const CharacterBoneId middleMid =
            left ? CharacterBoneId::LeftMiddleMiddle
                 : CharacterBoneId::RightMiddleMiddle;
        const CharacterBoneId middleDist =
            left ? CharacterBoneId::LeftMiddleDistal
                 : CharacterBoneId::RightMiddleDistal;
        const CharacterBoneId ringProx =
            left ? CharacterBoneId::LeftRingProximal
                 : CharacterBoneId::RightRingProximal;
        const CharacterBoneId ringMid =
            left ? CharacterBoneId::LeftRingMiddle
                 : CharacterBoneId::RightRingMiddle;
        const CharacterBoneId ringDist =
            left ? CharacterBoneId::LeftRingDistal
                 : CharacterBoneId::RightRingDistal;
        const CharacterBoneId littleProx =
            left ? CharacterBoneId::LeftLittleProximal
                 : CharacterBoneId::RightLittleProximal;
        const CharacterBoneId littleMid =
            left ? CharacterBoneId::LeftLittleMiddle
                 : CharacterBoneId::RightLittleMiddle;
        const CharacterBoneId littleDist =
            left ? CharacterBoneId::LeftLittleDistal
                 : CharacterBoneId::RightLittleDistal;
        const CharacterBoneId proxIds[5] = {
            thumbProx, indexProx, middleProx, ringProx, littleProx};
        const CharacterBoneId midIds[5] = {
            thumbDist, indexMid, middleMid, ringMid, littleMid};
        const CharacterBoneId distIds[5] = {
            thumbDist, indexDist, middleDist, ringDist, littleDist};
        const HandParameters& hand = left ? profile.leftHand
                                          : profile.rightHand;
        s.cmcGap = 0.0010f * base;
        s.mcpGap = 0.0010f * base;
        s.pipGap = 0.0008f * base;
        s.dipGap = 0.0008f * base;

        const float baseHalf[5] = {0.0068f, 0.0048f, 0.0048f, 0.0045f,
                                   0.0042f};
        const float headHalf[5] = {0.0060f, 0.0040f, 0.0040f, 0.0038f,
                                   0.0035f};
        const float phBaseHalf[5] = {0.0048f, 0.0034f, 0.0034f, 0.0032f,
                                     0.0030f};
        const float phHeadHalf[5] = {0.0042f, 0.0030f, 0.0030f, 0.0028f,
                                     0.0026f};
        const float mdBaseHalf[5] = {0.0f, 0.0032f, 0.0032f, 0.0030f,
                                     0.0028f};
        const float mdHeadHalf[5] = {0.0f, 0.0028f, 0.0028f, 0.0026f,
                                     0.0024f};
        for (size_t d = 0; d < 5; ++d) {
            Digit& dig = s.digits[d];
            dig.thumb = d == 0;
            dig.metacarpal = s.metacarpals[d];
            dig.proximal = proxIds[d];
            dig.middle = dig.thumb ? CharacterBoneId::Root : midIds[d];
            dig.distal = distIds[d];
            const glm::vec3 cmcCarpal[5] = {
                trap + glm::vec3(sx * 0.0030f * base, 0.0f, 0.0020f * base),
                glm::mix(trap, trapz, 0.45f),
                cap + glm::vec3(sx * 0.0010f * base, 0.0f, 0.0f),
                glm::mix(cap, ham, 0.50f),
                ham + glm::vec3(-sx * 0.0010f * base, 0.0f, 0.0f)};
            dig.cmc = cmcCarpal[d] +
                glm::vec3(0.0f, -0.0065f * base, 0.0f);
            dig.mcp = rest(dig.proximal);
            if (dig.thumb) {
                dig.pip = rest(dig.distal);
                dig.dip = dig.pip;
            } else {
                dig.pip = rest(midIds[d]);
                dig.dip = rest(distIds[d]);
            }
            const glm::vec3 metaDir = safeNormalize(
                dig.mcp - dig.cmc, glm::vec3(0.0f, -1.0f, 0.0f));
            const glm::vec3 proxDir = safeNormalize(
                dig.pip - dig.mcp, glm::vec3(0.0f, -1.0f, 0.0f));
            const glm::vec3 midDir = dig.thumb
                ? proxDir
                : safeNormalize(dig.dip - dig.pip,
                                glm::vec3(0.0f, -1.0f, 0.0f));
            const float tipLen = (dig.thumb ? 0.0210f : 0.0150f) * base *
                                 fingerLengthScale(hand, d);
            glm::vec3 distDir = midDir;
            if (glm::length(dig.dip - dig.pip) > 1.0e-5f)
                distDir = safeNormalize(dig.dip - dig.pip, midDir);
            dig.fingertip = dig.dip + distDir * tipLen;
            dig.axis = safeNormalize(dig.fingertip - dig.mcp,
                                     proxDir);
            dig.totalLength = glm::length(dig.fingertip - dig.cmc);
            const float metaBaseH = baseHalf[d] * hs;
            const float metaHeadH = headHalf[d] * hs;
            const float proxBaseH = phBaseHalf[d] * hs;
            const float proxHeadH = phHeadHalf[d] * hs;
            dig.metacarpalBaseCenter = dig.cmc +
                metaDir * (metaBaseH + s.cmcGap * 0.5f);
            dig.metacarpalShaftCenter = glm::mix(
                dig.metacarpalBaseCenter,
                dig.mcp - metaDir * (metaHeadH + s.mcpGap * 0.5f),
                0.52f) + glm::vec3(0.0f, 0.0f, 0.0018f * base);
            dig.metacarpalHeadCenter = dig.mcp -
                metaDir * (metaHeadH + s.mcpGap * 0.5f);
            dig.proximalBaseCenter = dig.mcp +
                proxDir * (proxBaseH + s.mcpGap * 0.5f);
            dig.proximalHeadCenter = dig.pip -
                proxDir * (proxHeadH + s.pipGap * 0.5f);
            if (dig.thumb) {
                dig.middleBaseCenter = dig.distalBaseCenter = dig.pip +
                    proxDir * (phBaseHalf[0] * hs + s.dipGap * 0.5f);
                dig.middleHeadCenter = dig.distalHeadCenter = dig.fingertip;
            } else {
                const float midBaseH = mdBaseHalf[d] * hs;
                const float midHeadH = mdHeadHalf[d] * hs;
                dig.middleBaseCenter = dig.pip +
                    midDir * (midBaseH + s.pipGap * 0.5f);
                dig.middleHeadCenter = dig.dip -
                    midDir * (midHeadH + s.dipGap * 0.5f);
                dig.distalBaseCenter = dig.dip +
                    midDir * (phBaseHalf[d] * hs + s.dipGap * 0.5f);
                dig.distalHeadCenter = dig.fingertip;
            }
        }
        s.trapeziumSaddle = glm::mix(
            trap, s.digits[0].metacarpalBaseCenter, 0.65f) +
            glm::vec3(0.0f, 0.0015f * base, 0.0f);
        s.palmCenter = (s.distalCarpalRowCenter +
                        s.digits[0].cmc + s.digits[1].cmc +
                        s.digits[2].cmc + s.digits[3].cmc +
                        s.digits[4].cmc) / 6.0f + 
            glm::vec3(0.0f, -0.010f * base, 0.006f * base);
        s.dorsalHandCenter = s.palmCenter +
            glm::vec3(0.0f, 0.0f, -0.010f * base);
        s.palmarAponeurosisProximal = s.flexorRetinaculumUlnar * 0.4f +
            s.flexorRetinaculumRadial * 0.6f +
            glm::vec3(0.0f, -0.004f * base, 0.006f * base);
        s.palmarAponeurosisDistal = s.digits[2].mcp +
            glm::vec3(0.0f, 0.004f * base, 0.010f * base);

        // ── Muscle / tendon attachment landmarks ────────────────────────
        s.bicepsRadialTuberosity = s.radialTuberosity;
        s.brachialisUlnarTuberosity = s.ulnarTuberosity;
        s.tricepsOlecranonInsertion = s.ulnarOlecranon +
            glm::vec3(0.0f, 0.006f * base, 0.004f * base);
        s.commonFlexorOrigin = s.medialEpicondyle +
            glm::vec3(0.0f, -0.003f * base, 0.003f * base);
        s.commonExtensorOrigin = s.lateralEpicondyle +
            glm::vec3(0.0f, -0.004f * base, 0.001f * base);
        s.brachioradialisOrigin = s.lateralSupracondylar +
            glm::vec3(sx * 0.004f * base, 0.030f * base, 0.0f);
        s.brachioradialisInsertion = s.radialStyloid +
            glm::vec3(-sx * 0.002f * base, 0.004f * base, 0.002f * base);
        s.pronatorTeresOrigin = s.medialEpicondyle +
            glm::vec3(0.0f, -0.004f * base, 0.003f * base);
        s.pronatorTeresInsertion = s.radialShaft[2] +
            glm::vec3(-sx * 0.005f * base, 0.012f * base, 0.005f * base);
        s.pronatorQuadratusOrigin = s.ulnarShaft[4] +
            glm::vec3(sx * 0.003f * base, 0.004f * base, 0.004f * base);
        s.pronatorQuadratusInsertion = s.radialShaft[4] +
            glm::vec3(-sx * 0.003f * base, 0.002f * base, 0.003f * base);
        s.supinatorOrigin = s.lateralEpicondyle +
            glm::vec3(-sx * 0.002f * base, -0.004f * base, 0.0f);
        s.supinatorInsertion = glm::mix(
            s.radialHead, s.radialTuberosity, 0.55f) +
            glm::vec3(sx * 0.003f * base, 0.0f, 0.005f * base);
        s.flexorCarpiRadialisOrigin = s.commonFlexorOrigin;
        s.flexorCarpiRadialisInsertion = s.digits[1].metacarpalBaseCenter +
            glm::vec3(0.0f, 0.0f, 0.005f * base);
        s.palmarisLongusOrigin = s.commonFlexorOrigin;
        s.palmarisLongusInsertion = s.palmarAponeurosisProximal;
        s.flexorCarpiUlnarisOrigin = s.ulnarOlecranon +
            glm::vec3(0.0f, 0.0f, 0.004f * base);
        s.flexorCarpiUlnarisInsertion = s.pisiformCenter +
            glm::vec3(sx * 0.002f * base, -0.004f * base,
                      0.004f * base);
        s.flexorDigitorumSuperficialisOrigin = s.commonFlexorOrigin;
        s.flexorDigitorumSuperficialisInsertion =
            glm::mix(s.digits[2].pip, s.digits[3].pip, 0.5f) +
            glm::vec3(0.0f, 0.002f * base, 0.006f * base);
        s.flexorDigitorumProfundusOrigin = s.ulnarShaft[1] +
            glm::vec3(0.0f, 0.0f, 0.006f * base);
        s.flexorDigitorumProfundusInsertion =
            glm::mix(s.digits[4].dip, s.digits[3].dip, 0.5f) +
            glm::vec3(0.0f, -0.002f * base, 0.005f * base);
        s.flexorPollicisLongusOrigin = s.radialShaft[1] +
            glm::vec3(-sx * 0.003f * base, 0.0f, 0.004f * base);
        s.flexorPollicisLongusInsertion = s.digits[0].distalBaseCenter +
            glm::vec3(0.0f, -0.002f * base, 0.002f * base);
        s.extensorCarpiRadialisLongusOrigin = s.lateralSupracondylar +
            glm::vec3(sx * 0.003f * base, 0.024f * base, 0.0f);
        s.extensorCarpiRadialisLongusInsertion =
            s.digits[1].metacarpalBaseCenter +
            glm::vec3(sx * 0.002f * base, 0.0f, -0.004f * base);
        s.extensorCarpiRadialisBrevisOrigin = s.commonExtensorOrigin;
        s.extensorCarpiRadialisBrevisInsertion =
            s.digits[2].metacarpalBaseCenter +
            glm::vec3(0.0f, 0.0f, -0.004f * base);
        s.extensorDigitorumOrigin = s.commonExtensorOrigin;
        s.extensorDigitorumInsertion =
            s.digits[2].distalBaseCenter +
            glm::vec3(0.0f, -0.004f * base, -0.004f * base);
        s.extensorDigitiMinimiOrigin = s.commonExtensorOrigin;
        s.extensorDigitiMinimiInsertion =
            s.digits[4].distalBaseCenter +
            glm::vec3(0.0f, -0.002f * base, -0.003f * base);
        s.extensorCarpiUlnarisOrigin = s.commonExtensorOrigin +
            glm::vec3(-sx * 0.004f * base, 0.0f, 0.0f);
        s.extensorCarpiUlnarisInsertion =
            s.digits[4].metacarpalBaseCenter +
            glm::vec3(-sx * 0.002f * base, 0.0f, -0.003f * base);
        s.abductorPollicisLongusOrigin = s.radialShaft[1] +
            glm::vec3(-sx * 0.006f * base, 0.008f * base,
                      -0.006f * base);
        s.abductorPollicisLongusInsertion =
            s.digits[0].metacarpalBaseCenter +
            glm::vec3(sx * 0.003f * base, 0.0f, -0.002f * base);
        s.extensorPollicisBrevisOrigin = s.radialShaft[2] +
            glm::vec3(sx * 0.003f * base, 0.008f * base,
                      -0.006f * base);
        s.extensorPollicisBrevisInsertion =
            s.digits[0].proximalBaseCenter +
            glm::vec3(sx * 0.002f * base, 0.0f, -0.002f * base);
        s.extensorPollicisLongusOrigin = s.ulnarShaft[2] +
            glm::vec3(sx * 0.005f * base, 0.004f * base,
                      -0.006f * base);
        s.extensorPollicisLongusInsertion =
            s.digits[0].distalBaseCenter +
            glm::vec3(0.0f, -0.004f * base, -0.002f * base);
        s.extensorIndicisOrigin = s.ulnarShaft[3] +
            glm::vec3(sx * 0.005f * base, 0.0f, -0.004f * base);
        s.extensorIndicisInsertion =
            s.digits[1].distalBaseCenter +
            glm::vec3(0.0f, -0.002f * base, -0.003f * base);
        s.thenarOrigin = s.scaphoidTubercle * 0.45f +
            s.trapeziumRidge * 0.55f +
            glm::vec3(0.0f, 0.0f, 0.004f * base);
        s.thenarInsertion = s.digits[0].proximalBaseCenter +
            glm::vec3(sx * 0.002f * base, 0.0f, 0.003f * base);
        s.hypothenarOrigin = s.pisiformCenter * 0.5f +
            s.hamateHook * 0.5f +
            glm::vec3(-sx * 0.002f * base, 0.0f, 0.003f * base);
        s.hypothenarInsertion = s.digits[4].proximalBaseCenter +
            glm::vec3(-sx * 0.002f * base, 0.0f, 0.002f * base);
        s.adductorPollicisOrigin = s.digits[2].metacarpalShaftCenter +
            glm::vec3(-sx * 0.002f * base, 0.004f * base,
                      -0.002f * base);
        s.adductorPollicisInsertion = s.digits[0].proximalBaseCenter +
            glm::vec3(sx * 0.004f * base, 0.006f * base,
                      -0.001f * base);
    }
    return out;
}

bool CharacterUpperLimbLandmarks::landmarkPoint(const Layout& layout,
                                                const char* key,
                                                glm::vec3& out) {
    if (!key || !*key) return false;
    const std::string k(key);
    int sideIndex = -1;
    std::string token;
    if (k.rfind("left.", 0) == 0) { sideIndex = 0; token = k.substr(5); }
    else if (k.rfind("right.", 0) == 0) { sideIndex = 1; token = k.substr(6); }
    else if (k.rfind("bilateral.", 0) == 0) {
        sideIndex = 0; token = k.substr(10);
    }
    if (sideIndex < 0) return false;
    const Side& s = layout.sides[static_cast<size_t>(sideIndex)];
    const auto digit = [&](int d) -> const Digit& {
        return s.digits[static_cast<size_t>(std::clamp(d, 0, 4))];
    };
    const bool ok = [&]() {
        if (token == "humerus.head" || token == "humeral_head") out = s.humeralHeadCenter;
        else if (token == "humerus.neck.anatomical") out = s.anatomicalNeck;
        else if (token == "humerus.neck.surgical") out = s.surgicalNeck;
        else if (token == "humerus.tubercle.greater") out = s.greaterTubercle;
        else if (token == "humerus.tubercle.lesser") out = s.lesserTubercle;
        else if (token == "humerus.groove.intertubercular") out = s.intertubercularGroove;
        else if (token == "humerus.deltoid_tuberosity") out = s.deltoidTuberosity;
        else if (token == "humerus.groove.radial") out = s.radialGroove;
        else if (token == "humerus.shaft.top") out = s.shaftTop;
        else if (token == "humerus.shaft.mid") out = s.shaftMid;
        else if (token == "humerus.shaft.distal") out = s.shaftDistal;
        else if (token == "humerus.supracondylar.medial") out = s.medialSupracondylar;
        else if (token == "humerus.supracondylar.lateral") out = s.lateralSupracondylar;
        else if (token == "humerus.epicondyle.medial") out = s.medialEpicondyle;
        else if (token == "humerus.epicondyle.lateral") out = s.lateralEpicondyle;
        else if (token == "humerus.capitulum") out = s.capitulum;
        else if (token == "humerus.trochlea") out = s.trochlea;
        else if (token == "humerus.trochlear_groove") out = s.trochlearGroove;
        else if (token == "humerus.fossa.coronoid") out = s.coronoidFossa;
        else if (token == "humerus.fossa.radial") out = s.radialFossa;
        else if (token == "humerus.fossa.olecranon") out = s.olecranonFossa;
        else if (token == "elbow.center") out = s.elbowCenter;
        else if (token == "radius.head") out = s.radialHead;
        else if (token == "radius.fovea") out = s.radialFovea;
        else if (token == "radius.circumference") out = s.radialCircumference;
        else if (token == "radius.neck") out = s.radialNeck;
        else if (token == "radius.tuberosity") out = s.radialTuberosity;
        else if (token == "radius.shaft") out = s.radialShaft[2];
        else if (token == "radius.interosseous_border") out = s.radialInterosseousBorder;
        else if (token == "radius.distal") out = s.radialDistalExpansion;
        else if (token == "radius.ulnar_notch") out = s.radialUlnarNotch;
        else if (token == "radius.styloid") out = s.radialStyloid;
        else if (token == "radius.radiocarpal_surface") out = s.radiocarpalSurface;
        else if (token == "ulna.olecranon") out = s.ulnarOlecranon;
        else if (token == "ulna.trochlear_notch") out = s.ulnarTrochlearNotch;
        else if (token == "ulna.coronoid") out = s.ulnarCoronoid;
        else if (token == "ulna.radial_notch") out = s.ulnarRadialNotch;
        else if (token == "ulna.tuberosity") out = s.ulnarTuberosity;
        else if (token == "ulna.shaft") out = s.ulnarShaft[2];
        else if (token == "ulna.interosseous_border") out = s.ulnarInterosseousBorder;
        else if (token == "ulna.head") out = s.ulnarDistalHead;
        else if (token == "ulna.styloid") out = s.ulnarStyloid;
        else if (token == "ulna.distal_radioulnar_surface") out = s.ulnarDistalRadioulnarSurface;
        else if (token == "elbow.humeroulnar") out = s.humeroulnarCenter;
        else if (token == "elbow.humeroradial") out = s.humeroradialCenter;
        else if (token == "joint.proximal_radioulnar") out = s.proximalRadioulnarCenter;
        else if (token == "joint.distal_radioulnar") out = s.distalRadioulnarCenter;
        else if (token == "carpal.scaphoid") out = s.carpalCenters[0];
        else if (token == "carpal.lunate") out = s.carpalCenters[1];
        else if (token == "carpal.triquetrum") out = s.carpalCenters[2];
        else if (token == "carpal.pisiform") out = s.carpalCenters[3];
        else if (token == "carpal.trapezium") out = s.carpalCenters[4];
        else if (token == "carpal.trapezoid") out = s.carpalCenters[5];
        else if (token == "carpal.capitate") out = s.carpalCenters[6];
        else if (token == "carpal.hamate") out = s.carpalCenters[7];
        else if (token == "carpal.proximal_row") out = s.proximalCarpalRowCenter;
        else if (token == "carpal.distal_row") out = s.distalCarpalRowCenter;
        else if (token == "scaphoid.tubercle") out = s.scaphoidTubercle;
        else if (token == "scaphoid.waist") out = s.scaphoidWaist;
        else if (token == "lunate.proximal") out = s.lunateProximal;
        else if (token == "lunate.distal") out = s.lunateDistal;
        else if (token == "triquetrum.distal") out = s.triquetrumDistal;
        else if (token == "trapezium.saddle") out = s.trapeziumSaddle;
        else if (token == "trapezium.ridge") out = s.trapeziumRidge;
        else if (token == "trapezoid.distal") out = s.trapezoidDistal;
        else if (token == "capitate.head") out = s.capitateHead;
        else if (token == "capitate.body") out = s.capitateBody;
        else if (token == "hamate.hook") out = s.hamateHook;
        else if (token == "hamate.body") out = s.hamateBody;
        else if (token == "wrist.center") out = s.wristCenter;
        else if (token == "wrist.radiocarpal") out = s.radiocarpalJointCenter;
        else if (token == "wrist.midcarpal") out = s.midcarpalJointCenter;
        else if (token == "carpal_tunnel.center") out = s.carpalTunnelCenter;
        else if (token == "carpal_tunnel.radial") out = s.flexorRetinaculumRadial;
        else if (token == "carpal_tunnel.ulnar") out = s.flexorRetinaculumUlnar;
        else if (token == "retinaculum.extensor.radial") out = s.extensorRetinaculumRadial;
        else if (token == "retinaculum.extensor.ulnar") out = s.extensorRetinaculumUlnar;
        else if (token == "palm.center") out = s.palmCenter;
        else if (token == "hand.dorsal") out = s.dorsalHandCenter;
        else if (token == "palmar_aponeurosis.proximal") out = s.palmarAponeurosisProximal;
        else if (token == "palmar_aponeurosis.distal") out = s.palmarAponeurosisDistal;
        else if (token == "metacarpal.1.base") out = digit(0).metacarpalBaseCenter;
        else if (token == "metacarpal.1.head") out = digit(0).metacarpalHeadCenter;
        else if (token == "metacarpal.2.base") out = digit(1).metacarpalBaseCenter;
        else if (token == "metacarpal.2.head") out = digit(1).metacarpalHeadCenter;
        else if (token == "metacarpal.3.base") out = digit(2).metacarpalBaseCenter;
        else if (token == "metacarpal.3.head") out = digit(2).metacarpalHeadCenter;
        else if (token == "metacarpal.4.base") out = digit(3).metacarpalBaseCenter;
        else if (token == "metacarpal.4.head") out = digit(3).metacarpalHeadCenter;
        else if (token == "metacarpal.5.base") out = digit(4).metacarpalBaseCenter;
        else if (token == "metacarpal.5.head") out = digit(4).metacarpalHeadCenter;
        else if (token == "thumb.cmc") out = digit(0).cmc;
        else if (token == "thumb.mcp") out = digit(0).mcp;
        else if (token == "thumb.ip") out = digit(0).pip;
        else if (token == "thumb.tip") out = digit(0).fingertip;
        else if (token == "index.mcp") out = digit(1).mcp;
        else if (token == "index.pip") out = digit(1).pip;
        else if (token == "index.dip") out = digit(1).dip;
        else if (token == "index.tip") out = digit(1).fingertip;
        else if (token == "middle.mcp") out = digit(2).mcp;
        else if (token == "middle.pip") out = digit(2).pip;
        else if (token == "middle.dip") out = digit(2).dip;
        else if (token == "middle.tip") out = digit(2).fingertip;
        else if (token == "ring.mcp") out = digit(3).mcp;
        else if (token == "ring.pip") out = digit(3).pip;
        else if (token == "ring.dip") out = digit(3).dip;
        else if (token == "ring.tip") out = digit(3).fingertip;
        else if (token == "little.mcp") out = digit(4).mcp;
        else if (token == "little.pip") out = digit(4).pip;
        else if (token == "little.dip") out = digit(4).dip;
        else if (token == "little.tip") out = digit(4).fingertip;
        else if (token == "digit.1.mcp") out = digit(0).mcp;
        else if (token == "digit.1.pip" || token == "digit.1.ip") out = digit(0).pip;
        else if (token == "digit.1.dip") out = digit(0).dip;
        else if (token == "digit.1.tip") out = digit(0).fingertip;
        else if (token == "digit.2.mcp") out = digit(1).mcp;
        else if (token == "digit.2.pip") out = digit(1).pip;
        else if (token == "digit.2.dip") out = digit(1).dip;
        else if (token == "digit.2.tip") out = digit(1).fingertip;
        else if (token == "digit.3.mcp") out = digit(2).mcp;
        else if (token == "digit.3.pip") out = digit(2).pip;
        else if (token == "digit.3.dip") out = digit(2).dip;
        else if (token == "digit.3.tip") out = digit(2).fingertip;
        else if (token == "digit.4.mcp") out = digit(3).mcp;
        else if (token == "digit.4.pip") out = digit(3).pip;
        else if (token == "digit.4.dip") out = digit(3).dip;
        else if (token == "digit.4.tip") out = digit(3).fingertip;
        else if (token == "digit.5.mcp") out = digit(4).mcp;
        else if (token == "digit.5.pip") out = digit(4).pip;
        else if (token == "digit.5.dip") out = digit(4).dip;
        else if (token == "digit.5.tip") out = digit(4).fingertip;
        else if (token == "attachment.biceps_radius") out = s.bicepsRadialTuberosity;
        else if (token == "attachment.brachialis_ulna") out = s.brachialisUlnarTuberosity;
        else if (token == "attachment.triceps_olecranon") out = s.tricepsOlecranonInsertion;
        else if (token == "attachment.common_flexor") out = s.commonFlexorOrigin;
        else if (token == "attachment.common_extensor") out = s.commonExtensorOrigin;
        else if (token == "attachment.brachioradialis_origin") out = s.brachioradialisOrigin;
        else if (token == "attachment.brachioradialis_insertion") out = s.brachioradialisInsertion;
        else if (token == "attachment.pronator_teres_origin") out = s.pronatorTeresOrigin;
        else if (token == "attachment.pronator_teres_insertion") out = s.pronatorTeresInsertion;
        else if (token == "attachment.pronator_quadratus_origin") out = s.pronatorQuadratusOrigin;
        else if (token == "attachment.pronator_quadratus_insertion") out = s.pronatorQuadratusInsertion;
        else if (token == "attachment.supinator_origin") out = s.supinatorOrigin;
        else if (token == "attachment.supinator_insertion") out = s.supinatorInsertion;
        else if (token == "attachment.flexor_carpi_radialis_insertion") out = s.flexorCarpiRadialisInsertion;
        else if (token == "attachment.flexor_carpi_ulnaris_insertion") out = s.flexorCarpiUlnarisInsertion;
        else if (token == "attachment.palmaris_longus_insertion") out = s.palmarisLongusInsertion;
        else if (token == "attachment.fds_insertion") out = s.flexorDigitorumSuperficialisInsertion;
        else if (token == "attachment.fdp_insertion") out = s.flexorDigitorumProfundusInsertion;
        else if (token == "attachment.fpl_insertion") out = s.flexorPollicisLongusInsertion;
        else if (token == "attachment.extensor_carpi_radialis_longus") out = s.extensorCarpiRadialisLongusInsertion;
        else if (token == "attachment.extensor_carpi_radialis_brevis") out = s.extensorCarpiRadialisBrevisInsertion;
        else if (token == "attachment.extensor_digitorum") out = s.extensorDigitorumInsertion;
        else if (token == "attachment.extensor_digiti_minimi") out = s.extensorDigitiMinimiInsertion;
        else if (token == "attachment.extensor_carpi_ulnaris") out = s.extensorCarpiUlnarisInsertion;
        else if (token == "attachment.abductor_pollicis_longus") out = s.abductorPollicisLongusInsertion;
        else if (token == "attachment.extensor_pollicis_brevis") out = s.extensorPollicisBrevisInsertion;
        else if (token == "attachment.extensor_pollicis_longus") out = s.extensorPollicisLongusInsertion;
        else if (token == "attachment.extensor_indicis") out = s.extensorIndicisInsertion;
        else if (token == "attachment.thenar_origin") out = s.thenarOrigin;
        else if (token == "attachment.thenar_insertion") out = s.thenarInsertion;
        else if (token == "attachment.hypothenar_origin") out = s.hypothenarOrigin;
        else if (token == "attachment.hypothenar_insertion") out = s.hypothenarInsertion;
        else if (token == "attachment.adductor_pollicis_origin") out = s.adductorPollicisOrigin;
        else if (token == "attachment.adductor_pollicis_insertion") out = s.adductorPollicisInsertion;
        else return false;
        return true;
    }();
    return ok;
}

std::vector<std::string> CharacterUpperLimbLandmarks::landmarkKeys() {
    static const char* tokens[] = {
        "humerus.head", "humerus.neck.anatomical", "humerus.neck.surgical",
        "humerus.tubercle.greater", "humerus.tubercle.lesser",
        "humerus.groove.intertubercular", "humerus.deltoid_tuberosity",
        "humerus.groove.radial", "humerus.shaft.top", "humerus.shaft.mid",
        "humerus.shaft.distal", "humerus.supracondylar.medial",
        "humerus.supracondylar.lateral", "humerus.epicondyle.medial",
        "humerus.epicondyle.lateral", "humerus.capitulum",
        "humerus.trochlea", "humerus.trochlear_groove",
        "humerus.fossa.coronoid", "humerus.fossa.radial",
        "humerus.fossa.olecranon", "elbow.center",
        "radius.head", "radius.fovea", "radius.circumference",
        "radius.neck", "radius.tuberosity", "radius.shaft",
        "radius.interosseous_border", "radius.distal", "radius.ulnar_notch",
        "radius.styloid", "radius.radiocarpal_surface",
        "ulna.olecranon", "ulna.trochlear_notch", "ulna.coronoid",
        "ulna.radial_notch", "ulna.tuberosity", "ulna.shaft",
        "ulna.interosseous_border", "ulna.head", "ulna.styloid",
        "ulna.distal_radioulnar_surface",
        "elbow.humeroulnar", "elbow.humeroradial",
        "joint.proximal_radioulnar", "joint.distal_radioulnar",
        "carpal.scaphoid", "carpal.lunate", "carpal.triquetrum",
        "carpal.pisiform", "carpal.trapezium", "carpal.trapezoid",
        "carpal.capitate", "carpal.hamate", "carpal.proximal_row",
        "carpal.distal_row", "scaphoid.tubercle", "scaphoid.waist",
        "lunate.proximal", "lunate.distal", "triquetrum.distal",
        "trapezium.saddle", "trapezium.ridge", "trapezoid.distal",
        "capitate.head", "capitate.body", "hamate.hook", "hamate.body",
        "wrist.center", "wrist.radiocarpal", "wrist.midcarpal",
        "carpal_tunnel.center", "carpal_tunnel.radial",
        "carpal_tunnel.ulnar", "retinaculum.extensor.radial",
        "retinaculum.extensor.ulnar", "palm.center", "hand.dorsal",
        "palmar_aponeurosis.proximal", "palmar_aponeurosis.distal",
        "metacarpal.1.base", "metacarpal.1.head",
        "metacarpal.2.base", "metacarpal.2.head",
        "metacarpal.3.base", "metacarpal.3.head",
        "metacarpal.4.base", "metacarpal.4.head",
        "metacarpal.5.base", "metacarpal.5.head",
        "thumb.cmc", "thumb.mcp", "thumb.ip", "thumb.tip",
        "index.mcp", "index.pip", "index.dip", "index.tip",
        "middle.mcp", "middle.pip", "middle.dip", "middle.tip",
        "ring.mcp", "ring.pip", "ring.dip", "ring.tip",
        "little.mcp", "little.pip", "little.dip", "little.tip",
        "digit.1.mcp", "digit.1.pip", "digit.1.dip", "digit.1.tip",
        "digit.2.mcp", "digit.2.pip", "digit.2.dip", "digit.2.tip",
        "digit.3.mcp", "digit.3.pip", "digit.3.dip", "digit.3.tip",
        "digit.4.mcp", "digit.4.pip", "digit.4.dip", "digit.4.tip",
        "digit.5.mcp", "digit.5.pip", "digit.5.dip", "digit.5.tip",
        "attachment.biceps_radius", "attachment.brachialis_ulna",
        "attachment.triceps_olecranon", "attachment.common_flexor",
        "attachment.common_extensor", "attachment.brachioradialis_origin",
        "attachment.brachioradialis_insertion",
        "attachment.pronator_teres_origin", "attachment.pronator_teres_insertion",
        "attachment.pronator_quadratus_origin", "attachment.pronator_quadratus_insertion",
        "attachment.supinator_origin", "attachment.supinator_insertion",
        "attachment.flexor_carpi_radialis_insertion",
        "attachment.flexor_carpi_ulnaris_insertion",
        "attachment.palmaris_longus_insertion", "attachment.fds_insertion",
        "attachment.fdp_insertion", "attachment.fpl_insertion",
        "attachment.extensor_carpi_radialis_longus",
        "attachment.extensor_carpi_radialis_brevis",
        "attachment.extensor_digitorum", "attachment.extensor_digiti_minimi",
        "attachment.extensor_carpi_ulnaris",
        "attachment.abductor_pollicis_longus",
        "attachment.extensor_pollicis_brevis", "attachment.extensor_pollicis_longus",
        "attachment.extensor_indicis", "attachment.thenar_origin",
        "attachment.thenar_insertion", "attachment.hypothenar_origin",
        "attachment.hypothenar_insertion", "attachment.adductor_pollicis_origin",
        "attachment.adductor_pollicis_insertion"};
    std::vector<std::string> keys;
    keys.reserve(2u * (sizeof(tokens) / sizeof(tokens[0])));
    for (const char* token : tokens) {
        keys.push_back(std::string("left.") + token);
        keys.push_back(std::string("right.") + token);
    }
    return keys;
}
