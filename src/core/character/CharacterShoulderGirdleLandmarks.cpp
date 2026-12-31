#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterThoracicCageLandmarks.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

glm::vec3 samplePolyline(const std::array<glm::vec3, 7>& p, float t) {
    const float f = std::clamp(t, 0.0f, 1.0f) *
                    static_cast<float>(p.size() - 1u);
    const int i = std::min(static_cast<int>(p.size()) - 2,
                           std::max(0, static_cast<int>(std::floor(f))));
    const float u = f - static_cast<float>(i);
    return glm::mix(p[static_cast<size_t>(i)],
                    p[static_cast<size_t>(i + 1)], u);
}

float sampleScalar(const std::array<float, 7>& v, float t) {
    const float f = std::clamp(t, 0.0f, 1.0f) *
                    static_cast<float>(v.size() - 1u);
    const int i = std::min(static_cast<int>(v.size()) - 2,
                           std::max(0, static_cast<int>(std::floor(f))));
    const float u = f - static_cast<float>(i);
    return glm::mix(v[static_cast<size_t>(i)],
                    v[static_cast<size_t>(i + 1)], u);
}

CharacterShoulderGirdleLandmarks::Frame makeFrame(
    const glm::vec3& x, const glm::vec3& y, const glm::vec3& z) {
    CharacterShoulderGirdleLandmarks::Frame f;
    f.x = glm::normalize(x);
    f.y = glm::normalize(y);
    f.z = glm::normalize(z);
    f.center = glm::vec3(0.0f);
    f.rotation = glm::normalize(glm::quat_cast(glm::mat3(f.x, f.y, f.z)));
    return f;
}

}  // namespace

