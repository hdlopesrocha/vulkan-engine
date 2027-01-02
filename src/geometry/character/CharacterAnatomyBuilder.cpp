#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterBrainGeometry.hpp"
#include "src/geometry/character/CharacterDentitionGeometry.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterThoracicCageGeometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/BiomechanicalPoseSolver.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterMuscleActivationSolver.hpp"
#include "src/core/character/AdiposeCompartmentCatalogue.hpp"
#include "src/core/character/CardiopulmonaryCatalogue.hpp"
#include "src/core/character/DigestiveCatalogue.hpp"
#include "src/core/character/SkinAppendageCatalogue.hpp"
#include "src/core/character/CharacterNailFrame.hpp"
#include "src/core/character/FacialLandmarks.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

constexpr float kPi = glm::pi<float>();
constexpr float kReferenceHeight = 1.75f;

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

float hashUnit(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return static_cast<float>(x & 0x00FFFFFFu) / 16777215.0f;
}

int toeDigitForBone(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftHalluxProximal:
        case CharacterBoneId::LeftHalluxDistal:
        case CharacterBoneId::RightHalluxProximal:
        case CharacterBoneId::RightHalluxDistal: return 0;
        case CharacterBoneId::LeftToe2Proximal:
        case CharacterBoneId::LeftToe2Middle:
        case CharacterBoneId::LeftToe2Distal:
        case CharacterBoneId::RightToe2Proximal:
        case CharacterBoneId::RightToe2Middle:
        case CharacterBoneId::RightToe2Distal: return 1;
        case CharacterBoneId::LeftToe3Proximal:
        case CharacterBoneId::LeftToe3Middle:
        case CharacterBoneId::LeftToe3Distal:
        case CharacterBoneId::RightToe3Proximal:
        case CharacterBoneId::RightToe3Middle:
        case CharacterBoneId::RightToe3Distal: return 2;
        case CharacterBoneId::LeftToe4Proximal:
        case CharacterBoneId::LeftToe4Middle:
        case CharacterBoneId::LeftToe4Distal:
        case CharacterBoneId::RightToe4Proximal:
        case CharacterBoneId::RightToe4Middle:
        case CharacterBoneId::RightToe4Distal: return 3;
        case CharacterBoneId::LeftToe5Proximal:
        case CharacterBoneId::LeftToe5Middle:
        case CharacterBoneId::LeftToe5Distal:
        case CharacterBoneId::RightToe5Proximal:
        case CharacterBoneId::RightToe5Middle:
        case CharacterBoneId::RightToe5Distal: return 4;
        default: return -1;
    }
}

glm::quat rotX(float radians) {
    return glm::angleAxis(radians, glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::quat rotY(float radians) {
    return glm::angleAxis(radians, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::quat rotZ(float radians) {
    return glm::angleAxis(radians, glm::vec3(0.0f, 0.0f, 1.0f));
}

glm::quat rotationFromYTo(const glm::vec3& direction) {
    const float len = glm::length(direction);
    if (len < 1.0e-7f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 d = direction / len;
    if (d.y < -0.9999f) {
        return glm::angleAxis(kPi, glm::vec3(1.0f, 0.0f, 0.0f));
    }
    return glm::normalize(glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), d));
}


CharacterRegion regionForBone(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::Skull:
        case CharacterBoneId::Cervical1:
        case CharacterBoneId::Cervical2:
        case CharacterBoneId::Cervical3:
            return CharacterRegion::Head;
        case CharacterBoneId::Mandible: return CharacterRegion::Mouth;
        case CharacterBoneId::Neck: return CharacterRegion::Neck;
        case CharacterBoneId::Chest:
        case CharacterBoneId::Thoracic1:
        case CharacterBoneId::Thoracic2:
        case CharacterBoneId::Thoracic3:
        case CharacterBoneId::LeftClavicle:
        case CharacterBoneId::RightClavicle:
        case CharacterBoneId::LeftScapula:
        case CharacterBoneId::RightScapula:
        case CharacterBoneId::LeftRibsUpper:
        case CharacterBoneId::LeftRibsLower:
        case CharacterBoneId::RightRibsUpper:
        case CharacterBoneId::RightRibsLower:
        case CharacterBoneId::Sternum:
            return CharacterRegion::Thorax;
        case CharacterBoneId::Spine:
        case CharacterBoneId::Lumbar1:
        case CharacterBoneId::Lumbar2:
        case CharacterBoneId::Lumbar3:
            return CharacterRegion::Abdomen;
        case CharacterBoneId::Pelvis:
        case CharacterBoneId::Sacrum:
            return CharacterRegion::Pelvis;
        case CharacterBoneId::LeftShoulder:
        case CharacterBoneId::LeftHumerus:
            return CharacterRegion::LeftUpperArm;
        case CharacterBoneId::LeftElbow:
        case CharacterBoneId::LeftRadius:
        case CharacterBoneId::LeftUlna:
            return CharacterRegion::LeftForearm;
        case CharacterBoneId::RightShoulder:
        case CharacterBoneId::RightHumerus:
            return CharacterRegion::RightUpperArm;
        case CharacterBoneId::RightElbow:
        case CharacterBoneId::RightRadius:
        case CharacterBoneId::RightUlna:
            return CharacterRegion::RightForearm;
        case CharacterBoneId::LeftHip:
        case CharacterBoneId::LeftFemur:
            return CharacterRegion::LeftThigh;
        case CharacterBoneId::LeftKnee:
        case CharacterBoneId::LeftPatella:
        case CharacterBoneId::LeftTibia:
        case CharacterBoneId::LeftFibula:
            return CharacterRegion::LeftLowerLeg;
        case CharacterBoneId::RightHip:
        case CharacterBoneId::RightFemur:
            return CharacterRegion::RightThigh;
        case CharacterBoneId::RightKnee:
        case CharacterBoneId::RightPatella:
        case CharacterBoneId::RightTibia:
        case CharacterBoneId::RightFibula:
            return CharacterRegion::RightLowerLeg;
        case CharacterBoneId::LeftAnkle:
        case CharacterBoneId::LeftTarsals:
            return CharacterRegion::LeftFoot;
        case CharacterBoneId::RightAnkle:
        case CharacterBoneId::RightTarsals:
            return CharacterRegion::RightFoot;
        case CharacterBoneId::LeftMetacarpal1:
            return CharacterRegion::LeftThumb;
        case CharacterBoneId::LeftMetacarpal2:
            return CharacterRegion::LeftIndexFinger;
        case CharacterBoneId::LeftMetacarpal3:
            return CharacterRegion::LeftMiddleFinger;
        case CharacterBoneId::LeftMetacarpal4:
            return CharacterRegion::LeftRingFinger;
        case CharacterBoneId::LeftMetacarpal5:
            return CharacterRegion::LeftLittleFinger;
        case CharacterBoneId::RightMetacarpal1:
            return CharacterRegion::RightThumb;
        case CharacterBoneId::RightMetacarpal2:
            return CharacterRegion::RightIndexFinger;
        case CharacterBoneId::RightMetacarpal3:
            return CharacterRegion::RightMiddleFinger;
        case CharacterBoneId::RightMetacarpal4:
            return CharacterRegion::RightRingFinger;
        case CharacterBoneId::RightMetacarpal5:
            return CharacterRegion::RightLittleFinger;
        case CharacterBoneId::LeftMetatarsal1:
        case CharacterBoneId::LeftMetatarsal2:
        case CharacterBoneId::LeftMetatarsal3:
        case CharacterBoneId::LeftMetatarsal4:
        case CharacterBoneId::LeftMetatarsal5:
            return CharacterRegion::LeftFootToes;
        case CharacterBoneId::RightMetatarsal1:
        case CharacterBoneId::RightMetatarsal2:
        case CharacterBoneId::RightMetatarsal3:
        case CharacterBoneId::RightMetatarsal4:
        case CharacterBoneId::RightMetatarsal5:
            return CharacterRegion::RightFootToes;
        default: break;
    }
    if (characterBoneIsToe(bone))
        return characterBoneIsLeft(bone) ? CharacterRegion::LeftFootToes
                                         : CharacterRegion::RightFootToes;
    if (characterBoneIsLeft(bone)) {
        if (bone >= CharacterBoneId::LeftThumbProximal &&
            bone <= CharacterBoneId::LeftLittleDistal) {
            const uint32_t v = static_cast<uint32_t>(bone);
            if (v <= static_cast<uint32_t>(CharacterBoneId::LeftThumbDistal))
                return CharacterRegion::LeftThumb;
            if (v <= static_cast<uint32_t>(CharacterBoneId::LeftIndexDistal))
                return CharacterRegion::LeftIndexFinger;
            if (v <= static_cast<uint32_t>(CharacterBoneId::LeftMiddleDistal))
                return CharacterRegion::LeftMiddleFinger;
            if (v <= static_cast<uint32_t>(CharacterBoneId::LeftRingDistal))
                return CharacterRegion::LeftRingFinger;
            return CharacterRegion::LeftLittleFinger;
        }
        return CharacterRegion::LeftHand;
    }
    const uint32_t v = static_cast<uint32_t>(bone);
    if (v >= static_cast<uint32_t>(CharacterBoneId::RightThumbProximal) &&
        v <= static_cast<uint32_t>(CharacterBoneId::RightLittleDistal)) {
        if (v <= static_cast<uint32_t>(CharacterBoneId::RightThumbDistal))
            return CharacterRegion::RightThumb;
        if (v <= static_cast<uint32_t>(CharacterBoneId::RightIndexDistal))
            return CharacterRegion::RightIndexFinger;
        if (v <= static_cast<uint32_t>(CharacterBoneId::RightMiddleDistal))
            return CharacterRegion::RightMiddleFinger;
        if (v <= static_cast<uint32_t>(CharacterBoneId::RightRingDistal))
            return CharacterRegion::RightRingFinger;
        return CharacterRegion::RightLittleFinger;
    }
    return CharacterRegion::RightHand;
}

CharacterBoneId mirrorBone(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftShoulder: return CharacterBoneId::RightShoulder;
        case CharacterBoneId::LeftElbow: return CharacterBoneId::RightElbow;
        case CharacterBoneId::LeftWrist: return CharacterBoneId::RightWrist;
        case CharacterBoneId::LeftHip: return CharacterBoneId::RightHip;
        case CharacterBoneId::LeftKnee: return CharacterBoneId::RightKnee;
        case CharacterBoneId::LeftAnkle: return CharacterBoneId::RightAnkle;
        case CharacterBoneId::LeftClavicle: return CharacterBoneId::RightClavicle;
        case CharacterBoneId::LeftScapula: return CharacterBoneId::RightScapula;
        case CharacterBoneId::LeftHumerus: return CharacterBoneId::RightHumerus;
        case CharacterBoneId::LeftRadius: return CharacterBoneId::RightRadius;
        case CharacterBoneId::LeftUlna: return CharacterBoneId::RightUlna;
        case CharacterBoneId::LeftCarpals: return CharacterBoneId::RightCarpals;
        case CharacterBoneId::LeftMetacarpal1: return CharacterBoneId::RightMetacarpal1;
        case CharacterBoneId::LeftMetacarpal2: return CharacterBoneId::RightMetacarpal2;
        case CharacterBoneId::LeftMetacarpal3: return CharacterBoneId::RightMetacarpal3;
        case CharacterBoneId::LeftMetacarpal4: return CharacterBoneId::RightMetacarpal4;
        case CharacterBoneId::LeftMetacarpal5: return CharacterBoneId::RightMetacarpal5;
        case CharacterBoneId::LeftThumbProximal: return CharacterBoneId::RightThumbProximal;
        case CharacterBoneId::LeftThumbDistal: return CharacterBoneId::RightThumbDistal;
        case CharacterBoneId::LeftIndexProximal: return CharacterBoneId::RightIndexProximal;
        case CharacterBoneId::LeftIndexMiddle: return CharacterBoneId::RightIndexMiddle;
        case CharacterBoneId::LeftIndexDistal: return CharacterBoneId::RightIndexDistal;
        case CharacterBoneId::LeftMiddleProximal: return CharacterBoneId::RightMiddleProximal;
        case CharacterBoneId::LeftMiddleMiddle: return CharacterBoneId::RightMiddleMiddle;
        case CharacterBoneId::LeftMiddleDistal: return CharacterBoneId::RightMiddleDistal;
        case CharacterBoneId::LeftRingProximal: return CharacterBoneId::RightRingProximal;
        case CharacterBoneId::LeftRingMiddle: return CharacterBoneId::RightRingMiddle;
        case CharacterBoneId::LeftRingDistal: return CharacterBoneId::RightRingDistal;
        case CharacterBoneId::LeftLittleProximal: return CharacterBoneId::RightLittleProximal;
        case CharacterBoneId::LeftLittleMiddle: return CharacterBoneId::RightLittleMiddle;
        case CharacterBoneId::LeftLittleDistal: return CharacterBoneId::RightLittleDistal;
        case CharacterBoneId::LeftFemur: return CharacterBoneId::RightFemur;
        case CharacterBoneId::LeftPatella: return CharacterBoneId::RightPatella;
        case CharacterBoneId::LeftTibia: return CharacterBoneId::RightTibia;
        case CharacterBoneId::LeftFibula: return CharacterBoneId::RightFibula;
        case CharacterBoneId::LeftTarsals: return CharacterBoneId::RightTarsals;
        case CharacterBoneId::LeftMetatarsal1: return CharacterBoneId::RightMetatarsal1;
        case CharacterBoneId::LeftMetatarsal2: return CharacterBoneId::RightMetatarsal2;
        case CharacterBoneId::LeftMetatarsal3: return CharacterBoneId::RightMetatarsal3;
        case CharacterBoneId::LeftMetatarsal4: return CharacterBoneId::RightMetatarsal4;
        case CharacterBoneId::LeftMetatarsal5: return CharacterBoneId::RightMetatarsal5;
        case CharacterBoneId::LeftHalluxProximal: return CharacterBoneId::RightHalluxProximal;
        case CharacterBoneId::LeftHalluxDistal: return CharacterBoneId::RightHalluxDistal;
        case CharacterBoneId::LeftToe2Proximal: return CharacterBoneId::RightToe2Proximal;
        case CharacterBoneId::LeftToe2Middle: return CharacterBoneId::RightToe2Middle;
        case CharacterBoneId::LeftToe2Distal: return CharacterBoneId::RightToe2Distal;
        case CharacterBoneId::LeftToe3Proximal: return CharacterBoneId::RightToe3Proximal;
        case CharacterBoneId::LeftToe3Middle: return CharacterBoneId::RightToe3Middle;
        case CharacterBoneId::LeftToe3Distal: return CharacterBoneId::RightToe3Distal;
        case CharacterBoneId::LeftToe4Proximal: return CharacterBoneId::RightToe4Proximal;
        case CharacterBoneId::LeftToe4Middle: return CharacterBoneId::RightToe4Middle;
        case CharacterBoneId::LeftToe4Distal: return CharacterBoneId::RightToe4Distal;
        case CharacterBoneId::LeftToe5Proximal: return CharacterBoneId::RightToe5Proximal;
        case CharacterBoneId::LeftToe5Middle: return CharacterBoneId::RightToe5Middle;
        case CharacterBoneId::LeftToe5Distal: return CharacterBoneId::RightToe5Distal;
        default: return bone;
    }
}

CharacterPrimitive makePrimitive(CharacterPrimitiveKind kind,
                                 const glm::vec3& center,
                                 const glm::quat& rotation,
                                 const glm::vec3& radii,
                                 CharacterMaterialStyle style,
                                 AnatomicalLayer layer, CharacterRegion region,
                                 CharacterBoneId bone, float blendRadius = 0.0f,
                                 float bevel = 0.0f) {
    CharacterPrimitive p;
    p.kind = kind;
    p.center = center;
    p.rotation = glm::normalize(rotation);
    p.radii = radii;
    p.style = style;
    p.layer = layer;
    p.region = region;
    p.bone = bone;
    p.blendRadius = blendRadius;
    p.bevel = bevel;
    return p;
}

CharacterPrimitive capsulePrimitive(const glm::vec3& a, const glm::vec3& b,
                                    float radiusA, float radiusB,
                                    CharacterMaterialStyle style,
                                    AnatomicalLayer layer, CharacterRegion region,
                                    CharacterBoneId bone,
                                    float blendRadius = 0.0f) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    const glm::vec3 center = (a + b) * 0.5f;
    const glm::vec3 dir = len > 1.0e-7f ? d / len : glm::vec3(0.0f, 1.0f, 0.0f);
    return makePrimitive(CharacterPrimitiveKind::TaperedCapsule, center,
                         rotationFromYTo(dir),
                         {std::max(radiusA, 1.0e-4f),
                          std::max(radiusB, 1.0e-4f),
                          std::max(len * 0.5f, 0.002f)},
                         style, layer, region, bone, blendRadius);
}

CharacterPrimitive ellipsoidPrimitive(const glm::vec3& center,
                                      const glm::vec3& radii,
                                      CharacterMaterialStyle style,
                                      AnatomicalLayer layer,
                                      CharacterRegion region,
                                      CharacterBoneId bone,
                                      const glm::quat& rotation =
                                          glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                      float blendRadius = 0.0f) {
    return makePrimitive(CharacterPrimitiveKind::Ellipsoid, center, rotation,
                         radii, style, layer, region, bone, blendRadius);
}

CharacterPrimitive boxPrimitive(const glm::vec3& center,
                                const glm::vec3& halfExtents,
                                float bevel, CharacterMaterialStyle style,
                                AnatomicalLayer layer, CharacterRegion region,
                                CharacterBoneId bone,
                                const glm::quat& rotation =
                                    glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                float blendRadius = 0.0f) {
    return makePrimitive(CharacterPrimitiveKind::RoundedBox, center, rotation,
                         halfExtents, style, layer, region, bone, blendRadius,
                         bevel);
}

CharacterPrimitive curvedPlatePrimitive(const glm::vec3& center,
                                        float halfWidth, float halfLength,
                                        float halfThickness,
                                        const glm::vec2& curvature,
                                        const glm::quat& rotation,
                                        CharacterMaterialStyle style,
                                        AnatomicalLayer layer,
                                        CharacterRegion region,
                                        CharacterBoneId bone,
                                        float blendRadius = 0.0f) {
    CharacterPrimitive p = makePrimitive(
        CharacterPrimitiveKind::CurvedPlate, center, rotation,
        {std::max(halfWidth, 1.0e-4f), std::max(halfLength, 1.0e-4f),
         std::max(halfThickness, 2.0e-4f)},
        style, layer, region, bone, blendRadius);
    p.curvature = glm::clamp(curvature, 0.0f, 0.45f);
    p.profilePower = 2.35f;
    p.sweepCapScale = 1.0f;
    p.bevel = std::clamp(halfThickness * 0.45f, 0.00015f, 0.0007f);
    return p;
}

CharacterPrimitive spherePrimitive(const glm::vec3& center, float radius,
                                   CharacterMaterialStyle style,
                                   AnatomicalLayer layer,
                                   CharacterRegion region,
                                   CharacterBoneId bone,
                                   float blendRadius = 0.0f) {
    return makePrimitive(CharacterPrimitiveKind::Sphere, center,
                         glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                         glm::vec3(std::max(radius, 1.0e-4f)), style, layer,
                         region, bone, blendRadius);
}

// Curved swept SDF with variable elliptical cross-sections. Samples are
// supplied in authoring/world space; they are stored relative to the centroid
// in primitive-local space so the owning bone delta can move/rotate the whole
// structure rigidly while the aggregate center/radii remain meaningful for
// diagnostics, legacy consumers and tests.
CharacterPrimitive sweptTubePrimitive(
    std::vector<CharacterSweepSample> samples, CharacterMaterialStyle style,
    AnatomicalLayer layer, CharacterRegion region, CharacterBoneId bone,
    float blendRadius = 0.0f, float profilePower = 2.0f,
    float sweepCapScale = 1.0f) {
    if (samples.size() < 2) {
        if (samples.empty()) {
            return spherePrimitive(glm::vec3(0.0f), 0.01f, style, layer, region,
                                   bone, blendRadius);
        }
        const glm::vec3 c = samples[0].position;
        const float r = std::max(0.5f * (samples[0].radii.x +
                                         samples[0].radii.y), 0.001f);
        CharacterPrimitive fallback = spherePrimitive(c, r, style, layer, region,
                                                      bone, blendRadius);
        fallback.kind = CharacterPrimitiveKind::SweptTube;
        fallback.center = c;
        fallback.radii = glm::vec3(samples[0].radii.x, samples[0].radii.y, r);
        samples[0].position = glm::vec3(0.0f);
        fallback.sweep = std::move(samples);
        fallback.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
        fallback.sweepCapScale = std::clamp(sweepCapScale, 0.05f, 1.5f);
        return fallback;
    }
    glm::vec3 centroid(0.0f);
    double widthSum = 0.0;
    double thickSum = 0.0;
    double length = 0.0;
    for (size_t i = 0; i < samples.size(); ++i) {
        CharacterSweepSample& sample = samples[i];
        sample.position = glm::vec3(
            std::isfinite(sample.position.x) ? sample.position.x : 0.0f,
            std::isfinite(sample.position.y) ? sample.position.y : 0.0f,
            std::isfinite(sample.position.z) ? sample.position.z : 0.0f);
        sample.radii.x = std::isfinite(sample.radii.x)
            ? std::max(sample.radii.x, 5.0e-6f) : 0.002f;
        sample.radii.y = std::isfinite(sample.radii.y)
            ? std::max(sample.radii.y, 5.0e-6f) : 0.002f;
        if (!std::isfinite(sample.normal.x) ||
            !std::isfinite(sample.normal.y) ||
            !std::isfinite(sample.normal.z))
            sample.normal = glm::vec3(0.0f);
        centroid += sample.position;
        widthSum += sample.radii.x;
        thickSum += sample.radii.y;
        if (i > 0) length += glm::length(sample.position - samples[i - 1].position);
    }
    const float inv = 1.0f / static_cast<float>(samples.size());
    centroid *= inv;
    const float meanWidth = static_cast<float>(widthSum * inv);
    const float meanThick = static_cast<float>(thickSum * inv);
    const float halfLength = static_cast<float>(std::max(length * 0.5, 0.002));
    CharacterPrimitive p = makePrimitive(
        CharacterPrimitiveKind::SweptTube, centroid,
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        glm::vec3(meanWidth, meanThick, halfLength), style, layer, region, bone,
        blendRadius);
    p.sweep.reserve(samples.size());
    for (CharacterSweepSample sample : samples) {
        sample.position -= centroid;
        p.sweep.push_back(sample);
    }
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(sweepCapScale, 0.05f, 1.5f);
    return p;
}

glm::vec3 catmullRomPoint(const glm::vec3& p0, const glm::vec3& p1,
                          const glm::vec3& p2, const glm::vec3& p3, float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

std::vector<glm::vec3> resamplePath(const std::vector<glm::vec3>& control,
                                    int sampleCount) {
    std::vector<glm::vec3> out;
    if (control.empty()) return out;
    if (control.size() == 1) {
        out.assign(static_cast<size_t>(std::max(sampleCount, 1)), control[0]);
        return out;
    }
    const int n = std::max(sampleCount, 2);
    out.reserve(static_cast<size_t>(n));
    const size_t segments = control.size() - 1;
    for (int i = 0; i < n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n - 1);
        const float scaled = u * static_cast<float>(segments);
        const size_t seg = std::min<size_t>(
            static_cast<size_t>(scaled), segments - 1);
        const float local = scaled - static_cast<float>(seg);
        const glm::vec3& p1 = control[seg];
        const glm::vec3& p2 = control[std::min(seg + 1, control.size() - 1)];
        const glm::vec3& p0 = seg > 0 ? control[seg - 1] : p1;
        const glm::vec3& p3 = seg + 2 < control.size() ? control[seg + 2] : p2;
        out.push_back(catmullRomPoint(p0, p1, p2, p3, local));
    }
    out.front() = control.front();
    out.back() = control.back();
    return out;
}

float smoothProfileAt(const std::vector<float>& profile, float t) {
    if (profile.empty()) return 1.0f;
    if (profile.size() == 1) return profile[0];
    const float scaled = clamp01(t) * static_cast<float>(profile.size() - 1);
    const size_t i0 = std::min<size_t>(static_cast<size_t>(scaled),
                                       profile.size() - 2);
    const float f = scaled - static_cast<float>(i0);
    const float smooth = f * f * (3.0f - 2.0f * f);
    return glm::mix(profile[i0], profile[i0 + 1], smooth);
}

std::vector<float> arcFractions(const std::vector<glm::vec3>& path) {
    std::vector<float> out(path.size(), 0.0f);
    if (path.size() < 2) return out;
    float total = 0.0f;
    for (size_t i = 1; i < path.size(); ++i)
        total += glm::length(path[i] - path[i - 1]);
    if (total < 1.0e-6f) {
        for (size_t i = 0; i < path.size(); ++i)
            out[i] = static_cast<float>(i) /
                     static_cast<float>(path.size() - 1);
        return out;
    }
    float acc = 0.0f;
    for (size_t i = 1; i < path.size(); ++i) {
        acc += glm::length(path[i] - path[i - 1]);
        out[i] = acc / total;
    }
    out.back() = 1.0f;
    return out;
}

glm::vec3 samplePathUniform(const std::vector<glm::vec3>& path, float u) {
    if (path.empty()) return glm::vec3(0.0f);
    if (path.size() == 1) return path.front();
    const float scaled = clamp01(u) * static_cast<float>(path.size() - 1);
    const size_t i = std::min<size_t>(static_cast<size_t>(scaled),
                                      path.size() - 2);
    return glm::mix(path[i], path[i + 1], scaled - static_cast<float>(i));
}

float muscleProfileAt(const std::vector<float>& profile, float t,
                      float bellyLengthScale) {
    if (profile.empty()) return 1.0f;
    const float base = smoothProfileAt(profile, t);
    if (profile.size() < 3 ||
        std::abs(bellyLengthScale - 1.0f) < 1.0e-4f)
        return base;
    size_t peakIndex = 0;
    for (size_t i = 1; i < profile.size(); ++i) {
        if (profile[i] > profile[peakIndex]) peakIndex = i;
    }
    const float peakT = static_cast<float>(peakIndex) /
                        static_cast<float>(profile.size() - 1);
    const float scale = std::clamp(bellyLengthScale, 0.75f, 1.30f);
    const float sourceT = clamp01(peakT + (t - peakT) / scale);
    const float warped = smoothProfileAt(profile, sourceT);
    const float interior = clamp01(std::sin(kPi * clamp01(t)) * 2.2f);
    return glm::mix(base, warped, interior);
}

struct CrossAspect {
    float width = 1.0f;      // lateral/tangential radius scale
    float thickness = 0.9f;  // radial/normal radius scale
};

// Cross-section orientation driven by the muscle's fibre architecture and
// aponeurosis coverage. Flat convergent/pennate sheets become broad and thin;
// fusiform bellies stay close to circular; sphincters flatten around orifices.
CrossAspect muscleCrossAspect(const MuscleDefinition& def,
                              float effectivePennationDeg) {
    float width = 1.0f;
    float thickness = 0.90f;
    switch (def.architecture) {
        case MuscleArchitecture::Fusiform:
            width = 1.04f; thickness = 0.94f; break;
        case MuscleArchitecture::ParallelStrap:
            width = 1.02f; thickness = 0.72f; break;
        case MuscleArchitecture::Convergent:
            width = 1.42f; thickness = 0.56f; break;
        case MuscleArchitecture::Unipennate:
            width = 1.18f; thickness = 0.68f; break;
        case MuscleArchitecture::Bipennate:
            width = 1.28f; thickness = 0.62f; break;
        case MuscleArchitecture::Multipennate:
            width = 1.36f; thickness = 0.58f; break;
        case MuscleArchitecture::Circular:
            width = 1.15f; thickness = 0.48f; break;
        case MuscleArchitecture::Sphincter:
            width = 1.08f; thickness = 0.44f; break;
        case MuscleArchitecture::Count:
            break;
    }
    const float flat = clamp01(def.aponeurosisFraction);
    width *= 1.0f + 0.22f * flat;
    thickness *= 1.0f - 0.18f * flat;
    const float s = std::sin(glm::radians(std::clamp(
        effectivePennationDeg, 0.0f, 55.0f)));
    width *= 1.0f + 0.22f * s;
    thickness *= 1.0f - 0.20f * s;
    return {std::clamp(width, 0.72f, 1.85f),
            std::clamp(thickness, 0.36f, 1.05f)};
}

glm::vec3 closestOnSegment(const glm::vec3& p, const glm::vec3& a,
                           const glm::vec3& b) {
    const glm::vec3 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    if (l2 < 1.0e-10f) return a;
    const float t = clamp01(glm::dot(p - a, ab) / l2);
    return a + ab * t;
}

struct HandDigitLayout {
    bool thumb = false;
    CharacterRegion region = CharacterRegion::LeftHand;
    CharacterBoneId metacarpal = CharacterBoneId::LeftMetacarpal1;
    CharacterBoneId proximal = CharacterBoneId::LeftThumbProximal;
    CharacterBoneId middle = CharacterBoneId::LeftThumbDistal;
    CharacterBoneId distal = CharacterBoneId::LeftThumbDistal;
    glm::vec3 mcp{0.0f};
    glm::vec3 pip{0.0f};
    glm::vec3 dip{0.0f};
    glm::vec3 dirProx{0.0f, -1.0f, 0.0f};
    glm::vec3 dirMid{0.0f, -1.0f, 0.0f};
    glm::vec3 dirDist{0.0f, -1.0f, 0.0f};
    float lenProx = 0.04f;
    float lenMid = 0.026f;
    float lenDist = 0.019f;
    float tipLen = 0.018f;
    const FingerParameters* parameters = nullptr;
};

struct FootToeLayout {
    bool hallux = false;
    CharacterRegion region = CharacterRegion::LeftFootToes;
    CharacterBoneId metacarpal = CharacterBoneId::LeftMetatarsal1;
    CharacterBoneId proximal = CharacterBoneId::LeftHalluxProximal;
    CharacterBoneId middle = CharacterBoneId::LeftHalluxDistal;
    CharacterBoneId distal = CharacterBoneId::LeftHalluxDistal;
    glm::vec3 mtp{0.0f};
    glm::vec3 pip{0.0f};
    glm::vec3 dip{0.0f};
    glm::vec3 dirProx{0.0f, 0.0f, 1.0f};
    glm::vec3 dirMid{0.0f, 0.0f, 1.0f};
    glm::vec3 dirDist{0.0f, 0.0f, 1.0f};
    float lenProx = 0.035f;
    float lenMid = 0.022f;
    float tipLen = 0.020f;
};

class Builder {
public:
    Builder(const CharacterSkeleton& skeletonIn,
            const CharacterAnatomyProfile& profileIn,
            const SkeletonPose& basePose,
            const MuscleActivationState* activationIn, float time,
            float breathingIn, CharacterRegion filterIn,
            bool activationResolvedIn = false,
            const std::vector<MuscleDefinition>* muscleCatalogue = nullptr,
            const std::vector<TendonDefinition>* tendonCatalogue = nullptr,
            const std::vector<FasciaDefinition>* fasciaCatalogue = nullptr)
        : skeleton(skeletonIn), profile(profileIn),
          activation(activationIn), timeSeconds(time), filter(filterIn),
          ownedMuscles(muscleCatalogue ? std::vector<MuscleDefinition>{}
                                       : MuscleCatalogue::createDefaultHuman()),
          ownedTendons(tendonCatalogue ? std::vector<TendonDefinition>{}
                                       : TendonCatalogue::createDefaultHuman()),
          ownedFascia(fasciaCatalogue ? std::vector<FasciaDefinition>{}
                                      : FasciaCatalogue::createDefaultHuman()),
          muscles(muscleCatalogue ? *muscleCatalogue : ownedMuscles),
          tendons(tendonCatalogue ? *tendonCatalogue : ownedTendons),
          fascia(fasciaCatalogue ? *fasciaCatalogue : ownedFascia) {
        restWorld = skeleton.restWorld();
        restRot = skeleton.evaluateWorldRotations(SkeletonPose{});
        effective = CharacterAnatomyBuilder::effectivePose(skeleton, profile,
                                                           basePose, time);
        posedWorld = skeleton.evaluateWorld(effective);
        posedRot = skeleton.evaluateWorldRotations(effective);
        if (!activationResolvedIn) {
            resolvedActivation =
                CharacterMuscleActivationSolver::resolve(
                    skeleton, profile, effective, activationIn, &muscles).effective;
            activation = &resolvedActivation;
        }

        const float motion = profile.microMotionEnabled ? 1.0f : 0.0f;
        if (breathingIn >= 0.0f) {
            breathingValue = clamp01(breathingIn);
        } else if (profile.cardiopulmonary.respiratoryAnimationEnabled) {
            const float phase = 2.0f * kPi *
                (profile.breathingRateHz * time +
                 profile.cardiopulmonary.respiratoryPhaseOffset);
            breathingValue = motion * (0.5f - 0.5f * std::cos(phase)) *
                             clamp01(profile.breathingAmplitude);
        } else {
            breathingValue = 0.0f;
        }
        if (breathingIn >= 0.0f) {
            thoracicRespirationValue = clamp01(breathingIn);
        } else if (profile.cardiopulmonary.respiratoryAnimationEnabled) {
            const float phase = 2.0f * kPi *
                (profile.breathingRateHz * time +
                 profile.cardiopulmonary.respiratoryPhaseOffset);
            thoracicRespirationValue = motion * std::sin(phase) *
                clamp01(profile.breathingAmplitude);
        } else {
            thoracicRespirationValue = 0.0f;
        }
        if (profile.cardiopulmonary.cardiacAnimationEnabled) {
            const float heartPhase = 2.0f * kPi *
                (profile.heartbeatRateHz * time +
                 profile.cardiopulmonary.cardiacPhaseOffset);
            heartbeatValue = motion *
                             (0.5f + 0.5f * std::sin(heartPhase)) *
                             std::clamp(profile.heartbeatAmplitude, 0.0f, 1.0f);
        } else {
            heartbeatValue = 0.0f;
        }
    }

    std::vector<CharacterPrimitive> run() {
        staticPrimitives.clear();
        runtimePrimitives.clear();
        morphedPrimitives.clear();
        muscleSkinInfluences.clear();
        buildCompleteSkeletonLayer();
        buildStaticFatLayer();
        buildStaticSkinLayer();
        buildStaticFacialLayer();
        buildAnatomicalTorsoDetails();
        buildAnatomicalLimbDetails();
        buildStaticHandsLayer();
        buildStaticFeetLayer();
        buildStaticNailsLayer();
        buildStaticSkinAppendages();
        buildStaticHairLayer();
        buildCardiopulmonarySystem();
        buildDigestiveSystem();
        // Resting Skeleton->Muscle->Fat->Dermis->Epidermis adaptation:
        // displace the body skin envelope outward over the actual superficial
        // muscle bellies before the static primitives are baked into posed
        // bone space. Activation-driven contour modulation is layered on top
        // later in posed space (applyMuscleSkinContours).
        applyRestingMuscleSkinContour();

        // Transform static rest-space primitives through their owning bone
        // delta and apply breathing/heartbeat soft-tissue expansion. Legacy
        // design-space primitives (authored for the original 1.86 m skeleton)
        // are first remapped onto the calibrated 1.75 m rest skeleton;
        // runtime-authored primitives already live in calibrated space.
        const auto emitStatic = [&](CharacterPrimitive p, bool designSpace,
                                    bool applyMorphWarp) {
            if (!includes(p.region)) return;
            finalizeSurfaceGroup(p);
            if (designSpace) mapDesignPrimitiveToRuntime(p);
            if (applyMorphWarp) warpPrimitive(p);
            if (CharacterThoracicCageGeometry::isThoracicCagePrimitive(p))
                CharacterThoracicCageGeometry::applyRespiration(
                    p, skeleton, profile, thoracicRespirationValue);
            const size_t bi = static_cast<size_t>(p.bone);
            const glm::mat4 delta = posedWorld[bi] *
                                    glm::inverse(restWorld[bi]);
            const glm::quat deltaRot =
                glm::normalize(posedRot[bi] * glm::conjugate(restRot[bi]));
            p.center = glm::vec3(delta * glm::vec4(p.center, 1.0f));
            p.rotation = glm::normalize(deltaRot * p.rotation);
            applyBreathingToPrimitive(p);
            out.push_back(std::move(p));
        };
        for (CharacterPrimitive& p : staticPrimitives)
            emitStatic(std::move(p), true, true);
        for (CharacterPrimitive& p : runtimePrimitives)
            emitStatic(std::move(p), false, true);
        for (CharacterPrimitive& p : morphedPrimitives)
            emitStatic(std::move(p), false, false);

        buildDynamicMuscles();
        buildDynamicTendons();
        buildDynamicFascia();
        buildDynamicJointSoftTissue();
        applyMuscleSkinContours();
        applyBiomechanicalSoftTissue();
        applyForearmTwist();

        return out;
    }

private:
    const CharacterSkeleton& skeleton;
    const CharacterAnatomyProfile& profile;
    const MuscleActivationState* activation;
    MuscleActivationState resolvedActivation;
    float timeSeconds = 0.0f;
    float breathingValue = 0.0f;
    float thoracicRespirationValue = 0.0f;
    float heartbeatValue = 0.0f;
    CharacterRegion filter;
    std::array<glm::mat4, kCharacterBoneCount> restWorld{};
    std::array<glm::mat4, kCharacterBoneCount> posedWorld{};
    std::array<glm::quat, kCharacterBoneCount> restRot{};
    std::array<glm::quat, kCharacterBoneCount> posedRot{};
    SkeletonPose effective;
    std::vector<CharacterPrimitive> staticPrimitives;
    std::vector<CharacterPrimitive> runtimePrimitives;
    std::vector<CharacterPrimitive> morphedPrimitives;
    std::vector<CharacterPrimitive> out;
    std::vector<MuscleDefinition> ownedMuscles;
    std::vector<TendonDefinition> ownedTendons;
    std::vector<FasciaDefinition> ownedFascia;
    const std::vector<MuscleDefinition>& muscles;
    const std::vector<TendonDefinition>& tendons;
    const std::vector<FasciaDefinition>& fascia;
    struct MuscleSkinInfluence {
        CharacterRegion region = CharacterRegion::Thorax;
        glm::vec3 a{0.0f};
        glm::vec3 b{0.0f};
        float radius = 0.01f;
        float activation = 0.0f;
    };
    std::vector<MuscleSkinInfluence> muscleSkinInfluences;

    bool includes(CharacterRegion region) const {
        return filter == CharacterRegion::Count || filter == region;
    }

    // Legacy design-space rest position (original 1.86 m authoring table).
    glm::vec3 restPos(CharacterBoneId bone) const {
        return skeleton.designBoneRestPosition(bone);
    }

    // Calibrated 1.75 m runtime rest position.
    glm::vec3 runtimeRestPos(CharacterBoneId bone) const {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    }

    bool morphActive() const {
        return !profile.skeletal.isNeutral(profile.proportions.height);
    }

    float geometryScale() const {
        return (profile.proportions.height / kReferenceHeight) *
               std::sqrt(std::max(0.5f, profile.skeletal.robusticity));
    }

    glm::vec3 warpRestPoint(const glm::vec3& neutral,
                            CharacterRegion region,
                            CharacterBoneId bone = CharacterBoneId::Root) const {
        if (!morphActive()) return neutral;
        return profile.skeletal.warpPoint(neutral, region, bone,
                                          profile.proportions.height);
    }

    // Apply the shared anthropometric rest-space warp to a neutral calibrated
    // primitive (legacy soft tissue, skin, facial, hair, nails).
    void warpPrimitive(CharacterPrimitive& p) const {
        if (!morphActive()) return;
        const SkeletalMorphology& m = profile.skeletal;
        const float stature = profile.proportions.height;
        const glm::vec3 c0 = p.center;
        const glm::vec3 c1 = m.warpPoint(c0, p.region, p.bone, stature);
        const auto axisScale = [&](int axis) {
            glm::vec3 d(0.0f);
            d[axis] = 1.0f;
            const glm::vec3 worldAxis = p.rotation * d;
            const float eps = 0.02f;
            const glm::vec3 plus =
                m.warpPoint(c0 + worldAxis * eps, p.region, p.bone, stature);
            const glm::vec3 minus =
                m.warpPoint(c0 - worldAxis * eps, p.region, p.bone, stature);
            return std::max(0.05f, glm::length(plus - minus) / (2.0f * eps));
        };
        const float sx = axisScale(0);
        const float sy = axisScale(1);
        const float sz = axisScale(2);
        const float radial = 0.5f * (sx + sz);
        const float avg = (sx + sy + sz) / 3.0f;
        p.center = c1;
        switch (p.kind) {
            case CharacterPrimitiveKind::TaperedCapsule:
                p.radii.x *= radial;
                p.radii.y *= radial;
                p.radii.z *= sy;
                break;
            case CharacterPrimitiveKind::Ellipsoid:
                p.radii.x *= sx;
                p.radii.y *= sy;
                p.radii.z *= sz;
                break;
            case CharacterPrimitiveKind::Sphere:
                p.radii = glm::vec3(p.radii.x * avg);
                break;
            case CharacterPrimitiveKind::RoundedBox:
                p.radii.x *= sx;
                p.radii.y *= sy;
                p.radii.z *= sz;
                p.bevel *= avg;
                break;
            case CharacterPrimitiveKind::CurvedPlate:
                p.radii.x *= sx;
                p.radii.y *= sy;
                p.radii.z *= sz;
                p.bevel *= avg;
                break;
            case CharacterPrimitiveKind::SweptTube: {
                const glm::quat invRot = glm::conjugate(p.rotation);
                for (CharacterSweepSample& sample : p.sweep) {
                    const glm::vec3 oldWorld =
                        c0 + p.rotation * sample.position;
                    const glm::vec3 newWorld =
                        m.warpPoint(oldWorld, p.region, p.bone, stature);
                    sample.position = invRot * (newWorld - c1);
                    sample.radii.x *= radial;
                    sample.radii.y *= radial;
                }
                p.radii.x *= radial;
                p.radii.y *= radial;
                p.radii.z *= sy;
                break;
            }
            case CharacterPrimitiveKind::Count:
                break;
        }
        p.blendRadius *= avg;
    }

    void mapDesignPrimitiveToRuntime(CharacterPrimitive& p) const {
        const glm::vec3 originalCenter = p.center;
        const glm::vec3 mappedCenter =
            CharacterSkeleton::calibratedRegionPoint(p.region, originalCenter);
        const float scale = CharacterSkeleton::statureScale();
        if (p.kind == CharacterPrimitiveKind::SweptTube) {
            for (CharacterSweepSample& sample : p.sweep) {
                const glm::vec3 worldSample = originalCenter + sample.position;
                const glm::vec3 mappedWorld =
                    CharacterSkeleton::calibratedRegionPoint(p.region, worldSample);
                sample.position = mappedWorld - mappedCenter;
                sample.radii *= scale;
            }
        }
        p.center = mappedCenter;
        p.radii *= scale;
        p.bevel *= scale;
        p.blendRadius *= scale;
    }

    glm::quat restQ(CharacterBoneId bone) const {
        return restRot[static_cast<size_t>(bone)];
    }

    glm::vec3 posedPos(CharacterBoneId bone) const {
        return glm::vec3(posedWorld[static_cast<size_t>(bone)][3]);
    }

    glm::quat posedQ(CharacterBoneId bone) const {
        return posedRot[static_cast<size_t>(bone)];
    }

    glm::mat4 boneDelta(CharacterBoneId bone) const {
        const size_t i = static_cast<size_t>(bone);
        return posedWorld[i] * glm::inverse(restWorld[i]);
    }

    // ── Category limits helper ─────────────────────────────────────────
    bool validLayerPrimitiveRegion(CharacterRegion region) const {
        return includes(region);
    }

    // ── Static skeleton layer ──────────────────────────────────────────
    void addBonePrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        staticPrimitives.push_back(p);
    }

    void buildCompleteSkeletonLayer() {
        auto bones = CharacterSkeletalGeometry::build(skeleton, profile);
        auto teeth = CharacterDentitionGeometry::build(skeleton, profile);
        auto brain = CharacterBrainGeometry::build(skeleton, profile);
        morphedPrimitives.reserve(bones.size() + teeth.size() + brain.size());
        for (CharacterPrimitive& p : bones) {
            if (includes(p.region)) morphedPrimitives.push_back(std::move(p));
        }
        for (CharacterPrimitive& p : teeth) {
            if (includes(p.region)) morphedPrimitives.push_back(std::move(p));
        }
        for (CharacterPrimitive& p : brain) {
            if (includes(p.region)) morphedPrimitives.push_back(std::move(p));
        }
    }

    void buildStaticBoneLayer() {
        // Cranium, facial skeleton, mandible.
        {
            const CharacterBoneId b = CharacterBoneId::Skull;
            const CharacterRegion r = CharacterRegion::Head;
            addBonePrimitive(ellipsoidPrimitive(
                {0.0f, 1.745f, 0.0f}, {0.082f, 0.092f, 0.090f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, r, b,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addBonePrimitive(boxPrimitive(
                {0.0f, 1.685f, 0.055f}, {0.056f, 0.038f, 0.050f}, 0.026f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Face, b, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                0.004f));
            // Zygomatic arches.
            for (int s = -1; s <= 1; s += 2) {
                addBonePrimitive(capsulePrimitive(
                    {s * 0.038f, 1.705f, 0.082f},
                    {s * 0.076f, 1.705f, 0.028f}, 0.0065f, 0.0060f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    CharacterRegion::Face, b, 0.002f));
                addBonePrimitive(boxPrimitive(
                    {s * 0.040f, 1.720f, 0.076f}, {0.022f, 0.012f, 0.020f},
                    0.008f, CharacterMaterialStyle::Bone,
                    AnatomicalLayer::Bone, CharacterRegion::Face, b,
                    glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            }
            // Nasal bones.
            addBonePrimitive(capsulePrimitive(
                {0.0f, 1.735f, 0.088f}, {0.0f, 1.705f, 0.103f}, 0.007f,
                0.009f, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Nose, b, 0.002f));
        }
        {
            const CharacterBoneId b = CharacterBoneId::Mandible;
            const CharacterRegion r = CharacterRegion::Face;
            addBonePrimitive(boxPrimitive(
                {0.0f, 1.635f, 0.052f}, {0.056f, 0.013f, 0.034f}, 0.011f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, r, b,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            for (int s = -1; s <= 1; s += 2) {
                addBonePrimitive(boxPrimitive(
                    {s * 0.054f, 1.662f, 0.014f}, {0.009f, 0.030f, 0.016f},
                    0.006f, CharacterMaterialStyle::Bone,
                    AnatomicalLayer::Bone, r, b,
                    glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.003f));
                addBonePrimitive(capsulePrimitive(
                    {s * 0.052f, 1.685f, 0.018f},
                    {s * 0.040f, 1.70f, 0.020f}, 0.007f, 0.006f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, r, b,
                    0.002f));
            }
            addBonePrimitive(boxPrimitive(
                {0.0f, 1.628f, 0.078f}, {0.018f, 0.016f, 0.012f}, 0.008f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, r, b,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
        }

        // Vertebral column segments with bodies and spinous processes.
        struct VertebraSpec {
            CharacterBoneId bone;
            CharacterRegion region;
            float width;
            float height;
            float depth;
            float spinous;
        };
        const VertebraSpec vertebrae[] = {
            {CharacterBoneId::Cervical1, CharacterRegion::Neck, 0.020f, 0.010f, 0.018f, 0.026f},
            {CharacterBoneId::Cervical2, CharacterRegion::Neck, 0.021f, 0.011f, 0.019f, 0.026f},
            {CharacterBoneId::Cervical3, CharacterRegion::Neck, 0.022f, 0.011f, 0.020f, 0.028f},
            {CharacterBoneId::Thoracic1, CharacterRegion::Thorax, 0.024f, 0.014f, 0.022f, 0.038f},
            {CharacterBoneId::Thoracic2, CharacterRegion::Thorax, 0.025f, 0.015f, 0.023f, 0.042f},
            {CharacterBoneId::Thoracic3, CharacterRegion::Thorax, 0.026f, 0.016f, 0.024f, 0.044f},
            {CharacterBoneId::Lumbar1, CharacterRegion::Abdomen, 0.030f, 0.020f, 0.027f, 0.038f},
            {CharacterBoneId::Lumbar2, CharacterRegion::Abdomen, 0.031f, 0.021f, 0.028f, 0.038f},
            {CharacterBoneId::Lumbar3, CharacterRegion::Abdomen, 0.032f, 0.022f, 0.029f, 0.036f},
        };
        for (const VertebraSpec& v : vertebrae) {
            const glm::vec3 center = restPos(v.bone) + glm::vec3(0.0f, 0.0f, 0.012f);
            addBonePrimitive(boxPrimitive(
                center, {v.width, v.height, v.depth}, 0.008f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, v.region,
                v.bone, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.003f));
            addBonePrimitive(capsulePrimitive(
                center + glm::vec3(0.0f, 0.0f, -v.depth),
                center + glm::vec3(0.0f, -0.006f, -v.depth - v.spinous),
                0.006f, 0.004f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, v.region, v.bone, 0.002f));
        }
        addBonePrimitive(boxPrimitive(
            restPos(CharacterBoneId::Sacrum) + glm::vec3(0.0f, -0.005f, -0.012f),
            {0.036f, 0.050f, 0.016f}, 0.012f,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            CharacterRegion::Pelvis, CharacterBoneId::Sacrum,
            rotX(0.25f), 0.004f));

        // Curved rib cage from multiple segments per side (4 ribs/side, 3
        // segments each) plus costal cartilage strip.
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const CharacterBoneId upperBone = left
                ? CharacterBoneId::LeftRibsUpper
                : CharacterBoneId::RightRibsUpper;
            const CharacterBoneId lowerBone = left
                ? CharacterBoneId::LeftRibsLower
                : CharacterBoneId::RightRibsLower;
            const float ribY[4] = {1.475f, 1.430f, 1.385f, 1.340f};
            for (int rib = 0; rib < 4; ++rib) {
                const CharacterBoneId bone = rib < 2 ? upperBone : lowerBone;
                const float y = ribY[rib];
                const float lateral = 0.112f + 0.012f * (3 - rib) * 0.5f;
                const float backZ = -0.058f;
                const float frontZ = 0.082f - rib * 0.006f;
                const glm::vec3 p0(s * 0.022f, y, backZ);
                const glm::vec3 p1(s * lateral * 0.65f, y - 0.003f, -0.020f);
                const glm::vec3 p2(s * lateral, y - 0.012f, 0.028f);
                const glm::vec3 p3(s * 0.070f, y - 0.018f, frontZ - 0.020f);
                const glm::vec3 p4(s * 0.028f, y - 0.022f, frontZ);
                const float r = 0.0062f - rib * 0.0003f;
                addBonePrimitive(capsulePrimitive(p0, p1, r, r,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    CharacterRegion::Thorax, bone, 0.002f));
                addBonePrimitive(capsulePrimitive(p1, p2, r, r,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    CharacterRegion::Thorax, bone, 0.002f));
                addBonePrimitive(capsulePrimitive(p2, p3, r, r * 0.95f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    CharacterRegion::Thorax, bone, 0.002f));
                addBonePrimitive(capsulePrimitive(p3, p4, r * 0.95f, r * 0.85f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    CharacterRegion::Thorax, bone, 0.002f));
            }
        }

        // Sternum: manubrium, body, xiphoid.
        addBonePrimitive(boxPrimitive(
            {0.0f, 1.462f, 0.105f}, {0.022f, 0.030f, 0.012f}, 0.009f,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            CharacterRegion::Thorax, CharacterBoneId::Sternum, rotX(0.08f),
            0.003f));
        addBonePrimitive(boxPrimitive(
            {0.0f, 1.398f, 0.105f}, {0.019f, 0.043f, 0.010f}, 0.008f,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            CharacterRegion::Thorax, CharacterBoneId::Sternum, rotX(0.05f),
            0.003f));
        addBonePrimitive(capsulePrimitive(
            {0.0f, 1.355f, 0.102f}, {0.0f, 1.325f, 0.094f}, 0.008f, 0.004f,
            CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
            CharacterRegion::Thorax, CharacterBoneId::Sternum, 0.002f));

        // Shoulder girdle: clavicle and scapula.
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const CharacterBoneId clav = left ? CharacterBoneId::LeftClavicle
                                              : CharacterBoneId::RightClavicle;
            const CharacterBoneId scap = left ? CharacterBoneId::LeftScapula
                                              : CharacterBoneId::RightScapula;
            addBonePrimitive(capsulePrimitive(
                {s * 0.045f, 1.495f, 0.075f},
                {s * 0.120f, 1.512f, 0.045f}, 0.0095f, 0.0085f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Thorax, clav, 0.003f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.120f, 1.512f, 0.045f},
                {s * 0.185f, 1.500f, 0.032f}, 0.0085f, 0.010f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Thorax, clav, 0.003f));
            addBonePrimitive(boxPrimitive(
                {s * 0.145f, 1.445f, -0.088f}, {0.048f, 0.055f, 0.010f},
                0.012f, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Thorax, scap, rotY(s * -0.18f) * rotX(0.10f),
                0.003f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.112f, 1.475f, -0.095f},
                {s * 0.185f, 1.495f, -0.065f}, 0.008f, 0.007f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Thorax, scap, 0.003f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.148f, 1.42f, -0.09f},
                {s * 0.132f, 1.39f, -0.085f}, 0.009f, 0.007f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                CharacterRegion::Thorax, scap, 0.003f));
        }

        // Pelvis: ilium wings, ischium, pubis.
        for (int s = -1; s <= 1; s += 2) {
            const CharacterRegion r = CharacterRegion::Pelvis;
            addBonePrimitive(boxPrimitive(
                {s * 0.095f, 0.955f, -0.015f}, {0.045f, 0.055f, 0.026f},
                0.020f, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                r, CharacterBoneId::Pelvis,
                rotZ(s * -0.15f) * rotY(s * 0.25f), 0.004f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.070f, 0.905f, -0.025f},
                {s * 0.075f, 0.875f, -0.020f}, 0.018f, 0.015f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, r,
                CharacterBoneId::Pelvis, 0.003f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.035f, 0.902f, 0.040f},
                {s * 0.004f, 0.895f, 0.055f}, 0.012f, 0.010f,
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, r,
                CharacterBoneId::Pelvis, 0.003f));
        }

        // Long bones with epiphyses.
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const CharacterRegion upperArm = left ? CharacterRegion::LeftUpperArm
                                                  : CharacterRegion::RightUpperArm;
            const CharacterRegion forearm = left ? CharacterRegion::LeftForearm
                                                 : CharacterRegion::RightForearm;
            const CharacterRegion thigh = left ? CharacterRegion::LeftThigh
                                               : CharacterRegion::RightThigh;
            const CharacterRegion lowerLeg = left ? CharacterRegion::LeftLowerLeg
                                                  : CharacterRegion::RightLowerLeg;
            const CharacterBoneId humerus = left ? CharacterBoneId::LeftHumerus
                                                 : CharacterBoneId::RightHumerus;
            const CharacterBoneId radius = left ? CharacterBoneId::LeftRadius
                                                : CharacterBoneId::RightRadius;
            const CharacterBoneId ulna = left ? CharacterBoneId::LeftUlna
                                              : CharacterBoneId::RightUlna;
            const CharacterBoneId femur = left ? CharacterBoneId::LeftFemur
                                               : CharacterBoneId::RightFemur;
            const CharacterBoneId tibia = left ? CharacterBoneId::LeftTibia
                                               : CharacterBoneId::RightTibia;
            const CharacterBoneId fibula = left ? CharacterBoneId::LeftFibula
                                                : CharacterBoneId::RightFibula;

            // Humerus.
            addBonePrimitive(capsulePrimitive(
                {s * 0.205f, 1.445f, 0.0f}, {s * 0.205f, 1.245f, 0.0f},
                0.013f, 0.0115f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, upperArm, humerus, 0.003f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.200f, 1.468f, 0.0f}, {0.022f, 0.020f, 0.021f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, upperArm,
                humerus, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.003f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.205f, 1.222f, 0.0f}, {0.025f, 0.017f, 0.021f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, upperArm,
                humerus, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.003f));
            // Radius and ulna.
            addBonePrimitive(capsulePrimitive(
                {s * 0.218f, 1.20f, 0.008f}, {s * 0.216f, 0.985f, 0.004f},
                0.0075f, 0.009f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, forearm, radius, 0.002f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.218f, 1.198f, 0.008f}, {0.013f, 0.011f, 0.012f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, forearm,
                radius, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.002f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.216f, 0.985f, 0.004f}, {0.017f, 0.012f, 0.012f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, forearm,
                radius, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.002f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.195f, 1.20f, -0.004f}, {s * 0.196f, 0.985f, -0.002f},
                0.0070f, 0.0065f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, forearm, ulna, 0.002f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.198f, 1.212f, -0.016f}, {0.012f, 0.017f, 0.013f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, forearm,
                ulna, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.002f));

            // Femur, patella, tibia, fibula.
            addBonePrimitive(capsulePrimitive(
                {s * 0.09f, 0.925f, 0.0f}, {s * 0.09f, 0.525f, 0.0f},
                0.019f, 0.017f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, thigh, femur, 0.004f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.09f, 0.935f, 0.0f}, {0.027f, 0.026f, 0.027f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, thigh,
                femur, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.115f, 0.915f, -0.008f}, {0.018f, 0.022f, 0.020f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, thigh,
                femur, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.09f, 0.515f, 0.0f}, {0.032f, 0.024f, 0.027f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, thigh,
                femur, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.089f, 0.506f, 0.055f}, {0.024f, 0.026f, 0.010f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, lowerLeg,
                left ? CharacterBoneId::LeftPatella
                     : CharacterBoneId::RightPatella,
                rotX(0.05f), 0.003f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.09f, 0.48f, 0.005f}, {s * 0.09f, 0.115f, 0.0f},
                0.020f, 0.014f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, lowerLeg, tibia, 0.004f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.09f, 0.478f, 0.0f}, {0.030f, 0.020f, 0.026f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, lowerLeg,
                tibia, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.114f, 0.465f, -0.012f}, {s * 0.104f, 0.10f, -0.008f},
                0.0075f, 0.0085f, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, lowerLeg, fibula, 0.002f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.114f, 0.475f, -0.012f}, {0.012f, 0.016f, 0.011f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, lowerLeg,
                fibula, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.002f));
        }

        // Joint centers / axial bone cores for bones that otherwise only
        // anchor soft tissue and detail bones.
        const auto addBoneCore = [&](CharacterBoneId bone, float radius) {
            addBonePrimitive(spherePrimitive(
                restPos(bone), radius, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, regionForBone(bone), bone, 0.002f));
        };
        addBoneCore(CharacterBoneId::Root, 0.012f);
        addBoneCore(CharacterBoneId::Head, 0.036f);
        addBoneCore(CharacterBoneId::Neck, 0.042f);
        addBoneCore(CharacterBoneId::Spine, 0.045f);
        addBoneCore(CharacterBoneId::Chest, 0.050f);
        addBoneCore(CharacterBoneId::LeftShoulder, 0.028f);
        addBoneCore(CharacterBoneId::RightShoulder, 0.028f);
        addBoneCore(CharacterBoneId::LeftElbow, 0.025f);
        addBoneCore(CharacterBoneId::RightElbow, 0.025f);
        addBoneCore(CharacterBoneId::LeftWrist, 0.024f);
        addBoneCore(CharacterBoneId::RightWrist, 0.024f);
        addBoneCore(CharacterBoneId::LeftHip, 0.030f);
        addBoneCore(CharacterBoneId::RightHip, 0.030f);
        addBoneCore(CharacterBoneId::LeftKnee, 0.030f);
        addBoneCore(CharacterBoneId::RightKnee, 0.030f);
        addBoneCore(CharacterBoneId::LeftAnkle, 0.026f);
        addBoneCore(CharacterBoneId::RightAnkle, 0.026f);

        // Carpals, metacarpals, finger phalanges; tarsals, metatarsals, toe
        // phalanges.
        buildBoneHandsAndFeet();
        buildAnatomicalBoneDetails();

        // Guarantee every stable bone has at least one skeleton primitive
        // even if a detail shape was not listed above.
        std::array<bool, kCharacterBoneCount> hasBone{};
        for (const CharacterPrimitive& p : staticPrimitives) {
            if (p.layer == AnatomicalLayer::Bone)
                hasBone[static_cast<size_t>(p.bone)] = true;
        }
        for (size_t i = 0;
             filter == CharacterRegion::Count && i < kCharacterBoneCount; ++i) {
            if (hasBone[i]) continue;
            const auto bone = static_cast<CharacterBoneId>(i);
            const CharacterRegion region = regionForBone(bone);
            if (!includes(region)) continue;
            const float r = characterBoneIsFinger(bone) ? 0.004f
                          : characterBoneIsToe(bone) ? 0.006f : 0.012f;
            const CharacterPrimitive p = spherePrimitive(
                restPos(bone), r, CharacterMaterialStyle::Bone,
                AnatomicalLayer::Bone, region, bone, 0.002f);
            addBonePrimitive(p);
        }
    }

    void buildBoneHandsAndFeet() {
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float sx = left ? 1.0f : -1.0f;
            const CharacterRegion handRegion = left ? CharacterRegion::LeftHand
                                                    : CharacterRegion::RightHand;
            const CharacterRegion footRegion = left ? CharacterRegion::LeftFoot
                                                    : CharacterRegion::RightFoot;
            const CharacterBoneId carpals = left ? CharacterBoneId::LeftCarpals
                                                 : CharacterBoneId::RightCarpals;
            // Carpals: 5 small rounded blocks arranged in proximal/distal rows.
            const glm::vec3 wrist = restPos(left ? CharacterBoneId::LeftWrist
                                                 : CharacterBoneId::RightWrist);
            struct Carpal {
                glm::vec3 offset;
                glm::vec3 half;
            };
            const Carpal carpalsList[5] = {
                {{0.018f, 0.037f, 0.004f}, {0.010f, 0.008f, 0.008f}},
                {{0.006f, 0.035f, 0.002f}, {0.009f, 0.009f, 0.009f}},
                {{-0.008f, 0.038f, 0.002f}, {0.009f, 0.008f, 0.008f}},
                {{-0.020f, 0.040f, 0.000f}, {0.009f, 0.007f, 0.008f}},
                {{0.010f, 0.046f, 0.010f}, {0.011f, 0.008f, 0.008f}},
            };
            for (const Carpal& c : carpalsList) {
                addBonePrimitive(boxPrimitive(
                    wrist + glm::vec3(c.offset.x * sx, -c.offset.y, c.offset.z),
                    c.half, 0.004f, CharacterMaterialStyle::Bone,
                    AnatomicalLayer::Bone, handRegion, carpals, rotY(sx * 0.08f),
                    0.002f));
            }
            // Metacarpals and finger phalanges via digit layouts.
            for (int digit = 0; digit < 5; ++digit) {
                const HandDigitLayout d = handDigit(left, digit);
                // Metacarpal shaft from bone origin to MCP.
                const glm::vec3 metaOrigin = restPos(d.metacarpal);
                addBonePrimitive(capsulePrimitive(
                    metaOrigin, d.mcp, digit == 0 ? 0.006f : 0.0048f,
                    digit == 0 ? 0.0065f : 0.0052f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    d.region, d.metacarpal, 0.002f));
                addBonePrimitive(spherePrimitive(
                    d.mcp, digit == 0 ? 0.0065f : 0.0055f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    d.region, d.metacarpal, 0.0015f));
                const glm::vec3 proxEnd = d.mcp + d.dirProx * d.lenProx;
                addBonePrimitive(capsulePrimitive(
                    d.mcp, proxEnd, digit == 0 ? 0.0048f : 0.0036f,
                    digit == 0 ? 0.0042f : 0.0030f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    d.region, d.proximal, 0.0015f));
                if (!d.thumb) {
                    const glm::vec3 midEnd = d.pip + d.dirMid * d.lenMid;
                    addBonePrimitive(capsulePrimitive(
                        d.pip, midEnd, 0.0030f, 0.0025f,
                        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                        d.region, d.middle, 0.0015f));
                    const glm::vec3 distEnd = d.dip + d.dirDist * d.tipLen;
                    addBonePrimitive(capsulePrimitive(
                        d.dip, distEnd, 0.0025f, 0.0020f,
                        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                        d.region, d.distal, 0.0015f));
                } else {
                    const glm::vec3 distEnd = d.dip + d.dirDist * d.tipLen;
                    addBonePrimitive(capsulePrimitive(
                        d.dip, distEnd, 0.0042f, 0.0032f,
                        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                        d.region, d.distal, 0.0015f));
                }
            }
            // Tarsals: talus, calcaneus, navicular/cuboid/cuneiforms.
            const CharacterBoneId tarsals = left ? CharacterBoneId::LeftTarsals
                                                 : CharacterBoneId::RightTarsals;
            addBonePrimitive(ellipsoidPrimitive(
                {sx * 0.09f, 0.062f, -0.020f}, {0.026f, 0.028f, 0.034f},
                CharacterMaterialStyle::Bone, AnatomicalLayer::Bone, footRegion,
                tarsals, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.003f));
            addBonePrimitive(boxPrimitive(
                {sx * 0.09f, 0.042f, -0.040f}, {0.027f, 0.024f, 0.036f},
                0.015f, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                footRegion, tarsals, rotX(-0.08f), 0.003f));
            addBonePrimitive(boxPrimitive(
                {sx * 0.09f, 0.046f, 0.010f}, {0.033f, 0.012f, 0.018f},
                0.008f, CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                footRegion, tarsals, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.003f));
            for (int toe = 0; toe < 5; ++toe) {
                const FootToeLayout t = footToe(left, toe);
                const glm::vec3 metaOrigin = restPos(t.metacarpal);
                addBonePrimitive(capsulePrimitive(
                    metaOrigin, t.mtp, toe == 0 ? 0.0085f : 0.0060f,
                    toe == 0 ? 0.0080f : 0.0052f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    t.region, t.metacarpal, 0.002f));
                const glm::vec3 proxEnd = t.mtp + t.dirProx * t.lenProx;
                addBonePrimitive(capsulePrimitive(
                    t.mtp, proxEnd, toe == 0 ? 0.0060f : 0.0038f,
                    toe == 0 ? 0.0052f : 0.0032f,
                    CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                    t.region, t.proximal, 0.0015f));
                if (!t.hallux) {
                    const glm::vec3 midEnd = t.pip + t.dirMid * t.lenMid;
                    addBonePrimitive(capsulePrimitive(
                        t.pip, midEnd, 0.0032f, 0.0028f,
                        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                        t.region, t.middle, 0.0015f));
                    const glm::vec3 distEnd = t.dip + t.dirDist * t.tipLen;
                    addBonePrimitive(capsulePrimitive(
                        t.dip, distEnd, 0.0028f, 0.0022f,
                        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                        t.region, t.distal, 0.0015f));
                } else {
                    const glm::vec3 distEnd = t.dip + t.dirDist * t.tipLen;
                    addBonePrimitive(capsulePrimitive(
                        t.dip, distEnd, 0.0052f, 0.0040f,
                        CharacterMaterialStyle::Bone, AnatomicalLayer::Bone,
                        t.region, t.distal, 0.0015f));
                }
            }
        }
    }

    HandDigitLayout handDigit(bool left, int digit) const {
        HandDigitLayout layout;
        layout.thumb = digit == 0;
        const HandParameters& hand = left ? profile.leftHand : profile.rightHand;
        const auto boneAt = [&](CharacterBoneId l) {
            return left ? l : mirrorBone(l);
        };
        const CharacterBoneId c1 = boneAt(CharacterBoneId::LeftMetacarpal1);
        const CharacterBoneId c2 = boneAt(CharacterBoneId::LeftMetacarpal2);
        const CharacterBoneId c3 = boneAt(CharacterBoneId::LeftMetacarpal3);
        const CharacterBoneId c4 = boneAt(CharacterBoneId::LeftMetacarpal4);
        const CharacterBoneId c5 = boneAt(CharacterBoneId::LeftMetacarpal5);
        const CharacterBoneId metas[5] = {c1, c2, c3, c4, c5};
        const CharacterBoneId p1 = boneAt(CharacterBoneId::LeftThumbProximal);
        const CharacterBoneId d1 = boneAt(CharacterBoneId::LeftThumbDistal);
        const CharacterBoneId p2 = boneAt(CharacterBoneId::LeftIndexProximal);
        const CharacterBoneId m2 = boneAt(CharacterBoneId::LeftIndexMiddle);
        const CharacterBoneId d2 = boneAt(CharacterBoneId::LeftIndexDistal);
        const CharacterBoneId p3 = boneAt(CharacterBoneId::LeftMiddleProximal);
        const CharacterBoneId m3 = boneAt(CharacterBoneId::LeftMiddleMiddle);
        const CharacterBoneId d3 = boneAt(CharacterBoneId::LeftMiddleDistal);
        const CharacterBoneId p4 = boneAt(CharacterBoneId::LeftRingProximal);
        const CharacterBoneId m4 = boneAt(CharacterBoneId::LeftRingMiddle);
        const CharacterBoneId d4 = boneAt(CharacterBoneId::LeftRingDistal);
        const CharacterBoneId p5 = boneAt(CharacterBoneId::LeftLittleProximal);
        const CharacterBoneId m5 = boneAt(CharacterBoneId::LeftLittleMiddle);
        const CharacterBoneId d5 = boneAt(CharacterBoneId::LeftLittleDistal);
        const CharacterRegion regions[5] = {
            left ? CharacterRegion::LeftThumb : CharacterRegion::RightThumb,
            left ? CharacterRegion::LeftIndexFinger : CharacterRegion::RightIndexFinger,
            left ? CharacterRegion::LeftMiddleFinger : CharacterRegion::RightMiddleFinger,
            left ? CharacterRegion::LeftRingFinger : CharacterRegion::RightRingFinger,
            left ? CharacterRegion::LeftLittleFinger : CharacterRegion::RightLittleFinger,
        };
        layout.region = regions[digit];
        layout.metacarpal = metas[digit];
        const FingerParameters& fp = hand.fingers[static_cast<size_t>(digit)];
        layout.parameters = &fp;
        const float scale = fp.lengthScale;
        if (digit == 0) {
            layout.proximal = p1;
            layout.middle = d1;
            layout.distal = d1;
            layout.mcp = restPos(p1);
            layout.pip = restPos(d1);
            layout.dip = layout.pip;
            const glm::vec3 v = layout.pip - layout.mcp;
            layout.lenProx = std::max(glm::length(v), 0.01f) * scale;
            layout.dirProx = glm::length(v) > 1.0e-5f ? glm::normalize(v)
                                                      : glm::vec3(0, -1, 0);
            layout.dirMid = layout.dirProx;
            layout.dirDist = layout.dirProx;
            layout.lenMid = 0.0f;
            layout.tipLen = 0.018f * scale;
        } else {
            const CharacterBoneId prox[5] = {p1, p2, p3, p4, p5};
            const CharacterBoneId mid[5] = {d1, m2, m3, m4, m5};
            const CharacterBoneId dist[5] = {d1, d2, d3, d4, d5};
            layout.proximal = prox[digit];
            layout.middle = mid[digit];
            layout.distal = dist[digit];
            layout.mcp = restPos(layout.proximal);
            layout.pip = restPos(layout.middle);
            layout.dip = restPos(layout.distal);
            const glm::vec3 vp = layout.pip - layout.mcp;
            const glm::vec3 vm = layout.dip - layout.pip;
            layout.lenProx = std::max(glm::length(vp), 0.012f) * scale;
            layout.lenMid = std::max(glm::length(vm), 0.010f) * scale;
            layout.dirProx = glm::length(vp) > 1.0e-5f ? glm::normalize(vp)
                                                       : glm::vec3(0, -1, 0);
            layout.dirMid = glm::length(vm) > 1.0e-5f ? glm::normalize(vm)
                                                      : layout.dirProx;
            layout.dirDist = layout.dirMid;
            layout.tipLen = 0.020f * scale;
        }
        return layout;
    }

    FootToeLayout footToe(bool left, int toe) const {
        FootToeLayout layout;
        layout.hallux = toe == 0;
        const FootParameters& foot = left ? profile.leftFoot : profile.rightFoot;
        const auto boneAt = [&](CharacterBoneId l) {
            return left ? l : mirrorBone(l);
        };
        const CharacterBoneId m1 = boneAt(CharacterBoneId::LeftMetatarsal1);
        const CharacterBoneId m2 = boneAt(CharacterBoneId::LeftMetatarsal2);
        const CharacterBoneId m3 = boneAt(CharacterBoneId::LeftMetatarsal3);
        const CharacterBoneId m4 = boneAt(CharacterBoneId::LeftMetatarsal4);
        const CharacterBoneId m5 = boneAt(CharacterBoneId::LeftMetatarsal5);
        const CharacterBoneId metas[5] = {m1, m2, m3, m4, m5};
        const CharacterBoneId h1p = boneAt(CharacterBoneId::LeftHalluxProximal);
        const CharacterBoneId h1d = boneAt(CharacterBoneId::LeftHalluxDistal);
        const CharacterBoneId p2 = boneAt(CharacterBoneId::LeftToe2Proximal);
        const CharacterBoneId m2t = boneAt(CharacterBoneId::LeftToe2Middle);
        const CharacterBoneId d2 = boneAt(CharacterBoneId::LeftToe2Distal);
        const CharacterBoneId p3 = boneAt(CharacterBoneId::LeftToe3Proximal);
        const CharacterBoneId m3t = boneAt(CharacterBoneId::LeftToe3Middle);
        const CharacterBoneId d3 = boneAt(CharacterBoneId::LeftToe3Distal);
        const CharacterBoneId p4 = boneAt(CharacterBoneId::LeftToe4Proximal);
        const CharacterBoneId m4t = boneAt(CharacterBoneId::LeftToe4Middle);
        const CharacterBoneId d4 = boneAt(CharacterBoneId::LeftToe4Distal);
        const CharacterBoneId p5 = boneAt(CharacterBoneId::LeftToe5Proximal);
        const CharacterBoneId m5t = boneAt(CharacterBoneId::LeftToe5Middle);
        const CharacterBoneId d5 = boneAt(CharacterBoneId::LeftToe5Distal);
        layout.metacarpal = metas[toe];
        layout.region = left ? CharacterRegion::LeftFootToes
                             : CharacterRegion::RightFootToes;
        const float scale = foot.toeLengthScale[static_cast<size_t>(toe)];
        if (toe == 0) {
            layout.proximal = h1p;
            layout.middle = h1d;
            layout.distal = h1d;
            layout.mtp = restPos(h1p);
            layout.pip = restPos(h1d);
            layout.dip = layout.pip;
            const glm::vec3 v = layout.pip - layout.mtp;
            layout.lenProx = std::max(glm::length(v), 0.015f) * scale;
            layout.dirProx = glm::length(v) > 1.0e-5f ? glm::normalize(v)
                                                      : glm::vec3(0, 0, 1);
            layout.dirMid = layout.dirProx;
            layout.dirDist = layout.dirProx;
            layout.lenMid = 0.0f;
            layout.tipLen = 0.028f * scale;
        } else {
            const CharacterBoneId prox[5] = {h1p, p2, p3, p4, p5};
            const CharacterBoneId mid[5] = {h1d, m2t, m3t, m4t, m5t};
            const CharacterBoneId dist[5] = {h1d, d2, d3, d4, d5};
            layout.proximal = prox[toe];
            layout.middle = mid[toe];
            layout.distal = dist[toe];
            layout.mtp = restPos(layout.proximal);
            layout.pip = restPos(layout.middle);
            layout.dip = restPos(layout.distal);
            const glm::vec3 vp = layout.pip - layout.mtp;
            const glm::vec3 vm = layout.dip - layout.pip;
            layout.lenProx = std::max(glm::length(vp), 0.012f) * scale;
            layout.lenMid = std::max(glm::length(vm), 0.008f) * scale;
            layout.dirProx = glm::length(vp) > 1.0e-5f ? glm::normalize(vp)
                                                       : glm::vec3(0, 0, 1);
            layout.dirMid = glm::length(vm) > 1.0e-5f ? glm::normalize(vm)
                                                      : layout.dirProx;
            layout.dirDist = layout.dirMid;
            layout.tipLen = 0.022f * scale;
        }
        return layout;
    }

    HandDigitLayout handDigitRuntime(bool left, int digit) const {
        HandDigitLayout layout;
        layout.thumb = digit == 0;
        const HandParameters& hand = left ? profile.leftHand : profile.rightHand;
        const auto boneAt = [&](CharacterBoneId l) {
            return left ? l : mirrorBone(l);
        };
        const CharacterBoneId p1 = boneAt(CharacterBoneId::LeftThumbProximal);
        const CharacterBoneId d1 = boneAt(CharacterBoneId::LeftThumbDistal);
        const CharacterBoneId p2 = boneAt(CharacterBoneId::LeftIndexProximal);
        const CharacterBoneId m2 = boneAt(CharacterBoneId::LeftIndexMiddle);
        const CharacterBoneId d2 = boneAt(CharacterBoneId::LeftIndexDistal);
        const CharacterBoneId p3 = boneAt(CharacterBoneId::LeftMiddleProximal);
        const CharacterBoneId m3 = boneAt(CharacterBoneId::LeftMiddleMiddle);
        const CharacterBoneId d3 = boneAt(CharacterBoneId::LeftMiddleDistal);
        const CharacterBoneId p4 = boneAt(CharacterBoneId::LeftRingProximal);
        const CharacterBoneId m4 = boneAt(CharacterBoneId::LeftRingMiddle);
        const CharacterBoneId d4 = boneAt(CharacterBoneId::LeftRingDistal);
        const CharacterBoneId p5 = boneAt(CharacterBoneId::LeftLittleProximal);
        const CharacterBoneId m5 = boneAt(CharacterBoneId::LeftLittleMiddle);
        const CharacterBoneId d5 = boneAt(CharacterBoneId::LeftLittleDistal);
        const CharacterBoneId metas[5] = {
            boneAt(CharacterBoneId::LeftMetacarpal1),
            boneAt(CharacterBoneId::LeftMetacarpal2),
            boneAt(CharacterBoneId::LeftMetacarpal3),
            boneAt(CharacterBoneId::LeftMetacarpal4),
            boneAt(CharacterBoneId::LeftMetacarpal5)};
        const CharacterRegion regions[5] = {
            left ? CharacterRegion::LeftThumb : CharacterRegion::RightThumb,
            left ? CharacterRegion::LeftIndexFinger : CharacterRegion::RightIndexFinger,
            left ? CharacterRegion::LeftMiddleFinger : CharacterRegion::RightMiddleFinger,
            left ? CharacterRegion::LeftRingFinger : CharacterRegion::RightRingFinger,
            left ? CharacterRegion::LeftLittleFinger : CharacterRegion::RightLittleFinger};
        layout.region = regions[digit];
        layout.metacarpal = metas[digit];
        const FingerParameters& fp = hand.fingers[static_cast<size_t>(digit)];
        layout.parameters = &fp;
        const float scale = fp.lengthScale;
        if (digit == 0) {
            layout.proximal = p1;
            layout.middle = d1;
            layout.distal = d1;
            layout.mcp = runtimeRestPos(p1);
            layout.pip = runtimeRestPos(d1);
            layout.dip = layout.pip;
            const glm::vec3 v = layout.pip - layout.mcp;
            layout.lenProx = std::max(glm::length(v), 0.010f) * scale;
            layout.dirProx = glm::length(v) > 1.0e-5f ? glm::normalize(v)
                                                      : glm::vec3(0, -1, 0);
            layout.dirMid = layout.dirProx;
            layout.dirDist = layout.dirProx;
            layout.lenMid = 0.0f;
            layout.tipLen = 0.021f * scale;
        } else {
            const CharacterBoneId prox[5] = {p1, p2, p3, p4, p5};
            const CharacterBoneId mid[5] = {d1, m2, m3, m4, m5};
            const CharacterBoneId dist[5] = {d1, d2, d3, d4, d5};
            layout.proximal = prox[digit];
            layout.middle = mid[digit];
            layout.distal = dist[digit];
            layout.mcp = runtimeRestPos(layout.proximal);
            layout.pip = runtimeRestPos(layout.middle);
            layout.dip = runtimeRestPos(layout.distal);
            const glm::vec3 vp = layout.pip - layout.mcp;
            const glm::vec3 vm = layout.dip - layout.pip;
            layout.lenProx = std::max(glm::length(vp), 0.014f) * scale;
            layout.lenMid = std::max(glm::length(vm), 0.010f) * scale;
            layout.dirProx = glm::length(vp) > 1.0e-5f ? glm::normalize(vp)
                                                       : glm::vec3(0, -1, 0);
            layout.dirMid = glm::length(vm) > 1.0e-5f ? glm::normalize(vm)
                                                      : layout.dirProx;
            layout.dirDist = layout.dirMid;
            layout.tipLen = 0.0155f * scale;
        }
        return layout;
    }

    FootToeLayout footToeRuntime(bool left, int toe) const {
        FootToeLayout layout;
        layout.hallux = toe == 0;
        const FootParameters& foot = left ? profile.leftFoot : profile.rightFoot;
        const auto boneAt = [&](CharacterBoneId l) {
            return left ? l : mirrorBone(l);
        };
        const CharacterBoneId metas[5] = {
            boneAt(CharacterBoneId::LeftMetatarsal1),
            boneAt(CharacterBoneId::LeftMetatarsal2),
            boneAt(CharacterBoneId::LeftMetatarsal3),
            boneAt(CharacterBoneId::LeftMetatarsal4),
            boneAt(CharacterBoneId::LeftMetatarsal5)};
        const CharacterBoneId h1p = boneAt(CharacterBoneId::LeftHalluxProximal);
        const CharacterBoneId h1d = boneAt(CharacterBoneId::LeftHalluxDistal);
        const CharacterBoneId p2 = boneAt(CharacterBoneId::LeftToe2Proximal);
        const CharacterBoneId m2t = boneAt(CharacterBoneId::LeftToe2Middle);
        const CharacterBoneId d2 = boneAt(CharacterBoneId::LeftToe2Distal);
        const CharacterBoneId p3 = boneAt(CharacterBoneId::LeftToe3Proximal);
        const CharacterBoneId m3t = boneAt(CharacterBoneId::LeftToe3Middle);
        const CharacterBoneId d3 = boneAt(CharacterBoneId::LeftToe3Distal);
        const CharacterBoneId p4 = boneAt(CharacterBoneId::LeftToe4Proximal);
        const CharacterBoneId m4t = boneAt(CharacterBoneId::LeftToe4Middle);
        const CharacterBoneId d4 = boneAt(CharacterBoneId::LeftToe4Distal);
        const CharacterBoneId p5 = boneAt(CharacterBoneId::LeftToe5Proximal);
        const CharacterBoneId m5t = boneAt(CharacterBoneId::LeftToe5Middle);
        const CharacterBoneId d5 = boneAt(CharacterBoneId::LeftToe5Distal);
        layout.metacarpal = metas[toe];
        layout.region = left ? CharacterRegion::LeftFootToes
                             : CharacterRegion::RightFootToes;
        const float scale = foot.toeLengthScale[static_cast<size_t>(toe)];
        if (toe == 0) {
            layout.proximal = h1p;
            layout.middle = h1d;
            layout.distal = h1d;
            layout.mtp = runtimeRestPos(h1p);
            layout.pip = runtimeRestPos(h1d);
            layout.dip = layout.pip;
            const glm::vec3 v = layout.pip - layout.mtp;
            layout.lenProx = std::max(glm::length(v), 0.015f) * scale;
            layout.dirProx = glm::length(v) > 1.0e-5f ? glm::normalize(v)
                                                      : glm::vec3(0, 0, 1);
            layout.dirMid = layout.dirProx;
            layout.dirDist = layout.dirProx;
            layout.lenMid = 0.0f;
            layout.tipLen = 0.019f * scale;
        } else {
            const CharacterBoneId prox[5] = {h1p, p2, p3, p4, p5};
            const CharacterBoneId mid[5] = {h1d, m2t, m3t, m4t, m5t};
            const CharacterBoneId dist[5] = {h1d, d2, d3, d4, d5};
            layout.proximal = prox[toe];
            layout.middle = mid[toe];
            layout.distal = dist[toe];
            layout.mtp = runtimeRestPos(layout.proximal);
            layout.pip = runtimeRestPos(layout.middle);
            layout.dip = runtimeRestPos(layout.distal);
            const glm::vec3 vp = layout.pip - layout.mtp;
            const glm::vec3 vm = layout.dip - layout.pip;
            layout.lenProx = std::max(glm::length(vp), 0.012f) * scale;
            layout.lenMid = std::max(glm::length(vm), 0.008f) * scale;
            layout.dirProx = glm::length(vp) > 1.0e-5f ? glm::normalize(vp)
                                                       : glm::vec3(0, 0, 1);
            layout.dirMid = glm::length(vm) > 1.0e-5f ? glm::normalize(vm)
                                                      : layout.dirProx;
            layout.dirDist = layout.dirMid;
            layout.tipLen = 0.015f * scale;
        }
        return layout;
    }

    // ── Additional anatomical bone detail ──────────────────────────────
    void buildAnatomicalBoneDetails() {
        const CharacterMaterialStyle boneStyle = CharacterMaterialStyle::Bone;
        const auto addRing = [&](CharacterBoneId bone, CharacterRegion region,
                                 const glm::vec3& center, float rx, float ry,
                                 int segments, float radius) {
            if (!includes(region)) return;
            std::vector<glm::vec3> ring;
            ring.reserve(static_cast<size_t>(segments));
            for (int i = 0; i < segments; ++i) {
                const float a = 2.0f * kPi * static_cast<float>(i) /
                                static_cast<float>(segments);
                ring.push_back(center + glm::vec3(std::cos(a) * rx,
                                                  std::sin(a) * ry,
                                                  -0.004f - 0.002f * std::sin(a)));
            }
            for (int i = 0; i < segments; ++i) {
                addBonePrimitive(capsulePrimitive(
                    ring[static_cast<size_t>(i)],
                    ring[static_cast<size_t>((i + 1) % segments)],
                    radius, radius * 0.9f, boneStyle, AnatomicalLayer::Bone,
                    region, bone, 0.0015f));
            }
        };
        // Orbital rims and facial skeleton.
        for (int s = -1; s <= 1; s += 2) {
            const CharacterRegion face = CharacterRegion::Face;
            addRing(CharacterBoneId::Skull, face,
                    {s * 0.032f, 1.735f, 0.082f}, 0.020f, 0.016f, 10, 0.0045f);
            // Zygomatic body and temporal region.
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.056f, 1.708f, 0.056f}, {0.015f, 0.013f, 0.016f},
                boneStyle, AnatomicalLayer::Bone, face, CharacterBoneId::Skull,
                rotY(s * 0.25f), 0.003f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.074f, 1.724f, -0.002f}, {0.009f, 0.032f, 0.032f},
                boneStyle, AnatomicalLayer::Bone, face, CharacterBoneId::Skull,
                rotY(s * -0.10f), 0.003f));
            // Mandible ramus and jaw angle.
            addBonePrimitive(capsulePrimitive(
                {s * 0.055f, 1.630f, 0.024f}, {s * 0.060f, 1.688f, 0.014f},
                0.0075f, 0.0065f, boneStyle, AnatomicalLayer::Bone, face,
                CharacterBoneId::Mandible, 0.002f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.059f, 1.626f, 0.014f}, {0.010f, 0.012f, 0.012f},
                boneStyle, AnatomicalLayer::Bone, face,
                CharacterBoneId::Mandible, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                0.003f));
            // Scapula acromion and coracoid process.
            addBonePrimitive(capsulePrimitive(
                {s * 0.150f, 1.500f, -0.068f}, {s * 0.190f, 1.510f, -0.020f},
                0.008f, 0.009f, boneStyle, AnatomicalLayer::Bone,
                CharacterRegion::Thorax,
                s > 0 ? CharacterBoneId::LeftScapula
                      : CharacterBoneId::RightScapula, 0.002f));
            addBonePrimitive(capsulePrimitive(
                {s * 0.112f, 1.470f, -0.070f}, {s * 0.132f, 1.492f, -0.040f},
                0.007f, 0.006f, boneStyle, AnatomicalLayer::Bone,
                CharacterRegion::Thorax,
                s > 0 ? CharacterBoneId::LeftScapula
                      : CharacterBoneId::RightScapula, 0.002f));
            // Pelvis iliac crest and ischial tuberosity.
            {
                const CharacterRegion pelvis = CharacterRegion::Pelvis;
                const glm::vec3 crest[] = {
                    {s * 0.070f, 1.000f, 0.048f},
                    {s * 0.108f, 1.006f, 0.020f},
                    {s * 0.132f, 1.002f, -0.026f},
                    {s * 0.112f, 0.985f, -0.062f}};
                for (int i = 0; i < 3; ++i) {
                    addBonePrimitive(capsulePrimitive(
                        crest[i], crest[i + 1], 0.008f, 0.007f, boneStyle,
                        AnatomicalLayer::Bone, pelvis, CharacterBoneId::Pelvis,
                        0.002f));
                }
                addBonePrimitive(ellipsoidPrimitive(
                    {s * 0.068f, 0.878f, -0.028f}, {0.016f, 0.014f, 0.018f},
                    boneStyle, AnatomicalLayer::Bone, pelvis,
                    CharacterBoneId::Pelvis, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                    0.003f));
            }
        }
        // Maxilla, nasal aperture rim and chin prominence.
        addBonePrimitive(boxPrimitive(
            {0.0f, 1.690f, 0.070f}, {0.034f, 0.018f, 0.017f}, 0.012f,
            boneStyle, AnatomicalLayer::Bone, CharacterRegion::Face,
            CharacterBoneId::Skull, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            0.003f));
        addBonePrimitive(ellipsoidPrimitive(
            {0.0f, 1.632f, 0.076f}, {0.017f, 0.015f, 0.012f}, boneStyle,
            AnatomicalLayer::Bone, CharacterRegion::Face,
            CharacterBoneId::Mandible, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            0.003f));
        addBonePrimitive(capsulePrimitive(
            {0.0f, 1.700f, 0.104f}, {0.0f, 1.678f, 0.103f}, 0.008f, 0.006f,
            boneStyle, AnatomicalLayer::Bone, CharacterRegion::Nose,
            CharacterBoneId::Skull, 0.002f));

        // Individual tarsals and metatarsal heads per side.
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const CharacterRegion foot = left ? CharacterRegion::LeftFoot
                                              : CharacterRegion::RightFoot;
            const CharacterBoneId tarsals = left ? CharacterBoneId::LeftTarsals
                                                 : CharacterBoneId::RightTarsals;
            const glm::quat id(1.0f, 0.0f, 0.0f, 0.0f);
            // Talus, calcaneus, navicular, cuboid and three cuneiforms.
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.090f, 0.064f, -0.014f}, {0.020f, 0.021f, 0.026f},
                boneStyle, AnatomicalLayer::Bone, foot, tarsals, id, 0.003f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.092f, 0.036f, -0.046f}, {0.023f, 0.020f, 0.036f},
                boneStyle, AnatomicalLayer::Bone, foot, tarsals,
                rotX(-0.08f), 0.003f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.082f, 0.058f, 0.022f}, {0.016f, 0.012f, 0.012f},
                boneStyle, AnatomicalLayer::Bone, foot, tarsals, id, 0.003f));
            addBonePrimitive(ellipsoidPrimitive(
                {s * 0.104f, 0.050f, 0.020f}, {0.014f, 0.012f, 0.014f},
                boneStyle, AnatomicalLayer::Bone, foot, tarsals, id, 0.003f));
            for (int c = 0; c < 3; ++c) {
                addBonePrimitive(ellipsoidPrimitive(
                    {s * (0.074f + c * 0.011f), 0.053f, 0.040f},
                    {0.0075f, 0.010f, 0.010f}, boneStyle,
                    AnatomicalLayer::Bone, foot, tarsals, id, 0.0025f));
            }
            for (int toe = 0; toe < 5; ++toe) {
                const FootToeLayout t = footToe(left, toe);
                addBonePrimitive(spherePrimitive(
                    t.mtp, toe == 0 ? 0.0085f : 0.0058f, boneStyle,
                    AnatomicalLayer::Bone, t.region, t.metacarpal, 0.0015f));
            }
        }
    }

    // ── Anatomical surface definition (skin conforming to muscle/fat) ──
    float definitionTone(CharacterRegion region) const {
        const float fat = clamp01(profile.fat.regionThickness(region) / 0.025f);
        const float muscle = clamp01(
            profile.proportions.muscleVolumeScale * 0.55f + 0.25f);
        const float tone = (0.35f + 0.65f * muscle) * (1.0f - 0.65f * fat);
        return clamp01(tone);
    }

    std::vector<CharacterSweepSample> curvedSamples(
        const std::vector<glm::vec3>& control, int sampleCount, float width,
        float thickness, const glm::vec3& fixedNormal,
        const std::function<glm::vec3(const glm::vec3&)>& normalFn) const {
        const std::vector<glm::vec3> points =
            resamplePath(control, sampleCount);
        std::vector<CharacterSweepSample> result;
        result.reserve(points.size());
        for (size_t i = 0; i < points.size(); ++i) {
            CharacterSweepSample sample;
            sample.position = points[i];
            sample.radii = glm::vec2(std::max(width, 0.0008f),
                                     std::max(thickness, 0.0008f));
            sample.normal = normalFn ? normalFn(points[i]) : fixedNormal;
            result.push_back(sample);
        }
        return result;
    }

    void addSkinLobe(const std::vector<glm::vec3>& control, float width,
                     float thickness, CharacterRegion region,
                     CharacterBoneId bone, const glm::vec3& fixedNormal,
                     float blend, bool radial = false,
                     const std::function<glm::vec3(const glm::vec3&)>&
                         normalFn = {}) {
        const auto normalProvider = normalFn ? normalFn
            : (radial
                   ? std::function<glm::vec3(const glm::vec3&)>(
                         [&](const glm::vec3& p) {
                             return radialNormal(region, p);
                         })
                   : std::function<glm::vec3(const glm::vec3&)>(
                         [&](const glm::vec3&) { return fixedNormal; }));
        addSkinPrimitive(sweptTubePrimitive(
            curvedSamples(control, 7, width, thickness, fixedNormal,
                          normalProvider),
            CharacterMaterialStyle::SkinEpidermis,
            AnatomicalLayer::SkinEpidermis, region, bone, blend));
    }

    void buildAnatomicalTorsoDetails() {
        const FatDistribution& fat = profile.fat;
        const float torsoF = profile.morphology.torsoVolume;
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const glm::quat id(1.0f, 0.0f, 0.0f, 0.0f);
        const float thoraxTone = definitionTone(CharacterRegion::Thorax);
        const float abdomenTone = definitionTone(CharacterRegion::Abdomen);
        const float pelvisTone = definitionTone(CharacterRegion::Pelvis);
        const float pScale = 0.58f + 0.42f * thoraxTone;
        const float abScale = 0.52f + 0.48f * abdomenTone;
        const float gScale = 0.68f + 0.32f * pelvisTone;
        const auto add = [&](const CharacterPrimitive& p) {
            addRuntimeSkinPrimitive(p);
        };
        const auto addSweep = [&](const std::vector<glm::vec3>& control,
                                  int sampleCount, float width,
                                  float thickness, const glm::vec3& normal,
                                  CharacterRegion region, CharacterBoneId bone,
                                  float blend, float power = 2.0f) {
            const std::vector<glm::vec3> pts =
                resamplePath(control, sampleCount);
            std::vector<CharacterSweepSample> samples;
            samples.reserve(pts.size());
            for (const glm::vec3& p : pts) {
                CharacterSweepSample sample;
                sample.position = p;
                sample.radii = glm::vec2(std::max(width, 0.001f),
                                         std::max(thickness, 0.001f));
                sample.normal = normal;
                samples.push_back(sample);
            }
            addRuntimeSkinPrimitive(sweptTubePrimitive(
                std::move(samples), epi, AnatomicalLayer::SkinEpidermis,
                region, bone, blend, power, 1.0f));
        };

        for (int s = -1; s <= 1; s += 2) {
            const float sign = static_cast<float>(s);
            float front = 0.0f, back = 0.0f, side = 0.0f;
            // Clavicle ridge: sternoclavicular joint -> acromion.
            torsoSurfaceAt(1.408f, front, back, side);
            std::vector<glm::vec3> clavicle = {
                {sign * 0.020f * torsoF, 1.408f, front - 0.005f},
                {sign * 0.080f * torsoF, 1.405f, front - 0.036f},
                {sign * 0.136f * torsoF, 1.398f, front - 0.066f}};
            addSweep(clavicle, 6, 0.0065f, 0.0045f,
                     glm::vec3(sign * 0.10f, 0.25f, 0.96f),
                     CharacterRegion::Thorax, CharacterBoneId::Chest, 0.016f);
            // Trapezius slope: neck base -> shoulder top.
            torsoSurfaceAt(1.455f, front, back, side);
            std::vector<glm::vec3> trap = {
                {sign * 0.028f * torsoF, 1.472f, -0.014f},
                {sign * 0.090f * torsoF, 1.446f, -0.018f},
                {sign * 0.158f * torsoF, 1.408f, -0.010f}};
            addSweep(trap, 7, 0.020f * profile.morphology.shoulderFactor(),
                     0.013f, glm::vec3(sign * 0.10f, 0.35f, 0.93f),
                     CharacterRegion::Thorax, CharacterBoneId::Chest, 0.024f,
                     2.10f);
            // Pectoralis major: clavicular + sternocostal fan, broad blend.
            torsoSurfaceAt(1.335f, front, back, side);
            const float pecDepth = 0.017f + 0.003f * pScale;
            add(ellipsoidPrimitive(
                {sign * 0.070f * torsoF, 1.332f, front + 0.006f - pecDepth},
                {0.052f * pScale, 0.047f * pScale, pecDepth}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Thorax,
                CharacterBoneId::Chest, rotY(sign * 0.12f), 0.024f));
            torsoSurfaceAt(1.378f, front, back, side);
            add(ellipsoidPrimitive(
                {sign * 0.052f, 1.376f, front + 0.001f - 0.013f},
                {0.046f * pScale, 0.022f * pScale, 0.013f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Thorax,
                CharacterBoneId::Chest, rotY(sign * 0.08f), 0.017f));
            // Lateral pectoral fan into the anterior axillary fold.
            torsoSurfaceAt(1.345f, front, back, side);
            std::vector<glm::vec3> pecFan = {
                {sign * 0.095f * torsoF, 1.332f, front - 0.033f},
                {sign * 0.132f * torsoF, 1.354f, front - 0.074f},
                {sign * 0.152f * torsoF, 1.376f, 0.030f}};
            addSweep(pecFan, 5, 0.018f, 0.010f,
                     glm::vec3(sign * 0.55f, 0.1f, 0.83f),
                     CharacterRegion::Thorax, CharacterBoneId::Chest, 0.022f,
                     2.05f);
            // Sternocleidomastoid subtle neck cord.
            addSweep({{sign * 0.046f, 1.570f, 0.004f},
                      {sign * 0.032f, 1.490f, 0.030f},
                      {sign * 0.014f, 1.418f, 0.056f}},
                     6, 0.0085f, 0.0065f,
                     glm::vec3(sign * 0.35f, 0.15f, 0.92f),
                     CharacterRegion::Neck, CharacterBoneId::Neck, 0.016f,
                     2.0f);
            // Costal arch / rib margin soft contour.
            torsoSurfaceAt(1.255f, front, back, side);
            addSweep({{sign * 0.024f, 1.255f, front - 0.016f},
                      {sign * 0.085f, 1.248f, front - 0.028f},
                      {sign * 0.132f, 1.268f, 0.030f}},
                     6, 0.0070f, 0.0055f,
                     glm::vec3(sign * 0.35f, 0.05f, 0.93f),
                     CharacterRegion::Thorax, CharacterBoneId::Chest, 0.016f,
                     2.0f);
            // Rectus abdominis column (subtle; scales with tone).
            torsoSurfaceAt(1.110f, front, back, side);
            const float rectusDepth = 0.011f + 0.002f * abScale;
            add(ellipsoidPrimitive(
                {sign * 0.033f, 1.115f, front + 0.002f - rectusDepth},
                {0.019f * abScale, 0.086f, rectusDepth}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Abdomen,
                CharacterBoneId::Spine, id, 0.016f));
            // External oblique/flank soft fullness.
            torsoSurfaceAt(1.075f, front, back, side);
            add(ellipsoidPrimitive(
                {sign * (side - 0.015f), 1.090f, 0.006f},
                {0.017f, 0.070f, 0.050f + fat.flank * 0.020f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Abdomen,
                CharacterBoneId::Spine, id, 0.020f));
            // Back: erector spinae column along the thoracolumbar curve.
            std::vector<glm::vec3> erector;
            for (int k = 0; k < 6; ++k) {
                const float y = glm::mix(0.965f, 1.300f,
                                         static_cast<float>(k) / 5.0f);
                torsoSurfaceAt(y, front, back, side);
                erector.push_back(
                    {sign * 0.030f, y, back + 0.009f});
            }
            addSweep(erector, 8, 0.013f, 0.010f, glm::vec3(0.0f, 0.0f, -1.0f),
                     CharacterRegion::Thorax, CharacterBoneId::Chest, 0.020f,
                     2.05f);
            // Scapular/infraspinatus plane.
            torsoSurfaceAt(1.345f, front, back, side);
            add(ellipsoidPrimitive(
                {sign * 0.108f, 1.340f, back + 0.010f},
                {0.042f, 0.052f, 0.014f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Thorax,
                CharacterBoneId::Chest, rotY(sign * -0.12f), 0.022f));
            // Latissimus dorsi fan tapering into the flank.
            torsoSurfaceAt(1.150f, front, back, side);
            std::vector<glm::vec3> lat = {
                {sign * 0.060f, 1.140f, back + 0.011f},
                {sign * 0.102f, 1.235f, back + 0.013f},
                {sign * 0.142f, 1.325f, back + 0.011f}};
            addSweep(lat, 6, 0.025f * (0.65f + 0.35f * thoraxTone),
                     0.012f, glm::vec3(0.0f, 0.0f, -1.0f),
                     CharacterRegion::Thorax, CharacterBoneId::Chest, 0.022f,
                     2.08f);
            // Gluteus maximus/medius volume and gluteal fold.
            torsoSurfaceAt(0.920f, front, back, side);
            const float tPelvis = fat.silhouetteOffset(CharacterRegion::Pelvis, false);
            add(ellipsoidPrimitive(
                {sign * 0.079f, 0.912f, back + 0.032f},
                {0.067f * gScale + fat.gluteal * 0.008f,
                 0.072f * gScale + fat.gluteal * 0.006f,
                 0.038f + fat.gluteal * 0.012f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Pelvis,
                CharacterBoneId::Pelvis, rotY(sign * 0.08f), 0.028f));
            torsoSurfaceAt(0.985f, front, back, side);
            add(ellipsoidPrimitive(
                {sign * side * 0.62f, 0.982f, back + 0.036f},
                {0.040f, 0.032f, 0.028f + tPelvis * 0.5f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Pelvis,
                CharacterBoneId::Pelvis, id, 0.024f));
            addSweep({{sign * 0.024f, 0.862f, back + 0.030f},
                      {sign * 0.080f, 0.856f, back + 0.028f},
                      {sign * 0.138f, 0.874f, back + 0.054f}},
                     6, 0.0075f, 0.0060f, glm::vec3(0.0f, -0.2f, -0.98f),
                     CharacterRegion::Pelvis, CharacterBoneId::Pelvis, 0.018f,
                     2.0f);
        }
    }

    void buildAnatomicalFaceDetails() {
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const CharacterBoneId skull = CharacterBoneId::Skull;
        for (int s = -1; s <= 1; s += 2) {
            // Subtle philtrum ridge beside the upper lip.
            addSkinPrimitive(capsulePrimitive(
                {s * 0.0042f, 1.684f, 0.082f},
                {s * 0.0045f, 1.673f, 0.085f},
                0.0018f, 0.0016f, epi, AnatomicalLayer::SkinEpidermis,
                CharacterRegion::Face, skull, 0.010f));
        }
    }

    void buildAnatomicalLimbDetails() {
        const FatDistribution& fat = profile.fat;
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const glm::quat id(1.0f, 0.0f, 0.0f, 0.0f);
        const auto add = [&](const CharacterPrimitive& p) {
            addRuntimeSkinPrimitive(p);
        };
        const auto addSweep = [&](const std::vector<glm::vec3>& control,
                                  int sampleCount, float width,
                                  float thickness, const glm::vec3& normal,
                                  CharacterRegion region, CharacterBoneId bone,
                                  float blend, float power = 2.0f) {
            const std::vector<glm::vec3> pts =
                resamplePath(control, sampleCount);
            std::vector<CharacterSweepSample> samples;
            samples.reserve(pts.size());
            for (const glm::vec3& p : pts) {
                CharacterSweepSample sample;
                sample.position = p;
                sample.radii = glm::vec2(std::max(width, 0.001f),
                                         std::max(thickness, 0.001f));
                sample.normal = normal;
                samples.push_back(sample);
            }
            addRuntimeSkinPrimitive(sweptTubePrimitive(
                std::move(samples), epi, AnatomicalLayer::SkinEpidermis,
                region, bone, blend, power, 1.0f));
        };
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const float heightOff =
                profile.proportions.shoulderHeightOffsetForSide(left);
            const float limbF = profile.morphology.limbVolume;
            const float jointF = profile.morphology.jointFactor();
            const float shoulderF = profile.morphology.shoulderFactor();
            const CharacterBoneId bShoulder = left ? CharacterBoneId::LeftShoulder
                                                   : CharacterBoneId::RightShoulder;
            const CharacterBoneId bElbow = left ? CharacterBoneId::LeftElbow
                                                : CharacterBoneId::RightElbow;
            const CharacterBoneId bHip = left ? CharacterBoneId::LeftHip
                                              : CharacterBoneId::RightHip;
            const CharacterBoneId bKnee = left ? CharacterBoneId::LeftKnee
                                               : CharacterBoneId::RightKnee;
            const CharacterRegion regUpper = left ? CharacterRegion::LeftUpperArm
                                                  : CharacterRegion::RightUpperArm;
            const CharacterRegion regFore = left ? CharacterRegion::LeftForearm
                                                 : CharacterRegion::RightForearm;
            const CharacterRegion regThigh = left ? CharacterRegion::LeftThigh
                                                  : CharacterRegion::RightThigh;
            const CharacterRegion regCalf = left ? CharacterRegion::LeftLowerLeg
                                                 : CharacterRegion::RightLowerLeg;
            const float tUpper = fat.sideThickness(regUpper, left);
            const float tFore = fat.sideThickness(regFore, left);
            const float tThigh = fat.sideThickness(regThigh, left);
            const float tCalf = fat.sideThickness(regCalf, left);
            const float upperDef = 0.62f + 0.38f * definitionTone(regUpper);
            const float foreDef = 0.62f + 0.38f * definitionTone(regFore);
            const float thighDef = 0.62f + 0.38f * definitionTone(regThigh);
            const float calfDef = 0.62f + 0.38f * definitionTone(regCalf);
            const glm::vec3 shoulder = runtimeRestPos(bShoulder) +
                glm::vec3(0.0f, heightOff, 0.0f);
            const glm::vec3 elbow = runtimeRestPos(bElbow) +
                glm::vec3(0.0f, heightOff, 0.0f);
            const glm::vec3 hip = runtimeRestPos(bHip);
            const glm::vec3 knee = runtimeRestPos(bKnee);
            const glm::vec3 ankle = runtimeRestPos(
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle);
            const float armX = shoulder.x - s * 0.004f;

            // Deltoid anterior/lateral transition (broad, not a ball).
            add(ellipsoidPrimitive(
                {shoulder.x - s * 0.002f, shoulder.y - 0.032f, 0.012f},
                {(0.022f * upperDef + tUpper * 0.12f) * limbF * shoulderF,
                 0.038f, 0.018f * limbF}, epi,
                AnatomicalLayer::SkinEpidermis, regUpper, bShoulder, id,
                0.024f));
            // Biceps brachii belly (front) and triceps (back).
            add(ellipsoidPrimitive(
                {armX, shoulder.y - 0.140f, 0.031f},
                {(0.025f * upperDef + tUpper * 0.12f) * limbF,
                 0.058f * upperDef, 0.018f + tUpper * 0.10f}, epi,
                AnatomicalLayer::SkinEpidermis, regUpper, bShoulder, id,
                0.024f));
            add(ellipsoidPrimitive(
                {armX, shoulder.y - 0.155f, -0.031f},
                {(0.026f * upperDef + tUpper * 0.12f) * limbF,
                 0.062f * upperDef, 0.017f + tUpper * 0.10f}, epi,
                AnatomicalLayer::SkinEpidermis, regUpper, bShoulder, id,
                0.024f));
            // Elbow: olecranon posterior landmark and epicondyles.
            add(ellipsoidPrimitive(
                {elbow.x, elbow.y + 0.006f, -0.020f},
                {0.014f * jointF, 0.017f * jointF, 0.010f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, regFore, bElbow, id, 0.016f));
            add(ellipsoidPrimitive(
                {elbow.x + s * 0.018f, elbow.y, 0.0f},
                {0.0085f * jointF, 0.014f * jointF, 0.013f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, regFore, bElbow, id, 0.016f));
            // Forearm: brachioradialis ridge (lateral), flexors (front),
            // extensors (back), tapering smoothly to the wrist.
            addSweep({{armX + s * 0.006f, elbow.y - 0.025f, 0.004f},
                      {armX + s * 0.007f, elbow.y - 0.080f, 0.006f},
                      {armX + s * 0.003f, elbow.y - 0.165f, 0.003f}},
                     5, 0.012f * foreDef + tFore * 0.12f,
                     0.016f * foreDef + tFore * 0.12f,
                     glm::vec3(s * 0.55f, 0.0f, 0.83f), regFore, bElbow,
                     0.022f, 2.05f);
            add(ellipsoidPrimitive(
                {armX, elbow.y - 0.075f, 0.026f},
                {(0.022f * foreDef + tFore * 0.12f) * limbF,
                 0.052f * foreDef, 0.015f + tFore * 0.08f}, epi,
                AnatomicalLayer::SkinEpidermis, regFore, bElbow, id, 0.022f));
            add(ellipsoidPrimitive(
                {armX, elbow.y - 0.070f, -0.026f},
                {(0.021f * foreDef + tFore * 0.12f) * limbF,
                 0.048f * foreDef, 0.014f + tFore * 0.08f}, epi,
                AnatomicalLayer::SkinEpidermis, regFore, bElbow, id, 0.022f));

            // Thigh: quadriceps, vastus lateralis/medialis and hamstrings.
            add(ellipsoidPrimitive(
                {hip.x + s * 0.002f, hip.y - 0.190f, 0.060f},
                {(0.036f * thighDef + tThigh * 0.15f) * limbF,
                 0.110f * thighDef, 0.016f + tThigh * 0.10f}, epi,
                AnatomicalLayer::SkinEpidermis, regThigh, bHip, id, 0.028f));
            add(ellipsoidPrimitive(
                {hip.x + s * 0.047f, hip.y - 0.185f, 0.010f},
                {(0.026f * thighDef + tThigh * 0.12f) * limbF,
                 0.105f * thighDef, 0.030f}, epi,
                AnatomicalLayer::SkinEpidermis, regThigh, bHip, id, 0.026f));
            add(ellipsoidPrimitive(
                {hip.x - s * 0.014f, hip.y - 0.300f, 0.030f},
                {(0.024f * thighDef + tThigh * 0.12f) * limbF,
                 0.070f * thighDef, 0.022f}, epi,
                AnatomicalLayer::SkinEpidermis, regThigh, bHip, id, 0.024f));
            add(ellipsoidPrimitive(
                {hip.x, hip.y - 0.160f, -0.060f},
                {(0.038f * thighDef + tThigh * 0.12f) * limbF,
                 0.105f * thighDef, 0.017f + tThigh * 0.08f}, epi,
                AnatomicalLayer::SkinEpidermis, regThigh, bHip, rotY(0.0f),
                0.036f));
            // Knee: patella and condylar rim.
            add(ellipsoidPrimitive(
                {knee.x, knee.y + 0.010f, 0.041f},
                {0.020f * jointF, 0.024f * jointF, 0.011f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, regCalf, bKnee, id, 0.020f));
            add(ellipsoidPrimitive(
                {knee.x + s * 0.016f, knee.y - 0.004f, 0.026f},
                {0.011f * jointF, 0.019f * jointF, 0.014f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, regCalf, bKnee, id, 0.020f));
            add(ellipsoidPrimitive(
                {knee.x - s * 0.014f, knee.y - 0.006f, 0.024f},
                {0.010f * jointF, 0.018f * jointF, 0.013f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, regCalf, bKnee, id, 0.020f));
            // Calf: gastrocnemius medial/lateral heads, soleus, tibial crest
            // and Achilles taper.
            add(ellipsoidPrimitive(
                {knee.x - s * 0.017f, knee.y - 0.135f, -0.038f},
                {(0.024f * calfDef + tCalf * 0.12f) * limbF,
                 0.062f * calfDef, 0.018f + tCalf * 0.08f}, epi,
                AnatomicalLayer::SkinEpidermis, regCalf, bKnee, id, 0.026f));
            add(ellipsoidPrimitive(
                {knee.x + s * 0.018f, knee.y - 0.120f, -0.036f},
                {(0.022f * calfDef + tCalf * 0.12f) * limbF,
                 0.056f * calfDef, 0.017f + tCalf * 0.08f}, epi,
                AnatomicalLayer::SkinEpidermis, regCalf, bKnee, id, 0.026f));
            addSweep({{knee.x + s * 0.006f, knee.y - 0.035f, 0.036f},
                      {knee.x + s * 0.004f, knee.y - 0.170f, 0.022f},
                      {ankle.x + s * 0.002f, ankle.y + 0.060f, 0.016f}},
                     6, 0.009f, 0.007f, glm::vec3(0.0f, 0.0f, 1.0f),
                     regCalf, bKnee, 0.020f, 2.0f);
            addSweep({{ankle.x, knee.y - 0.220f, -0.032f},
                      {ankle.x, ankle.y + 0.080f, -0.024f},
                      {ankle.x, ankle.y + 0.010f, -0.016f}},
                     5, 0.010f, 0.008f, glm::vec3(0.0f, 0.0f, -1.0f),
                     regCalf, bKnee, 0.020f, 2.0f);
        }
    }

    // ── Static fat layer ───────────────────────────────────────────────
    void addFatPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        staticPrimitives.push_back(p);
    }

    void buildStaticFatLayer() {
        const FatDistribution& fat = profile.fat;
        const BodyProportions& prop = profile.proportions;
        const float chestHalf = prop.chestWidth * 0.50f;
        const float chestDepth = prop.chestDepth * 0.50f;
        const float waistHalf = prop.waistWidth * 0.46f;
        const float waistDepth = prop.waistDepth * 0.48f;
        const float hipHalf = prop.hipWidth * 0.49f;
        const float hipDepth = prop.hipDepth * 0.46f;
        const float visceral = fat.visceralExpansion();

        // Facial fat pads (buccal and malar).
        for (int s = -1; s <= 1; s += 2) {
            const float asym = 1.0f + s * profile.face.asymmetry * 0.12f;
            const float buccal = 0.010f + 0.028f *
                (0.5f * profile.face.buccalFat + 0.5f * fat.facialBuccal);
            const float malar = 0.006f + 0.020f *
                (0.5f * profile.face.malarFat + 0.5f * fat.facialMalar);
            addFatPrimitive(ellipsoidPrimitive(
                {s * 0.044f * asym, 1.682f, 0.064f},
                {buccal, buccal * 0.85f, buccal * 0.72f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::FacialFatCartilage,
                CharacterRegion::Face, CharacterBoneId::Skull,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addFatPrimitive(ellipsoidPrimitive(
                {s * 0.048f * asym, 1.708f, 0.070f},
                {malar, malar * 0.65f, malar * 0.60f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::FacialFatCartilage,
                CharacterRegion::Face, CharacterBoneId::Skull,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
        }
        // Neck subcutaneous collar.
        {
            const float t = fat.silhouetteOffset(CharacterRegion::Neck, false);
            addFatPrimitive(capsulePrimitive(
                {0.0f, 1.535f, 0.0f}, {0.0f, 1.620f, 0.005f},
                0.046f + t, 0.043f + t, CharacterMaterialStyle::Fat,
                AnatomicalLayer::SubcutaneousFat, CharacterRegion::Neck,
                CharacterBoneId::Neck, 0.004f));
        }
        // Thorax: chest/breast pads and back pads.
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const float tChest = fat.silhouetteOffset(CharacterRegion::Thorax, left);
            const float breast = 0.026f + fat.chest * 0.035f + tChest;
            addFatPrimitive(ellipsoidPrimitive(
                {s * chestHalf * 0.50f, 1.405f, chestDepth * 0.70f + 0.020f},
                {0.056f + tChest, 0.050f + fat.chest * 0.018f, breast},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                CharacterRegion::Thorax, CharacterBoneId::Chest,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.008f));
            const float backT = 0.010f + fat.back * 0.028f + tChest;
            addFatPrimitive(ellipsoidPrimitive(
                {s * chestHalf * 0.55f, 1.40f, -chestDepth * 0.78f - 0.008f},
                {0.060f + tChest, 0.075f, backT},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                CharacterRegion::Thorax, CharacterBoneId::Chest,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.008f));
        }
        // Abdomen: anterior pane, flank pads, visceral mass.
        {
            const float tAbd = fat.silhouetteOffset(CharacterRegion::Abdomen, false);
            addFatPrimitive(boxPrimitive(
                {0.0f, 1.16f, waistDepth * 0.72f},
                {waistHalf * 0.78f, 0.115f, 0.020f + tAbd * 0.9f}, 0.030f,
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                CharacterRegion::Abdomen, CharacterBoneId::Spine,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.010f));
            for (int s = -1; s <= 1; s += 2) {
                addFatPrimitive(ellipsoidPrimitive(
                    {s * (waistHalf * 0.92f + tAbd), 1.13f,
                     waistDepth * 0.10f},
                    {0.028f + tAbd + fat.flank * 0.030f, 0.085f,
                     0.070f + tAbd},
                    CharacterMaterialStyle::Fat,
                    AnatomicalLayer::SubcutaneousFat,
                    CharacterRegion::Abdomen, CharacterBoneId::Spine,
                    glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.010f));
            }
            // Visceral fat mass inside the abdominal cavity (does not scale
            // muscles/bones; expands abdominal skin silhouette).
            addFatPrimitive(ellipsoidPrimitive(
                {0.0f, 1.185f, 0.015f},
                {std::max(0.06f, waistHalf * 0.72f + visceral),
                 0.105f + visceral * 0.3f,
                 std::max(0.05f, waistDepth * 0.60f + visceral * 1.20f)},
                CharacterMaterialStyle::VisceralFat,
                AnatomicalLayer::VisceralFat, CharacterRegion::Abdomen,
                CharacterBoneId::Spine,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.010f));
            addFatPrimitive(ellipsoidPrimitive(
                {-0.022f, 1.24f, 0.015f},
                {waistHalf * 0.52f + visceral, 0.060f,
                 waistDepth * 0.45f + visceral},
                CharacterMaterialStyle::VisceralFat,
                AnatomicalLayer::VisceralFat, CharacterRegion::Abdomen,
                CharacterBoneId::Spine,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.010f));
        }
        // Pelvis: hip and gluteal pads.
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const float tHip = fat.silhouetteOffset(CharacterRegion::Pelvis, left);
            addFatPrimitive(ellipsoidPrimitive(
                {s * (hipHalf * 0.65f + tHip * 0.5f), 0.955f, -0.005f},
                {0.060f + tHip, 0.080f, 0.072f + tHip},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                CharacterRegion::Pelvis, CharacterBoneId::Pelvis,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.010f));
            addFatPrimitive(ellipsoidPrimitive(
                {s * 0.080f, 0.915f, -(hipDepth * 0.78f + 0.020f)},
                {0.070f + tHip, 0.075f + fat.gluteal * 0.020f,
                 0.050f + tHip + fat.gluteal * 0.022f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                CharacterRegion::Pelvis, CharacterBoneId::Pelvis,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.010f));
        }
        // Arms, forearms, thighs, calves and joint pads.
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const BodyProportions& p = profile.proportions;
            const float armLen = p.armLengthForSide(left);
            const float upperLen = 0.27f * armLen * p.upperArmScale;
            const float foreLen = 0.24f * armLen * p.forearmScale;
            const float legLen = p.legLengthForSide(left);
            const float thighLen = 0.45f * legLen * p.thighScale;
            const float calfLen = 0.42f * legLen * p.calfScale;
            const glm::vec3 shoulder = restPos(left ? CharacterBoneId::LeftShoulder
                                                    : CharacterBoneId::RightShoulder);
            const glm::vec3 elbowBase = restPos(left ? CharacterBoneId::LeftElbow
                                                     : CharacterBoneId::RightElbow);
            const glm::vec3 wristBase = restPos(left ? CharacterBoneId::LeftWrist
                                                     : CharacterBoneId::RightWrist);
            const glm::vec3 hip = restPos(left ? CharacterBoneId::LeftHip
                                               : CharacterBoneId::RightHip);
            const glm::vec3 kneeBase = restPos(left ? CharacterBoneId::LeftKnee
                                                    : CharacterBoneId::RightKnee);
            const glm::vec3 ankleBase = restPos(left ? CharacterBoneId::LeftAnkle
                                                     : CharacterBoneId::RightAnkle);
            const float tUpper = fat.sideThickness(
                left ? CharacterRegion::LeftUpperArm
                     : CharacterRegion::RightUpperArm, left);
            const float tFore = fat.sideThickness(
                left ? CharacterRegion::LeftForearm
                     : CharacterRegion::RightForearm, left);
            const float tThigh = fat.sideThickness(
                left ? CharacterRegion::LeftThigh
                     : CharacterRegion::RightThigh, left);
            const float tCalf = fat.sideThickness(
                left ? CharacterRegion::LeftLowerLeg
                     : CharacterRegion::RightLowerLeg, left);
            const float jointPad = fat.jointPadThickness();

            // Upper arm pad.
            const glm::vec3 upperA = shoulder + glm::vec3(0.0f, -0.015f, 0.0f);
            const glm::vec3 upperB = shoulder + glm::vec3(0.0f,
                -upperLen + 0.020f, 0.0f);
            addFatPrimitive(capsulePrimitive(
                upperA, upperB, 0.050f + tUpper + jointPad, 0.041f + tUpper,
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                left ? CharacterRegion::LeftUpperArm
                     : CharacterRegion::RightUpperArm,
                left ? CharacterBoneId::LeftShoulder
                     : CharacterBoneId::RightShoulder, 0.008f));
            // Forearm pad (authored around base elbow, scaled length).
            const glm::vec3 foreA = elbowBase + glm::vec3(0.0f, -0.005f, 0.0f);
            const glm::vec3 foreB = elbowBase + glm::vec3(0.0f,
                -foreLen + 0.010f, 0.0f);
            addFatPrimitive(capsulePrimitive(
                foreA, foreB, 0.041f + tFore + jointPad, 0.029f + tFore,
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                left ? CharacterRegion::LeftForearm
                     : CharacterRegion::RightForearm,
                left ? CharacterBoneId::LeftElbow
                     : CharacterBoneId::RightElbow, 0.008f));
            (void)wristBase;
            // Thigh pad.
            const glm::vec3 thighA = hip + glm::vec3(0.0f, -0.02f, 0.0f);
            const glm::vec3 thighB = hip + glm::vec3(0.0f,
                -thighLen + 0.025f, 0.0f);
            addFatPrimitive(capsulePrimitive(
                thighA, thighB, 0.082f + tThigh + jointPad,
                0.056f + tThigh, CharacterMaterialStyle::Fat,
                AnatomicalLayer::SubcutaneousFat,
                left ? CharacterRegion::LeftThigh : CharacterRegion::RightThigh,
                left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip,
                0.010f));
            // Calf pad.
            const glm::vec3 calfA = kneeBase + glm::vec3(0.0f, -0.015f, 0.0f);
            const glm::vec3 calfB = kneeBase + glm::vec3(0.0f,
                -calfLen + 0.020f, -0.008f);
            addFatPrimitive(capsulePrimitive(
                calfA, calfB, 0.052f + tCalf + jointPad * 0.5f,
                0.031f + tCalf, CharacterMaterialStyle::Fat,
                AnatomicalLayer::SubcutaneousFat,
                left ? CharacterRegion::LeftLowerLeg
                     : CharacterRegion::RightLowerLeg,
                left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee,
                0.008f));
            (void)s;
            (void)ankleBase;
            // Plantar fat pad under the foot.
            const float tFoot = fat.sideThickness(
                left ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot,
                left);
            addFatPrimitive(ellipsoidPrimitive(
                {s * 0.09f, 0.022f, -0.015f},
                {0.046f * profile.leftFoot.widthScale + tFoot * 0.5f,
                 0.012f, 0.080f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                left ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot,
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
            addFatPrimitive(ellipsoidPrimitive(
                {s * 0.09f, 0.022f, 0.060f},
                {0.050f + tFoot * 0.4f, 0.014f, 0.042f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                left ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot,
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.004f));
        }
        buildDeepAdiposeLayer();
    }

    // Task 13: independently represented deep subcutaneous adipose layer and
    // fibrous septa connecting dermis toward the underlying deep fascia.
    // Runs at the end of buildStaticFatLayer so the superficial envelope is
    // unchanged while deep compartments compress/vary inside it.
    void buildDeepAdiposeLayer() {
        const FatDistribution& fat = profile.fat;
        const BodyProportions& prop = profile.proportions;
        const float chestHalf = prop.chestWidth * 0.50f;
        const float chestDepth = prop.chestDepth * 0.50f;
        const float waistHalf = prop.waistWidth * 0.46f;
        const float waistDepth = prop.waistDepth * 0.48f;
        const float hipHalf = prop.hipWidth * 0.49f;
        const float hipDepth = prop.hipDepth * 0.46f;
        const float depthScale = std::clamp(
            0.35f + fat.deepSubcutaneous * 0.95f, 0.35f, 1.35f);
        const auto addDeep = [&](const CharacterPrimitive& p) {
            if (!includes(p.region)) return;
            staticPrimitives.push_back(p);
        };
        const auto deepPrim = [&](const glm::vec3& center,
                                  const glm::vec3& radii,
                                  CharacterRegion region, CharacterBoneId bone,
                                  const glm::quat& rot = glm::quat(1, 0, 0, 0)) {
            const float d = fat.deepThickness(region, characterRegionIsLeft(region));
            return ellipsoidPrimitive(center,
                radii * depthScale + glm::vec3(0.004f + d * 0.30f),
                CharacterMaterialStyle::Fat, AnatomicalLayer::DeepSubcutaneousFat,
                region, bone, rot, 0.008f);
        };
        // Neck and trunk deep compartments.
        {
            const float d = fat.deepThickness(CharacterRegion::Neck, false);
            addDeep(capsulePrimitive({0.0f, 1.545f, 0.0f}, {0.0f, 1.610f, 0.004f},
                0.030f * depthScale + d * 0.2f, 0.028f * depthScale + d * 0.2f,
                CharacterMaterialStyle::Fat, AnatomicalLayer::DeepSubcutaneousFat,
                CharacterRegion::Neck, CharacterBoneId::Neck, 0.008f));
        }
        for (int s = -1; s <= 1; s += 2) {
            addDeep(deepPrim({s * chestHalf * 0.48f, 1.390f,
                              chestDepth * 0.52f},
                             {0.048f, 0.052f, 0.026f},
                             CharacterRegion::Thorax, CharacterBoneId::Chest));
            addDeep(deepPrim({s * chestHalf * 0.52f, 1.390f,
                              -chestDepth * 0.58f},
                             {0.050f, 0.060f, 0.024f},
                             CharacterRegion::Thorax, CharacterBoneId::Chest));
            addDeep(deepPrim({s * (waistHalf * 0.72f), 1.110f,
                              waistDepth * 0.10f},
                             {0.026f, 0.070f, 0.040f},
                             CharacterRegion::Abdomen, CharacterBoneId::Spine));
            addDeep(deepPrim({s * (hipHalf * 0.55f), 0.932f,
                              -(hipDepth * 0.62f)},
                             {0.050f, 0.060f, 0.032f},
                             CharacterRegion::Pelvis, CharacterBoneId::Pelvis));
        }
        addDeep(deepPrim({0.0f, 1.120f, waistDepth * 0.52f},
                         {waistHalf * 0.62f, 0.095f, 0.030f},
                         CharacterRegion::Abdomen, CharacterBoneId::Spine));
        addDeep(deepPrim({0.0f, 0.955f, -hipDepth * 0.36f},
                         {hipHalf * 0.65f, 0.060f, 0.034f},
                         CharacterRegion::Pelvis, CharacterBoneId::Pelvis));
        // Limb deep fat compartments.
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const glm::vec3 shoulder = restPos(left ? CharacterBoneId::LeftShoulder
                                                    : CharacterBoneId::RightShoulder);
            const glm::vec3 elbow = restPos(left ? CharacterBoneId::LeftElbow
                                                 : CharacterBoneId::RightElbow);
            const glm::vec3 hip = restPos(left ? CharacterBoneId::LeftHip
                                               : CharacterBoneId::RightHip);
            const glm::vec3 knee = restPos(left ? CharacterBoneId::LeftKnee
                                                : CharacterBoneId::RightKnee);
            const glm::vec3 ankle = restPos(left ? CharacterBoneId::LeftAnkle
                                                 : CharacterBoneId::RightAnkle);
            const CharacterRegion armR = left ? CharacterRegion::LeftUpperArm
                                              : CharacterRegion::RightUpperArm;
            const CharacterRegion foreR = left ? CharacterRegion::LeftForearm
                                               : CharacterRegion::RightForearm;
            const CharacterRegion thighR = left ? CharacterRegion::LeftThigh
                                                : CharacterRegion::RightThigh;
            const CharacterRegion calfR = left ? CharacterRegion::LeftLowerLeg
                                               : CharacterRegion::RightLowerLeg;
            const float dArm = fat.deepThickness(armR, left);
            addDeep(capsulePrimitive(
                shoulder + glm::vec3(0, -0.02f, 0),
                glm::mix(shoulder, elbow, 0.85f),
                0.030f * depthScale + dArm * 0.25f,
                0.025f * depthScale + dArm * 0.25f,
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, armR,
                left ? CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder,
                0.008f));
            const float dFore = fat.deepThickness(foreR, left);
            addDeep(capsulePrimitive(
                elbow + glm::vec3(0, -0.01f, 0),
                glm::mix(elbow, restPos(left ? CharacterBoneId::LeftWrist
                                             : CharacterBoneId::RightWrist), 0.85f),
                0.023f * depthScale + dFore * 0.25f,
                0.018f * depthScale + dFore * 0.25f,
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, foreR,
                left ? CharacterBoneId::LeftElbow : CharacterBoneId::RightElbow,
                0.008f));
            const float dThigh = fat.deepThickness(thighR, left);
            addDeep(capsulePrimitive(
                hip + glm::vec3(0, -0.02f, 0), glm::mix(hip, knee, 0.88f),
                0.052f * depthScale + dThigh * 0.28f,
                0.040f * depthScale + dThigh * 0.28f,
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, thighR,
                left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip,
                0.010f));
            const float dCalf = fat.deepThickness(calfR, left);
            addDeep(capsulePrimitive(
                knee + glm::vec3(0, -0.02f, -0.008f),
                glm::mix(knee, ankle, 0.85f) + glm::vec3(0, 0, -0.010f),
                0.034f * depthScale + dCalf * 0.25f,
                0.022f * depthScale + dCalf * 0.25f,
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, calfR,
                left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee,
                0.008f));
            (void)s;
        }
        // Head, face, hand, knee, ankle and foot deep compartments complete
        // the regional inventory (scalp/galea, malar/buccal/chin, palmar and
        // plantar pads, peripatellar and retinacular ankle fat).
        {
            addDeep(ellipsoidPrimitive({0.0f, 1.730f, 0.020f},
                {0.072f * depthScale, 0.060f * depthScale, 0.075f * depthScale},
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, CharacterRegion::Head,
                CharacterBoneId::Skull, glm::quat(1, 0, 0, 0), 0.010f));
            for (int s = -1; s <= 1; s += 2) {
                const float d = fat.deepThickness(CharacterRegion::Face, false);
                addDeep(ellipsoidPrimitive({s * 0.042f, 1.686f, 0.058f},
                    {0.022f * depthScale + d * 0.3f, 0.020f * depthScale,
                     0.018f * depthScale + d * 0.25f},
                    CharacterMaterialStyle::Fat,
                    AnatomicalLayer::DeepSubcutaneousFat, CharacterRegion::Face,
                    CharacterBoneId::Skull, glm::quat(1, 0, 0, 0), 0.008f));
            }
            addDeep(ellipsoidPrimitive({0.0f, 1.640f, 0.074f},
                {0.026f * depthScale, 0.018f * depthScale, 0.018f * depthScale},
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, CharacterRegion::Face,
                CharacterBoneId::Mandible, glm::quat(1, 0, 0, 0), 0.008f));
        }
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const CharacterRegion handR = left ? CharacterRegion::LeftHand
                                               : CharacterRegion::RightHand;
            const CharacterRegion footR = left ? CharacterRegion::LeftFoot
                                               : CharacterRegion::RightFoot;
            const CharacterRegion kneeR = left ? CharacterRegion::LeftThigh
                                               : CharacterRegion::RightThigh;
            const CharacterRegion ankleR = left ? CharacterRegion::LeftLowerLeg
                                                : CharacterRegion::RightLowerLeg;
            const glm::vec3 wrist = restPos(left ? CharacterBoneId::LeftWrist
                                                 : CharacterBoneId::RightWrist);
            const glm::vec3 knee = restPos(left ? CharacterBoneId::LeftKnee
                                                : CharacterBoneId::RightKnee);
            const glm::vec3 ankle = restPos(left ? CharacterBoneId::LeftAnkle
                                                 : CharacterBoneId::RightAnkle);
            const float dHand = fat.deepThickness(handR, left);
            addDeep(ellipsoidPrimitive({wrist.x, wrist.y - 0.060f, 0.014f},
                {0.030f * depthScale + dHand * 0.25f, 0.048f * depthScale,
                 0.012f * depthScale + dHand * 0.25f},
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, handR,
                left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist,
                glm::quat(1, 0, 0, 0), 0.006f));
            const float dFoot = fat.deepThickness(footR, left);
            addDeep(ellipsoidPrimitive({s * 0.090f, 0.020f, 0.020f},
                {0.044f * depthScale, 0.012f * depthScale,
                 0.060f * depthScale + dFoot * 0.2f},
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, footR,
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle,
                glm::quat(1, 0, 0, 0), 0.006f));
            const float dKnee = fat.deepThickness(kneeR, left);
            addDeep(ellipsoidPrimitive({knee.x, knee.y, knee.z + 0.040f},
                {0.034f * depthScale + dKnee * 0.2f, 0.044f * depthScale,
                 0.026f * depthScale + dKnee * 0.2f},
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, kneeR,
                left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee,
                glm::quat(1, 0, 0, 0), 0.008f));
            const float dAnkle = fat.deepThickness(ankleR, left);
            addDeep(ellipsoidPrimitive({ankle.x, ankle.y - 0.025f, ankle.z},
                {0.030f * depthScale + dAnkle * 0.2f, 0.030f * depthScale,
                 0.032f * depthScale + dAnkle * 0.2f},
                CharacterMaterialStyle::Fat,
                AnatomicalLayer::DeepSubcutaneousFat, ankleR,
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle,
                glm::quat(1, 0, 0, 0), 0.008f));
        }
        // Fibrous septa per regional compartment: thin curved plates/strips
        // spanning the superficial-to-deep adipose boundary.
        const auto compartments = AdiposeCompartmentCatalogue::createDefaultHuman();
        for (size_t ci = 0; ci < compartments.size(); ++ci) {
            const AdiposeCompartment& c = compartments[ci];
            if (!includes(c.region)) continue;
            glm::vec3 anchor(0.0f);
            glm::vec3 normal(0.0f, 0.0f, 1.0f);
            switch (c.region) {
                case CharacterRegion::Head: anchor = {0.0f, 1.735f, 0.030f}; normal = {0.0f, 0.2f, 1.0f}; break;
                case CharacterRegion::Face: anchor = {c.left ? 0.036f : -0.036f, 1.680f, 0.075f}; normal = {0.4f, 0.0f, 1.0f}; break;
                case CharacterRegion::Neck: anchor = {c.left ? 0.025f : -0.025f, 1.555f, 0.030f}; normal = {0.5f, 0.0f, 1.0f}; break;
                case CharacterRegion::Thorax: anchor = {c.left ? 0.080f : -0.080f, 1.390f, c.left ? 0.075f : 0.075f}; normal = {0.2f, 0.0f, 1.0f}; break;
                case CharacterRegion::Abdomen: anchor = {c.left ? 0.085f : (c.id.find("flank") != std::string::npos ? -0.085f : 0.0f), 1.130f, c.id.find("flank") != std::string::npos ? 0.030f : 0.085f}; normal = {c.id.find("flank") != std::string::npos ? 1.0f : 0.0f, 0.0f, c.id.find("flank") != std::string::npos ? 0.0f : 1.0f}; break;
                case CharacterRegion::Pelvis: anchor = {c.left ? 0.075f : -0.075f, 0.930f, -0.045f}; normal = {0.0f, 0.0f, -1.0f}; break;
                case CharacterRegion::LeftUpperArm: case CharacterRegion::RightUpperArm:
                    anchor = {c.left ? 0.205f : -0.205f, 1.280f, 0.020f}; normal = {0.8f, 0.0f, 0.4f}; break;
                case CharacterRegion::LeftForearm: case CharacterRegion::RightForearm:
                    anchor = {c.left ? 0.205f : -0.205f, 1.030f, 0.020f}; normal = {0.8f, 0.0f, 0.4f}; break;
                case CharacterRegion::LeftHand: case CharacterRegion::RightHand:
                    anchor = {c.left ? 0.205f : -0.205f, 0.880f, 0.014f}; normal = {0.4f, 0.0f, 1.0f}; break;
                case CharacterRegion::LeftThigh: case CharacterRegion::RightThigh:
                    anchor = {c.left ? 0.095f : -0.095f, 0.720f, 0.030f}; normal = {0.5f, 0.0f, 0.8f}; break;
                case CharacterRegion::LeftLowerLeg: case CharacterRegion::RightLowerLeg:
                    anchor = {c.left ? 0.090f : -0.090f, 0.300f, -0.020f}; normal = {0.5f, 0.0f, -0.8f}; break;
                case CharacterRegion::LeftFoot: case CharacterRegion::RightFoot:
                    anchor = {c.left ? 0.090f : -0.090f, 0.045f, 0.035f}; normal = {0.0f, 0.0f, 1.0f}; break;
                default: anchor = {c.left ? 0.08f : -0.08f, 1.0f, 0.04f}; break;
            }
            const float density = std::clamp(c.septaDensity *
                (0.55f + 0.45f * fat.septaDensity), 0.0f, 1.0f);
            const int strips = 2;
            const glm::vec3 n = glm::normalize(normal);
            const glm::vec3 tangent = glm::normalize(glm::cross(
                n, glm::vec3(0.0f, 1.0f, 0.0f)));
            const glm::vec3 bitangent = glm::cross(n, tangent);
            for (int k = 0; k < strips; ++k) {
                const float phase = static_cast<float>(ci * 2u + k) * 1.618f;
                const glm::vec3 offset = tangent * (0.014f * std::sin(phase)) +
                                         bitangent * (0.010f * std::cos(phase));
                const float angle = glm::radians(c.septaOrientationDeg);
                const glm::quat rot = glm::angleAxis(angle, n);
                const float d = fat.deepThickness(c.region, c.left);
                CharacterPrimitive septum = boxPrimitive(
                    anchor + offset + n * (0.012f + d * 0.15f),
                    {0.018f, 0.024f + density * 0.008f, 0.0012f}, 0.0008f,
                    CharacterMaterialStyle::Fascia,
                    AnatomicalLayer::AdiposeSeptum, c.region,
                    characterRegionBone(c.region), rot, 0.0012f);
                addDeep(septum);
            }
        }
    }

    // Task 13: regional follicle/gland/nail-bed appendage foundations placed
    // on the actual body anchors with non-uniform regional distribution.
    void buildStaticSkinAppendages() {
        // Thick-skin stratum lucidum: palms and soles only.
        const glm::vec3 lucidumAnchors[4] = {
            {0.193f, 0.780f, 0.012f}, {-0.193f, 0.780f, 0.012f},
            {0.085f, 0.014f, 0.045f}, {-0.085f, 0.014f, 0.045f}};
        const CharacterRegion lucidumRegions[4] = {
            CharacterRegion::LeftHand, CharacterRegion::RightHand,
            CharacterRegion::LeftFoot, CharacterRegion::RightFoot};
        const glm::vec3 lucidumRadii[4] = {
            {0.032f, 0.040f, 0.006f}, {0.032f, 0.040f, 0.006f},
            {0.036f, 0.010f, 0.060f}, {0.036f, 0.010f, 0.060f}};
        for (int i = 0; i < 4; ++i) {
            CharacterPrimitive luc = ellipsoidPrimitive(
                lucidumAnchors[i], lucidumRadii[i],
                CharacterMaterialStyle::SkinEpidermis,
                AnatomicalLayer::EpidermisLucidum, lucidumRegions[i],
                characterRegionBone(lucidumRegions[i]),
                glm::quat(1, 0, 0, 0), 0.002f);
            luc.surfaceGroup = CharacterSurfaceGroupId::kEpidermisStrata;
            addRuntimeSkinPrimitive(luc);
        }
        const auto appendages = SkinAppendageCatalogue::createDefaultHuman();
        struct SurfaceSample {
            glm::vec3 point{0.0f};
            glm::vec3 normal{0.0f, 0.0f, 1.0f};
        };
        const auto regionSamples = [&](CharacterRegion region,
                                       bool left) {
            std::vector<SurfaceSample> samples;
            for (const CharacterPrimitive& p : runtimePrimitives) {
                if (p.region != region) continue;
                if (p.layer != AnatomicalLayer::SkinEpidermis ||
                    p.style != CharacterMaterialStyle::SkinEpidermis)
                    continue;
                const glm::quat rot = glm::normalize(p.rotation);
                if (p.kind == CharacterPrimitiveKind::SweptTube &&
                    !p.sweep.empty()) {
                    const size_t n = p.sweep.size();
                    const size_t picks[3] = {
                        n / 4u, n / 2u, (n * 3u) / 4u};
                    for (size_t pi = 0; pi < 3; ++pi) {
                        const size_t si = std::min(picks[pi], n - 1u);
                        const CharacterSweepSample& sm = p.sweep[si];
                        const glm::vec3 center =
                            p.center + rot * sm.position;
                        const CharacterSweepSample& prev =
                            p.sweep[si > 0u ? si - 1u : si];
                        const CharacterSweepSample& next =
                            p.sweep[si + 1u < n ? si + 1u : si];
                        glm::vec3 tangent = rot * (next.position - prev.position);
                        if (glm::length(tangent) < 1.0e-5f)
                            tangent = glm::vec3(0.0f, 1.0f, 0.0f);
                        tangent = glm::normalize(tangent);
                        glm::vec3 up = rot * sm.normal;
                        up -= tangent * glm::dot(up, tangent);
                        if (glm::length(up) < 1.0e-4f)
                            up = glm::vec3(0.0f, 0.0f, 1.0f);
                        up = glm::normalize(up);
                        glm::vec3 side = glm::cross(tangent, up);
                        if (glm::length(side) < 1.0e-4f)
                            side = glm::vec3(1.0f, 0.0f, 0.0f);
                        side = glm::normalize(side);
                        const glm::vec3 front = center + up * sm.radii.y;
                        const glm::vec3 back = center - up * sm.radii.y;
                        const glm::vec3 lateral = center + side * sm.radii.x;
                        const glm::vec3 medial = center - side * sm.radii.x;
                        samples.push_back({front, up});
                        samples.push_back({back, -up});
                        samples.push_back({lateral, side});
                        samples.push_back({medial, -side});
                    }
                } else if (p.kind == CharacterPrimitiveKind::Ellipsoid ||
                           p.kind == CharacterPrimitiveKind::TaperedCapsule ||
                           p.kind == CharacterPrimitiveKind::Sphere) {
                    const glm::vec3 axes[5] = {
                        {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f},
                        {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
                        {0.0f, 1.0f, 0.0f}};
                    for (const glm::vec3& a : axes) {
                        const glm::vec3 nrm = glm::normalize(rot * a);
                        const glm::vec3 local = rot * a;
                        const glm::vec3 r = p.radii;
                        const glm::vec3 q(p.center +
                            rot * glm::vec3(local.x * r.x, local.y * r.y,
                                            local.z * r.z));
                        samples.push_back({q, nrm});
                    }
                }
                if (samples.size() >= 48u) break;
            }
            if (samples.empty()) {
                glm::vec3 fallback(0.0f, 1.0f, 0.04f);
                if (region == CharacterRegion::Head) fallback = {0.0f, 1.80f, 0.02f};
                else if (region == CharacterRegion::Face) fallback = {0.0f, 1.68f, 0.08f};
                else if (region == CharacterRegion::LeftEye) fallback = {0.031f, 1.642f, 0.083f};
                else if (region == CharacterRegion::RightEye) fallback = {-0.031f, 1.642f, 0.083f};
                else if (region == CharacterRegion::Neck) fallback = {0.0f, 1.50f, 0.05f};
                else if (region == CharacterRegion::Thorax) fallback = {0.0f, 1.32f, 0.11f};
                else if (region == CharacterRegion::Abdomen) fallback = {0.0f, 1.10f, 0.08f};
                else if (region == CharacterRegion::Pelvis) fallback = {0.0f, 0.90f, 0.08f};
                else if (region == CharacterRegion::LeftHand) fallback = {0.193f, 0.78f, 0.0f};
                else if (region == CharacterRegion::RightHand) fallback = {-0.193f, 0.78f, 0.0f};
                else if (region == CharacterRegion::LeftFoot) fallback = {0.085f, 0.03f, 0.08f};
                else if (region == CharacterRegion::RightFoot) fallback = {-0.085f, 0.03f, 0.08f};
                else fallback.x = left ? 0.16f : -0.16f;
                samples.push_back({fallback, glm::normalize(fallback)});
            }
            return samples;
        };
        // Nail beds/folds are tied to the existing conformal nail plates.
        const auto nailMatches = [&](const SkinAppendage& a) {
            std::vector<CharacterPrimitive> plates;
            const bool hand = a.region == CharacterRegion::LeftHand ||
                              a.region == CharacterRegion::RightHand;
            for (const CharacterPrimitive& p : runtimePrimitives) {
                if (p.layer != AnatomicalLayer::Nails ||
                    p.kind != CharacterPrimitiveKind::CurvedPlate)
                    continue;
                if (characterRegionIsLeft(p.region) != a.left) continue;
                const bool regionHand = characterRegionIsHandDigit(p.region) ||
                    p.region == CharacterRegion::LeftHand ||
                    p.region == CharacterRegion::RightHand;
                const bool regionFoot = characterRegionIsFootToes(p.region) ||
                    p.region == CharacterRegion::LeftFoot ||
                    p.region == CharacterRegion::RightFoot;
                if (hand ? regionHand : regionFoot)
                    plates.push_back(p);
            }
            return plates;
        };
        for (size_t i = 0; i < appendages.size(); ++i) {
            const SkinAppendage& a = appendages[i];
            if (!includes(a.region)) continue;
            if (a.type == SkinAppendageType::NailBed) {
                for (const CharacterPrimitive& plate : nailMatches(a)) {
                    const glm::quat rot = glm::normalize(plate.rotation);
                    const glm::vec3 dorsal = rot * glm::vec3(0.0f, 0.0f, 1.0f);
                    const glm::vec3 bedCenter =
                        plate.center - dorsal * (plate.radii.z + 0.0006f);
                    CharacterPrimitive bed = ellipsoidPrimitive(
                        bedCenter,
                        {std::max(plate.radii.x * 0.78f, 0.0015f),
                         std::max(plate.radii.y * 0.80f, 0.0015f),
                         0.0009f},
                        CharacterMaterialStyle::SkinDermis,
                        AnatomicalLayer::SkinAppendage, plate.region,
                        plate.bone, rot, 0.0008f);
                    bed.surfaceGroup =
                        CharacterSurfaceGroupId::kSkinAppendage;
                    addRuntimeSkinPrimitive(bed);
                }
                continue;
            }
            if (a.type == SkinAppendageType::NailFold) {
                for (const CharacterPrimitive& plate : nailMatches(a)) {
                    const glm::quat rot = glm::normalize(plate.rotation);
                    const glm::vec3 lateral = rot * glm::vec3(1.0f, 0.0f, 0.0f);
                    const glm::vec3 along = rot * glm::vec3(0.0f, 1.0f, 0.0f);
                    const glm::vec3 dorsal = rot * glm::vec3(0.0f, 0.0f, 1.0f);
                    const glm::vec3 proximal = plate.center -
                        along * (plate.radii.y * 0.90f) +
                        dorsal * (plate.radii.z * 0.7f);
                    CharacterPrimitive fold = capsulePrimitive(
                        proximal - lateral * (plate.radii.x * 0.85f),
                        proximal + lateral * (plate.radii.x * 0.85f),
                        0.00075f, 0.00070f,
                        CharacterMaterialStyle::SkinDermis,
                        AnatomicalLayer::SkinAppendage, plate.region,
                        plate.bone, 0.0008f);
                    fold.surfaceGroup =
                        CharacterSurfaceGroupId::kSkinAppendage;
                    addRuntimeSkinPrimitive(fold);
                }
                continue;
            }
            const bool hair = a.type == SkinAppendageType::HairFollicle;
            const bool sebaceous = a.type == SkinAppendageType::SebaceousGland;
            const bool apocrine =
                a.type == SkinAppendageType::ApocrineSweatGland;
            const float density = hair
                ? std::clamp(profile.skin.hairFollicleDensity, 0.0f, 1.0f)
                : sebaceous
                    ? std::clamp(profile.skin.sebaceousGlandDensity, 0.0f, 1.0f)
                : apocrine
                    ? std::clamp(profile.skin.apocrineGlandDensity, 0.0f, 1.0f)
                    : std::clamp(profile.skin.eccrineGlandDensity, 0.0f, 1.0f);
            const std::vector<SurfaceSample> samples =
                regionSamples(a.region, a.left);
            const float densityScale = 0.55f + 0.45f * density;
            const int desired = hair
                ? std::clamp(static_cast<int>(
                      std::round(a.densityPerCm2 / 45.0f)) + 1, 1, 5)
                : std::clamp(static_cast<int>(
                      std::round(a.densityPerCm2 / 190.0f)) + 1, 1, 4);
            const int count = std::max(
                1, static_cast<int>(std::round(desired * densityScale)));
            for (int k = 0; k < count; ++k) {
                const size_t sampleIndex =
                    (i * 7u + static_cast<size_t>(k) * 11u) %
                    samples.size();
                const SurfaceSample& sm = samples[sampleIndex];
                const glm::vec3 nrm = glm::normalize(sm.normal);
                CharacterPrimitive prim;
                if (hair) {
                    glm::vec3 tangent = glm::cross(
                        nrm, std::abs(nrm.y) < 0.9f
                                 ? glm::vec3(0.0f, 1.0f, 0.0f)
                                 : glm::vec3(1.0f, 0.0f, 0.0f));
                    if (glm::length(tangent) < 1.0e-4f)
                        tangent = glm::vec3(1.0f, 0.0f, 0.0f);
                    tangent = glm::normalize(tangent);
                    const glm::vec3 bitangent =
                        glm::normalize(glm::cross(nrm, tangent));
                    const float ang = glm::radians(a.orientationDeg);
                    const float swirl = std::sin(static_cast<float>(i * 3u + k));
                    const glm::vec3 dir = glm::normalize(
                        nrm + tangent * (std::sin(ang) * 0.34f) +
                        bitangent * (swirl * 0.22f));
                    const float length = std::clamp(
                        a.sizeMm * 0.030f * (0.7f + 0.6f * density),
                        0.009f, 0.035f);
                    const float radius = std::clamp(
                        length * 0.055f, 0.00065f, 0.0017f);
                    prim = capsulePrimitive(
                        sm.point - nrm * 0.0016f,
                        sm.point + dir * length, radius * 1.25f, radius * 0.55f,
                        CharacterMaterialStyle::Hair,
                        AnatomicalLayer::SkinAppendage, a.region,
                        characterRegionBone(a.region), 0.0008f);
                } else {
                    const float r = std::clamp(
                        a.sizeMm * 0.0085f * (0.8f + 0.4f * density),
                        0.0014f, 0.0042f);
                    prim = ellipsoidPrimitive(
                        sm.point - nrm * (r * 0.55f),
                        {r, r, r * 0.78f},
                        (sebaceous || apocrine)
                            ? CharacterMaterialStyle::Fat
                            : CharacterMaterialStyle::SkinDermis,
                        AnatomicalLayer::SkinAppendage, a.region,
                        characterRegionBone(a.region),
                        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.0010f);
                }
                prim.surfaceGroup =
                    CharacterSurfaceGroupId::kSkinAppendage;
                addRuntimeSkinPrimitive(prim);
            }
        }
    }

    // ── Task 14 cardiopulmonary / major-vascular system ─────────────────
    void buildCardiopulmonarySystem() {
        static const std::vector<CardiopulmonaryStructure> structures =
            CardiopulmonaryCatalogue::createDefaultHuman();
        const CardiopulmonaryProfile& cp = profile.cardiopulmonary;
        const auto wrap = [](float v) {
            float f = v - std::floor(v);
            return f < 0.0f ? f + 1.0f : f;
        };
        const auto pulse = [&](float p) {
            return 0.5f - 0.5f * std::cos(2.0f * kPi * p);
        };
        const float cardiacPhase = wrap(
            timeSeconds * profile.heartbeatRateHz + cp.cardiacPhaseOffset);
        const float respiratoryPhase = wrap(
            timeSeconds * profile.breathingRateHz + cp.respiratoryPhaseOffset);
        const float contractionScale = std::clamp(
            cp.cardiacContractionScale, 0.0f, 1.5f);
        const float expansionScale = std::clamp(
            cp.respiratoryExpansionScale, 0.0f, 1.5f);
        const float systole = cp.cardiacAnimationEnabled
            ? pulse(cardiacPhase) * contractionScale : 0.0f;
        const float atrialSystole = cp.cardiacAnimationEnabled
            ? pulse(wrap(cardiacPhase + 0.35f)) * contractionScale : 0.0f;
        const float inspiration = cp.respiratoryAnimationEnabled
            ? pulse(respiratoryPhase) * expansionScale : 0.0f;
        const float lungScale = 1.0f + 0.060f * inspiration;
        const float heartVerticalShift = -0.0035f * inspiration;
        const float myocardiumScale = 1.0f - 0.055f * systole;
        const float chamberScale = 1.0f - 0.220f * systole;
        const float atrialScale = 1.0f - 0.160f * atrialSystole;
        const float avOpen = std::clamp(
            0.55f + 0.45f * std::cos(2.0f * kPi * cardiacPhase) -
                0.30f * systole, 0.10f, 1.0f);
        const float slOpen = std::clamp(systole * 1.25f, 0.08f, 1.0f);
        const float valveAmp = std::clamp(cp.valveExcursionScale, 0.0f, 1.5f);

        const auto groupFor = [&](const char* id) -> uint32_t {
            const int index = CardiopulmonaryCatalogue::indexOf(structures, id);
            return index >= 0
                ? CharacterSurfaceGroupId::kCardiopulmonaryBase +
                      static_cast<uint32_t>(index)
                : CharacterSurfaceGroupId::kCardiopulmonaryBase;
        };
        const auto addCp = [&](CharacterPrimitive p, const char* id) {
            p.surfaceGroup = groupFor(id);
            addRuntimeCardiopulmonaryPrimitive(p);
        };
        const auto ellipsoid = [&](const glm::vec3& c, const glm::vec3& r,
                                   CharacterMaterialStyle style,
                                   AnatomicalLayer layer, CharacterRegion region,
                                   CharacterBoneId bone,
                                   const glm::quat& rot = glm::quat(1, 0, 0, 0),
                                   float blend = 0.0015f) {
            return ellipsoidPrimitive(c, r, style, layer, region, bone, rot,
                                      blend);
        };
        const auto capsule = [&](const glm::vec3& a, const glm::vec3& b,
                                 float ra, float rb,
                                 CharacterMaterialStyle style,
                                 AnatomicalLayer layer, CharacterRegion region,
                                 CharacterBoneId bone, float blend = 0.0012f) {
            return capsulePrimitive(a, b, ra, rb, style, layer, region, bone,
                                    blend);
        };
        const auto plate = [&](const glm::vec3& c, float hw, float hl, float ht,
                               const glm::vec2& curv, const glm::quat& rot,
                               CharacterMaterialStyle style,
                               AnatomicalLayer layer, CharacterRegion region,
                               CharacterBoneId bone, float blend = 0.0008f) {
            return curvedPlatePrimitive(c, hw, hl, ht, curv, rot, style, layer,
                                        region, bone, blend);
        };
        const auto sweep = [&](const std::vector<glm::vec3>& control,
                               float ra, float rb,
                               CharacterMaterialStyle style,
                               AnatomicalLayer layer, CharacterRegion region,
                               CharacterBoneId bone, float blend = 0.0015f,
                               int subdiv = 7) {
            std::vector<glm::vec3> pts = resamplePath(control, subdiv);
            if (pts.size() < 2u) {
                return capsulePrimitive(control.empty() ? glm::vec3(0.0f)
                                                        : control.front(),
                    control.size() < 2u ? glm::vec3(0.0f) : control[1],
                    ra, rb, style, layer, region, bone, blend);
            }
            std::vector<CharacterSweepSample> samples;
            samples.reserve(pts.size());
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = pts.size() > 1u
                    ? static_cast<float>(i) / static_cast<float>(pts.size() - 1u)
                    : 0.0f;
                const float taper = 1.0f + 0.10f * std::sin(t * kPi);
                CharacterSweepSample sm;
                sm.position = pts[i];
                const glm::vec3 prev = pts[i > 0 ? i - 1u : i];
                const glm::vec3 next = pts[i + 1u < pts.size() ? i + 1u : i];
                glm::vec3 tangent = next - prev;
                if (glm::length(tangent) < 1.0e-5f)
                    tangent = glm::vec3(0.0f, 1.0f, 0.0f);
                tangent = glm::normalize(tangent);
                glm::vec3 up(0.0f, 0.0f, 1.0f);
                if (std::abs(glm::dot(up, tangent)) > 0.92f)
                    up = glm::vec3(0.0f, 1.0f, 0.0f);
                up -= tangent * glm::dot(up, tangent);
                sm.normal = glm::normalize(up);
                sm.radii = glm::vec2(std::max(ra * taper, 0.0005f),
                                     std::max(rb * taper, 0.0005f));
                samples.push_back(sm);
            }
            return sweptTubePrimitive(std::move(samples), style, layer, region,
                                      bone, blend, 2.15f, 1.0f);
        };

        // ── Lungs: lobes, surfaces and fissures ────────────────────────
        struct LobeSpec {
            const char* id;
            glm::vec3 center;
            glm::vec3 radii;
            bool left;
        };
        const LobeSpec lobes[] = {
            {"lung.right.upper", {-0.064f, 1.365f, -0.004f},
             {0.050f, 0.072f, 0.060f}, false},
            {"lung.right.middle", {-0.066f, 1.265f, 0.020f},
             {0.044f, 0.043f, 0.050f}, false},
            {"lung.right.lower", {-0.060f, 1.205f, -0.020f},
             {0.050f, 0.070f, 0.058f}, false},
            {"lung.left.upper", {0.071f, 1.360f, -0.006f},
             {0.044f, 0.073f, 0.054f}, true},
            {"lung.left.lower", {0.068f, 1.215f, -0.018f},
             {0.045f, 0.068f, 0.054f}, true},
            {"lung.left.lingula", {0.052f, 1.248f, 0.040f},
             {0.025f, 0.032f, 0.024f}, true},
        };
        for (const LobeSpec& lobe : lobes) {
            glm::vec3 c = lobe.center;
            const float lyr = lobe.id[5] == 'l' ? lungScale : 1.0f;
            glm::vec3 r = lobe.radii * lyr;
            if (lobe.left) {
                // Slight left-lung cardiac notch indentation.
                if (std::string(lobe.id) == "lung.left.upper") {
                    c.x += 0.004f * (1.0f - 0.25f * systole);
                }
            }
            c.y += heartVerticalShift * 0.5f;
            addCp(ellipsoid(c, r, CharacterMaterialStyle::LungParenchyma,
                            AnatomicalLayer::LungParenchyma,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.012f),
                  lobe.id);
        }
        // Thin visceral pleura shells around each lobe (outer minus inner).
        for (const LobeSpec& lobe : lobes) {
            const std::string pleuraId = std::string("pleura.") +
                (lobe.left
                     ? (std::string(lobe.id) == "lung.left.lingula"
                            ? "left.upper" : (lobe.id[8] == 'u' ? "left.upper" : "left.lower"))
                     : (std::string(lobe.id) == "lung.right.upper" ? "right.upper"
                        : std::string(lobe.id) == "lung.right.middle" ? "right.middle"
                        : "right.lower"));
            const float lyr = lobe.id[5] == 'l' ? lungScale : 1.0f;
            const glm::vec3 c = lobe.center + glm::vec3(0.0f, heartVerticalShift * 0.5f, 0.0f);
            const glm::vec3 rOuter = lobe.radii * lyr + glm::vec3(0.0014f);
            const glm::vec3 rInner = lobe.radii * lyr - glm::vec3(0.0002f);
            CharacterPrimitive outer = ellipsoid(c, rOuter,
                CharacterMaterialStyle::Pleura, AnatomicalLayer::Pleura,
                CharacterRegion::Thorax, CharacterBoneId::Chest,
                glm::quat(1, 0, 0, 0), 0.001f);
            outer.surfaceGroup = groupFor(pleuraId.c_str());
            addRuntimeCardiopulmonaryPrimitive(outer);
            CharacterPrimitive inner = ellipsoid(c, rInner,
                CharacterMaterialStyle::Pleura, AnatomicalLayer::Pleura,
                CharacterRegion::Thorax, CharacterBoneId::Chest,
                glm::quat(1, 0, 0, 0), 0.0008f);
            inner.surfaceGroup = groupFor(pleuraId.c_str());
            inner.subtractive = true;
            addRuntimeCardiopulmonaryPrimitive(inner);
        }
        // Fissures: thin pleural plates between lobes.
        {
            const glm::quat id(1, 0, 0, 0);
            addCp(plate({-0.064f, 1.315f, -0.004f}, 0.043f, 0.018f, 0.0012f,
                        {0.10f, 0.05f}, glm::angleAxis(glm::radians(8.0f), glm::vec3(1, 0, 0)),
                        CharacterMaterialStyle::Pleura,
                        AnatomicalLayer::LungParenchyma,
                        CharacterRegion::Thorax, CharacterBoneId::Chest, 0.001f),
                  "fissure.right.horizontal");
            addCp(plate({-0.060f, 1.250f, -0.010f}, 0.044f, 0.058f, 0.0013f,
                        {0.12f, 0.18f}, glm::angleAxis(glm::radians(-28.0f), glm::vec3(1, 0, 0)),
                        CharacterMaterialStyle::Pleura,
                        AnatomicalLayer::LungParenchyma,
                        CharacterRegion::Thorax, CharacterBoneId::Chest, 0.001f),
                  "fissure.right.oblique");
            addCp(plate({0.068f, 1.270f, -0.008f}, 0.040f, 0.064f, 0.0013f,
                        {0.12f, 0.20f}, glm::angleAxis(glm::radians(-25.0f), glm::vec3(1, 0, 0)),
                        CharacterMaterialStyle::Pleura,
                        AnatomicalLayer::LungParenchyma,
                        CharacterRegion::Thorax, CharacterBoneId::Chest, 0.001f),
                  "fissure.left.oblique");
            (void)id;
        }

        // ── Tracheobronchial tree and alveolar hierarchy ───────────────
        addCp(sweep({{0.0f, 1.555f, 0.025f}, {0.0f, 1.500f, 0.028f},
                     {0.0f, 1.445f, 0.030f}, {0.0f, 1.405f, 0.030f}},
                    0.0105f, 0.0105f, CharacterMaterialStyle::Bronchus,
                    AnatomicalLayer::TracheaBronchi, CharacterRegion::Neck,
                    CharacterBoneId::Neck, 0.002f, 8),
              "airway.trachea");
        addCp(ellipsoid({0.0f, 1.402f, 0.030f}, {0.013f, 0.010f, 0.012f},
                        CharacterMaterialStyle::Bronchus,
                        AnatomicalLayer::TracheaBronchi, CharacterRegion::Thorax,
                        CharacterBoneId::Chest, glm::quat(1, 0, 0, 0), 0.002f),
              "airway.carina");
        // Cartilaginous tracheal rings (representative).
        for (int i = 0; i < 6; ++i) {
            const float y = 1.545f - 0.025f * static_cast<float>(i);
            addCp(ellipsoid({0.0f, y, 0.027f}, {0.0115f, 0.0022f, 0.0110f},
                            CharacterMaterialStyle::Bronchus,
                            AnatomicalLayer::TracheaBronchi,
                            CharacterRegion::Neck, CharacterBoneId::Neck,
                            glm::quat(1, 0, 0, 0), 0.001f),
                  "airway.trachea");
        }
        addCp(sweep({{0.0f, 1.402f, 0.030f}, {-0.025f, 1.392f, 0.022f},
                     {-0.046f, 1.382f, 0.016f}},
                    0.0088f, 0.0080f, CharacterMaterialStyle::Bronchus,
                    AnatomicalLayer::TracheaBronchi, CharacterRegion::Thorax,
                    CharacterBoneId::Chest, 0.002f, 5),
              "airway.main.right");
        addCp(sweep({{0.0f, 1.402f, 0.030f}, {0.026f, 1.390f, 0.023f},
                     {0.048f, 1.378f, 0.018f}},
                    0.0078f, 0.0070f, CharacterMaterialStyle::Bronchus,
                    AnatomicalLayer::TracheaBronchi, CharacterRegion::Thorax,
                    CharacterBoneId::Chest, 0.002f, 5),
              "airway.main.left");
        const struct BronchusBranch {
            const char* id;
            glm::vec3 start;
            glm::vec3 end;
            float ra;
            float rb;
        } lobarBranches[] = {
            {"airway.lobar.right_upper", {-0.030f, 1.392f, 0.020f},
             {-0.058f, 1.405f, -0.004f}, 0.0060f, 0.0046f},
            {"airway.lobar.right_middle", {-0.043f, 1.382f, 0.016f},
             {-0.064f, 1.320f, 0.018f}, 0.0052f, 0.0038f},
            {"airway.lobar.right_lower", {-0.046f, 1.380f, 0.015f},
             {-0.061f, 1.290f, -0.024f}, 0.0060f, 0.0044f},
            {"airway.lobar.left_upper", {0.030f, 1.389f, 0.022f},
             {0.065f, 1.395f, -0.004f}, 0.0058f, 0.0044f},
            {"airway.lobar.left_lower", {0.047f, 1.377f, 0.017f},
             {0.064f, 1.285f, -0.024f}, 0.0058f, 0.0042f},
        };
        for (const auto& br : lobarBranches) {
            addCp(sweep({br.start, (br.start + br.end) * 0.5f +
                         glm::vec3(0.0f, 0.0f, -0.004f), br.end},
                        br.ra, br.rb, CharacterMaterialStyle::Bronchus,
                        AnatomicalLayer::TracheaBronchi, CharacterRegion::Thorax,
                        CharacterBoneId::Chest, 0.0015f, 5),
                  br.id);
        }
        // Segmental bronchi with anatomically grounded branching targets.
        const struct SegBranch {
            const char* id;
            uint32_t side;
            glm::vec3 start;
            glm::vec3 end;
        } segBranches[] = {
            {"airway.seg.right_upper_apical", 2, {-0.058f, 1.405f, -0.004f}, {-0.070f, 1.430f, -0.020f}},
            {"airway.seg.right_upper_posterior", 2, {-0.058f, 1.405f, -0.004f}, {-0.078f, 1.405f, -0.035f}},
            {"airway.seg.right_upper_anterior", 2, {-0.058f, 1.405f, -0.004f}, {-0.064f, 1.395f, 0.030f}},
            {"airway.seg.right_middle_lateral", 2, {-0.064f, 1.320f, 0.018f}, {-0.083f, 1.300f, 0.006f}},
            {"airway.seg.right_middle_medial", 2, {-0.064f, 1.320f, 0.018f}, {-0.062f, 1.290f, 0.038f}},
            {"airway.seg.right_lower_superior", 2, {-0.061f, 1.290f, -0.024f}, {-0.072f, 1.300f, -0.048f}},
            {"airway.seg.right_lower_medial_basal", 2, {-0.061f, 1.290f, -0.024f}, {-0.045f, 1.220f, -0.020f}},
            {"airway.seg.right_lower_anterior_basal", 2, {-0.061f, 1.290f, -0.024f}, {-0.062f, 1.205f, 0.020f}},
            {"airway.seg.right_lower_lateral_basal", 2, {-0.061f, 1.290f, -0.024f}, {-0.086f, 1.195f, -0.018f}},
            {"airway.seg.right_lower_posterior_basal", 2, {-0.061f, 1.290f, -0.024f}, {-0.058f, 1.185f, -0.050f}},
            {"airway.seg.left_upper_apicoposterior", 1, {0.065f, 1.395f, -0.004f}, {0.078f, 1.420f, -0.022f}},
            {"airway.seg.left_upper_anterior", 1, {0.065f, 1.395f, -0.004f}, {0.068f, 1.380f, 0.032f}},
            {"airway.seg.left_upper_superior_lingular", 1, {0.065f, 1.395f, -0.004f}, {0.062f, 1.285f, 0.036f}},
            {"airway.seg.left_upper_inferior_lingular", 1, {0.065f, 1.395f, -0.004f}, {0.046f, 1.245f, 0.052f}},
            {"airway.seg.left_lower_superior", 1, {0.064f, 1.285f, -0.024f}, {0.074f, 1.285f, -0.050f}},
            {"airway.seg.left_lower_anteromedial_basal", 1, {0.064f, 1.285f, -0.024f}, {0.058f, 1.205f, 0.000f}},
            {"airway.seg.left_lower_lateral_basal", 1, {0.064f, 1.285f, -0.024f}, {0.086f, 1.195f, -0.016f}},
            {"airway.seg.left_lower_posterior_basal", 1, {0.064f, 1.285f, -0.024f}, {0.060f, 1.185f, -0.048f}},
        };
        for (const auto& br : segBranches) {
            glm::vec3 mid = (br.start + br.end) * 0.5f;
            mid.z += 0.004f;
            addCp(sweep({br.start, mid, br.end}, 0.0038f, 0.0024f,
                        CharacterMaterialStyle::Bronchus,
                        AnatomicalLayer::TracheaBronchi,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        0.0012f, 4),
                  br.id);
        }
        // Subsegmental, terminal and respiratory bronchioles plus distal
        // alveolar ducts/sacs/alveoli/capillary loops.
        const struct DistalAirway {
            const char* lobeKey;
            uint32_t side;
            const char* subsegId;
            const char* terminalId;
            const char* respiratoryId;
            const char* ductId;
            const char* sacId;
            const char* alveoliId;
            const char* capillaryId;
            glm::vec3 terminal;
            glm::vec3 sac;
            const char* lobeId;
        } distal[] = {
            {"right_upper", 2, "airway.subseg.right_upper",
             "airway.bronchiole.terminal.right_upper",
             "airway.bronchiole.respiratory.right_upper",
             "alveolar.duct.right_upper", "alveolar.sac.right_upper",
             "alveolar.alveoli.right_upper", "alveolar.capillary.right_upper",
             {-0.070f, 1.418f, -0.016f}, {-0.073f, 1.430f, -0.022f},
             "lung.right.upper"},
            {"right_middle", 2, "airway.subseg.right_middle",
             "airway.bronchiole.terminal.right_middle",
             "airway.bronchiole.respiratory.right_middle",
             "alveolar.duct.right_middle", "alveolar.sac.right_middle",
             "alveolar.alveoli.right_middle", "alveolar.capillary.right_middle",
             {-0.071f, 1.298f, 0.016f}, {-0.074f, 1.290f, 0.022f},
             "lung.right.middle"},
            {"right_lower", 2, "airway.subseg.right_lower",
             "airway.bronchiole.terminal.right_lower",
             "airway.bronchiole.respiratory.right_lower",
             "alveolar.duct.right_lower", "alveolar.sac.right_lower",
             "alveolar.alveoli.right_lower", "alveolar.capillary.right_lower",
             {-0.072f, 1.215f, -0.036f}, {-0.075f, 1.205f, -0.043f},
             "lung.right.lower"},
            {"left_upper", 1, "airway.subseg.left_upper",
             "airway.bronchiole.terminal.left_upper",
             "airway.bronchiole.respiratory.left_upper",
             "alveolar.duct.left_upper", "alveolar.sac.left_upper",
             "alveolar.alveoli.left_upper", "alveolar.capillary.left_upper",
             {0.074f, 1.408f, -0.020f}, {0.078f, 1.420f, -0.026f},
             "lung.left.upper"},
            {"left_lower", 1, "airway.subseg.left_lower",
             "airway.bronchiole.terminal.left_lower",
             "airway.bronchiole.respiratory.left_lower",
             "alveolar.duct.left_lower", "alveolar.sac.left_lower",
             "alveolar.alveoli.left_lower", "alveolar.capillary.left_lower",
             {0.073f, 1.212f, -0.036f}, {0.076f, 1.202f, -0.043f},
             "lung.left.lower"},
        };
        for (const auto& d : distal) {
            const glm::vec3 start = d.terminal + glm::vec3(0.0f, 0.034f, 0.010f);
            const float lyr = d.side == 1u ? lungScale : 1.0f;
            const glm::vec3 term = d.terminal;
            const glm::vec3 sac = d.sac;
            addCp(sweep({start, term}, 0.0020f, 0.0016f,
                        CharacterMaterialStyle::Bronchus,
                        AnatomicalLayer::TracheaBronchi,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        0.0010f, 4),
                  d.subsegId);
            addCp(sweep({term, (term + sac) * 0.5f, sac}, 0.0014f, 0.0009f,
                        CharacterMaterialStyle::Bronchiole,
                        AnatomicalLayer::Bronchioles,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        0.0009f, 4),
                  d.terminalId);
            addCp(sweep({sac, sac + glm::vec3(0.0f, -0.008f, 0.004f)},
                        0.0009f, 0.0006f, CharacterMaterialStyle::Bronchiole,
                        AnatomicalLayer::Bronchioles,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        0.0008f, 3),
                  d.respiratoryId);
            addCp(sweep({sac + glm::vec3(0.0f, -0.008f, 0.004f),
                         sac + glm::vec3(0.004f, -0.015f, 0.010f)},
                        0.0006f, 0.0005f, CharacterMaterialStyle::Bronchiole,
                        AnatomicalLayer::Alveoli,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        0.0008f, 3),
                  d.ductId);
            // Representative alveolar sac cluster with individual alveoli,
            // septa and alveolar-capillary loops (LOD-scaled count).
            const int count = std::max(3, static_cast<int>(
                std::round(5.0f * std::clamp(cp.alveolarLod, 0.25f, 1.0f))));
            const glm::vec3 sacCenter = sac + glm::vec3(0.004f, -0.017f, 0.010f);
            addCp(ellipsoid(sacCenter, glm::vec3{0.009f, 0.008f, 0.009f} * lyr,
                            CharacterMaterialStyle::Alveolus,
                            AnatomicalLayer::Alveoli,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.003f),
                  d.sacId);
            for (int ai = 0; ai < count; ++ai) {
                const float angle = 2.0f * kPi * static_cast<float>(ai) /
                                    static_cast<float>(count);
                const glm::vec3 offset(std::cos(angle) * 0.0085f,
                                       std::sin(angle * 1.3f) * 0.006f,
                                       std::sin(angle) * 0.0075f);
                const glm::vec3 ac = sacCenter + offset * lyr;
                addCp(ellipsoid(ac, glm::vec3{0.0038f, 0.0036f, 0.0038f} * lyr,
                                CharacterMaterialStyle::Alveolus,
                                AnatomicalLayer::Alveoli,
                                CharacterRegion::Thorax,
                                CharacterBoneId::Chest,
                                glm::quat(1, 0, 0, 0), 0.0015f),
                      d.alveoliId);
                // Alveolar septum plate between adjacent sacs.
                if ((ai & 1) == 0) {
                    addCp(plate(ac + glm::vec3(0.0f, 0.0030f, 0.0f),
                                0.0034f, 0.0042f, 0.00035f, {0.12f, 0.10f},
                                glm::quat(1, 0, 0, 0),
                                CharacterMaterialStyle::Alveolus,
                                AnatomicalLayer::Alveoli,
                                CharacterRegion::Thorax,
                                CharacterBoneId::Chest, 0.0006f),
                          d.alveoliId);
                }
                // Capillary loop approximated by two curved segments around
                // the alveolar-capillary interface.
                const glm::vec3 c0 = ac + glm::vec3(0.0042f, 0.0f, 0.000f);
                const glm::vec3 c1 = ac + glm::vec3(0.0f, 0.0040f, 0.0038f);
                const glm::vec3 c2 = ac + glm::vec3(-0.0042f, 0.0f, 0.000f);
                addCp(sweep({c0, c1, c2}, 0.00055f, 0.00045f,
                            CharacterMaterialStyle::Capillary,
                            AnatomicalLayer::Alveoli,
                            CharacterRegion::Thorax,
                            CharacterBoneId::Chest, 0.0005f, 4),
                      d.capillaryId);
            }
            (void)d.lobeKey;
            (void)d.lobeId;
        }

        // ── Heart: outer walls, chambers, septa and valves ─────────────
        const auto heartPoint = [&](const glm::vec3& p) {
            return p + glm::vec3(0.0f, heartVerticalShift, 0.0f);
        };
        struct ChamberSpec {
            const char* id;
            glm::vec3 center;
            glm::vec3 outer;
            glm::vec3 inner;
            float scale;
            CharacterMaterialStyle wallStyle;
        };
        // LV/RV/LA/RA: outer wall shapes, inner chamber cuts and endocardial
        // casts. Right heart thinner wall/rapid outflow; left ventricle thick
        // concentric myocardium and apex-forming long axis.
        const ChamberSpec chambers[] = {
            {"heart.chamber.lv", {0.036f, 1.312f, 0.034f},
             {0.037f, 0.056f, 0.040f}, {0.0255f, 0.043f, 0.0285f},
             chamberScale, CharacterMaterialStyle::Myocardium},
            {"heart.chamber.rv", {-0.003f, 1.316f, 0.052f},
             {0.032f, 0.050f, 0.029f}, {0.0265f, 0.044f, 0.0240f},
             chamberScale, CharacterMaterialStyle::Myocardium},
            {"heart.chamber.ra", {-0.031f, 1.374f, 0.022f},
             {0.028f, 0.026f, 0.025f}, {0.0240f, 0.022f, 0.021f},
             atrialScale, CharacterMaterialStyle::Myocardium},
            {"heart.chamber.la", {0.012f, 1.384f, -0.003f},
             {0.028f, 0.022f, 0.024f}, {0.0245f, 0.018f, 0.0205f},
             atrialScale, CharacterMaterialStyle::Myocardium},
        };
        // Epicardium thin outer surface shells (shared smooth domain).
        for (const ChamberSpec& ch : chambers) {
            const glm::vec3 c = heartPoint(ch.center);
            const glm::vec3 rOut = (ch.outer + glm::vec3(0.0014f)) *
                (ch.scale == atrialScale ? 1.0f : myocardiumScale);
            addCp(ellipsoid(c, rOut, CharacterMaterialStyle::Epicardium,
                            AnatomicalLayer::HeartEpicardium,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.004f),
                  "heart.wall.epicardium");
        }
        // Apex taper (left ventricular apex) epicardium + myocardium.
        addCp(ellipsoid(heartPoint({0.058f, 1.268f, 0.052f}),
                        glm::vec3{0.021f, 0.024f, 0.020f} * myocardiumScale,
                        CharacterMaterialStyle::Epicardium,
                        AnatomicalLayer::HeartEpicardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.004f),
              "heart.wall.epicardium");
        // Myocardium outer masses (one smooth domain with four chamber cuts).
        for (const ChamberSpec& ch : chambers) {
            const glm::vec3 c = heartPoint(ch.center);
            const float scale = ch.scale == atrialScale
                ? 1.0f - 0.08f * atrialSystole : myocardiumScale;
            addCp(ellipsoid(c, ch.outer * scale,
                            CharacterMaterialStyle::Myocardium,
                            AnatomicalLayer::HeartMyocardium,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.006f),
                  "heart.wall.myocardium");
        }
        addCp(ellipsoid(heartPoint({0.057f, 1.269f, 0.051f}),
                        glm::vec3{0.020f, 0.023f, 0.019f} * myocardiumScale,
                        CharacterMaterialStyle::Myocardium,
                        AnatomicalLayer::HeartMyocardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.004f),
              "heart.wall.myocardium");
        // Subtractive chamber lumens carved from the myocardial domain.
        for (const ChamberSpec& ch : chambers) {
            const glm::vec3 c = heartPoint(ch.center);
            CharacterPrimitive cut = ellipsoid(c, ch.inner * ch.scale,
                CharacterMaterialStyle::Myocardium,
                AnatomicalLayer::HeartMyocardium, CharacterRegion::Thorax,
                CharacterBoneId::Chest, glm::quat(1, 0, 0, 0), 0.0035f);
            cut.subtractive = true;
            addCp(cut, "heart.wall.myocardium");
        }
        // Endocardial chamber casts (inner lumen surface) and auricles.
        for (const ChamberSpec& ch : chambers) {
            const glm::vec3 c = heartPoint(ch.center);
            const glm::vec3 r = (ch.inner - glm::vec3(0.0008f)) * ch.scale;
            addCp(ellipsoid(c, r, CharacterMaterialStyle::Endocardium,
                            AnatomicalLayer::HeartEndocardium,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.0025f),
                  ch.id);
        }
        addCp(ellipsoid(heartPoint({-0.040f, 1.392f, 0.040f}),
                        glm::vec3{0.016f, 0.014f, 0.013f} * atrialScale,
                        CharacterMaterialStyle::Endocardium,
                        AnatomicalLayer::HeartEndocardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.0025f),
              "heart.auricle.right");
        addCp(ellipsoid(heartPoint({0.026f, 1.396f, 0.016f}),
                        glm::vec3{0.015f, 0.012f, 0.012f} * atrialScale,
                        CharacterMaterialStyle::Endocardium,
                        AnatomicalLayer::HeartEndocardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.0025f),
              "heart.auricle.left");
        // Endocardial lining surfaces (slightly inside chamber casts).
        for (const ChamberSpec& ch : chambers) {
            const glm::vec3 c = heartPoint(ch.center);
            const glm::vec3 linR = (ch.inner - glm::vec3(0.0016f)) * ch.scale;
            addCp(ellipsoid(c, linR, CharacterMaterialStyle::Endocardium,
                            AnatomicalLayer::HeartEndocardium,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.0020f),
                  "heart.wall.endocardium");
        }
        // Interventricular/atrial septa, moderator band and papillary muscles.
        addCp(ellipsoid(heartPoint({0.019f, 1.313f, 0.036f}),
                        glm::vec3{0.009f, 0.040f, 0.034f} * myocardiumScale,
                        CharacterMaterialStyle::Myocardium,
                        AnatomicalLayer::HeartMyocardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.004f),
              "heart.septum.interventricular");
        addCp(ellipsoid(heartPoint({-0.008f, 1.379f, 0.008f}),
                        {0.021f, 0.017f, 0.015f},
                        CharacterMaterialStyle::Endocardium,
                        AnatomicalLayer::HeartEndocardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.003f),
              "heart.septum.interatrial");
        addCp(capsule(heartPoint({-0.012f, 1.300f, 0.061f}),
                      heartPoint({0.021f, 1.288f, 0.064f}),
                      0.0045f, 0.0040f, CharacterMaterialStyle::Myocardium,
                      AnatomicalLayer::HeartMyocardium, CharacterRegion::Thorax,
                      CharacterBoneId::Chest, 0.002f),
              "heart.moderator_band");
        // Papillary muscles.
        const glm::vec3 papR[3] = {{-0.014f, 1.300f, 0.058f},
                                   {0.004f, 1.288f, 0.063f},
                                   {-0.022f, 1.310f, 0.045f}};
        for (const glm::vec3& p : papR) {
            addCp(ellipsoid(heartPoint(p), glm::vec3{0.006f, 0.012f, 0.006f} * myocardiumScale,
                            CharacterMaterialStyle::Myocardium,
                            AnatomicalLayer::HeartMyocardium,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.002f),
                  "heart.papillary.rv");
        }
        const glm::vec3 papL[2] = {{0.028f, 1.300f, 0.050f},
                                   {0.046f, 1.305f, 0.036f}};
        for (const glm::vec3& p : papL) {
            addCp(ellipsoid(heartPoint(p), glm::vec3{0.007f, 0.015f, 0.007f} * myocardiumScale,
                            CharacterMaterialStyle::Myocardium,
                            AnatomicalLayer::HeartMyocardium,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            glm::quat(1, 0, 0, 0), 0.002f),
                  "heart.papillary.lv");
        }
        // Trabeculae carneae and pectinate ridges.
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i) / 4.0f;
            addCp(capsule(heartPoint({0.021f + 0.003f * t, 1.282f + 0.007f * t,
                                      0.061f}),
                          heartPoint({0.043f + 0.004f * t, 1.285f + 0.007f * t,
                                      0.046f}),
                          0.0016f, 0.0012f, CharacterMaterialStyle::Myocardium,
                          AnatomicalLayer::HeartMyocardium,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.001f),
                  "heart.trabeculae.lv");
        }
        for (int i = 0; i < 4; ++i) {
            const float t = static_cast<float>(i) / 3.0f;
            addCp(capsule(heartPoint({-0.019f - 0.003f * t, 1.283f - 0.006f * t,
                                      0.062f}),
                          heartPoint({-0.033f - 0.002f * t, 1.302f - 0.006f * t,
                                      0.042f}),
                          0.0018f, 0.0014f, CharacterMaterialStyle::Myocardium,
                          AnatomicalLayer::HeartMyocardium,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.001f),
                  "heart.trabeculae.rv");
        }
        for (int i = 0; i < 4; ++i) {
            const float y = 1.360f + 0.006f * static_cast<float>(i);
            addCp(capsule(heartPoint({-0.050f, y, 0.026f}),
                          heartPoint({-0.034f, y + 0.004f, 0.043f}),
                          0.0013f, 0.0011f, CharacterMaterialStyle::Myocardium,
                          AnatomicalLayer::HeartMyocardium,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.0008f),
                  "heart.pectinate.ra");
            addCp(capsule(heartPoint({0.024f, y - 0.006f, 0.006f}),
                          heartPoint({0.040f, y - 0.002f, 0.017f}),
                          0.0013f, 0.0011f, CharacterMaterialStyle::Myocardium,
                          AnatomicalLayer::HeartMyocardium,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.0008f),
                  "heart.pectinate.la");
        }
        addCp(ellipsoid(heartPoint({-0.006f, 1.378f, 0.013f}),
                        {0.008f, 0.007f, 0.004f},
                        CharacterMaterialStyle::Endocardium,
                        AnatomicalLayer::HeartEndocardium,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.0015f),
              "heart.fossa_ovalis");
        addCp(capsule(heartPoint({-0.047f, 1.394f, 0.018f}),
                      heartPoint({-0.044f, 1.350f, 0.006f}),
                      0.0020f, 0.0016f, CharacterMaterialStyle::Myocardium,
                      AnatomicalLayer::HeartMyocardium, CharacterRegion::Thorax,
                      CharacterBoneId::Chest, 0.0012f),
              "heart.crista_terminalis");

        // ── Valves: annuli, leaflets/cusps, chordae and fibrous support ─
        // Fibrous skeleton: interconnected annulus rings and central body.
        const struct ValveRing {
            const char* id;
            const char* annulusId;
            glm::vec3 center;
            float radius;
            float tube;
            glm::vec3 normal;
        } rings[] = {
            {"valve.tricuspid", "valve.tricuspid.annulus",
             {-0.019f, 1.340f, 0.044f}, 0.016f, 0.0022f, {0.0f, 0.9f, 0.4f}},
            {"valve.mitral", "valve.mitral.annulus",
             {0.025f, 1.353f, 0.022f}, 0.015f, 0.0022f, {0.0f, 0.9f, 0.4f}},
            {"valve.aortic", "valve.aortic.annulus",
             {0.018f, 1.370f, 0.031f}, 0.009f, 0.0020f, {0.0f, 0.9f, -0.3f}},
            {"valve.pulmonary", "valve.pulmonary.annulus",
             {0.000f, 1.365f, 0.064f}, 0.0095f, 0.0019f, {0.0f, 0.9f, 0.4f}},
        };
        for (const ValveRing& ring : rings) {
            const glm::vec3 n = glm::normalize(ring.normal);
            glm::vec3 u = glm::normalize(glm::cross(n, glm::vec3(1, 0, 0)));
            if (glm::length(u) < 1e-4f) u = glm::vec3(0, 0, 1);
            const glm::vec3 v = glm::normalize(glm::cross(n, u));
            const glm::vec3 c = heartPoint(ring.center);
            for (int k = 0; k < 8; ++k) {
                const float a0 = 2.0f * kPi * static_cast<float>(k) / 8.0f;
                const float a1 = 2.0f * kPi * static_cast<float>(k + 1) / 8.0f;
                const glm::vec3 p0 = c + (u * std::cos(a0) + v * std::sin(a0)) * ring.radius;
                const glm::vec3 p1 = c + (u * std::cos(a1) + v * std::sin(a1)) * ring.radius;
                addCp(capsule(p0, p1, ring.tube, ring.tube,
                              CharacterMaterialStyle::HeartValve,
                              AnatomicalLayer::HeartValve,
                              CharacterRegion::Thorax, CharacterBoneId::Chest,
                              0.0012f),
                      ring.annulusId);
            }
        }
        addCp(ellipsoid(heartPoint({0.016f, 1.360f, 0.030f}),
                        {0.010f, 0.008f, 0.008f},
                        CharacterMaterialStyle::HeartValve,
                        AnatomicalLayer::HeartValve,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.0015f),
              "valve.fibrous_skeleton");
        // Leaflets as curved thin plates that open/close with the cycle.
        const auto addLeaflets = [&](const char* valveId, glm::vec3 center,
                                     float radius, int count, bool avValve,
                                     float tiltDeg) {
            const float opening = avValve ? avOpen : slOpen;
            const float excursion = 18.0f * valveAmp * opening;
            for (int i = 0; i < count; ++i) {
                const float a = 2.0f * kPi * static_cast<float>(i) /
                                static_cast<float>(count);
                const glm::vec3 radial(std::cos(a), 0.35f * std::sin(a),
                                       std::sin(a));
                const glm::vec3 centerPos = heartPoint(center) +
                    glm::vec3(radial.x, 0.15f * radial.y, radial.z) *
                        (radius * 0.45f);
                const glm::quat rot = glm::normalize(
                    glm::angleAxis(a, glm::vec3(0.0f, 1.0f, 0.0f)) *
                    glm::angleAxis(glm::radians(tiltDeg + excursion),
                                   glm::vec3(1.0f, 0.0f, 0.0f)));
                addCp(plate(centerPos, radius * 0.56f, radius * 0.62f,
                            0.0012f + 0.0006f * (1.0f - opening) * valveAmp,
                            {0.18f, 0.10f}, rot,
                            CharacterMaterialStyle::HeartValve,
                            AnatomicalLayer::HeartValve,
                            CharacterRegion::Thorax, CharacterBoneId::Chest,
                            0.0010f),
                      valveId);
            }
        };
        addLeaflets("valve.tricuspid", {-0.019f, 1.337f, 0.042f}, 0.015f, 3,
                    true, 26.0f);
        addLeaflets("valve.mitral", {0.025f, 1.350f, 0.020f}, 0.0145f, 2,
                    true, 22.0f);
        addLeaflets("valve.aortic", {0.018f, 1.372f, 0.030f}, 0.0088f, 3,
                    false, 18.0f);
        addLeaflets("valve.pulmonary", {0.000f, 1.367f, 0.064f}, 0.0092f, 3,
                    false, 18.0f);
        // Chordae tendineae from papillary tips to AV leaflet margins.
        const auto addChordae = [&](const char* id, const glm::vec3& tip,
                                    const glm::vec3& target) {
            addCp(capsule(heartPoint(tip), heartPoint(target), 0.0008f,
                          0.0005f, CharacterMaterialStyle::HeartValve,
                          AnatomicalLayer::HeartValve,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.0007f),
                  id);
        };
        addChordae("heart.chordae.rv", {-0.014f, 1.308f, 0.058f},
                   {-0.013f, 1.337f, 0.048f});
        addChordae("heart.chordae.rv", {0.004f, 1.296f, 0.063f},
                   {-0.018f, 1.337f, 0.043f});
        addChordae("heart.chordae.rv", {-0.022f, 1.318f, 0.045f},
                   {-0.030f, 1.340f, 0.036f});
        addChordae("heart.chordae.lv", {0.028f, 1.310f, 0.050f},
                   {0.022f, 1.349f, 0.026f});
        addChordae("heart.chordae.lv", {0.046f, 1.314f, 0.036f},
                   {0.032f, 1.350f, 0.018f});
        addChordae("heart.chordae.lv", {0.029f, 1.312f, 0.049f},
                   {0.028f, 1.348f, 0.017f});

        // Pericardium: fibrous and parietal serous hollow shells.
        {
            const glm::vec3 pc = heartPoint({0.010f, 1.340f, 0.024f});
            const glm::vec3 rOuter(0.078f, 0.094f, 0.070f);
            const glm::vec3 rCavity(0.070f, 0.086f, 0.062f);
            CharacterPrimitive fibrousOuter = ellipsoid(pc, rOuter,
                CharacterMaterialStyle::Pericardium,
                AnatomicalLayer::Pericardium, CharacterRegion::Thorax,
                CharacterBoneId::Chest, glm::quat(1, 0, 0, 0), 0.005f);
            addCp(fibrousOuter, "pericardium.fibrous");
            CharacterPrimitive fibrousCut = ellipsoid(pc, rCavity,
                CharacterMaterialStyle::Pericardium,
                AnatomicalLayer::Pericardium, CharacterRegion::Thorax,
                CharacterBoneId::Chest, glm::quat(1, 0, 0, 0), 0.004f);
            fibrousCut.subtractive = true;
            addCp(fibrousCut, "pericardium.fibrous");
            CharacterPrimitive serousOuter = ellipsoid(pc,
                rCavity - glm::vec3(0.0005f),
                CharacterMaterialStyle::Pericardium,
                AnatomicalLayer::Pericardium, CharacterRegion::Thorax,
                CharacterBoneId::Chest, glm::quat(1, 0, 0, 0), 0.004f);
            addCp(serousOuter, "pericardium.serous_parietal");
            CharacterPrimitive serousCut = ellipsoid(pc,
                rCavity - glm::vec3(0.0022f),
                CharacterMaterialStyle::Pericardium,
                AnatomicalLayer::Pericardium, CharacterRegion::Thorax,
                CharacterBoneId::Chest, glm::quat(1, 0, 0, 0), 0.003f);
            serousCut.subtractive = true;
            addCp(serousCut, "pericardium.serous_parietal");
        }

        // ── Cardiac conduction system ─────────────────────────────────
        addCp(ellipsoid(heartPoint({-0.036f, 1.405f, 0.020f}),
                        {0.0045f, 0.0060f, 0.0040f},
                        CharacterMaterialStyle::Conduction,
                        AnatomicalLayer::HeartConduction,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.0010f),
              "conduction.sa_node");
        addCp(ellipsoid(heartPoint({-0.006f, 1.350f, 0.024f}),
                        {0.0035f, 0.0045f, 0.0030f},
                        CharacterMaterialStyle::Conduction,
                        AnatomicalLayer::HeartConduction,
                        CharacterRegion::Thorax, CharacterBoneId::Chest,
                        glm::quat(1, 0, 0, 0), 0.0010f),
              "conduction.av_node");
        addCp(sweep({{-0.036f, 1.400f, 0.020f}, {-0.025f, 1.382f, 0.022f},
                     {-0.006f, 1.352f, 0.024f}},
                    0.0014f, 0.0012f, CharacterMaterialStyle::Conduction,
                    AnatomicalLayer::HeartConduction, CharacterRegion::Thorax,
                    CharacterBoneId::Chest, 0.0008f, 4),
              "conduction.sa_node");
        addCp(sweep({{-0.005f, 1.348f, 0.025f}, {0.003f, 1.332f, 0.031f},
                     {0.012f, 1.318f, 0.036f}},
                    0.0015f, 0.0011f, CharacterMaterialStyle::Conduction,
                    AnatomicalLayer::HeartConduction, CharacterRegion::Thorax,
                    CharacterBoneId::Chest, 0.0008f, 4),
              "conduction.av_bundle");
        addCp(sweep({{0.012f, 1.318f, 0.036f}, {0.006f, 1.305f, 0.043f},
                     {-0.006f, 1.292f, 0.052f}, {-0.014f, 1.286f, 0.060f}},
                    0.0011f, 0.0007f, CharacterMaterialStyle::Conduction,
                    AnatomicalLayer::HeartConduction, CharacterRegion::Thorax,
                    CharacterBoneId::Chest, 0.0007f, 6),
              "conduction.right_bundle");
        addCp(sweep({{0.012f, 1.318f, 0.036f}, {0.020f, 1.300f, 0.041f},
                     {0.036f, 1.286f, 0.049f}},
                    0.0012f, 0.0008f, CharacterMaterialStyle::Conduction,
                    AnatomicalLayer::HeartConduction, CharacterRegion::Thorax,
                    CharacterBoneId::Chest, 0.0007f, 5),
              "conduction.left_bundle");
        for (int i = 0; i < 6; ++i) {
            const float t = static_cast<float>(i) / 5.0f;
            const glm::vec3 p0(0.014f + 0.030f * t, 1.300f - 0.020f * t,
                               0.048f + 0.010f * t);
            const glm::vec3 p1 = p0 + glm::vec3(0.004f * (i % 2 ? 1.0f : -1.0f),
                                                 -0.008f, 0.008f);
            addCp(capsule(heartPoint(p0), heartPoint(p1), 0.0006f, 0.0004f,
                          CharacterMaterialStyle::Conduction,
                          AnatomicalLayer::HeartConduction,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.0005f),
                  "conduction.purkinje");
            const glm::vec3 q0(-0.012f - 0.006f * t, 1.294f - 0.008f * t,
                               0.058f);
            const glm::vec3 q1 = q0 + glm::vec3(-0.003f, -0.007f, 0.006f);
            addCp(capsule(heartPoint(q0), heartPoint(q1), 0.0006f, 0.0004f,
                          CharacterMaterialStyle::Conduction,
                          AnatomicalLayer::HeartConduction,
                          CharacterRegion::Thorax, CharacterBoneId::Chest,
                          0.0005f),
                  "conduction.purkinje");
        }

        // ── Coronary arteries and veins on the heart surface ──────────
        const auto coronaryVessel = [&](const char* id,
                                        const std::vector<glm::vec3>& pts,
                                        float ra, float rb,
                                        CharacterMaterialStyle style,
                                        AnatomicalLayer layer) {
            std::vector<glm::vec3> moved;
            moved.reserve(pts.size());
            for (const glm::vec3& p : pts) moved.push_back(heartPoint(p));
            addCp(sweep(moved, ra, rb, style, layer, CharacterRegion::Thorax,
                        CharacterBoneId::Chest, 0.0012f, 6),
                  id);
        };
        coronaryVessel("coronary.lca",
            {{0.003f, 1.368f, 0.036f}, {0.010f, 1.372f, 0.048f},
             {0.018f, 1.376f, 0.056f}}, 0.0019f, 0.0017f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.lad",
            {{0.018f, 1.376f, 0.056f}, {0.031f, 1.348f, 0.070f},
             {0.043f, 1.312f, 0.070f}, {0.054f, 1.278f, 0.060f},
             {0.060f, 1.262f, 0.051f}}, 0.0015f, 0.0010f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.circumflex",
            {{0.018f, 1.376f, 0.056f}, {0.034f, 1.364f, 0.050f},
             {0.046f, 1.345f, 0.036f}, {0.049f, 1.326f, 0.012f},
             {0.036f, 1.312f, -0.012f}}, 0.0014f, 0.0010f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.diagonal",
            {{0.033f, 1.342f, 0.069f}, {0.042f, 1.320f, 0.064f},
             {0.046f, 1.302f, 0.052f}}, 0.0009f, 0.0006f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.marginal",
            {{0.044f, 1.340f, 0.034f}, {0.043f, 1.315f, 0.020f},
             {0.036f, 1.300f, 0.008f}}, 0.0009f, 0.0006f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.septal",
            {{0.036f, 1.334f, 0.068f}, {0.032f, 1.322f, 0.050f},
             {0.027f, 1.305f, 0.038f}}, 0.0007f, 0.0005f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.rca",
            {{-0.004f, 1.368f, 0.036f}, {-0.018f, 1.372f, 0.040f},
             {-0.035f, 1.360f, 0.030f}, {-0.042f, 1.335f, 0.014f},
             {-0.030f, 1.306f, -0.008f}, {-0.008f, 1.295f, -0.020f}},
            0.0018f, 0.0012f, CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.pda",
            {{-0.008f, 1.295f, -0.020f}, {0.010f, 1.286f, -0.030f},
             {0.026f, 1.275f, -0.026f}}, 0.0011f, 0.0007f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.plv",
            {{0.010f, 1.286f, -0.030f}, {0.026f, 1.288f, -0.034f},
             {0.040f, 1.290f, -0.024f}}, 0.0008f, 0.0005f,
            CharacterMaterialStyle::CoronaryArtery,
            AnatomicalLayer::CoronaryArtery);
        coronaryVessel("coronary.vein.great",
            {{0.060f, 1.262f, 0.050f}, {0.054f, 1.279f, 0.058f},
             {0.042f, 1.313f, 0.067f}, {0.031f, 1.348f, 0.067f},
             {0.020f, 1.374f, 0.055f}, {0.010f, 1.376f, 0.036f},
             {-0.008f, 1.360f, 0.018f}}, 0.0016f, 0.0019f,
            CharacterMaterialStyle::CoronaryVein,
            AnatomicalLayer::CoronaryVein);
        coronaryVessel("coronary.vein.middle",
            {{0.056f, 1.268f, 0.048f}, {0.030f, 1.282f, -0.018f},
             {0.004f, 1.292f, -0.032f}, {-0.016f, 1.312f, -0.024f},
             {-0.026f, 1.338f, -0.006f}}, 0.0012f, 0.0018f,
            CharacterMaterialStyle::CoronaryVein,
            AnatomicalLayer::CoronaryVein);
        coronaryVessel("coronary.vein.small",
            {{-0.040f, 1.330f, 0.010f}, {-0.030f, 1.344f, 0.000f},
             {-0.020f, 1.354f, -0.006f}}, 0.0009f, 0.0014f,
            CharacterMaterialStyle::CoronaryVein,
            AnatomicalLayer::CoronaryVein);
        coronaryVessel("coronary.sinus",
            {{-0.020f, 1.354f, -0.006f}, {-0.028f, 1.362f, 0.002f},
             {-0.034f, 1.370f, 0.014f}}, 0.0022f, 0.0028f,
            CharacterMaterialStyle::CoronaryVein,
            AnatomicalLayer::CoronaryVein);

        // ── Pulmonary circulation vessels ─────────────────────────────
        const auto pulmonaryVessel = [&](const char* id,
                                         const std::vector<glm::vec3>& pts,
                                         float ra, float rb,
                                         CharacterMaterialStyle style,
                                         AnatomicalLayer layer,
                                         CharacterRegion region = CharacterRegion::Thorax,
                                         CharacterBoneId bone = CharacterBoneId::Chest) {
            addCp(sweep(pts, ra, rb, style, layer, region, bone, 0.0018f, 6),
                  id);
        };
        pulmonaryVessel("pulmonary.trunk",
            {{0.002f, 1.352f, 0.065f}, {0.003f, 1.395f, 0.060f},
             {0.004f, 1.430f, 0.042f}}, 0.0105f, 0.0090f,
            CharacterMaterialStyle::PulmonaryArtery,
            AnatomicalLayer::PulmonaryArtery);
        pulmonaryVessel("pulmonary.artery.right",
            {{0.004f, 1.430f, 0.042f}, {-0.020f, 1.425f, 0.030f},
             {-0.045f, 1.405f, 0.016f}}, 0.0085f, 0.0070f,
            CharacterMaterialStyle::PulmonaryArtery,
            AnatomicalLayer::PulmonaryArtery);
        pulmonaryVessel("pulmonary.artery.left",
            {{0.004f, 1.430f, 0.042f}, {0.025f, 1.420f, 0.030f},
             {0.047f, 1.400f, 0.018f}}, 0.0085f, 0.0070f,
            CharacterMaterialStyle::PulmonaryArtery,
            AnatomicalLayer::PulmonaryArtery);
        const struct LobarPulm { const char* id; glm::vec3 a; glm::vec3 b; } lobarPulm[] = {
            {"pulmonary.artery.lobar.right_upper", {-0.045f, 1.405f, 0.016f}, {-0.062f, 1.405f, -0.006f}},
            {"pulmonary.artery.lobar.right_middle", {-0.045f, 1.405f, 0.016f}, {-0.064f, 1.320f, 0.016f}},
            {"pulmonary.artery.lobar.right_lower", {-0.045f, 1.405f, 0.016f}, {-0.061f, 1.290f, -0.024f}},
            {"pulmonary.artery.lobar.left_upper", {0.047f, 1.400f, 0.018f}, {0.064f, 1.386f, -0.004f}},
            {"pulmonary.artery.lobar.left_lower", {0.047f, 1.400f, 0.018f}, {0.064f, 1.285f, -0.024f}},
        };
        for (const auto& lp : lobarPulm) {
            glm::vec3 mid = (lp.a + lp.b) * 0.5f;
            mid.z += 0.010f;
            pulmonaryVessel(lp.id, {lp.a, mid, lp.b}, 0.0050f, 0.0038f,
                            CharacterMaterialStyle::PulmonaryArtery,
                            AnatomicalLayer::PulmonaryArtery);
        }
        for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
            const bool left = sideIdx == 0;
            const float s = left ? 1.0f : -1.0f;
            const char* key = left ? "left" : "right";
            const CharacterRegion armR = left ? CharacterRegion::LeftUpperArm : CharacterRegion::RightUpperArm;
            (void)armR;
            const glm::vec3 hilum(s * 0.065f, 1.310f, 0.010f);
            const std::string artId = std::string("pulmonary.arteriole.") + key;
            for (int i = 0; i < 4; ++i) {
                const float y = 1.360f - 0.040f * static_cast<float>(i);
                const glm::vec3 a(s * 0.062f, y, 0.000f);
                const glm::vec3 b(s * (0.072f + 0.006f * (i % 2)), y - 0.020f,
                                  0.018f - 0.010f * static_cast<float>(i % 2));
                pulmonaryVessel(artId.c_str(), {hilum, a, b}, 0.0012f, 0.0006f,
                                CharacterMaterialStyle::PulmonaryArtery,
                                AnatomicalLayer::PulmonaryArtery);
            }
            const std::string capId = std::string("pulmonary.capillary.") + key;
            const std::string venId = std::string("pulmonary.venule.") + key;
            for (int i = 0; i < 3; ++i) {
                const glm::vec3 p(s * (0.070f + 0.004f * static_cast<float>(i)),
                                  1.270f + 0.040f * static_cast<float>(i),
                                  0.022f);
                pulmonaryVessel(capId.c_str(), {p, p + glm::vec3(0.0f, 0.006f, 0.004f)},
                                0.0007f, 0.0006f,
                                CharacterMaterialStyle::Capillary,
                                AnatomicalLayer::Alveoli);
                pulmonaryVessel(venId.c_str(),
                                {p + glm::vec3(-s * 0.006f, 0.028f, 0.0f),
                                 glm::vec3(s * 0.058f, 1.340f, 0.002f),
                                 glm::vec3(s * 0.030f, 1.378f, -0.004f)},
                                0.0012f, 0.0018f,
                                CharacterMaterialStyle::PulmonaryVein,
                                AnatomicalLayer::PulmonaryVein);
            }
        }
        const struct PulmVeinSpec {
            const char* id; glm::vec3 a; glm::vec3 b; glm::vec3 end;
        } pulmVeins[] = {
            {"pulmonary.vein.right_superior", {-0.030f, 1.378f, -0.004f},
             {-0.010f, 1.384f, 0.000f}, {0.004f, 1.384f, 0.006f}},
            {"pulmonary.vein.right_inferior", {-0.030f, 1.330f, -0.006f},
             {-0.010f, 1.360f, 0.004f}, {0.006f, 1.382f, 0.006f}},
            {"pulmonary.vein.left_superior", {0.030f, 1.378f, -0.004f},
             {0.018f, 1.386f, 0.000f}, {0.012f, 1.384f, 0.004f}},
            {"pulmonary.vein.left_inferior", {0.032f, 1.330f, -0.006f},
             {0.020f, 1.360f, 0.000f}, {0.014f, 1.382f, 0.004f}},
        };
        for (const auto& pv : pulmVeins) {
            pulmonaryVessel(pv.id, {pv.a, pv.b, pv.end}, 0.0052f, 0.0072f,
                            CharacterMaterialStyle::PulmonaryVein,
                            AnatomicalLayer::PulmonaryVein);
        }

        // ── Systemic arteries ────────────────────────────────────────
        const auto systemicArtery = [&](const char* id,
                                        const std::vector<glm::vec3>& pts,
                                        float ra, float rb,
                                        CharacterRegion region = CharacterRegion::Thorax,
                                        CharacterBoneId bone = CharacterBoneId::Chest,
                                        float blend = 0.0020f) {
            addCp(sweep(pts, ra, rb, CharacterMaterialStyle::SystemicArtery,
                        AnatomicalLayer::SystemicArtery, region, bone, blend, 6),
                  id);
        };
        systemicArtery("aorta.root",
            {{0.018f, 1.368f, 0.031f}, {0.017f, 1.380f, 0.030f}},
            0.0125f, 0.0120f);
        systemicArtery("aorta.ascending",
            {{0.017f, 1.380f, 0.030f}, {0.013f, 1.415f, 0.028f},
             {0.009f, 1.445f, 0.018f}}, 0.0120f, 0.0115f);
        systemicArtery("aorta.arch",
            {{0.009f, 1.445f, 0.018f}, {-0.003f, 1.462f, 0.008f},
             {-0.006f, 1.455f, -0.010f}, {0.001f, 1.438f, -0.022f}},
            0.0112f, 0.0108f);
        systemicArtery("aorta.descending_thoracic",
            {{0.001f, 1.438f, -0.022f}, {0.002f, 1.350f, -0.042f},
             {0.003f, 1.200f, -0.050f}, {0.003f, 1.090f, -0.048f}},
            0.0105f, 0.0095f, CharacterRegion::Thorax, CharacterBoneId::Chest);
        systemicArtery("aorta.descending_abdominal",
            {{0.003f, 1.090f, -0.048f}, {0.002f, 1.010f, -0.046f},
             {0.002f, 0.940f, -0.042f}}, 0.0092f, 0.0085f,
            CharacterRegion::Abdomen, CharacterBoneId::Spine);
        systemicArtery("aorta.brachiocephalic",
            {{0.005f, 1.455f, 0.010f}, {-0.008f, 1.465f, 0.012f},
             {-0.020f, 1.462f, 0.010f}}, 0.0065f, 0.0058f);
        for (int si = 0; si < 2; ++si) {
            const bool left = si == 0;
            const float s = left ? 1.0f : -1.0f;
            const char* key = left ? "left" : "right";
            const CharacterBoneId shoulderBone = left ? CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder;
            const CharacterBoneId elbowBone = left ? CharacterBoneId::LeftElbow : CharacterBoneId::RightElbow;
            const CharacterBoneId wristBone = left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist;
            const glm::vec3 shoulder = runtimeRestPos(shoulderBone);
            const glm::vec3 elbow = runtimeRestPos(elbowBone);
            const glm::vec3 wrist = runtimeRestPos(wristBone);
            const CharacterRegion upperR = left ? CharacterRegion::LeftUpperArm : CharacterRegion::RightUpperArm;
            const CharacterRegion foreR = left ? CharacterRegion::LeftForearm : CharacterRegion::RightForearm;
            const glm::vec3 neckStart(left ? 0.018f : -0.012f, 1.460f, 0.014f);
            const std::string ccId = std::string("artery.") + key + "_common_carotid";
            systemicArtery(ccId.c_str(),
                {neckStart, glm::vec3(s * 0.026f, 1.510f, 0.016f),
                 glm::vec3(s * 0.029f, 1.565f, 0.018f)},
                0.0052f, 0.0046f, CharacterRegion::Neck, CharacterBoneId::Neck);
            const std::string subId = std::string("artery.") + key + "_subclavian";
            systemicArtery(subId.c_str(),
                {neckStart, glm::vec3(s * 0.060f, 1.455f, 0.008f),
                 shoulder + glm::vec3(s * 0.020f, -0.020f, 0.0f)},
                0.0056f, 0.0050f, CharacterRegion::Thorax, CharacterBoneId::Chest);
            const std::string axId = std::string("artery.") + key + "_axillary";
            systemicArtery(axId.c_str(),
                {shoulder, glm::mix(shoulder, elbow, 0.45f) +
                 glm::vec3(s * 0.006f, 0.0f, 0.0f), elbow},
                0.0044f, 0.0038f, upperR, shoulderBone);
            const std::string brId = std::string("artery.") + key + "_brachial";
            systemicArtery(brId.c_str(),
                {elbow, glm::mix(elbow, wrist, 0.55f) +
                 glm::vec3(s * 0.004f, 0.0f, 0.0f), wrist +
                 glm::vec3(s * 0.010f, 0.020f, 0.0f)},
                0.0038f, 0.0030f, upperR, elbowBone);
            const std::string raId = std::string("artery.") + key + "_radial";
            systemicArtery(raId.c_str(),
                {wrist + glm::vec3(s * 0.008f, 0.020f, 0.0f),
                 glm::mix(wrist, elbow, 0.45f) + glm::vec3(s * 0.020f, 0.0f, 0.006f)},
                0.0022f, 0.0020f, foreR, wristBone);
            const std::string ulId = std::string("artery.") + key + "_ulnar";
            systemicArtery(ulId.c_str(),
                {wrist + glm::vec3(-s * 0.006f, 0.020f, 0.0f),
                 glm::mix(wrist, elbow, 0.45f) + glm::vec3(-s * 0.008f, 0.0f, 0.004f)},
                0.0022f, 0.0020f, foreR, wristBone);
        }
        systemicArtery("artery.celiac",
            {{0.002f, 1.090f, -0.040f}, {0.002f, 1.070f, -0.010f}},
            0.0036f, 0.0032f, CharacterRegion::Abdomen, CharacterBoneId::Spine);
        systemicArtery("artery.sma",
            {{0.002f, 1.060f, -0.040f}, {0.000f, 1.030f, 0.005f}},
            0.0038f, 0.0032f, CharacterRegion::Abdomen, CharacterBoneId::Spine);
        for (int si = 0; si < 2; ++si) {
            const bool left = si == 0;
            const float s = left ? 1.0f : -1.0f;
            const char* key = left ? "left" : "right";
            const CharacterBoneId hipBone = left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip;
            const CharacterBoneId kneeBone = left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee;
            const CharacterBoneId ankleBone = left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
            const glm::vec3 hip = runtimeRestPos(hipBone);
            const glm::vec3 knee = runtimeRestPos(kneeBone);
            const glm::vec3 ankle = runtimeRestPos(ankleBone);
            const CharacterRegion thighR = left ? CharacterRegion::LeftThigh : CharacterRegion::RightThigh;
            const CharacterRegion legR = left ? CharacterRegion::LeftLowerLeg : CharacterRegion::RightLowerLeg;
            const std::string renalId = std::string("artery.") + key + "_renal";
            systemicArtery(renalId.c_str(),
                {{0.002f, 1.040f, -0.042f}, {s * 0.035f, 1.035f, -0.030f},
                 {s * 0.065f, 1.025f, -0.018f}},
                0.0028f, 0.0024f, CharacterRegion::Abdomen, CharacterBoneId::Spine);
            const std::string commonId = std::string("artery.common_iliac.") + key;
            const std::string intId = std::string("artery.internal_iliac.") + key;
            const std::string extId = std::string("artery.external_iliac.") + key;
            const std::string femId = std::string("artery.femoral.") + key;
            const std::string popId = std::string("artery.popliteal.") + key;
            const std::string tibId = std::string("artery.tibial.") + key;
            systemicArtery(commonId.c_str(),
                {{0.002f, 0.940f, -0.042f}, {s * 0.036f, 0.920f, -0.028f}},
                0.0052f, 0.0048f, CharacterRegion::Pelvis, CharacterBoneId::Pelvis);
            systemicArtery(intId.c_str(),
                {{s * 0.036f, 0.920f, -0.028f}, {s * 0.045f, 0.885f, -0.036f}},
                0.0035f, 0.0028f, CharacterRegion::Pelvis, CharacterBoneId::Pelvis);
            systemicArtery(extId.c_str(),
                {{s * 0.036f, 0.920f, -0.028f}, {s * 0.062f, 0.870f, -0.014f},
                 hip + glm::vec3(s * 0.012f, -0.020f, 0.014f)},
                0.0045f, 0.0042f, CharacterRegion::Pelvis, CharacterBoneId::Pelvis);
            systemicArtery(femId.c_str(),
                {hip + glm::vec3(s * 0.012f, -0.020f, 0.014f),
                 glm::mix(hip, knee, 0.45f) + glm::vec3(s * 0.014f, 0.0f, 0.022f),
                 knee + glm::vec3(s * 0.010f, 0.030f, -0.024f)},
                0.0040f, 0.0032f, thighR, hipBone);
            systemicArtery(popId.c_str(),
                {knee + glm::vec3(s * 0.010f, 0.030f, -0.024f),
                 knee + glm::vec3(s * 0.008f, -0.015f, -0.036f)},
                0.0030f, 0.0026f, CharacterRegion::Pelvis, kneeBone);
            systemicArtery(tibId.c_str(),
                {knee + glm::vec3(s * 0.008f, -0.015f, -0.036f),
                 glm::mix(knee, ankle, 0.5f) + glm::vec3(s * 0.008f, 0.0f, 0.010f),
                 ankle + glm::vec3(s * 0.006f, -0.015f, 0.020f)},
                0.0026f, 0.0020f, legR, ankleBone);
        }

        // ── Systemic veins ───────────────────────────────────────────
        const auto systemicVein = [&](const char* id,
                                      const std::vector<glm::vec3>& pts,
                                      float ra, float rb,
                                      CharacterRegion region = CharacterRegion::Thorax,
                                      CharacterBoneId bone = CharacterBoneId::Chest,
                                      float blend = 0.0020f) {
            addCp(sweep(pts, ra, rb, CharacterMaterialStyle::SystemicVein,
                        AnatomicalLayer::SystemicVein, region, bone, blend, 6),
                  id);
        };
        systemicVein("vena.cava.superior",
            {{-0.030f, 1.400f, 0.016f}, {-0.024f, 1.430f, 0.016f},
             {-0.018f, 1.455f, 0.018f}}, 0.0105f, 0.0110f);
        systemicVein("vena.cava.inferior",
            {{-0.024f, 1.365f, 0.012f}, {-0.014f, 1.300f, 0.004f},
             {-0.002f, 1.180f, -0.036f}, {0.002f, 1.050f, -0.040f},
             {0.002f, 0.960f, -0.040f}}, 0.0115f, 0.0105f,
            CharacterRegion::Abdomen, CharacterBoneId::Spine);
        for (int si = 0; si < 2; ++si) {
            const bool left = si == 0;
            const float s = left ? 1.0f : -1.0f;
            const char* key = left ? "left" : "right";
            const CharacterBoneId shoulderBone = left ? CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder;
            const glm::vec3 shoulder = runtimeRestPos(shoulderBone);
            const std::string bcId = std::string("vena.brachiocephalic.") + key;
            const std::string jugId = std::string("vena.jugular.internal.") + key;
            const std::string ejId = std::string("vena.jugular.external.") + key;
            const std::string subId = std::string("vena.subclavian.") + key;
            const std::string ceId = std::string("vena.cephalic.") + key;
            const std::string baId = std::string("vena.basilic.") + key;
            const std::string brId = std::string("vena.brachial.") + key;
            systemicVein(bcId.c_str(),
                {glm::vec3(s * 0.020f, 1.452f, 0.018f),
                 glm::vec3(s * 0.010f, 1.440f, 0.016f), {-0.018f, 1.425f, 0.016f}},
                0.0065f, 0.0075f);
            systemicVein(jugId.c_str(),
                {{s * 0.022f, 1.565f, 0.012f}, {s * 0.020f, 1.500f, 0.016f},
                 glm::vec3(s * 0.020f, 1.452f, 0.018f)}, 0.0058f, 0.0065f,
                CharacterRegion::Neck, CharacterBoneId::Neck);
            systemicVein(ejId.c_str(),
                {{s * 0.036f, 1.545f, 0.022f}, {s * 0.028f, 1.485f, 0.026f},
                 glm::vec3(s * 0.020f, 1.452f, 0.018f)}, 0.0030f, 0.0034f,
                CharacterRegion::Neck, CharacterBoneId::Neck);
            systemicVein(subId.c_str(),
                {shoulder + glm::vec3(s * 0.015f, -0.010f, 0.006f),
                 glm::vec3(s * 0.070f, 1.445f, 0.010f),
                 glm::vec3(s * 0.020f, 1.452f, 0.018f)}, 0.0060f, 0.0065f);
            const glm::vec3 handPoint = runtimeRestPos(left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist);
            systemicVein(ceId.c_str(),
                {handPoint + glm::vec3(s * 0.024f, 0.020f, 0.010f),
                 glm::mix(handPoint, shoulder, 0.5f) + glm::vec3(s * 0.020f, 0.0f, 0.016f),
                 shoulder + glm::vec3(s * 0.024f, -0.04f, 0.010f)},
                0.0024f, 0.0028f, CharacterRegion::LeftForearm, shoulderBone);
            systemicVein(baId.c_str(),
                {handPoint + glm::vec3(-s * 0.008f, 0.020f, 0.008f),
                 glm::mix(handPoint, shoulder, 0.5f) + glm::vec3(-s * 0.010f, 0.0f, 0.014f),
                 shoulder + glm::vec3(-s * 0.010f, -0.04f, 0.008f)},
                0.0024f, 0.0028f, CharacterRegion::LeftForearm, shoulderBone);
            systemicVein(brId.c_str(),
                {shoulder + glm::vec3(0.0f, -0.030f, 0.0f),
                 glm::mix(shoulder, handPoint, 0.5f), handPoint},
                0.0030f, 0.0032f, CharacterRegion::LeftUpperArm, shoulderBone);
        }
        systemicVein("vena.azygos",
            {{0.004f, 1.130f, -0.052f}, {0.006f, 1.250f, -0.054f},
             {0.004f, 1.360f, -0.050f}, {-0.014f, 1.430f, -0.006f},
             {-0.020f, 1.438f, 0.012f}}, 0.0040f, 0.0045f);
        systemicVein("vena.hepatic",
            {{0.036f, 1.165f, 0.010f}, {0.020f, 1.155f, -0.018f},
             {-0.002f, 1.150f, -0.036f}}, 0.0060f, 0.0070f,
            CharacterRegion::Abdomen, CharacterBoneId::Spine);
        for (int si = 0; si < 2; ++si) {
            const bool left = si == 0;
            const float s = left ? 1.0f : -1.0f;
            const char* key = left ? "left" : "right";
            const CharacterBoneId hipBone = left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip;
            const CharacterBoneId kneeBone = left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee;
            const CharacterBoneId ankleBone = left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
            const glm::vec3 hip = runtimeRestPos(hipBone);
            const glm::vec3 knee = runtimeRestPos(kneeBone);
            const glm::vec3 ankle = runtimeRestPos(ankleBone);
            const CharacterRegion thighR = left ? CharacterRegion::LeftThigh : CharacterRegion::RightThigh;
            const CharacterRegion legR = left ? CharacterRegion::LeftLowerLeg : CharacterRegion::RightLowerLeg;
            const std::string renId = std::string("vena.renal.") + key;
            systemicVein(renId.c_str(),
                {{s * 0.060f, 1.020f, -0.018f}, {s * 0.030f, 1.030f, -0.030f},
                 {0.000f, 1.034f, -0.040f}}, 0.0032f, 0.0036f,
                CharacterRegion::Abdomen, CharacterBoneId::Spine);
            const std::string commonId = std::string("vena.common_iliac.") + key;
            const std::string intId = std::string("vena.internal_iliac.") + key;
            const std::string extId = std::string("vena.external_iliac.") + key;
            const std::string femId = std::string("vena.femoral.") + key;
            const std::string popId = std::string("vena.popliteal.") + key;
            const std::string sapId = std::string("vena.saphenous.great.") + key;
            systemicVein(commonId.c_str(),
                {{s * 0.042f, 0.915f, -0.030f}, {s * 0.018f, 0.938f, -0.038f},
                 {0.002f, 0.960f, -0.040f}}, 0.0055f, 0.0070f,
                CharacterRegion::Pelvis, CharacterBoneId::Pelvis);
            systemicVein(intId.c_str(),
                {{s * 0.050f, 0.885f, -0.038f}, {s * 0.040f, 0.915f, -0.030f}},
                0.0038f, 0.0042f, CharacterRegion::Pelvis, CharacterBoneId::Pelvis);
            systemicVein(extId.c_str(),
                {hip + glm::vec3(s * 0.020f, -0.006f, 0.006f),
                 {s * 0.062f, 0.872f, -0.016f}, {s * 0.042f, 0.915f, -0.030f}},
                0.0045f, 0.0048f, CharacterRegion::Pelvis, CharacterBoneId::Pelvis);
            systemicVein(femId.c_str(),
                {knee + glm::vec3(s * 0.014f, 0.030f, -0.026f),
                 glm::mix(hip, knee, 0.5f) + glm::vec3(s * 0.020f, 0.0f, 0.014f),
                 hip + glm::vec3(s * 0.020f, -0.006f, 0.006f)},
                0.0042f, 0.0046f, thighR, hipBone);
            systemicVein(popId.c_str(),
                {knee + glm::vec3(s * 0.014f, 0.030f, -0.026f),
                 knee + glm::vec3(s * 0.010f, -0.012f, -0.038f)},
                0.0032f, 0.0038f, CharacterRegion::Pelvis, kneeBone);
            systemicVein(sapId.c_str(),
                {ankle + glm::vec3(s * 0.028f, -0.020f, 0.024f),
                 glm::mix(ankle, knee, 0.5f) + glm::vec3(s * 0.024f, 0.0f, 0.010f),
                 knee + glm::vec3(s * 0.024f, 0.035f, -0.004f)},
                0.0024f, 0.0028f, legR, ankleBone);
        }

        // ── Circulation flow markers (animated pulse visualization) ──
        if (cp.circulationFlowEnabled) {
            const float flowPhase = wrap(
                cardiacPhase * std::clamp(cp.flowSpeed, 0.05f, 4.0f));
            const float density = std::clamp(cp.flowPulseDensity, 0.0f, 1.0f);
            const glm::vec4 routeColor = glm::vec4(1.0f); (void)routeColor;
            struct FlowRoute {
                const char* layerName;
                CharacterMaterialStyle style;
                AnatomicalLayer layer;
                std::vector<glm::vec3> pts;
            };
            const auto sampleRoute = [&](const FlowRoute& route,
                                         float phaseOffset) {
                if (route.pts.size() < 2u) return;
                const float p = wrap(flowPhase * 0.5f + phaseOffset +
                                     0.5f * systole);
                const float f = p * static_cast<float>(route.pts.size() - 1u);
                const size_t i = std::min(
                    static_cast<size_t>(f), route.pts.size() - 2u);
                const float t = f - static_cast<float>(i);
                const glm::vec3 pos = glm::mix(route.pts[i], route.pts[i + 1u], t);
                addCp(ellipsoid(pos, {0.0030f, 0.0030f, 0.0030f},
                                CharacterMaterialStyle::FlowMarker,
                                AnatomicalLayer::CirculationFlow,
                                CharacterRegion::Thorax,
                                CharacterBoneId::Chest,
                                glm::quat(1, 0, 0, 0), 0.0015f),
                      route.layerName);
                (void)route.style;
                (void)route.layer;
            };
            const std::vector<FlowRoute> routes = {
                {"pulmonary.trunk", CharacterMaterialStyle::FlowMarker,
                 AnatomicalLayer::CirculationFlow,
                 {{0.002f, 1.352f, 0.065f}, {0.003f, 1.395f, 0.060f},
                  {0.004f, 1.430f, 0.042f}, {-0.020f, 1.425f, 0.030f},
                  {-0.045f, 1.405f, 0.016f}, {-0.064f, 1.320f, 0.016f},
                  {-0.061f, 1.290f, -0.024f}}},
                {"pulmonary.artery.left", CharacterMaterialStyle::FlowMarker,
                 AnatomicalLayer::CirculationFlow,
                 {{0.002f, 1.352f, 0.065f}, {0.004f, 1.430f, 0.042f},
                  {0.025f, 1.420f, 0.030f}, {0.047f, 1.400f, 0.018f},
                  {0.064f, 1.386f, -0.004f}, {0.064f, 1.285f, -0.024f}}},
                {"pulmonary.vein.left_superior",
                 CharacterMaterialStyle::FlowMarker,
                 AnatomicalLayer::CirculationFlow,
                 {{0.070f, 1.340f, 0.020f}, {0.032f, 1.378f, -0.004f},
                  {0.012f, 1.384f, 0.004f}}},
                {"aorta.arch", CharacterMaterialStyle::FlowMarker,
                 AnatomicalLayer::CirculationFlow,
                 {{0.018f, 1.368f, 0.031f}, {0.017f, 1.380f, 0.030f},
                  {0.013f, 1.415f, 0.028f}, {0.009f, 1.445f, 0.018f},
                  {-0.003f, 1.462f, 0.008f}, {-0.006f, 1.455f, -0.010f},
                  {0.001f, 1.438f, -0.022f}, {0.002f, 1.350f, -0.042f},
                  {0.003f, 1.200f, -0.050f}, {0.003f, 1.090f, -0.048f},
                  {0.002f, 0.940f, -0.042f}}},
                {"vena.cava.inferior", CharacterMaterialStyle::FlowMarker,
                 AnatomicalLayer::CirculationFlow,
                 {{0.002f, 0.960f, -0.040f}, {0.002f, 1.050f, -0.040f},
                  {-0.002f, 1.180f, -0.036f}, {-0.014f, 1.300f, 0.004f},
                  {-0.024f, 1.365f, 0.012f}}},
            };
            int ri = 0;
            for (const FlowRoute& route : routes) {
                const float phaseOffset = 0.11f * static_cast<float>(ri++);
                sampleRoute(route, phaseOffset);
                if (density > 0.35f) sampleRoute(route, phaseOffset + 0.5f);
            }
        }
    }

    uint32_t staticSurfaceGroupFor(const CharacterPrimitive& p) const {
        const uint32_t regionIndex = static_cast<uint32_t>(p.region);
        switch (p.layer) {
            case AnatomicalLayer::SkinEpidermis:
                if (p.style == CharacterMaterialStyle::LipVermilion) {
                    return p.bone == CharacterBoneId::Mandible
                        ? CharacterSurfaceGroupId::kLipLower
                        : CharacterSurfaceGroupId::kLipUpper;
                }
                if (p.style == CharacterMaterialStyle::Mucosa) {
                    if (p.region == CharacterRegion::LeftEye ||
                        p.region == CharacterRegion::RightEye)
                        return CharacterSurfaceGroupId::kMucosaEye;
                    return p.bone == CharacterBoneId::Mandible
                        ? CharacterSurfaceGroupId::kLipLower
                        : CharacterSurfaceGroupId::kLipUpper;
                }
                return CharacterSurfaceGroupId::kSkinBody;
            case AnatomicalLayer::SkinDermis:
                return CharacterSurfaceGroupId::kSkinDermis;
            case AnatomicalLayer::SubcutaneousFat:
                return CharacterSurfaceGroupId::kSubcutaneousFat;
            case AnatomicalLayer::DeepSubcutaneousFat:
                return CharacterSurfaceGroupId::kDeepSubcutaneousFat;
            case AnatomicalLayer::AdiposeSeptum:
                return CharacterSurfaceGroupId::kAdiposeSeptum;
            case AnatomicalLayer::SkinDermisPapillary:
                return CharacterSurfaceGroupId::kDermisPapillary;
            case AnatomicalLayer::SkinDermisReticular:
                return CharacterSurfaceGroupId::kDermisReticular;
            case AnatomicalLayer::EpidermisBasale:
            case AnatomicalLayer::EpidermisSpinosum:
            case AnatomicalLayer::EpidermisGranulosum:
            case AnatomicalLayer::EpidermisLucidum:
            case AnatomicalLayer::EpidermisCorneum:
                return CharacterSurfaceGroupId::kEpidermisStrata;
            case AnatomicalLayer::SkinAppendage:
                return CharacterSurfaceGroupId::kSkinAppendage;
            case AnatomicalLayer::VisceralFat:
                return CharacterSurfaceGroupId::kVisceralFat;
            case AnatomicalLayer::Bone:
                return CharacterSurfaceGroupId::bone(
                    static_cast<uint32_t>(p.bone));
            case AnatomicalLayer::Muscle:
                return CharacterSurfaceGroupId::kStaticMuscle;
            case AnatomicalLayer::Tendon:
                return CharacterSurfaceGroupId::kStaticTendon;
            case AnatomicalLayer::FasciaSuperficial:
            case AnatomicalLayer::FasciaDeep:
                if (p.region == CharacterRegion::LeftHand ||
                    p.region == CharacterRegion::RightHand)
                    return CharacterSurfaceGroupId::kHandFasciaBase +
                           (characterRegionIsLeft(p.region) ? 0u : 1u);
                if (p.region == CharacterRegion::LeftFoot ||
                    p.region == CharacterRegion::RightFoot)
                    return CharacterSurfaceGroupId::kFootFasciaBase +
                           (characterRegionIsLeft(p.region) ? 0u : 1u);
                return CharacterSurfaceGroupId::kStaticFascia;
            case AnatomicalLayer::LigamentCapsule:
                return CharacterSurfaceGroupId::kStaticLigament;
            case AnatomicalLayer::FacialFatCartilage:
                if (p.style == CharacterMaterialStyle::Cartilage)
                    return CharacterSurfaceGroupId::kFacialCartilage;
                if (p.region == CharacterRegion::LeftEar)
                    return CharacterSurfaceGroupId::kEarLeft;
                if (p.region == CharacterRegion::RightEar)
                    return CharacterSurfaceGroupId::kEarRight;
                if (p.region == CharacterRegion::LeftEye ||
                    p.region == CharacterRegion::RightEye)
                    return CharacterSurfaceGroupId::kFacialFatBase + regionIndex;
                return CharacterSurfaceGroupId::kFacialFat;
            case AnatomicalLayer::Eye:
                return p.region == CharacterRegion::RightEye
                    ? CharacterSurfaceGroupId::kEyeRight
                    : CharacterSurfaceGroupId::kEyeLeft;
            case AnatomicalLayer::TeethGums:
                if (p.style == CharacterMaterialStyle::Tongue)
                    return CharacterSurfaceGroupId::kTongue;
                if (p.style == CharacterMaterialStyle::Gums)
                    return p.bone == CharacterBoneId::Mandible
                        ? CharacterSurfaceGroupId::kGumsLower
                        : CharacterSurfaceGroupId::kGumsUpper;
                return p.bone == CharacterBoneId::Mandible
                    ? CharacterSurfaceGroupId::kLowerDentalArch
                    : CharacterSurfaceGroupId::kUpperDentalArch;
            case AnatomicalLayer::Nails:
                // One shared plate domain; per-digit frame identity travels in
                // the compact primitive sub-id instead of creating 20 groups
                // (keeps the GPU flat domain loop small).
                return CharacterSurfaceGroupId::kNailBase;
            case AnatomicalLayer::HairClothing:
                if (p.region == CharacterRegion::LeftEye)
                    return CharacterSurfaceGroupId::kHairBrowLeft;
                if (p.region == CharacterRegion::RightEye)
                    return CharacterSurfaceGroupId::kHairBrowRight;
                return CharacterSurfaceGroupId::kHairScalp;
            case AnatomicalLayer::Brain:
                return CharacterSurfaceGroupId::kBrainCerebrum;
            case AnatomicalLayer::DentalEnamel:
            case AnatomicalLayer::DentalDentin:
            case AnatomicalLayer::DentalPulp:
            case AnatomicalLayer::DentalCementum:
            case AnatomicalLayer::DentalLigament:
                return CharacterSurfaceGroupId::bone(
                    static_cast<uint32_t>(p.bone));
            case AnatomicalLayer::TracheaBronchi:
            case AnatomicalLayer::Bronchioles:
            case AnatomicalLayer::Alveoli:
            case AnatomicalLayer::LungParenchyma:
            case AnatomicalLayer::Pleura:
            case AnatomicalLayer::HeartMyocardium:
            case AnatomicalLayer::HeartEndocardium:
            case AnatomicalLayer::HeartEpicardium:
            case AnatomicalLayer::Pericardium:
            case AnatomicalLayer::HeartValve:
            case AnatomicalLayer::HeartConduction:
            case AnatomicalLayer::CoronaryArtery:
            case AnatomicalLayer::CoronaryVein:
            case AnatomicalLayer::PulmonaryArtery:
            case AnatomicalLayer::PulmonaryVein:
            case AnatomicalLayer::SystemicArtery:
            case AnatomicalLayer::SystemicVein:
            case AnatomicalLayer::CirculationFlow:
            case AnatomicalLayer::OralDigestive:
            case AnatomicalLayer::SalivaryGlands:
            case AnatomicalLayer::PharynxEsophagus:
            case AnatomicalLayer::Stomach:
            case AnatomicalLayer::SmallIntestine:
            case AnatomicalLayer::LargeIntestine:
            case AnatomicalLayer::Liver:
            case AnatomicalLayer::BiliaryTree:
            case AnatomicalLayer::Pancreas:
            case AnatomicalLayer::PeritoneumMesentery:
            case AnatomicalLayer::DigestiveMucosa:
            case AnatomicalLayer::DigestiveFlow:
            case AnatomicalLayer::PeritoneumParietal:
                return CharacterSurfaceGroupId::kLegacyLayer;
            case AnatomicalLayer::Count:
                break;
        }
        return CharacterSurfaceGroupId::kLegacyLayer;
    }

    void finalizeSurfaceGroup(CharacterPrimitive& p,
                              uint32_t explicitGroup = 0u) const {
        if (p.surfaceGroup == 0u) {
            p.surfaceGroup = explicitGroup != 0u
                ? explicitGroup : staticSurfaceGroupFor(p);
        }
    }

    // ── Static skin layer ──────────────────────────────────────────────
    void addSkinPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        staticPrimitives.push_back(p);
    }

    void addDermisPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        staticPrimitives.push_back(p);
    }

    // Runtime-authored (calibrated 1.75 m) static primitives bypass the
    // legacy design-space remap and go straight through the bone delta.
    // ── Task 15 digestive system / accessory organs / peritoneum ────────
    void buildDigestiveSystem() {
        static const std::vector<DigestiveStructure> structures =
            DigestiveCatalogue::createDefaultHuman();
        const DigestiveProfile& dg = profile.digestive;
        const auto wrap = [](float v) {
            float f = v - std::floor(v);
            return f < 0.0f ? f + 1.0f : f;
        };
        const float speed = std::clamp(dg.processSpeed, 0.05f, 4.0f);
        const float lod = std::clamp(dg.detailLod, 0.25f, 1.0f);
        const float dist = std::clamp(dg.distensionScale, 0.5f, 1.5f);
        const float flowPhase = wrap(
            dg.processPhase +
            (dg.processAnimationEnabled ? timeSeconds * 0.08f * speed : 0.0f));
        const auto groupFor = [&](const char* id) -> uint32_t {
            const int index = DigestiveCatalogue::indexOf(structures, id);
            return index >= 0 ? CharacterSurfaceGroupId::kDigestiveBase +
                                      static_cast<uint32_t>(index)
                              : CharacterSurfaceGroupId::kDigestiveBase;
        };
        const auto addDig = [&](CharacterPrimitive p, const char* id) {
            p.surfaceGroup = groupFor(id);
            addRuntimeDigestivePrimitive(p);
        };
        const auto addCut = [&](CharacterPrimitive p, const char* id) {
            p.surfaceGroup = groupFor(id);
            p.subtractive = true;
            addRuntimeDigestivePrimitive(p);
        };
        const auto ell = [&](const glm::vec3& c, const glm::vec3& r,
                             CharacterMaterialStyle style, AnatomicalLayer layer,
                             CharacterRegion region, CharacterBoneId bone,
                             const glm::quat& rot = glm::quat(1, 0, 0, 0),
                             float blend = 0.0018f) {
            return ellipsoidPrimitive(c, r, style, layer, region, bone, rot,
                                      blend);
        };
        const auto cap = [&](const glm::vec3& a, const glm::vec3& b,
                             float ra, float rb, CharacterMaterialStyle style,
                             AnatomicalLayer layer, CharacterRegion region,
                             CharacterBoneId bone, float blend = 0.0014f) {
            return capsulePrimitive(a, b, ra, rb, style, layer, region, bone,
                                    blend);
        };
        const auto plate = [&](const glm::vec3& c, float hw, float hl, float ht,
                               const glm::vec2& curv, const glm::quat& rot,
                               CharacterMaterialStyle style, AnatomicalLayer layer,
                               CharacterRegion region, CharacterBoneId bone,
                               float blend = 0.0008f) {
            return curvedPlatePrimitive(c, hw, hl, ht, curv, rot, style, layer,
                                        region, bone, blend);
        };
        const auto sweep = [&](const std::vector<glm::vec3>& control, float ra,
                               float rb, CharacterMaterialStyle style,
                               AnatomicalLayer layer, CharacterRegion region,
                               CharacterBoneId bone, float blend = 0.0015f,
                               int subdiv = 6) {
            std::vector<glm::vec3> pts = resamplePath(control, subdiv);
            std::vector<CharacterSweepSample> samples;
            samples.reserve(pts.size());
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = pts.size() > 1u
                    ? static_cast<float>(i) /
                          static_cast<float>(pts.size() - 1u)
                    : 0.0f;
                const float taper = 1.0f + 0.08f * std::sin(t * kPi);
                CharacterSweepSample sm;
                sm.position = pts[i];
                const glm::vec3 prev = pts[i > 0 ? i - 1u : i];
                const glm::vec3 next =
                    pts[i + 1u < pts.size() ? i + 1u : i];
                glm::vec3 tangent = next - prev;
                if (glm::length(tangent) < 1.0e-5f)
                    tangent = glm::vec3(0.0f, 1.0f, 0.0f);
                tangent = glm::normalize(tangent);
                glm::vec3 up(0.0f, 0.0f, 1.0f);
                if (std::abs(glm::dot(up, tangent)) > 0.92f)
                    up = glm::vec3(0.0f, 1.0f, 0.0f);
                up -= tangent * glm::dot(up, tangent);
                sm.normal = glm::normalize(up);
                sm.radii = glm::vec2(std::max(ra * taper, 0.0004f),
                                     std::max(rb * taper, 0.0004f));
                samples.push_back(sm);
            }
            return sweptTubePrimitive(std::move(samples), style, layer, region,
                                      bone, blend, 2.1f, 1.0f);
        };
        const auto atPath = [](const std::vector<glm::vec3>& pts, float t) {
            if (pts.empty()) return glm::vec3(0.0f);
            if (pts.size() == 1u) return pts[0];
            const float u = std::clamp(t, 0.0f, 1.0f) *
                            static_cast<float>(pts.size() - 1u);
            const size_t i = std::min(static_cast<size_t>(u),
                                      pts.size() - 2u);
            return glm::mix(pts[i], pts[i + 1u], u - static_cast<float>(i));
        };

        using R = CharacterRegion;
        using B = CharacterBoneId;
        using L = AnatomicalLayer;
        const R head = CharacterRegion::Head, mouth = CharacterRegion::Mouth;
        const R neck = CharacterRegion::Neck, thorax = CharacterRegion::Thorax;
        const R abdomen = CharacterRegion::Abdomen, pelvisR = CharacterRegion::Pelvis;
        const R face = CharacterRegion::Face;
        const B skull = CharacterBoneId::Skull, mand = CharacterBoneId::Mandible;
        const B hyoid = CharacterBoneId::Hyoid, chest = CharacterBoneId::Chest;
        const B lumbar = CharacterBoneId::Lumbar1, pelvis = CharacterBoneId::Pelvis;
        const auto rx = [](float deg) {
            return glm::angleAxis(glm::radians(deg), glm::vec3(1, 0, 0));
        };

        // ── Oral cavity, palate, tongue ──────────────────────────────
        {
            const L ly = AnatomicalLayer::OralDigestive;
            const auto st = CharacterMaterialStyle::OralMucosa;
            addDig(ell({0, 1.552f, 0.061f}, {0.034f, 0.018f, 0.024f}, st, ly,
                       mouth, mand), "oral.vestibule");
            addCut(ell({0, 1.552f, 0.061f}, {0.028f, 0.0125f, 0.0185f}, st, ly,
                       mouth, mand), "oral.vestibule");
            addDig(ell({0, 1.552f, 0.048f}, {0.029f, 0.015f, 0.021f}, st, ly,
                       mouth, mand), "oral.cavity");
            addCut(ell({0, 1.552f, 0.048f}, {0.025f, 0.011f, 0.017f}, st, ly,
                       mouth, mand), "oral.cavity");
            addDig(ell({0, 1.527f, 0.050f}, {0.021f, 0.004f, 0.022f}, st, ly,
                       mouth, mand), "oral.floor_mouth");
            addDig(plate({0, 1.578f, 0.050f}, 0.029f, 0.028f, 0.0024f,
                         {0.04f, 0.03f}, rx(90.0f), st, ly, mouth, skull),
                   "palate.hard");
            addDig(plate({0, 1.571f, 0.026f}, 0.024f, 0.018f, 0.0020f,
                         {0.10f, 0.12f}, rx(84.0f), st, ly, mouth, skull),
                   "palate.soft");
            addDig(cap({0, 1.569f, 0.010f}, {0, 1.551f, 0.008f}, 0.0042f,
                       0.0028f, st, ly, mouth, skull), "palate.uvula");
            // Tongue body/root/apex/regions (distinct from the older facial
            // tongue surface; same Tongue material style).
            const auto tt = CharacterMaterialStyle::Tongue;
            addDig(ell({0, 1.541f, 0.047f}, {0.022f, 0.009f, 0.030f}, tt, ly,
                       mouth, hyoid), "tongue.body");
            addDig(ell({0, 1.527f, 0.020f}, {0.019f, 0.015f, 0.020f}, tt, ly,
                       mouth, hyoid), "tongue.root");
            addDig(ell({0, 1.542f, 0.072f}, {0.011f, 0.006f, 0.013f}, tt, ly,
                       mouth, mand), "tongue.apex");
            for (int si = 0; si < 2; ++si) {
                const float s = si == 0 ? 1.0f : -1.0f;
                addDig(cap({s * 0.016f, 1.539f, 0.032f},
                           {s * 0.010f, 1.543f, 0.066f}, 0.006f, 0.004f, tt,
                           ly, mouth, hyoid), "tongue.regions");
            }
            addDig(cap({0, 1.547f, 0.014f}, {0, 1.535f, 0.004f}, 0.015f,
                       0.012f, st, ly, mouth, hyoid),
                   "oropharynx.transition");
        }

        // ── Salivary glands, ducts and openings ─────────────────────
        {
            const L ly = AnatomicalLayer::SalivaryGlands;
            const auto st = CharacterMaterialStyle::SalivaryGland;
            for (int si = 0; si < 2; ++si) {
                const bool left = si == 0;
                const float s = left ? 1.0f : -1.0f;
                const char* key = left ? "left" : "right";
                const std::string par = std::string("gland.parotid.") + key;
                const std::string pdu = std::string("duct.parotid.") + key;
                const std::string pop = std::string("opening.parotid.") + key;
                addDig(ell({s * 0.050f, 1.548f, 0.020f},
                           {0.018f, 0.020f, 0.014f}, st, ly, face, mand),
                       par.c_str());
                addDig(sweep({{s * 0.048f, 1.548f, 0.030f},
                              {s * 0.041f, 1.550f, 0.047f},
                              {s * 0.031f, 1.553f, 0.058f}},
                             0.0022f, 0.0020f, st, ly, mouth, mand, 0.001f, 4),
                       pdu.c_str());
                addDig(ell({s * 0.030f, 1.553f, 0.059f},
                           {0.0026f, 0.0024f, 0.0020f}, st, ly, mouth, mand),
                       pop.c_str());
                const std::string sub = std::string("gland.submandibular.") + key;
                const std::string sdu = std::string("duct.submandibular.") + key;
                const std::string sop = std::string("opening.submandibular.") + key;
                addDig(ell({s * 0.030f, 1.520f, 0.042f},
                           {0.015f, 0.010f, 0.012f}, st, ly, mouth, mand),
                       sub.c_str());
                addDig(sweep({{s * 0.028f, 1.525f, 0.048f},
                              {s * 0.016f, 1.540f, 0.054f},
                              {s * 0.006f, 1.546f, 0.056f}},
                             0.0018f, 0.0016f, st, ly, mouth, mand, 0.001f, 4),
                       sdu.c_str());
                addDig(ell({s * 0.005f, 1.546f, 0.057f},
                           {0.0022f, 0.0020f, 0.0018f}, st, ly, mouth, mand),
                       sop.c_str());
                const std::string sl = std::string("gland.sublingual.") + key;
                const std::string sld = std::string("duct.sublingual.") + key;
                const std::string slo = std::string("opening.sublingual.") + key;
                addDig(ell({s * 0.013f, 1.529f, 0.053f},
                           {0.011f, 0.006f, 0.008f}, st, ly, mouth, mand),
                       sl.c_str());
                addDig(sweep({{s * 0.012f, 1.531f, 0.057f},
                              {s * 0.008f, 1.540f, 0.057f}},
                             0.0014f, 0.0012f, st, ly, mouth, mand, 0.001f, 3),
                       sld.c_str());
                addDig(ell({s * 0.007f, 1.540f, 0.058f},
                           {0.0018f, 0.0016f, 0.0015f}, st, ly, mouth, mand),
                       slo.c_str());
            }
        }

        // ── Pharynx and oesophagus ─────────────────────────────────
        {
            const L ly = AnatomicalLayer::PharynxEsophagus;
            const auto st = CharacterMaterialStyle::PharynxEsophagus;
            addDig(ell({0, 1.595f, 0.015f}, {0.022f, 0.025f, 0.018f}, st, ly,
                       head, skull), "pharynx.nasopharynx");
            addDig(ell({0, 1.555f, 0.012f}, {0.022f, 0.022f, 0.020f}, st, ly,
                       neck, hyoid), "pharynx.oropharynx");
            addDig(ell({0, 1.515f, 0.012f}, {0.018f, 0.020f, 0.016f}, st, ly,
                       neck, hyoid), "pharynx.laryngopharynx");
            addDig(ell({0, 1.575f, 0.010f}, {0.026f, 0.010f, 0.022f}, st, ly,
                       neck, hyoid), "constrictor.superior");
            addDig(ell({0, 1.545f, 0.006f}, {0.026f, 0.010f, 0.022f}, st, ly,
                       neck, hyoid), "constrictor.middle");
            addDig(ell({0, 1.515f, 0.008f}, {0.024f, 0.012f, 0.022f}, st, ly,
                       neck, hyoid), "constrictor.inferior");
            addDig(sweep({{0, 1.505f, 0.010f}, {0.004f, 1.470f, 0.004f},
                          {0.002f, 1.445f, -0.004f}}, 0.011f, 0.009f, st, ly,
                         neck, hyoid, 0.0015f, 5), "esophagus.cervical");
            addDig(sweep({{0.002f, 1.445f, -0.004f},
                          {-0.004f, 1.380f, -0.016f},
                          {-0.006f, 1.310f, -0.020f},
                          {-0.004f, 1.250f, -0.015f}},
                         0.0105f, 0.0085f, st, ly, thorax, chest, 0.0015f, 7),
                   "esophagus.thoracic");
            addDig(sweep({{-0.004f, 1.250f, -0.015f},
                          {0.000f, 1.215f, -0.006f},
                          {0.012f, 1.192f, 0.014f},
                          {0.020f, 1.183f, 0.030f}},
                         0.010f, 0.008f, st, ly, abdomen, lumbar, 0.0018f, 5),
                   "esophagus.abdominal");
            // Physiological narrowings as eccentric subtractive notches.
            // The cut ellipsoids are offset to one side so they indent the
            // wall without transecting the oesophageal tube.
            addCut(ell({0.014f, 1.455f, 0.002f}, {0.0074f, 0.0040f, 0.0074f},
                       st, ly, neck, hyoid), "esophagus.cervical");
            addCut(ell({-0.004f, 1.385f, -0.003f}, {0.0074f, 0.0040f, 0.0074f},
                       st, ly, thorax, chest), "esophagus.thoracic");
            addCut(ell({-0.018f, 1.315f, -0.020f}, {0.0074f, 0.0040f, 0.0074f},
                       st, ly, thorax, chest), "esophagus.thoracic");
            addCut(ell({-0.003f, 1.245f, -0.003f}, {0.0074f, 0.0040f, 0.0074f},
                       st, ly, thorax, chest), "esophagus.thoracic");
            addDig(ell({0, 1.507f, 0.011f}, {0.014f, 0.008f, 0.011f}, st, ly,
                       neck, hyoid), "sphincter.upper_esophagus");
            addDig(ell({0.019f, 1.185f, 0.030f}, {0.015f, 0.009f, 0.013f}, st,
                       ly, abdomen, lumbar), "sphincter.lower_esophagus");
            addDig(cap({0.012f, 1.193f, 0.016f}, {0.023f, 1.181f, 0.032f},
                       0.009f, 0.008f, st, ly, abdomen, lumbar),
                   "ge.junction");
            addDig(ell({-0.003f, 1.244f, -0.013f}, {0.018f, 0.007f, 0.018f},
                       CharacterMaterialStyle::Fascia, ly, thorax, chest),
                   "hiatus.diaphragmatic");
            // Internal oesophageal mucosa/lumen contour in DigestiveMucosa.
            addDig(sweep({{0, 1.470f, 0.006f}, {0, 1.380f, -0.010f},
                          {0, 1.300f, -0.012f}, {0, 1.225f, -0.006f},
                          {0.012f, 1.195f, 0.014f}},
                         0.0065f, 0.0055f,
                         CharacterMaterialStyle::OralMucosa,
                         AnatomicalLayer::DigestiveMucosa, thorax, chest,
                         0.0012f, 7), "esophagus.thoracic");
        }

        // ── Stomach ─────────────────────────────────────────────────
        {
            const L ly = AnatomicalLayer::Stomach;
            const auto st = CharacterMaterialStyle::StomachWall;
            const auto muc = CharacterMaterialStyle::StomachMucosa;
            const L mly = AnatomicalLayer::DigestiveMucosa;
            const float f = dist;
            // The cardia bridges the GE junction to both the fundus and
            // gastric body; it was previously a small isolated ellipsoid.
            addDig(ell({0.028f, 1.173f, 0.026f}, {0.023f, 0.022f, 0.020f}, st,
                       ly, abdomen, lumbar), "stomach.cardia");
            addDig(ell({0.072f * f, 1.155f, 0.020f},
                       {0.038f * f, 0.032f * f, 0.033f * f}, st, ly, abdomen,
                       lumbar), "stomach.fundus");
            addCut(ell({0.072f * f, 1.155f, 0.020f},
                       {0.033f * f, 0.027f * f, 0.028f * f}, st, ly, abdomen,
                       lumbar), "stomach.fundus");
            addDig(ell({0.053f, 1.112f, 0.028f},
                       {0.034f * f, 0.048f * f, 0.030f * f}, st, ly, abdomen,
                       lumbar), "stomach.body");
            addCut(ell({0.053f, 1.112f, 0.028f},
                       {0.029f * f, 0.043f * f, 0.025f * f}, st, ly, abdomen,
                       lumbar), "stomach.body");
            addDig(ell({0.018f, 1.080f, 0.032f},
                       {0.025f * f, 0.021f * f, 0.023f * f}, st, ly, abdomen,
                       lumbar), "stomach.antrum");
            addCut(ell({0.018f, 1.080f, 0.032f},
                       {0.021f * f, 0.017f * f, 0.019f * f}, st, ly, abdomen,
                       lumbar), "stomach.antrum");
            addDig(cap({0.000f, 1.078f, 0.038f}, {-0.018f, 1.082f, 0.040f},
                       0.0095f, 0.0070f, st, ly, abdomen, lumbar),
                   "stomach.pyloric_canal");
            addDig(ell({-0.020f, 1.083f, 0.041f}, {0.011f, 0.011f, 0.011f},
                       st, ly, abdomen, lumbar), "stomach.pylorus");
            const glm::vec3 stomachBodyCenter(0.053f, 1.112f, 0.028f);
            const auto scaleGastric = [&](const glm::vec3& p) {
                return stomachBodyCenter + (p - stomachBodyCenter) * f;
            };
            // Curvatures stay anchored to the fixed cardia/pylorus while their
            // body-relative arcs follow gastric distension.
            addDig(sweep({{0.020f, 1.176f, 0.040f},
                          scaleGastric({0.028f, 1.130f, 0.052f}),
                          {-0.014f, 1.083f, 0.042f}},
                         0.0060f, 0.0050f, st, ly, abdomen, lumbar, 0.0018f, 5),
                   "curvature.lesser");
            addDig(sweep({{0.068f * f, 1.155f + 0.033f * f, 0.020f - 0.008f * f},
                          scaleGastric({0.108f, 1.140f, 0.015f}),
                          scaleGastric({0.098f, 1.086f, 0.020f}),
                          scaleGastric({0.045f, 1.060f, 0.028f}),
                          {-0.014f, 1.078f, 0.040f}},
                         0.0070f, 0.0060f, st, ly, abdomen, lumbar, 0.0020f, 7),
                   "curvature.greater");
            addDig(cap({-0.012f, 1.080f, 0.041f}, {-0.022f, 1.083f, 0.043f},
                       0.012f, 0.010f, st, ly, abdomen, lumbar),
                   "sphincter.pyloric");
            // Internal mucosal lining (hollow) and rugal ridges.
            addDig(ell({0.072f * f, 1.155f, 0.020f},
                       {0.0335f * f, 0.0275f * f, 0.0285f * f}, muc, mly,
                       abdomen, lumbar), "stomach.cavity");
            addCut(ell({0.072f * f, 1.155f, 0.020f},
                       {0.0300f * f, 0.0240f * f, 0.0250f * f}, muc, mly,
                       abdomen, lumbar), "stomach.cavity");
            addDig(ell({0.053f, 1.112f, 0.028f},
                       {0.0295f * f, 0.0435f * f, 0.0255f * f}, muc, mly,
                       abdomen, lumbar), "stomach.cavity");
            addCut(ell({0.053f, 1.112f, 0.028f},
                       {0.0260f * f, 0.0395f * f, 0.0215f * f}, muc, mly,
                       abdomen, lumbar), "stomach.cavity");
            const int rugaeCount = std::max(2, static_cast<int>(std::round(6.0f * lod)));
            for (int i = 0; i < rugaeCount; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) /
                                static_cast<float>(rugaeCount);
                // Rugae stay within the outer gastric wall at all scales.
                const glm::vec3 top = scaleGastric(
                    {0.035f + 0.040f * t, 1.143f - 0.006f * t,
                     0.041f - 0.006f * t});
                const glm::vec3 bot = scaleGastric(
                    {0.040f + 0.040f * t, 1.078f + 0.010f * t,
                     0.040f - 0.004f * t});
                addDig(cap(top, bot, 0.0030f, 0.0022f, muc, mly, abdomen,
                           lumbar, 0.0010f), "rugae.gastric");
            }
            addDig(ell(scaleGastric({0.028f, 1.095f, 0.050f}),
                       {0.008f, 0.005f, 0.007f}, muc, mly, abdomen, lumbar),
                   "incisure.angular");
        }

        // ── Small intestine (duodenum, jejunum, ileum) ─────────────
        const std::vector<glm::vec3> jejPath = {
            {0.030f, 1.085f, 0.008f}, {0.058f, 1.082f, 0.028f},
            {0.082f, 1.050f, 0.040f}, {0.062f, 1.020f, 0.042f},
            {0.034f, 1.004f, 0.036f}, {0.046f, 0.980f, 0.026f},
            {0.074f, 0.988f, 0.020f}};
        const std::vector<glm::vec3> ilePath = {
            {0.074f, 0.988f, 0.020f}, {0.046f, 0.966f, 0.030f},
            {0.012f, 0.984f, 0.040f}, {-0.010f, 1.008f, 0.040f},
            {-0.026f, 0.990f, 0.030f}, {-0.056f, 0.986f, 0.030f},
            {-0.072f, 0.990f, 0.032f}};
        {
            const L ly = AnatomicalLayer::SmallIntestine;
            const auto st = CharacterMaterialStyle::IntestinalWall;
            const auto muc = CharacterMaterialStyle::IntestinalMucosa;
            const L mly = AnatomicalLayer::DigestiveMucosa;
            addDig(sweep({{-0.022f, 1.085f, 0.044f}, {-0.040f, 1.092f, 0.028f}},
                         0.0115f, 0.0105f, st, ly, abdomen, lumbar, 0.0018f, 4),
                   "duodenum.superior");
            addDig(sweep({{-0.040f, 1.092f, 0.028f}, {-0.052f, 1.062f, 0.006f},
                          {-0.050f, 1.035f, 0.005f}},
                         0.0110f, 0.0100f, st, ly, abdomen, lumbar, 0.0018f, 5),
                   "duodenum.descending");
            addDig(sweep({{-0.050f, 1.035f, 0.005f}, {-0.016f, 1.040f, -0.002f},
                          {0.015f, 1.045f, 0.000f}},
                         0.0110f, 0.0100f, st, ly, abdomen, lumbar, 0.0018f, 5),
                   "duodenum.horizontal");
            addDig(sweep({{0.015f, 1.045f, 0.000f}, {0.026f, 1.065f, 0.004f},
                          {0.030f, 1.085f, 0.008f}},
                         0.0105f, 0.0095f, st, ly, abdomen, lumbar, 0.0018f, 4),
                   "duodenum.ascending");
            addDig(ell({0.030f, 1.085f, 0.008f}, {0.013f, 0.011f, 0.011f}, st,
                       ly, abdomen, lumbar), "flexure.duodenojejunal");
            addDig(sweep(jejPath, 0.0110f, 0.0095f, st, ly, abdomen, lumbar,
                         0.0018f, 10), "jejunum.loops");
            addDig(sweep(ilePath, 0.0100f, 0.0090f, st, ly, abdomen, lumbar,
                         0.0018f, 10), "ileum.loops");
            addDig(ell({-0.070f, 0.990f, 0.032f}, {0.013f, 0.012f, 0.012f},
                       st, ly, abdomen, lumbar), "junction.ileocecal");
            addDig(cap({-0.070f, 0.990f, 0.032f}, {-0.076f, 0.988f, 0.032f},
                       0.0090f, 0.0080f, st, ly, abdomen, lumbar),
                   "sphincter.ileocecal");
            // Internal mucosal tubes.
            addDig(sweep({{-0.022f, 1.085f, 0.044f}, {-0.040f, 1.092f, 0.028f}},
                         0.0080f, 0.0075f, muc, mly, abdomen, lumbar, 0.0012f, 4),
                   "duodenum.superior");
            addDig(sweep({{-0.040f, 1.092f, 0.028f}, {-0.052f, 1.062f, 0.006f},
                          {-0.050f, 1.035f, 0.005f}},
                         0.0078f, 0.0072f, muc, mly, abdomen, lumbar, 0.0012f, 5),
                   "duodenum.descending");
            addDig(sweep({{-0.050f, 1.035f, 0.005f}, {-0.016f, 1.040f, -0.002f},
                          {0.015f, 1.045f, 0.000f}},
                         0.0078f, 0.0072f, muc, mly, abdomen, lumbar, 0.0012f, 5),
                   "duodenum.horizontal");
            addDig(sweep({{0.015f, 1.045f, 0.000f}, {0.026f, 1.065f, 0.004f},
                          {0.030f, 1.085f, 0.008f}},
                         0.0074f, 0.0068f, muc, mly, abdomen, lumbar, 0.0012f, 4),
                   "duodenum.ascending");
            addDig(sweep(jejPath, 0.0078f, 0.0068f, muc, mly, abdomen, lumbar,
                         0.0012f, 10), "jejunum.loops");
            addDig(sweep(ilePath, 0.0072f, 0.0064f, muc, mly, abdomen, lumbar,
                         0.0012f, 10), "ileum.loops");
            addDig(ell({-0.070f, 0.990f, 0.032f}, {0.008f, 0.008f, 0.008f},
                       muc, mly, abdomen, lumbar), "junction.ileocecal");
            // Scalable mucosal detail: plicae, villi and microvilli.
            if (lod >= 0.5f) {
                const int folds = std::max(2, static_cast<int>(std::round(6.0f * lod)));
                for (int i = 0; i < folds; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(folds);
                    const glm::vec3 p = atPath(jejPath, 0.12f + 0.72f * t);
                    addDig(ell(p, {0.0090f, 0.0020f, 0.0085f}, muc, mly,
                               abdomen, lumbar), "plicae.circulares");
                }
                const int villi = std::max(3, static_cast<int>(std::round(12.0f * lod)));
                for (int i = 0; i < villi; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(villi);
                    const glm::vec3 p = atPath(ilePath, 0.10f + 0.78f * t);
                    const float off = (i % 2 == 0 ? 1.0f : -1.0f) * 0.0062f;
                    addDig(cap(p + glm::vec3(0, off, 0),
                               p + glm::vec3(0, off * 1.35f, 0.0015f),
                               0.0016f, 0.0010f, muc, mly, abdomen, lumbar,
                               0.0005f), "villi.intestinal");
                }
            }
            if (lod >= 0.75f) {
                const int micro = std::max(4, static_cast<int>(std::round(16.0f * lod)));
                for (int i = 0; i < micro; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(micro);
                    const glm::vec3 p = atPath(jejPath, 0.16f + 0.68f * t);
                    const float off = (i % 2 == 0 ? 1.0f : -1.0f) * 0.0085f;
                    addDig(cap(p + glm::vec3(0, off, 0),
                               p + glm::vec3(0.0008f, off * 1.16f, 0.0008f),
                               0.0008f, 0.0005f, muc, mly, abdomen, lumbar,
                               0.0003f), "microvilli.intestinal");
                }
            }
        }

        // ── Large intestine, appendix, rectum and anal canal ───────
        {
            const L ly = AnatomicalLayer::LargeIntestine;
            const auto st = CharacterMaterialStyle::IntestinalWall;
            const auto muc = CharacterMaterialStyle::IntestinalMucosa;
            const L mly = AnatomicalLayer::DigestiveMucosa;
            addDig(ell({-0.075f, 0.988f, 0.032f}, {0.028f, 0.026f, 0.025f}, st,
                       ly, abdomen, lumbar), "colon.cecum");
            addDig(sweep({{-0.070f, 0.968f, 0.030f}, {-0.058f, 0.952f, 0.022f},
                          {-0.048f, 0.945f, 0.012f}, {-0.044f, 0.947f, 0.006f}},
                         0.0045f, 0.0035f, st, ly, abdomen, lumbar, 0.0012f, 5),
                   "appendix");
            // Ascending/hepatic flexure remain inferior to the right liver
            // lobe; transverse colon runs below the greater curvature and
            // pancreatic body; the splenic flexure is higher and more
            // posterior than the hepatic flexure.
            const std::vector<glm::vec3> ascPath = {
                {-0.078f, 0.992f, 0.030f}, {-0.088f, 1.032f, 0.024f},
                {-0.090f, 1.058f, 0.020f}, {-0.088f, 1.072f, 0.022f}};
            addDig(sweep(ascPath, 0.0165f, 0.0145f, st, ly, abdomen, lumbar,
                         0.0018f, 7), "colon.ascending");
            addDig(ell({-0.088f, 1.072f, 0.022f}, {0.018f, 0.015f, 0.016f}, st,
                       ly, abdomen, lumbar), "flexure.hepatic");
            const std::vector<glm::vec3> transPath = {
                {-0.088f, 1.072f, 0.022f}, {-0.050f, 1.060f, 0.046f},
                {0.000f, 1.052f, 0.054f}, {0.050f, 1.056f, 0.048f},
                {0.090f, 1.068f, 0.032f}, {0.118f, 1.086f, 0.004f}};
            addDig(sweep(transPath, 0.0160f, 0.0140f, st, ly, abdomen, lumbar,
                         0.0018f, 11), "colon.transverse");
            addDig(ell({0.118f, 1.086f, 0.004f}, {0.017f, 0.014f, 0.015f}, st,
                       ly, abdomen, lumbar), "flexure.splenic");
            const std::vector<glm::vec3> descPath = {
                {0.115f, 1.080f, 0.006f}, {0.100f, 1.045f, 0.012f},
                {0.090f, 1.012f, 0.018f}, {0.078f, 0.990f, 0.022f}};
            addDig(sweep(descPath, 0.0155f, 0.0135f, st, ly, abdomen, lumbar,
                         0.0018f, 7), "colon.descending");
            const std::vector<glm::vec3> sigPath = {
                {0.078f, 0.990f, 0.022f}, {0.055f, 0.972f, 0.030f},
                {0.025f, 0.975f, 0.035f}, {0.005f, 0.962f, 0.025f},
                {-0.008f, 0.952f, 0.016f}, {-0.002f, 0.944f, 0.010f}};
            addDig(sweep(sigPath, 0.0145f, 0.0125f, st, ly, pelvisR, pelvis,
                         0.0018f, 8), "colon.sigmoid");
            addDig(sweep({{-0.002f, 0.944f, 0.010f}, {0.0f, 0.920f, 0.000f},
                          {0.0f, 0.892f, -0.006f}, {0.0f, 0.878f, -0.010f}},
                         0.0130f, 0.0110f, st, ly, pelvisR, pelvis, 0.0016f, 6),
                   "rectum");
            addDig(sweep({{0.0f, 0.878f, -0.010f}, {0.0f, 0.848f, -0.014f}},
                         0.0100f, 0.0090f, st, ly, pelvisR, pelvis, 0.0014f, 4),
                   "anal.canal");
            addDig(ell({0.0f, 0.870f, -0.011f}, {0.015f, 0.014f, 0.014f}, st,
                       ly, pelvisR, pelvis), "sphincter.anal_internal");
            addCut(ell({0.0f, 0.870f, -0.011f}, {0.009f, 0.008f, 0.008f}, st,
                       ly, pelvisR, pelvis), "sphincter.anal_internal");
            addDig(ell({0.0f, 0.860f, -0.013f}, {0.018f, 0.012f, 0.014f}, st,
                       ly, pelvisR, pelvis), "sphincter.anal_external");
            addCut(ell({0.0f, 0.860f, -0.013f}, {0.010f, 0.009f, 0.009f}, st,
                       ly, pelvisR, pelvis), "sphincter.anal_external");
            // Haustra sacculations along the colon.
            const auto addHaustra = [&](const std::vector<glm::vec3>& p,
                                        int count, CharacterRegion reg,
                                        CharacterBoneId bone, float rad) {
                for (int i = 0; i < count; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(count);
                    const glm::vec3 c = atPath(p, t);
                    addDig(ell(c + glm::vec3(0, 0, 0.006f),
                               {rad, rad * 0.85f, rad * 0.85f}, st, ly, reg,
                               bone), "haustra.colon");
                }
            };
            addHaustra(ascPath, 5, abdomen, lumbar, 0.0185f);
            addHaustra(transPath, 6, abdomen, lumbar, 0.0180f);
            addHaustra(descPath, 5, abdomen, lumbar, 0.0175f);
            addHaustra(sigPath, 4, pelvisR, pelvis, 0.0160f);
            // Taeniae coli bands.
            addDig(sweep(ascPath,
                         0.0030f, 0.0026f, st, ly, abdomen, lumbar, 0.0010f, 7),
                   "taenia.coli.anterior");
            addDig(sweep(transPath, 0.0030f, 0.0026f, st, ly, abdomen, lumbar,
                         0.0010f, 9), "taenia.coli.mesocolic");
            addDig(sweep(descPath, 0.0030f, 0.0026f, st, ly, abdomen, lumbar,
                         0.0010f, 7), "taenia.coli.omental");
            // Internal mucosal lining of colon segments.
            addDig(sweep(ascPath, 0.0115f, 0.0100f, muc, mly, abdomen, lumbar,
                         0.0012f, 7), "colon.ascending");
            addDig(sweep(transPath, 0.0110f, 0.0095f, muc, mly, abdomen, lumbar,
                         0.0012f, 9), "colon.transverse");
            addDig(sweep(descPath, 0.0108f, 0.0092f, muc, mly, abdomen, lumbar,
                         0.0012f, 7), "colon.descending");
            addDig(sweep(sigPath, 0.0100f, 0.0088f, muc, mly, pelvisR, pelvis,
                         0.0012f, 8), "colon.sigmoid");
            addDig(sweep({{-0.002f, 0.944f, 0.010f}, {0.0f, 0.920f, 0.000f},
                          {0.0f, 0.892f, -0.006f}, {0.0f, 0.878f, -0.010f}},
                         0.0090f, 0.0080f, muc, mly, pelvisR, pelvis, 0.0010f, 6),
                   "rectum");
            addDig(sweep({{0.0f, 0.878f, -0.010f}, {0.0f, 0.848f, -0.014f}},
                         0.0068f, 0.0060f, muc, mly, pelvisR, pelvis, 0.0010f, 4),
                   "anal.canal");
        }

        // ── Liver and biliary tree ─────────────────────────────────
        {
            const L ly = AnatomicalLayer::Liver;
            const auto st = CharacterMaterialStyle::Liver;
            const auto bt = CharacterMaterialStyle::BiliaryTree;
            const L bly = AnatomicalLayer::BiliaryTree;
            const L mly = AnatomicalLayer::DigestiveMucosa;
            addDig(ell({-0.060f, 1.135f, 0.020f}, {0.075f, 0.052f, 0.065f}, st,
                       ly, abdomen, lumbar, glm::angleAxis(glm::radians(-6.0f),
                                                           glm::vec3(0, 0, 1))),
                   "liver.right_lobe");
            addDig(ell({0.010f, 1.140f, 0.032f}, {0.050f, 0.032f, 0.044f}, st,
                       ly, abdomen, lumbar, glm::angleAxis(glm::radians(8.0f),
                                                           glm::vec3(0, 0, 1))),
                   "liver.left_lobe");
            addDig(ell({-0.010f, 1.130f, -0.025f}, {0.028f, 0.034f, 0.022f}, st,
                       ly, abdomen, lumbar), "liver.caudate_lobe");
            addDig(ell({-0.020f, 1.095f, 0.040f}, {0.030f, 0.026f, 0.028f}, st,
                       ly, abdomen, lumbar), "liver.quadrate_lobe");
            addDig(ell({-0.055f, 1.185f, 0.015f}, {0.078f, 0.012f, 0.065f}, st,
                       ly, abdomen, lumbar), "liver.diaphragmatic_surface");
            addDig(ell({-0.055f, 1.085f, 0.005f}, {0.070f, 0.008f, 0.055f}, st,
                       ly, abdomen, lumbar), "liver.visceral_surface");
            addDig(ell({-0.025f, 1.115f, -0.005f}, {0.020f, 0.010f, 0.018f}, st,
                       ly, abdomen, lumbar), "liver.porta_hepatis");
            if (lod >= 0.75f) {
                const int lobules = std::max(3, static_cast<int>(std::round(6.0f * lod)));
                for (int i = 0; i < lobules; ++i) {
                    const float fx = static_cast<float>(i % 3) - 1.0f;
                    const float fy = static_cast<float>(i / 3);
                    addDig(ell({-0.060f + 0.024f * fx, 1.120f + 0.018f * fy,
                                0.070f}, {0.006f, 0.0055f, 0.005f}, st, mly,
                               abdomen, lumbar), "lobule.hepatic");
                }
            }
            // Gallbladder hollow fundus/body/neck.
            addDig(ell({-0.041f, 1.091f, 0.056f}, {0.014f, 0.012f, 0.014f}, bt,
                       bly, abdomen, lumbar), "gallbladder.fundus");
            addCut(ell({-0.041f, 1.091f, 0.056f}, {0.010f, 0.008f, 0.010f}, bt,
                       bly, abdomen, lumbar), "gallbladder.fundus");
            addDig(ell({-0.035f, 1.098f, 0.040f}, {0.015f, 0.014f, 0.016f}, bt,
                       bly, abdomen, lumbar), "gallbladder.body");
            addCut(ell({-0.035f, 1.098f, 0.040f}, {0.010f, 0.009f, 0.011f}, bt,
                       bly, abdomen, lumbar), "gallbladder.body");
            addDig(cap({-0.031f, 1.100f, 0.031f}, {-0.026f, 1.103f, 0.024f},
                       0.006f, 0.004f, bt, bly, abdomen, lumbar),
                   "gallbladder.neck");
            addDig(sweep({{-0.026f, 1.103f, 0.024f}, {-0.020f, 1.092f, 0.016f},
                          {-0.018f, 1.085f, 0.008f}, {-0.020f, 1.080f, 0.004f}},
                         0.0028f, 0.0024f, bt, bly, abdomen, lumbar, 0.0012f, 5),
                   "duct.cystic");
            addDig(sweep({{-0.050f, 1.116f, 0.012f}, {-0.030f, 1.110f, 0.009f},
                          {-0.020f, 1.108f, 0.006f}},
                         0.0030f, 0.0026f, bt, bly, abdomen, lumbar, 0.0012f, 4),
                   "duct.hepatic_right");
            addDig(sweep({{-0.005f, 1.125f, 0.015f}, {-0.015f, 1.113f, 0.009f},
                          {-0.020f, 1.108f, 0.006f}},
                         0.0028f, 0.0024f, bt, bly, abdomen, lumbar, 0.0012f, 4),
                   "duct.hepatic_left");
            addDig(sweep({{-0.020f, 1.108f, 0.006f}, {-0.020f, 1.096f, 0.006f},
                          {-0.020f, 1.084f, 0.004f}},
                         0.0032f, 0.0028f, bt, bly, abdomen, lumbar, 0.0012f, 4),
                   "duct.common_hepatic");
            addDig(sweep({{-0.020f, 1.084f, 0.004f}, {-0.028f, 1.066f, 0.000f},
                          {-0.038f, 1.052f, 0.004f}, {-0.046f, 1.042f, 0.006f}},
                         0.0032f, 0.0026f, bt, bly, abdomen, lumbar, 0.0012f, 5),
                   "duct.common_bile");
            addDig(ell({-0.048f, 1.041f, 0.006f}, {0.0050f, 0.0040f, 0.0040f},
                       bt, bly, abdomen, lumbar), "ampulla.hepatopancreatic");
            // Internal biliary lining/lumen contours.
            addDig(sweep({{-0.020f, 1.084f, 0.004f}, {-0.028f, 1.066f, 0.000f},
                          {-0.038f, 1.052f, 0.004f}, {-0.046f, 1.042f, 0.006f}},
                         0.0018f, 0.0015f, bt, mly, abdomen, lumbar, 0.0008f, 5),
                   "duct.common_bile");
            addDig(sweep({{-0.026f, 1.103f, 0.024f}, {-0.020f, 1.092f, 0.016f},
                          {-0.018f, 1.085f, 0.008f}, {-0.020f, 1.080f, 0.004f}},
                         0.0016f, 0.0013f, bt, mly, abdomen, lumbar, 0.0008f, 5),
                   "duct.cystic");
        }

        // ── Pancreas and ducts ─────────────────────────────────────
        {
            const L ly = AnatomicalLayer::Pancreas;
            const auto st = CharacterMaterialStyle::Pancreas;
            addDig(ell({-0.035f, 1.062f, 0.004f}, {0.020f, 0.026f, 0.018f}, st,
                       ly, abdomen, lumbar), "pancreas.head");
            addDig(cap({-0.032f, 1.050f, 0.000f}, {-0.020f, 1.042f, -0.002f},
                       0.010f, 0.007f, st, ly, abdomen, lumbar),
                   "pancreas.uncinate");
            addDig(ell({-0.005f, 1.075f, 0.000f}, {0.014f, 0.020f, 0.015f}, st,
                       ly, abdomen, lumbar), "pancreas.neck");
            addDig(ell({0.030f, 1.084f, 0.006f}, {0.038f, 0.016f, 0.016f}, st,
                       ly, abdomen, lumbar), "pancreas.body");
            addDig(ell({0.080f, 1.088f, 0.010f}, {0.025f, 0.012f, 0.013f}, st,
                       ly, abdomen, lumbar), "pancreas.tail");
            addDig(sweep({{0.090f, 1.088f, 0.008f}, {0.050f, 1.086f, 0.004f},
                          {0.010f, 1.078f, 0.000f}, {-0.025f, 1.064f, 0.002f},
                          {-0.048f, 1.042f, 0.006f}},
                         0.0028f, 0.0022f, st, ly, abdomen, lumbar, 0.0010f, 7),
                   "duct.pancreatic_main");
            // Accessory duct (Santorini) branches from the head/neck and
            // opens at the minor duodenal papilla, superior to the ampulla.
            addDig(sweep({{-0.026f, 1.062f, 0.002f}, {-0.036f, 1.066f, 0.006f},
                          {-0.045f, 1.071f, 0.013f}},
                         0.0022f, 0.0018f, st, ly, abdomen, lumbar, 0.0010f, 4),
                   "duct.pancreatic_accessory");
            // Internal pancreatic duct lumen and optional acinar detail.
            const L mly = AnatomicalLayer::DigestiveMucosa;
            addDig(sweep({{0.090f, 1.088f, 0.008f}, {0.050f, 1.086f, 0.004f},
                          {0.010f, 1.078f, 0.000f}, {-0.025f, 1.064f, 0.002f},
                          {-0.048f, 1.042f, 0.006f}},
                         0.0016f, 0.0012f, st, mly, abdomen, lumbar, 0.0008f, 7),
                   "duct.pancreatic_main");
            addDig(sweep({{-0.026f, 1.062f, 0.002f}, {-0.036f, 1.066f, 0.006f},
                          {-0.045f, 1.071f, 0.013f}},
                         0.0013f, 0.0010f, st, mly, abdomen, lumbar, 0.0006f, 4),
                   "duct.pancreatic_accessory");
            if (lod >= 0.75f) {
                const int acini = std::max(3, static_cast<int>(std::round(4.0f * lod)));
                for (int i = 0; i < acini; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(acini);
                    const glm::vec3 p = atPath(
                        {{-0.030f, 1.064f, 0.002f}, {0.010f, 1.082f, 0.002f},
                         {0.050f, 1.086f, 0.006f}, {0.082f, 1.088f, 0.010f}}, t);
                    addDig(ell(p + glm::vec3(0, 0.008f, 0), {0.004f, 0.005f, 0.004f},
                               st, mly, abdomen, lumbar), "pancreas.body");
                }
            }
        }

        // ── Peritoneum, mesenteries, omenta and spaces ────────────
        {
            const L ly = AnatomicalLayer::PeritoneumMesentery;
            const L ply = AnatomicalLayer::PeritoneumParietal;
            const auto pm = CharacterMaterialStyle::Fascia;
            const auto fat = CharacterMaterialStyle::VisceralFat;
            addDig(ell({0.0f, 1.050f, 0.012f}, {0.105f, 0.080f, 0.075f}, pm, ply,
                       abdomen, lumbar), "peritoneum.parietal");
            addCut(ell({0.0f, 1.050f, 0.012f}, {0.101f, 0.076f, 0.071f}, pm, ply,
                       abdomen, lumbar), "peritoneum.parietal");
            addDig(ell({-0.055f, 1.145f, 0.031f}, {0.072f, 0.048f, 0.062f}, pm,
                       ply, abdomen, lumbar), "peritoneum.visceral");
            addDig(ell({0.0f, 1.010f, 0.045f}, {0.075f, 0.052f, 0.008f}, fat, ly,
                       abdomen, lumbar, glm::angleAxis(glm::radians(-8.0f),
                                                        glm::vec3(1, 0, 0))),
                   "omentum.greater");
            for (int i = 0; i < 4; ++i) {
                const float x = -0.045f + 0.030f * i;
                addDig(ell({x, 1.002f + 0.004f * (i % 2), 0.050f},
                           {0.020f, 0.018f, 0.006f}, fat, ly, abdomen, lumbar),
                       "omentum.greater");
            }
            addDig(sweep({{-0.020f, 1.118f, 0.016f}, {0.000f, 1.130f, 0.030f},
                          {0.020f, 1.140f, 0.044f}},
                         0.015f, 0.0020f, pm, ly, abdomen, lumbar, 0.0012f, 5),
                   "ligament.hepatogastric");
            addDig(sweep({{-0.020f, 1.118f, 0.016f}, {-0.008f, 1.125f, 0.018f},
                          {0.020f, 1.140f, 0.044f}},
                         0.017f, 0.0020f, pm, ly, abdomen, lumbar, 0.0012f, 5),
                   "omentum.lesser");
            addDig(sweep({{-0.022f, 1.112f, 0.014f}, {-0.020f, 1.100f, 0.022f},
                          {-0.020f, 1.090f, 0.032f}},
                         0.009f, 0.0020f, pm, ly, abdomen, lumbar, 0.0012f, 4),
                   "ligament.hepatoduodenal");
            addDig(ell({0.0f, 1.038f, 0.010f}, {0.082f, 0.066f, 0.0055f}, pm, ly,
                       abdomen, lumbar), "mesentery.proper");
            for (int i = 0; i < 3; ++i)
                addDig(ell({-0.040f + 0.040f * i, 1.030f, 0.014f},
                           {0.020f, 0.030f, 0.0035f}, fat, ly, abdomen, lumbar),
                       "mesentery.proper");
            // Use an exact rounded-slab SDF (conservative 1-Lipschitz)
            // rather than a thin flat ellipsoid, whose first-order
            // approximation has steep far-field gradients.
            addDig(boxPrimitive({0.010f, 1.060f, 0.024f},
                                {0.105f, 0.028f, 0.0045f}, 0.0042f, pm, ly,
                                abdomen, lumbar,
                                glm::angleAxis(glm::radians(-58.0f),
                                               glm::vec3(1, 0, 0))),
                   "mesocolon.transverse");
            addDig(ell({0.040f, 0.972f, 0.021f}, {0.048f, 0.026f, 0.0050f}, pm,
                       ly, pelvisR, pelvis), "mesocolon.sigmoid");
            addDig(ell({-0.060f, 0.955f, 0.020f}, {0.012f, 0.016f, 0.0050f}, pm,
                       ly, abdomen, lumbar), "mesoappendix");
            addDig(sweep({{-0.006f, 1.130f, 0.066f}, {0.0f, 1.165f, 0.052f},
                          {0.0f, 1.184f, 0.032f}},
                         0.012f, 0.0020f, pm, ly, abdomen, lumbar, 0.0012f, 5),
                   "ligament.falciform");
            addDig(ell({0.0f, 1.056f, -0.002f}, {0.030f, 0.030f, 0.0065f}, pm,
                       ly, abdomen, lumbar,
                       glm::angleAxis(glm::radians(28.0f), glm::vec3(1, 0, 0))),
                   "mesentery.root");
            // Appendices epiploicae fat tags along colon.
            const glm::vec3 tags[] = {
                {-0.108f, 1.030f, 0.028f}, {-0.106f, 1.062f, 0.024f},
                {-0.050f, 1.070f, 0.058f}, {0.050f, 1.066f, 0.058f},
                {0.112f, 1.060f, 0.026f}, {0.098f, 1.014f, 0.030f}};
            for (const glm::vec3& p : tags)
                addDig(ell(p, {0.008f, 0.006f, 0.006f}, fat, ly, abdomen,
                           lumbar), "epiploic.appendages");
        }

        // ── Deterministic illustrative digestive flow markers ─────
        {
            const L ly = AnatomicalLayer::DigestiveFlow;
            const auto st = CharacterMaterialStyle::FlowMarker;
            const auto stage = [&](bool enabled, float a, float b) {
                return enabled ? std::clamp((flowPhase - a) / (b - a), 0.0f, 1.0f)
                               : -1.0f;
            };
            const float oralT = stage(dg.oralStageEnabled, 0.00f, 0.12f);
            const float esoT = stage(dg.esophagealStageEnabled, 0.12f, 0.25f);
            const float gastT = stage(dg.gastricStageEnabled, 0.25f, 0.50f);
            const float intT = stage(dg.intestinalStageEnabled, 0.50f, 0.78f);
            const float colT = stage(dg.colonicStageEnabled, 0.78f, 1.00f);
            if (oralT >= 0.0f) {
                const glm::vec3 p = atPath(
                    {{0.0f, 1.551f, 0.060f}, {0.0f, 1.548f, 0.048f},
                     {0.0f, 1.541f, 0.030f}}, oralT);
                addDig(ell(p, {0.006f, 0.004f, 0.006f}, st, ly, mouth, mand),
                       "flow.oral_bolus");
            }
            if (esoT >= 0.0f) {
                const glm::vec3 p = atPath(
                    {{0.0f, 1.505f, 0.010f}, {0.004f, 1.445f, -0.004f},
                     {-0.004f, 1.360f, -0.016f}, {-0.004f, 1.250f, -0.015f},
                     {0.012f, 1.192f, 0.016f}}, esoT);
                addDig(cap(p + glm::vec3(0, 0.004f, 0), p - glm::vec3(0, 0.004f, 0),
                           0.0045f, 0.0045f, st, ly, thorax, chest, 0.0010f),
                       "flow.esophageal_bolus");
            }
            if (gastT >= 0.0f) {
                const float ang = gastT * 2.0f * kPi;
                const glm::vec3 p(0.055f + 0.022f * std::cos(ang) * dist,
                                  1.112f + 0.025f * std::sin(ang) * dist,
                                  0.032f);
                addDig(ell(p, {0.006f, 0.005f, 0.006f}, st, ly, abdomen,
                           lumbar), "flow.gastric_chyme");
            }
            if (intT >= 0.0f) {
                const glm::vec3 p = intT < 0.5f
                    ? atPath(jejPath, intT * 2.0f)
                    : atPath(ilePath, (intT - 0.5f) * 2.0f);
                addDig(ell(p, {0.0055f, 0.0050f, 0.0055f}, st, ly, abdomen,
                           lumbar), "flow.intestinal_chyme");
            }
            if (colT >= 0.0f) {
                const glm::vec3 p = colT < 0.25f
                    ? atPath({{-0.078f, 0.992f, 0.030f}, {-0.088f, 1.032f, 0.024f},
                              {-0.088f, 1.072f, 0.022f}}, colT * 4.0f)
                    : (colT < 0.55f
                           ? atPath({{-0.088f, 1.072f, 0.022f},
                                     {-0.050f, 1.060f, 0.046f},
                                     {0.000f, 1.052f, 0.054f},
                                     {0.050f, 1.056f, 0.048f},
                                     {0.090f, 1.068f, 0.032f},
                                     {0.118f, 1.086f, 0.004f}},
                                    (colT - 0.25f) / 0.30f)
                           : (colT < 0.80f
                                  ? atPath({{0.118f, 1.086f, 0.004f},
                                            {0.100f, 1.045f, 0.012f},
                                            {0.078f, 0.990f, 0.022f}},
                                           (colT - 0.55f) / 0.25f)
                                  : atPath({{0.078f, 0.990f, 0.022f},
                                            {0.025f, 0.975f, 0.035f},
                                            {0.0f, 0.930f, 0.000f},
                                            {0.0f, 0.860f, -0.012f}},
                                           (colT - 0.80f) / 0.20f)));
                addDig(ell(p, {0.0065f, 0.0055f, 0.006f}, st, ly, abdomen,
                           lumbar), "flow.colonic_contents");
            }
            if (dg.biliaryStageEnabled) {
                const float bt = wrap(flowPhase * 2.0f + 0.15f);
                const glm::vec3 bile = atPath(
                    {{-0.041f, 1.091f, 0.056f}, {-0.031f, 1.100f, 0.030f},
                     {-0.020f, 1.090f, 0.012f}, {-0.020f, 1.084f, 0.004f},
                     {-0.030f, 1.064f, 0.000f}, {-0.048f, 1.041f, 0.006f}},
                    bt);
                addDig(cap(bile + glm::vec3(0, 0.0035f, 0),
                           bile - glm::vec3(0, 0.0035f, 0), 0.0030f, 0.0030f, st,
                           ly, abdomen, lumbar, 0.0008f), "flow.bile");
                const float pt = wrap(flowPhase * 1.7f + 0.45f);
                const glm::vec3 panc = atPath(
                    {{0.090f, 1.088f, 0.008f}, {0.050f, 1.086f, 0.004f},
                     {0.010f, 1.078f, 0.000f}, {-0.025f, 1.064f, 0.002f},
                     {-0.048f, 1.042f, 0.006f}}, pt);
                addDig(cap(panc + glm::vec3(0, 0.0030f, 0),
                           panc - glm::vec3(0, 0.0030f, 0), 0.0028f, 0.0028f, st,
                           ly, abdomen, lumbar, 0.0008f), "flow.pancreatic");
            }
            if (dg.intestinalStageEnabled) {
                for (int i = 0; i < 3; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) / 3.0f;
                    const glm::vec3 p = atPath(ilePath, 0.18f + 0.64f * t) +
                        glm::vec3(0.0f, 0.0045f * std::sin(flowPhase * 2.0f * kPi +
                                                           static_cast<float>(i)),
                                  0.0045f);
                    addDig(ell(p, {0.0032f, 0.0032f, 0.0032f}, st, ly, abdomen,
                               lumbar), "flow.absorption");
                }
            }
        }
    }

    void addRuntimeSkinPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        runtimePrimitives.push_back(p);
    }

    void addRuntimeDermisPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        runtimePrimitives.push_back(p);
    }

    void addRuntimeFatPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        runtimePrimitives.push_back(p);
    }

    void addRuntimeCardiopulmonaryPrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        runtimePrimitives.push_back(p);
    }

    void addRuntimeDigestivePrimitive(const CharacterPrimitive& p) {
        if (!includes(p.region)) return;
        runtimePrimitives.push_back(p);
    }

    void buildStaticSkinLayer() {
        const BodyProportions& prop = profile.proportions;
        const FatDistribution& fat = profile.fat;
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const float torsoF = profile.morphology.torsoVolume;
        const float limbF = profile.morphology.limbVolume;
        const float shoulderF = profile.morphology.shoulderFactor();
        const float tPelvis = fat.silhouetteOffset(CharacterRegion::Pelvis, false);
        const float tAbd = fat.silhouetteOffset(CharacterRegion::Abdomen, false);
        const float tThorax = fat.silhouetteOffset(CharacterRegion::Thorax, false);
        const float tNeck = fat.silhouetteOffset(CharacterRegion::Neck, false);
        const float visceral = fat.visceralExpansion();
        const glm::vec3 upNormal(0.0f, 0.0f, 1.0f);
        const auto smooth = [](float e0, float e1, float x) {
            const float t = clamp01((x - e0) / std::max(e1 - e0, 1.0e-5f));
            return t * t * (3.0f - 2.0f * t);
        };
        const auto st = [&](const glm::vec3& position, float width,
                            float thickness, const glm::vec3& normal) {
            CharacterSweepSample sample;
            sample.position = position;
            sample.radii = glm::vec2(std::max(width, 0.002f),
                                     std::max(thickness, 0.002f));
            sample.normal = normal;
            return sample;
        };
        const auto addRuntimeSweep = [&](std::vector<CharacterSweepSample> samples,
                                         CharacterMaterialStyle style,
                                         AnatomicalLayer layer,
                                         CharacterRegion region,
                                         CharacterBoneId bone, float blend,
                                         float power = 2.0f,
                                         float capScale = 1.0f,
                                         bool dermis = false) {
            if (layer == AnatomicalLayer::SkinEpidermis) {
                // Task 13 epidermal strata layers (nested solid layer shells
                // for layer-isolated inspection; outer epidermis remains the
                // complete surface).
                const double basal = static_cast<double>(
                    profile.skin.stratumThicknessMm(region, 0u));
                const double spin = basal +
                    profile.skin.stratumThicknessMm(region, 1u);
                const double gran = spin +
                    profile.skin.stratumThicknessMm(region, 2u);
                const double luc = gran +
                    profile.skin.stratumThicknessMm(region, 3u);
                const double total = std::max(0.00002,
                    luc + profile.skin.stratumThicknessMm(region, 4u));
                const auto addStratum = [&](AnatomicalLayer strataLayer,
                                            float insetMeters) {
                    std::vector<CharacterSweepSample> layerSamples = samples;
                    for (CharacterSweepSample& sample : layerSamples) {
                        sample.radii.x = std::max(sample.radii.x - insetMeters, 0.0015f);
                        sample.radii.y = std::max(sample.radii.y - insetMeters, 0.0015f);
                    }
                    CharacterPrimitive stratum = sweptTubePrimitive(
                        std::move(layerSamples),
                        CharacterMaterialStyle::SkinEpidermis, strataLayer,
                        region, bone, blend, power, capScale);
                    stratum.surfaceGroup =
                        CharacterSurfaceGroupId::kEpidermisStrata;
                    addRuntimeSkinPrimitive(stratum);
                };
                const float thicknessM =
                    static_cast<float>(total) * 0.001f;
                addStratum(AnatomicalLayer::EpidermisCorneum,
                           thicknessM * 0.04f);
                addStratum(AnatomicalLayer::EpidermisGranulosum,
                           thicknessM * 0.26f);
                addStratum(AnatomicalLayer::EpidermisSpinosum,
                           thicknessM * 0.38f);
                addStratum(AnatomicalLayer::EpidermisBasale,
                           thicknessM * 0.62f);
                const bool thickSkin = region == CharacterRegion::LeftHand ||
                    region == CharacterRegion::RightHand ||
                    region == CharacterRegion::LeftFoot ||
                    region == CharacterRegion::RightFoot ||
                    region == CharacterRegion::LeftFootToes ||
                    region == CharacterRegion::RightFootToes;
                if (thickSkin && profile.skin.stratumThicknessMm(region, 3u) > 0.0f)
                    addStratum(AnatomicalLayer::EpidermisLucidum,
                               thicknessM * 0.20f);
            }
            if (dermis && layer == AnatomicalLayer::SkinEpidermis) {
                // Dermis shell nested directly under the epidermis with the
                // anatomically scaled epidermal inset. It shares the region
                // bone/pose path and its own kSkinDermis connectivity domain.
                const float inset = std::clamp(
                    profile.skin.epidermisThicknessMm, 0.5f, 2.8f) * 0.0012f *
                    profile.skin.regionThicknessScale(region);
                std::vector<CharacterSweepSample> dermisSamples = samples;
                for (CharacterSweepSample& sample : dermisSamples) {
                    sample.radii.x = std::max(sample.radii.x - inset, 0.0020f);
                    sample.radii.y = std::max(sample.radii.y - inset, 0.0020f);
                }
                CharacterPrimitive dermisPrim = sweptTubePrimitive(
                    std::move(dermisSamples),
                    CharacterMaterialStyle::SkinDermis,
                    AnatomicalLayer::SkinDermis, region, bone, blend, power,
                    capScale);
                dermisPrim.surfaceGroup = CharacterSurfaceGroupId::kSkinDermis;
                addRuntimeDermisPrimitive(dermisPrim);
                // Papillary and reticular dermis sublayers.
                const float papInset = inset * 0.72f;
                std::vector<CharacterSweepSample> papSamples = samples;
                for (CharacterSweepSample& sample : papSamples) {
                    sample.radii.x = std::max(sample.radii.x - papInset, 0.0018f);
                    sample.radii.y = std::max(sample.radii.y - papInset, 0.0018f);
                }
                CharacterPrimitive papPrim = sweptTubePrimitive(
                    std::move(papSamples), CharacterMaterialStyle::SkinDermis,
                    AnatomicalLayer::SkinDermisPapillary, region, bone, blend,
                    power, capScale);
                papPrim.surfaceGroup =
                    CharacterSurfaceGroupId::kDermisPapillary;
                addRuntimeDermisPrimitive(papPrim);
                std::vector<CharacterSweepSample> retSamples = samples;
                for (CharacterSweepSample& sample : retSamples) {
                    sample.radii.x = std::max(
                        sample.radii.x - inset * 1.08f, 0.0016f);
                    sample.radii.y = std::max(
                        sample.radii.y - inset * 1.08f, 0.0016f);
                }
                CharacterPrimitive retPrim = sweptTubePrimitive(
                    std::move(retSamples), CharacterMaterialStyle::SkinDermis,
                    AnatomicalLayer::SkinDermisReticular, region, bone, blend,
                    power, capScale);
                retPrim.surfaceGroup =
                    CharacterSurfaceGroupId::kDermisReticular;
                addRuntimeDermisPrimitive(retPrim);
            }
            addRuntimeSkinPrimitive(sweptTubePrimitive(
                std::move(samples), style, layer, region, bone, blend, power,
                capScale));
        };

        // ── Coherent torso loft ────────────────────────────────────────
        // Shared anthropometric cross-sections from perineum to neck base.
        // Pelvis/abdomen/thorax primitives sample the same station function
        // and overlap by 3-5 cm with matched profiles so the rest silhouette
        // is one continuous surface while spine/chest/pelvis bones still
        // articulate their regions independently.
        struct TorsoStation {
            float y;
            float halfWidth;
            float halfDepth;
            float zCenter;
        };
        const TorsoStation baseStations[] = {
            {0.805f, 0.118f, 0.078f, -0.004f},
            {0.840f, 0.148f, 0.091f, -0.002f},
            {0.875f, 0.166f, 0.101f,  0.000f},
            {0.905f, 0.171f, 0.104f,  0.002f},
            {0.945f, 0.169f, 0.101f,  0.002f},
            {0.985f, 0.162f, 0.098f,  0.002f},
            {1.025f, 0.148f, 0.093f,  0.003f},
            {1.065f, 0.137f, 0.090f,  0.004f},
            {1.105f, 0.135f, 0.090f,  0.006f},
            {1.150f, 0.139f, 0.094f,  0.006f},
            {1.200f, 0.141f, 0.099f,  0.006f},
            {1.250f, 0.147f, 0.104f,  0.006f},
            {1.300f, 0.152f, 0.109f,  0.006f},
            {1.345f, 0.153f, 0.108f,  0.006f},
            {1.385f, 0.153f, 0.099f,  0.004f},
            {1.415f, 0.147f, 0.086f,  0.000f},
            {1.442f, 0.118f, 0.072f, -0.003f},
            {1.465f, 0.084f, 0.060f, -0.004f},
            {1.485f, 0.066f, 0.054f, -0.004f},
        };
        const auto torsoWidthRatio = [&](float y) {
            const float hipR = prop.hipWidth / 0.32f;
            const float waistR = prop.waistWidth / 0.27f;
            const float chestR = prop.chestWidth / 0.30f;
            if (y <= 0.96f) return hipR;
            if (y <= 1.16f)
                return glm::mix(hipR, waistR, smooth(0.96f, 1.04f, y));
            if (y <= 1.30f)
                return glm::mix(waistR, chestR, smooth(1.16f, 1.30f, y));
            return chestR;
        };
        const auto torsoDepthRatio = [&](float y) {
            const float hipR = prop.hipDepth / 0.22f;
            const float waistR = prop.waistDepth / 0.19f;
            const float chestR = prop.chestDepth / 0.21f;
            if (y <= 0.96f) return hipR;
            if (y <= 1.16f)
                return glm::mix(hipR, waistR, smooth(0.96f, 1.04f, y));
            if (y <= 1.30f)
                return glm::mix(waistR, chestR, smooth(1.16f, 1.30f, y));
            return chestR;
        };
        const auto torsoFatAt = [&](float y) {
            if (y <= 0.98f) return tPelvis;
            const float wAbd = smooth(0.98f, 1.05f, y);
            const float wThorax = smooth(1.24f, 1.31f, y);
            return glm::mix(glm::mix(tPelvis, tAbd, wAbd), tThorax, wThorax);
        };
        const auto torsoStation = [&](const TorsoStation& base,
                                      bool abdomenRegion) {
            const float wRatio = torsoWidthRatio(base.y);
            const float dRatio = torsoDepthRatio(base.y);
            const float fatOff = torsoFatAt(base.y);
            float hw = (base.halfWidth * wRatio * torsoF) * 0.965f +
                       fatOff * 0.72f;
            float hd = (base.halfDepth * dRatio * torsoF) * 0.955f +
                       fatOff * 0.62f;
            float zc = base.zCenter;
            if (abdomenRegion) {
                const float belly = smooth(0.97f, 1.08f, base.y) *
                    (1.0f - smooth(1.18f, 1.29f, base.y));
                hw += visceral * 0.18f * belly;
                hd += visceral * 0.48f * belly;
                zc += visceral * 0.10f * belly;
            }
            if (shoulderF != 1.0f && base.y > 1.28f) {
                const float sh = smooth(1.28f, 1.40f, base.y) *
                    (1.0f - smooth(1.43f, 1.47f, base.y));
                hw *= 1.0f + (shoulderF - 1.0f) * 0.30f * sh;
            }
            return st({0.0f, base.y, zc}, hw, hd, upNormal);
        };
        const auto addTorsoRegion = [&](size_t first, size_t last,
                                        CharacterRegion region,
                                        CharacterBoneId bone, float blend) {
            std::vector<CharacterSweepSample> samples;
            samples.reserve(last - first + 1);
            for (size_t i = first; i <= last; ++i)
                samples.push_back(torsoStation(
                    baseStations[i], region == CharacterRegion::Abdomen));
            addRuntimeSweep(std::move(samples), epi,
                            AnatomicalLayer::SkinEpidermis, region, bone,
                            blend, 2.35f, 1.0f, true);
        };
        constexpr size_t kTorsoCount =
            sizeof(baseStations) / sizeof(baseStations[0]);
        (void)kTorsoCount;
        addTorsoRegion(0, 6, CharacterRegion::Pelvis,
                       CharacterBoneId::Pelvis, 0.024f);
        addTorsoRegion(5, 13, CharacterRegion::Abdomen,
                       CharacterBoneId::Spine, 0.026f);
        addTorsoRegion(12, 18, CharacterRegion::Thorax,
                       CharacterBoneId::Chest, 0.026f);

        // ── Neck ───────────────────────────────────────────────────────
        {
            std::vector<CharacterSweepSample> neck;
            const float baseW = 0.063f + tNeck * 0.48f;
            const float baseD = 0.060f + tNeck * 0.44f;
            neck.push_back(st({0.0f, 1.405f, -0.004f}, baseW, baseD, upNormal));
            neck.push_back(st({0.0f, 1.442f, -0.001f},
                              (0.055f + tNeck * 0.42f) * (0.96f + 0.04f * shoulderF),
                              (0.053f + tNeck * 0.40f), upNormal));
            neck.push_back(st({0.0f, 1.482f, 0.002f},
                              0.050f + tNeck * 0.36f, 0.049f + tNeck * 0.36f,
                              upNormal));
            neck.push_back(st({0.0f, 1.525f, 0.004f},
                              0.048f + tNeck * 0.32f, 0.050f + tNeck * 0.34f,
                              upNormal));
            neck.push_back(st({0.0f, 1.565f, 0.004f},
                              0.053f + tNeck * 0.28f, 0.056f + tNeck * 0.30f,
                              upNormal));
            neck.push_back(st({0.0f, 1.600f, 0.002f},
                              0.060f + tNeck * 0.24f, 0.062f + tNeck * 0.26f,
                              upNormal));
            addRuntimeSweep(std::move(neck), epi,
                            AnatomicalLayer::SkinEpidermis,
                            CharacterRegion::Neck, CharacterBoneId::Neck,
                            0.026f, 2.15f, 1.0f, true);
        }

        // ── Limbs: matched anatomical lofts along the calibrated skeleton ──
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const float heightOff = prop.shoulderHeightOffsetForSide(left);
            const float muscleScale = std::sqrt(prop.muscleVolumeForSide(left));
            const float mf = (0.89f + 0.11f * muscleScale) * limbF;
            const CharacterBoneId bShoulder = left ? CharacterBoneId::LeftShoulder
                                                   : CharacterBoneId::RightShoulder;
            const CharacterBoneId bElbow = left ? CharacterBoneId::LeftElbow
                                                : CharacterBoneId::RightElbow;
            const CharacterBoneId bHip = left ? CharacterBoneId::LeftHip
                                              : CharacterBoneId::RightHip;
            const CharacterBoneId bKnee = left ? CharacterBoneId::LeftKnee
                                               : CharacterBoneId::RightKnee;
            const CharacterRegion regUpper = left ? CharacterRegion::LeftUpperArm
                                                  : CharacterRegion::RightUpperArm;
            const CharacterRegion regFore = left ? CharacterRegion::LeftForearm
                                                 : CharacterRegion::RightForearm;
            const CharacterRegion regThigh = left ? CharacterRegion::LeftThigh
                                                  : CharacterRegion::RightThigh;
            const CharacterRegion regCalf = left ? CharacterRegion::LeftLowerLeg
                                                 : CharacterRegion::RightLowerLeg;
            const float tUpper = fat.sideThickness(regUpper, left);
            const float tFore = fat.sideThickness(regFore, left);
            const float tThigh = fat.sideThickness(regThigh, left);
            const float tCalf = fat.sideThickness(regCalf, left);
            const glm::vec3 shoulder = runtimeRestPos(bShoulder) +
                glm::vec3(0.0f, heightOff, 0.0f);
            const glm::vec3 elbow = runtimeRestPos(bElbow) +
                glm::vec3(0.0f, heightOff, 0.0f);
            const glm::vec3 wrist = runtimeRestPos(left ? CharacterBoneId::LeftWrist
                                                        : CharacterBoneId::RightWrist) +
                glm::vec3(0.0f, heightOff, 0.0f);
            const glm::vec3 hip = runtimeRestPos(bHip);
            const glm::vec3 knee = runtimeRestPos(bKnee);
            const glm::vec3 ankle = runtimeRestPos(left ? CharacterBoneId::LeftAnkle
                                                        : CharacterBoneId::RightAnkle);

            // Shoulder / upper arm: deltoid slope -> biceps/triceps -> elbow.
            {
                struct Station { float y, dx, w, d; };
                const Station armStations[] = {
                    {shoulder.y + 0.010f,  0.004f, 0.030f, 0.036f},
                    {shoulder.y - 0.012f,  0.008f, 0.035f, 0.042f},
                    {shoulder.y - 0.036f,  0.008f, 0.039f, 0.045f},
                    {shoulder.y - 0.064f,  0.006f, 0.041f, 0.046f},
                    {shoulder.y - 0.096f,  0.003f, 0.040f, 0.046f},
                    {shoulder.y - 0.155f,  0.001f, 0.041f, 0.047f},
                    {shoulder.y - 0.228f, -0.004f, 0.036f, 0.040f},
                    {elbow.y + 0.045f,   -0.007f, 0.033f, 0.036f},
                    {elbow.y + 0.008f,   -0.007f, 0.031f, 0.034f},
                };
                std::vector<CharacterSweepSample> arm;
                for (const Station& a : armStations) {
                    const float fatW = tUpper * 0.72f * (0.55f + 0.45f * mf);
                    const float fatD = tUpper * 0.68f * (0.55f + 0.45f * mf);
                    arm.push_back(st({shoulder.x + s * a.dx,
                                      a.y, 0.001f},
                                     (a.w + fatW) * mf,
                                     (a.d + fatD) * mf, upNormal));
                }
                addRuntimeSweep(std::move(arm), epi,
                                AnatomicalLayer::SkinEpidermis, regUpper,
                                bShoulder, 0.030f, 2.05f, 1.0f, true);
            }
            // Forearm: olecranon/brachioradialis -> flexor-extensor belly ->
            // tapered wrist.
            {
                struct Station { float y, dx, w, d; };
                const Station foreStations[] = {
                    {elbow.y + 0.020f, -0.007f, 0.031f, 0.034f},
                    {elbow.y - 0.018f, -0.005f, 0.036f, 0.038f},
                    {elbow.y - 0.075f, -0.004f, 0.038f, 0.040f},
                    {elbow.y - 0.130f, -0.005f, 0.034f, 0.037f},
                    {elbow.y - 0.190f, -0.007f, 0.028f, 0.031f},
                    {wrist.y + 0.045f, -0.008f, 0.024f, 0.026f},
                    {wrist.y + 0.004f, -0.008f, 0.026f, 0.025f},
                };
                std::vector<CharacterSweepSample> fore;
                for (const Station& a : foreStations) {
                    fore.push_back(st({shoulder.x + s * a.dx, a.y, 0.001f},
                                      (a.w + tFore * 0.65f) * mf,
                                      (a.d + tFore * 0.60f) * mf,
                                      upNormal));
                }
                addRuntimeSweep(std::move(fore), epi,
                                AnatomicalLayer::SkinEpidermis, regFore,
                                bElbow, 0.024f, 2.02f, 1.0f, true);
            }
            // Thigh: glute/hip transition -> quadriceps/hamstrings -> knee.
            {
                struct Station { float y, x, w, d; };
                const float thighBase = std::abs(hip.x) / 0.085f;
                const Station thighStations[] = {
                    {hip.y + 0.056f, 0.086f * thighBase, 0.080f, 0.086f},
                    {hip.y + 0.015f, 0.085f * thighBase, 0.083f, 0.089f},
                    {hip.y - 0.050f, 0.084f * thighBase, 0.080f, 0.086f},
                    {hip.y - 0.120f, 0.083f * thighBase, 0.077f, 0.082f},
                    {hip.y - 0.200f, 0.082f * thighBase, 0.076f, 0.083f},
                    {hip.y - 0.290f, 0.081f * thighBase, 0.068f, 0.073f},
                    {hip.y - 0.370f, 0.082f * thighBase, 0.058f, 0.062f},
                    {knee.y + 0.015f, 0.083f * thighBase, 0.050f, 0.053f},
                };
                std::vector<CharacterSweepSample> thigh;
                for (const Station& a : thighStations) {
                    thigh.push_back(st({s * a.x, a.y, 0.002f},
                                       (a.w + tThigh * 0.72f) * mf,
                                       (a.d + tThigh * 0.68f) * mf,
                                       upNormal));
                }
                addRuntimeSweep(std::move(thigh), epi,
                                AnatomicalLayer::SkinEpidermis, regThigh,
                                bHip, 0.032f, 2.12f, 1.0f, true);
            }
            // Lower leg: knee -> gastrocnemius/soleus -> Achilles/ankle.
            {
                struct Station { float y, x, w, d; };
                const float legBase = std::abs(knee.x) / 0.085f;
                const Station calfStations[] = {
                    {knee.y + 0.025f, 0.084f * legBase, 0.049f, 0.052f},
                    {knee.y - 0.025f, 0.084f * legBase, 0.045f, 0.049f},
                    {knee.y - 0.085f, 0.084f * legBase, 0.050f, 0.057f},
                    {knee.y - 0.145f, 0.084f * legBase, 0.054f, 0.060f},
                    {knee.y - 0.205f, 0.085f * legBase, 0.049f, 0.055f},
                    {knee.y - 0.270f, 0.085f * legBase, 0.040f, 0.046f},
                    {knee.y - 0.330f, 0.085f * legBase, 0.032f, 0.038f},
                    {ankle.y + 0.050f, 0.085f * legBase, 0.028f, 0.033f},
                    {ankle.y + 0.010f, 0.085f * legBase, 0.030f, 0.035f},
                };
                std::vector<CharacterSweepSample> calf;
                for (const Station& a : calfStations) {
                    calf.push_back(st({s * a.x, a.y, -0.002f},
                                      (a.w + tCalf * 0.68f) * mf,
                                      (a.d + tCalf * 0.64f) * mf,
                                      upNormal));
                }
                addRuntimeSweep(std::move(calf), epi,
                                AnatomicalLayer::SkinEpidermis, regCalf,
                                bKnee, 0.026f, 2.08f, 1.0f, true);
            }
        }
    }

    // Evaluate the shared calibrated torso silhouette (front/back/side) for
    // surface-anatomy placement. Mirrors buildStaticSkinLayer's base table.
    void torsoSurfaceAt(float y, float& frontZ, float& backZ,
                        float& sideX) const {
        const BodyProportions& prop = profile.proportions;
        const FatDistribution& fat = profile.fat;
        const float torsoF = profile.morphology.torsoVolume;
        const float shoulderF = profile.morphology.shoulderFactor();
        const float tPelvis = fat.silhouetteOffset(CharacterRegion::Pelvis, false);
        const float tAbd = fat.silhouetteOffset(CharacterRegion::Abdomen, false);
        const float tThorax = fat.silhouetteOffset(CharacterRegion::Thorax, false);
        const float visceral = fat.visceralExpansion();
        struct Base { float y, hw, hd, z; };
        const Base table[] = {
            {0.805f, 0.118f, 0.078f, -0.004f},
            {0.840f, 0.148f, 0.091f, -0.002f},
            {0.875f, 0.166f, 0.101f,  0.000f},
            {0.905f, 0.171f, 0.104f,  0.002f},
            {0.945f, 0.169f, 0.101f,  0.002f},
            {0.985f, 0.162f, 0.098f,  0.002f},
            {1.025f, 0.148f, 0.093f,  0.003f},
            {1.065f, 0.137f, 0.090f,  0.004f},
            {1.105f, 0.135f, 0.090f,  0.006f},
            {1.150f, 0.139f, 0.094f,  0.006f},
            {1.200f, 0.141f, 0.099f,  0.006f},
            {1.250f, 0.147f, 0.104f,  0.006f},
            {1.300f, 0.152f, 0.109f,  0.006f},
            {1.345f, 0.153f, 0.108f,  0.006f},
            {1.385f, 0.153f, 0.099f,  0.004f},
            {1.415f, 0.147f, 0.086f,  0.000f},
            {1.442f, 0.118f, 0.072f, -0.003f},
            {1.465f, 0.084f, 0.060f, -0.004f},
            {1.485f, 0.066f, 0.054f, -0.004f},
        };
        const size_t n = sizeof(table) / sizeof(table[0]);
        const float yc = std::clamp(y, table[0].y, table[n - 1].y);
        size_t i = 0;
        while (i + 2 < n && yc > table[i + 1].y) ++i;
        const float f = std::clamp((yc - table[i].y) /
            std::max(table[i + 1].y - table[i].y, 1.0e-5f), 0.0f, 1.0f);
        const float hw0 = glm::mix(table[i].hw, table[i + 1].hw, f);
        const float hd0 = glm::mix(table[i].hd, table[i + 1].hd, f);
        const float zc0 = glm::mix(table[i].z, table[i + 1].z, f);
        const auto smooth = [](float e0, float e1, float x) {
            const float t = clamp01((x - e0) / std::max(e1 - e0, 1.0e-5f));
            return t * t * (3.0f - 2.0f * t);
        };
        const float hipR = prop.hipWidth / 0.32f;
        const float waistR = prop.waistWidth / 0.27f;
        const float chestR = prop.chestWidth / 0.30f;
        const float hipD = prop.hipDepth / 0.22f;
        const float waistD = prop.waistDepth / 0.19f;
        const float chestD = prop.chestDepth / 0.21f;
        float wRatio = hipR, dRatio = hipD;
        if (yc > 0.96f) {
            if (yc < 1.16f) {
                const float t = smooth(0.96f, 1.04f, yc);
                wRatio = glm::mix(hipR, waistR, t);
                dRatio = glm::mix(hipD, waistD, t);
            } else {
                const float t = smooth(1.16f, 1.30f, yc);
                wRatio = glm::mix(waistR, chestR, t);
                dRatio = glm::mix(waistD, chestD, t);
            }
        }
        float fatOff = tPelvis;
        if (yc > 0.98f) {
            const float wAbd = smooth(0.98f, 1.05f, yc);
            const float wThorax = smooth(1.24f, 1.31f, yc);
            fatOff = glm::mix(glm::mix(tPelvis, tAbd, wAbd), tThorax, wThorax);
        }
        float hw = (hw0 * wRatio * torsoF) * 0.965f + fatOff * 0.72f;
        float hd = (hd0 * dRatio * torsoF) * 0.955f + fatOff * 0.62f;
        float zc = zc0;
        const float belly = smooth(0.97f, 1.08f, yc) *
                            (1.0f - smooth(1.18f, 1.29f, yc));
        hw += visceral * 0.18f * belly;
        hd += visceral * 0.48f * belly;
        zc += visceral * 0.10f * belly;
        if (shoulderF != 1.0f && yc > 1.28f) {
            const float sh = smooth(1.28f, 1.40f, yc) *
                             (1.0f - smooth(1.43f, 1.47f, yc));
            hw *= 1.0f + (shoulderF - 1.0f) * 0.30f * sh;
        }
        sideX = hw;
        frontZ = zc + hd;
        backZ = zc - hd;
    }

    CharacterBoneId boneAtHelper(bool left, CharacterBoneId leftBone) const {
        return left ? leftBone : mirrorBone(leftBone);
    }

    // ── Integrated facial anatomy: continuous cranium/face mask, conformal
    // eyes/iris/pupil/cornea, curved eyelids, continuous nose, integrated
    // ears, lips, teeth/gums/tongue. No duplicate nose/lip/ear blobs. ─────
    void buildStaticFacialLayer() {
        const FacialParameters& face = profile.face;
        const float asym = face.asymmetry;
        const float faceF = profile.morphology.faceFactor();
        const float widthScale = std::clamp(face.faceWidth, 0.80f, 1.25f);
        const float heightScale = std::clamp(face.faceHeight, 0.88f, 1.15f);
        const FacialLandmarks lm = FacialLandmarks::derive(face, faceF);
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const CharacterMaterialStyle lipStyle =
            CharacterMaterialStyle::LipVermilion;
        const CharacterMaterialStyle cart = CharacterMaterialStyle::Cartilage;
        const CharacterBoneId skull = CharacterBoneId::Skull;
        const CharacterBoneId mandible = CharacterBoneId::Mandible;
        const glm::quat id(1.0f, 0.0f, 0.0f, 0.0f);
        const auto add = [&](const CharacterPrimitive& p) {
            addRuntimeSkinPrimitive(p);
        };
        const auto addSweep = [&](std::vector<CharacterSweepSample> samples,
                                  CharacterMaterialStyle style,
                                  AnatomicalLayer layer,
                                  CharacterRegion region,
                                  CharacterBoneId bone, float blend,
                                  float power = 2.0f, float capScale = 1.0f,
                                  uint32_t surfaceGroup = 0u) {
            CharacterPrimitive p = sweptTubePrimitive(
                std::move(samples), style, layer, region, bone, blend, power,
                capScale);
            if (surfaceGroup != 0u) p.surfaceGroup = surfaceGroup;
            add(p);
        };
        const auto addGrouped = [&](CharacterPrimitive p,
                                    uint32_t surfaceGroup) {
            p.surfaceGroup = surfaceGroup;
            add(p);
        };
        const auto addCut = [&](CharacterPrimitive p) {
            p.subtractive = true;
            p.layer = AnatomicalLayer::SkinEpidermis;
            p.style = CharacterMaterialStyle::SkinEpidermis;
            p.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
            add(p);
        };
        const auto st = [&](const glm::vec3& pos, float w, float d,
                            const glm::vec3& normal) {
            CharacterSweepSample sample;
            sample.position = pos;
            sample.radii = glm::vec2(std::max(w, 0.0008f),
                                     std::max(d, 0.0008f));
            sample.normal = normal;
            return sample;
        };
        const auto fineSt = [](const glm::vec3& pos, float w, float d,
                               const glm::vec3& normal) {
            CharacterSweepSample sample;
            sample.position = pos;
            sample.radii = glm::vec2(std::max(w, 0.000005f),
                                     std::max(d, 0.000005f));
            sample.normal = normal;
            return sample;
        };
        const auto action = [&](FacialAction a) {
            return clamp01(face.facialAction(a));
        };
        const auto mx = [](std::initializer_list<float> values) {
            float v = 0.0f;
            for (float x : values) v = std::max(v, x);
            return clamp01(v);
        };
        // Legacy muscle-group mirrors are only used as geometry fallbacks
        // when no structured action is active; otherwise mirrored legacy
        // weights (e.g. shared frontalis) would leak unilateral actions to
        // the contralateral side.
        const bool actionDriven = face.hasActiveFacialActions();
        const auto legacy = [&](float value) {
            return actionDriven ? 0.0f : value;
        };

        // Effective expression coefficients combine the structured action
        // controls with the backwards-compatible muscle-group fields.
        const float browRaiseL = mx({action(FacialAction::BrowRaiseLeft),
            action(FacialAction::InnerBrowRaiseLeft),
            action(FacialAction::OuterBrowRaiseLeft), 0.55f * legacy(face.frontalis)});
        const float browRaiseR = mx({action(FacialAction::BrowRaiseRight),
            action(FacialAction::InnerBrowRaiseRight),
            action(FacialAction::OuterBrowRaiseRight), 0.55f * legacy(face.frontalis)});
        const float innerBrowRaiseL = mx({action(FacialAction::InnerBrowRaiseLeft),
            0.45f * legacy(face.frontalis)});
        const float innerBrowRaiseR = mx({action(FacialAction::InnerBrowRaiseRight),
            0.45f * legacy(face.frontalis)});
        const float outerBrowRaiseL = mx({action(FacialAction::OuterBrowRaiseLeft),
            0.35f * legacy(face.frontalis)});
        const float outerBrowRaiseR = mx({action(FacialAction::OuterBrowRaiseRight),
            0.35f * legacy(face.frontalis)});
        const float browLowerL = mx({action(FacialAction::BrowLowerLeft),
            0.65f * action(FacialAction::BrowFurrow), 0.25f * legacy(face.orbicularisOculi),
            0.20f * legacy(face.masseter)});
        const float browLowerR = mx({action(FacialAction::BrowLowerRight),
            0.65f * action(FacialAction::BrowFurrow), 0.25f * legacy(face.orbicularisOculi),
            0.20f * legacy(face.masseter)});
        const float browFurrow = mx({action(FacialAction::BrowFurrow),
            0.35f * action(FacialAction::BrowLowerLeft),
            0.35f * action(FacialAction::BrowLowerRight),
            0.15f * legacy(face.orbicularisOculi)});
        const float nostrilFlareL = mx({action(FacialAction::NostrilFlareLeft),
            0.35f * legacy(face.nasalis)});
        const float nostrilFlareR = mx({action(FacialAction::NostrilFlareRight),
            0.35f * legacy(face.nasalis)});
        const float nasalCompression = mx({action(FacialAction::NasalCompression),
            0.22f * legacy(face.nasalis)});
        const float noseWrinkle = mx({action(FacialAction::NoseWrinkle),
            0.35f * legacy(face.nasalis), 0.25f * action(FacialAction::UpperLipRaise)});
        const float jawOpenAmount = mx({face.effectiveMouthOpen(),
            action(FacialAction::JawOpen)});
        const float jawClench = mx({action(FacialAction::JawClose),
            action(FacialAction::JawTension), legacy(face.masseter),
            0.4f * action(FacialAction::Chew)});
        const float jawTension = mx({action(FacialAction::JawTension),
            0.8f * legacy(face.masseter), 0.5f * action(FacialAction::Chew)});
        const float smileL = mx({action(FacialAction::SmileLeft),
            action(FacialAction::LipCornerRaiseLeft), legacy(face.zygomaticusMajor),
            0.60f * legacy(face.zygomaticusMinor), 0.50f * legacy(face.risorius)});
        const float smileR = mx({action(FacialAction::SmileRight),
            action(FacialAction::LipCornerRaiseRight), legacy(face.zygomaticusMajor),
            0.60f * legacy(face.zygomaticusMinor), 0.50f * legacy(face.risorius)});
        const float cornerDepressL = mx({action(FacialAction::LipCornerDepressLeft),
            0.80f * action(FacialAction::Frown), 0.9f * legacy(face.depressorAnguliOris),
            0.25f * legacy(face.platysma)});
        const float cornerDepressR = mx({action(FacialAction::LipCornerDepressRight),
            0.80f * action(FacialAction::Frown), 0.9f * legacy(face.depressorAnguliOris),
            0.25f * legacy(face.platysma)});
        const float cheekRaiseL = mx({action(FacialAction::CheekRaiseLeft),
            0.65f * action(FacialAction::SmileLeft), 0.35f * smileL,
            0.35f * action(FacialAction::SquintLeft)});
        const float cheekRaiseR = mx({action(FacialAction::CheekRaiseRight),
            0.65f * action(FacialAction::SmileRight), 0.35f * smileR,
            0.35f * action(FacialAction::SquintRight)});
        const float mouthWiden = mx({action(FacialAction::MouthWiden),
            0.45f * legacy(face.risorius)});
        const float lipProtrude = mx({action(FacialAction::LipProtrude),
            0.40f * legacy(face.orbicularisOris)});
        const float lipRound = mx({action(FacialAction::LipRound),
            0.55f * legacy(face.orbicularisOris)});
        const float lipCompress = mx({action(FacialAction::LipCompress),
            0.70f * legacy(face.orbicularisOris), 0.20f * jawTension});
        const float speechLipContact = clamp01(face.speechLipContact);
        const float speechLabiodental = clamp01(face.speechLabiodental);
        const float speechTongueHeight = clamp01(face.speechTongueHeight);
        const float speechTongueTip = clamp01(face.speechTongueTip);
        const float speechTongueRetract = clamp01(face.speechTongueRetract);
        const float speechTongueExtension = clamp01(face.speechTongueExtension);
        const float speechTeethVisible = clamp01(face.speechTeethVisible);
        const float upperLipRaise = mx({action(FacialAction::UpperLipRaise),
            0.25f * noseWrinkle, 0.20f * legacy(face.zygomaticusMinor),
            0.30f * speechTeethVisible, 0.18f * speechLabiodental});
        const float lowerLipDepress = mx({action(FacialAction::LowerLipDepress),
            0.22f * legacy(face.depressorAnguliOris), 0.15f * cornerDepressL,
            0.15f * cornerDepressR, 0.22f * speechTeethVisible});
        const float chinTension = mx({action(FacialAction::ChinTension),
            0.25f * action(FacialAction::Frown), legacy(face.mentalis)});
        const float mentalisTension = mx({action(FacialAction::MentalisContraction),
            legacy(face.mentalis), 0.40f * chinTension});
        const float platysmaTension = mx({action(FacialAction::PlatysmaActivation),
            legacy(face.platysma)});

        // ── Integrated cranium and facial mask ─────────────────────────
        // Calibrated 1.75 m head landmarks: vertex ~1.75, eyes ~1.634,
        // nose tip ~1.596, mouth ~1.568, chin ~1.528.
        add(ellipsoidPrimitive(
            {0.0f, lm.vertex.y - 0.079f * heightScale, -0.008f},
            {0.074f * widthScale, 0.079f * heightScale, 0.084f * faceF}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Head, skull, id,
            0.020f));
        add(ellipsoidPrimitive(
            {0.0f, 1.684f, 0.022f},
            {0.059f * widthScale * faceF, 0.036f * heightScale,
             0.052f * faceF}, epi, AnatomicalLayer::SkinEpidermis,
            CharacterRegion::Face, skull, id, 0.022f));
        add(ellipsoidPrimitive(
            {0.0f, 1.618f, 0.028f},
            {0.056f * widthScale + face.jawWidth * 0.005f,
             0.054f * heightScale, 0.047f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, skull, id,
            0.022f));
        // Upper alveolar/muzzle volume carries the mouth surface forward
        // smoothly from the cheeks to the lips.
        add(ellipsoidPrimitive(
            {0.0f, 1.578f, 0.037f},
            {0.036f * widthScale, 0.030f * heightScale, 0.036f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Mouth, skull, id,
            0.020f));
        const float jawHalf = (0.047f + face.jawWidth * 0.013f) * widthScale;
        add(ellipsoidPrimitive(
            {0.0f, 1.560f, 0.022f},
            {jawHalf * 0.92f, 0.043f, 0.045f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, mandible,
            id, 0.020f));
        add(ellipsoidPrimitive(
            {0.0f, 1.531f - (face.chinHeight - 0.5f) * 0.007f +
                 0.0010f * mentalisTension,
             0.044f + face.chinProjection * 0.008f +
                 0.0010f * mentalisTension},
            {0.025f * widthScale + face.jawWidth * 0.004f +
                 (face.chinWidth - 0.5f) * 0.006f,
             0.017f * heightScale + 0.0008f * mentalisTension,
             0.018f + face.chinProjection * 0.003f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, mandible,
            id, 0.021f));
        // Submental/nape connection into the neck.
        add(ellipsoidPrimitive(
            {0.0f, 1.606f, -0.040f}, {0.053f, 0.048f, 0.046f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Head, skull, id,
            0.020f));
        add(ellipsoidPrimitive(
            {0.0f, 1.548f, 0.016f}, {0.040f, 0.030f, 0.040f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, mandible,
            id, 0.024f));
        add(ellipsoidPrimitive(
            {0.0f, 1.524f, 0.030f}, {0.035f, 0.025f, 0.035f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, mandible,
            id, 0.022f));

        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const float sideAsym = 1.0f + s * asym * 0.10f;
            const float cheekRaise = left ? cheekRaiseL : cheekRaiseR;
            const float smile = left ? smileL : smileR;
            const float masseterTone = std::clamp(jawClench + jawTension, 0.0f, 1.0f);
            const float cheekFull =
                (0.019f + face.cheekFullness * 0.007f +
                 face.buccalFat * 0.006f + profile.fat.facialBuccal * 0.008f +
                 0.0014f * cheekRaise) * faceF;
            const float malar =
                (0.015f + face.cheekboneProminence * 0.008f +
                 face.malarFat * 0.005f + 0.0012f * cheekRaise) * faceF;
            const glm::vec3 che = left ? lm.cheekCenterLeft
                                       : lm.cheekCenterRight;
            const glm::vec3 zygo = left ? lm.zygomaticProminenceLeft
                                        : lm.zygomaticProminenceRight;
            const glm::vec3 temple = left ? lm.templeLeft : lm.templeRight;
            // Temple plane and parotid/masseter fullness.
            add(ellipsoidPrimitive(
                {s * 0.052f * sideAsym * widthScale,
                 temple.y - 0.020f * heightScale, 0.016f},
                {0.016f * faceF, 0.030f * heightScale, 0.035f * faceF}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, skull,
                id, 0.018f));
            // Zygomatic/malar prominence blending broadly into the cheek;
            // cheek raise and smile translate/lift the malar pad.
            add(ellipsoidPrimitive(
                {s * (0.040f + face.cheekboneProminence * 0.003f) * sideAsym *
                     widthScale + s * 0.0008f * smile,
                 zygo.y + 0.0014f * cheekRaise,
                 0.044f + 0.0018f * cheekRaise},
                {malar * 1.10f, 0.026f * heightScale, 0.027f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, skull,
                id, 0.022f));
            add(ellipsoidPrimitive(
                {s * 0.034f * sideAsym * widthScale + s * 0.0010f * smile,
                 che.y - 0.002f * heightScale + 0.0015f * cheekRaise,
                 0.046f + 0.0020f * cheekRaise},
                {cheekFull * sideAsym * 0.85f,
                 0.028f * heightScale, 0.026f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, skull,
                id, 0.022f));
            // Mandibular angle / jawline; jaw clench adds masseter volume.
            add(ellipsoidPrimitive(
                {s * jawHalf * 0.86f * sideAsym,
                 1.578f - 0.0010f * platysmaTension,
                 0.020f + 0.0006f * jawTension},
                {0.014f + 0.0012f * masseterTone,
                 0.024f + 0.0010f * masseterTone,
                 0.026f + 0.0010f * jawTension}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face,
                mandible, id, 0.018f));
            // Supraorbital brow shelf frames the recessed eye socket.
            add(ellipsoidPrimitive(
                {s * 0.031f * sideAsym * widthScale, 1.656f, 0.052f},
                {0.025f * widthScale, 0.009f, 0.018f}, epi,
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, skull,
                id, 0.016f));
            // Zygomatic arch bridge toward the temple.
            add(capsulePrimitive(
                {s * 0.041f * widthScale, 1.621f, 0.048f},
                {s * 0.060f * widthScale, 1.632f, 0.018f},
                0.008f, 0.0065f, epi, AnatomicalLayer::SkinEpidermis,
                CharacterRegion::Face, skull, 0.014f));
        }
        // Nasal root / glabella plane.
        add(ellipsoidPrimitive(
            {0.0f, 1.650f, 0.058f}, {0.013f, 0.021f, 0.019f}, epi,
            AnatomicalLayer::SkinEpidermis, CharacterRegion::Face, skull, id,
            0.016f));

        // ── Eyes, wrapped eyelids, brows ───────────────────────────────
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const CharacterRegion eyeRegion =
                left ? CharacterRegion::LeftEye : CharacterRegion::RightEye;
            const glm::vec3 orbital = left ? lm.orbitalCenterLeft
                                           : lm.orbitalCenterRight;
            const float eyeX = orbital.x;
            const float eyeY = orbital.y;
            const float eyeZ = orbital.z;
            const float R = lm.eyeRadius;
            const glm::vec3 eyeCenter(eyeX, eyeY, eyeZ);
            const glm::vec3 gaze = glm::normalize(face.gazeDirection());
            const glm::quat gazeRot = glm::normalize(glm::rotation(
                glm::vec3(0.0f, 0.0f, 1.0f), gaze));
            const float irisR = R * (0.36f + face.irisSize * 0.20f);
            const float pupilR = irisR * (0.30f + face.pupilSize * 0.25f);
            // Orbital soft tissue bed behind the globe.
            add(ellipsoidPrimitive(
                {eyeX, eyeY, eyeZ - R * 0.75f},
                {R * 1.28f, R * 1.10f, R * 1.08f}, epi,
                AnatomicalLayer::SkinEpidermis, eyeRegion, skull, id, 0.006f));
            add(spherePrimitive(
                eyeCenter, R, CharacterMaterialStyle::EyeSclera,
                AnatomicalLayer::Eye, eyeRegion, skull, 0.0f));
            // Clean conformal iris/pupil caps: each ellipsoid is fitted so its
            // rim intersects the parent surface (globe for the iris, iris
            // for the pupil) instead of floating in front or crossing the
            // sphere at a grazing angle. That keeps the visible zero surface
            // crisp without opaque cornea shells z-fighting over the iris.
            const float irisProtrude = 0.00010f;
            const float irisOuter = 1.18f;
            const float irisA = irisR * irisOuter;
            const float irisS = std::sqrt(std::max(0.0f,
                1.0f - 1.0f / (irisOuter * irisOuter)));
            const float irisSag = R - std::sqrt(std::max(
                R * R - irisR * irisR, 0.0f));
            const float irisH = (irisProtrude + irisSag) /
                                std::max(1.0f - irisS, 0.05f);
            const float irisCenterOffset = R + irisProtrude - irisH;
            add(ellipsoidPrimitive(
                eyeCenter + gaze * irisCenterOffset,
                {irisA, irisA, irisH}, CharacterMaterialStyle::EyeIris,
                AnatomicalLayer::Eye, eyeRegion, skull, gazeRot, 0.0f));
            const float irisEffectiveR = std::max(
                (irisA * irisA) / std::max(irisH, 1.0e-4f), 0.005f);
            const float pupilProtrude = 0.00008f;
            const float pupilOuter = 1.25f;
            const float pupilA = pupilR * pupilOuter;
            const float pupilS = std::sqrt(std::max(0.0f,
                1.0f - 1.0f / (pupilOuter * pupilOuter)));
            const float pupilSag = irisEffectiveR - std::sqrt(std::max(
                irisEffectiveR * irisEffectiveR - pupilR * pupilR, 0.0f));
            const float pupilH = (pupilProtrude + pupilSag) /
                                 std::max(1.0f - pupilS, 0.05f);
            const float pupilCenterOffset =
                R + irisProtrude + pupilProtrude - pupilH;
            add(ellipsoidPrimitive(
                eyeCenter + gaze * pupilCenterOffset,
                {pupilA, pupilA, pupilH}, CharacterMaterialStyle::EyePupil,
                AnatomicalLayer::Eye, eyeRegion, skull, gazeRot, 0.0f));

            const float open = left ? face.effectiveLeftEyelidOpen()
                                    : face.effectiveRightEyelidOpen();
            const float foldProm = std::clamp(face.eyelidFoldProminence, 0.0f, 1.0f);
            const float marginDef = std::clamp(face.eyelidMarginDefinition, 0.0f, 1.0f);
            const float tearAppear = std::clamp(face.tearlineAppearance, 0.0f, 1.0f);
            const float marginScale = 0.74f + 0.52f * marginDef;
            const float foldFactor = 0.55f + 0.90f * foldProm;
            const float tearScale = 0.55f + 0.90f * tearAppear;
            const float upperHeight = R * 0.44f;
            const float lowerHeight = R * 0.34f;
            const float cornerTilt = 0.00065f;
            // u = -1 is the medial canthus on both eyes (marginX uses s*u),
            // so the upper-lid peak offset is side-independent.
            const float apexShift = -0.12f;
            const auto marginX = [&](float u) {
                return eyeX + s * u * R * 0.94f;
            };
            const auto marginY = [&](float u, bool upper) {
                const float almond = std::max(0.0f, 1.0f - u * u);
                const float curveProfile = std::sqrt(almond);
                const float base = eyeY + u * cornerTilt;
                if (upper) {
                    const float d = (u - apexShift) / 0.58f;
                    const float peak = std::exp(-d * d);
                    return base + 0.00012f + open * upperHeight * curveProfile *
                        (0.86f + 0.18f * peak);
                }
                return base - 0.00010f - open * lowerHeight * curveProfile *
                    (0.92f + 0.08f * almond);
            };
            const auto globeZAt = [&](float x, float y) {
                const float dx = x - eyeX;
                const float dy = y - eyeY;
                const float radial = dx * dx + dy * dy;
                const float zz = std::sqrt(std::max(
                    R * R - std::min(radial, R * R * 0.985f), 0.0f));
                return eyeZ + zz + R * 0.015f;
            };
            const auto lidSkinZ = [&](float x, float y, float lift) {
                const float dx = (x - eyeX) / R;
                const float dy = (y - eyeY) / R;
                return eyeZ + R * (0.67f - 0.075f * dx * dx -
                                   0.11f * dy * dy) + lift;
            };
            const auto lidFineSt = [](const glm::vec3& pos, float w, float d,
                                   const glm::vec3& normal) {
                CharacterSweepSample sample;
                sample.position = pos;
                sample.radii = glm::vec2(std::max(w, 0.000005f),
                                         std::max(d, 0.000005f));
                sample.normal = normal;
                return sample;
            };

            // Deep orbital soft-tissue bed/shell (kept compact so the
            // conformal margin curtains, folds and orbital transitions define
            // the visible lid surface instead of a broad detached ellipsoid).
            const float lidRy = R * (0.46f + 0.06f * marginDef);
            const float lidOffset = R * (0.38f + 0.56f * open);
            const float lidRx = R * 1.04f;
            const float lidRz = R * 0.54f;
            const float lidCenterZ = eyeZ + R * (0.48f - 0.10f * open);
            const glm::vec3 lidRadii(lidRx, lidRy, lidRz);
            add(ellipsoidPrimitive(
                {eyeX, eyeY + lidOffset, lidCenterZ}, lidRadii, epi,
                AnatomicalLayer::SkinEpidermis, eyeRegion, skull, id, 0.0042f));
            add(ellipsoidPrimitive(
                {eyeX, eyeY - lidOffset, lidCenterZ - R * 0.05f},
                {lidRx, lidRy * 0.94f, lidRz * 0.92f}, epi,
                AnatomicalLayer::SkinEpidermis, eyeRegion, skull, id, 0.0030f));

            // Wrapped lid margins on the true globe surface: distinct upper
            // and lower thickness/taper profiles, converging at blink.
            const int lidSamples = 19;
            std::vector<CharacterSweepSample> upperRoll;
            std::vector<CharacterSweepSample> lowerRoll;
            std::vector<CharacterSweepSample> upperWater;
            std::vector<CharacterSweepSample> lowerWater;
            std::vector<CharacterSweepSample> lowerMeniscus;
            upperRoll.reserve(static_cast<size_t>(lidSamples));
            lowerRoll.reserve(static_cast<size_t>(lidSamples));
            const float marginTaperPow = 0.34f - 0.12f * marginDef;
            for (int i = 0; i < lidSamples; ++i) {
                const float u = -1.0f + 2.0f * static_cast<float>(i) /
                                           static_cast<float>(lidSamples - 1);
                const float almond = std::max(0.0f, 1.0f - u * u);
                const float cornerTaper =
                    std::pow(almond, marginTaperPow) *
                    (0.34f + 0.66f * almond);
                const float taper = std::clamp(cornerTaper, 0.24f, 1.0f);
                const float x = marginX(u);
                const float upperMargin = marginY(u, true);
                const float lowerMargin = marginY(u, false);
                const float upperZ = globeZAt(x, upperMargin);
                const float lowerZ = globeZAt(x, lowerMargin);
                // Margin thickness variation: fuller central tarsal roll,
                // tapered medial/lateral commissures and responsive to the
                // margin-definition control.
                const float rollBelly = 0.82f + 0.18f * std::sqrt(almond);
                const float upperR = R * (0.078f + 0.014f * open) *
                                     marginScale * taper * rollBelly;
                const float lowerR = R * (0.060f + 0.010f * open) *
                                     marginScale * taper * rollBelly;
                const float upperThick = upperR * (0.68f + 0.10f * marginDef);
                const float lowerThick = lowerR * (0.60f + 0.10f * marginDef);
                upperRoll.push_back(lidFineSt(
                    {x, upperMargin + upperR * 0.46f,
                     upperZ + upperThick * 0.62f},
                    upperR, upperThick, glm::vec3(0.0f, 0.0f, 1.0f)));
                lowerRoll.push_back(lidFineSt(
                    {x, lowerMargin - lowerR * 0.42f,
                     lowerZ + lowerThick * 0.54f},
                    lowerR * 0.86f, lowerThick,
                    glm::vec3(0.0f, 0.0f, 1.0f)));
                if (i >= 2 && i + 2 < lidSamples) {
                    const float wetTaper = std::clamp(
                        std::pow(almond, 0.25f), 0.25f, 1.0f) * tearScale;
                    upperWater.push_back(lidFineSt(
                        {x, upperMargin - R * 0.018f,
                         upperZ + R * 0.020f},
                        R * 0.022f * wetTaper, R * 0.016f * wetTaper,
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                    lowerWater.push_back(lidFineSt(
                        {x, lowerMargin + R * 0.015f,
                         lowerZ + R * 0.017f},
                        R * 0.018f * wetTaper, R * 0.013f * wetTaper,
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                    lowerMeniscus.push_back(lidFineSt(
                        {x, lowerMargin + R * 0.006f,
                         lowerZ + R * 0.024f},
                        R * 0.012f * wetTaper, R * 0.009f * wetTaper,
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                }
            }
            addSweep(std::move(upperRoll), epi, AnatomicalLayer::SkinEpidermis,
                     eyeRegion, skull, 0.0022f, 2.0f);
            addSweep(std::move(lowerRoll), epi, AnatomicalLayer::SkinEpidermis,
                     eyeRegion, skull, 0.0020f, 2.0f);
            addSweep(std::move(upperWater), CharacterMaterialStyle::Mucosa,
                     AnatomicalLayer::SkinEpidermis, eyeRegion, skull, 0.0012f,
                     2.0f);
            addSweep(std::move(lowerWater), CharacterMaterialStyle::Mucosa,
                     AnatomicalLayer::SkinEpidermis, eyeRegion, skull, 0.0010f,
                     2.0f);
            addSweep(std::move(lowerMeniscus), CharacterMaterialStyle::Mucosa,
                     AnatomicalLayer::SkinEpidermis, eyeRegion, skull, 0.0008f,
                     2.0f);

            // Conformal orbital skin curtains follow the full margin curve and
            // extend outward over the corners, closing the sclera gaps left by
            // the broad ellipsoid shells while keeping the aperture clear.
            for (int upper = 1; upper >= 0; --upper) {
                const int curtainSamples = 17;
                const float vertR = upper
                    ? R * (0.36f + 0.03f * open)
                    : R * (0.30f + 0.03f * open);
                const float thickR = R * 0.16f;
                std::vector<CharacterSweepSample> curtain;
                curtain.reserve(static_cast<size_t>(curtainSamples));
                for (int i = 0; i < curtainSamples; ++i) {
                    const float u = -1.0f + 2.0f *
                        static_cast<float>(i) /
                        static_cast<float>(curtainSamples - 1);
                    const float x = marginX(u);
                    const float ym = marginY(u, upper != 0);
                    const float z = globeZAt(x, ym) + R * 0.02f;
                    const float du = 0.01f;
                    const float u0 = std::clamp(u - du, -1.0f, 1.0f);
                    const float u1 = std::clamp(u + du, -1.0f, 1.0f);
                    const glm::vec2 tangent2(
                        marginX(u1) - marginX(u0),
                        marginY(u1, upper != 0) -
                            marginY(u0, upper != 0));
                    glm::vec2 outward(0.0f, upper ? 1.0f : -1.0f);
                    if (glm::dot(tangent2, tangent2) > 1.0e-12f) {
                        const glm::vec2 t = glm::normalize(tangent2);
                        outward = upper
                            ? glm::vec2(-t.y, t.x)
                            : glm::vec2(t.y, -t.x);
                        // u increases with x on the left eye and decreases
                        // with x on the right eye (marginX = eyeX + s*u*...),
                        // so the tangent-rotated normal flips side with the
                        // parameter direction. Mirror it back for the right
                        // eye so both upper curtains sit above the margin.
                        outward *= static_cast<float>(s);
                    }
                    if (glm::dot(outward, outward) < 1.0e-8f)
                        outward = glm::vec2(0.0f, upper ? 1.0f : -1.0f);
                    outward = glm::normalize(outward);
                    const glm::vec3 base(x, ym, z);
                    const glm::vec3 pos = base + glm::vec3(
                        outward.x, outward.y, 0.0f) * (vertR * 0.92f);
                    curtain.push_back(lidFineSt(pos, vertR, thickR,
                                             glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(curtain), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0025f, 2.0f);
            }

            // Upper eyelid crease, superior fold, orbital transition and
            // subtle lower lid/tear-trough folds are real skin sweeps coupled
            // to margin motion and expression (not static painted lines):
            // they deepen/lift with fold prominence, converge with blink and
            // compress with squint/orbicularis oculi.
            {
                const int contourSamples = 13;
                std::vector<CharacterSweepSample> crease;
                std::vector<CharacterSweepSample> fold;
                std::vector<CharacterSweepSample> orbitalHood;
                std::vector<CharacterSweepSample> lowerTransition;
                std::vector<CharacterSweepSample> tearTrough;
                for (int i = 0; i < contourSamples; ++i) {
                    const float u = -0.82f + 1.64f * static_cast<float>(i) /
                                               static_cast<float>(
                                                   contourSamples - 1);
                    const float almond = std::max(0.0f, 1.0f - u * u);
                    const float curveProfile = std::sqrt(almond);
                    const float taper = 0.26f + 0.74f *
                        std::pow(almond, 0.35f);
                    const float x = marginX(u);
                    const float upper = marginY(u, true);
                    const float lower = marginY(u, false);
                    const float creaseY = upper +
                        R * (0.095f + 0.085f * open) * curveProfile *
                            foldFactor;
                    const float foldY = creaseY +
                        R * (0.105f + 0.055f * open) * curveProfile *
                            (0.55f + 0.90f * foldProm);
                    const float orbitalY = foldY +
                        R * (0.075f + 0.020f * (1.0f - open)) * curveProfile;
                    const float creaseDepth = R * (0.020f + 0.026f * foldProm);
                    const float foldLift = R * (0.045f + 0.072f * foldProm);
                    const float lowerY = lower -
                        R * (0.068f + 0.045f * open) * curveProfile *
                            (0.55f + 0.90f * foldProm);
                    const float troughY = lowerY -
                        R * (0.038f + 0.022f * foldProm) * curveProfile;
                    const float foldWidth =
                        (0.76f + 0.48f * marginDef) * taper;
                    crease.push_back(lidFineSt(
                        {x, creaseY,
                         lidSkinZ(x, creaseY, -creaseDepth)},
                        R * 0.030f * foldWidth, R * (0.024f + 0.010f * foldProm),
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                    fold.push_back(lidFineSt(
                        {x, foldY, lidSkinZ(x, foldY, foldLift)},
                        R * 0.052f * foldWidth,
                        R * (0.034f + 0.016f * foldProm),
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                    orbitalHood.push_back(lidFineSt(
                        {x, orbitalY,
                         lidSkinZ(x, orbitalY, R * (0.020f + 0.018f * foldProm))},
                        R * 0.078f * (0.72f + 0.45f * marginDef),
                        R * 0.040f, glm::vec3(0.0f, 0.0f, 1.0f)));
                    lowerTransition.push_back(lidFineSt(
                        {x, lowerY,
                         lidSkinZ(x, lowerY, R * 0.012f)},
                        R * 0.028f * foldWidth * 0.85f,
                        R * (0.018f + 0.008f * foldProm),
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                    tearTrough.push_back(lidFineSt(
                        {x, troughY,
                         lidSkinZ(x, troughY, -R * 0.006f)},
                        R * 0.036f * taper,
                        R * 0.016f, glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(crease), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0012f, 2.0f);
                addSweep(std::move(fold), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0018f, 2.0f);
                addSweep(std::move(orbitalHood), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0020f, 2.0f);
                addSweep(std::move(lowerTransition), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0014f, 2.0f);
                addSweep(std::move(tearTrough), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0011f, 2.0f);
                // Subtle infraorbital soft-tissue fullness follows the eye
                // without creating an exaggerated bag.
                add(ellipsoidPrimitive(
                    {eyeX + s * R * 0.30f, eyeY - R * 0.78f,
                     eyeZ + R * 0.22f},
                    {R * 0.30f, R * (0.070f + 0.014f * foldProm),
                     R * 0.115f}, epi,
                    AnatomicalLayer::SkinEpidermis, eyeRegion, skull, id,
                    0.0022f));
            }
            // Conformal canthal commissure sweeps connect the upper and lower
            // lid margin tissue around the corners instead of isolated
            // spherical bumps.
            const auto addCanthus = [&](bool medial) {
                const float sideU = medial ? -1.0f : 1.0f;
                std::vector<CharacterSweepSample> canthus;
                const float cornerY =
                    0.5f * (marginY(sideU, true) + marginY(sideU, false)) -
                    (medial ? R * 0.012f : -R * 0.012f);
                for (int i = 0; i < 7; ++i) {
                    const float t = static_cast<float>(i) / 6.0f;
                    const bool upperBranch = t <= 0.5f;
                    const float local = t <= 0.5f ? t * 2.0f
                                                  : (1.0f - t) * 2.0f;
                    const float uAbs = 0.82f + 0.18f * local;
                    const float u = sideU * uAbs;
                    const float x = marginX(u);
                    const float marginYv = upperBranch ? marginY(u, true)
                                                       : marginY(u, false);
                    const float y = glm::mix(marginYv, cornerY, local);
                    const float z = globeZAt(x, y) + R * 0.048f +
                                    (medial ? R * 0.004f : R * 0.008f);
                    const float rad = R * (0.013f +
                                           0.010f * std::sin(kPi * t)) *
                                      (0.72f + 0.56f * marginDef);
                    canthus.push_back(lidFineSt({x, y, z}, rad,
                                             rad * (0.68f + 0.12f * marginDef),
                                             glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(canthus), epi,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0016f, 2.0f);
            };
            addCanthus(true);
            addCanthus(false);
            // Medial canthus lacrimal caruncle: a small tapered mucosal
            // crescent tucked into the medial aperture (not a sphere).
            {
                std::vector<CharacterSweepSample> caruncle;
                const glm::vec3 carCenter(
                    eyeX - s * R * 0.86f, eyeY - R * 0.02f,
                    eyeZ + R * 0.58f);
                const float carScale = 0.55f + 0.85f * tearAppear;
                for (int i = 0; i < 5; ++i) {
                    const float t = static_cast<float>(i) / 2.0f - 1.0f;
                    const float arch = 1.0f - t * t;
                    const glm::vec3 p(
                        carCenter.x + s * R * 0.025f * arch,
                        carCenter.y + t * R * 0.085f,
                        carCenter.z + R * 0.022f * arch);
                    const float rad = R * 0.038f * carScale *
                                      (1.0f - 0.45f * std::abs(t));
                    caruncle.push_back(lidFineSt(p, rad, rad * 0.76f,
                                              glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(caruncle), CharacterMaterialStyle::Mucosa,
                         AnatomicalLayer::SkinEpidermis, eyeRegion, skull,
                         0.0010f, 2.0f);
            }

            // ── Procedural eyelashes: deterministic individual five-station
            // curved, tapered swept fibres rooted on the actual lid margins.
            // Each lash is one compact SDF primitive in a per-eye zero-blend
            // hair domain; roots/trajectories follow blink, squint, opening
            // and expression state. Distribution uses stratified spacing with
            // bounded deterministic jitter (no adjacent collisions). ──────
            {
                const float lashDetail =
                    std::clamp(profile.anatomyDetail, 0.40f, 1.0f);
                const float countScale = 0.65f + 0.35f * lashDetail;
                const float sideAsym = 1.0f +
                    (left ? 1.0f : -1.0f) *
                        std::clamp(face.asymmetry, -1.0f, 1.0f) * 0.08f;
                const auto addLash = [&](float u, bool upper, float length,
                                         float rootR, uint32_t seed,
                                         float drift) {
                    const float x = marginX(u);
                    const float margin = marginY(u, upper);
                    const float z = globeZAt(x, margin) +
                                    (upper ? R * 0.135f : R * 0.105f);
                    const float rollOut = R * (upper ? 0.048f : 0.030f) *
                        (0.86f + 0.28f * hashUnit(seed ^ 0x6d2b79f5u));
                    const glm::vec3 root(x, margin + (upper ? rollOut : -rollOut),
                                         z);
                    const float fan = s * (upper ? 0.15f : 0.10f) +
                                      s * u * (upper ? 0.26f : 0.18f) +
                                      drift;
                    const float openPhase = std::clamp(open, 0.0f, 1.0f);
                    // Open upper lashes fan upward/outward; during closure
                    // they rotate down/outward with the lid. Lower lashes
                    // remain shorter, finer and downward-swept.
                    const float vertical = upper
                        ? (0.28f * openPhase - 0.24f * (1.0f - openPhase))
                        : (-0.34f + 0.10f * openPhase);
                    const glm::vec3 forward =
                        glm::normalize(glm::vec3(fan, vertical, 1.0f));
                    const glm::vec3 lift = glm::normalize(glm::vec3(
                        -fan * 0.25f, upper ? 1.0f : -1.0f, 0.18f));
                    const float curvature =
                        std::clamp(face.eyelashCurvature, 0.0f, 1.0f);
                    const float curlAmp =
                        (0.040f + 0.22f * curvature) *
                        (upper ? 1.0f : 0.70f) *
                        (upper ? (0.55f + 0.45f * openPhase) : 0.88f);
                    const glm::vec3 r0 = root - forward * (rootR * 0.40f);
                    const auto lashPoint = [&](float t, float curlFrac) {
                        return r0 + forward * (length * t) +
                               lift * (length * curlAmp * curlFrac);
                    };
                    const float ts[5] = {0.0f, 0.22f, 0.48f, 0.74f, 0.95f};
                    const float curls[5] = {0.0f, 0.06f, 0.26f, 0.58f, 1.0f};
                    const float rads[5] = {1.0f, 0.78f, 0.52f, 0.28f, 0.085f};
                    std::vector<CharacterSweepSample> samples;
                    samples.reserve(5);
                    for (int k = 0; k < 5; ++k) {
                        const float rr = std::max(rootR * rads[k], 0.000005f);
                        samples.push_back(lidFineSt(
                            lashPoint(ts[k], curls[k]), rr, rr * 0.86f,
                            lift));
                    }
                    CharacterPrimitive lash = sweptTubePrimitive(
                        std::move(samples), CharacterMaterialStyle::Eyelash,
                        AnatomicalLayer::HairClothing, eyeRegion, skull, 0.0f,
                        2.0f, 0.34f);
                    lash.surfaceGroup = left
                        ? CharacterSurfaceGroupId::kHairLashLeft
                        : CharacterSurfaceGroupId::kHairLashRight;
                    addRuntimeSkinPrimitive(lash);
                };
                const int upperCount = static_cast<int>(std::lround(
                    face.upperEyelashDensity * 76.0f * countScale));
                const int lowerCount = static_cast<int>(std::lround(
                    face.lowerEyelashDensity * 34.0f * countScale));
                const uint32_t seedBase = left ? 0x1a2b3c4du : 0x5d6e7f80u;
                const float upperSpacing =
                    1.84f / static_cast<float>(std::max(upperCount, 1));
                for (int i = 0; i < upperCount; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(std::max(upperCount, 1));
                    const uint32_t h = seedBase ^
                        (0x9e3779b9u * static_cast<uint32_t>(i + 1));
                    const float jitter = (hashUnit(h) - 0.5f) *
                        upperSpacing * 0.55f * std::sin(kPi * t);
                    const float u = std::clamp(
                        -0.92f + 1.84f * t + jitter, -0.95f, 0.94f);
                    const float edge = 0.45f + 0.55f *
                        std::pow(std::sin(kPi * std::clamp(t, 0.02f, 0.98f)),
                                 0.36f);
                    const float lateral = 0.86f + 0.24f * t;
                    const float vary = 1.0f + (hashUnit(h ^ 0x51ed270bu) -
                                               0.5f) * 0.60f *
                                                  face.eyelashVariation;
                    const float length = std::max(
                        0.0015f,
                        R * (0.44f + 0.74f * face.eyelashLength) * edge *
                            lateral * vary * sideAsym);
                    const float rootR = std::max(
                        0.000022f,
                        R * (0.0018f + 0.0040f * face.eyelashThickness) *
                            (0.72f + 0.56f * hashUnit(h ^ 0x27d4eb2fu)) *
                            (0.80f + 0.40f * lashDetail));
                    const float drift = (hashUnit(h ^ 0x165667b1u) - 0.5f) *
                                        0.18f * face.eyelashVariation;
                    addLash(u, true, length, rootR, h, drift);
                }
                const float lowerSpacing =
                    1.72f / static_cast<float>(std::max(lowerCount, 1));
                for (int i = 0; i < lowerCount; ++i) {
                    const float t = (static_cast<float>(i) + 0.5f) /
                                    static_cast<float>(std::max(lowerCount, 1));
                    const uint32_t h = (seedBase ^ 0xa5a5a5a5u) ^
                        (0x85ebca6bu * static_cast<uint32_t>(i + 1));
                    const float jitter = (hashUnit(h) - 0.5f) *
                        lowerSpacing * 0.55f * std::sin(kPi * t);
                    const float u = std::clamp(
                        -0.86f + 1.72f * t + jitter, -0.91f, 0.91f);
                    const float edge = 0.48f + 0.52f *
                        std::pow(std::sin(kPi * std::clamp(t, 0.03f, 0.97f)),
                                 0.40f);
                    const float lateral = 0.94f + 0.10f * t;
                    const float vary = 1.0f + (hashUnit(h ^ 0x51ed270bu) -
                                               0.5f) * 0.54f *
                                                  face.eyelashVariation;
                    const float length = std::max(
                        0.0010f,
                        R * (0.22f + 0.38f * face.eyelashLength) * edge *
                            lateral * vary * sideAsym);
                    const float rootR = std::max(
                        0.000016f,
                        R * (0.0014f + 0.0032f * face.eyelashThickness) *
                            (0.72f + 0.52f * hashUnit(h ^ 0x27d4eb2fu)) *
                            (0.80f + 0.40f * lashDetail));
                    const float drift = (hashUnit(h ^ 0x165667b1u) - 0.5f) *
                                        0.14f * face.eyelashVariation;
                    addLash(u, false, length, rootR, h, drift);
                }
            }
            (void)st;

            // Eyebrows: supraorbital skin ridge, tapered brow body and
            // anatomical directional hair fibers rooted on the ridge. The
            // ridge follows the landmark brow curve, expression actions lift
            // or lower the brows per side, and the hair rows sweep from
            // upright medial fibers to laterally/downward-swept tail hairs.
            const float sideRaise = left ? browRaiseL : browRaiseR;
            const float sideInner = left ? innerBrowRaiseL : innerBrowRaiseR;
            const float sideOuter = left ? outerBrowRaiseL : outerBrowRaiseR;
            const float sideLower = left ? browLowerL : browLowerR;
            const float browLift = 0.0060f * sideRaise +
                                   0.0024f * sideInner +
                                   0.0018f * sideOuter -
                                   0.0038f * sideLower -
                                   0.0020f * browFurrow;
            const float browArch = lm.browArchHeight * 1.25f;
            const float browBaseY = (left ? lm.browRidgeLeft.y
                                          : lm.browRidgeRight.y) + browLift;
            const float browScaleX = (left ? std::abs(lm.browRidgeLeft.x)
                                           : std::abs(lm.browRidgeRight.x)) /
                                     0.030f;
            const float browZ = lm.browZ;
            const float furrowClose = 1.0f - 0.08f * browFurrow;
            const std::vector<glm::vec3> browControls = {
                {s * 0.0100f * browScaleX * furrowClose,
                 browBaseY - R * 0.04f + browArch * 0.10f +
                     0.0010f * sideInner,
                 browZ + 0.0170f},
                {s * 0.0230f * browScaleX * furrowClose,
                 browBaseY + browArch * 0.55f + 0.0014f * sideOuter,
                 browZ + 0.0157f},
                {s * 0.0380f * browScaleX * furrowClose,
                 browBaseY + browArch * 0.62f,
                 browZ + 0.0123f},
                {s * 0.0520f * browScaleX * furrowClose,
                 browBaseY + browArch * 0.18f - 0.0010f * sideLower -
                     R * 0.02f,
                 browZ + 0.0025f}};
            const auto browPoint = [&](float u) {
                const float t = std::clamp(u, 0.0f, 1.0f) * 3.0f;
                const size_t seg = std::min<size_t>(
                    static_cast<size_t>(t), 2u);
                const float lt = t - static_cast<float>(seg);
                return glm::mix(browControls[seg], browControls[seg + 1],
                                lt);
            };
            // Compact tapered brow body arc under individual hairs.
            {
                const int browN = 15;
                std::vector<CharacterSweepSample> brow;
                const float browHalfH =
                    0.00042f + face.browThickness * 0.00042f;
                for (int i = 0; i < browN; ++i) {
                    const float u = static_cast<float>(i) /
                                    static_cast<float>(browN - 1);
                    const glm::vec3 p = browPoint(u);
                    const float edge = std::min(1.0f,
                        std::min(u, 1.0f - u) * 8.0f);
                    const float taper = 0.25f + 0.75f * edge;
                    brow.push_back(st(
                        {p.x, p.y, p.z - 0.0005f},
                        std::max(0.00028f, browHalfH * taper),
                        std::max(0.00030f, 0.00062f * taper),
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(brow), CharacterMaterialStyle::Hair,
                         AnatomicalLayer::HairClothing, eyeRegion, skull,
                         0.0012f, 2.0f);
            }
            // Directional hair fibers: three staggered rows with deterministic
            // jitter; medial fibers sweep modestly upward/outward and lateral
            // hairs flow along the arch toward the tail.
            {
                const int rows = 3;
                const float thicknessScale =
                    0.75f + 0.50f * face.browThickness;
                for (int row = 0; row < rows; ++row) {
                    const int count = 12 - row * 2;
                    for (int j = 0; j < count; ++j) {
                        const uint32_t h =
                            (left ? 0x4f1bbcdcu : 0x9c2f6a71u) ^
                            (0x9e3779b9u * static_cast<uint32_t>(
                                (row + 1) * 131 + j + 1));
                        const float jitter =
                            (hashUnit(h) - 0.5f) * 0.022f;
                        const float u = std::clamp(
                            (static_cast<float>(j) + 0.5f) /
                                static_cast<float>(count) + jitter,
                            0.02f, 0.98f);
                        const glm::vec3 p = browPoint(u);
                        const float rowFrac = rows > 1
                            ? static_cast<float>(row) /
                              static_cast<float>(rows - 1) : 0.0f;
                        const float taper = std::sin(kPi *
                            (0.07f + 0.86f * u));
                        const glm::vec3 root(
                            p.x,
                            p.y + (rowFrac - 0.45f) * 0.0018f *
                                (0.55f + 0.55f * taper),
                            p.z + 0.00030f - rowFrac * 0.00035f +
                                (hashUnit(h ^ 0x51ed270bu) - 0.5f) * 0.00035f);
                        const float sweep = glm::smoothstep(0.08f, 0.72f, u);
                        const glm::vec3 dirLabel(
                            s * (0.58f + 0.52f * sweep),
                            0.36f - 0.80f * sweep +
                                (rowFrac - 0.5f) * 0.20f,
                            0.06f);
                        const glm::vec3 dir = glm::normalize(dirLabel);
                        const float length = std::max(
                            0.0009f,
                            (0.0018f + 0.0012f * hashUnit(h ^ 0x7f4a7c15u)) *
                                taper * (0.78f + 0.22f *
                                    hashUnit(h ^ 0x27d4eb2fu)));
                        const float rootR = std::max(
                            0.000030f,
                            (0.000050f + 0.000030f *
                                hashUnit(h ^ 0x165667b1u)) *
                                thicknessScale);
                        const glm::vec3 curl = glm::normalize(glm::vec3(
                            -s * 0.05f * sweep,
                            (sweep > 0.5f ? -1.0f : 0.30f) * 0.18f,
                            0.04f));
                        std::vector<CharacterSweepSample> fiber;
                        fiber.reserve(3);
                        const float ts[3] = {0.0f, 0.55f, 1.0f};
                        const float curls[3] = {0.0f, 0.22f, 0.55f};
                        const float rads[3] = {1.0f, 0.62f, 0.10f};
                        for (int k = 0; k < 3; ++k) {
                            const glm::vec3 q = root + dir * (length * ts[k]) +
                                curl * (length * 0.16f * curls[k]);
                            const float rr = std::max(
                                rootR * rads[k], 0.000006f);
                            fiber.push_back(fineSt(q, rr, rr * 0.84f,
                                                   glm::vec3(0.0f, 0.0f, 1.0f)));
                        }
                        CharacterPrimitive hair = sweptTubePrimitive(
                            std::move(fiber), CharacterMaterialStyle::Hair,
                            AnatomicalLayer::HairClothing, eyeRegion, skull,
                            0.0f, 2.0f, 0.30f);
                        add(hair);
                    }
                }
            }
        }

        // ── Nose: continuous dorsum, domal tip, alar wings, columella,
        // genuine CSG recessed nostrils and mucosal vestibules ──────────
        {
            const CharacterRegion noseRegion = CharacterRegion::Nose;
            const float comp = nasalCompression;
            const float wrinkle = noseWrinkle;
            const float bridgeW =
                (0.0047f + face.noseBridgeWidth * 0.0038f) *
                widthScale * (1.0f - 0.12f * comp);
            const float tipW = lm.noseTipHalfWidth * (1.0f - 0.08f * comp);
            const float cartT = 0.55f + face.cartilageThickness * 0.45f;
            const float tipShape = std::clamp(face.noseTipShape, 0.0f, 1.0f);
            const float domal = 0.90f + 0.22f * tipShape;
            const glm::vec3 tip = lm.nasalTip -
                glm::vec3(0.0f, 0.0f, 0.0006f * wrinkle);
            const float bridgeShift =
                (face.noseBridgeHeight - 0.5f) * 0.008f;
            const std::vector<glm::vec3> dorsum = {
                {0.0f, lm.nasion.y + 0.002f * heightScale,
                 lm.nasion.z + 0.0050f},
                {0.0f, glm::mix(lm.nasion.y, tip.y, 0.33f),
                 glm::mix(lm.nasion.z + 0.0050f, tip.z, 0.38f) + bridgeShift},
                {0.0f, glm::mix(lm.nasion.y, tip.y, 0.70f),
                 glm::mix(lm.nasion.z + 0.0050f, tip.z, 0.68f) +
                     bridgeShift * 0.75f - 0.0008f * wrinkle},
                {0.0f, tip.y + 0.0080f * heightScale, tip.z - 0.0060f},
                tip};
            const std::vector<glm::vec3> pts = resamplePath(dorsum, 8);
            std::vector<CharacterSweepSample> skinSamples;
            std::vector<CharacterSweepSample> cartSamples;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = static_cast<float>(i) /
                                static_cast<float>(pts.size() - 1);
                const float smooth = t * t * (3.0f - 2.0f * t);
                const float width = glm::mix(bridgeW, tipW * 0.66f, smooth) *
                                    (0.88f + 0.12f * std::sin(kPi * t)) *
                                    domal;
                const float thick = glm::mix(0.0030f, 0.0042f, smooth) *
                                    (0.94f + 0.06f * (1.0f - wrinkle));
                CharacterSweepSample skin = st(
                    pts[i], width, thick, glm::vec3(0.0f, 0.0f, 1.0f));
                skinSamples.push_back(skin);
                CharacterSweepSample cs = skin;
                cs.position = pts[i] - glm::vec3(0.0f, 0.0f, 0.0028f);
                cs.radii = glm::vec2(
                    std::max(width * 0.62f * cartT, 0.0016f),
                    std::max(thick * 0.56f * cartT, 0.0011f));
                cartSamples.push_back(cs);
            }
            addSweep(std::move(skinSamples), epi,
                     AnatomicalLayer::SkinEpidermis, noseRegion, skull,
                     0.015f, 2.05f);
            addRuntimeFatPrimitive(sweptTubePrimitive(
                std::move(cartSamples), cart,
                AnatomicalLayer::FacialFatCartilage, noseRegion, skull,
                0.0020f));

            // Rounded domal tip lobule, paired domes and supratip break.
            add(ellipsoidPrimitive(
                {0.0f, tip.y, tip.z - 0.0030f},
                {tipW * 0.74f, tipW * 0.60f * (0.82f + 0.24f * tipShape),
                 0.0044f}, epi, AnatomicalLayer::SkinEpidermis, noseRegion,
                skull, id, 0.010f));
            for (int s = -1; s <= 1; s += 2) {
                add(ellipsoidPrimitive(
                    {s * tipW * 0.42f, tip.y + 0.0010f,
                     tip.z - 0.0065f},
                    {tipW * 0.40f, tipW * 0.34f * (0.88f + 0.18f * tipShape),
                     0.0040f}, epi, AnatomicalLayer::SkinEpidermis,
                    noseRegion, skull, id, 0.008f));
            }
            addRuntimeFatPrimitive(ellipsoidPrimitive(
                {0.0f, tip.y, tip.z - 0.0070f},
                {tipW * 0.62f * cartT, tipW * 0.60f * cartT,
                 0.0048f * cartT}, cart,
                AnatomicalLayer::FacialFatCartilage, noseRegion, skull, id,
                0.0020f));

            // Alar wings, alar grooves, nostril rims, CSG nostril openings
            // and recessed dark mucosal vestibules.
            for (int s = -1; s <= 1; s += 2) {
                const bool left = s > 0;
                const float flare = left ? nostrilFlareL : nostrilFlareR;
                const glm::vec3 alar = left ? lm.alarBaseLeft
                                            : lm.alarBaseRight;
                const float wingX = s * std::abs(alar.x) *
                    (0.95f - 0.06f * comp + 0.12f * flare);
                const float wingY = alar.y +
                    (0.0045f + 0.0015f * flare + 0.0008f * wrinkle) *
                        heightScale;
                const float wingZ = alar.z + (0.0008f + 0.0014f * flare +
                                              0.0008f * wrinkle);
                const glm::vec3 wingCenter(wingX, wingY, wingZ);
                add(ellipsoidPrimitive(
                    wingCenter,
                    {0.0043f * widthScale + 0.0016f * flare,
                     0.0044f * heightScale + 0.0014f * flare,
                     0.0049f + 0.0014f * flare}, epi,
                    AnatomicalLayer::SkinEpidermis, noseRegion, skull, id,
                    0.011f));
                addRuntimeFatPrimitive(ellipsoidPrimitive(
                    wingCenter - glm::vec3(0.0f, 0.0f, 0.0018f),
                    {0.0040f * cartT, 0.0040f * cartT, 0.0050f * cartT},
                    cart, AnatomicalLayer::FacialFatCartilage, noseRegion,
                    skull, id, 0.0018f));
                // Alar crease sweep from the wing apex up toward the tip.
                {
                    const std::vector<glm::vec3> wingPts = resamplePath(
                        {wingCenter + glm::vec3(s * 0.0022f, 0.0018f, 0.0012f),
                         wingCenter + glm::vec3(-s * 0.0012f, 0.0032f, 0.0030f),
                         {s * tipW * 0.62f, tip.y - 0.0005f,
                          tip.z - 0.0030f}}, 5);
                    std::vector<CharacterSweepSample> wingSweep;
                    for (size_t i = 0; i < wingPts.size(); ++i) {
                        const float t = static_cast<float>(i) /
                                        static_cast<float>(wingPts.size() - 1);
                        const float taper = 0.55f + 0.45f *
                            std::sin(kPi * (0.15f + 0.75f * t));
                        wingSweep.push_back(st(
                            wingPts[i], 0.0022f * taper, 0.0024f * taper,
                            glm::vec3(s * 0.30f, 0.0f, 0.95f)));
                    }
                    addSweep(std::move(wingSweep), epi,
                             AnatomicalLayer::SkinEpidermis, noseRegion,
                             skull, 0.008f, 2.1f, 0.62f);
                }
                // Genuine nostril opening carved into the nasal base and
                // lower alar/tip skin (CSG smooth subtraction).
                const glm::vec3 opening(
                    s * std::abs(alar.x) * 0.58f + s * 0.0008f * flare,
                    lm.subnasale.y + 0.0012f * heightScale,
                    lm.subnasale.z + 0.0102f);
                const glm::quat nostrilRot = glm::normalize(
                    rotX(-0.12f) * rotZ(static_cast<float>(-s) * 0.08f));
                addCut(ellipsoidPrimitive(
                    opening,
                    {0.0038f * widthScale + 0.0008f * flare,
                     0.0049f * heightScale + 0.0006f * flare,
                     0.0074f * heightScale + 0.0008f * flare},
                    epi, AnatomicalLayer::SkinEpidermis, noseRegion, skull,
                    nostrilRot, 0.0010f));
                // Recessed dark mucosal vestibule lining inside the carved
                // opening (separate surface group, never cut). It fills the
                // lower opening so the nostril reads as a dark cavity.
                addGrouped(ellipsoidPrimitive(
                    opening + glm::vec3(-s * 0.0002f, -0.0012f * heightScale,
                                        -0.0040f),
                    {0.0029f * widthScale, 0.0032f * heightScale,
                     0.0048f * heightScale},
                    CharacterMaterialStyle::Mucosa,
                    AnatomicalLayer::SkinEpidermis, noseRegion, skull,
                    nostrilRot, 0.0005f),
                    CharacterSurfaceGroupId::kNasalVestibule);
                // Alar rim / nostril sill framing the opening.
                {
                    const std::vector<glm::vec3> rimPts = resamplePath(
                        {wingCenter + glm::vec3(s * 0.0018f,
                                                -0.0028f * heightScale,
                                                -0.0020f),
                         {s * std::abs(alar.x) * 0.78f,
                          lm.subnasale.y + 0.0010f * heightScale,
                          lm.subnasale.z + 0.0050f},
                         {s * std::abs(alar.x) * 0.30f,
                          lm.subnasale.y + 0.0008f * heightScale,
                          lm.subnasale.z + 0.0046f}}, 5);
                    std::vector<CharacterSweepSample> rim;
                    for (const glm::vec3& q : rimPts)
                        rim.push_back(st(q, 0.0012f + 0.0003f * flare,
                                         0.0013f,
                                         glm::vec3(0.0f, 0.0f, 1.0f)));
                    addSweep(std::move(rim), epi,
                             AnatomicalLayer::SkinEpidermis, noseRegion, skull,
                             0.0030f, 2.0f, 0.70f);
                }
            }

            // Columella, nasal base spreader and philtrum columns.
            addSweep(curvedSamples(
                         {{0.0f, tip.y - 0.0040f * heightScale,
                           tip.z - 0.0110f},
                          {0.0f, glm::mix(tip.y, lm.subnasale.y, 0.55f),
                           glm::mix(tip.z, lm.subnasale.z, 0.55f) - 0.0028f},
                          {0.0f, lm.subnasale.y,
                           lm.subnasale.z + 0.0020f}},
                         5, 0.0027f, 0.0025f, glm::vec3(0.0f, 0.0f, 1.0f),
                         {}),
                     epi, AnatomicalLayer::SkinEpidermis, noseRegion, skull,
                     0.007f, 2.0f, 0.65f);
            addSweep(curvedSamples(
                         {{lm.alarBaseRight.x * 0.72f,
                           lm.subnasale.y + 0.0006f * heightScale,
                           lm.subnasale.z + 0.0040f},
                          {0.0f, lm.subnasale.y + 0.0004f * heightScale,
                           lm.subnasale.z + 0.0046f},
                          {lm.alarBaseLeft.x * 0.72f,
                           lm.subnasale.y + 0.0006f * heightScale,
                           lm.subnasale.z + 0.0040f}},
                         5, 0.0022f, 0.0022f, glm::vec3(0.0f, 0.0f, 1.0f),
                         {}),
                     epi, AnatomicalLayer::SkinEpidermis, noseRegion, skull,
                     0.006f, 2.0f, 0.65f);
            for (int s = -1; s <= 1; s += 2) {
                addSweep(curvedSamples(
                             {{s * std::abs(lm.alarBaseLeft.x) * 0.34f,
                               lm.subnasale.y + 0.0004f * heightScale,
                               lm.subnasale.z + 0.0046f},
                              {s * lm.mouthHalfWidth * 0.22f,
                               glm::mix(lm.subnasale.y,
                                        lm.upperLipBorder.y, 0.55f),
                               lm.lipCenterZ + 0.0028f},
                              {s * lm.mouthHalfWidth * 0.20f,
                               lm.upperLipBorder.y - 0.0006f * heightScale,
                               lm.lipCenterZ + 0.0032f}},
                             4, 0.0018f,
                             0.0015f + face.philtrumDepth * 0.0006f,
                             glm::vec3(0.0f, 0.0f, 1.0f), {}),
                         epi, AnatomicalLayer::SkinEpidermis,
                         CharacterRegion::Face, skull, 0.008f, 2.0f, 0.72f);
            }
            if (wrinkle > 0.01f) {
                for (int f = 0; f < 2; ++f) {
                    const float yy = glm::mix(lm.nasalBridge.y,
                        lm.nasalDorsumMid.y, 0.22f + 0.42f * f);
                    const float zz = glm::mix(lm.nasion.z + 0.005f, tip.z,
                                              0.45f + 0.26f * f) + 0.0020f;
                    const float halfW = glm::mix(bridgeW * 0.90f,
                                                 tipW * 0.62f,
                                                 static_cast<float>(f));
                    addSweep(curvedSamples(
                                 {{-halfW, yy + 0.0010f * heightScale,
                                   zz - 0.0010f},
                                  {0.0f, yy - 0.0008f * heightScale,
                                   zz + 0.0006f},
                                  {halfW, yy + 0.0010f * heightScale,
                                   zz - 0.0010f}},
                                 5, 0.0011f + 0.0011f * wrinkle,
                                 0.0011f + 0.0010f * wrinkle,
                                 glm::vec3(0.0f, 0.0f, 1.0f), {}),
                             epi, AnatomicalLayer::SkinEpidermis, noseRegion,
                             skull, 0.007f, 2.0f, 0.72f);
                }
            }
        }

        // ── Ears: integrated shell with helix, antihelix, scapha,
        // triangular fossa, CSG concha bowl, tragus, antitragus, lobule and
        // genuine recessed external auditory canal ─────────────────────────
        for (int s = -1; s <= 1; s += 2) {
            const bool left = s > 0;
            const CharacterRegion earRegion =
                left ? CharacterRegion::LeftEar : CharacterRegion::RightEar;
            const float earScale =
                (0.023f + face.earSize * 0.008f) * heightScale;
            const float earProjection =
                std::clamp(face.earProjection, 0.0f, 1.0f);
            const glm::vec3 earBase = left ? lm.earBaseLeft
                                           : lm.earBaseRight;
            const glm::vec3 earCenter(
                earBase.x + s * (0.0020f + earProjection * 0.0035f),
                earBase.y, earBase.z);
            const glm::quat earRot = glm::normalize(
                rotY(s * -(0.32f + earProjection * 0.30f)) *
                rotZ(s * -0.06f) *
                rotX(glm::radians(face.earRotationDeg)));
            const auto earPoint = [&](float ox, float oy, float oz) {
                return earCenter + earRot * glm::vec3(s * ox, oy, oz);
            };
            const uint32_t canalGroup = left
                ? CharacterSurfaceGroupId::kEarCanalLeft
                : CharacterSurfaceGroupId::kEarCanalRight;

            add(ellipsoidPrimitive(
                earPoint(0.0010f, 0.0f, 0.0f),
                {0.0058f, earScale, earScale * 0.62f}, epi,
                AnatomicalLayer::SkinEpidermis, earRegion, skull, earRot,
                0.007f));
            // Helix rim standing proud of the shell.
            std::vector<glm::vec3> helix;
            for (int i = 0; i < 9; ++i) {
                const float a = glm::radians(55.0f + 255.0f *
                                             static_cast<float>(i) / 8.0f);
                const float bulge = 0.0052f + 0.0009f * std::sin(a) +
                                    0.0004f * earProjection;
                helix.push_back(earPoint(
                    bulge, std::sin(a) * earScale * 0.96f,
                    -std::cos(a) * earScale * 0.60f + 0.007f * earScale));
            }
            addSweep(curvedSamples(helix, 11, 0.0028f, 0.0021f,
                                   glm::vec3(0.0f, 0.0f, 1.0f), {}),
                     epi, AnatomicalLayer::SkinEpidermis, earRegion, skull,
                     0.0038f);
            // Antihelix Y-shaped ridge (main stem + superior/inferior crura).
            std::vector<glm::vec3> antihelix;
            for (int i = 0; i < 7; ++i) {
                const float a = glm::radians(80.0f + 190.0f *
                                             static_cast<float>(i) / 6.0f);
                antihelix.push_back(earPoint(
                    0.0044f, std::sin(a) * earScale * 0.56f,
                    -std::cos(a) * earScale * 0.34f + 0.0035f * earScale));
            }
            addSweep(curvedSamples(antihelix, 9, 0.0020f, 0.0017f,
                                   glm::vec3(0.0f, 0.0f, 1.0f), {}),
                     epi, AnatomicalLayer::SkinEpidermis, earRegion, skull,
                     0.0035f);
            for (int crus = -1; crus <= 1; crus += 2) {
                const std::vector<glm::vec3> cr = resamplePath(
                    {earPoint(0.0042f, earScale * 0.44f,
                              earScale * 0.02f),
                     earPoint(0.0042f, earScale * (0.58f + 0.05f * crus),
                              -earScale * (0.16f + 0.07f * crus))}, 4);
                std::vector<CharacterSweepSample> cc;
                for (const glm::vec3& q : cr)
                    cc.push_back(fineSt(q, earScale * 0.046f,
                                        earScale * 0.042f,
                                        glm::vec3(0.0f, 0.0f, 1.0f)));
                addSweep(std::move(cc), epi,
                         AnatomicalLayer::SkinEpidermis, earRegion, skull,
                         0.0032f, 2.05f, 0.62f);
            }
            addRuntimeFatPrimitive(ellipsoidPrimitive(
                earPoint(0.0008f, -0.10f * earScale, 0.05f * earScale),
                {0.0020f, earScale * 0.42f, earScale * 0.26f}, cart,
                AnatomicalLayer::FacialFatCartilage, earRegion, skull, earRot,
                0.0018f));
            // Concha bowl and recessed auditory canal are genuine CSG
            // carvings into the outer shell; the scapha and triangular fossa
            // are bounded by the additive helix/antihelix/crura ridges.
            addCut(ellipsoidPrimitive(
                earPoint(0.0088f, -0.06f * earScale, 0.10f * earScale),
                {0.0038f, earScale * 0.30f, earScale * 0.20f}, epi,
                AnatomicalLayer::SkinEpidermis, earRegion, skull, earRot,
                0.0010f));
            addCut(ellipsoidPrimitive(
                earPoint(0.0090f, -0.12f * earScale, 0.34f * earScale),
                {0.0044f, earScale * 0.095f, earScale * 0.11f}, epi,
                AnatomicalLayer::SkinEpidermis, earRegion, skull, earRot,
                0.0008f));
            // Recessed auditory canal lining exposed at the canal floor.
            addGrouped(ellipsoidPrimitive(
                earPoint(0.0040f, -0.12f * earScale, 0.34f * earScale),
                {0.0015f, earScale * 0.075f, earScale * 0.090f},
                CharacterMaterialStyle::SkinDermis,
                AnatomicalLayer::SkinDermis, earRegion, skull, earRot,
                0.0008f), canalGroup);
            // Tragus, antitragus and fibrofatty lobule.
            add(ellipsoidPrimitive(
                earPoint(0.0058f, -0.22f * earScale, 0.52f * earScale),
                {0.0028f, earScale * 0.14f, earScale * 0.13f}, epi,
                AnatomicalLayer::SkinEpidermis, earRegion, skull, earRot,
                0.0035f));
            add(ellipsoidPrimitive(
                earPoint(0.0048f, -0.42f * earScale, 0.42f * earScale),
                {0.0026f, earScale * 0.12f, earScale * 0.13f}, epi,
                AnatomicalLayer::SkinEpidermis, earRegion, skull, earRot,
                0.0030f));
            addRuntimeDermisPrimitive(ellipsoidPrimitive(
                earPoint(0.0048f, -0.06f * earScale, 0.10f * earScale),
                {0.0010f, earScale * 0.20f, earScale * 0.13f},
                CharacterMaterialStyle::SkinDermis, AnatomicalLayer::SkinDermis,
                earRegion, skull, earRot, 0.0012f));
            addRuntimeDermisPrimitive(ellipsoidPrimitive(
                earPoint(0.0018f, -0.12f * earScale, 0.27f * earScale),
                {0.0020f, 0.0034f, 0.0024f},
                CharacterMaterialStyle::SkinDermis, AnatomicalLayer::SkinDermis,
                earRegion, skull, earRot, 0.0018f));
            add(ellipsoidPrimitive(
                earPoint(0.0022f, -0.84f * earScale, 0.04f * earScale),
                {0.0048f, earScale * 0.24f, earScale * 0.22f}, epi,
                AnatomicalLayer::SkinEpidermis, earRegion, skull, earRot,
                0.006f));
        }

        // ── Mouth: sculpted vermilion lips with Cupid's bow, inner mucosa,
        // modiolus transitions, genuine CSG oral cavity, dental arches,
        // gingiva, tongue and jaw-driven lower lip ──────────────────────────
        {
            const CharacterRegion mouthRegion = CharacterRegion::Mouth;
            const float open = jawOpenAmount;
            const float lipPressFactor = 1.0f - 0.14f * lipCompress;
            const float contactGapScale = 1.0f - 0.94f * speechLipContact;
            const float gap = open * 0.0085f * lipPressFactor *
                              contactGapScale;
            const float mouthScale = 1.0f + 0.08f * mouthWiden -
                                     0.05f * lipRound -
                                     0.03f * lipProtrude -
                                     0.04f * speechLipContact;
            const float baseLeftW = std::abs(lm.oralCommissureLeft.x);
            const float baseRightW = std::abs(lm.oralCommissureRight.x);
            const float leftHalfW = std::max(0.012f,
                baseLeftW * mouthScale + 0.0012f * smileL);
            const float rightHalfW = std::max(0.012f,
                baseRightW * mouthScale + 0.0012f * smileR);
            const auto halfWidthAt = [&](float u) {
                return u >= 0.0f ? u * leftHalfW : u * rightHalfW;
            };
            const float halfW = std::max(leftHalfW, rightHalfW);
            const float mouthY = lm.mouthLineY;
            const float lipZ = lm.lipCenterZ + 0.0030f * lipProtrude +
                               0.0010f * lipRound - 0.0008f * lipCompress -
                               0.0006f * speechLabiodental;
            const float upperBaseY = mouthY + 0.0018f * upperLipRaise -
                                     0.0009f * speechLipContact;
            const float lowerBaseY = mouthY - gap -
                                     0.0020f * lowerLipDepress +
                                     0.0010f * speechLipContact +
                                     0.0022f * speechLabiodental;
            const float cornerLiftLeft =
                0.0080f * smileL + 0.0024f *
                    action(FacialAction::LipCornerRaiseLeft) -
                0.0068f * cornerDepressL + 0.0008f * cheekRaiseL -
                0.0010f * action(FacialAction::Frown);
            const float cornerLiftRight =
                0.0080f * smileR + 0.0024f *
                    action(FacialAction::LipCornerRaiseRight) -
                0.0068f * cornerDepressR + 0.0008f * cheekRaiseR -
                0.0010f * action(FacialAction::Frown);
            const auto cornerLift = [&](float u) {
                const float wl = clamp01(0.5f + 0.5f * u);
                const float lift = glm::mix(cornerLiftRight, cornerLiftLeft,
                                            wl);
                return lift * (u * u) * (0.90f + 0.10f * u * u);
            };
            const float upperHalfBase = lm.upperLipHalfHeight * 0.90f *
                (1.0f - 0.10f * lipCompress + 0.18f * lipRound +
                 0.12f * lipProtrude) * (1.0f + 0.10f * upperLipRaise);
            const float lowerHalfBase = lm.lowerLipHalfHeight * 0.90f *
                (1.0f - 0.08f * lipCompress + 0.16f * lipRound +
                 0.14f * lipProtrude) * (1.0f + 0.12f * lowerLipDepress);
            const float cupidStrength =
                0.55f + 0.45f * std::clamp(legacy(face.orbicularisOris) +
                                           face.philtrumDepth, 0.0f, 1.0f);
            const float lipDepthBase = (0.0024f + 0.0005f *
                std::clamp(legacy(face.orbicularisOris), 0.0f, 1.0f)) *
                (1.0f + 0.12f * lipProtrude + 0.08f * lipRound -
                 0.12f * lipCompress);

            const auto buildLip = [&](bool upper) {
                std::vector<CharacterSweepSample> samples;
                const int count = 21;
                samples.reserve(static_cast<size_t>(count));
                for (int i = 0; i < count; ++i) {
                    const float u = -1.0f + 2.0f * static_cast<float>(i) /
                                               static_cast<float>(count - 1);
                    const float almond = std::max(0.0f, 1.0f - u * u);
                    const float taper = std::pow(almond, upper ? 0.42f : 0.38f);
                    const float halfBase = upper ? upperHalfBase
                                                 : lowerHalfBase;
                    float shape = 1.0f;
                    if (upper) {
                        const float peak = std::exp(-((std::abs(u) - 0.24f) /
                                                       0.14f) *
                                                     ((std::abs(u) - 0.24f) /
                                                       0.14f));
                        const float dip = std::exp(-(u / 0.085f) *
                                                   (u / 0.085f));
                        shape = (0.90f + 0.14f * peak * cupidStrength) *
                                (1.0f - 0.08f * dip * cupidStrength);
                    } else {
                        const float lobe = std::exp(-((std::abs(u) - 0.36f) /
                                                       0.26f) *
                                                     ((std::abs(u) - 0.36f) /
                                                       0.26f));
                        const float cleft = std::exp(-(u / 0.09f) *
                                                     (u / 0.09f));
                        shape = (0.94f + 0.06f * lobe) * (1.0f - 0.04f * cleft);
                    }
                    const float halfH = std::max(0.00075f,
                        halfBase * taper * shape);
                    const float lineY = (upper ? upperBaseY : lowerBaseY) +
                                        cornerLift(u);
                    const float centerY = upper ? lineY + halfH
                                                : lineY - halfH;
                    const float protrudeBulge =
                        (upper ? 0.0014f : 0.0017f) * almond *
                        (0.86f + 0.22f * lipProtrude + 0.10f * lipRound);
                    const float z = lipZ + protrudeBulge -
                                    0.0010f * u * u *
                                        (smileL + smileR) * 0.5f;
                    const float thickness = std::max(0.0009f,
                        lipDepthBase * (0.72f + 0.28f * taper));
                    samples.push_back(st(
                        {halfWidthAt(u), centerY, z}, halfH, thickness,
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                return samples;
            };
            addSweep(buildLip(true), lipStyle,
                     AnatomicalLayer::SkinEpidermis, mouthRegion, skull,
                     0.0045f, 2.05f, 0.55f,
                     CharacterSurfaceGroupId::kLipUpper);
            addSweep(buildLip(false), lipStyle,
                     AnatomicalLayer::SkinEpidermis, mouthRegion, mandible,
                     0.0045f, 2.05f, 0.55f,
                     CharacterSurfaceGroupId::kLipLower);

            // Wet inner vermilion/mucosal transition lines tucked behind the
            // lips (visible only when the mouth opens).
            for (int upper = 1; upper >= 0; --upper) {
                std::vector<CharacterSweepSample> inner;
                for (int i = 0; i < 15; ++i) {
                    const float u = -0.88f +
                        1.76f * static_cast<float>(i) / 14.0f;
                    const float almond = std::max(0.0f, 1.0f - u * u);
                    const float taper = 0.30f + 0.70f *
                        std::pow(almond, 0.35f);
                    const float lineY = (upper ? upperBaseY : lowerBaseY) +
                                        cornerLift(u) +
                                        (upper ? -0.0005f : 0.0005f);
                    inner.push_back(fineSt(
                        {halfWidthAt(u) * 0.94f, lineY,
                         lipZ - 0.0007f + 0.0007f * almond},
                        0.00075f * taper, 0.0009f * taper,
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(inner), CharacterMaterialStyle::Mucosa,
                         AnatomicalLayer::SkinEpidermis, mouthRegion,
                         upper ? skull : mandible, 0.0015f, 2.0f, 0.60f,
                         CharacterSurfaceGroupId::kOralCavity);
            }

            // Modiolus/skin corner transitions and nasolabial continuity.
            for (int s = -1; s <= 1; s += 2) {
                const float lift = s > 0 ? cornerLiftLeft : cornerLiftRight;
                const float cornerHalfW = s > 0 ? leftHalfW : rightHalfW;
                const float sideSmile = s > 0 ? smileL : smileR;
                const glm::vec3 corner(
                    s * cornerHalfW, mouthY + lift, lipZ - 0.0030f);
                add(ellipsoidPrimitive(
                    corner,
                    {0.0032f + 0.0006f * sideSmile,
                     0.0026f, 0.0038f}, epi,
                    AnatomicalLayer::SkinEpidermis, mouthRegion, mandible, id,
                    0.0065f));
                addSweep(curvedSamples(
                             {corner + glm::vec3(s * 0.0015f, 0.0012f,
                                                 -0.0016f),
                              corner + glm::vec3(s * 0.0038f,
                                                 -0.0004f + lift * 0.25f,
                                                 -0.0034f),
                              corner + glm::vec3(s * 0.0055f, -0.0030f,
                                                 -0.0060f)},
                             4, 0.0018f, 0.0021f,
                             glm::vec3(0.0f, 0.0f, 1.0f), {}),
                         epi, AnatomicalLayer::SkinEpidermis, mouthRegion,
                         skull, 0.0065f, 2.05f, 0.65f);
            }

            // Genuine oral cavity cut through the maxilla/mandible skin
            // behind the vermilion; expands with mouth opening and jaw drop.
            const float cavityHalfW = std::max(0.010f, halfW * 0.82f);
            const float cavityYRadius = 0.0022f + 0.0060f * open +
                                        0.0018f *
                                            action(FacialAction::JawOpen) +
                                        0.0012f * speechTeethVisible;
            const float cavityCenterY = mouthY -
                                        0.0010f * action(FacialAction::JawOpen) -
                                        0.0006f * speechLipContact;
            const glm::vec3 cavityCenter(
                0.0f, cavityCenterY, lipZ - 0.0130f);
            addCut(ellipsoidPrimitive(
                cavityCenter,
                {cavityHalfW, cavityYRadius, 0.0200f}, epi,
                AnatomicalLayer::SkinEpidermis, mouthRegion, skull, id,
                0.0012f));

            // Dark recessed oral cavity/pharynx wall behind the teeth;
            // prevents see-through and gives real depth through the carved
            // opening.
            addGrouped(ellipsoidPrimitive(
                {0.0f, mouthY - 0.0010f - 0.0015f * open, lipZ - 0.036f},
                {std::max(halfW * 0.94f, 0.016f),
                 0.0105f + 0.0065f * open +
                     0.0040f * action(FacialAction::JawOpen),
                 0.0110f},
                CharacterMaterialStyle::Mucosa,
                AnatomicalLayer::SkinEpidermis, mouthRegion, skull, id,
                0.0018f), CharacterSurfaceGroupId::kOralCavity);
            addGrouped(ellipsoidPrimitive(
                {0.0f, mouthY + 0.0058f * heightScale + gap * 0.5f,
                 lipZ - 0.029f},
                {std::max(halfW * 0.84f, 0.014f),
                 0.0048f, 0.0090f},
                CharacterMaterialStyle::Mucosa,
                AnatomicalLayer::SkinEpidermis, mouthRegion, skull, id,
                0.0018f), CharacterSurfaceGroupId::kOralCavity);

            // Tongue as a curved muscular sweep on the oral floor. Speech
            // articulation raises/retracts/extends the body and tip while
            // keeping the sweep behind the teeth and inside the oral cavity.
            {
                std::vector<CharacterSweepSample> tongue;
                const float tongueBaseY = mouthY - gap * 0.35f -
                                          0.0105f * heightScale;
                const float tongueY = std::clamp(
                    tongueBaseY + 0.0075f * speechTongueHeight *
                        heightScale - 0.0025f * speechTongueExtension,
                    mouthY - 0.0125f * heightScale,
                    mouthY - 0.0018f * heightScale);
                const float tongueZ = std::clamp(
                    lipZ - 0.0240f + 0.0110f * speechTongueTip +
                        0.0150f * speechTongueExtension -
                        0.0080f * speechTongueRetract,
                    lipZ - 0.0340f, lipZ - 0.0035f);
                for (int k = 0; k < 7; ++k) {
                    const float u = -1.0f +
                        2.0f * static_cast<float>(k) / 6.0f;
                    const float almond = std::max(0.0f, 1.0f - u * u);
                    const float arch = 0.0015f * (1.0f - u * u);
                    const float tipLift = 0.0018f * speechTongueTip * almond;
                    const float tipForward =
                        0.0040f * speechTongueTip * almond +
                        0.0060f * speechTongueExtension * almond;
                    const float bodyLift =
                        0.0020f * speechTongueHeight * almond;
                    tongue.push_back(st(
                        {u * std::max(0.012f, halfW * 0.70f),
                         tongueY + arch + tipLift + bodyLift,
                         tongueZ - 0.0025f * u * u + tipForward},
                        0.0042f * (0.55f + 0.45f * std::sqrt(almond)) *
                            heightScale * (1.0f + 0.10f * open +
                                           0.12f * speechTongueHeight),
                        (0.0066f + 0.0015f * open +
                         0.0020f * speechTongueExtension) * widthScale *
                            (0.55f + 0.45f * std::sqrt(almond)),
                        glm::vec3(0.0f, 0.0f, 1.0f)));
                }
                addSweep(std::move(tongue), CharacterMaterialStyle::Tongue,
                         AnatomicalLayer::TeethGums, mouthRegion, mandible,
                         0.0025f, 2.05f, 0.55f,
                         CharacterSurfaceGroupId::kTongue);
            }
        }
    }


    void buildStaticHandsLayer() {
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const glm::vec3 upZ(0.0f, 0.0f, 1.0f);
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const HandParameters& hand =
                left ? profile.leftHand : profile.rightHand;
            const CharacterRegion handRegion =
                left ? CharacterRegion::LeftHand : CharacterRegion::RightHand;
            const CharacterRegion thumbRegion =
                left ? CharacterRegion::LeftThumb : CharacterRegion::RightThumb;
            const CharacterBoneId wristBone =
                left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist;
            const CharacterBoneId thenarBone =
                boneAtHelper(left, CharacterBoneId::LeftMetacarpal1);
            const CharacterBoneId hypothenarBone =
                boneAtHelper(left, CharacterBoneId::LeftMetacarpal5);
            const glm::vec3 wrist = runtimeRestPos(wristBone);
            const float tHand = profile.fat.sideThickness(handRegion, left);
            const float handF = profile.morphology.handVolume;
            const float pw = hand.palmWidth;
            const float pl = hand.palmLength;
            const float pt = hand.palmThickness;
            const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
            const auto st = [&](const glm::vec3& pos, float w, float d,
                                const glm::vec3& normal) {
                CharacterSweepSample sample;
                sample.position = pos;
                sample.radii = glm::vec2(std::max(w, 0.0015f),
                                         std::max(d, 0.0015f));
                sample.normal = normal;
                return sample;
            };
            const auto addSweep = [&](std::vector<CharacterSweepSample> samples,
                                      CharacterMaterialStyle style,
                                      AnatomicalLayer layer,
                                      CharacterRegion region,
                                      CharacterBoneId bone, float blend,
                                      float power = 2.0f) {
                addRuntimeSkinPrimitive(sweptTubePrimitive(
                    std::move(samples), style, layer, region, bone, blend,
                    power, 1.0f));
            };

            // Wrist carpal transition -> mid palm -> distal metacarpal arc.
            // Superellipse cross-sections give a flatter palm rather than a
            // rounded mitten; the last stations span the MCP fan.
            {
                struct PalmStation { float y, dx, w, d; };
                const PalmStation stations[] = {
                    {wrist.y + 0.010f,  0.004f, 0.024f, 0.020f},
                    {wrist.y - 0.014f,  0.000f, 0.032f, 0.019f},
                    {wrist.y - 0.036f * pl, -0.002f, 0.038f, 0.017f},
                    {wrist.y - 0.060f * pl, -0.005f, 0.044f, 0.015f},
                    {wrist.y - 0.082f * pl, -0.008f, 0.045f, 0.013f},
                    {wrist.y - 0.096f * pl, -0.010f, 0.042f, 0.011f},
                };
                std::vector<CharacterSweepSample> palm;
                for (const PalmStation& a : stations) {
                    palm.push_back(st(
                        {wrist.x + s * a.dx, a.y, 0.001f},
                        (a.w * pw + tHand * 0.22f) * handF,
                        (a.d * pt + tHand * 0.14f) * handF, upZ));
                }
                // Tangent runs down -Y; upZ places width on X, thickness on Z.
                addSweep(std::move(palm), epi, AnatomicalLayer::SkinEpidermis,
                         handRegion, wristBone, 0.016f, 2.45f);
            }

            // Thenar eminence + thumb web, hypothenar pad.
            const float thenarR =
                (0.017f + hand.thenarVolume * 0.009f + tHand * 0.22f) * handF;
            addRuntimeSkinPrimitive(ellipsoidPrimitive(
                wrist + glm::vec3(s * 0.024f, -0.038f, 0.008f),
                {thenarR, 0.030f * pl, thenarR * 0.78f * pt}, epi,
                AnatomicalLayer::SkinEpidermis, thumbRegion, thenarBone,
                rotY(s * -0.16f), 0.014f));
            const float hypoR =
                (0.013f + hand.hypothenarVolume * 0.007f + tHand * 0.18f) *
                handF;
            addRuntimeSkinPrimitive(ellipsoidPrimitive(
                wrist + glm::vec3(-s * 0.024f, -0.050f * pl, 0.005f),
                {hypoR, 0.030f * pl, hypoR * 0.76f * pt}, epi,
                AnatomicalLayer::SkinEpidermis, handRegion, hypothenarBone,
                identity, 0.013f));
            // Thumb base saddle bridge from carpal/thenar to the MCP pad.
            const HandDigitLayout thumbLayout = handDigitRuntime(left, 0);
            {
                std::vector<CharacterSweepSample> web;
                const glm::vec3 a = wrist + glm::vec3(s * 0.026f, -0.046f, 0.007f);
                const glm::vec3 b = thumbLayout.mcp +
                    glm::vec3(-s * 0.004f, 0.016f, 0.002f);
                for (int k = 0; k < 4; ++k) {
                    const float u = static_cast<float>(k) / 3.0f;
                    web.push_back(st(glm::mix(a, b, u),
                                     glm::mix(0.018f, 0.013f, u) * handF,
                                     glm::mix(0.014f, 0.010f, u) * handF,
                                     upZ));
                }
                addSweep(std::move(web), epi, AnatomicalLayer::SkinEpidermis,
                         thumbRegion, thenarBone, 0.010f, 2.15f);
            }

            // Individual digits: superellipse phalanges with subtle knuckle
            // shape, tapered fingertips and independent thumb opposition.
            const float digitScale[5] = {1.15f, 1.02f, 1.00f, 0.95f, 0.86f};
            for (int digit = 0; digit < 5; ++digit) {
                const HandDigitLayout d = handDigitRuntime(left, digit);
                const FingerParameters& fp =
                    hand.fingers[static_cast<size_t>(digit)];
                const float baseR = ((0.0087f * digitScale[digit] * fp.thickness) +
                                     tHand * 0.04f) * handF;
                const glm::vec3 upNormal(0.0f, 0.0f, 1.0f);
                const auto addPhalanx = [&](const glm::vec3& a,
                                            const glm::vec3& b,
                                            float ra, float rb,
                                            CharacterRegion region,
                                            CharacterBoneId bone,
                                            float blend) {
                    std::vector<CharacterSweepSample> stations;
                    const float ts[5] = {0.0f, 0.22f, 0.52f, 0.80f, 1.0f};
                    const float shape[5] = {1.02f, 1.00f, 0.98f, 0.98f, 1.00f};
                    for (int k = 0; k < 5; ++k) {
                        const float u = ts[k];
                        const float r = glm::mix(ra, rb, u) * shape[k];
                        stations.push_back(st(
                            glm::mix(a, b, u), r * 1.04f, r * 0.86f, upNormal));
                    }
                    addSweep(std::move(stations), epi,
                             AnatomicalLayer::SkinEpidermis, region, bone,
                             blend, 2.18f);
                };
                if (d.thumb) {
                    const glm::vec3 p1 = d.mcp + d.dirProx * d.lenProx;
                    const glm::vec3 p2 = d.dip + d.dirDist * d.tipLen;
                    addPhalanx(d.mcp - d.dirProx * 0.006f, p1,
                               baseR * 1.08f, baseR * 0.94f, d.region,
                               d.proximal, 0.0040f);
                    addPhalanx(d.pip - d.dirDist * 0.002f, p2,
                               baseR * 0.93f, baseR * 0.68f, d.region,
                               d.distal, 0.0030f);
                } else {
                    const glm::vec3 p1 = d.mcp + d.dirProx * d.lenProx;
                    const glm::vec3 p2 = d.pip + d.dirMid * d.lenMid;
                    const glm::vec3 p3 = d.dip + d.dirDist * d.tipLen;
                    addPhalanx(d.mcp - d.dirProx * 0.005f, p1,
                               baseR * 1.06f, baseR * 0.93f, d.region,
                               d.proximal, 0.0042f);
                    addPhalanx(d.pip - d.dirMid * 0.001f, p2,
                               baseR * 0.93f, baseR * 0.85f, d.region,
                               d.middle, 0.0034f);
                    addPhalanx(d.dip - d.dirDist * 0.002f, p3,
                               baseR * 0.86f, baseR * 0.66f, d.region,
                               d.distal, 0.0028f);
                }
            }

            // Palmar aponeurosis, flexor tendon arches and palmar fascia
            // remain inspectable in Hand/Tendon/Fascia modes.
            const CharacterMaterialStyle fasciaStyle =
                CharacterMaterialStyle::Fascia;
            const glm::vec3 palmMid = wrist +
                glm::vec3(-s * 0.002f, -0.048f * pl, 0.011f * pt);
            addSweep(curvedSamples(
                         {{wrist.x, wrist.y - 0.016f, 0.011f * pt},
                          palmMid,
                          {wrist.x - s * 0.004f, wrist.y - 0.082f * pl,
                           0.008f * pt}},
                         5, 0.029f * pw, 0.0018f, upZ, {}),
                     fasciaStyle, AnatomicalLayer::FasciaDeep, handRegion,
                     wristBone, 0.0015f, 2.2f);
            for (int arch = 0; arch < 2; ++arch) {
                const float y = wrist.y - (arch == 0 ? 0.030f : 0.062f) * pl;
                const float halfW = (arch == 0 ? 0.032f : 0.038f) * pw;
                std::vector<CharacterSweepSample> samples;
                for (int k = 0; k < 5; ++k) {
                    const float u = -1.0f + 0.5f * static_cast<float>(k);
                    samples.push_back(st(
                        {wrist.x + u * halfW, y - 0.004f * (1.0f - u * u),
                         0.014f * pt + 0.002f * (1.0f - u * u)},
                        0.0020f, 0.0015f, upZ));
                }
                addRuntimeSkinPrimitive(sweptTubePrimitive(
                    std::move(samples), CharacterMaterialStyle::Tendon,
                    AnatomicalLayer::Tendon, handRegion, wristBone, 0.0015f));
            }
            for (int digit = 1; digit < 5; ++digit) {
                const HandDigitLayout d = handDigitRuntime(left, digit);
                const glm::vec3 base = d.mcp +
                    glm::vec3(0.0f, 0.010f, 0.010f * pt);
                const glm::vec3 mid = glm::mix(palmMid, base, 0.55f) +
                    glm::vec3(0.0f, 0.0f, 0.0015f);
                addSweep(curvedSamples(
                             {{palmMid.x + (base.x - palmMid.x) * 0.15f,
                               palmMid.y - 0.008f, palmMid.z},
                              mid, base},
                             4, 0.0052f, 0.0013f, upZ, {}),
                         CharacterMaterialStyle::Tendon,
                         AnatomicalLayer::Tendon, handRegion, wristBone,
                         0.0015f, 2.0f);
            }
            // Subtle dorsal metacarpal tendon ridges (skin relief).
            for (int digit = 1; digit < 5; ++digit) {
                const HandDigitLayout d = handDigitRuntime(left, digit);
                const glm::vec3 origin = runtimeRestPos(d.metacarpal);
                const glm::vec3 mid = glm::mix(origin, d.mcp, 0.55f);
                addSweep(curvedSamples(
                             {{origin.x, origin.y, -0.008f},
                              {mid.x, mid.y, -0.012f},
                              {d.mcp.x, d.mcp.y + 0.006f, -0.010f}},
                             4, 0.0042f * handF, 0.0030f * pt, upZ, {}),
                         epi, AnatomicalLayer::SkinEpidermis, handRegion,
                         wristBone, 0.010f, 2.0f);
            }
            // Thenar/hypothenar fat pads (Fat mode).
            addRuntimeFatPrimitive(ellipsoidPrimitive(
                wrist + glm::vec3(s * 0.024f, -0.040f, 0.006f),
                {0.015f + hand.thenarVolume * 0.008f + tHand * 0.25f,
                 0.023f, 0.010f + tHand * 0.18f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                thumbRegion, thenarBone, identity, 0.004f));
            addRuntimeFatPrimitive(ellipsoidPrimitive(
                wrist + glm::vec3(-s * 0.024f, -0.044f, 0.004f),
                {0.012f + hand.hypothenarVolume * 0.006f + tHand * 0.2f,
                 0.024f, 0.009f + tHand * 0.16f},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                handRegion, hypothenarBone, identity, 0.004f));
        }
    }

    // ── Static feet: continuous heel/arch/ball loft, ankle transition,
    // individual tapered toes and plantar fascia. ─────────────────────────
    void buildStaticFeetLayer() {
        const CharacterMaterialStyle epi = CharacterMaterialStyle::SkinEpidermis;
        const glm::vec3 upY(0.0f, 1.0f, 0.0f);
        const glm::vec3 upZ(0.0f, 0.0f, 1.0f);
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const FootParameters& foot =
                left ? profile.leftFoot : profile.rightFoot;
            const CharacterRegion footRegion =
                left ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot;
            const CharacterBoneId ankleBone =
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
            const CharacterBoneId tarsalBone =
                left ? CharacterBoneId::LeftTarsals
                     : CharacterBoneId::RightTarsals;
            const glm::vec3 ankle = runtimeRestPos(ankleBone);
            const float footX = ankle.x;
            const float tFoot = profile.fat.sideThickness(footRegion, left);
            const float len = foot.lengthScale;
            const float width = foot.widthScale;
            const float arch = foot.archHeight;
            const float heelW = foot.heelWidth;
            const float heelProj = foot.heelProjection;
            const float footF = profile.morphology.footVolume;
            const float jointF = profile.morphology.jointFactor();
            const auto st = [&](const glm::vec3& pos, float w, float h,
                                const glm::vec3& normal) {
                CharacterSweepSample sample;
                sample.position = pos;
                sample.radii = glm::vec2(std::max(w, 0.0018f),
                                         std::max(h, 0.0018f));
                sample.normal = normal;
                return sample;
            };
            const auto addSweep = [&](std::vector<CharacterSweepSample> samples,
                                      CharacterMaterialStyle style,
                                      AnatomicalLayer layer,
                                      CharacterRegion region,
                                      CharacterBoneId bone, float blend,
                                      float power = 2.0f) {
                addRuntimeSkinPrimitive(sweptTubePrimitive(
                    std::move(samples), style, layer, region, bone, blend,
                    power, 1.0f));
            };

            // Heel-to-ball superellipse body. End stations are inset so the
            // swept capsule cap ends at the intended heel/ball landmarks
            // (back of heel ~ -0.065 m, ball ~ +0.128 m).
            const float lift = arch * 0.016f;
            const float midThin = arch * 0.006f;
            {
                struct Station { float z, y, w, h; };
                const Station bodyStations[] = {
                    {-0.052f * len * heelProj, 0.040f,
                     0.025f * width * heelW, 0.035f},
                    {-0.026f * len * heelProj, 0.043f,
                     0.031f * width * heelW, 0.040f},
                    { 0.004f * len, 0.045f + lift,
                     0.035f * width, 0.041f - midThin},
                    { 0.034f * len, 0.044f + lift,
                     0.040f * width, 0.035f - midThin},
                    { 0.060f * len, 0.037f + lift * 0.30f,
                     0.043f * width, 0.028f},
                    { 0.082f * len, 0.031f,
                     0.045f * width, 0.022f},
                    { 0.097f * len, 0.027f,
                     0.043f * width, 0.018f},
                };
                std::vector<CharacterSweepSample> body;
                for (const Station& a : bodyStations) {
                    body.push_back(st(
                        {footX + s * 0.001f, a.y, a.z},
                        (a.w + tFoot * 0.25f) * footF,
                        (a.h + tFoot * 0.18f) * footF, upY));
                }
                addSweep(std::move(body), epi, AnatomicalLayer::SkinEpidermis,
                         footRegion, ankleBone, 0.022f, 2.38f);
            }
            // Rounded calcaneal heel pad (integrated, not a balloon).
            addRuntimeSkinPrimitive(ellipsoidPrimitive(
                {footX, 0.032f, -0.052f * len * heelProj},
                {(0.024f * width * heelW + tFoot * 0.20f) * footF,
                 (0.030f + tFoot * 0.12f) * footF,
                 0.026f * len * heelProj + tFoot * 0.15f},
                epi, AnatomicalLayer::SkinEpidermis, footRegion, ankleBone,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.020f));

            // Longitudinal medial arch and lateral column volumes.
            {
                std::vector<CharacterSweepSample> medial;
                const std::vector<glm::vec3> pts = resamplePath(
                    {{footX - s * 0.016f, 0.030f,
                      -0.038f * len * heelProj},
                     {footX - s * 0.024f * width,
                      0.046f + arch * 0.030f, 0.010f * len},
                     {footX - s * 0.026f * width, 0.026f,
                      0.082f * len}},
                    7);
                for (const glm::vec3& q : pts) {
                    medial.push_back(st(
                        q, (0.016f * width + tFoot * 0.18f) * footF,
                        (0.019f + arch * 0.004f) * footF, upY));
                }
                addSweep(std::move(medial), epi,
                         AnatomicalLayer::SkinEpidermis, footRegion, ankleBone,
                         0.020f, 2.15f);
            }
            {
                std::vector<CharacterSweepSample> lateral;
                const std::vector<glm::vec3> pts = resamplePath(
                    {{footX + s * 0.020f * width, 0.031f,
                      -0.036f * len * heelProj},
                     {footX + s * 0.026f * width, 0.029f, 0.012f * len},
                     {footX + s * 0.030f * width, 0.024f, 0.078f * len}},
                    6);
                for (const glm::vec3& q : pts) {
                    lateral.push_back(st(
                        q, (0.014f * width + tFoot * 0.16f) * footF,
                        0.017f * footF, upY));
                }
                addSweep(std::move(lateral),
                         CharacterMaterialStyle::Fascia,
                         AnatomicalLayer::FasciaDeep, footRegion, ankleBone,
                         0.018f, 2.10f);
            }
            // Transverse metatarsal arch across the ball.
            {
                std::vector<CharacterSweepSample> band;
                for (int k = 0; k < 5; ++k) {
                    const float u = -1.0f + 0.5f * static_cast<float>(k);
                    const float x = footX + s * u * 0.042f * width * footF;
                    const float y = 0.026f - 0.004f * (1.0f - u * u) -
                                    arch * 0.003f;
                    band.push_back(st({x, y, 0.090f * len},
                                      0.0090f * width * footF,
                                      0.0070f * width * footF, upY));
                }
                addSweep(std::move(band), CharacterMaterialStyle::Fascia,
                         AnatomicalLayer::FasciaDeep, footRegion, ankleBone,
                         0.016f, 2.10f);
            }
            // Ankle/instep transition from the tapered lower leg.
            {
                struct Station { float y, z, w, d; };
                const Station ankleStations[] = {
                    {ankle.y + 0.060f, -0.004f, 0.029f, 0.033f},
                    {ankle.y + 0.032f,  0.000f, 0.031f, 0.038f},
                    {ankle.y + 0.010f,  0.006f, 0.034f, 0.044f},
                    {ankle.y - 0.012f,  0.015f, 0.038f, 0.050f},
                };
                std::vector<CharacterSweepSample> transition;
                for (const Station& a : ankleStations) {
                    transition.push_back(st(
                        {footX, a.y, a.z},
                        (a.w * width + tFoot * 0.20f) * footF,
                        (a.d + tFoot * 0.18f) * footF, upZ));
                }
                addSweep(std::move(transition), epi,
                         AnatomicalLayer::SkinEpidermis, footRegion, ankleBone,
                         0.028f, 2.20f);
            }
            // Medial/lateral malleoli landmarks.
            addRuntimeSkinPrimitive(ellipsoidPrimitive(
                {footX - s * 0.028f, ankle.y + 0.010f, -0.002f},
                {0.0075f * jointF, 0.013f * jointF, 0.011f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, footRegion, ankleBone,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.016f));
            addRuntimeSkinPrimitive(ellipsoidPrimitive(
                {footX + s * 0.030f * width, ankle.y + 0.006f, -0.005f},
                {0.0070f * jointF, 0.012f * jointF, 0.010f * jointF}, epi,
                AnatomicalLayer::SkinEpidermis, footRegion, ankleBone,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.016f));

            // Individual toes with superellipse cross-sections, hallux width
            // and dorsal bone / plantar pad offset for ground contact.
            for (int toe = 0; toe < 5; ++toe) {
                const FootToeLayout t = footToeRuntime(left, toe);
                const float baseW =
                    ((toe == 0 ? 0.0100f
                               : std::max(0.0066f,
                                          0.0074f - 0.00030f * toe)) *
                         width + tFoot * 0.05f) * footF;
                const float verticalR = std::max(baseW * 1.22f, 0.0078f);
                const auto addToeSeg = [&](const glm::vec3& a,
                                           const glm::vec3& b,
                                           float wa, float wb,
                                           CharacterRegion region,
                                           CharacterBoneId bone,
                                           float blend) {
                    std::vector<CharacterSweepSample> stations;
                    const float ts[5] = {0.0f, 0.24f, 0.55f, 0.82f, 1.0f};
                    const float bulge[5] = {1.04f, 1.00f, 0.98f, 1.00f, 1.04f};
                    for (int k = 0; k < 5; ++k) {
                        const float u = ts[k];
                        const float w = glm::mix(wa, wb, u) * bulge[k];
                        const float h = std::max(w * 1.22f, 0.0078f);
                        glm::vec3 pos = glm::mix(a, b, u);
                        pos.y -= h * 0.68f;
                        stations.push_back(st(pos, w, h, upY));
                    }
                    addSweep(std::move(stations), epi,
                             AnatomicalLayer::SkinEpidermis, region, bone,
                             blend, 2.05f);
                };
                if (t.hallux) {
                    const glm::vec3 p1 = t.mtp + t.dirProx * t.lenProx;
                    const glm::vec3 p2 = t.dip + t.dirDist * t.tipLen;
                    addToeSeg(t.mtp - t.dirProx * 0.008f, p1,
                              baseW * 1.06f, baseW * 0.98f, t.region,
                              t.proximal, 0.0036f);
                    addToeSeg(t.dip - t.dirDist * 0.003f, p2,
                              baseW * 0.94f, baseW * 0.84f, t.region,
                              t.distal, 0.0032f);
                } else {
                    const glm::vec3 p1 = t.mtp + t.dirProx * t.lenProx;
                    const glm::vec3 p2 = t.pip + t.dirMid * t.lenMid;
                    const glm::vec3 p3 = t.dip + t.dirDist * t.tipLen;
                    addToeSeg(t.mtp - t.dirProx * 0.008f, p1,
                              baseW * 1.05f, baseW * 0.97f, t.region,
                              t.proximal, 0.0034f);
                    addToeSeg(t.pip - t.dirMid * 0.002f, p2,
                              baseW * 0.96f, baseW * 0.93f, t.region,
                              t.middle, 0.0030f);
                    addToeSeg(t.dip - t.dirDist * 0.002f, p3,
                              baseW * 0.92f, baseW * 0.82f, t.region,
                              t.distal, 0.0028f);
                }
                (void)verticalR;
            }
            // Plantar fascia band and heel fat chamber.
            addSweep(curvedSamples(
                         {{footX, 0.010f, -0.040f * len * heelProj},
                          {footX, 0.012f + arch * 0.014f, 0.012f * len},
                          {footX, 0.010f, 0.072f * len}},
                         6, 0.030f * width, 0.0018f, upY, {}),
                     CharacterMaterialStyle::Fascia,
                     AnatomicalLayer::FasciaDeep, footRegion, ankleBone,
                     0.0015f, 2.2f);
            addRuntimeFatPrimitive(ellipsoidPrimitive(
                {footX, 0.016f, -0.036f * len * heelProj},
                {(0.027f * width * heelW + tFoot * 0.18f) * footF,
                 0.012f, 0.026f * len * heelProj},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                footRegion, ankleBone,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.005f));
            addRuntimeFatPrimitive(ellipsoidPrimitive(
                {footX, 0.014f, 0.070f * len},
                {(0.037f * width + tFoot * 0.18f) * footF, 0.010f,
                 0.028f * len},
                CharacterMaterialStyle::Fat, AnatomicalLayer::SubcutaneousFat,
                footRegion, tarsalBone,
                glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.005f));
        }
    }

    // ── Nails: conformal curved plate + bed/root + proximal/lateral skin
    // folds + cuticle/eponychium + hyponychium per digit. Each plate is one
    // analytic CurvedPlate SDF wrapping the dorsal digit surface (doubly
    // curved superellipse planform instead of a flat floating slab);
    // surrounding structures use skin/dermis layers so the exact
    // one-nail-plate-per-digit contract stays intact. ─────────────────────
    void buildStaticNailsLayer() {
        struct NailBuild {
            CharacterRegion region = CharacterRegion::LeftHand;
            CharacterBoneId distalBone = CharacterBoneId::LeftIndexDistal;
            glm::vec3 along{0.0f, -1.0f, 0.0f};
            glm::vec3 dorsal{0.0f, 0.0f, -1.0f};
            glm::vec3 centerBase{0.0f};
            glm::vec3 centerOffset{0.0f};
            float halfLength = 0.004f;
            float halfWidth = 0.003f;
            float halfThickness = 0.00035f;
            float transverseCurvature = 0.18f;
            float longitudinalCurvature = 0.055f;
            float superellipse = 2.55f;
            float distalTaper = 0.88f;
            float bedFraction = 0.74f;
            float skinHeight = 0.005f;
            float skinWidth = 0.006f;
            float skinPower = 2.18f;
            float protrusion = 0.00022f;
            bool toe = false;
            bool bigToe = false;
        };
        const auto buildNail = [&](const NailBuild& n, int digit, bool left) {
            const glm::vec3 along = glm::normalize(n.along);
            glm::vec3 dorsal = n.dorsal - along * glm::dot(n.dorsal, along);
            if (glm::length(dorsal) < 1.0e-6f)
                dorsal = glm::vec3(0.0f, 1.0f, 0.0f) -
                         along * along.y;
            if (glm::length(dorsal) < 1.0e-6f) dorsal = glm::vec3(0.0f, 0.0f, 1.0f);
            dorsal = glm::normalize(dorsal);
            const glm::vec3 lateral = glm::normalize(glm::cross(along, dorsal));
            const glm::vec3 anchor = n.centerBase + n.centerOffset;
            const glm::quat plateRot = glm::normalize(
                glm::quat_cast(glm::mat3(lateral, along, dorsal)));
            // Approximate dorsal skin surface around the digit axis (wrapped
            // superellipse cross-section) used for folds/cuticle/bed
            // conformity and conservative skin-height matching.
            const auto surfacePoint = [&](float u, float s) {
                const float lat = u * n.halfWidth * 1.02f;
                const float frac = std::clamp(
                    std::abs(lat) / std::max(n.skinWidth, 1.0e-5f),
                    0.0f, 0.985f);
                const float drop = n.skinHeight * (1.0f - std::pow(
                    std::max(0.0f, 1.0f - std::pow(frac, n.skinPower)),
                    1.0f / n.skinPower));
                return anchor + lateral * lat + along * (s * n.halfLength) +
                       dorsal * (n.skinHeight - drop);
            };
            const auto offsetPoint = [&](float u, float s, float dorsalOffset) {
                return surfacePoint(u, s) + dorsal * dorsalOffset;
            };
            const uint32_t nailSlot = static_cast<uint32_t>(
                (left ? 0 : 10) + (n.toe ? 5 : 0) + digit);
            const float plateLift = n.halfThickness * 0.55f +
                                    n.protrusion * 0.30f;
            const glm::vec3 plateCenter =
                anchor + dorsal * (n.skinHeight + plateLift);
            const float power = std::clamp(n.superellipse, 2.0f, 4.0f);
            const float ct = std::clamp(n.transverseCurvature, 0.0f, 0.45f);
            const float cl = std::clamp(n.longitudinalCurvature, 0.0f, 0.35f);
            const auto plateMidZ = [&](float x, float y) {
                return -(ct / std::max(n.halfWidth, 1.0e-4f)) * x * x -
                       (cl / std::max(n.halfLength, 1.0e-4f)) * y * y;
            };
            const auto plateSurfacePoint = [&](float u, float s,
                                               float offset) {
                const float x = u * n.halfWidth;
                const float y = s * n.halfLength;
                return plateCenter + lateral * x + along * y +
                       dorsal * (plateMidZ(x, y) + offset);
            };

            // CurvedPlate: thin doubly-curved keratin plate wrapping the
            // dorsal digit. Transverse/longitudinal curvature, superellipse
            // silhouette, distal free-edge taper, variable profile thickness
            // and rounded rim are evaluated analytically by one primitive.
            CharacterPrimitive platePrim;
            platePrim.kind = CharacterPrimitiveKind::CurvedPlate;
            platePrim.center = plateCenter;
            platePrim.rotation = plateRot;
            platePrim.radii = glm::vec3(n.halfWidth, n.halfLength,
                                        n.halfThickness);
            platePrim.curvature = glm::vec2(ct, cl);
            platePrim.profilePower = power;
            platePrim.sweepCapScale = std::clamp(n.distalTaper, 0.45f, 1.10f);
            platePrim.bevel = std::clamp(n.halfThickness * 0.48f, 0.00005f,
                                         0.00022f);
            platePrim.style = CharacterMaterialStyle::Nail;
            platePrim.layer = AnatomicalLayer::Nails;
            platePrim.region = n.region;
            platePrim.bone = n.distalBone;
            platePrim.blendRadius = 0.00025f;
            platePrim.surfaceGroup = CharacterSurfaceGroupId::kNailBase;
            platePrim.surfaceSubId = nailSlot;
            addRuntimeSkinPrimitive(platePrim);

            // Conformal nail bed/matrix beneath the plate from the proximal
            // root to the hyponychium; shorter than the plate so the distal
            // free edge remains unsupported keratin.
            {
                const float bedFraction = std::clamp(n.bedFraction, 0.55f,
                                                     0.92f);
                const float bedHalf = n.halfLength * bedFraction;
                const glm::vec3 bedCenter =
                    plateCenter + along * (bedHalf - n.halfLength) -
                    dorsal * (n.halfThickness * 0.82f);
                CharacterPrimitive bed;
                bed.kind = CharacterPrimitiveKind::CurvedPlate;
                bed.center = bedCenter;
                bed.rotation = plateRot;
                bed.radii = glm::vec3(n.halfWidth * 0.97f, bedHalf,
                                      n.halfThickness * 0.34f);
                bed.curvature = glm::vec2(ct * 0.94f, cl * 0.80f);
                bed.profilePower = power;
                bed.sweepCapScale = std::clamp(n.distalTaper, 0.45f, 1.10f);
                bed.bevel = std::clamp(n.halfThickness * 0.30f, 0.00004f,
                                       0.00014f);
                bed.style = CharacterMaterialStyle::SkinDermis;
                bed.layer = AnatomicalLayer::SkinDermis;
                bed.region = n.region;
                bed.bone = n.distalBone;
                bed.blendRadius = 0.0f;
                addRuntimeDermisPrimitive(bed);
            }

            // Continuous proximal fold wrapping into both lateral nail folds.
            // Subtle radius, follows the curved digit surface; path runs from
            // the distal lateral corners around the proximal root.
            {
                const float foldR = std::clamp(
                    n.halfWidth * (n.toe ? 0.070f : 0.078f),
                    0.00026f, 0.00048f);
                const float lift = n.halfThickness * 0.22f;
                const std::vector<glm::vec3> foldPath = {
                    offsetPoint(-1.04f, 0.76f, lift),
                    offsetPoint(-1.09f, 0.30f, lift * 1.2f),
                    offsetPoint(-1.07f, -0.34f, lift * 1.4f),
                    offsetPoint(-0.78f, -0.94f, lift * 1.6f),
                    offsetPoint(-0.30f, -1.08f, lift * 1.8f),
                    offsetPoint(0.0f, -1.12f, lift * 1.9f),
                    offsetPoint(0.30f, -1.08f, lift * 1.8f),
                    offsetPoint(0.78f, -0.94f, lift * 1.6f),
                    offsetPoint(1.07f, -0.34f, lift * 1.4f),
                    offsetPoint(1.09f, 0.30f, lift * 1.2f),
                    offsetPoint(1.04f, 0.76f, lift)};
                const std::vector<glm::vec3> foldPts =
                    resamplePath(foldPath, 11);
                std::vector<CharacterSweepSample> fold;
                fold.reserve(foldPts.size());
                for (size_t i = 0; i < foldPts.size(); ++i) {
                    const float t = foldPts.size() > 1
                        ? static_cast<float>(i) /
                              static_cast<float>(foldPts.size() - 1)
                        : 0.5f;
                    const float endTaper =
                        0.70f + 0.30f * std::sin(kPi * std::clamp(t, 0.0f,
                                                                  1.0f));
                    CharacterSweepSample sample;
                    sample.position = foldPts[i];
                    sample.radii = glm::vec2(
                        std::max(foldR * endTaper, 0.00016f),
                        std::max(foldR * 0.72f * endTaper, 0.00012f));
                    sample.normal = dorsal;
                    fold.push_back(sample);
                }
                addRuntimeSkinPrimitive(sweptTubePrimitive(
                    std::move(fold), CharacterMaterialStyle::SkinEpidermis,
                    AnatomicalLayer::SkinEpidermis, n.region, n.distalBone,
                    0.0009f, 2.0f, 0.55f));
            }

            // Cuticle / eponychium: thin translucent keratin rim flowing from
            // the proximal fold over the root edge of the curved plate.
            {
                std::vector<CharacterSweepSample> cuticle;
                const int cuticleSamples = 7;
                const float cuticleZ = n.halfThickness * 0.52f;
                for (int i = 0; i < cuticleSamples; ++i) {
                    const float u = -0.84f + 1.68f *
                        static_cast<float>(i) /
                        static_cast<float>(cuticleSamples - 1);
                    const float arch = 1.0f -
                        0.35f * (u * u);
                    CharacterSweepSample sample;
                    sample.position = plateSurfacePoint(u, -0.87f,
                                                        cuticleZ * arch);
                    sample.radii = glm::vec2(
                        std::max(n.halfLength * 0.050f, 0.00014f),
                        std::max(n.halfThickness * 0.22f, 0.00007f));
                    sample.normal = dorsal;
                    cuticle.push_back(sample);
                }
                CharacterPrimitive cuticlePrim = sweptTubePrimitive(
                    std::move(cuticle), CharacterMaterialStyle::Nail,
                    AnatomicalLayer::SkinEpidermis, n.region, n.distalBone,
                    0.00022f, 2.0f, 0.45f);
                cuticlePrim.surfaceGroup = CharacterSurfaceGroupId::kNailBase;
                cuticlePrim.surfaceSubId = nailSlot;
                addRuntimeSkinPrimitive(cuticlePrim);
            }

            // Hyponychium: subtle dermis seal beneath the distal bed/free-edge
            // transition so plate and fingertip skin meet without a gap.
            {
                const float freeStart =
                    2.0f * std::clamp(n.bedFraction, 0.55f, 0.92f) - 1.0f;
                const float hypoZ = -n.halfThickness * 0.78f;
                std::vector<CharacterSweepSample> hypo;
                const float hypoUs[5] = {-0.70f, -0.34f, 0.0f, 0.34f, 0.70f};
                for (float u : hypoUs) {
                    CharacterSweepSample sample;
                    sample.position = plateSurfacePoint(
                        u, clamp01(freeStart + 0.04f), hypoZ);
                    sample.radii = glm::vec2(
                        std::max(n.halfLength * 0.050f, 0.00014f),
                        std::max(n.halfThickness * 0.30f, 0.00009f));
                    sample.normal = dorsal;
                    hypo.push_back(sample);
                }
                addRuntimeDermisPrimitive(sweptTubePrimitive(
                    std::move(hypo), CharacterMaterialStyle::SkinDermis,
                    AnatomicalLayer::SkinDermis, n.region, n.distalBone,
                    0.0f, 2.0f, 0.50f));
            }
        };

        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const HandParameters& hand =
                left ? profile.leftHand : profile.rightHand;
            const FootParameters& foot =
                left ? profile.leftFoot : profile.rightFoot;
            const float digitScale[5] = {1.15f, 1.02f, 1.00f, 0.95f, 0.86f};
            const float tHand =
                profile.fat.sideThickness(left ? CharacterRegion::LeftHand
                                               : CharacterRegion::RightHand,
                                          left);
            const float handF = profile.morphology.handVolume;
            const float handFreeEdge = clamp01(hand.nailFreeEdge);
            for (int digit = 0; digit < 5; ++digit) {
                const HandDigitLayout d = handDigitRuntime(left, digit);
                const FingerParameters& fp =
                    hand.fingers[static_cast<size_t>(digit)];
                const float baseR =
                    ((0.0087f * digitScale[digit] * fp.thickness) +
                     tHand * 0.04f) * handF;
                const glm::vec3 dir = glm::normalize(d.dirDist);
                glm::vec3 dorsal = glm::normalize(glm::vec3(0.0f, 0.0f, -1.0f) -
                    dir * glm::dot(glm::vec3(0.0f, 0.0f, -1.0f), dir));
                if (glm::length(dorsal) < 1.0e-5f)
                    dorsal = glm::vec3(0.0f, 0.0f, -1.0f);
                NailBuild n;
                n.region = d.region;
                n.distalBone = d.distal;
                n.along = dir;
                n.dorsal = dorsal;
                n.toe = false;
                n.bigToe = false;
                const float nailDigitWidth[5] = {1.08f, 1.00f, 0.98f,
                                                 0.93f, 0.84f};
                const float nailDigitLength[5] = {0.96f, 1.00f, 1.03f,
                                                  0.98f, 0.90f};
                const float digitCurvature[5] = {0.92f, 1.00f, 1.04f,
                                                 0.98f, 0.88f};
                n.halfLength = std::max(
                    0.0018f,
                    (0.0028f + hand.nailLength * 0.0033f) *
                        fp.lengthScale * nailDigitLength[digit] +
                        (0.00025f + handFreeEdge * 0.0011f) *
                            (0.90f + 0.10f * fp.lengthScale));
                n.halfWidth = (0.0031f + hand.nailWidth * 0.0020f) *
                    (0.76f + 0.24f * fp.thickness) *
                    nailDigitWidth[digit] * (0.88f + 0.12f * handF);
                n.halfThickness = (0.00022f +
                                   hand.nailThickness * 0.00020f +
                                   hand.nailLength * 0.00006f) *
                    (0.88f + 0.12f * fp.thickness) *
                    (digit == 0 ? 1.08f : 1.0f);
                n.transverseCurvature = std::clamp(
                    (0.10f + hand.nailTransverseCurvature * 0.16f) *
                        digitCurvature[digit], 0.0f, 0.45f);
                n.longitudinalCurvature = std::clamp(
                    (0.022f + hand.nailLongitudinalCurvature * 0.065f) *
                        (0.92f + 0.10f * digitCurvature[digit]), 0.0f,
                    0.35f);
                n.superellipse = 2.45f +
                    (digit == 0 ? 0.18f : digit == 4 ? 0.20f : 0.10f);
                n.distalTaper = std::clamp(
                    0.93f - 0.10f * handFreeEdge +
                        (digit == 0 ? 0.02f : 0.0f),
                    0.45f, 1.10f);
                n.bedFraction = std::clamp(0.88f - 0.26f * handFreeEdge,
                                           0.58f, 0.90f);
                n.centerBase = d.dip +
                    dir * (d.tipLen * (0.50f + 0.08f * handFreeEdge));
                n.centerOffset = -dir * (d.tipLen * 0.015f);
                // Match the actual distal phalanx skin loft radius at the
                // nail station so the curved plate conforms to the dorsal
                // digit surface instead of floating or cutting through it.
                {
                    const glm::vec3 na = (d.thumb ? d.pip : d.dip) -
                                         dir * 0.002f;
                    const glm::vec3 nb = d.dip + dir * d.tipLen;
                    const float ra = baseR * (d.thumb ? 0.93f : 0.86f);
                    const float rb = baseR * (d.thumb ? 0.68f : 0.66f);
                    const glm::vec3 axis = nb - na;
                    const float axisLen2 = std::max(glm::dot(axis, axis),
                                                    1.0e-8f);
                    const float u = std::clamp(
                        glm::dot(n.centerBase + n.centerOffset - na, axis) /
                            axisLen2, 0.0f, 1.0f);
                    const float rLocal = glm::mix(ra, rb, u) * 0.98f;
                    n.skinHeight = rLocal * 0.86f;
                    n.skinWidth = rLocal * 1.04f;
                }
                n.skinPower = 2.18f;
                n.protrusion = 0.00018f + 0.00008f * hand.nailThickness;
                buildNail(n, digit, left);
            }
            const float tFoot =
                profile.fat.sideThickness(left ? CharacterRegion::LeftFoot
                                               : CharacterRegion::RightFoot,
                                          left);
            const float width = foot.widthScale;
            const float footF = profile.morphology.footVolume;
            const float footFreeEdge = clamp01(foot.nailFreeEdge);
            for (int toe = 0; toe < 5; ++toe) {
                const FootToeLayout t = footToeRuntime(left, toe);
                const float baseW =
                    ((toe == 0 ? 0.0100f
                               : std::max(0.0066f,
                                          0.0074f - 0.00030f * toe)) *
                         width + tFoot * 0.05f) * footF;
                const glm::vec3 dir = glm::normalize(t.dirDist);
                glm::vec3 dorsal = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) -
                    dir * glm::dot(glm::vec3(0.0f, 1.0f, 0.0f), dir));
                if (glm::length(dorsal) < 1.0e-5f)
                    dorsal = glm::vec3(0.0f, 1.0f, 0.0f);
                NailBuild n;
                n.region = t.region;
                n.distalBone = t.distal;
                n.along = dir;
                n.dorsal = dorsal;
                n.toe = true;
                n.bigToe = toe == 0;
                const float toeLenScale =
                    foot.toeLengthScale[static_cast<size_t>(toe)];
                const float lesserToeScale =
                    toe == 0 ? 1.0f : (1.0f - 0.11f * static_cast<float>(toe));
                n.halfLength = std::max(
                    0.0015f,
                    ((toe == 0 ? 0.0026f : 0.0021f) +
                     foot.nailLength * (toe == 0 ? 0.0024f : 0.0018f)) *
                        toeLenScale *
                        (toe == 0 ? 1.0f : 0.96f - 0.05f * toe) +
                        (0.00018f +
                         footFreeEdge * (toe == 0 ? 0.0014f : 0.0009f)) *
                            (0.90f + 0.10f * toeLenScale));
                n.halfWidth = ((toe == 0 ? 0.0050f : 0.0026f) +
                               foot.nailWidth *
                                   (toe == 0 ? 0.0016f : 0.0012f)) *
                               (0.92f + 0.08f * width) * lesserToeScale;
                n.halfThickness =
                    (0.00024f + foot.nailThickness * 0.00018f +
                     foot.nailLength * 0.00006f) *
                    (toe == 0 ? 1.32f : 0.92f) *
                    (toe == 0 ? 1.0f : footF);
                n.transverseCurvature = std::clamp(
                    (0.09f + foot.nailTransverseCurvature * 0.15f) *
                        (toe == 0 ? 1.02f : 0.82f), 0.0f, 0.45f);
                n.longitudinalCurvature = std::clamp(
                    (0.018f + foot.nailLongitudinalCurvature * 0.050f) *
                        (toe == 0 ? 1.10f : 0.84f), 0.0f, 0.35f);
                n.superellipse = toe == 0 ? 2.65f : 2.80f;
                n.distalTaper = std::clamp(
                    0.90f - 0.10f * footFreeEdge +
                        (toe == 0 ? 0.015f : 0.0f), 0.45f, 1.10f);
                n.bedFraction = std::clamp(0.88f - 0.24f * footFreeEdge,
                                           0.58f, 0.90f);
                n.centerBase = t.dip +
                    dir * (t.tipLen * (0.50f + 0.08f * footFreeEdge));
                n.centerOffset = -dir * (t.tipLen *
                    (toe == 0 ? 0.010f : 0.015f));
                // Match the distal toe loft's actual superellipse radius at
                // the nail station.
                {
                    const glm::vec3 na = t.dip - dir * 0.003f;
                    const glm::vec3 nb = t.dip + dir * t.tipLen;
                    const float wa = toe == 0 ? baseW * 0.94f : baseW * 0.92f;
                    const float wb = toe == 0 ? baseW * 0.84f : baseW * 0.82f;
                    const glm::vec3 axis = nb - na;
                    const float axisLen2 = std::max(glm::dot(axis, axis),
                                                    1.0e-8f);
                    const float u = std::clamp(
                        glm::dot(n.centerBase + n.centerOffset - na, axis) /
                            axisLen2, 0.0f, 1.0f);
                    const float wLocal = glm::mix(wa, wb, u);
                    const float hLocal = std::max(wLocal * 1.22f, 0.0078f);
                    n.skinHeight = hLocal * 0.32f;
                    n.skinWidth = wLocal;
                }
                n.skinPower = 2.05f;
                n.protrusion = 0.00020f + 0.00008f * foot.nailThickness;
                buildNail(n, toe, left);
            }
        }
    }

    // ── Hair cap: smooth scalp coverage with a natural hairline ────────
    // The legacy nine-lobe SDF cap is retained as the far-LOD coverage and
    // underlay for the compact detailed strand block. Its lobes now respond
    // continuously to the Task 05 hairline height, temporal recession, crown
    // coverage, sideburn length and hairline asymmetry controls (neutral
    // defaults preserve the historical silhouette and bounds). No unrelated
    // mesh/disconnected geometry is introduced: every lobe overlaps the
    // cranium/neighbouring lobes to keep one continuous hairline surface.
    void buildStaticHairLayer() {
        const CharacterRegion head = CharacterRegion::Head;
        const CharacterBoneId skull = CharacterBoneId::Skull;
        const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
        const HairBiologyProfile& hair = profile.hair;
        const float hairlineShift = hair.hairlineHeight - 0.50f;
        const float recess = std::clamp(hair.temporalRecession, 0.0f, 1.0f);
        const float crown = std::clamp(hair.crownCoverage, 0.0f, 1.0f);
        const float sideburn = std::clamp(hair.sideburnLength, 0.0f, 1.0f);
        const float asym = std::clamp(hair.asymmetry, 0.0f, 1.0f);
        const float shape = std::clamp(hair.hairlineShape, 0.0f, 1.0f);
        const float crownScale = 0.88f + 0.16f * crown;
        const float fringeScale = 0.86f + 0.18f * hairlineShift;
        const auto add = [&](const CharacterPrimitive& p) {
            addRuntimeSkinPrimitive(p);
        };
        add(ellipsoidPrimitive(
            {0.0f, 1.700f + 0.003f * hairlineShift, -0.026f -
                 0.004f * hairlineShift},
            {0.0745f, 0.050f, 0.074f},
            CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing, head,
            skull, identity, 0.018f));
        add(ellipsoidPrimitive(
            {0.0f, 1.666f, -0.050f - 0.002f * (crown - 0.85f)},
            {0.066f, 0.050f, 0.043f * crownScale},
            CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing, head,
            skull, identity, 0.018f));
        add(ellipsoidPrimitive(
            {0.0f, 1.726f, 0.010f},
            {0.062f, 0.022f, 0.062f * crownScale},
            CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing, head,
            skull, identity, 0.018f));
        // Soft central forelock avoids a straight bowl edge; hairlineShape
        // 0 (rounded) .. 1 (angular/M-shaped) raises the temples relative to
        // the central forelock for a natural non-horizontal hairline.
        add(ellipsoidPrimitive(
            {0.0f, 1.712f - 0.002f * hairlineShift - 0.009f * shape,
             0.038f - 0.010f * hairlineShift},
            {0.032f, 0.014f * fringeScale, 0.026f},
            CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing, head,
            skull, rotX(-0.20f), 0.020f));
        for (int s = -1; s <= 1; s += 2) {
            const float widthAsym =
                1.0f + (s > 0 ? 1.0f : -1.0f) * asym * 0.06f;
            const float tScale = 1.0f - 0.18f * recess;
            add(ellipsoidPrimitive(
                {s * 0.030f, 1.720f - 0.0025f * hairlineShift +
                                0.014f * shape + 0.004f * recess,
                 0.030f - 0.010f * hairlineShift + 0.003f * recess},
                {0.032f * fringeScale, 0.022f * (0.92f + 0.08f * hairlineShift),
                 0.030f * (1.0f - 0.12f * recess)},
                CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing,
                head, skull, rotY(s * -0.16f), 0.018f));
            add(ellipsoidPrimitive(
                {s * 0.064f * (0.94f + 0.06f * tScale) * widthAsym,
                 1.659f + 0.003f * hairlineShift * (s > 0 ? 1.0f : -1.0f),
                 -0.008f},
                {0.011f * tScale, (0.036f + 0.004f * hairlineShift) * tScale,
                 0.043f * tScale},
                CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing,
                head, skull, identity, 0.016f));
            // Sideburn transition lobe: kept just inside the cheek/ear
            // surface so it steers the continuous hairline mask without
            // poking an isolated cap patch through the facial skin; the
            // detailed sideburn fibres cover the actual sideburn area.
            add(ellipsoidPrimitive(
                {s * 0.055f * widthAsym,
                 1.647f - 0.004f * sideburn + 0.006f * recess,
                 -0.001f},
                {0.005f, 0.020f + 0.010f * sideburn, 0.014f},
                CharacterMaterialStyle::Hair, AnatomicalLayer::HairClothing,
                head, skull, rotY(s * 0.08f), 0.012f));
        }
    }

    // ── Dynamic muscles ────────────────────────────────────────────────
    float facialActivation(const MuscleDefinition& def) const {
        std::string base = def.id;
        if (base.rfind("muscle.", 0) == 0) base = base.substr(7);
        const size_t dot = base.rfind('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        const FacialParameters& f = profile.face;
        const bool left = def.id.find(".left") != std::string::npos;
        const auto a = [&](FacialAction action) { return f.facialAction(action); };
        const auto mx = [](std::initializer_list<float> values) {
            float v = 0.0f;
            for (float x : values) v = std::max(v, x);
            return clamp01(v);
        };
        const bool actionDriven = f.hasActiveFacialActions();
        const auto legacy = [&](float value) {
            return actionDriven ? 0.0f : value;
        };
        if (base == "frontalis")
            return mx({legacy(f.frontalis),
                left ? a(FacialAction::BrowRaiseLeft) : a(FacialAction::BrowRaiseRight),
                left ? a(FacialAction::InnerBrowRaiseLeft) : a(FacialAction::InnerBrowRaiseRight),
                left ? a(FacialAction::OuterBrowRaiseLeft) : a(FacialAction::OuterBrowRaiseRight)});
        if (base == "temporalis")
            return mx({legacy(f.temporalis), 0.5f * a(FacialAction::JawTension),
                       0.4f * a(FacialAction::JawClose),
                       0.4f * a(FacialAction::Chew)});
        if (base == "corrugator_supercilii")
            return mx({left ? a(FacialAction::BrowLowerLeft) : a(FacialAction::BrowLowerRight),
                       a(FacialAction::BrowFurrow)});
        if (base == "procerus")
            return mx({a(FacialAction::BrowFurrow),
                       0.8f * a(FacialAction::NoseWrinkle),
                       0.4f * a(FacialAction::NasalCompression)});
        if (base == "orbicularis_oculi")
            return mx({legacy(f.orbicularisOculi),
                       left ? a(FacialAction::BlinkLeft) : a(FacialAction::BlinkRight),
                       left ? a(FacialAction::EyelidCloseLeft) : a(FacialAction::EyelidCloseRight),
                       left ? a(FacialAction::SquintLeft) : a(FacialAction::SquintRight),
                       0.6f * a(FacialAction::EyeTension),
                       0.25f * a(FacialAction::WideEyes)});
        if (base == "nasalis")
            return mx({legacy(f.nasalis),
                       left ? a(FacialAction::NostrilFlareLeft) : a(FacialAction::NostrilFlareRight),
                       a(FacialAction::NoseWrinkle), a(FacialAction::NasalCompression)});
        if (base == "levator_labii_superioris")
            return mx({a(FacialAction::UpperLipRaise),
                       0.3f * a(FacialAction::NoseWrinkle)});
        if (base == "levator_labii_superioris_alaeque_nasi")
            return mx({0.7f * a(FacialAction::UpperLipRaise),
                       left ? a(FacialAction::NostrilFlareLeft) : a(FacialAction::NostrilFlareRight),
                       a(FacialAction::NoseWrinkle)});
        if (base == "zygomaticus_major")
            return mx({legacy(f.zygomaticusMajor),
                       left ? a(FacialAction::SmileLeft) : a(FacialAction::SmileRight),
                       left ? a(FacialAction::LipCornerRaiseLeft) : a(FacialAction::LipCornerRaiseRight)});
        if (base == "zygomaticus_minor")
            return mx({legacy(f.zygomaticusMinor),
                       0.6f * (left ? a(FacialAction::SmileLeft) : a(FacialAction::SmileRight)),
                       0.6f * (left ? a(FacialAction::LipCornerRaiseLeft) : a(FacialAction::LipCornerRaiseRight)),
                       0.5f * (left ? a(FacialAction::CheekRaiseLeft) : a(FacialAction::CheekRaiseRight))});
        if (base == "levator_anguli_oris")
            return mx({0.8f * (left ? a(FacialAction::SmileLeft) : a(FacialAction::SmileRight)),
                       left ? a(FacialAction::LipCornerRaiseLeft) : a(FacialAction::LipCornerRaiseRight),
                       0.4f * a(FacialAction::MouthWiden)});
        if (base == "risorius")
            return mx({legacy(f.risorius),
                       0.5f * (left ? a(FacialAction::SmileLeft) : a(FacialAction::SmileRight)),
                       a(FacialAction::MouthWiden)});
        if (base == "buccinator")
            return mx({legacy(f.buccinator), a(FacialAction::LipCompress),
                       0.8f * a(FacialAction::LipRound),
                       0.5f * a(FacialAction::JawTension)});
        if (base == "orbicularis_oris")
            return mx({legacy(f.orbicularisOris), a(FacialAction::LipCompress),
                       a(FacialAction::LipRound), a(FacialAction::LipProtrude),
                       f.speechLipContact});
        if (base == "depressor_anguli_oris")
            return mx({legacy(f.depressorAnguliOris), a(FacialAction::Frown),
                       left ? a(FacialAction::LipCornerDepressLeft) : a(FacialAction::LipCornerDepressRight)});
        if (base == "depressor_labii_inferioris")
            return mx({0.6f * (left ? a(FacialAction::LipCornerDepressLeft) : a(FacialAction::LipCornerDepressRight)),
                       a(FacialAction::LowerLipDepress), 0.5f * a(FacialAction::Frown),
                       0.6f * f.speechLabiodental});
        if (base == "mentalis")
            return mx({legacy(f.mentalis), a(FacialAction::ChinTension),
                       a(FacialAction::MentalisContraction)});
        if (base == "platysma")
            return mx({legacy(f.platysma), a(FacialAction::PlatysmaActivation),
                       0.2f * a(FacialAction::JawTension)});
        if (base == "masseter")
            return mx({legacy(f.masseter), a(FacialAction::JawClose),
                       a(FacialAction::JawTension), 0.7f * a(FacialAction::Chew)});
        if (base == "pterygoideus_medialis")
            return mx({a(FacialAction::JawClose), a(FacialAction::JawTension),
                       0.6f * a(FacialAction::Chew)});
        if (base == "pterygoideus_lateralis")
            return mx({a(FacialAction::JawOpen), 0.5f * a(FacialAction::Chew),
                       0.4f * a(FacialAction::JawTension)});
        if (base == "occipitalis")
            return mx({0.5f * legacy(f.frontalis),
                       left ? a(FacialAction::BrowRaiseLeft) : a(FacialAction::BrowRaiseRight)});
        return -1.0f;
    }

    bool muscleIsLeft(const MuscleDefinition& def) const {
        const size_t pos = def.id.rfind(".left");
        return pos != std::string::npos && pos + 5 == def.id.size();
    }

    glm::vec3 blendBonePoint(const glm::vec3& restPoint, float t,
                             CharacterBoneId originBone,
                             CharacterBoneId insertionBone,
                             CharacterRegion region) const {
        const glm::vec3 warped = warpRestPoint(restPoint, region);
        const glm::mat4 dO = boneDelta(originBone);
        const glm::mat4 dI = boneDelta(insertionBone);
        const glm::vec3 pO = glm::vec3(dO * glm::vec4(warped, 1.0f));
        const glm::vec3 pI = glm::vec3(dI * glm::vec4(warped, 1.0f));
        return glm::mix(pO, pI, clamp01(t));
    }

    // Outward anatomical normal for cross-section orientation: limbs wrap the
    // bone axis, the trunk/neck wrap the body axis and the face wraps the
    // cranial centre. Uses posed joint frames so swept cross-sections stay
    // aligned with the articulated skeleton.
    glm::vec3 radialNormal(CharacterRegion region, const glm::vec3& p) const {
        const bool left = characterRegionIsLeft(region);
        glm::vec3 a(0.0f), b(0.0f);
        bool haveAxis = false;
        auto setLimbAxis = [&](CharacterBoneId aBone, CharacterBoneId bBone,
                               CharacterBoneId cBone, bool twoSegment) {
            a = posedPos(aBone);
            b = twoSegment ? posedPos(cBone) : posedPos(bBone);
            haveAxis = true;
        };
        switch (region) {
            case CharacterRegion::LeftUpperArm:
                setLimbAxis(CharacterBoneId::LeftShoulder,
                            CharacterBoneId::LeftElbow,
                            CharacterBoneId::LeftElbow, false);
                break;
            case CharacterRegion::LeftForearm:
                setLimbAxis(CharacterBoneId::LeftElbow,
                            CharacterBoneId::LeftWrist,
                            CharacterBoneId::LeftWrist, false);
                break;
            case CharacterRegion::RightUpperArm:
                setLimbAxis(CharacterBoneId::RightShoulder,
                            CharacterBoneId::RightElbow,
                            CharacterBoneId::RightElbow, false);
                break;
            case CharacterRegion::RightForearm:
                setLimbAxis(CharacterBoneId::RightElbow,
                            CharacterBoneId::RightWrist,
                            CharacterBoneId::RightWrist, false);
                break;
            case CharacterRegion::LeftThigh:
                setLimbAxis(CharacterBoneId::LeftHip,
                            CharacterBoneId::LeftKnee,
                            CharacterBoneId::LeftKnee, false);
                break;
            case CharacterRegion::LeftLowerLeg:
                setLimbAxis(CharacterBoneId::LeftKnee,
                            CharacterBoneId::LeftAnkle,
                            CharacterBoneId::LeftAnkle, false);
                break;
            case CharacterRegion::RightThigh:
                setLimbAxis(CharacterBoneId::RightHip,
                            CharacterBoneId::RightKnee,
                            CharacterBoneId::RightKnee, false);
                break;
            case CharacterRegion::RightLowerLeg:
                setLimbAxis(CharacterBoneId::RightKnee,
                            CharacterBoneId::RightAnkle,
                            CharacterBoneId::RightAnkle, false);
                break;
            default: break;
        }
        glm::vec3 v(0.0f, 0.0f, 1.0f);
        if (haveAxis) {
            // Project onto the infinite limb axis so cross-section frames
            // stay perpendicular and rotate smoothly past the wrist/ankle
            // attachments instead of flipping around a clamped joint point.
            const glm::vec3 axis = b - a;
            const float axisLen2 = glm::dot(axis, axis);
            const glm::vec3 c = axisLen2 > 1.0e-8f
                ? a + axis * (glm::dot(p - a, axis) / axisLen2)
                : a;
            v = p - c;
        } else if (characterRegionIsFacial(region) ||
                   region == CharacterRegion::Head) {
            v = p - glm::vec3(0.0f, 1.715f, 0.015f);
        } else if (characterRegionIsHandDigit(region) ||
                   region == CharacterRegion::LeftHand ||
                   region == CharacterRegion::RightHand) {
            const CharacterBoneId wrist = left ? CharacterBoneId::LeftWrist
                                               : CharacterBoneId::RightWrist;
            v = p - posedPos(wrist);
        } else if (characterRegionIsFootToes(region) ||
                   region == CharacterRegion::LeftFoot ||
                   region == CharacterRegion::RightFoot) {
            const CharacterBoneId ankle = left ? CharacterBoneId::LeftAnkle
                                               : CharacterBoneId::RightAnkle;
            v = p - posedPos(ankle);
        } else if (region == CharacterRegion::Neck) {
            v = p - glm::vec3(0.0f, p.y, -0.01f);
        } else {
            // Thorax / abdomen / pelvis: radial from the body vertical axis.
            v = p - glm::vec3(0.0f, p.y, -0.005f);
        }
        const float len = glm::length(v);
        if (len > 0.003f) return v / len;
        if (characterRegionIsFacial(region) ||
            region == CharacterRegion::Head)
            return glm::vec3(0.0f, 0.0f, 1.0f);
        if (region == CharacterRegion::Thorax ||
            region == CharacterRegion::Abdomen ||
            region == CharacterRegion::Pelvis)
            return glm::vec3(0.0f, 0.0f, 1.0f);
        return glm::vec3(left ? 1.0f : -1.0f, 0.0f, 0.0f);
    }

    // Rest-space outward normal (mirrors radialNormal but uses calibrated
    // rest bone frames so it is independent of the active pose).
    glm::vec3 restRadialNormal(CharacterRegion region,
                               const glm::vec3& p) const {
        const bool left = characterRegionIsLeft(region);
        const auto restBone = [&](CharacterBoneId bone) {
            return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
        };
        glm::vec3 a(0.0f), b(0.0f);
        bool haveAxis = false;
        switch (region) {
            case CharacterRegion::LeftUpperArm:
                a = restBone(CharacterBoneId::LeftShoulder);
                b = restBone(CharacterBoneId::LeftElbow);
                haveAxis = true; break;
            case CharacterRegion::LeftForearm:
                a = restBone(CharacterBoneId::LeftElbow);
                b = restBone(CharacterBoneId::LeftWrist);
                haveAxis = true; break;
            case CharacterRegion::RightUpperArm:
                a = restBone(CharacterBoneId::RightShoulder);
                b = restBone(CharacterBoneId::RightElbow);
                haveAxis = true; break;
            case CharacterRegion::RightForearm:
                a = restBone(CharacterBoneId::RightElbow);
                b = restBone(CharacterBoneId::RightWrist);
                haveAxis = true; break;
            case CharacterRegion::LeftThigh:
                a = restBone(CharacterBoneId::LeftHip);
                b = restBone(CharacterBoneId::LeftKnee);
                haveAxis = true; break;
            case CharacterRegion::LeftLowerLeg:
                a = restBone(CharacterBoneId::LeftKnee);
                b = restBone(CharacterBoneId::LeftAnkle);
                haveAxis = true; break;
            case CharacterRegion::RightThigh:
                a = restBone(CharacterBoneId::RightHip);
                b = restBone(CharacterBoneId::RightKnee);
                haveAxis = true; break;
            case CharacterRegion::RightLowerLeg:
                a = restBone(CharacterBoneId::RightKnee);
                b = restBone(CharacterBoneId::RightAnkle);
                haveAxis = true; break;
            default: break;
        }
        glm::vec3 v(0.0f, 0.0f, 1.0f);
        if (haveAxis) {
            const glm::vec3 axis = b - a;
            const float axisLen2 = glm::dot(axis, axis);
            const glm::vec3 c = axisLen2 > 1.0e-8f
                ? a + axis * (glm::dot(p - a, axis) / axisLen2) : a;
            v = p - c;
        } else if (region == CharacterRegion::Neck) {
            v = p - glm::vec3(0.0f, p.y, -0.01f);
        } else if (region == CharacterRegion::Thorax ||
                   region == CharacterRegion::Abdomen ||
                   region == CharacterRegion::Pelvis) {
            v = p - glm::vec3(0.0f, p.y, -0.005f);
        } else if (characterRegionIsHandDigit(region) ||
                   region == CharacterRegion::LeftHand ||
                   region == CharacterRegion::RightHand) {
            v = p - restBone(left ? CharacterBoneId::LeftWrist
                                  : CharacterBoneId::RightWrist);
        } else if (characterRegionIsFootToes(region) ||
                   region == CharacterRegion::LeftFoot ||
                   region == CharacterRegion::RightFoot) {
            v = p - restBone(left ? CharacterBoneId::LeftAnkle
                                  : CharacterBoneId::RightAnkle);
        } else {
            v = p - glm::vec3(0.0f, 1.715f, 0.015f);
        }
        const float len = glm::length(v);
        if (len > 0.003f) return v / len;
        if (region == CharacterRegion::Thorax ||
            region == CharacterRegion::Abdomen ||
            region == CharacterRegion::Pelvis)
            return glm::vec3(0.0f, 0.0f, 1.0f);
        return glm::vec3(left ? 1.0f : -1.0f, 0.0f, 0.0f);
    }

    // Skeleton -> muscle -> fat -> dermis -> epidermis resting adaptation.
    // The body skin envelope is projected outward over the actual superficial
    // muscle bellies (with a smaller deep-muscle contribution), using the
    // catalogue rest trajectory and volume-scaled belly radius. The offset is
    // part of the static anatomy (not the runtime activation control), so
    // resting silhouettes follow the underlying musculature while activation
    // additionally modulates the contour in applyMuscleSkinContours.
    void applyRestingMuscleSkinContour() {
        // Resting adaptation is a property of the anatomy itself, so it is
        // independent of the runtime activation contour control
        // (muscleSkinInfluence=0 must disable only activation-driven shift).
        const float toneScale = 1.0f + 0.10f *
            (profile.muscleTone - 0.5f);
        const float maxOffset = 0.0085f;
        const auto smooth = [](float x) {
            const float t = clamp01(x);
            return t * t * (3.0f - 2.0f * t);
        };
        struct Belly {
            CharacterRegion region;
            glm::vec3 a;
            glm::vec3 b;
            float radius;
            float weight;
        };
        std::vector<Belly> bellies;
        bellies.reserve(muscles.size());
        for (const MuscleDefinition& def : muscles) {
            if (characterRegionIsFacial(def.region) ||
                def.region == CharacterRegion::Head)
                continue;
            if (def.restPath.size() < 2u || def.bellyProfile.size() < 2u)
                continue;
            if (def.depthLayer > 1u) continue;
            const float volume = std::sqrt(std::max(0.1f,
                profile.muscleVolumeScaleFor(
                    def.id, profile.proportions.muscleVolumeForSide(
                                muscleIsLeft(def)))));
            const float radiusScale =
                profile.muscleRadiusScaleFor(def.id);
            float peak = 0.0f;
            for (float v : def.bellyProfile) peak = std::max(peak, v);
            const float radius = std::max(0.004f,
                def.baseRadius * geometryScale() * radiusScale * volume *
                toneScale * peak);
            // Use the central 70% of the muscle route (the contractile
            // belly) rather than the tendinous attachments.
            const size_t n = def.restPath.size();
            const size_t i0 = std::min(n - 1u, n / 8u);
            const size_t i1 = std::max(i0, n - 1u - n / 8u);
            const glm::vec3 p0 = morphActive()
                ? warpRestPoint(def.restPath[i0], def.region)
                : def.restPath[i0];
            const glm::vec3 p1 = morphActive()
                ? warpRestPoint(def.restPath[i1], def.region)
                : def.restPath[i1];
            const float depthWeight = def.depthLayer == 0u ? 1.0f : 0.38f;
            bellies.push_back({def.region, p0, p1, radius, depthWeight});
        }
        if (bellies.empty()) return;
        const auto contourOffsetAt = [&](CharacterRegion region,
                                          const glm::vec3& p) -> float {
            const glm::vec3 outward = restRadialNormal(region, p);
            float totalMagnitude = 0.0f;
            float weightAccum = 0.0f;
            // Distal limbs rest close to the torso/opposite limb; keep their
            // resting muscle contour modest so the skin shell does not
            // interpenetrate neighbouring regions in the neutral stance.
            float regionGain = 1.0f;
            switch (region) {
                case CharacterRegion::Pelvis: regionGain = 0.18f; break;
                case CharacterRegion::LeftForearm:
                case CharacterRegion::RightForearm: regionGain = 0.22f; break;
                case CharacterRegion::LeftHand:
                case CharacterRegion::RightHand:
                case CharacterRegion::LeftThigh:
                case CharacterRegion::RightThigh:
                case CharacterRegion::LeftLowerLeg:
                case CharacterRegion::RightLowerLeg: regionGain = 0.72f; break;
                default: break;
            }
            // Inner thigh/calf surfaces face each other in deep squat and
            // knee-flexion poses; damp the medial contour there so skin
            // does not interpenetrate the opposite limb.
            float medialGain = 1.0f;
            if (region == CharacterRegion::LeftThigh ||
                region == CharacterRegion::RightThigh ||
                region == CharacterRegion::LeftLowerLeg ||
                region == CharacterRegion::RightLowerLeg) {
                const float sideSign =
                    characterRegionIsLeft(region) ? 1.0f : -1.0f;
                const float inward = std::max(0.0f, -outward.x * sideSign);
                medialGain = 1.0f - 0.98f * inward;
            }
            const auto shoulderGroupSide = [](CharacterRegion r) {
                return r == CharacterRegion::LeftUpperArm ? 1
                     : r == CharacterRegion::RightUpperArm ? -1
                     : (r == CharacterRegion::Thorax ||
                        r == CharacterRegion::Neck) ? 0 : 2;
            };
            const int sideA = shoulderGroupSide(region);
            for (const Belly& b : bellies) {
                const bool same = b.region == region;
                const int sideB = shoulderGroupSide(b.region);
                const bool shoulderPair =
                    sideA <= 1 && sideB <= 1 &&
                    (sideA == 0 || sideB == 0 || sideA == sideB);
                if (!same && !(shoulderPair && b.region != region)) continue;
                const glm::vec3 q = closestOnSegment(p, b.a, b.b);
                const float dist = glm::length(p - q);
                const float reach = std::max(0.036f, b.radius * 2.6f);
                if (dist >= reach) continue;
                const float falloff = 1.0f - smooth(dist / reach);
                const float crossRegion = same ? 1.0f : 0.35f;
                const float w = falloff * b.weight * crossRegion *
                                regionGain * medialGain;
                totalMagnitude += b.radius * 0.22f * w;
                weightAccum += w;
            }
            // Normalized overlap keeps overlapping bellies from saturating
            // one hard cap, so individual muscle volume changes remain
            // visible in the external contour.
            const float offset = totalMagnitude / std::max(1.0f, weightAccum);
            return std::min(offset, maxOffset);
        };
        for (CharacterPrimitive& p : runtimePrimitives) {
            const bool epidermis =
                (p.layer == AnatomicalLayer::SkinEpidermis ||
                 p.layer == AnatomicalLayer::EpidermisBasale ||
                 p.layer == AnatomicalLayer::EpidermisSpinosum ||
                 p.layer == AnatomicalLayer::EpidermisGranulosum ||
                 p.layer == AnatomicalLayer::EpidermisLucidum ||
                 p.layer == AnatomicalLayer::EpidermisCorneum) &&
                p.style == CharacterMaterialStyle::SkinEpidermis;
            const bool dermis =
                (p.layer == AnatomicalLayer::SkinDermis ||
                 p.layer == AnatomicalLayer::SkinDermisPapillary ||
                 p.layer == AnatomicalLayer::SkinDermisReticular) &&
                p.style == CharacterMaterialStyle::SkinDermis;
            const bool appendage =
                p.layer == AnatomicalLayer::SkinAppendage;
            if (!epidermis && !dermis && !appendage) continue;
            if (characterRegionIsFacial(p.region) ||
                p.region == CharacterRegion::Head)
                continue;
            if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
                // Cross-section contour: evaluate the muscle envelope at the
                // four cardinal surface points around each sweep station and
                // grow the local width/thickness. This makes the skin loft
                // follow the underlying muscle bellies (biceps/triceps/pecs/
                // quads etc.) without translating the whole limb sideways.
                const glm::quat rot = glm::normalize(p.rotation);
                const size_t n = p.sweep.size();
                for (size_t i = 0; i < n; ++i) {
                    const CharacterSweepSample& s = p.sweep[i];
                    const glm::vec3 c = p.center + rot * s.position;
                    const glm::vec3 prev = p.sweep[i > 0 ? i - 1 : i].position;
                    const glm::vec3 next =
                        p.sweep[i + 1 < n ? i + 1 : i].position;
                    glm::vec3 tangent = rot * (next - prev);
                    if (glm::length(tangent) < 1.0e-5f)
                        tangent = glm::vec3(0.0f, 1.0f, 0.0f);
                    tangent = glm::normalize(tangent);
                    glm::vec3 normal = rot * s.normal;
                    normal -= tangent * glm::dot(normal, tangent);
                    if (glm::length(normal) < 1.0e-4f)
                        normal = glm::vec3(0.0f, 0.0f, 1.0f);
                    normal = glm::normalize(normal);
                    glm::vec3 side = glm::cross(tangent, normal);
                    if (glm::length(side) < 1.0e-4f)
                        side = glm::vec3(1.0f, 0.0f, 0.0f);
                    side = glm::normalize(side);
                    const float offPosN = contourOffsetAt(
                        p.region, c + normal * s.radii.y);
                    const float offNegN = contourOffsetAt(
                        p.region, c - normal * s.radii.y);
                    const float offPosS = contourOffsetAt(
                        p.region, c + side * s.radii.x);
                    const float offNegS = contourOffsetAt(
                        p.region, c - side * s.radii.x);
                    p.sweep[i].radii.x +=
                        0.80f * std::max(offPosS, offNegS);
                    p.sweep[i].radii.y +=
                        0.80f * std::max(offPosN, offNegN);
                }
            } else {
                const float off = contourOffsetAt(p.region, p.center);
                if (off > 0.0f)
                    p.center += restRadialNormal(p.region, p.center) * off;
            }
        }
    }

    void buildDynamicMuscles() {
        const BodyProportions& prop = profile.proportions;
        const float bellyLengthScale =
            std::clamp(profile.muscleBellyLengthScale, 0.75f, 1.30f);
        const float pennationScale =
            std::clamp(profile.musclePennationScale, 0.50f, 1.50f);
        const auto smooth01 = [](float a, float b, float x) {
            const float t = clamp01((x - a) / std::max(b - a, 1.0e-5f));
            return t * t * (3.0f - 2.0f * t);
        };
        for (size_t muscleIndex = 0; muscleIndex < muscles.size();
             ++muscleIndex) {
            const MuscleDefinition& def = muscles[muscleIndex];
            if (!includes(def.region)) continue;
            if (def.restPath.size() < 2 || def.bellyProfile.size() < 2) continue;
            const glm::vec3 restOrigin =
                warpRestPoint(def.restPath.front(), def.region);
            const glm::vec3 restInsertion =
                warpRestPoint(def.restPath.back(), def.region);
            const float restSpan = std::max(glm::length(restInsertion - restOrigin),
                                            1.0e-4f);
            const glm::vec3 posedOrigin = glm::vec3(
                boneDelta(def.originBone) * glm::vec4(restOrigin, 1.0f));
            const glm::vec3 posedInsertion = glm::vec3(
                boneDelta(def.insertionBone) * glm::vec4(restInsertion, 1.0f));
            const float posedSpan = glm::length(posedInsertion - posedOrigin);
            const float stretchRatio = std::clamp(posedSpan / restSpan, 0.5f, 1.8f);

            float activationValue = -1.0f;
            if (activation && activation->hasActivation(def.id))
                activationValue = activation->activation(def.id);
            const float facial = facialActivation(def);
            if (facial >= 0.0f) {
                activationValue = std::max(activationValue, facial);
            } else if (def.id == "muscle.diaphragm") {
                activationValue = std::max(activationValue, breathingValue * 0.85f);
            }
            if (activationValue < 0.0f) {
                const float shortened = clamp01((1.0f - stretchRatio) * 2.2f);
                activationValue = clamp01(
                    std::max(def.restingActivation,
                             profile.restingMuscleActivation) +
                    shortened * 0.65f);
            }
            const float a = clamp01(activationValue);
            const float contractionRange = profile.muscleContractionRangeFor(
                def.id, def.contractionRange);
            const float volumeFactor = std::sqrt(std::max(0.1f,
                profile.muscleVolumeScaleFor(
                    def.id, prop.muscleVolumeForSide(muscleIsLeft(def)))));
            const float radiusOverride = profile.muscleRadiusScaleFor(def.id);
            const float toneScale = 1.0f + 0.10f *
                (profile.muscleTone - 0.5f);
            const float effectivePennationDeg = std::clamp(
                def.fiberAngleDeg * pennationScale, 0.0f, 60.0f);
            const float cosPennation =
                std::cos(glm::radians(effectivePennationDeg));
            const float sinPennation =
                std::sin(glm::radians(effectivePennationDeg));

            const float bellyStart = std::clamp(def.proximalTendonFraction,
                                                0.0f, 0.42f);
            const float distalTendon = std::clamp(def.distalTendonFraction,
                                                  0.0f, 0.42f);
            const float bellyEnd = 1.0f - distalTendon;
            const float bellySpan = std::max(0.18f, bellyEnd - bellyStart);
            const float bellyCenter = bellyStart + 0.5f * bellySpan;

            // Contraction shortens the contractile belly along its actual
            // anatomical arc while proximal/distal tendon transitions stay
            // attached to their bone/fascia landmarks. The warp is a smooth
            // material-coordinate compression about the belly centre; it is
            // NOT a straight-chord pull, so intermediate waypoints and joint
            // wrapping remain on the anatomical route.
            const float shortenAmount = std::clamp(
                contractionRange * a * 1.15f *
                    (0.72f + 0.28f * cosPennation),
                0.0f, 0.55f);
            const auto warpU = [&](float u) {
                const float uc = clamp01(u);
                if (uc <= bellyStart || uc >= bellyEnd) return uc;
                const float x = clamp01((uc - bellyCenter) /
                                        (0.5f * bellySpan) * 0.5f + 0.5f) *
                                    2.0f - 1.0f;
                // Monotonic belly material warp with zero displacement at the
                // myotendinous junctions; the quartic envelope concentrates
                // shortening in the central belly and leaves a nearly rigid
                // tendon attachment zone. Endpoints map exactly to +/-1.
                const float xSrc = x - shortenAmount *
                    ((7.0f / 15.0f) * x - (2.0f / 3.0f) * x * x * x +
                     (1.0f / 5.0f) * x * x * x * x * x);
                return clamp01(bellyCenter +
                               0.5f * bellySpan * xSrc);
            };
            const auto tendonWeightAt = [&](float u) {
                float w = 0.0f;
                if (bellyStart > 1.0e-4f && u < bellyStart)
                    w = std::max(w, 1.0f -
                        smooth01(0.0f, bellyStart, u));
                if (distalTendon > 1.0e-4f && u > bellyEnd)
                    w = std::max(w, 1.0f -
                        smooth01(0.0f, distalTendon, 1.0f - u));
                return clamp01(w);
            };

            // Bone-blended anatomical control points; attachments are exact.
            const std::vector<float> restFractions = arcFractions(def.restPath);
            std::vector<glm::vec3> posedControl;
            posedControl.reserve(def.restPath.size());
            for (size_t i = 0; i < def.restPath.size(); ++i) {
                glm::vec3 p = blendBonePoint(def.restPath[i],
                                             restFractions[i],
                                             def.originBone,
                                             def.insertionBone, def.region);
                if (i == 0) p = posedOrigin;
                if (i + 1 == def.restPath.size()) p = posedInsertion;
                posedControl.push_back(p);
            }
            posedControl.front() = posedOrigin;
            posedControl.back() = posedInsertion;
            const int baseSamples = std::clamp<int>(
                static_cast<int>(def.restPath.size()) * 2 - 1, 7, 11);
            const int sampleCount = std::clamp<int>(
                static_cast<int>(std::lround(
                    static_cast<float>(baseSamples) *
                    std::clamp(profile.anatomyDetail, 0.4f, 1.0f))),
                7, 11);
            // Smooth 25-point rest/posed parameter curves. restSmooth supplies
            // the rest material metric; posedSmooth supplies the articulated
            // anatomical route along which the contraction warp samples.
            std::vector<glm::vec3> warpedRestPath = def.restPath;
            if (morphActive()) {
                for (glm::vec3& rp : warpedRestPath)
                    rp = warpRestPoint(rp, def.region);
            }
            const std::vector<glm::vec3> restSmooth =
                resamplePath(warpedRestPath, 25);
            const std::vector<glm::vec3> posedSmooth =
                resamplePath(posedControl, 25);
            const CrossAspect aspect =
                muscleCrossAspect(def, effectivePennationDeg);

            std::vector<CharacterSweepSample> stations;
            stations.reserve(static_cast<size_t>(sampleCount));
            std::vector<float> stationRadial;
            std::vector<float> stationTendon;
            std::vector<float> stationU;
            stationRadial.reserve(static_cast<size_t>(sampleCount));
            stationTendon.reserve(static_cast<size_t>(sampleCount));
            stationU.reserve(static_cast<size_t>(sampleCount));
            for (int i = 0; i < sampleCount; ++i) {
                const float u = static_cast<float>(i) /
                                static_cast<float>(sampleCount - 1);
                const float uSrc = warpU(u);
                const float tendonW = tendonWeightAt(u);
                glm::vec3 p = samplePathUniform(posedSmooth, uSrc);
                if (i == 0) p = posedOrigin;
                if (i == sampleCount - 1) p = posedInsertion;

                // Local longitudinal stretch (articulation + contraction)
                // relative to the rest material metric, used for controlled
                // approximate volume preservation along the anatomical route.
                const float du = 0.025f;
                const float u0 = std::max(0.0f, u - du);
                const float u1 = std::min(1.0f, u + du);
                const float s0 = warpU(u0);
                const float s1 = warpU(u1);
                const float posedLen = glm::length(
                    samplePathUniform(posedSmooth, s1) -
                    samplePathUniform(posedSmooth, s0));
                const float restLen = glm::length(
                    samplePathUniform(restSmooth, u1) -
                    samplePathUniform(restSmooth, u0));
                const float localStretch = std::clamp(
                    posedLen / std::max(restLen, 1.0e-5f), 0.25f, 2.5f);

                float profileValue = muscleProfileAt(def.bellyProfile, u,
                                                     bellyLengthScale);
                // Circular/sphincter muscles retain a fuller ring profile
                // round the orifice rather than tapering to a tendon point.
                if (def.architecture == MuscleArchitecture::Circular ||
                    def.architecture == MuscleArchitecture::Sphincter) {
                    profileValue = glm::mix(profileValue, 0.86f, 0.45f);
                }
                // Tendons are much stiffer than the contractile belly: their
                // radius responds weakly to articulation and never to the
                // contractile compression warp. Inside the contractile belly
                // the local material compression plus the activation-driven
                // shortening envelope gives a controlled uniform thickening
                // (no thinning near the myotendinous junctions).
                const float bellyShortening = std::clamp(
                    contractionRange * a * 0.50f *
                        (0.72f + 0.28f * cosPennation),
                    0.0f, 0.30f);
                const float uniformBellyStretch = 1.0f - bellyShortening;
                const float bellyWeight = 1.0f - tendonW;
                const float targetStretch =
                    std::min(localStretch, uniformBellyStretch);
                const float effectiveStretch = glm::mix(
                    localStretch, targetStretch, bellyWeight);
                const float stretchExponent = -0.5f;
                float radial = def.baseRadius * geometryScale() *
                    radiusOverride * volumeFactor *
                    toneScale * profileValue *
                    std::pow(std::max(effectiveStretch, 0.25f),
                             stretchExponent);
                // Pennation redirects fibre shortening into radial thickening
                // of the mid-belly; the term is smooth and decreases in the
                // tendon transitions.
                if (sinPennation > 0.01f) {
                    const float q = clamp01((u - bellyStart) / bellySpan);
                    radial *= 1.0f + 0.10f * sinPennation * a *
                        std::sin(kPi * q) * (1.0f - tendonW);
                }
                // Broad attachments flare tangentially near their footprint;
                // compact tendinous attachments do not.
                const float extent = u < 0.5f
                    ? glm::length(def.originAttachmentExtent)
                    : glm::length(def.insertionAttachmentExtent);
                const float extentRatio = std::clamp(
                    extent / std::max(def.baseRadius, 1.0e-4f), 0.0f, 1.5f);
                const float endWeight = std::exp(-std::pow(
                    std::min(u, 1.0f - u) / 0.12f, 2.0f));
                const float flare = 1.0f + 0.28f * extentRatio * endWeight;
                const float widthR = std::max(radial * aspect.width * flare,
                                              0.0008f);
                const float thickR = std::max(radial * aspect.thickness,
                                              0.0008f);
                CharacterSweepSample sample;
                sample.position = p;
                sample.radii = glm::vec2(widthR, thickR);
                sample.normal = radialNormal(def.region, p);
                stations.push_back(sample);
                stationRadial.push_back(radial);
                stationTendon.push_back(tendonW);
                stationU.push_back(u);
            }

            // Superficial muscle bellies locally modulate the existing skin
            // envelope with the actual contractile-belly stations (no extra
            // skin primitives); tendinous ends and facial groups are excluded.
            const bool facialRegion = characterRegionIsFacial(def.region) ||
                                      def.region == CharacterRegion::Head;
            if (def.depthLayer == 0u && !facialRegion &&
                stations.size() >= 2u) {
                const float effort = std::max(
                    0.0f, a - std::min(a, def.restingActivation));
                if (effort > 1.0e-4f) {
                    for (size_t pi = 0; pi + 1 < stations.size(); ++pi) {
                        const float tendon = std::max(stationTendon[pi],
                                                      stationTendon[pi + 1]);
                        if (tendon > 0.55f) continue;
                        const float bellyWeight = 1.0f - tendon;
                        const float radius = 0.5f *
                            (stationRadial[pi] + stationRadial[pi + 1]) *
                            std::sqrt(std::max(0.2f,
                                aspect.width * aspect.thickness));
                        MuscleSkinInfluence inf;
                        inf.region = def.region;
                        inf.a = stations[pi].position;
                        inf.b = stations[pi + 1].position;
                        inf.radius = std::max(0.0035f, radius);
                        inf.activation = effort * bellyWeight;
                        muscleSkinInfluences.push_back(inf);
                    }
                }
            }

            const float blend = (def.region == CharacterRegion::Face ||
                                 def.region == CharacterRegion::Mouth ||
                                 def.region == CharacterRegion::Nose ||
                                 def.region == CharacterRegion::LeftEye ||
                                 def.region == CharacterRegion::RightEye)
                ? 0.0015f : 0.0035f;
            CharacterPrimitive musclePrimitive = sweptTubePrimitive(
                std::move(stations), CharacterMaterialStyle::Muscle, def.layer,
                def.region, def.originBone, blend);
            musclePrimitive.depthLayer = def.depthLayer;
            musclePrimitive.fiberAngleDeg = def.fiberAngleDeg;
            musclePrimitive.surfaceGroup =
                CharacterSurfaceGroupId::muscle(
                    static_cast<uint32_t>(muscleIndex));
            out.push_back(std::move(musclePrimitive));
        }
    }

    // ── Dynamic tendons ────────────────────────────────────────────────
    void buildDynamicTendons() {
        for (size_t tendonIndex = 0; tendonIndex < tendons.size();
             ++tendonIndex) {
            const TendonDefinition& def = tendons[tendonIndex];
            if (!includes(def.region)) continue;
            if (def.restPath.size() < 2) continue;
            const bool fingerFlexor =
                def.id.find("tendon.finger_flexor_") != std::string::npos;
            const bool fingerExtensor =
                def.id.find("tendon.finger_extensor_") != std::string::npos;
            if (fingerFlexor || fingerExtensor) {
                buildFingerTendon(def, fingerFlexor);
                if (!out.empty())
                    out.back().surfaceGroup =
                        CharacterSurfaceGroupId::tendon(
                            static_cast<uint32_t>(tendonIndex));
                continue;
            }
            const glm::vec3 restOrigin =
                warpRestPoint(def.restPath.front(), def.region);
            const glm::vec3 restInsertion =
                warpRestPoint(def.restPath.back(), def.region);
            const float restSpan = std::max(glm::length(restInsertion - restOrigin),
                                            1.0e-4f);
            const glm::vec3 posedOrigin = glm::vec3(
                boneDelta(def.originBone) * glm::vec4(restOrigin, 1.0f));
            const glm::vec3 posedInsertion = glm::vec3(
                boneDelta(def.insertionBone) * glm::vec4(restInsertion, 1.0f));
            const float posedSpan = glm::length(posedInsertion - posedOrigin);
            const float stretchRatio = std::clamp(posedSpan / restSpan, 0.5f, 1.8f);
            const float tension = std::clamp(def.restTension +
                0.45f * (stretchRatio - 1.0f), 0.0f, 1.0f);
            const float radius = def.radius * geometryScale() *
                std::clamp(1.0f / std::sqrt(std::max(0.55f,
                    stretchRatio * (1.0f - 0.10f * tension))), 0.55f, 1.5f);

            const int sampleCount = std::clamp<int>(
                static_cast<int>(def.restPath.size()) * 2 - 1, 7, 13);
            const std::vector<glm::vec3> restPath =
                resamplePath(def.restPath, sampleCount);
            std::vector<CharacterSweepSample> stations;
            stations.reserve(static_cast<size_t>(sampleCount));
            for (int i = 0; i < sampleCount; ++i) {
                const float t = static_cast<float>(i) /
                                static_cast<float>(sampleCount - 1);
                glm::vec3 p = blendBonePoint(restPath[static_cast<size_t>(i)], t,
                                             def.originBone, def.insertionBone,
                                             def.region);
                if (i == 0) p = posedOrigin;
                if (i == sampleCount - 1) p = posedInsertion;
                CharacterSweepSample sample;
                sample.position = p;
                // Tendon cords are slightly flattened; proximal end is thicker
                // and blends into the muscle belly while the insertion tapers.
                const float prox = std::clamp(def.proximalScale, 0.3f, 2.5f);
                const float dist = std::clamp(def.distalScale, 0.3f, 2.5f);
                const float flatten = std::clamp(def.flattening, 0.2f, 1.8f);
                const float taper = glm::mix(prox, dist, t * t);
                sample.radii = glm::vec2(radius * taper * 1.12f,
                                         radius * taper * flatten);
                sample.normal = radialNormal(def.region, p);
                stations.push_back(sample);
            }
            CharacterPrimitive tendonPrim = sweptTubePrimitive(
                std::move(stations), CharacterMaterialStyle::Tendon,
                AnatomicalLayer::Tendon, def.region, def.originBone, 0.0012f);
            tendonPrim.surfaceGroup = CharacterSurfaceGroupId::tendon(
                static_cast<uint32_t>(tendonIndex));
            tendonPrim.connectiveClass =
                static_cast<uint32_t>(def.classification);
            tendonPrim.attachmentA = posedOrigin;
            tendonPrim.attachmentB = posedInsertion;
            out.push_back(std::move(tendonPrim));
        }
    }

    void buildFingerTendon(const TendonDefinition& def, bool flexor) {
        // Parse side and digit from stable id.
        const bool left = def.id.size() >= 5 &&
                          def.id.rfind(".left") == def.id.size() - 5;
        const char* digits[5] = {"thumb", "index", "middle", "ring", "little"};
        int digit = 0;
        for (int i = 0; i < 5; ++i) {
            if (def.id.find(digits[i]) != std::string::npos) {
                digit = i;
                break;
            }
        }
        const HandDigitLayout d = handDigitRuntime(left, digit);
        const HandParameters& hand = left ? profile.leftHand : profile.rightHand;
        const CharacterBoneId carpals = left ? CharacterBoneId::LeftCarpals
                                             : CharacterBoneId::RightCarpals;
        const glm::vec3 carpalsPos = posedPos(carpals);
        const glm::quat carpalRot = posedQ(carpals);
        const glm::vec3 palmar = carpalRot * glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 dorsal = -palmar;
        const float offset = flexor ? 0.0034f : -0.0026f;
        const float radius = (flexor ? 0.0024f : 0.0020f) *
            geometryScale() *
            (0.75f + hand.tendonVisibility * 0.65f) *
            (digit == 0 ? 1.15f : 1.0f);
        std::vector<glm::vec3> path;
        path.push_back(carpalsPos + carpalRot *
                       glm::vec3(0.0f, 0.012f, offset * 1.7f));
        const glm::vec3 mcp = posedPos(d.proximal);
        const glm::quat pq = posedQ(d.proximal);
        path.push_back(mcp + pq * glm::vec3(0.0f, 0.016f, offset * 1.35f));
        path.push_back(mcp + pq * glm::vec3(0.0f, -0.006f, offset));
        if (!d.thumb) {
            const glm::vec3 pip = posedPos(d.middle);
            const glm::vec3 dip = posedPos(d.distal);
            const glm::quat mq = posedQ(d.middle);
            const glm::quat dq = posedQ(d.distal);
            path.push_back(pip + mq * glm::vec3(0.0f, 0.0f, offset));
            path.push_back(dip + dq * glm::vec3(0.0f, -d.tipLen * 0.10f,
                                                offset * 0.85f));
        } else {
            const glm::vec3 ip = posedPos(d.distal);
            const glm::quat dq = posedQ(d.distal);
            path.push_back(ip + dq * glm::vec3(0.0f, -d.tipLen * 0.12f,
                                               offset * 0.85f));
        }
        const std::vector<glm::vec3> smoothPath = resamplePath(path, 11);
        std::vector<CharacterSweepSample> stations;
        stations.reserve(smoothPath.size());
        const glm::vec3 normal = glm::normalize(flexor ? palmar : dorsal);
        for (size_t i = 0; i < smoothPath.size(); ++i) {
            const float t = static_cast<float>(i) /
                            static_cast<float>(smoothPath.size() - 1);
            const float taper = glm::mix(
                std::clamp(def.proximalScale, 0.4f, 2.0f) * 0.96f,
                std::clamp(def.distalScale, 0.4f, 2.0f) * 0.88f, t);
            CharacterSweepSample sample;
            sample.position = smoothPath[i];
            sample.radii = glm::vec2(radius * 1.15f * taper,
                                     radius * 0.68f * taper);
            sample.normal = normal;
            stations.push_back(sample);
        }
        CharacterPrimitive fingerPrim = sweptTubePrimitive(
            std::move(stations), CharacterMaterialStyle::Tendon,
            AnatomicalLayer::Tendon, def.region,
            flexor ? d.metacarpal : d.distal, 0.0012f);
        fingerPrim.connectiveClass = static_cast<uint32_t>(def.classification);
        fingerPrim.attachmentA = path.front();
        fingerPrim.attachmentB = path.back();
        out.push_back(std::move(fingerPrim));
    }

    // ── Dynamic fascia/ligaments ───────────────────────────────────────
    void buildDynamicFascia() {
        for (size_t fasciaIndex = 0; fasciaIndex < fascia.size();
             ++fasciaIndex) {
            const FasciaDefinition& def = fascia[fasciaIndex];
            const uint32_t groupId = def.layer == AnatomicalLayer::LigamentCapsule
                ? CharacterSurfaceGroupId::ligament(
                      static_cast<uint32_t>(fasciaIndex))
                : CharacterSurfaceGroupId::fascia(
                      static_cast<uint32_t>(fasciaIndex));
            if (!includes(def.region)) continue;
            if (def.restPath.size() < 2) continue;
            const size_t outputStart = out.size();
            const size_t samples = def.restPath.size();
            std::vector<glm::vec3> path(samples);
            for (size_t i = 0; i < samples; ++i) {
                const float t = static_cast<float>(i) /
                                static_cast<float>(samples - 1);
                path[i] = blendBonePoint(def.restPath[i], t, def.boneA,
                                         def.boneB, def.region);
            }
            const float fScale = geometryScale();
            const float fWidth = def.width * fScale;
            const float fThickness = def.thickness * fScale;
            const float aspectRatio =
                fWidth / std::max(fThickness, 1.0e-5f);
            const bool cordType =
                (def.classification == ConnectiveTissueClass::Ligament ||
                 def.classification == ConnectiveTissueClass::JointCapsule ||
                 def.classification == ConnectiveTissueClass::TendonSheath ||
                 def.geometryKind == "ligament_bundle" ||
                 def.geometryKind == "capsule" ||
                 def.geometryKind == "cord" ||
                 def.geometryKind == "sheath") &&
                aspectRatio <= 3.5f;
            const bool sheet = !cordType &&
                (fWidth >= fThickness * 4.0f ||
                 def.geometryKind == "sheet" ||
                 def.geometryKind == "aponeurosis" ||
                 def.geometryKind == "septum" ||
                 def.geometryKind == "retinaculum");
            const CharacterMaterialStyle style =
                def.layer == AnatomicalLayer::LigamentCapsule
                    ? CharacterMaterialStyle::Ligament
                    : CharacterMaterialStyle::Fascia;
            if (cordType) {
                std::vector<CharacterSweepSample> stations;
                stations.reserve(samples);
                for (size_t i = 0; i < samples; ++i) {
                    const float t = static_cast<float>(i) /
                                    static_cast<float>(samples - 1);
                    const float taper = 1.0f + 0.06f *
                        std::sin(kPi * t);
                    CharacterSweepSample sample;
                    sample.position = path[i];
                    sample.radii = glm::vec2(
                        std::max(fWidth * 0.5f * taper, 0.0009f),
                        std::max(fThickness * 0.5f * taper, 0.00065f));
                    sample.normal = radialNormal(def.region, path[i]);
                    stations.push_back(sample);
                }
                if (stations.size() >= 2u) {
                    CharacterPrimitive cord = sweptTubePrimitive(
                        std::move(stations), style, def.layer, def.region,
                        def.boneA, 0.0013f);
                    cord.surfaceGroup = groupId;
                    out.push_back(std::move(cord));
                }
            } else if (sheet) {
                for (size_t i = 0; i + 1 < samples; ++i) {
                    const glm::vec3 a = path[i];
                    const glm::vec3 b = path[i + 1];
                    const glm::vec3 delta = b - a;
                    const float len = glm::length(delta);
                    if (len < 1.0e-5f) continue;
                    const glm::vec3 center = (a + b) * 0.5f;
                    const glm::vec3 y = glm::normalize(delta);
                    glm::vec3 z = radialNormal(def.region, center);
                    z -= y * glm::dot(z, y);
                    if (glm::length(z) < 1.0e-4f)
                        z = glm::vec3(0.0f, 0.0f, 1.0f);
                    z = glm::normalize(z);
                    glm::vec3 x = glm::cross(y, z);
                    if (glm::length(x) < 1.0e-4f)
                        x = glm::vec3(1.0f, 0.0f, 0.0f);
                    x = glm::normalize(x);
                    const glm::quat rot = glm::normalize(glm::quat_cast(
                        glm::mat3(x, y, z)));
                    const float curve = std::clamp(def.curvature, 0.0f, 0.45f);
                    CharacterPrimitive sheetPrimitive = curvedPlatePrimitive(
                        center,
                        std::max(fWidth * 0.5f, 0.002f),
                        std::max(len * 0.5f * 1.02f, 0.002f),
                        std::max(fThickness * 0.5f, 0.0006f),
                        {curve, curve * 0.55f}, rot, style, def.layer,
                        def.region, def.boneA, 0.0015f);
                    sheetPrimitive.surfaceGroup = groupId;
                    out.push_back(std::move(sheetPrimitive));
                }
            } else {
                for (size_t i = 0; i + 1 < samples; ++i) {
                    const glm::vec3 a = path[i];
                    const glm::vec3 b = path[i + 1];
                    if (glm::length(b - a) < 1.0e-5f) continue;
                    const float r = std::max(fThickness * 1.4f,
                                             fWidth * 0.35f);
                    CharacterPrimitive cord = capsulePrimitive(
                        a, b, r, r, style, def.layer, def.region, def.boneA,
                        0.0015f);
                    cord.surfaceGroup = groupId;
                    out.push_back(std::move(cord));
                }
            }
            for (size_t oi = outputStart; oi < out.size(); ++oi) {
                out[oi].connectiveClass =
                    static_cast<uint32_t>(def.classification);
                out[oi].attachmentA = path.front();
                out[oi].attachmentB = path.back();
            }
        }
    }

    // Pose-driven soft-tissue bridges across major joints. Static limb skin
    // follows its single owning bone; these swept bridges follow both
    // adjacent bones simultaneously so elbow/knee/shoulder/hip/wrist/ankle/neck
    // articulation keeps a continuous skin surface (no open gaps or hard
    // intersection lines at large flexion angles).
    void buildDynamicJointSoftTissue() {
        const auto addBridge = [&](const std::vector<glm::vec3>& pts,
                                   const std::vector<float>& radii,
                                   CharacterRegion region,
                                   CharacterBoneId bone, float blend = 0.016f) {
            if (!includes(region)) return;
            const int sampleCount = std::max<int>(
                static_cast<int>(radii.size()) * 2 - 1, 7);
            const std::vector<glm::vec3> path = resamplePath(pts, sampleCount);
            std::vector<CharacterSweepSample> samples;
            samples.reserve(path.size());
            for (size_t i = 0; i < path.size(); ++i) {
                const float t = static_cast<float>(i) /
                                static_cast<float>(path.size() - 1);
                const float scaled = t * static_cast<float>(radii.size() - 1);
                const size_t r0 = std::min<size_t>(
                    static_cast<size_t>(scaled), radii.size() - 2);
                const float local = scaled - static_cast<float>(r0);
                const float r = glm::mix(radii[r0], radii[r0 + 1], local);
                CharacterSweepSample sample;
                sample.position = path[i];
                const float br = r * geometryScale();
                sample.radii = glm::vec2(std::max(br * 1.02f, 0.004f),
                                         std::max(br * 0.94f, 0.004f));
                sample.normal = radialNormal(region, path[i]);
                samples.push_back(sample);
            }
            CharacterPrimitive bridge = sweptTubePrimitive(
                std::move(samples), CharacterMaterialStyle::SkinEpidermis,
                AnatomicalLayer::SkinEpidermis, region, bone, blend, 2.05f,
                1.0f);
            bridge.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
            out.push_back(std::move(bridge));
        };
        const float jointFold =
            std::clamp(profile.biomechanics.jointFoldStrength, 0.0f, 1.0f);
        const float compliance =
            std::clamp(profile.biomechanics.softTissueCompliance, 0.0f, 1.0f);
        const auto foldScale = [&](float bendRadians, float weight) {
            const float f = clamp01(bendRadians / 1.5f);
            return 1.0f + jointFold * weight * f;
        };
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const float s = left ? 1.0f : -1.0f;
            const glm::vec3 shoulder = posedPos(
                left ? CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder);
            const glm::vec3 elbow = posedPos(
                left ? CharacterBoneId::LeftElbow : CharacterBoneId::RightElbow);
            const glm::vec3 wrist = posedPos(
                left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist);
            const glm::vec3 hip = posedPos(
                left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip);
            const glm::vec3 knee = posedPos(
                left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee);
            const glm::vec3 ankle = posedPos(
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle);
            const auto unit = [](const glm::vec3& d, const glm::vec3& fallback) {
                return glm::length(d) > 1.0e-5f ? glm::normalize(d) : fallback;
            };
            const glm::vec3 upperDir = unit(elbow - shoulder, {0.0f, -1.0f, 0.0f});
            const glm::vec3 foreDir = unit(wrist - elbow, {0.0f, -1.0f, 0.0f});
            const glm::vec3 thighDir = unit(knee - hip, {0.0f, -1.0f, 0.0f});
            const glm::vec3 shinDir = unit(ankle - knee, {0.0f, -1.0f, 0.0f});
            const float upperLen = glm::length(elbow - shoulder);
            const float foreLen = glm::length(wrist - elbow);
            const float thighLen = glm::length(knee - hip);
            const float shinLen = glm::length(ankle - knee);
            const CharacterBoneId bShoulder = left ? CharacterBoneId::LeftShoulder
                                                   : CharacterBoneId::RightShoulder;
            const CharacterBoneId bElbow = left ? CharacterBoneId::LeftElbow
                                                : CharacterBoneId::RightElbow;
            const CharacterBoneId bWrist = left ? CharacterBoneId::LeftWrist
                                                : CharacterBoneId::RightWrist;
            const CharacterBoneId bHip = left ? CharacterBoneId::LeftHip
                                              : CharacterBoneId::RightHip;
            const CharacterBoneId bKnee = left ? CharacterBoneId::LeftKnee
                                               : CharacterBoneId::RightKnee;
            const CharacterBoneId bAnkle = left ? CharacterBoneId::LeftAnkle
                                                : CharacterBoneId::RightAnkle;
            const CharacterRegion regUpper = left ? CharacterRegion::LeftUpperArm
                                                  : CharacterRegion::RightUpperArm;
            const CharacterRegion regFore = left ? CharacterRegion::LeftForearm
                                                 : CharacterRegion::RightForearm;
            const CharacterRegion regHand = left ? CharacterRegion::LeftHand
                                                 : CharacterRegion::RightHand;
            const CharacterRegion regThigh = left ? CharacterRegion::LeftThigh
                                                  : CharacterRegion::RightThigh;
            const CharacterRegion regCalf = left ? CharacterRegion::LeftLowerLeg
                                                 : CharacterRegion::RightLowerLeg;
            const CharacterRegion regFoot = left ? CharacterRegion::LeftFoot
                                                 : CharacterRegion::RightFoot;
            const auto cleanBend = [](float angle) {
                return angle < 0.02f ? 0.0f : angle;
            };
            const float elbowBend = cleanBend(std::acos(std::clamp(
                glm::dot(upperDir, foreDir), -1.0f, 1.0f)));
            const float kneeBend = cleanBend(std::acos(std::clamp(
                glm::dot(thighDir, shinDir), -1.0f, 1.0f)));
            const float shoulderElev = BiomechanicalPoseSolver::
                shoulderElevationDegrees(effective, left);
            const float shoulderLift = clamp01(
                (shoulderElev - 7.0f) / 110.0f);
            const float shoulderScale = 1.0f +
                0.10f * compliance * shoulderLift;
            const float elbowScale = foldScale(elbowBend, 0.10f);
            const float hipBend = cleanBend(std::acos(std::clamp(
                glm::dot(thighDir, posedQ(CharacterBoneId::Pelvis) *
                    glm::vec3(0.0f, -1.0f, 0.0f)), -1.0f, 1.0f)));
            const float hipScale = foldScale(hipBend, 0.08f);
            const float kneeScale = foldScale(kneeBend, 0.09f);
            // Explicit-normal shoulder contour sweeps. A swept tube's
            // cross-section is oriented by sample.normal; using the limb
            // radial normal on the near-horizontal shoulder top produced a
            // degenerate orientation and a sphere-like shoulder pad. These
            // sweeps keep the normal frontal so radii.x spans the vertical
            // (trapezius slope) or lateral (deltoid cap) half-extent and
            // radii.y spans the front-back depth.
            const auto addContourBridge =
                [&](std::vector<glm::vec3> pts,
                    const std::vector<float>& halfWidths,
                    const std::vector<float>& halfDepths,
                    CharacterRegion region, CharacterBoneId bone,
                    float blend) {
                    if (!includes(region)) return;
                    const int sampleCount = 9;
                    const std::vector<glm::vec3> path =
                        resamplePath(pts, sampleCount);
                    std::vector<CharacterSweepSample> samples;
                    samples.reserve(path.size());
                    for (size_t i = 0; i < path.size(); ++i) {
                        const float t = static_cast<float>(i) /
                            static_cast<float>(path.size() - 1);
                        const float scaled = t * static_cast<float>(
                            halfWidths.size() - 1);
                        const size_t a = std::min<size_t>(
                            static_cast<size_t>(scaled), halfWidths.size() - 2);
                        const float f = scaled - static_cast<float>(a);
                        CharacterSweepSample sample;
                        sample.position = path[i];
                        sample.radii = glm::vec2(
                            std::max(glm::mix(halfWidths[a], halfWidths[a + 1], f),
                                     0.004f),
                            std::max(glm::mix(halfDepths[a], halfDepths[a + 1], f),
                                     0.004f));
                        sample.normal = glm::vec3(0.0f, 0.0f, 1.0f);
                        samples.push_back(sample);
                    }
                    CharacterPrimitive bridge = sweptTubePrimitive(
                        std::move(samples), CharacterMaterialStyle::SkinEpidermis,
                        AnatomicalLayer::SkinEpidermis, region, bone, blend,
                        2.05f, 1.0f);
                    bridge.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
                    out.push_back(std::move(bridge));
                };
            // Deltoid cap: acromion-top -> lateral humeral head -> upper arm.
            // The lateral offset covers the glenohumeral head without rising
            // above the acromial line, then matches the upper-arm loft.
            addContourBridge(
                {shoulder + glm::vec3(s * 0.010f, 0.024f, 0.0f),
                 shoulder + glm::vec3(s * 0.016f, 0.002f, 0.0f),
                 shoulder + glm::vec3(s * 0.018f, -0.032f, 0.0f),
                 shoulder + upperDir * 0.090f + glm::vec3(s * 0.014f, 0.0f, 0.0f),
                 shoulder + upperDir * 0.165f + glm::vec3(s * 0.010f, 0.0f, 0.0f)},
                {0.026f * shoulderScale, 0.034f * shoulderScale,
                 0.037f * shoulderScale, 0.036f * shoulderScale,
                 0.034f * shoulderScale},
                {0.028f * shoulderScale, 0.035f * shoulderScale,
                 0.038f * shoulderScale, 0.038f * shoulderScale,
                 0.036f * shoulderScale},
                regUpper, bShoulder, 0.020f);
            // Trapezius yoke: smooth descending slope from the cervical
            // collar to the acromion (no detached collar/bump).
            {
                const glm::vec3 neck = posedPos(CharacterBoneId::Neck);
                addContourBridge(
                    {glm::mix(neck, shoulder, 0.22f) +
                         glm::vec3(0.0f, 0.016f, -0.006f),
                     glm::mix(neck, shoulder, 0.52f) +
                         glm::vec3(0.0f, 0.011f, -0.004f),
                     glm::mix(neck, shoulder, 0.82f) +
                         glm::vec3(0.0f, 0.002f, -0.003f),
                     shoulder + glm::vec3(s * 0.004f, 0.019f, -0.003f)},
                    {0.018f * shoulderScale, 0.021f * shoulderScale,
                     0.023f * shoulderScale, 0.023f * shoulderScale},
                    {0.026f * shoulderScale, 0.030f * shoulderScale,
                     0.032f * shoulderScale, 0.031f * shoulderScale},
                    CharacterRegion::Neck, CharacterBoneId::Neck, 0.022f);
            }
            // Elbow sleeve: matched upper/forearm cross-sections.
            addBridge({elbow - upperDir * (upperLen * 0.18f), elbow,
                       elbow + foreDir * (foreLen * 0.20f)},
                      {0.031f * elbowScale, 0.030f * elbowScale,
                       0.031f * elbowScale}, regFore, bElbow, 0.016f);
            // Wrist sleeve into the palm base.
            addBridge({wrist - foreDir * (foreLen * 0.14f), wrist,
                       wrist + foreDir * 0.022f},
                      {0.025f, 0.024f, 0.022f}, regHand, bWrist, 0.014f);
            // Hip sleeve.
            addBridge({hip - thighDir * 0.020f, hip,
                       hip + thighDir * (thighLen * 0.22f)},
                      {0.074f * hipScale, 0.072f * hipScale,
                       0.070f * hipScale}, regThigh, bHip, 0.020f);
            // Knee sleeve.
            addBridge({knee - thighDir * (thighLen * 0.16f), knee,
                       knee + shinDir * (shinLen * 0.18f)},
                      {0.049f * kneeScale, 0.048f * kneeScale,
                       0.046f * kneeScale}, regCalf, bKnee, 0.018f);
            // Ankle sleeve matching the lower-leg taper and instep.
            addBridge({ankle - shinDir * (shinLen * 0.10f),
                       ankle,
                       ankle + glm::vec3(0.0f, -0.018f, 0.014f)},
                      {0.029f, 0.030f, 0.033f}, regFoot, bAnkle, 0.022f);

            // Joint-fold soft tissue: subtle inner-elbow crease ridge and
            // olecranon contour on flexion, patellar tracking contour and
            // popliteal fold on knee flexion. Rest-pose identity rotations
            // produce no extra geometry, preserving neutral counts exactly.
            const auto addFoldSkin = [&](CharacterPrimitive p) {
                if (!includes(p.region)) return;
                if (p.blendRadius <= 0.0f) p.blendRadius = 0.010f;
                p.surfaceGroup = CharacterSurfaceGroupId::kSkinBody;
                out.push_back(std::move(p));
            };
            if (jointFold > 0.02f && elbowBend > 0.12f) {
                const float fold = clamp01(elbowBend / 1.6f) * jointFold;
                const glm::vec3 sumDir(-upperDir + foreDir);
                const glm::vec3 fallback =
                    glm::normalize(posedQ(bElbow) * glm::vec3(0.0f, 0.0f, 1.0f));
                const glm::vec3 innerBis = glm::length(sumDir) > 1.0e-4f
                    ? glm::normalize(sumDir) : fallback;
                const glm::vec3 crossDir = glm::cross(foreDir, upperDir);
                const glm::vec3 hinge = glm::length(crossDir) > 1.0e-4f
                    ? glm::normalize(crossDir)
                    : glm::normalize(posedQ(bElbow) * glm::vec3(1.0f, 0.0f, 0.0f));
                const float halfSpan = 0.021f;
                const float creaseRadius = 0.0026f + 0.0075f * fold *
                    (0.85f + 0.25f * compliance);
                addFoldSkin(capsulePrimitive(
                    elbow + innerBis * 0.015f - hinge * halfSpan,
                    elbow + innerBis * 0.015f + hinge * halfSpan,
                    creaseRadius, creaseRadius,
                    CharacterMaterialStyle::SkinEpidermis,
                    AnatomicalLayer::SkinEpidermis, regFore, bElbow, 0.010f));
                addFoldSkin(ellipsoidPrimitive(
                    elbow - innerBis * 0.011f,
                    {0.014f + 0.004f * fold, 0.012f + 0.003f * fold,
                     0.012f + 0.003f * fold},
                    CharacterMaterialStyle::SkinEpidermis,
                    AnatomicalLayer::SkinEpidermis, regFore, bElbow,
                    glm::normalize(posedQ(bElbow)), 0.010f));
            }
            if (jointFold > 0.02f && kneeBend > 0.12f) {
                const float fold = clamp01(kneeBend / 1.6f) * jointFold;
                const glm::vec3 thighAnterior = glm::normalize(
                    posedQ(bHip) * glm::vec3(0.0f, 0.0f, 1.0f));
                const glm::vec3 hinge = glm::normalize(
                    posedQ(bKnee) * glm::vec3(1.0f, 0.0f, 0.0f));
                // Patella tracks the femur anteriorly and rides slightly
                // distally with flexion.
                const glm::vec3 patellaCenter =
                    knee - thighDir * (0.014f + 0.010f * fold) +
                    thighAnterior * (0.040f + 0.010f * fold);
                addFoldSkin(ellipsoidPrimitive(
                    patellaCenter,
                    {0.023f, 0.027f, 0.0085f}, 
                    CharacterMaterialStyle::SkinEpidermis,
                    AnatomicalLayer::SkinEpidermis, regCalf, bKnee,
                    glm::normalize(posedQ(bHip)), 0.010f));
                if (kneeBend > 0.28f) {
                    const float popliteal = 0.0024f + 0.0065f * fold *
                        (0.85f + 0.25f * compliance);
                    addFoldSkin(capsulePrimitive(
                        knee - thighAnterior * 0.028f - hinge * 0.021f,
                        knee - thighAnterior * 0.028f + hinge * 0.021f,
                        popliteal, popliteal,
                        CharacterMaterialStyle::SkinEpidermis,
                        AnatomicalLayer::SkinEpidermis, regCalf, bKnee,
                        0.010f));
                }
            }
        }
        if (includes(CharacterRegion::Neck)) {
            const glm::vec3 neck = posedPos(CharacterBoneId::Neck);
            const glm::vec3 head = posedPos(CharacterBoneId::Head);
            const glm::vec3 up = glm::length(head - neck) > 1.0e-5f
                ? glm::normalize(head - neck) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 chestUp = glm::normalize(
                posedQ(CharacterBoneId::Chest) * glm::vec3(0.0f, 1.0f, 0.0f));
            const float neckBend = std::acos(std::clamp(
                glm::dot(up, chestUp), -1.0f, 1.0f));
            const float neckBendEff = neckBend < 0.02f ? 0.0f : neckBend;
            const float neckScale = 1.0f + jointFold * 0.06f *
                std::sin(std::min(neckBendEff, kPi)) * (0.8f + 0.4f * compliance);
            addBridge({neck - up * 0.030f, neck, neck + up * 0.050f},
                      {0.050f * neckScale, 0.049f * neckScale,
                       0.052f * neckScale}, CharacterRegion::Neck,
                      CharacterBoneId::Neck, 0.020f);
        }
    }

    // Region-weighted soft-tissue compliance and joint-fold response. This is
    // a deterministic analytic approximation layered on top of the rigid bone
    // deltas and joint sleeves: it never changes rest-pose geometry (identity
    // bone rotations produce zero strain), keeps adjacent primitives attached
    // via smooth skin groups, and is driven by the existing skin material
    // elasticity/tension parameters rather than duplicating shading state.
    void applyBiomechanicalSoftTissue() {
        const CharacterBiomechanicsProfile& bio = profile.biomechanics;
        const float compliance = std::clamp(bio.softTissueCompliance, 0.0f, 1.0f);
        if (compliance <= 1.0e-4f) return;
        const float materialTension =
            1.15f - 0.25f * clamp01(profile.skin.elasticity) +
            0.20f * (clamp01(profile.skin.tension) - 0.5f);
        const float tensionScale = std::clamp(
            1.0f + (materialTension - 1.0f) *
                       std::clamp(bio.skinTensionCoupling, 0.0f, 1.0f),
            0.55f, 1.45f);
        const auto angleOf = [&](CharacterBoneId bone) {
            const float angle = 2.0f * std::acos(std::clamp(
                std::abs(glm::normalize(effective.localRotations[
                    static_cast<size_t>(bone)]).w), 0.0f, 1.0f));
            // Ignore sub-degree micro-sway so the anatomical rest pose is
            // exactly invariant under soft-tissue controls.
            return angle < 0.02f ? 0.0f : angle;
        };
        const auto regionStrain = [&](CharacterRegion region) -> float {
            switch (region) {
                case CharacterRegion::Abdomen: {
                    const float bending =
                        angleOf(CharacterBoneId::Spine) +
                        0.6f * angleOf(CharacterBoneId::Chest);
                    return std::tanh(bending * 0.8f);
                }
                case CharacterRegion::Thorax:
                    return std::tanh((angleOf(CharacterBoneId::Chest) +
                                      angleOf(CharacterBoneId::Spine) * 0.5f) * 0.8f);
                case CharacterRegion::Pelvis:
                    return std::tanh((angleOf(CharacterBoneId::Pelvis) +
                                      angleOf(CharacterBoneId::LeftHip) * 0.35f +
                                      angleOf(CharacterBoneId::RightHip) * 0.35f) * 0.8f);
                case CharacterRegion::Neck:
                    return std::tanh((angleOf(CharacterBoneId::Neck) +
                                      angleOf(CharacterBoneId::Head) * 0.5f) * 0.9f);
                case CharacterRegion::LeftUpperArm:
                case CharacterRegion::RightUpperArm:
                    return std::tanh((angleOf(region == CharacterRegion::LeftUpperArm
                                                  ? CharacterBoneId::LeftShoulder
                                                  : CharacterBoneId::RightShoulder) +
                                      angleOf(region == CharacterRegion::LeftUpperArm
                                                  ? CharacterBoneId::LeftElbow
                                                  : CharacterBoneId::RightElbow) * 0.5f) * 0.8f);
                case CharacterRegion::LeftForearm:
                case CharacterRegion::RightForearm:
                    return std::tanh((angleOf(region == CharacterRegion::LeftForearm
                                                  ? CharacterBoneId::LeftElbow
                                                  : CharacterBoneId::RightElbow) +
                                      angleOf(region == CharacterRegion::LeftForearm
                                                  ? CharacterBoneId::LeftWrist
                                                  : CharacterBoneId::RightWrist) * 0.6f) * 0.8f);
                case CharacterRegion::LeftThigh:
                case CharacterRegion::RightThigh:
                    return std::tanh((angleOf(region == CharacterRegion::LeftThigh
                                                  ? CharacterBoneId::LeftHip
                                                  : CharacterBoneId::RightHip) +
                                      angleOf(region == CharacterRegion::LeftThigh
                                                  ? CharacterBoneId::LeftKnee
                                                  : CharacterBoneId::RightKnee) * 0.5f) * 0.8f);
                case CharacterRegion::LeftLowerLeg:
                case CharacterRegion::RightLowerLeg:
                    return std::tanh((angleOf(region == CharacterRegion::LeftLowerLeg
                                                  ? CharacterBoneId::LeftKnee
                                                  : CharacterBoneId::RightKnee) +
                                      angleOf(region == CharacterRegion::LeftLowerLeg
                                                  ? CharacterBoneId::LeftAnkle
                                                  : CharacterBoneId::RightAnkle) * 0.6f) * 0.8f);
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
                    return std::tanh(angleOf(region == CharacterRegion::LeftHand ||
                                             characterRegionIsLeft(region)
                        ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist) * 0.8f);
                case CharacterRegion::LeftFoot:
                case CharacterRegion::RightFoot:
                case CharacterRegion::LeftFootToes:
                case CharacterRegion::RightFootToes:
                    return std::tanh((angleOf(characterRegionIsLeft(region)
                                                  ? CharacterBoneId::LeftAnkle
                                                  : CharacterBoneId::RightAnkle) +
                                      angleOf(characterRegionIsLeft(region)
                                                  ? CharacterBoneId::LeftKnee
                                                  : CharacterBoneId::RightKnee) * 0.35f) * 0.8f);
                default:
                    return 0.0f;
            }
        };
        const auto weightFor = [](CharacterRegion region) -> float {
            switch (region) {
                case CharacterRegion::Abdomen: return 1.15f;
                case CharacterRegion::Thorax: return 0.85f;
                case CharacterRegion::Pelvis: return 0.90f;
                case CharacterRegion::Neck: return 0.78f;
                case CharacterRegion::LeftUpperArm:
                case CharacterRegion::RightUpperArm: return 0.86f;
                case CharacterRegion::LeftForearm:
                case CharacterRegion::RightForearm: return 0.68f;
                case CharacterRegion::LeftThigh:
                case CharacterRegion::RightThigh: return 0.96f;
                case CharacterRegion::LeftLowerLeg:
                case CharacterRegion::RightLowerLeg: return 0.78f;
                case CharacterRegion::LeftHand:
                case CharacterRegion::RightHand: return 0.34f;
                case CharacterRegion::LeftFoot:
                case CharacterRegion::RightFoot: return 0.38f;
                case CharacterRegion::LeftFootToes:
                case CharacterRegion::RightFootToes: return 0.26f;
                default:
                    if (characterRegionIsHandDigit(region)) return 0.22f;
                    return 0.0f;
            }
        };
        for (CharacterPrimitive& p : out) {
            if (characterRegionIsFacial(p.region) ||
                p.region == CharacterRegion::Head)
                continue;
            if (p.layer != AnatomicalLayer::SkinEpidermis &&
                p.layer != AnatomicalLayer::SkinDermis &&
                p.layer != AnatomicalLayer::SubcutaneousFat &&
                p.layer != AnatomicalLayer::DeepSubcutaneousFat &&
                p.layer != AnatomicalLayer::EpidermisBasale &&
                p.layer != AnatomicalLayer::EpidermisSpinosum &&
                p.layer != AnatomicalLayer::EpidermisGranulosum &&
                p.layer != AnatomicalLayer::EpidermisLucidum &&
                p.layer != AnatomicalLayer::EpidermisCorneum &&
                p.layer != AnatomicalLayer::SkinDermisPapillary &&
                p.layer != AnatomicalLayer::SkinDermisReticular &&
                p.layer != AnatomicalLayer::SkinAppendage &&
                p.layer != AnatomicalLayer::AdiposeSeptum)
                continue;
            const float regionWeight = weightFor(p.region);
            if (regionWeight <= 0.0f) continue;
            const float strain = regionStrain(p.region);
            if (std::abs(strain) < 1.0e-4f) continue;
            const float response = compliance * regionWeight *
                                   tensionScale * 0.045f * strain;
            const float scale = std::clamp(1.0f + response, 0.90f, 1.06f);
            if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
                for (CharacterSweepSample& sample : p.sweep) {
                    sample.radii.x = std::max(sample.radii.x * scale, 0.0005f);
                    sample.radii.y = std::max(sample.radii.y * scale, 0.0005f);
                }
            } else if (p.kind == CharacterPrimitiveKind::Sphere) {
                p.radii.x = std::max(p.radii.x * scale, 0.0005f);
            } else {
                p.radii.x = std::max(p.radii.x * scale, 0.0005f);
                p.radii.z = std::max(p.radii.z * scale, 0.0005f);
            }
        }
    }

    // Forearm pronation/supination: twist all Forearm-region primitives about
    // the posed elbow-wrist axis by wrist local-Y twist, weighted linearly
    // from elbow (0, attached) to wrist (1, matching the hand rotation).
    void applyForearmTwist() {
        if (!profile.biomechanics.articulationCouplingEnabled) return;
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const CharacterRegion region = left ? CharacterRegion::LeftForearm
                                                : CharacterRegion::RightForearm;
            if (!includes(region)) continue;
            const float twist = BiomechanicalPoseSolver::forearmTwistRadians(
                effective, left);
            if (std::abs(twist) < 1.0e-4f) continue;
            const glm::vec3 elbow = posedPos(left ? CharacterBoneId::LeftElbow
                                                  : CharacterBoneId::RightElbow);
            const glm::vec3 wrist = posedPos(left ? CharacterBoneId::LeftWrist
                                                  : CharacterBoneId::RightWrist);
            const glm::vec3 seg = wrist - elbow;
            const float len2 = glm::dot(seg, seg);
            if (len2 < 1.0e-8f) continue;
            const glm::vec3 axis = glm::normalize(seg);
            // Rotation around the proximal direction matches wrist local +Y
            // at the rest pose; rotate around the line through elbow/wrist.
            const glm::vec3 rotAxis = -axis;
            const auto weightAt = [&](const glm::vec3& p) {
                return clamp01(glm::dot(p - elbow, seg) / len2);
            };
            for (CharacterPrimitive& p : out) {
                if (p.region != region) continue;
                const glm::vec3 centerBase = p.center;
                const float centerW = weightAt(centerBase);
                const glm::quat centerRot = glm::angleAxis(twist * centerW,
                                                          rotAxis);
                glm::quat oldRot = glm::normalize(p.rotation);
                const glm::mat3 invOld = glm::mat3(glm::conjugate(oldRot));
                if (p.kind == CharacterPrimitiveKind::SweptTube &&
                    !p.sweep.empty()) {
                    for (CharacterSweepSample& sample : p.sweep) {
                        const glm::vec3 worldOld =
                            centerBase + oldRot * sample.position;
                        const float w = weightAt(worldOld);
                        const glm::quat r = glm::angleAxis(twist * w, rotAxis);
                        const glm::vec3 worldNew =
                            elbow + r * (worldOld - elbow);
                        sample.position = invOld * (worldNew - centerBase);
                    }
                }
                const glm::vec3 newCenter =
                    elbow + centerRot * (centerBase - elbow);
                p.center = newCenter;
                p.rotation = glm::normalize(centerRot * oldRot);
            }
        }
    }

    // Localized superficial muscle-to-skin deformation: existing skin
    // primitives are displaced outward near active superficial muscle bellies
    // of the same anatomical region. This is distinct from the global
    // proportions.muscleVolumeScale construction influence and keeps the
    // complete-mode skin silhouette responsive to individual activations or
    // pose-derived contraction without adding one skin primitive per muscle.
    void applyMuscleSkinContours() {
        if (muscleSkinInfluences.empty()) return;
        const float influenceScale =
            std::clamp(profile.muscleSkinInfluence, 0.0f, 1.50f);
        if (influenceScale <= 1.0e-4f) return;
        const float maxShift = 0.0085f * std::min(influenceScale, 1.5f);
        const auto smooth = [](float x) {
            const float t = clamp01(x);
            return t * t * (3.0f - 2.0f * t);
        };
        const auto displacementAt = [&](CharacterRegion region,
                                        const glm::vec3& p) {
            glm::vec3 total(0.0f);
            const glm::vec3 outward = radialNormal(region, p);
            for (const MuscleSkinInfluence& inf : muscleSkinInfluences) {
                if (inf.region != region || inf.activation <= 0.0f) continue;
                const glm::vec3 q = closestOnSegment(p, inf.a, inf.b);
                const float dist = glm::length(p - q);
                // The reach follows the local belly radius instead of one
                // fixed 5 cm halo, keeping neighbouring muscle compartments
                // from dragging the skin together.
                const float reach = std::max(0.032f, inf.radius * 3.2f);
                if (dist >= reach) continue;
                const float falloff = 1.0f - smooth(dist / reach);
                // Push predominantly along the anatomical outward normal so
                // activation produces a controlled surface contour rather
                // than a sideways lump or a spherical bulge.
                total += outward * (inf.activation * inf.radius * 0.23f *
                                    falloff * influenceScale);
            }
            const float len = glm::length(total);
            if (len > maxShift) total *= maxShift / len;
            return total;
        };
        for (CharacterPrimitive& p : out) {
            const bool epidermis =
                (p.layer == AnatomicalLayer::SkinEpidermis ||
                 p.layer == AnatomicalLayer::EpidermisBasale ||
                 p.layer == AnatomicalLayer::EpidermisSpinosum ||
                 p.layer == AnatomicalLayer::EpidermisGranulosum ||
                 p.layer == AnatomicalLayer::EpidermisLucidum ||
                 p.layer == AnatomicalLayer::EpidermisCorneum) &&
                p.style == CharacterMaterialStyle::SkinEpidermis;
            const bool dermis =
                (p.layer == AnatomicalLayer::SkinDermis ||
                 p.layer == AnatomicalLayer::SkinDermisPapillary ||
                 p.layer == AnatomicalLayer::SkinDermisReticular) &&
                p.style == CharacterMaterialStyle::SkinDermis;
            if (!epidermis && !dermis) continue;
            if (characterRegionIsFacial(p.region) ||
                p.region == CharacterRegion::Head)
                continue;
            if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
                const glm::vec3 oldCenter = p.center;
                const glm::quat rot = glm::normalize(p.rotation);
                const glm::quat invRot = glm::conjugate(rot);
                // Average the local contour shift over the sweep so a muscle
                // belly near one end of a long skin loft still translates
                // the primitive aggregate centre and local samples coherently.
                glm::vec3 centerDelta(0.0f);
                for (const CharacterSweepSample& sample : p.sweep) {
                    const glm::vec3 worldOld =
                        oldCenter + rot * sample.position;
                    centerDelta += displacementAt(p.region, worldOld);
                }
                centerDelta /= static_cast<float>(p.sweep.size());
                p.center = oldCenter + centerDelta;
                for (CharacterSweepSample& sample : p.sweep) {
                    const glm::vec3 worldOld =
                        oldCenter + rot * sample.position;
                    const glm::vec3 d = displacementAt(p.region, worldOld) -
                                        centerDelta;
                    sample.position += invRot * d;
                }
            } else {
                p.center += displacementAt(p.region, p.center);
            }
        }
    }

    void applyBreathingToPrimitive(CharacterPrimitive& p) {
        if (p.layer == AnatomicalLayer::Bone &&
            (characterBoneIsRib(p.bone) ||
             p.bone == CharacterBoneId::Sternum))
            return; // deterministic pump/bucket cage respiration already applied
        const bool torso = p.region == CharacterRegion::Thorax ||
                           p.region == CharacterRegion::Abdomen;
        if (torso) {
            const float expand = 1.0f + 0.030f * breathingValue;
            p.radii.x *= expand;
            if (p.kind != CharacterPrimitiveKind::Sphere) p.radii.z *= expand;
            if (p.kind == CharacterPrimitiveKind::SweptTube) {
                for (CharacterSweepSample& sample : p.sweep) {
                    sample.position.x *= expand;
                    sample.position.z *= expand;
                    sample.radii *= expand;
                }
            }
            if (p.kind == CharacterPrimitiveKind::RoundedBox) {
                p.radii.y *= 1.0f + 0.008f * breathingValue;
            }
            p.center.z += 0.0012f * breathingValue +
                          0.0010f * heartbeatValue;
            p.center.y += 0.0015f * breathingValue;
            if (p.region == CharacterRegion::Thorax) {
                p.radii.x *= 1.0f + 0.006f * heartbeatValue;
            }
        } else if (p.region == CharacterRegion::Neck) {
            p.center.y += 0.0008f * breathingValue;
        } else if (p.region == CharacterRegion::LeftUpperArm ||
                   p.region == CharacterRegion::RightUpperArm) {
            p.center.y += 0.0020f * breathingValue;
            if (p.layer == AnatomicalLayer::SkinEpidermis) {
                p.center.z += 0.0006f * breathingValue;
            }
        }
    }
};

}  // namespace

SkeletonPose CharacterAnatomyBuilder::effectivePose(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    const SkeletonPose& basePose, float timeSeconds) {
    SkeletonPose pose = basePose;
    profile.posture.applyToPose(pose);

    const BodyProportions& prop = profile.proportions;
    // Proportions: scale limb joint translations and author matching geometry.
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float armLen = prop.armLengthForSide(left);
        const float legLen = prop.legLengthForSide(left);
        const CharacterBoneId elbow = left ? CharacterBoneId::LeftElbow
                                           : CharacterBoneId::RightElbow;
        const CharacterBoneId wrist = left ? CharacterBoneId::LeftWrist
                                           : CharacterBoneId::RightWrist;
        const CharacterBoneId knee = left ? CharacterBoneId::LeftKnee
                                          : CharacterBoneId::RightKnee;
        const CharacterBoneId ankle = left ? CharacterBoneId::LeftAnkle
                                           : CharacterBoneId::RightAnkle;
        const auto restLength = [&](CharacterBoneId bone) {
            if (const SkeletonBone* def = skeleton.bone(bone))
                return glm::length(def->restLocalTranslation);
            return 0.0f;
        };
        // Scale limb segments relative to the calibrated rest skeleton, not
        // legacy authoring constants, so bone-local and geometry coordinates
        // remain coherent for every anthropometric profile.
        const float baseUpper = restLength(elbow);
        const float baseFore = restLength(wrist);
        const float baseThigh = restLength(knee);
        const float baseCalf = restLength(ankle);
        const float upperLen = baseUpper * armLen * prop.upperArmScale;
        const float foreLen = baseFore * armLen * prop.forearmScale;
        const float thighLen = baseThigh * legLen * prop.thighScale;
        const float calfLen = baseCalf * legLen * prop.calfScale;
        pose.localOffsets[static_cast<size_t>(elbow)] +=
            glm::vec3(0.0f, -(upperLen - baseUpper), 0.0f);
        pose.localOffsets[static_cast<size_t>(wrist)] +=
            glm::vec3(0.0f, -(foreLen - baseFore), 0.0f);
        pose.localOffsets[static_cast<size_t>(knee)] +=
            glm::vec3(0.0f, -(thighLen - baseThigh), 0.0f);
        pose.localOffsets[static_cast<size_t>(ankle)] +=
            glm::vec3(0.0f, -(calfLen - baseCalf), 0.0f);

        const HandParameters& hand = left ? profile.leftHand : profile.rightHand;
        const FootParameters& foot = left ? profile.leftFoot : profile.rightFoot;
        // Finger curls / spread / thumb opposition / length scale offsets.
        const auto boneAt = [&](CharacterBoneId l) {
            return left ? l : mirrorBone(l);
        };
        const auto applyCurl = [&](CharacterBoneId bone, float curl,
                                   float spread, bool spreadX, float sideSign) {
            const size_t idx = static_cast<size_t>(bone);
            glm::quat q = glm::normalize(glm::angleAxis(-curl,
                                         glm::vec3(1.0f, 0.0f, 0.0f)));
            if (std::abs(spread) > 1.0e-5f) {
                const float angle = spread * (spreadX ? sideSign : 1.0f);
                q = glm::normalize(q * glm::angleAxis(angle,
                                                      glm::vec3(0.0f, 0.0f, 1.0f)));
            }
            pose.localRotations[idx] =
                glm::normalize(pose.localRotations[idx] * q);
        };
        const float sideSign = left ? 1.0f : -1.0f;
        for (int digit = 0; digit < 5; ++digit) {
            const FingerParameters& fp = hand.fingers[static_cast<size_t>(digit)];
            const float spread = glm::radians(fp.spreadDeg) * sideSign;
            if (digit == 0) {
                const CharacterBoneId meta = boneAt(CharacterBoneId::LeftMetacarpal1);
                const CharacterBoneId prox = boneAt(CharacterBoneId::LeftThumbProximal);
                const CharacterBoneId dist = boneAt(CharacterBoneId::LeftThumbDistal);
                pose.localRotations[static_cast<size_t>(meta)] =
                    glm::normalize(pose.localRotations[static_cast<size_t>(meta)] *
                        glm::angleAxis(hand.thumbOpposition * 0.55f * sideSign,
                                       glm::vec3(0.0f, 1.0f, 0.0f)) *
                        glm::angleAxis(-hand.thumbOpposition * 0.35f * sideSign,
                                       glm::vec3(0.0f, 0.0f, 1.0f)));
                applyCurl(prox, fp.proximalCurl, spread, true, sideSign);
                applyCurl(dist, fp.distalCurl, 0.0f, false, 1.0f);
                const float scale = fp.lengthScale;
                const SkeletonBone* distDef = skeleton.bone(dist);
                if (distDef) {
                    pose.localOffsets[static_cast<size_t>(dist)] +=
                        distDef->restLocalTranslation * (scale - 1.0f);
                }
            } else {
                const CharacterBoneId metas[5] = {
                    boneAt(CharacterBoneId::LeftMetacarpal1),
                    boneAt(CharacterBoneId::LeftMetacarpal2),
                    boneAt(CharacterBoneId::LeftMetacarpal3),
                    boneAt(CharacterBoneId::LeftMetacarpal4),
                    boneAt(CharacterBoneId::LeftMetacarpal5)};
                const CharacterBoneId proxs[5] = {
                    boneAt(CharacterBoneId::LeftThumbProximal),
                    boneAt(CharacterBoneId::LeftIndexProximal),
                    boneAt(CharacterBoneId::LeftMiddleProximal),
                    boneAt(CharacterBoneId::LeftRingProximal),
                    boneAt(CharacterBoneId::LeftLittleProximal)};
                const CharacterBoneId mids[5] = {
                    boneAt(CharacterBoneId::LeftThumbDistal),
                    boneAt(CharacterBoneId::LeftIndexMiddle),
                    boneAt(CharacterBoneId::LeftMiddleMiddle),
                    boneAt(CharacterBoneId::LeftRingMiddle),
                    boneAt(CharacterBoneId::LeftLittleMiddle)};
                const CharacterBoneId dists[5] = {
                    boneAt(CharacterBoneId::LeftThumbDistal),
                    boneAt(CharacterBoneId::LeftIndexDistal),
                    boneAt(CharacterBoneId::LeftMiddleDistal),
                    boneAt(CharacterBoneId::LeftRingDistal),
                    boneAt(CharacterBoneId::LeftLittleDistal)};
                (void)metas;
                applyCurl(proxs[digit], fp.proximalCurl, spread, true, sideSign);
                applyCurl(mids[digit], fp.middleCurl, 0.0f, false, 1.0f);
                applyCurl(dists[digit], fp.distalCurl, 0.0f, false, 1.0f);
                const float scale = fp.lengthScale;
                if (const SkeletonBone* midDef = skeleton.bone(mids[digit])) {
                    pose.localOffsets[static_cast<size_t>(mids[digit])] +=
                        midDef->restLocalTranslation * (scale - 1.0f);
                }
                if (const SkeletonBone* distDef = skeleton.bone(dists[digit])) {
                    pose.localOffsets[static_cast<size_t>(dists[digit])] +=
                        distDef->restLocalTranslation * (scale - 1.0f);
                }
            }
        }
        // Foot toe curls + length scale offsets + ankle alignment.
        for (int toe = 0; toe < 5; ++toe) {
            const float scale = foot.toeLengthScale[static_cast<size_t>(toe)];
            const float curl = foot.toeCurl[static_cast<size_t>(toe)];
            const auto curlBone = [&](CharacterBoneId bone, float c) {
                const size_t idx = static_cast<size_t>(bone);
                pose.localRotations[idx] = glm::normalize(
                    pose.localRotations[idx] *
                    glm::angleAxis(c, glm::vec3(1.0f, 0.0f, 0.0f)));
            };
            const float toeSpread = glm::radians(
                foot.toeSpreadDeg[static_cast<size_t>(toe)]) * sideSign;
            const auto spreadBone = [&](CharacterBoneId bone) {
                const size_t idx = static_cast<size_t>(bone);
                pose.localRotations[idx] = glm::normalize(
                    pose.localRotations[idx] *
                    glm::angleAxis(toeSpread, glm::vec3(0.0f, 1.0f, 0.0f)));
            };
            if (toe == 0) {
                const CharacterBoneId prox = boneAt(CharacterBoneId::LeftHalluxProximal);
                const CharacterBoneId dist = boneAt(CharacterBoneId::LeftHalluxDistal);
                curlBone(prox, curl * 0.55f);
                spreadBone(prox);
                curlBone(dist, curl * 0.75f);
                if (const SkeletonBone* distDef = skeleton.bone(dist)) {
                    pose.localOffsets[static_cast<size_t>(dist)] +=
                        distDef->restLocalTranslation * (scale - 1.0f);
                }
            } else {
                const CharacterBoneId proxs[5] = {
                    boneAt(CharacterBoneId::LeftHalluxProximal),
                    boneAt(CharacterBoneId::LeftToe2Proximal),
                    boneAt(CharacterBoneId::LeftToe3Proximal),
                    boneAt(CharacterBoneId::LeftToe4Proximal),
                    boneAt(CharacterBoneId::LeftToe5Proximal)};
                const CharacterBoneId mids[5] = {
                    boneAt(CharacterBoneId::LeftHalluxDistal),
                    boneAt(CharacterBoneId::LeftToe2Middle),
                    boneAt(CharacterBoneId::LeftToe3Middle),
                    boneAt(CharacterBoneId::LeftToe4Middle),
                    boneAt(CharacterBoneId::LeftToe5Middle)};
                const CharacterBoneId dists[5] = {
                    boneAt(CharacterBoneId::LeftHalluxDistal),
                    boneAt(CharacterBoneId::LeftToe2Distal),
                    boneAt(CharacterBoneId::LeftToe3Distal),
                    boneAt(CharacterBoneId::LeftToe4Distal),
                    boneAt(CharacterBoneId::LeftToe5Distal)};
                curlBone(proxs[toe], curl * 0.55f);
                spreadBone(proxs[toe]);
                curlBone(mids[toe], curl * 0.70f);
                curlBone(dists[toe], curl * 0.65f);
                if (const SkeletonBone* midDef = skeleton.bone(mids[toe])) {
                    pose.localOffsets[static_cast<size_t>(mids[toe])] +=
                        midDef->restLocalTranslation * (scale - 1.0f);
                }
                if (const SkeletonBone* distDef = skeleton.bone(dists[toe])) {
                    pose.localOffsets[static_cast<size_t>(dists[toe])] +=
                        distDef->restLocalTranslation * (scale - 1.0f);
                }
            }
        }
        if (std::abs(foot.ankleAlignmentDeg) > 1.0e-4f) {
            const CharacterBoneId ankleBone =
                left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
            pose.localRotations[static_cast<size_t>(ankleBone)] =
                glm::normalize(pose.localRotations[static_cast<size_t>(ankleBone)] *
                    glm::angleAxis(glm::radians(foot.ankleAlignmentDeg * sideSign),
                                   glm::vec3(0.0f, 0.0f, 1.0f)));
        }
    }

    // Jaw opening drives the mandible joint (positive local X opens).
    const float chewWave = profile.face.chew *
        (0.5f + 0.5f * std::sin(2.0f * kPi * 1.2f * timeSeconds));
    const float actionJawOpen =
        profile.face.facialAction(FacialAction::JawOpen);
    const float actionJawClose =
        profile.face.facialAction(FacialAction::JawClose);
    const float actionJawTension =
        profile.face.facialAction(FacialAction::JawTension);
    const float jawAmount = clamp01(
        std::max(profile.face.jawOpen, actionJawOpen) +
        chewWave * 0.18f +
        profile.face.speak * 0.08f *
            (0.5f + 0.5f * std::sin(6.0f * timeSeconds)) -
        0.15f * actionJawClose - 0.05f * actionJawTension);
    if (jawAmount > 1.0e-4f) {
        const size_t idx = static_cast<size_t>(CharacterBoneId::Mandible);
        pose.localRotations[idx] = glm::normalize(
            pose.localRotations[idx] * rotX(glm::radians(jawAmount * 26.0f)));
    }
    // Subtle postural micro-sway (deterministic, bounded).
    if (profile.microMotionEnabled && profile.posturalSwayAmplitude > 1.0e-4f) {
        const float a = profile.posturalSwayAmplitude * 0.012f;
        const float s1 = std::sin(2.0f * kPi * 0.11f * timeSeconds);
        const float s2 = std::sin(2.0f * kPi * 0.11f * timeSeconds + 0.9f);
        const size_t spine = static_cast<size_t>(CharacterBoneId::Spine);
        const size_t chest = static_cast<size_t>(CharacterBoneId::Chest);
        const size_t head = static_cast<size_t>(CharacterBoneId::Head);
        pose.localRotations[spine] = glm::normalize(
            pose.localRotations[spine] * rotZ(a * s1));
        pose.localRotations[chest] = glm::normalize(
            pose.localRotations[chest] * rotX(a * 0.6f * s2));
        pose.localRotations[head] = glm::normalize(
            pose.localRotations[head] * rotY(a * 0.8f * s2));
    }
    pose = BiomechanicalPoseSolver::solve(skeleton, profile, pose);
    return pose;
}

std::array<CharacterNailFrame, 20> CharacterAnatomyBuilder::extractNailFrames(
    const std::vector<CharacterPrimitive>& primitives) {
    std::array<CharacterNailFrame, 20> out{};
    for (const CharacterPrimitive& p : primitives) {
        if (p.layer != AnatomicalLayer::Nails ||
            p.style != CharacterMaterialStyle::Nail)
            continue;
        if (p.kind != CharacterPrimitiveKind::CurvedPlate &&
            !(p.kind == CharacterPrimitiveKind::SweptTube &&
              p.sweep.size() >= 2u))
            continue;
        bool toe = false;
        bool left = characterRegionIsLeft(p.region);
        int digit = -1;
        switch (p.region) {
            case CharacterRegion::LeftThumb: left = true; digit = 0; break;
            case CharacterRegion::LeftIndexFinger: left = true; digit = 1; break;
            case CharacterRegion::LeftMiddleFinger: left = true; digit = 2; break;
            case CharacterRegion::LeftRingFinger: left = true; digit = 3; break;
            case CharacterRegion::LeftLittleFinger: left = true; digit = 4; break;
            case CharacterRegion::RightThumb: left = false; digit = 0; break;
            case CharacterRegion::RightIndexFinger: left = false; digit = 1; break;
            case CharacterRegion::RightMiddleFinger: left = false; digit = 2; break;
            case CharacterRegion::RightRingFinger: left = false; digit = 3; break;
            case CharacterRegion::RightLittleFinger: left = false; digit = 4; break;
            case CharacterRegion::LeftFootToes:
                left = true; toe = true;
                digit = toeDigitForBone(p.bone);
                break;
            case CharacterRegion::RightFootToes:
                left = false; toe = true;
                digit = toeDigitForBone(p.bone);
                break;
            default: break;
        }
        if (digit < 0 || digit > 4) continue;
        const uint32_t slot = static_cast<uint32_t>(
            (left ? 0 : 10) + (toe ? 5 : 0) + digit);
        if (slot >= out.size()) continue;
        const glm::quat rot = glm::normalize(p.rotation);
        if (p.kind == CharacterPrimitiveKind::CurvedPlate) {
            CharacterNailFrame frame;
            frame.center = p.center;
            frame.along = glm::normalize(rot * glm::vec3(0.0f, 1.0f, 0.0f));
            frame.dorsal = glm::normalize(rot * glm::vec3(0.0f, 0.0f, 1.0f));
            frame.halfLength = std::max(p.radii.y, 0.0005f);
            frame.halfWidth = std::max(p.radii.x, 0.0004f);
            frame.halfThickness = std::max(p.radii.z, 0.0001f);
            frame.toe = toe;
            out[slot] = frame;
            continue;
        }
        const glm::vec3 localSpan =
            p.sweep.back().position - p.sweep.front().position;
        const float spanLen = glm::length(localSpan);
        if (spanLen < 1.0e-5f) continue;
        // Legacy swept transverse plates; kept for backwards compatibility
        // with older cached templates.
        const glm::vec3 lateral = glm::normalize(rot * (localSpan / spanLen));
        glm::vec3 dorsalSum(0.0f);
        for (const CharacterSweepSample& sample : p.sweep)
            dorsalSum += rot * sample.normal;
        glm::vec3 dorsal = dorsalSum - lateral * glm::dot(dorsalSum, lateral);
        if (glm::length(dorsal) < 1.0e-5f) {
            const glm::vec3 fallback = rot * glm::vec3(0.0f, 0.0f, 1.0f);
            dorsal = fallback - lateral * glm::dot(fallback, lateral);
        }
        if (glm::length(dorsal) < 1.0e-5f) dorsal = glm::vec3(0.0f, 1.0f, 0.0f);
        dorsal = glm::normalize(dorsal);
        glm::vec3 along = glm::cross(dorsal, lateral);
        if (glm::length(along) < 1.0e-5f) {
            const glm::vec3 fallback = rot * glm::vec3(0.0f, 1.0f, 0.0f);
            along = fallback - dorsal * glm::dot(fallback, dorsal);
        }
        along = glm::normalize(along);
        CharacterNailFrame frame;
        frame.center = p.center;
        frame.along = along;
        frame.dorsal = dorsal;
        float maxHalfLength = 0.0005f;
        float maxHalfWidth = 0.0004f;
        float maxThick = 0.0001f;
        for (const CharacterSweepSample& sample : p.sweep) {
            maxHalfLength = std::max(maxHalfLength,
                std::max(sample.radii.x, 0.0005f));
            maxHalfWidth = std::max(maxHalfWidth,
                std::abs(glm::dot(rot * sample.position, lateral)));
            maxThick = std::max(maxThick, sample.radii.y);
        }
        frame.halfLength = maxHalfLength;
        frame.halfWidth = maxHalfWidth;
        frame.halfThickness = maxThick;
        frame.toe = toe;
        out[slot] = frame;
    }
    return out;
}

std::vector<CharacterPrimitive> CharacterAnatomyBuilder::buildAll(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile, const SkeletonPose& basePose,
    const MuscleActivationState* activation, float timeSeconds,
    float breathing, bool activationResolved,
    const std::vector<MuscleDefinition>* muscleCatalogue,
    const std::vector<TendonDefinition>* tendonCatalogue,
    const std::vector<FasciaDefinition>* fasciaCatalogue) {
    Builder builder(skeleton, profile, basePose, activation, timeSeconds,
                    breathing, CharacterRegion::Count, activationResolved,
                    muscleCatalogue, tendonCatalogue, fasciaCatalogue);
    return builder.run();
}

std::vector<CharacterPrimitive> CharacterAnatomyBuilder::buildRegion(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile, CharacterRegion region,
    const SkeletonPose& basePose, const MuscleActivationState* activation,
    float timeSeconds, float breathing, bool activationResolved,
    const std::vector<MuscleDefinition>* muscleCatalogue,
    const std::vector<TendonDefinition>* tendonCatalogue,
    const std::vector<FasciaDefinition>* fasciaCatalogue) {
    Builder builder(skeleton, profile, basePose, activation, timeSeconds,
                    breathing, region, activationResolved,
                    muscleCatalogue, tendonCatalogue, fasciaCatalogue);
    return builder.run();
}