CharacterShoulderGirdleLandmarks::Layout
CharacterShoulderGirdleLandmarks::build(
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
    const float scale = base * std::pow(robust, 0.35f);
    const float shoulderW = std::clamp(morph.shoulderBreadthScale, 0.85f, 1.15f);
    const float clavL = std::clamp(morph.clavicleLengthScale, 0.85f, 1.15f);
    const float depthScale = std::clamp(morph.thoracicDepthScale, 0.85f, 1.15f);
    const float asym = std::clamp(morph.asymmetry, -1.0f, 1.0f);
    const float seedPhase = static_cast<float>(morph.variationSeed % 97u);
    const float clavStretch = base * std::pow(clavL, 0.50f);

    out.stature = stature;
    out.base = base;
    out.robust = robust;
    out.scale = scale;
    out.shoulderW = shoulderW;
    out.clavL = clavL;
    out.asymmetry = asym;
    out.variationSeed = morph.variationSeed;
    out.depthScale = depthScale;

    const auto thoracic =
        CharacterThoracicCageLandmarks::build(skeleton, profile);
    out.sternumRest = rest(CharacterBoneId::Sternum);
    out.manubriumTop = thoracic.manubriumTop;
    out.manubriumBottom = thoracic.manubriumBottom;
    out.manubriumHalfW = thoracic.manubriumHalfW;
    out.sternumZ = thoracic.sternumZ;
    out.suprasternalNotch = glm::vec3(
        0.0f, thoracic.manubriumTop + 0.0020f * base,
        thoracic.sternumZ + 0.0040f * depthScale);

    const glm::vec3 shoulderL = rest(CharacterBoneId::LeftShoulder);
    const glm::vec3 shoulderR = rest(CharacterBoneId::RightShoulder);
    const glm::vec3 scapL = rest(CharacterBoneId::LeftScapula);
    const glm::vec3 scapR = rest(CharacterBoneId::RightScapula);
    const glm::vec3 elbowL = rest(CharacterBoneId::LeftElbow);
    const glm::vec3 elbowR = rest(CharacterBoneId::RightElbow);
    out.scJointLeft = glm::vec3(
        (thoracic.manubriumHalfW + 0.0070f * base),
        thoracic.manubriumTop - 0.0060f * base,
        thoracic.sternumZ + 0.0030f * depthScale);

    for (int si = 0; si < 2; ++si) {
        const bool left = si == 0;
        Side& side = out.sides[static_cast<size_t>(si)];
        side = Side{};
        side.left = left;
        side.side = left ? 1 : -1;
        const float sx = static_cast<float>(side.side);
        side.sx = sx;
        side.clavicle = left ? CharacterBoneId::LeftClavicle
                             : CharacterBoneId::RightClavicle;
        side.scapula = left ? CharacterBoneId::LeftScapula
                            : CharacterBoneId::RightScapula;
        const float asymF = 1.0f + sx * asym * 0.010f;
        const float seedWave = 1.0f + 0.004f *
            std::sin(0.67f * seedPhase);
        const glm::vec3 J = left ? shoulderL : shoulderR;
        const glm::vec3 S = left ? scapL : scapR;
        const glm::vec3 elbow = left ? elbowL : elbowR;
        const float jx = std::abs(J.x);
        const float sy = S.y;
        const float sxAbs = std::abs(S.x);
        const float sz = S.z;

        const auto scapPoint = [&](float dx, float dy, float dz) {
            return glm::vec3(sx * (sxAbs + dx * shoulderW) * asymF,
                             sy + dy, sz + dz * depthScale);
        };

        // ── Humeral head (authoritative, unchanged) ────────────────────
        side.humeralHeadCenter = J + glm::vec3(-sx * 0.004f * base,
                                               -0.008f * base, 0.0f);
        side.humeralHeadRadius =
            0.0215f * base * std::pow(robust, 0.45f);

        // ── Clavicle S-shaped centreline ────────────────────────────────
        const glm::vec3 acJoint(
            sx * (jx - 0.0305f * base) * asymF,
            J.y + 0.0330f * base,
            -0.0110f * base * depthScale);
        side.acJointCenter = acJoint;
        side.acDiscCenter = acJoint;
        const glm::vec3 sternalEnd(
            sx * (thoracic.manubriumHalfW + 0.0195f * base) * asymF,
            thoracic.manubriumTop - 0.0035f * base,
            thoracic.sternumZ + 0.0010f * depthScale);
        side.sternalEnd = sternalEnd;
        side.acromialEnd = acJoint +
            glm::vec3(-sx * 0.0075f * base, 0.0015f * base,
                      0.0010f * base);
        side.sternalFacet = sternalEnd +
            glm::vec3(-sx * 0.0115f * base, 0.0f, 0.0f);
        side.acromialFacet = side.acromialEnd +
            glm::vec3(sx * 0.0055f * base, 0.0f, 0.0f);

        const glm::vec3 c0 = side.sternalEnd;
        const glm::vec3 c6 = side.acromialEnd;
        const glm::vec3 chord = c6 - c0;
        for (int i = 0; i < 7; ++i) {
            const float t = static_cast<float>(i) / 6.0f;
            glm::vec3 p = glm::mix(c0, c6, t);
            const float sShape = std::sin(2.0f * kPi * t);
            p.z += sShape * 0.022f * clavStretch;
            p.y += std::sin(kPi * t) * 0.0030f * base;
            side.clavicleShaft[static_cast<size_t>(i)] = p;
        }
        const float r0 = 0.0092f * base * (0.90f + 0.10f * robust) *
                         seedWave;
        const std::array<float, 7> widthFactors = {
            1.28f, 1.08f, 0.96f, 0.90f, 0.93f, 1.04f, 1.16f};
        const std::array<float, 7> thickFactors = {
            1.26f, 1.10f, 1.01f, 0.96f, 0.90f, 0.78f, 0.66f};
        for (int i = 0; i < 7; ++i) {
            const float t = static_cast<float>(i) / 6.0f;
            const float taper = 1.0f - 0.07f *
                std::exp(-std::pow((t - 0.52f) / 0.20f, 2.0f));
            side.clavicleWidth[static_cast<size_t>(i)] =
                r0 * widthFactors[static_cast<size_t>(i)] * taper;
            side.clavicleThickness[static_cast<size_t>(i)] =
                r0 * thickFactors[static_cast<size_t>(i)] * taper;
        }
        side.clavicleMidShaft = samplePolyline(side.clavicleShaft, 0.52f);
        side.medialThirdMid = samplePolyline(side.clavicleShaft, 0.24f);
        side.lateralThirdMid = samplePolyline(side.clavicleShaft, 0.78f);
        const float midThick = sampleScalar(side.clavicleThickness, 0.52f);
        side.superiorSurfaceMid = side.clavicleMidShaft +
            glm::vec3(0.0f, midThick * 0.92f, 0.0f);
        side.inferiorSurfaceMid = side.clavicleMidShaft -
            glm::vec3(0.0f, midThick * 0.92f, 0.0f);

        const glm::vec3 conoidBase = samplePolyline(side.clavicleShaft, 0.68f);
        const float conoidThick = sampleScalar(side.clavicleThickness, 0.68f);
        side.conoidTubercle = conoidBase +
            glm::vec3(0.0f, -conoidThick * 0.72f, -0.0055f * base);
        side.trapezoidLineStart = samplePolyline(side.clavicleShaft, 0.59f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.59f) * 0.78f,
                      0.0038f * base);
        side.trapezoidLineMid = samplePolyline(side.clavicleShaft, 0.72f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.72f) * 0.78f,
                      0.0018f * base);
        side.trapezoidLineEnd = samplePolyline(side.clavicleShaft, 0.86f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.86f) * 0.72f,
                      0.0005f * base);
        side.subclavianGrooveStart =
            samplePolyline(side.clavicleShaft, 0.32f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.32f) * 0.84f,
                      0.0f);
        side.subclavianGrooveCenter =
            samplePolyline(side.clavicleShaft, 0.45f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.45f) * 0.88f,
                      0.0f);
        side.subclavianGrooveEnd =
            samplePolyline(side.clavicleShaft, 0.58f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.58f) * 0.84f,
                      0.0f);
        side.costoclavicularImpression =
            samplePolyline(side.clavicleShaft, 0.16f) -
            glm::vec3(0.0f, sampleScalar(side.clavicleThickness, 0.16f) * 0.80f,
                      0.0f);

        float arc = 0.0f;
        for (size_t i = 1; i < side.clavicleShaft.size(); ++i)
            arc += glm::length(side.clavicleShaft[i] -
                               side.clavicleShaft[i - 1]);
        side.clavicleArcLength = arc + 0.012f * base;
        const glm::vec3 chordDir = glm::normalize(chord);
        const glm::vec3 chordMid = 0.5f * (c0 + c6);
        float maxDeviation = 0.0f;
        for (const glm::vec3& p : side.clavicleShaft) {
            const float dev = glm::length((p - chordMid) -
                chordDir * glm::dot(p - chordMid, chordDir));
            maxDeviation = std::max(maxDeviation, dev);
        }
        side.clavicleSagitta = maxDeviation;

        // Sternoclavicular joint and first-rib/costal-cartilage relationship.
        const glm::vec3 scManubrium(
            sx * (thoracic.manubriumHalfW - 0.0010f * base),
            thoracic.manubriumTop - 0.0080f * base,
            thoracic.sternumZ + 0.0020f * depthScale);
        side.scManubriumFacet = scManubrium;
        side.scJointCenter = glm::mix(scManubrium, side.sternalFacet, 0.70f);
        side.scDiscCenter = side.scJointCenter;
        const auto rib1 =
            CharacterThoracicCageLandmarks::ribShape(thoracic, 1, left);
        side.firstRibShaftContact = glm::mix(
            rib1.shaft[4], rib1.shaft[5], 0.35f);
        side.firstRibCartilageContact =
            CharacterThoracicCageLandmarks::sampleCartilage(rib1, 0.72f);
        side.scCostalTubercle = side.costoclavicularImpression;

        // ── Scapula body stations and landmarks ────────────────────────
        const std::array<glm::vec3, 6> bodyCenters = {
            scapPoint(-0.018f, 0.067f, 0.007f),
            scapPoint(-0.017f, 0.039f, 0.004f),
            scapPoint(-0.015f, 0.004f, 0.003f),
            scapPoint(-0.017f, -0.029f, 0.006f),
            scapPoint(-0.023f, -0.054f, 0.010f),
            scapPoint(-0.031f, -0.070f, 0.015f)};
        side.bodyStations = bodyCenters;
        const std::array<float, 6> bodyWidthFactors = {
            0.032f, 0.040f, 0.042f, 0.036f, 0.025f, 0.011f};
        const std::array<float, 6> bodyThickFactors = {
            0.0038f, 0.0046f, 0.0052f, 0.0048f, 0.0042f, 0.0032f};
        for (size_t i = 0; i < bodyCenters.size(); ++i) {
            side.bodyWidth[i] = bodyWidthFactors[i] * base * (0.94f +
                0.06f * shoulderW) * asymF;
            side.bodyThickness[i] = bodyThickFactors[i] * base *
                (0.88f + 0.12f * robust) * depthScale;
        }
        side.scapularBodyCenter = bodyCenters[2];
        side.anteriorSurfaceCenter = bodyCenters[2] +
            glm::vec3(0.0f, 0.0f, side.bodyThickness[2] * 0.86f);
        side.posteriorSurfaceCenter = bodyCenters[2] -
            glm::vec3(0.0f, 0.0f, side.bodyThickness[2] * 0.86f);
        side.subscapularFossaCenter = side.anteriorSurfaceCenter +
            glm::vec3(0.0f, -0.0025f * base, 0.0f);
        {
            const glm::vec3 pSup = glm::mix(bodyCenters[0], bodyCenters[1],
                                             0.43f);
            const float tSup = glm::mix(side.bodyThickness[0],
                                        side.bodyThickness[1], 0.43f);
            side.supraspinousFossaCenter =
                pSup - glm::vec3(0.0f, 0.0f, tSup * 0.84f);
            const glm::vec3 pInf = glm::mix(bodyCenters[2], bodyCenters[3],
                                             0.45f);
            const float tInf = glm::mix(side.bodyThickness[2],
                                        side.bodyThickness[3], 0.45f);
            side.infraspinousFossaCenter =
                pInf - glm::vec3(0.0f, 0.0f, tInf * 0.84f);
        }
        side.scapulaAnteriorNormal = glm::vec3(0.0f, 0.0f, 1.0f);
        side.scapulaPosteriorNormal = glm::vec3(0.0f, 0.0f, -1.0f);

        side.superiorAngle = scapPoint(-0.050f, 0.073f, 0.009f);
        side.inferiorAngle = scapPoint(-0.032f, -0.071f, 0.015f);
        side.medialBorderSuperior = scapPoint(-0.054f, 0.030f, 0.006f);
        side.medialBorderMid = scapPoint(-0.052f, -0.004f, 0.003f);
        side.medialBorderInferior = scapPoint(-0.045f, -0.041f, 0.006f);
        side.lateralBorderSuperior = scapPoint(0.013f, 0.019f, 0.051f);
        side.lateralBorderMid = scapPoint(-0.002f, -0.023f, 0.027f);
        side.lateralBorderInferior = scapPoint(-0.018f, -0.058f, 0.013f);
        side.superiorBorderMedial = scapPoint(-0.020f, 0.071f, 0.011f);
        side.superiorBorderMid = scapPoint(0.000f, 0.061f, 0.022f);
        side.superiorBorderLateral = scapPoint(0.014f, 0.044f, 0.043f);
        side.suprascapularNotch = scapPoint(0.004f, 0.055f, 0.020f);
        side.spinoglenoidNotch = scapPoint(0.010f, 0.028f, 0.041f);

        side.spineMedialRoot = scapPoint(-0.048f, 0.036f, 0.000f);
        side.spineMid = scapPoint(-0.018f, 0.042f, -0.011f);
        side.spineLateralRoot = scapPoint(0.015f, 0.050f, 0.036f);
        const std::array<glm::vec3, 5> acromion = {
            side.spineLateralRoot,
            scapPoint(0.027f, 0.058f, 0.046f),
            scapPoint(0.038f, 0.061f, 0.065f),
            scapPoint(0.048f, 0.059f, 0.080f),
            scapPoint(0.054f, 0.053f, 0.090f)};
        side.acromionStations = acromion;
        const std::array<float, 5> acrW = {0.0075f, 0.0105f, 0.0120f, 0.0115f, 0.0080f};
        const std::array<float, 5> acrT = {0.0065f, 0.0060f, 0.0055f, 0.0050f, 0.0040f};
        for (size_t i = 0; i < acromion.size(); ++i) {
            side.acromionWidth[i] = acrW[i] * base * asymF;
            side.acromionThickness[i] = acrT[i] * base * depthScale;
        }
        side.acromialAngle = acromion[1];
        side.acromionBase = acromion[0];
        side.acromionCenter = acromion[2];
        side.acromionTip = acromion[4];
        side.acromionFacet = acJoint +
            glm::vec3(sx * 0.0045f * base, 0.0f, 0.0f);

        // Coracoid process, curving anteriorly and laterally.
        side.coracoidBase = scapPoint(0.015f, 0.034f, 0.056f);
        side.coracoidBend = scapPoint(0.024f, 0.031f, 0.082f);
        side.coracoidTip = scapPoint(0.023f, 0.022f, 0.101f);
        side.coracoidConoidAttachment = side.coracoidBase +
            glm::vec3(-sx * 0.0015f * base, 0.0030f * base,
                      -0.0030f * base);
        side.coracoidTrapezoidAttachment =
            glm::mix(side.coracoidBase, side.coracoidBend, 0.52f) +
            glm::vec3(0.0f, 0.0035f * base, 0.0f);
        side.coracoidCoracoacromialAttachment =
            glm::mix(side.coracoidBend, side.coracoidTip, 0.58f) +
            glm::vec3(sx * 0.0025f * base, -0.0010f * base, 0.0f);

        // ── Glenoid and glenohumeral relationship ──────────────────────
        const glm::vec3 ghNormal = glm::normalize(glm::vec3(
            sx * 0.94f, 0.10f, 0.33f));
        side.glenoidNormal = ghNormal;
        glm::vec3 ghUp = glm::vec3(0.0f, 1.0f, 0.0f);
        ghUp -= ghNormal * glm::dot(ghUp, ghNormal);
        ghUp = glm::normalize(ghUp);
        const glm::vec3 ghSideRaw = glm::normalize(
            glm::cross(ghNormal, ghUp));
        const glm::vec3 ghSide = ghSideRaw * sx;
        side.glenoidUp = ghUp;
        side.glenoidSide = ghSide;
        side.glenoidRotation = glm::normalize(
            glm::quat_cast(glm::mat3(ghNormal, ghUp, ghSideRaw)));
        side.glenoidFrame = makeFrame(ghNormal, ghUp, ghSideRaw);
        const float headR = side.humeralHeadRadius;
        const float jointGap = 0.0032f * base;
        side.ghJointGap = jointGap;
        side.glenoidSocketCenter = side.humeralHeadCenter;
        side.glenoidOuterCenter = side.humeralHeadCenter -
            ghNormal * (0.0330f * base);
        side.glenoidOuterRadii = glm::vec3(
            0.0300f * base * (0.95f + 0.05f * shoulderW),
            0.0360f * base * (0.94f + 0.06f * robust),
            0.0320f * base * (0.94f + 0.06f * shoulderW));
        const float cutDepth = headR + jointGap;
        side.glenoidCutRadii = glm::vec3(
            cutDepth, cutDepth * 1.10f, cutDepth * 1.04f);
        side.glenoidCenter = side.humeralHeadCenter -
            ghNormal * cutDepth;
        side.glenoidNeck = side.humeralHeadCenter -
            ghNormal * (0.0520f * base);
        side.glenoidSuperiorRim = side.glenoidCenter +
            ghUp * (0.0170f * base) + ghNormal * (0.0010f * base);
        side.glenoidInferiorRim = side.glenoidCenter -
            ghUp * (0.0190f * base) + ghNormal * (0.0010f * base);
        side.glenoidAnteriorRim = side.glenoidCenter +
            ghSide * (0.0145f * base) + ghNormal * (0.0010f * base);
        side.glenoidPosteriorRim = side.glenoidCenter -
            ghSide * (0.0160f * base) + ghNormal * (0.0010f * base);
        side.supraglenoidTubercle = side.glenoidSuperiorRim +
            ghUp * (0.0045f * base) - ghNormal * (0.0015f * base);
        side.infraglenoidTubercle = side.glenoidInferiorRim -
            ghUp * (0.0060f * base) - ghNormal * (0.0015f * base);
        side.ghJointCenter = side.humeralHeadCenter -
            ghNormal * (headR + jointGap * 0.5f);
        side.glenoidDepth = 0.0320f * base;

        // Scapulothoracic close approximation from Task 06 rib shafts.
        float best = 1.0e9f;
        glm::vec3 bestRib = side.anteriorSurfaceCenter +
            glm::vec3(0.0f, 0.0f, 0.045f);
        for (int rl = 1; rl <= 8; ++rl) {
            const auto rib = CharacterThoracicCageLandmarks::ribShape(
                thoracic, rl, left);
            for (int k = 0; k <= 24; ++k) {
                const float t = static_cast<float>(k) / 24.0f;
                const glm::vec3 p =
                    CharacterThoracicCageLandmarks::sampleShaft(rib, t);
                const float d = glm::length(side.anteriorSurfaceCenter - p);
                if (d < best) {
                    best = d;
                    bestRib = p;
                }
            }
        }
        side.scapulothoracicContactPoint =
            side.anteriorSurfaceCenter - glm::vec3(0.0f, 0.0f, 0.010f * base);
        side.scapulothoracicThoracicPoint = bestRib;
        side.scapulothoracicGap =
            glm::length(bestRib - side.anteriorSurfaceCenter);

        // Muscle and ligament attachment landmarks.
        side.trapeziusInsertion = side.spineMid;
        side.levatorScapulaeInsertion = glm::mix(
            side.superiorAngle, side.medialBorderSuperior, 0.35f);
        side.rhomboidMinorInsertion = glm::mix(
            side.medialBorderSuperior, side.medialBorderMid, 0.58f);
        side.rhomboidMajorInsertion = glm::mix(
            side.medialBorderMid, side.medialBorderInferior, 0.55f);
        side.serratusAnteriorInsertionSuperior =
            glm::mix(side.superiorAngle, side.medialBorderSuperior, 0.55f) +
            glm::vec3(0.0f, 0.0f, 0.005f * base);
        side.serratusAnteriorInsertionMid = side.medialBorderMid +
            glm::vec3(0.0f, 0.0f, 0.0055f * base);
        side.serratusAnteriorInsertionInferior =
            glm::mix(side.medialBorderInferior, side.inferiorAngle, 0.55f) +
            glm::vec3(0.0f, 0.0f, 0.0050f * base);
        side.pectoralisMinorInsertion = glm::mix(
            side.coracoidBend, side.coracoidTip, 0.58f);
        side.deltoidClavicleOrigin =
            samplePolyline(side.clavicleShaft, 0.80f) +
            glm::vec3(0.0f, -0.0015f * base, 0.0040f * base);
        side.deltoidAcromionOrigin = glm::mix(
            side.acromionCenter, side.acromionTip, 0.42f) +
            glm::vec3(0.0f, 0.0010f * base, 0.0040f * base);
        side.supraspinatusOrigin = side.supraspinousFossaCenter;
        side.infraspinatusOrigin = side.infraspinousFossaCenter;
        side.teresMinorOrigin = side.infraspinousFossaCenter +
            glm::vec3(sx * 0.012f * base, 0.006f * base, 0.0025f * base);
        side.subscapularisOrigin = side.subscapularFossaCenter;
        side.teresMajorOrigin = glm::mix(
            side.inferiorAngle, side.lateralBorderInferior, 0.45f);
        side.pectoralisMajorClavicleOrigin =
            samplePolyline(side.clavicleShaft, 0.24f) +
            glm::vec3(0.0f, 0.0f, 0.0040f * base);
        side.deltoidSpineOrigin = glm::mix(
            side.spineMid, side.spineLateralRoot, 0.55f);
        const auto rib3 =
            CharacterThoracicCageLandmarks::ribShape(thoracic, 3, left);
        const auto rib5 =
            CharacterThoracicCageLandmarks::ribShape(thoracic, 5, left);
        side.pectoralisMinorOrigin = CharacterThoracicCageLandmarks::sampleShaft(
            rib3, 0.86f);
        side.serratusAnteriorOrigin = CharacterThoracicCageLandmarks::sampleShaft(
            rib5, 0.55f);
        side.bicepsLongHeadOrigin = side.supraglenoidTubercle;
        side.bicepsShortHeadOrigin = side.coracoidTip;
        side.coracobrachialisOrigin = side.coracoidTip;
        side.tricepsLongHeadOrigin = side.infraglenoidTubercle;

        // Humeral landmarks matching CharacterSkeletalGeometry's unchanged
        // humerus construction (used only for attachment validation/footprints).
        const float humeralRadial = base * std::pow(robust, 0.55f);
        side.greaterTubercle = side.humeralHeadCenter +
            glm::vec3(sx * 0.013f * base, 0.004f * base, 0.006f * base);
        side.lesserTubercle = side.humeralHeadCenter +
            glm::vec3(-sx * 0.003f * base, -0.002f * base, 0.014f * base);
        const glm::vec3 shaftTop =
            J + glm::vec3(sx * 0.004f * base, -0.040f * base, 0.0f);
        const glm::vec3 shaftMid =
            glm::mix(J, elbow, 0.55f) +
            glm::vec3(sx * 0.001f * base, 0.0f, -0.002f * base);
        side.deltoidTuberosity = shaftMid +
            glm::vec3(sx * 0.009f * base, 0.010f * base, 0.004f * base);
        side.deltoidInsertion = side.deltoidTuberosity +
            glm::vec3(sx * 0.004f * base, 0.0f, 0.0f);
        side.supraspinatusInsertion = side.greaterTubercle +
            glm::vec3(0.0f, 0.009f * base, -0.002f * base);
        side.infraspinatusInsertion = side.greaterTubercle +
            glm::vec3(0.0f, 0.002f * base, -0.009f * base);
        side.teresMinorInsertion = side.greaterTubercle +
            glm::vec3(0.0f, -0.008f * base, -0.007f * base);
        side.subscapularisInsertion = side.lesserTubercle +
            glm::vec3(0.0f, 0.0f, 0.006f * base);
        side.teresMajorInsertion =
            glm::mix(shaftTop, shaftMid, 0.08f) +
            glm::vec3(-sx * 0.008f * base, 0.0f, 0.008f * base);
        side.pectoralisMajorInsertion =
            glm::mix(shaftTop, shaftMid, 0.18f) +
            glm::vec3(sx * 0.006f * base, 0.0f, 0.010f * base);
        side.latissimusDorsiInsertion =
            glm::mix(shaftTop, shaftMid, 0.10f) +
            glm::vec3(-sx * 0.002f * base, 0.0f, 0.011f * base);
        side.coracobrachialisInsertion =
            glm::mix(shaftTop, shaftMid, 0.55f) +
            glm::vec3(-sx * 0.010f * base, 0.0f, 0.004f * base);
        (void)humeralRadial;
    }
    return out;
}

bool CharacterShoulderGirdleLandmarks::landmarkPoint(
    const Layout& layout, const char* key, glm::vec3& out) {
    if (!key || !*key) return false;
    const std::string k(key);
    if (k == "suprasternal_notch") {
        out = layout.suprasternalNotch;
        return true;
    }
    int sideIndex = -1;
    std::string token = k;
    if (k.rfind("left.", 0) == 0) {
        sideIndex = 0;
        token = k.substr(5);
    } else if (k.rfind("right.", 0) == 0) {
        sideIndex = 1;
        token = k.substr(6);
    }
    if (sideIndex < 0) return false;
    const Side& s = layout.sides[static_cast<size_t>(sideIndex)];
    if (token == "clavicle.sternal_end") out = s.sternalEnd;
    else if (token == "clavicle.acromial_end") out = s.acromialEnd;
    else if (token == "clavicle.midshaft") out = s.clavicleMidShaft;
    else if (token == "clavicle.conoid_tubercle") out = s.conoidTubercle;
    else if (token == "clavicle.trapezoid_line") out = s.trapezoidLineMid;
    else if (token == "clavicle.subclavian_groove") out = s.subclavianGrooveCenter;
    else if (token == "clavicle.costoclavicular_impression") out = s.costoclavicularImpression;
    else if (token == "sc_joint") out = s.scJointCenter;
    else if (token == "ac_joint") out = s.acJointCenter;
    else if (token == "scapula.superior_angle") out = s.superiorAngle;
    else if (token == "scapula.inferior_angle") out = s.inferiorAngle;
    else if (token == "scapula.medial_border") out = s.medialBorderMid;
    else if (token == "scapula.lateral_border") out = s.lateralBorderMid;
    else if (token == "scapula.spine_mid") out = s.spineMid;
    else if (token == "scapula.supraspinous_fossa") out = s.supraspinousFossaCenter;
    else if (token == "scapula.infraspinous_fossa") out = s.infraspinousFossaCenter;
    else if (token == "scapula.subscapular_fossa") out = s.subscapularFossaCenter;
    else if (token == "scapula.suprascapular_notch") out = s.suprascapularNotch;
    else if (token == "scapula.spinoglenoid_notch") out = s.spinoglenoidNotch;
    else if (token == "acromion") out = s.acromionCenter;
    else if (token == "acromion.tip") out = s.acromionTip;
    else if (token == "acromion.angle") out = s.acromialAngle;
    else if (token == "acromion.facet") out = s.acromionFacet;
    else if (token == "coracoid.base") out = s.coracoidBase;
    else if (token == "coracoid.bend") out = s.coracoidBend;
    else if (token == "coracoid.tip") out = s.coracoidTip;
    else if (token == "glenoid.center") out = s.glenoidCenter;
    else if (token == "glenoid.socket") out = s.glenoidSocketCenter;
    else if (token == "glenoid.superior_rim") out = s.glenoidSuperiorRim;
    else if (token == "glenoid.inferior_rim") out = s.glenoidInferiorRim;
    else if (token == "glenoid.anterior_rim") out = s.glenoidAnteriorRim;
    else if (token == "glenoid.posterior_rim") out = s.glenoidPosteriorRim;
    else if (token == "supraglenoid_tubercle") out = s.supraglenoidTubercle;
    else if (token == "infraglenoid_tubercle") out = s.infraglenoidTubercle;
    else if (token == "gh_joint") out = s.ghJointCenter;
    else if (token == "humeral_head") out = s.humeralHeadCenter;
    else if (token == "scapulothoracic") out = s.scapulothoracicContactPoint;
    else if (token == "attachment.deltoid") out = s.deltoidInsertion;
    else if (token == "attachment.supraspinatus") out = s.supraspinatusInsertion;
    else if (token == "attachment.infraspinatus") out = s.infraspinatusInsertion;
    else if (token == "attachment.teres_minor") out = s.teresMinorInsertion;
    else if (token == "attachment.subscapularis") out = s.subscapularisInsertion;
    else if (token == "attachment.teres_major") out = s.teresMajorInsertion;
    else if (token == "attachment.pectoralis_major") out = s.pectoralisMajorInsertion;
    else if (token == "attachment.latissimus") out = s.latissimusDorsiInsertion;
    else if (token == "attachment.coracobrachialis") out = s.coracobrachialisInsertion;
    else return false;
    return true;
}

std::vector<std::string>
CharacterShoulderGirdleLandmarks::landmarkKeys() {
    static const std::vector<std::string> tokens = {
        "clavicle.sternal_end", "clavicle.acromial_end",
        "clavicle.midshaft", "clavicle.conoid_tubercle",
        "clavicle.trapezoid_line", "clavicle.subclavian_groove",
        "clavicle.costoclavicular_impression", "sc_joint", "ac_joint",
        "scapula.superior_angle", "scapula.inferior_angle",
        "scapula.medial_border", "scapula.lateral_border",
        "scapula.spine_mid", "scapula.supraspinous_fossa",
        "scapula.infraspinous_fossa", "scapula.subscapular_fossa",
        "scapula.suprascapular_notch", "scapula.spinoglenoid_notch",
        "acromion", "acromion.tip", "acromion.angle", "acromion.facet",
        "coracoid.base", "coracoid.bend", "coracoid.tip",
        "glenoid.center", "glenoid.socket", "glenoid.superior_rim",
        "glenoid.inferior_rim", "glenoid.anterior_rim",
        "glenoid.posterior_rim", "supraglenoid_tubercle",
        "infraglenoid_tubercle", "gh_joint", "humeral_head",
        "scapulothoracic", "attachment.deltoid",
        "attachment.supraspinatus", "attachment.infraspinatus",
        "attachment.teres_minor", "attachment.subscapularis",
        "attachment.teres_major", "attachment.pectoralis_major",
        "attachment.latissimus", "attachment.coracobrachialis"};
    std::vector<std::string> keys;
    keys.reserve(2u * tokens.size() + 1u);
    keys.push_back("suprasternal_notch");
    for (const std::string& token : tokens) {
        keys.push_back("left." + token);
        keys.push_back("right." + token);
    }
    return keys;
}
