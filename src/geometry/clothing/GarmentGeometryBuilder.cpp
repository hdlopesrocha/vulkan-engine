#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/core/clothing/GarmentBoneBinding.hpp"
#include <set>
#include <string>

// Known component parameters consumed by GarmentGeometryBuilder. Kept in one
// place so outfit/UI validation and the builder never drift apart.
bool GarmentGeometryBuilder::supportsParameter(const std::string& key) {
    static const std::set<std::string> kKeys = {
        "backDrop", "calfScale", "columnSpacing", "count", "depth",
        "depthScale", "drop", "face", "frontDrop", "heelHeight",
        "heelWidthScale", "height", "heightScale", "hemFlare", "hemScale",
        "kneeScale", "length", "loopWidth", "lowerBody", "offsetX", "offsetY",
        "profilePower", "radialThickness", "radius", "rows",
        "shoulderCapScale", "soleHeight", "spacing", "startOffset", "style",
        "tailLength", "tailWidth", "thickness", "thighScale", "toeScale",
        "toeSpring", "volumeScale", "width", "widthScale"};
    return kKeys.find(key) != kKeys.end();
}


namespace {

constexpr float kPi = 3.14159265358979323846f;

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }
float lerp(float a, float b, float t) { return a + (b - a) * t; }

struct BodyRef {
    BodyProportions prop;
    glm::vec3 pelvis{0.0f, 0.97f, 0.0f};
    glm::vec3 spine{0.0f, 1.09f, 0.0f};
    glm::vec3 chest{0.0f, 1.29f, 0.0f};
    glm::vec3 neck{0.0f, 1.55f, 0.0f};
    glm::vec3 head{0.0f, 1.64f, 0.0f};
    std::array<glm::vec3, 2> shoulder{};
    std::array<glm::vec3, 2> elbow{};
    std::array<glm::vec3, 2> wrist{};
    std::array<glm::vec3, 2> hip{};
    std::array<glm::vec3, 2> knee{};
    std::array<glm::vec3, 2> ankle{};
    std::array<float, 2> armLength{};
    std::array<float, 2> legLength{};
    std::array<float, 2> footLength{};
    std::array<float, 2> footWidth{};
    std::array<float, 2> muscleVolume{1.0f, 1.0f};
    float torsoLength = 0.53f;

    float waistY() const { return lerp(pelvis.y, spine.y, 0.55f) + 0.01f; }
    float chestY() const { return chest.y; }
    float shoulderY() const { return 0.5f * (shoulder[0].y + shoulder[1].y); }
    float torsoLengthScale() const {
        return std::clamp(torsoLength / 0.53f, 0.6f, 1.6f);
    }
    float armLengthScale(int side) const {
        return std::clamp(armLength[side] / 0.51f, 0.55f, 1.7f);
    }
    float legLengthScale(int side) const {
        return std::clamp(legLength[side] / 0.87f, 0.55f, 1.7f);
    }
};

BodyRef makeBodyRef(const GarmentBodyMeasurements& measurements) {
    BodyRef ref;
    ref.prop = measurements.proportions;
    ref.prop.sanitize();
    ref.pelvis = measurements.pelvis;
    ref.spine = measurements.spine;
    ref.chest = measurements.chest;
    ref.neck = measurements.neck;
    ref.head = measurements.head;
    ref.shoulder = measurements.shoulder;
    ref.elbow = measurements.elbow;
    ref.wrist = measurements.wrist;
    ref.hip = measurements.hip;
    ref.knee = measurements.knee;
    ref.ankle = measurements.ankle;
    ref.armLength = measurements.armLength;
    ref.legLength = measurements.legLength;
    ref.footLength = measurements.footLength;
    ref.footWidth = measurements.footWidth;
    ref.muscleVolume = measurements.muscleVolume;
    ref.torsoLength = measurements.torsoLength;
    ref.prop.height = std::max(measurements.height, 0.5f);
    return ref;
}

CharacterRegion regionForAttachment(const std::string& attachment) {
    static const std::map<std::string, CharacterRegion> kMap = {
        {"torso", CharacterRegion::Thorax},
        {"chest", CharacterRegion::Thorax},
        {"upper_torso", CharacterRegion::Thorax},
        {"shoulders", CharacterRegion::Thorax},
        {"neck", CharacterRegion::Neck},
        {"collar", CharacterRegion::Neck},
        {"head", CharacterRegion::Head},
        {"hat", CharacterRegion::Head},
        {"abdomen", CharacterRegion::Abdomen},
        {"waist", CharacterRegion::Abdomen},
        {"pelvis", CharacterRegion::Pelvis},
        {"hips", CharacterRegion::Pelvis},
        {"legs", CharacterRegion::Pelvis},
        {"upper_arm", CharacterRegion::LeftUpperArm},
        {"sleeve", CharacterRegion::LeftUpperArm},
        {"elbow", CharacterRegion::LeftForearm},
        {"forearm", CharacterRegion::LeftForearm},
        {"wrist", CharacterRegion::LeftForearm},
        {"cuff", CharacterRegion::LeftForearm},
        {"hand", CharacterRegion::LeftHand},
        {"hands", CharacterRegion::LeftHand},
        {"glove", CharacterRegion::LeftHand},
        {"thigh", CharacterRegion::LeftThigh},
        {"knee", CharacterRegion::LeftLowerLeg},
        {"calf", CharacterRegion::LeftLowerLeg},
        {"ankle", CharacterRegion::LeftLowerLeg},
        {"hem", CharacterRegion::Pelvis},
        {"foot", CharacterRegion::LeftFoot},
        {"feet", CharacterRegion::LeftFoot},
        {"footwear", CharacterRegion::LeftFoot},
        {"shoe", CharacterRegion::LeftFoot},
        {"boot", CharacterRegion::LeftFoot},
    };
    const auto it = kMap.find(attachment);
    return it != kMap.end() ? it->second : CharacterRegion::Thorax;
}

glm::quat quatAlignY(const glm::vec3& direction) {
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    const glm::vec3 d = glm::normalize(direction);
    const float dot = std::clamp(glm::dot(y, d), -1.0f, 1.0f);
    if (dot > 0.9999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (dot < -0.9999f)
        return glm::angleAxis(kPi, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec3 axis = glm::normalize(glm::cross(y, d));
    return glm::angleAxis(std::acos(dot), axis);
}

glm::vec3 rotateEulerDeg(const glm::vec3& eulerDeg) {
    const glm::vec3 r = glm::radians(eulerDeg);
    return r;
}

glm::quat quatFromEulerDeg(const glm::vec3& eulerDeg) {
    const glm::vec3 r = rotateEulerDeg(eulerDeg);
    const glm::quat qx = glm::angleAxis(r.x, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qy = glm::angleAxis(r.y, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qz = glm::angleAxis(r.z, glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::normalize(qz * qy * qx);
}

void initPrimitive(CharacterPrimitive& p, CharacterMaterialStyle style,
                   uint32_t group, CharacterRegion region,
                   CharacterBoneId bone) {
    p.style = style;
    p.layer = AnatomicalLayer::HairClothing;
    p.surfaceGroup = group;
    p.region = region;
    p.bone = bone;
    p.blendRadius = 0.0f;
}

void addEllipsoid(std::vector<CharacterPrimitive>& out, const glm::vec3& center,
                  const glm::vec3& radii, const glm::quat& rotation,
                  CharacterMaterialStyle style, uint32_t group,
                  CharacterRegion region, CharacterBoneId bone,
                  bool subtractive = false, float blend = 0.0f) {
    CharacterPrimitive p;
    initPrimitive(p, style, group, region, bone);
    p.kind = CharacterPrimitiveKind::Ellipsoid;
    p.center = center;
    p.rotation = rotation;
    p.radii = glm::max(radii, glm::vec3(0.004f));
    p.subtractive = subtractive;
    p.blendRadius = blend;
    out.push_back(p);
}

void addRoundedBox(std::vector<CharacterPrimitive>& out,
                   const glm::vec3& center, const glm::vec3& halfExtents,
                   float bevel, const glm::quat& rotation,
                   CharacterMaterialStyle style, uint32_t group,
                   CharacterRegion region, CharacterBoneId bone,
                   bool subtractive = false, float blend = 0.0f) {
    CharacterPrimitive p;
    initPrimitive(p, style, group, region, bone);
    p.kind = CharacterPrimitiveKind::RoundedBox;
    p.center = center;
    p.rotation = rotation;
    p.radii = glm::max(halfExtents, glm::vec3(0.003f));
    p.bevel = std::max(0.0f, bevel);
    p.subtractive = subtractive;
    p.blendRadius = blend;
    out.push_back(p);
}

void addTaperedCapsule(std::vector<CharacterPrimitive>& out,
                       const glm::vec3& center, float radiusBottom,
                       float radiusTop, float halfLength,
                       const glm::quat& rotation,
                       CharacterMaterialStyle style, uint32_t group,
                       CharacterRegion region, CharacterBoneId bone,
                       bool subtractive = false, float blend = 0.0f) {
    CharacterPrimitive p;
    initPrimitive(p, style, group, region, bone);
    p.kind = CharacterPrimitiveKind::TaperedCapsule;
    p.center = center;
    p.rotation = rotation;
    p.radii = glm::vec3(std::max(radiusBottom, 0.003f),
                        std::max(radiusTop, 0.003f),
                        std::max(halfLength, 0.004f));
    p.subtractive = subtractive;
    p.blendRadius = blend;
    out.push_back(p);
}

void addCurvedPlate(std::vector<CharacterPrimitive>& out,
                    const glm::vec3& center, const glm::vec3& halfExtents,
                    float bevel, const glm::vec2& curvature,
                    const glm::quat& rotation, float profilePower,
                    float taper, CharacterMaterialStyle style, uint32_t group,
                    CharacterRegion region, CharacterBoneId bone,
                    float blend = 0.0f) {
    CharacterPrimitive p;
    initPrimitive(p, style, group, region, bone);
    p.kind = CharacterPrimitiveKind::CurvedPlate;
    p.center = center;
    p.rotation = rotation;
    p.radii = glm::max(halfExtents, glm::vec3(0.002f));
    p.bevel = std::max(0.0f, bevel);
    p.curvature = curvature;
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(taper, 0.45f, 1.10f);
    p.blendRadius = blend;
    out.push_back(p);
}

void addSweptTube(std::vector<CharacterPrimitive>& out,
                  const std::vector<glm::vec3>& worldPositions,
                  const std::vector<glm::vec2>& halfRadii,
                  const glm::vec3& normalHint, float profilePower,
                  float capScale, CharacterMaterialStyle style, uint32_t group,
                  CharacterRegion region, CharacterBoneId bone,
                  bool subtractive = false, float blend = 0.0f) {
    if (worldPositions.empty()) return;
    const size_t count = std::min<size_t>(worldPositions.size(), 32u);
    glm::vec3 centroid(0.0f);
    for (size_t i = 0; i < count; ++i) centroid += worldPositions[i];
    centroid /= static_cast<float>(count);
    CharacterPrimitive p;
    initPrimitive(p, style, group, region, bone);
    p.kind = CharacterPrimitiveKind::SweptTube;
    p.center = centroid;
    p.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    p.profilePower = std::clamp(profilePower, 2.0f, 4.0f);
    p.sweepCapScale = std::clamp(capScale, 0.05f, 1.5f);
    p.subtractive = subtractive;
    p.blendRadius = blend;
    p.sweep.reserve(count);
    float meanW = 0.0f, meanH = 0.0f, pathLen = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        CharacterSweepSample sample;
        sample.position = worldPositions[i] - centroid;
        sample.radii = glm::max(halfRadii[i], glm::vec2(0.003f));
        sample.normal = glm::length(normalHint) > 1.0e-6f
                            ? glm::normalize(normalHint)
                            : glm::vec3(0.0f, 0.0f, 1.0f);
        meanW += sample.radii.x;
        meanH += sample.radii.y;
        if (i > 0) pathLen += glm::length(worldPositions[i] - worldPositions[i - 1]);
        p.sweep.push_back(sample);
    }
    meanW /= static_cast<float>(count);
    meanH /= static_cast<float>(count);
    p.radii = glm::vec3(meanW, meanH, std::max(pathLen * 0.5f, 0.01f));
    out.push_back(std::move(p));
}

void addClosedRing(std::vector<CharacterPrimitive>& out, const glm::vec3& center,
                   float halfX, float halfZ, float radialHalfWidth,
                   float verticalHalfHeight, CharacterMaterialStyle style,
                   uint32_t group, CharacterRegion region,
                   CharacterBoneId bone, float profilePower = 2.0f) {
    constexpr int kSegments = 12;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    positions.reserve(kSegments + 1);
    radii.reserve(kSegments + 1);
    for (int i = 0; i <= kSegments; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) /
                            static_cast<float>(kSegments);
        positions.push_back(center + glm::vec3(std::cos(angle) * halfX,
                                               0.0f,
                                               std::sin(angle) * halfZ));
        radii.emplace_back(radialHalfWidth, verticalHalfHeight);
    }
    addSweptTube(out, positions, radii, glm::vec3(0.0f, 1.0f, 0.0f),
                 profilePower, 1.0f, style, group, region, bone);
}

struct Anchor {
    bool valid = false;
    bool shell = false;  // torso/pelvis shell with separate hem ellipse
    glm::vec3 center{0.0f};
    glm::vec3 hemCenter{0.0f};
    float halfWidth = 0.0f;
    float halfDepth = 0.0f;
    float radius = 0.0f;
    float topY = 0.0f;
    float bottomY = 0.0f;
    float topHalfWidth = 0.0f;
    float topHalfDepth = 0.0f;
    float hemHalfWidth = 0.0f;
    float hemHalfDepth = 0.0f;
    float frontZ = 0.0f;
    float outerHalfWidth = 0.0f;
    float outerHalfDepth = 0.0f;
};

struct ComponentResult {
    std::vector<CharacterPrimitive> additive;
    std::vector<CharacterPrimitive> subtractive;
    Anchor anchor;
};

struct BuildContext {
    const GarmentDefinition& definition;
    const GarmentFitParameters& fit;
    BodyRef body;
    CharacterMaterialStyle style;
};

float torsoClearanceAt(const GarmentFitParameters& fit, const BodyRef& body,
                       float y) {
    const float hipY = body.pelvis.y;
    const float waistY = body.waistY();
    const float chestY = body.chestY();
    const float shoulderY = body.shoulderY();
    if (y <= hipY) return fit.hipClearance;
    if (y <= waistY)
        return lerp(fit.hipClearance, fit.waistClearance,
                    (y - hipY) / std::max(waistY - hipY, 1.0e-4f));
    if (y <= chestY)
        return lerp(fit.waistClearance, fit.chestClearance,
                    (y - waistY) / std::max(chestY - waistY, 1.0e-4f));
    if (y <= shoulderY)
        return lerp(fit.chestClearance, fit.shoulderClearance,
                    (y - chestY) / std::max(shoulderY - chestY, 1.0e-4f));
    return fit.shoulderClearance;
}

glm::vec2 torsoBodyHalf(const BodyRef& body, float y) {
    const float hipY = body.pelvis.y;
    const float waistY = body.waistY();
    const float chestY = body.chestY();
    const float shoulderY = body.shoulderY();
    const glm::vec2 hip(body.prop.hipWidth * 0.5f,
                        body.prop.hipDepth * 0.5f);
    const glm::vec2 waist(body.prop.waistWidth * 0.5f,
                          body.prop.waistDepth * 0.5f);
    const glm::vec2 chest(body.prop.chestWidth * 0.5f,
                          body.prop.chestDepth * 0.5f);
    const glm::vec2 shoulder(body.prop.shoulderWidth * 0.5f * 0.86f,
                             body.prop.chestDepth * 0.5f * 0.88f);
    const glm::vec2 neck(0.062f, 0.055f);
    if (y <= hipY) return hip;
    if (y <= waistY)
        return glm::mix(hip, waist,
                        clamp01((y - hipY) / std::max(waistY - hipY, 1.0e-4f)));
    if (y <= chestY)
        return glm::mix(waist, chest,
                        clamp01((y - waistY) / std::max(chestY - waistY, 1.0e-4f)));
    if (y <= shoulderY)
        return glm::mix(chest, shoulder,
                        clamp01((y - chestY) / std::max(shoulderY - chestY, 1.0e-4f)));
    return glm::mix(shoulder, neck,
                    clamp01((y - shoulderY) / std::max(body.neck.y - shoulderY, 1.0e-4f)));
}

ComponentResult buildTorsoShell(const BuildContext& ctx,
                                const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const bool lowerBody = comp.parameter("lowerBody", 0.0f) > 0.5f;
    const float widthScale = std::max(0.2f, comp.parameter("widthScale", 1.0f));
    const float depthScale = std::max(0.2f, comp.parameter("depthScale", 1.0f));
    const float profilePower = std::clamp(comp.parameter("profilePower", 2.4f),
                                          2.0f, 4.0f);
    const float fade = clamp01(comp.parameter("hemFlare", fit.hemFlare));
    float topY = body.shoulderY() - 0.015f;
    float bottomY = 0.0f;
    if (lowerBody) {
        topY = body.waistY() + 0.02f;
        const float length =
            comp.parameter("length", 0.21f) * body.torsoLengthScale();
        bottomY = topY - std::clamp(length + fit.hemDrop, 0.08f, 0.62f);
    } else {
        const float length =
            comp.parameter("length", 0.60f) * body.torsoLengthScale();
        bottomY = topY - std::clamp(length + fit.hemDrop, 0.15f, 1.55f);
    }
    const float range = std::max(topY - bottomY, 0.08f);
    auto outerRadii = [&](float y) {
        glm::vec2 base = torsoBodyHalf(body, y);
        if (lowerBody) {
            const float hipY = body.pelvis.y;
            const float waistY = body.waistY();
            const glm::vec2 hip(body.prop.hipWidth * 0.5f,
                                body.prop.hipDepth * 0.5f);
            const glm::vec2 waist(body.prop.waistWidth * 0.5f,
                                  body.prop.waistDepth * 0.5f);
            if (y <= hipY) {
                const float t = clamp01((hipY - y) / std::max(hipY - bottomY, 0.02f));
                base = hip * lerp(1.0f, 0.94f, t);
            } else {
                base = glm::mix(waist, hip,
                                clamp01((y - waistY) /
                                        std::max(hipY - waistY, 1.0e-4f)));
            }
        }
        const float clearance = torsoClearanceAt(fit, body, y) +
                                fit.waistHipAllowance *
                                    (lowerBody ? 1.0f
                                               : clamp01((body.chestY() + 0.10f - y) /
                                                         std::max(body.chestY(), 0.1f)));
        const float hemT = lowerBody
            ? 0.0f
            : clamp01((bottomY + 0.20f - y) / 0.20f);
        const float flare = fade * hemT;
        const float w = base.x * widthScale + clearance + fit.easeAllowance +
                        (fit.volume - 1.0f) * base.x * widthScale + flare +
                        fit.fabricThickness;
        const float d = base.y * depthScale + clearance + fit.easeAllowance +
                        (fit.volume - 1.0f) * base.y * depthScale +
                        flare * 0.75f + fit.fabricThickness;
        return glm::vec2(std::max(w, 0.02f), std::max(d, 0.02f));
    };
    const float topStationY = topY;
    std::array<float, 8> fractions = {0.0f, 0.14f, 0.30f, 0.47f,
                                      0.64f, 0.80f, 0.92f, 1.0f};
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    float maxHalfW = 0.0f, maxHalfD = 0.0f;
    for (float t : fractions) {
        const float y = lerp(bottomY, topStationY, t);
        const glm::vec2 r = outerRadii(y);
        positions.emplace_back(0.0f, y, 0.0f);
        radii.push_back(r);
        maxHalfW = std::max(maxHalfW, r.x);
        maxHalfD = std::max(maxHalfD, r.y);
    }
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                 profilePower, 0.35f, ctx.style, group,
                 regionForAttachment(comp.attachmentRegion),
                 CharacterBoneId::Chest);
    // Inner cavities: five overlapping subtractive ellipsoids follow the
    // torso silhouette closely enough to leave a hollow shell with fabric
    // thickness and an open hem (the lowest cavity extends below the hem;
    // the top cavity tapers to the neck opening leaving the shoulder yoke).
    const float thickness = fit.fabricThickness;
    const float cutBlend = 0.004f;
    const std::array<float, 5> cutCenters = {0.10f, 0.28f, 0.46f, 0.64f, 0.82f};
    for (size_t i = 0; i < cutCenters.size(); ++i) {
        const float t = cutCenters[i];
        const float cy = lerp(bottomY, topY, t);
        const glm::vec2 outer = outerRadii(cy);
        const float innerW =
            std::max(0.012f, outer.x - thickness * 1.15f - 0.001f);
        const float innerD =
            std::max(0.012f, outer.y - thickness * 1.15f - 0.001f);
        float ry = range * 0.55f;
        if (i + 1u == cutCenters.size()) {
            const float topGap = std::max(0.01f, topY - cy);
            ry = std::min(ry, topGap / 0.92f);
        }
        addEllipsoid(result.subtractive, glm::vec3(0.0f, cy, 0.0f),
                     glm::vec3(innerW, ry, innerD),
                     glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                     regionForAttachment(comp.attachmentRegion),
                     CharacterBoneId::Chest, true, cutBlend);
    }
    if (lowerBody) {
        const glm::vec2 topR = outerRadii(topY);
        addEllipsoid(result.subtractive,
                     glm::vec3(0.0f, topY + 0.035f, 0.0f),
                     glm::vec3(std::max(0.02f, topR.x - thickness * 1.3f),
                               0.075f,
                               std::max(0.02f, topR.y - thickness * 1.3f)),
                     glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                     regionForAttachment(comp.attachmentRegion),
                     CharacterBoneId::Pelvis, true, cutBlend);
    }
    const glm::vec2 bottomR = outerRadii(bottomY);
    const glm::vec2 topR = outerRadii(topY);
    result.anchor.valid = true;
    result.anchor.shell = true;
    result.anchor.center = glm::vec3(0.0f, 0.5f * (topY + bottomY), 0.0f);
    result.anchor.hemCenter = glm::vec3(0.0f, bottomY, 0.0f);
    result.anchor.halfWidth = maxHalfW;
    result.anchor.halfDepth = maxHalfD;
    result.anchor.outerHalfWidth = maxHalfW;
    result.anchor.outerHalfDepth = maxHalfD;
    result.anchor.topY = topY;
    result.anchor.bottomY = bottomY;
    result.anchor.topHalfWidth = topR.x;
    result.anchor.topHalfDepth = topR.y;
    result.anchor.hemHalfWidth = bottomR.x;
    result.anchor.hemHalfDepth = bottomR.y;
    result.anchor.frontZ = maxHalfD;
    result.anchor.radius = 0.0f;
    return result;
}

glm::vec3 armPointAt(const BodyRef& body, int side, float distance) {
    const glm::vec3 shoulder = body.shoulder[side];
    const glm::vec3 elbow = body.elbow[side];
    const glm::vec3 wrist = body.wrist[side];
    const float upperLen = glm::length(elbow - shoulder);
    const float foreLen = glm::length(wrist - elbow);
    if (distance <= upperLen) {
        return glm::mix(shoulder, elbow,
                        clamp01(distance / std::max(upperLen, 1.0e-4f)));
    }
    return glm::mix(elbow, wrist,
                    clamp01((distance - upperLen) /
                            std::max(foreLen, 1.0e-4f)));
}

ComponentResult buildSleeve(const BuildContext& ctx,
                            const GarmentComponent& comp, int side,
                            uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float upperLen = glm::length(body.elbow[side] - body.shoulder[side]);
    const float foreLen = glm::length(body.wrist[side] - body.elbow[side]);
    const float totalLen = std::max(upperLen + foreLen, 0.10f);
    const float designLength =
        comp.parameter("length", 0.50f) * body.armLengthScale(side);
    const float length = std::clamp(designLength, 0.03f, totalLen);
    const float widthScale = std::max(0.3f, comp.parameter("widthScale", 1.0f));
    const float sleeveCapScale = std::max(0.3f, comp.parameter("shoulderCapScale", 1.0f));
    const float sign = side == 0 ? 1.0f : -1.0f;
    const glm::vec3 shoulder = body.shoulder[side];
    const glm::vec3 inward = glm::vec3(-sign * 0.047f, 0.012f, 0.0f);
    const float thickness = fit.fabricThickness;
    const float limbVolumeScale =
        std::clamp(body.muscleVolume[side], 0.75f, 1.35f);
    auto baseRadiusAt = [&](float distance) {
        if (distance <= upperLen) {
            const float u = clamp01(distance / std::max(upperLen, 1.0e-4f));
            return lerp(0.056f, 0.045f, u) * limbVolumeScale;
        }
        const float u = clamp01((distance - upperLen) /
                                std::max(foreLen, 1.0e-4f));
        return lerp(0.045f, 0.034f, u) * limbVolumeScale;
    };
    auto clearanceAt = [&](float distance) {
        const float t = clamp01(distance / std::max(totalLen, 1.0e-4f));
        return lerp(fit.upperArmClearance, fit.forearmClearance,
                    clamp01((t - 0.35f) / 0.65f));
    };
    auto outerRadiusAt = [&](float distance) {
        const float base = baseRadiusAt(distance) * widthScale;
        const float volumeExtra =
            (fit.sleeveVolume - 1.0f) * baseRadiusAt(distance);
        return std::max(0.012f, base + clearanceAt(distance) +
                                     fit.easeAllowance * 0.35f + volumeExtra +
                                     thickness);
    };
    // Rest-pose arms hang beside the torso. Larger garments need their sleeve
    // tubes shifted outward so the hollow sleeve wall clears the torso body
    // surface while still containing the arm; the shoulder cap bridges the
    // resulting seam into the garment torso shell.
    const float shoulderAbsX = std::abs(shoulder.x);
    const float torsoHalfX = body.prop.chestWidth * 0.5f;
    const float requiredCenterX =
        torsoHalfX + 0.002f + outerRadiusAt(0.0f);
    const float sleeveCenterX =
        std::max(shoulderAbsX + 0.015f, requiredCenterX);
    const float outwardDistance = sleeveCenterX - shoulderAbsX;
    const glm::vec3 outward(sign * outwardDistance, 0.0f, 0.0f);
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    // Shoulder cap inserted into the torso shoulder region, then along arm.
    const glm::vec3 capCenter = shoulder + inward + outward;
    const float capRadius =
        std::max(0.03f, (outerRadiusAt(0.0f) + 0.012f) * sleeveCapScale);
    positions.push_back(capCenter);
    radii.emplace_back(capRadius, capRadius);
    const glm::vec3 shoulderStation =
        shoulder + outward + glm::vec3(0.0f, -0.01f, 0.0f);
    positions.push_back(shoulderStation);
    const float shoulderR = outerRadiusAt(0.0f);
    radii.emplace_back(shoulderR, shoulderR);
    const float sampleDistances[5] = {length * 0.22f, length * 0.45f,
                                      length * 0.68f, length * 0.86f,
                                      length};
    for (float d : sampleDistances) {
        if (d <= 0.03f && positions.size() > 2) continue;
        const glm::vec3 p =
            armPointAt(body, side, std::max(d, 0.04f)) + outward;
        const float r = outerRadiusAt(d);
        positions.push_back(p);
        radii.emplace_back(r, r);
    }
    const CharacterRegion region =
        side == 0 ? CharacterRegion::LeftUpperArm
                  : CharacterRegion::RightUpperArm;
    const CharacterBoneId bone =
        side == 0 ? CharacterBoneId::LeftShoulder
                  : CharacterBoneId::RightShoulder;
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                 2.0f, 0.45f, ctx.style, group, region, bone);
    // Hollow cavity cuts along the sleeve, last cut extends past the open end.
    const float innerStart = 0.02f;
    const float innerEnd = length;
    const glm::vec3 a = armPointAt(body, side, innerStart) + outward;
    const glm::vec3 b = armPointAt(body, side, innerEnd) + outward;
    const glm::vec3 mid = (a + b) * 0.5f;
    const float halfLen = std::max(0.02f, glm::length(b - a) * 0.5f);
    float minSleeveOuter = 1.0e9f;
    for (int k = 0; k <= 6; ++k) {
        const float dSample = lerp(innerStart, innerEnd,
                                   static_cast<float>(k) / 6.0f);
        minSleeveOuter = std::min(minSleeveOuter, outerRadiusAt(dSample));
    }
    const float rA = std::max(0.01f, minSleeveOuter - thickness - 0.001f);
    const float rB = rA;
    addTaperedCapsule(result.subtractive, mid, rA, rB, halfLen,
                      quatAlignY(b - a), ctx.style, group, region, bone, true,
                      0.004f);
    // Extend the terminal cavity beyond the sleeve opening.
    const glm::vec3 endPoint = armPointAt(body, side, length) + outward;
    const glm::vec3 dir = glm::length(b - a) > 1.0e-4f
                              ? glm::normalize(b - a)
                              : glm::vec3(0.0f, -1.0f, 0.0f);
    addEllipsoid(result.subtractive, endPoint + dir * 0.025f,
                 glm::vec3(rB * 0.98f, 0.035f, rB * 0.98f), quatAlignY(dir),
                 ctx.style, group, region, bone, true, 0.004f);
    result.anchor.valid = true;
    result.anchor.shell = false;
    result.anchor.center = endPoint;
    result.anchor.hemCenter = endPoint;
    result.anchor.radius = outerRadiusAt(length);
    result.anchor.halfWidth = result.anchor.radius;
    result.anchor.halfDepth = result.anchor.radius;
    result.anchor.hemHalfWidth = result.anchor.radius;
    result.anchor.hemHalfDepth = result.anchor.radius;
    result.anchor.topY = capCenter.y;
    result.anchor.bottomY = endPoint.y;
    return result;
}

glm::vec3 legPointAt(const BodyRef& body, int side, float distance,
                     float& outUpperLen) {
    const glm::vec3 hip = body.hip[side];
    const glm::vec3 knee = body.knee[side];
    const glm::vec3 ankle = body.ankle[side];
    const float upperLen = glm::length(knee - hip);
    outUpperLen = upperLen;
    if (distance <= upperLen) {
        return glm::mix(hip, knee,
                        clamp01(distance / std::max(upperLen, 1.0e-4f)));
    }
    return glm::mix(knee, ankle,
                    clamp01((distance - upperLen) /
                            std::max(glm::length(ankle - knee), 1.0e-4f)));
}

ComponentResult buildLeg(const BuildContext& ctx,
                         const GarmentComponent& comp, int side,
                         uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    float upperLen = 0.45f;
    const glm::vec3 knee = body.knee[side];
    const glm::vec3 ankle = body.ankle[side];
    const glm::vec3 hip = body.hip[side];
    upperLen = glm::length(knee - hip);
    const float lowerLen = glm::length(ankle - knee);
    const float totalLen = std::max(upperLen + lowerLen, 0.12f);
    const float length =
        std::clamp(comp.parameter("length", totalLen - 0.02f) *
                       body.legLengthScale(side),
                   0.08f, totalLen - 0.01f);
    const float widthScale = std::max(0.3f, comp.parameter("widthScale", 1.0f));
    const float hemScale = std::max(0.4f, comp.parameter("hemScale", 1.0f));
    const float thighScale = std::max(0.4f, comp.parameter("thighScale", 1.0f));
    const float kneeScale = std::max(0.4f, comp.parameter("kneeScale", 1.0f));
    const float calfScale = std::max(0.4f, comp.parameter("calfScale", 1.0f));
    const float thickness = fit.fabricThickness;
    const float sign = side == 0 ? 1.0f : -1.0f;
    const float limbVolumeScale =
        std::clamp(body.muscleVolume[side], 0.8f, 1.3f);
    auto baseRadiusAt = [&](float distance) {
        if (distance <= upperLen) {
            const float u = clamp01(distance / std::max(upperLen, 1.0e-4f));
            return lerp(0.084f * thighScale, 0.060f * kneeScale, u) *
                   limbVolumeScale;
        }
        const float u = clamp01((distance - upperLen) /
                                std::max(lowerLen, 1.0e-4f));
        const float kneeR = 0.060f * kneeScale;
        const float calfR = (0.060f * calfScale + 0.046f) * 0.5f;
        if (u < 0.35f)
            return lerp(kneeR, calfR, u / 0.35f) * limbVolumeScale;
        return lerp(calfR, 0.046f, (u - 0.35f) / 0.65f) * limbVolumeScale;
    };
    auto clearanceAt = [&](float distance) {
        if (distance <= upperLen) {
            const float u = clamp01(distance / std::max(upperLen, 1.0e-4f));
            return lerp(fit.thighClearance, fit.kneeClearance, u);
        }
        const float u = clamp01((distance - upperLen) /
                                std::max(lowerLen, 1.0e-4f));
        return lerp(fit.kneeClearance, fit.calfClearance, u);
    };
    auto outerRadiusAt = [&](float distance) {
        const float base = baseRadiusAt(distance) * widthScale;
        const float hipFade =
            1.0f - 0.85f * clamp01(distance / std::max(0.45f * totalLen, 0.05f));
        const float extra = clearanceAt(distance) + fit.easeAllowance * 0.45f +
                            (fit.volume - 1.0f) * base * 0.55f +
                            fit.waistHipAllowance * hipFade +
                            thickness;
        const float value = base + extra;
        return std::max(0.012f,
                        distance >= length - 0.01f ? value * hemScale : value);
    };
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    // Insert the leg top slightly into the pelvis/hip shell region.
    const glm::vec3 top = hip + glm::vec3(sign * 0.004f, 0.025f, 0.0f);
    positions.push_back(top);
    radii.emplace_back(outerRadiusAt(0.0f), outerRadiusAt(0.0f));
    const std::array<float, 5> fractions = {0.20f, 0.42f, 0.64f, 0.84f, 1.0f};
    for (float f : fractions) {
        const float d = length * f;
        const glm::vec3 p = legPointAt(body, side, d, upperLen);
        const float r = outerRadiusAt(d);
        positions.push_back(p);
        radii.emplace_back(r, r);
    }
    const CharacterRegion region =
        side == 0 ? CharacterRegion::LeftThigh : CharacterRegion::RightThigh;
    const CharacterBoneId bone =
        side == 0 ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip;
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                 2.2f, 0.35f, ctx.style, group, region, bone);
    // Inner cavity: two tapered capsules along the leg, the second extending
    // beyond the hem to open the leg bottom.
    for (int i = 0; i < 2; ++i) {
        const float start = i == 0 ? 0.015f : length * 0.5f;
        const float end = i == 0 ? length * 0.55f : length;
        const glm::vec3 a = legPointAt(body, side, start, upperLen);
        const glm::vec3 b = legPointAt(body, side, end, upperLen);
        const glm::vec3 mid = (a + b) * 0.5f;
        const float halfLen = std::max(0.02f, glm::length(b - a) * 0.5f);
        float minLegOuter = 1.0e9f;
        for (int k = 0; k <= 6; ++k) {
            const float dSample = lerp(start, end,
                                       static_cast<float>(k) / 6.0f);
            minLegOuter = std::min(minLegOuter, outerRadiusAt(dSample));
        }
        const float rA = std::max(0.01f, minLegOuter - thickness - 0.001f);
        const float rB = rA;
        const glm::vec3 dir = glm::length(b - a) > 1.0e-4f
                                  ? glm::normalize(b - a)
                                  : glm::vec3(0.0f, -1.0f, 0.0f);
        addTaperedCapsule(result.subtractive, mid, rA, rB, halfLen,
                          quatAlignY(dir), ctx.style, group, region, bone,
                          true, 0.004f);
        if (i == 1) {
            addEllipsoid(result.subtractive, b + dir * 0.025f,
                         glm::vec3(rB * 0.98f, 0.035f, rB * 0.98f),
                         quatAlignY(dir), ctx.style, group, region, bone, true,
                         0.004f);
        }
    }
    const glm::vec3 endPoint = legPointAt(body, side, length, upperLen);
    result.anchor.valid = true;
    result.anchor.shell = false;
    result.anchor.center = endPoint;
    result.anchor.hemCenter = endPoint;
    result.anchor.radius = outerRadiusAt(length);
    result.anchor.halfWidth = result.anchor.radius;
    result.anchor.halfDepth = result.anchor.radius;
    result.anchor.hemHalfWidth = result.anchor.radius;
    result.anchor.hemHalfDepth = result.anchor.radius;
    result.anchor.topY = top.y;
    result.anchor.bottomY = endPoint.y;
    return result;
}

ComponentResult buildCollar(const BuildContext& ctx,
                            const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float height = std::max(0.008f, comp.parameter("height", fit.collarHeight));
    const float radial = std::max(0.004f, comp.parameter("radialThickness", 0.009f));
    const float bodyClearance = fit.shoulderClearance + fit.skinClearance * 0.3f;
    const float y = body.neck.y - 0.025f + height * 0.25f;
    const float halfX = 0.062f + bodyClearance + radial * 0.5f;
    const float halfZ = 0.056f + bodyClearance + radial * 0.5f;
    const float style = comp.parameter("style", 0.0f);
    const CharacterRegion region = regionForAttachment(comp.attachmentRegion);
    const CharacterBoneId bone = CharacterBoneId::Neck;
    addClosedRing(result.additive, glm::vec3(0.0f, y, 0.0f), halfX, halfZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group, region, bone);
    const bool folded = (style >= 0.5f && style < 2.5f) || style >= 4.0f;
    const bool lapel = style >= 1.5f && style < 2.5f;
    const bool turtleneck = style >= 3.0f && style < 3.5f;
    if (folded || turtleneck) {
        // Standing/folded/turtleneck collar: second raised ring around neck.
        addClosedRing(result.additive,
                      glm::vec3(0.0f, y + height * (turtleneck ? 0.85f : 0.55f), 0.0f),
                      halfX + 0.011f, halfZ + 0.011f, radial * 0.55f,
                      height * (turtleneck ? 0.60f : 0.45f), ctx.style, group,
                      region, bone);
    }
    if (lapel) {
        // Jacket/coat lapels: two curved plates angled at the front opening.
        const float plateW = 0.044f;
        const float plateL = std::max(0.055f, height * 2.2f);
        const float t = fit.fabricThickness;
        for (int s = -1; s <= 1; s += 2) {
            const glm::quat rot = quatFromEulerDeg(
                glm::vec3(18.0f, s * 16.0f, s * -18.0f));
            addCurvedPlate(result.additive,
                           glm::vec3(s * 0.050f, y - plateL * 0.45f,
                                     halfZ + 0.020f),
                           glm::vec3(plateW, plateL, t * 2.0f + 0.002f), 0.003f,
                           glm::vec2(0.10f, 0.08f), rot, 2.4f, 0.85f, ctx.style,
                           group, region, bone);
        }
    }
    if (lapel) {
        addRoundedBox(result.additive,
                      glm::vec3(0.0f, y - height * 0.4f, halfZ + 0.022f),
                      glm::vec3(0.012f, height * 1.6f, 0.005f), 0.004f,
                      glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                      region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, y, 0.0f);
    result.anchor.halfWidth = halfX;
    result.anchor.halfDepth = halfZ;
    result.anchor.radius = std::max(halfX, halfZ);
    return result;
}

ComponentResult buildWaistband(const BuildContext& ctx,
                               const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float height = std::max(0.012f, comp.parameter("height", 0.045f));
    const float radial = std::max(0.005f, comp.parameter("radialThickness", 0.010f));
    const float y = body.waistY() - 0.015f;
    const float clearance = fit.waistClearance + fit.waistHipAllowance +
                            fit.easeAllowance * 0.5f;
    const float halfX = body.prop.waistWidth * 0.5f * fit.volume +
                        fit.waistHipAllowance * 0.35f + clearance +
                        radial * 0.5f;
    const float halfZ = body.prop.waistDepth * 0.5f * fit.volume +
                        fit.waistHipAllowance * 0.25f + clearance +
                        radial * 0.5f;
    addClosedRing(result.additive, glm::vec3(0.0f, y, 0.0f), halfX, halfZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group,
                  regionForAttachment(comp.attachmentRegion),
                  CharacterBoneId::Pelvis);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, y, 0.0f);
    result.anchor.halfWidth = halfX;
    result.anchor.halfDepth = halfZ;
    result.anchor.radius = std::max(halfX, halfZ);
    result.anchor.topY = y + height * 0.5f;
    result.anchor.bottomY = y - height * 0.5f;
    return result;
}

ComponentResult buildRingDetail(const BuildContext& ctx,
                                const GarmentComponent& comp, uint32_t group,
                                const Anchor* parentAnchor, float defaultHeight,
                                float defaultThickness) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float height = std::max(0.006f, comp.parameter("height", defaultHeight));
    const float radial = std::max(0.003f,
                                  comp.parameter("radialThickness",
                                                 defaultThickness));
    const float offsetY = comp.parameter("offsetY", 0.0f);
    glm::vec3 center(0.0f, 0.0f, 0.0f);
    float halfWireX = 0.0f;
    float halfWireZ = 0.0f;
    if (parentAnchor && parentAnchor->valid) {
        if (parentAnchor->shell) {
            center = parentAnchor->hemCenter + glm::vec3(0.0f, offsetY, 0.0f);
            halfWireX = parentAnchor->hemHalfWidth + radial * 0.5f;
            halfWireZ = parentAnchor->hemHalfDepth + radial * 0.5f;
        } else {
            center = parentAnchor->center + glm::vec3(0.0f, offsetY, 0.0f);
            if (parentAnchor->radius > 0.0f) {
                halfWireX = parentAnchor->radius + radial * 0.5f;
                halfWireZ = parentAnchor->radius + radial * 0.5f;
            } else {
                halfWireX = parentAnchor->halfWidth + radial * 0.5f;
                halfWireZ = parentAnchor->halfDepth + radial * 0.5f;
            }
        }
    } else if (comp.attachmentRegion == "wrist" ||
               comp.attachmentRegion == "cuff") {
        const float sign = comp.mirrored ? 1.0f : 1.0f;
        (void)sign;
        center = body.wrist[0];
        const float r = 0.036f + fit.forearmClearance + radial * 0.5f;
        halfWireX = r;
        halfWireZ = r;
    } else if (comp.attachmentRegion == "ankle") {
        center = body.ankle[0];
        const float r = 0.050f + fit.calfClearance + radial * 0.5f;
        halfWireX = r;
        halfWireZ = r;
    } else {
        const float y = fit.hemClearance > 0.0f ? body.pelvis.y - 0.08f : 0.9f;
        center = glm::vec3(0.0f, y, 0.0f);
        halfWireX = body.prop.hipWidth * 0.5f + fit.hipClearance +
                    fit.easeAllowance + radial * 0.5f;
        halfWireZ = body.prop.hipDepth * 0.5f + fit.hipClearance +
                    fit.easeAllowance + radial * 0.5f;
    }
    addClosedRing(result.additive, center, halfWireX, halfWireZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group,
                  regionForAttachment(comp.attachmentRegion),
                  CharacterBoneId::Spine);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = halfWireX;
    result.anchor.halfDepth = halfWireZ;
    result.anchor.radius = std::max(halfWireX, halfWireZ);
    return result;
}

ComponentResult buildHood(const BuildContext& ctx,
                          const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float scale = std::max(0.6f, comp.parameter("volumeScale", 1.0f));
    const float thickness = fit.fabricThickness;
    const glm::vec3 center(0.0f, body.head.y + 0.075f * scale,
                           -0.055f * scale);
    const glm::vec3 outer(0.108f * scale, 0.145f * scale, 0.105f * scale);
    const CharacterRegion region = CharacterRegion::Head;
    const CharacterBoneId bone = CharacterBoneId::Head;
    addEllipsoid(result.additive, center, outer,
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone);
    // Inner cavity.
    addEllipsoid(result.subtractive, center,
                 glm::vec3(std::max(0.02f, outer.x - thickness * 1.5f - 0.004f),
                           std::max(0.02f, outer.y - thickness * 1.5f - 0.004f),
                           std::max(0.02f, outer.z - thickness * 1.5f - 0.004f)),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.006f);
    // Face opening.
    addEllipsoid(result.subtractive,
                 glm::vec3(0.0f, body.head.y + 0.06f * scale, 0.055f * scale),
                 glm::vec3(0.078f * scale, 0.100f * scale, 0.080f * scale),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.006f);
    // Neck opening at the bottom.
    addEllipsoid(result.subtractive,
                 glm::vec3(0.0f, body.neck.y + 0.01f, -0.01f),
                 glm::vec3(0.075f * scale, 0.075f * scale, 0.075f * scale),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.006f);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = outer.x;
    result.anchor.halfDepth = outer.z;
    result.anchor.radius = outer.x;
    return result;
}


ComponentResult buildButtonRow(const BuildContext& ctx,
                               const GarmentComponent& comp, uint32_t group,
                               const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const float topY = parent && parent->valid ? parent->topY
                                               : body.shoulderY() - 0.015f;
    const float bottomY = parent && parent->valid
                              ? parent->bottomY
                              : body.pelvis.y - 0.35f;
    const float span = std::max(0.05f, topY - bottomY);
    const float startOffset = std::max(0.02f,
        comp.parameter("startOffset", 0.10f));
    const float spacing = std::max(0.025f, comp.parameter("spacing", 0.085f));
    const float radius = std::clamp(comp.parameter("radius", 0.0085f),
                                    0.004f, 0.03f);
    const int requested = static_cast<int>(
        std::llround(comp.parameter("count", 0.0f)));
    int count = requested;
    if (count <= 0) {
        count = static_cast<int>((span - startOffset - 0.04f) / spacing) + 1;
    }
    count = std::clamp(count, 1, 10);
    const int rows = std::clamp(
        static_cast<int>(std::llround(comp.parameter("rows", 1.0f))), 1, 2);
    const float columnSpacing = std::max(0.015f,
        comp.parameter("columnSpacing", 0.030f));
    const float thickness = ctx.fit.fabricThickness;
    const CharacterRegion region = CharacterRegion::Thorax;
    const CharacterBoneId bone = CharacterBoneId::Chest;
    for (int i = 0; i < count; ++i) {
        const float y = topY - startOffset - spacing * static_cast<float>(i);
        if (y < bottomY + 0.025f) break;
        const float t = clamp01((y - bottomY) / span);
        float frontZ = body.prop.chestDepth * 0.5f +
                       ctx.fit.chestClearance + thickness;
        if (parent && parent->valid) {
            frontZ = lerp(parent->hemHalfDepth, parent->topHalfDepth, t) +
                     0.004f + thickness;
            if (parent->frontZ > 0.0f)
                frontZ = std::max(frontZ, parent->frontZ * 0.0f + frontZ);
        }
        for (int row = 0; row < rows; ++row) {
            const float x = (rows == 1)
                                ? 0.0f
                                : (static_cast<float>(row) -
                                   static_cast<float>(rows - 1) * 0.5f) *
                                      columnSpacing;
            addEllipsoid(result.additive, glm::vec3(x, y, frontZ),
                         glm::vec3(radius, radius, radius * 0.45f),
                         glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                         region, bone);
        }
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, 0.5f * (topY + bottomY), 0.0f);
    return result;
}

ComponentResult buildPocketPatch(const BuildContext& ctx,
                                 const GarmentComponent& comp, int side,
                                 uint32_t group, const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const float width = std::clamp(comp.parameter("width", 0.125f), 0.04f, 0.30f);
    const float height = std::clamp(comp.parameter("height", 0.13f), 0.04f, 0.30f);
    const float depth = std::clamp(comp.parameter("depth", 0.016f), 0.006f, 0.06f);
    const float offsetX = comp.parameter("offsetX", 0.0f);
    const float offsetY = comp.parameter("offsetY", 0.12f);
    const int face = static_cast<int>(std::llround(comp.parameter("face", 0.0f)));
    const float faceSign = face == 0 ? 1.0f : -1.0f;
    glm::vec3 center(0.0f);
    const bool legRegion = comp.attachmentRegion == "thigh" ||
                           comp.attachmentRegion == "knee" ||
                           comp.attachmentRegion == "calf" ||
                           comp.attachmentRegion == "legs";
    if (legRegion) {
        const int s = side < 0 ? 0 : side;
        const float sideSign = s == 0 ? 1.0f : -1.0f;
        const float thighRadius = 0.080f + ctx.fit.thighClearance +
                                  ctx.fit.easeAllowance * 0.45f +
                                  ctx.fit.fabricThickness;
        center = glm::vec3(body.hip[s].x +
                               (face == 2 ? sideSign * thighRadius : 0.0f),
                           body.hip[s].y - offsetY,
                           faceSign * (thighRadius * 0.92f));
    } else if (parent && parent->valid) {
        const float topY = parent->topY;
        const float bottomY = parent->bottomY;
        const float span = std::max(0.05f, topY - bottomY);
        const float y = topY - offsetY;
        const float t = clamp01((y - bottomY) / span);
        const float halfDepth = parent->shell
                                    ? lerp(parent->hemHalfDepth,
                                           parent->topHalfDepth, t)
                                    : parent->halfDepth;
        float x = offsetX;
        if (comp.mirrored) {
            const float sideSign = side == 0 ? 1.0f : -1.0f;
            const float baseX = std::abs(offsetX) > 1.0e-4f
                                    ? std::abs(offsetX)
                                    : width * 0.5f + 0.025f;
            x = sideSign * baseX;
        }
        center = glm::vec3(x, y,
                           faceSign * (halfDepth + depth * 0.35f));
    } else {
        center = glm::vec3(offsetX, body.chest.y - offsetY,
                           faceSign * (body.prop.chestDepth * 0.5f +
                                       ctx.fit.chestClearance +
                                       ctx.fit.fabricThickness + depth * 0.35f));
    }
    addRoundedBox(result.additive, center,
                  glm::vec3(width * 0.5f, height * 0.5f, depth * 0.5f),
                  std::min(width, height) * 0.12f,
                  glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  regionForAttachment(comp.attachmentRegion),
                  CharacterBoneId::Root);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = depth * 0.5f;
    result.anchor.radius = std::max(result.anchor.halfWidth,
                                    result.anchor.halfDepth);
    return result;
}

ComponentResult buildZipper(const BuildContext& ctx,
                            const GarmentComponent& comp, uint32_t group,
                            const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const float topY = parent && parent->valid ? parent->topY
                                               : body.shoulderY() - 0.015f;
    const float bottomY = parent && parent->valid
                              ? parent->bottomY
                              : body.pelvis.y - 0.35f;
    const float span = std::max(0.08f, topY - bottomY);
    const float length = std::clamp(comp.parameter("length", span - 0.05f),
                                    0.05f, span);
    const float width = std::clamp(comp.parameter("width", 0.014f), 0.006f, 0.035f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.006f),
                                       0.002f, 0.02f);
    const float bottom = std::clamp(bottomY + 0.025f,
                                    0.0f, topY - length);
    const float centerY = bottom + length * 0.5f;
    const float t = clamp01((centerY - bottomY) / span);
    const float frontZ = parent && parent->valid
                             ? lerp(parent->hemHalfDepth,
                                    parent->topHalfDepth, t) +
                                   0.004f + thickness * 0.5f
                             : body.prop.chestDepth * 0.5f +
                                   ctx.fit.chestClearance +
                                   ctx.fit.fabricThickness + thickness * 0.5f;
    addRoundedBox(result.additive, glm::vec3(0.0f, centerY, frontZ),
                  glm::vec3(width * 0.5f, length * 0.5f, thickness * 0.5f),
                  0.003f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  CharacterRegion::Thorax, CharacterBoneId::Chest);
    // Slider tab near the top of the zipper.
    addRoundedBox(result.additive,
                  glm::vec3(0.0f, bottom + length * 0.92f,
                            frontZ + thickness * 0.55f),
                  glm::vec3(width * 0.75f, width * 1.1f, thickness * 0.9f),
                  0.002f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  CharacterRegion::Thorax, CharacterBoneId::Chest);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, centerY, frontZ);
    return result;
}

ComponentResult buildCutComponent(const BuildContext& ctx,
                                  const GarmentComponent& comp,
                                  const Anchor* parentAnchor) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float thickness = fit.fabricThickness;
    if (comp.type == GarmentComponentType::NeckOpening) {
        const float halfWidth = std::max(0.02f, comp.parameter("width", 0.110f) * 0.5f);
        const float halfDepth = std::max(0.02f, comp.parameter("depth", 0.104f) * 0.5f);
        const float topY = parentAnchor && parentAnchor->valid
                               ? parentAnchor->topY
                               : body.shoulderY() - 0.015f;
        const glm::vec3 center(0.0f, topY + 0.012f, 0.004f);
        addEllipsoid(result.subtractive, center,
                     glm::vec3(halfWidth, 0.070f, halfDepth),
                     glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, 0u,
                     CharacterRegion::Neck, CharacterBoneId::Neck, true,
                     0.006f);
        const float frontDrop = std::max(0.0f, comp.parameter("frontDrop", 0.0f));
        const float backDrop = std::max(0.0f, comp.parameter("backDrop", 0.0f));
        if (frontDrop > 0.004f || backDrop > 0.004f) {
            const bool useFront = frontDrop >= backDrop;
            const float drop = useFront ? frontDrop : backDrop;
            const float depthSign = useFront ? 1.0f : -1.0f;
            addEllipsoid(result.subtractive,
                         glm::vec3(0.0f, topY - drop * 0.35f,
                                   depthSign *
                                       (parentAnchor ? parentAnchor->topHalfDepth
                                                     : halfDepth) * 0.70f),
                         glm::vec3(halfWidth * 0.62f, drop * 0.52f + 0.025f,
                                   std::max(0.03f, halfDepth * 0.75f)),
                         glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, 0u,
                         CharacterRegion::Neck, CharacterBoneId::Neck, true,
                         0.006f);
        }
        return result;
    }
    if (comp.type == GarmentComponentType::FrontOpening) {
        const float topY = parentAnchor && parentAnchor->valid
                               ? parentAnchor->topY
                               : body.shoulderY() - 0.015f;
        float bottomY = parentAnchor && parentAnchor->valid
                            ? parentAnchor->bottomY
                            : body.pelvis.y - 0.35f;
        if (const float limit = comp.parameter("length", 0.0f); limit > 0.0f)
            bottomY = std::max(bottomY, topY - limit);
        const float width = std::max(0.008f, comp.parameter("width", 0.026f));
        const float frontZ = parentAnchor && parentAnchor->valid
                                 ? parentAnchor->frontZ
                                 : body.prop.chestDepth * 0.5f + fit.chestClearance;
        const float halfHeight = std::max(0.04f, 0.5f * (topY - bottomY) - 0.015f);
        const float halfDepth = std::max(0.015f, thickness * 3.0f + 0.022f);
        addRoundedBox(result.subtractive,
                      glm::vec3(0.0f, 0.5f * (topY + bottomY),
                                frontZ - halfDepth * 0.35f),
                      glm::vec3(width * 0.5f, halfHeight, halfDepth), 0.004f,
                      glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, 0u,
                      CharacterRegion::Thorax, CharacterBoneId::Chest, true,
                      0.005f);
        return result;
    }
    return result;
}

ComponentResult buildShoeSole(const BuildContext& ctx,
                              const GarmentComponent& comp, int side,
                              uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float ankleX = body.ankle[side].x;
    const float ankleY = body.ankle[side].y;
    const float footPad = std::max(0.0f, fit.hemClearance) + fit.fabricThickness;
    const float soleHeight = std::max(0.012f,
        comp.parameter("soleHeight", 0.030f) + fit.fabricThickness * 1.5f);
    const float footLengthScale = body.footLength[side] / 0.26f;
    const float footWidthScale = body.footWidth[side] / 0.10f;
    const float length = std::max(0.12f,
        comp.parameter("length", 0.265f) * footLengthScale + 2.0f * footPad);
    const float width = std::max(0.055f,
        comp.parameter("width", 0.100f) * footWidthScale + 2.0f * footPad);
    const float heelHeight = std::max(0.0f, comp.parameter("heelHeight", 0.0f));
    const float heelWidthScale = std::max(0.5f, comp.parameter("heelWidthScale", 0.42f));
    const float toeSpring = comp.parameter("toeSpring", 0.0f);
    const float baseY = std::max(0.0f, ankleY - 0.08f);
    const CharacterRegion region =
        side == 0 ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot;
    const CharacterBoneId bone =
        side == 0 ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    addRoundedBox(result.additive,
                  glm::vec3(ankleX, baseY + soleHeight * 0.5f,
                            ankleY + length * 0.22f),
                  glm::vec3(width * 0.5f, soleHeight * 0.5f, length * 0.5f),
                  0.014f, identity, ctx.style, group, region, bone);
    if (heelHeight > 0.004f) {
        addRoundedBox(result.additive,
                      glm::vec3(ankleX, baseY + soleHeight + heelHeight * 0.4f,
                                ankleY - length * 0.12f),
                      glm::vec3(width * heelWidthScale, heelHeight * 0.4f,
                                length * 0.19f),
                      0.008f, identity, ctx.style, group, region, bone);
    }
    if (toeSpring > 0.004f) {
        addRoundedBox(result.additive,
                      glm::vec3(ankleX, baseY + soleHeight * 0.75f + toeSpring * 0.4f,
                                ankleY + length * 0.68f),
                      glm::vec3(width * 0.44f, soleHeight * 0.42f,
                                length * 0.14f),
                      0.010f, identity, ctx.style, group, region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(ankleX, baseY + soleHeight,
                                     ankleY + length * 0.22f);
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = length * 0.5f;
    result.anchor.radius = 0.0f;
    result.anchor.bottomY = baseY;
    result.anchor.topY = baseY + soleHeight + heelHeight;
    return result;
}

ComponentResult buildShoeUpper(const BuildContext& ctx,
                               const GarmentComponent& comp, int side,
                               uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float footPad = std::max(0.0f, fit.hemClearance) + fit.fabricThickness;
    const float ankleX = body.ankle[side].x;
    const float ankleY = body.ankle[side].y;
    const float soleHeight = std::max(0.012f,
        comp.parameter("soleHeight", 0.030f) + fit.fabricThickness * 1.5f);
    const float footLengthScale = body.footLength[side] / 0.26f;
    const float footWidthScale = body.footWidth[side] / 0.10f;
    const float length = std::max(0.12f,
        comp.parameter("length", 0.265f) * footLengthScale + 2.0f * footPad);
    const float width = std::max(0.055f,
        comp.parameter("width", 0.100f) * footWidthScale + 2.0f * footPad);
    const float baseY = std::max(0.0f, ankleY - 0.08f);
    const float topBase = baseY + soleHeight;
    const float heightParam = std::max(0.55f, comp.parameter("heightScale", 1.0f));
    const float toeScale = std::max(0.6f, comp.parameter("toeScale", 1.0f));
    const float upperWidthScale = std::max(0.6f, comp.parameter("widthScale", 1.0f));
    const CharacterRegion region =
        side == 0 ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot;
    const CharacterBoneId bone =
        side == 0 ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    const std::array<float, 5> zFractions = {0.0f, 0.25f, 0.50f, 0.78f, 1.0f};
    for (float f : zFractions) {
        const float z = body.ankle[side].z - length * 0.26f + length * 1.0f * f;
        float height = 0.088f;
        if (f <= 0.25f) height = 0.088f;
        else if (f <= 0.5f) height = 0.075f;
        else if (f <= 0.78f) height = 0.060f;
        else height = 0.044f;
        height *= heightParam * (f > 0.75f ? toeScale : 1.0f);
        const float halfWidth = width *
            (f < 0.2f ? 0.42f : (f > 0.8f ? 0.39f : 0.46f)) * upperWidthScale;
        positions.emplace_back(ankleX, topBase + height * 0.45f, z);
        radii.emplace_back(halfWidth, height * 0.5f);
    }
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 1.0f, 0.0f),
                 2.4f, 0.45f, ctx.style, group, region, bone);
    // Inner foot cavity so the upper is a real hollow shell around the foot.
    addEllipsoid(result.subtractive,
                 glm::vec3(ankleX, topBase + 0.036f,
                           body.ankle[side].z + length * 0.075f),
                 glm::vec3(width * 0.44f, 0.038f, length * 0.35f),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.006f);
    // Ankle opening cut at the heel/top so the foot/ankle can enter.
    addEllipsoid(result.subtractive,
                 glm::vec3(ankleX, topBase + 0.075f,
                           body.ankle[side].z - length * 0.14f),
                 glm::vec3(width * 0.34f, 0.060f, length * 0.23f),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.006f);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(ankleX, topBase + 0.02f,
                                     body.ankle[side].z + length * 0.05f);
    result.anchor.halfWidth = width * 0.42f;
    result.anchor.halfDepth = length * 0.42f;
    result.anchor.radius = 0.0f;
    result.anchor.topY = topBase + 0.09f;
    result.anchor.bottomY = topBase;
    return result;
}

ComponentResult buildShoeShaft(const BuildContext& ctx,
                               const GarmentComponent& comp, int side,
                               uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float ankleX = body.ankle[side].x;
    const float ankleY = body.ankle[side].y;
    const float heightScale = std::clamp(body.prop.height / 1.75f, 0.7f, 1.35f);
    const float shaftHeight =
        std::max(0.08f, comp.parameter("height", 0.18f) * heightScale);
    const float topY = ankleY + shaftHeight;
    const float bottomY = std::max(0.02f, ankleY - 0.05f);
    const float thickness = fit.fabricThickness;
    const float outerR = 0.055f + fit.calfClearance + thickness;
    const CharacterRegion region =
        side == 0 ? CharacterRegion::LeftLowerLeg
                  : CharacterRegion::RightLowerLeg;
    const CharacterBoneId bone =
        side == 0 ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    for (int i = 0; i <= 4; ++i) {
        const float t = static_cast<float>(i) / 4.0f;
        const float y = lerp(bottomY, topY, t);
        const float r = lerp(outerR * 1.02f, outerR * 0.95f, t);
        positions.emplace_back(ankleX, y, 0.0f);
        radii.emplace_back(r, r * 1.03f);
    }
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                 2.0f, 0.35f, ctx.style, group, region, bone);
    // Inner cavity extended above the shaft top to open the boot.
    const float innerR = std::max(0.012f, outerR - thickness * 1.6f - 0.003f);
    addTaperedCapsule(result.subtractive,
                      glm::vec3(ankleX, 0.5f * (bottomY + topY) + 0.04f, 0.0f),
                      innerR, innerR * 0.94f,
                      (topY - bottomY) * 0.5f + 0.045f,
                      glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                      bone, true, 0.004f);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(ankleX, topY, 0.0f);
    result.anchor.halfWidth = outerR;
    result.anchor.halfDepth = outerR;
    result.anchor.radius = outerR;
    result.anchor.topY = topY;
    result.anchor.bottomY = bottomY;
    return result;
}

ComponentResult buildBeltBand(const BuildContext& ctx,
                              const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float height = std::max(0.012f, comp.parameter("height", 0.038f));
    const float radial = std::max(0.004f, comp.parameter("radialThickness", 0.007f));
    const float y = body.waistY() - 0.012f;
    const float clearance = fit.waistClearance + fit.waistHipAllowance +
                            fit.easeAllowance * 0.5f + radial;
    const float halfX = body.prop.waistWidth * 0.5f + clearance;
    const float halfZ = body.prop.waistDepth * 0.5f + clearance;
    addClosedRing(result.additive, glm::vec3(0.0f, y, 0.0f), halfX, halfZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group,
                  CharacterRegion::Abdomen, CharacterBoneId::Spine);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, y, 0.0f);
    result.anchor.halfWidth = halfX;
    result.anchor.halfDepth = halfZ;
    result.anchor.radius = std::max(halfX, halfZ);
    result.anchor.topY = y + height * 0.5f;
    result.anchor.bottomY = y - height * 0.5f;
    return result;
}

ComponentResult buildBeltBuckle(const BuildContext& ctx,
                                const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float y = body.waistY() - 0.012f;
    const float frontZ = body.prop.waistDepth * 0.5f + fit.waistClearance +
                         fit.waistHipAllowance + fit.easeAllowance * 0.5f + 0.014f;
    const float width = std::max(0.03f, comp.parameter("width", 0.052f));
    const float height = std::max(0.02f, comp.parameter("height", 0.040f));
    addRoundedBox(result.additive, glm::vec3(0.0f, y, frontZ),
                  glm::vec3(width * 0.5f, height * 0.5f, 0.007f), 0.004f,
                  glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  CharacterRegion::Abdomen, CharacterBoneId::Spine);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, y, frontZ);
    result.anchor.radius = width * 0.5f;
    return result;
}

ComponentResult buildHatCrown(const BuildContext& ctx,
                              const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const float height = std::max(0.05f, comp.parameter("height", 0.105f));
    const float width = std::max(0.12f, comp.parameter("width", 0.205f));
    const float depth = std::max(0.13f, comp.parameter("depth", 0.225f));
    const float thickness = ctx.fit.fabricThickness;
    const float style = comp.parameter("style", 0.0f);
    const glm::vec3 center(0.0f, body.head.y + 0.045f + height * 0.35f,
                           -0.006f);
    const glm::vec3 outer(width * 0.5f, height * 0.5f, depth * 0.5f);
    const CharacterRegion region = CharacterRegion::Head;
    const CharacterBoneId bone = CharacterBoneId::Head;
    if (style >= 0.5f) {
        // Beanie/knit cap crown: boxier rounded dome.
        addRoundedBox(result.additive, center,
                      outer * glm::vec3(0.94f, 1.02f, 0.94f),
                      outer.y * 0.72f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                      ctx.style, group, region, bone);
    } else {
        addEllipsoid(result.additive, center, outer,
                     glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                     region, bone);
    }
    addEllipsoid(result.subtractive,
                 center - glm::vec3(0.0f, 0.012f, 0.0f),
                 glm::vec3(std::max(0.02f, outer.x - thickness * 1.8f - 0.004f),
                           std::max(0.02f, outer.y - thickness * 1.8f - 0.004f),
                           std::max(0.02f, outer.z - thickness * 1.8f - 0.004f)),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.005f);
    // Bottom opening.
    addEllipsoid(result.subtractive,
                 center - glm::vec3(0.0f, outer.y + 0.01f, 0.0f),
                 glm::vec3(outer.x * 1.25f, 0.06f, outer.z * 1.25f),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.005f);
    result.anchor.valid = true;
    result.anchor.center =
        glm::vec3(0.0f, body.head.y + 0.045f + height * 0.15f, 0.03f);
    result.anchor.halfWidth = outer.x;
    result.anchor.halfDepth = outer.z;
    result.anchor.radius = outer.x;
    result.anchor.topY = center.y + outer.y;
    result.anchor.bottomY = center.y - outer.y;
    return result;
}

ComponentResult buildHatBrim(const BuildContext& ctx,
                             const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const float style = comp.parameter("style", 0.0f);
    const float thickness = ctx.fit.fabricThickness;
    const CharacterRegion region = CharacterRegion::Head;
    const CharacterBoneId bone = CharacterBoneId::Head;
    if (style >= 0.5f) {
        // Wide-brim hat: thin elliptical disc around the crown.
        const float brimWidth = std::max(0.22f, comp.parameter("width", 0.40f));
        const float brimDepth = std::max(0.22f, comp.parameter("depth", 0.40f));
        addEllipsoid(result.additive,
                     glm::vec3(0.0f, body.head.y + 0.075f, -0.004f),
                     glm::vec3(brimWidth * 0.5f, thickness * 2.2f + 0.004f,
                               brimDepth * 0.5f),
                     glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                     bone);
    } else {
        // Baseball/bucket peak projecting forward.
        const float brimWidth = std::max(0.08f, comp.parameter("width", 0.165f));
        const float brimLength = std::max(0.05f, comp.parameter("length", 0.115f));
        const float drop = comp.parameter("drop", 0.25f);
        const glm::quat rot = glm::normalize(
            quatFromEulerDeg(glm::vec3(-12.0f + drop * 20.0f, 0.0f, 0.0f)) *
            glm::angleAxis(kPi * 0.5f, glm::vec3(1.0f, 0.0f, 0.0f)));
        addCurvedPlate(result.additive,
                       glm::vec3(0.0f, body.head.y + 0.055f, 0.095f),
                       glm::vec3(brimWidth * 0.5f, brimLength * 0.5f,
                                 thickness * 2.0f + 0.002f),
                       0.004f, glm::vec2(0.15f, 0.10f), rot, 2.6f, 0.82f,
                       ctx.style, group, region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, body.head.y + 0.07f, 0.04f);
    result.anchor.halfWidth = 0.10f;
    result.anchor.halfDepth = 0.11f;
    result.anchor.radius = 0.10f;
    return result;
}

ComponentResult buildGloveHand(const BuildContext& ctx,
                               const GarmentComponent& comp, int side,
                               uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const glm::vec3 wrist = body.wrist[side];
    const float thickness = fit.fabricThickness;
    const float heightScale = std::clamp(body.prop.height / 1.75f, 0.75f, 1.3f);
    const float width =
        std::max(0.06f, comp.parameter("width", 0.086f) * heightScale);
    const float length =
        std::max(0.12f, comp.parameter("length", 0.185f) * heightScale);
    const float clearance = fit.forearmClearance;
    const CharacterRegion region =
        side == 0 ? CharacterRegion::LeftHand : CharacterRegion::RightHand;
    const CharacterBoneId bone =
        side == 0 ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    const std::array<float, 4> f = {0.0f, 0.35f, 0.72f, 1.0f};
    for (float t : f) {
        const float y = wrist.y - 0.008f - length * 0.72f * t;
        const float r = lerp(width * 0.42f, width * 0.34f, t) + clearance +
                        thickness;
        positions.emplace_back(wrist.x, y, wrist.z + 0.01f);
        radii.emplace_back(r, r * 0.58f);
    }
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                 2.3f, 0.45f, ctx.style, group, region, bone);
    // Finger group and thumb.
    const float fingerR = 0.010f + clearance * 0.3f;
    const float fingerBaseY = wrist.y - 0.008f - length * 0.70f;
    for (int finger = 0; finger < 4; ++finger) {
        const float x = wrist.x + (static_cast<float>(finger) - 1.5f) * 0.018f;
        addTaperedCapsule(result.additive,
                          glm::vec3(x, fingerBaseY - 0.040f, wrist.z + 0.014f),
                          fingerR, fingerR * 0.82f, 0.040f,
                          quatFromEulerDeg(glm::vec3(4.0f, 0.0f, 0.0f)),
                          ctx.style, group, region, bone);
    }
    const float sideSign = side == 0 ? -1.0f : 1.0f;  // thumb towards body
    addTaperedCapsule(result.additive,
                      glm::vec3(wrist.x + sideSign * 0.042f,
                                wrist.y - 0.055f, wrist.z + 0.025f),
                      fingerR * 1.25f, fingerR, 0.038f,
                      quatFromEulerDeg(glm::vec3(20.0f, 0.0f,
                                                 sideSign * -22.0f)),
                      ctx.style, group, region, bone);
    // Wrist opening cut.
    addEllipsoid(result.subtractive,
                 glm::vec3(wrist.x, wrist.y - 0.002f, wrist.z + 0.01f),
                 glm::vec3(width * 0.30f, 0.035f, width * 0.22f),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true, 0.004f);
    result.anchor.valid = true;
    result.anchor.center = wrist;
    result.anchor.radius = width * 0.42f + clearance + thickness;
    result.anchor.halfWidth = result.anchor.radius;
    result.anchor.halfDepth = result.anchor.radius;
    return result;
}

ComponentResult buildScarfLoop(const BuildContext& ctx,
                               const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float thickness = std::max(0.006f, comp.parameter("thickness", 0.014f));
    const float loopWidth = std::max(0.04f, comp.parameter("loopWidth", 0.070f));
    const float y = body.neck.y - 0.035f;
    const float halfX = 0.095f + fit.shoulderClearance + thickness;
    const float halfZ = 0.085f + fit.shoulderClearance + thickness;
    addClosedRing(result.additive, glm::vec3(0.0f, y, 0.0f), halfX, halfZ,
                  thickness * 0.5f, loopWidth * 0.5f, ctx.style, group,
                  CharacterRegion::Neck, CharacterBoneId::Neck, 2.0f);
    const float tailLength = std::max(0.0f, comp.parameter("tailLength", 0.22f));
    if (tailLength > 0.01f) {
        const float tailWidth = std::max(0.03f, comp.parameter("tailWidth", 0.065f));
        const float frontZ = body.prop.chestDepth * 0.5f + fit.chestClearance +
                             fit.fabricThickness + thickness;
        for (int s = -1; s <= 1; s += 2) {
            std::vector<glm::vec3> positions;
            std::vector<glm::vec2> radii;
            for (int i = 0; i <= 3; ++i) {
                const float t = static_cast<float>(i) / 3.0f;
                positions.emplace_back(s * 0.040f, y - 0.01f - tailLength * t,
                                       frontZ + 0.006f * s);
                const float r = tailWidth * 0.5f * lerp(1.0f, 0.9f, t);
                radii.emplace_back(r, thickness * 1.15f);
            }
            addSweptTube(result.additive, positions, radii,
                         glm::vec3(0.0f, 0.0f, 1.0f), 2.2f, 0.45f, ctx.style,
                         group, CharacterRegion::Thorax,
                         CharacterBoneId::Chest);
        }
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, y, 0.0f);
    result.anchor.halfWidth = halfX;
    result.anchor.halfDepth = halfZ;
    result.anchor.radius = halfX;
    return result;
}

std::vector<GarmentBoneBinding> defaultBindingsFor(
    const GarmentComponent& comp, int side) {
    auto make = [](CharacterBoneId bone, float weight) {
        GarmentBoneBinding binding;
        binding.boneKey = characterBoneKey(bone);
        binding.weight = weight;
        return binding;
    };
    const bool left = side == 0;
    std::vector<GarmentBoneBinding> bindings;
    switch (comp.type) {
        case GarmentComponentType::TorsoShell: {
            if (comp.parameter("lowerBody", 0.0f) > 0.5f) {
                bindings = {make(CharacterBoneId::Pelvis, 1.0f)};
            } else {
                bindings = {make(CharacterBoneId::Chest, 0.45f),
                            make(CharacterBoneId::Spine, 0.35f),
                            make(CharacterBoneId::Pelvis, 0.20f)};
            }
            break;
        }
        case GarmentComponentType::Sleeve:
            bindings = {
                make(left ? CharacterBoneId::LeftShoulder
                          : CharacterBoneId::RightShoulder,
                     0.45f),
                make(left ? CharacterBoneId::LeftElbow
                          : CharacterBoneId::RightElbow,
                     0.35f),
                make(left ? CharacterBoneId::LeftWrist
                          : CharacterBoneId::RightWrist,
                     0.20f)};
            break;
        case GarmentComponentType::Cuff:
            bindings = {
                make(left ? CharacterBoneId::LeftWrist
                          : CharacterBoneId::RightWrist,
                     0.70f),
                make(left ? CharacterBoneId::LeftElbow
                          : CharacterBoneId::RightElbow,
                     0.30f)};
            break;
        case GarmentComponentType::Leg:
            bindings = {
                make(left ? CharacterBoneId::LeftHip
                          : CharacterBoneId::RightHip,
                     0.45f),
                make(left ? CharacterBoneId::LeftKnee
                          : CharacterBoneId::RightKnee,
                     0.35f),
                make(left ? CharacterBoneId::LeftAnkle
                          : CharacterBoneId::RightAnkle,
                     0.20f)};
            break;
        case GarmentComponentType::Hem:
            if (comp.attachmentRegion == "wrist" ||
                comp.attachmentRegion == "cuff") {
                bindings = {
                    make(left ? CharacterBoneId::LeftWrist
                              : CharacterBoneId::RightWrist,
                         0.70f),
                    make(left ? CharacterBoneId::LeftElbow
                              : CharacterBoneId::RightElbow,
                         0.30f)};
            } else if (comp.attachmentRegion == "ankle") {
                bindings = {
                    make(left ? CharacterBoneId::LeftAnkle
                              : CharacterBoneId::RightAnkle,
                         0.70f),
                    make(left ? CharacterBoneId::LeftKnee
                              : CharacterBoneId::RightKnee,
                         0.30f)};
            } else {
                bindings = {
                    make(CharacterBoneId::Chest, 0.30f),
                    make(CharacterBoneId::Spine, 0.40f),
                    make(CharacterBoneId::Pelvis, 0.30f)};
            }
            break;
        case GarmentComponentType::NeckOpening:
        case GarmentComponentType::Collar:
            bindings = {make(CharacterBoneId::Neck, 0.65f),
                        make(CharacterBoneId::Chest, 0.35f)};
            break;
        case GarmentComponentType::FrontOpening:
            bindings = {make(CharacterBoneId::Chest, 0.6f),
                        make(CharacterBoneId::Spine, 0.4f)};
            break;
        case GarmentComponentType::Waistband:
        case GarmentComponentType::BeltBand:
        case GarmentComponentType::BeltBuckle:
            bindings = {make(CharacterBoneId::Pelvis, 0.65f),
                        make(CharacterBoneId::Spine, 0.35f)};
            break;
        case GarmentComponentType::Hood:
            bindings = {make(CharacterBoneId::Head, 0.5f),
                        make(CharacterBoneId::Neck, 0.35f),
                        make(CharacterBoneId::Chest, 0.15f)};
            break;
        case GarmentComponentType::ShoeSole:
        case GarmentComponentType::ShoeUpper:
            bindings = {
                make(left ? CharacterBoneId::LeftAnkle
                          : CharacterBoneId::RightAnkle,
                     0.70f),
                make(left ? CharacterBoneId::LeftTarsals
                          : CharacterBoneId::RightTarsals,
                     0.30f)};
            break;
        case GarmentComponentType::ShoeShaft:
            bindings = {
                make(left ? CharacterBoneId::LeftAnkle
                          : CharacterBoneId::RightAnkle,
                     0.60f),
                make(left ? CharacterBoneId::LeftKnee
                          : CharacterBoneId::RightKnee,
                     0.40f)};
            break;
        case GarmentComponentType::HatCrown:
        case GarmentComponentType::HatBrim:
            bindings = {make(CharacterBoneId::Head, 1.0f)};
            break;
        case GarmentComponentType::GloveHand:
            bindings = {
                make(left ? CharacterBoneId::LeftWrist
                          : CharacterBoneId::RightWrist,
                     0.55f),
                make(left ? CharacterBoneId::LeftCarpals
                          : CharacterBoneId::RightCarpals,
                     0.45f)};
            break;
        case GarmentComponentType::ScarfLoop:
            bindings = {make(CharacterBoneId::Neck, 0.55f),
                        make(CharacterBoneId::Chest, 0.45f)};
            break;
        case GarmentComponentType::ButtonRow:
        case GarmentComponentType::Zipper:
            bindings = {make(CharacterBoneId::Chest, 0.60f),
                        make(CharacterBoneId::Spine, 0.40f)};
            break;
        case GarmentComponentType::PocketPatch:
            if (comp.attachmentRegion == "thigh" ||
                comp.attachmentRegion == "knee" ||
                comp.attachmentRegion == "calf" ||
                comp.attachmentRegion == "legs") {
                bindings = {
                    make(left ? CharacterBoneId::LeftHip
                              : CharacterBoneId::RightHip, 0.45f),
                    make(left ? CharacterBoneId::LeftKnee
                              : CharacterBoneId::RightKnee, 0.35f),
                    make(left ? CharacterBoneId::LeftAnkle
                              : CharacterBoneId::RightAnkle, 0.20f)};
            } else {
                bindings = {make(CharacterBoneId::Chest, 0.55f),
                            make(CharacterBoneId::Spine, 0.45f)};
            }
            break;
        default:
            bindings = {make(CharacterBoneId::Root, 1.0f)};
            break;
    }
    return bindings;
}

std::vector<GarmentBoneBinding> normalizeBindings(
    std::vector<GarmentBoneBinding> bindings, int side, bool mirrored) {
    if (bindings.empty()) return bindings;
    float sum = 0.0f;
    for (GarmentBoneBinding& binding : bindings) {
        binding.sanitize();
        if (mirrored && side == 1) {
            std::string mirroredKey;
            if (garmentMirrorBoneKey(binding.boneKey, mirroredKey))
                binding.boneKey = mirroredKey;
        }
        sum += binding.weight;
    }
    if (sum <= 1.0e-6f) {
        for (size_t i = 0; i < bindings.size(); ++i)
            bindings[i].weight = 1.0f / static_cast<float>(bindings.size());
    } else {
        for (GarmentBoneBinding& binding : bindings)
            binding.weight /= sum;
    }
    return bindings;
}

std::string suffixForSide(int side) {
    return side == 0 ? ".left" : ".right";
}

}  // namespace

GarmentGeometryTemplate GarmentGeometryBuilder::build(
    const GarmentDefinition& definition, const CharacterSkeleton& skeleton,
    const BodyProportions& proportions, const GarmentFitParameters& fit,
    std::string* error) {
    return build(definition,
                 GarmentBodyMeasurements::fromRestPose(skeleton, proportions),
                 fit, error);
}

GarmentGeometryTemplate GarmentGeometryBuilder::build(
    const GarmentDefinition& definition,
    const GarmentBodyMeasurements& measurements,
    const GarmentFitParameters& fit, std::string* error) {
    GarmentGeometryTemplate out;
    if (!validateDefinition(definition, error)) return out;
    GarmentFitParameters sanitizedFit = fit;
    sanitizedFit.sanitize();
    BuildContext ctx{definition, sanitizedFit, makeBodyRef(measurements),
                     CharacterMaterialStyle::Shirt};
    switch (definition.category) {
        case GarmentCategory::LowerBody:
            ctx.style = CharacterMaterialStyle::Pants;
            break;
        case GarmentCategory::Footwear:
            ctx.style = CharacterMaterialStyle::Shoes;
            break;
        case GarmentCategory::UpperBody:
        case GarmentCategory::Accessories:
        case GarmentCategory::Count:
            ctx.style = CharacterMaterialStyle::Shirt;
            break;
    }
    std::map<std::string, uint32_t> groupById;
    std::map<std::string, Anchor> anchorById;
    std::map<std::string, uint32_t> primitiveCountsByGroup;
    for (const GarmentComponent& component : definition.components) {
        if (!component.enabled) continue;
        const auto sideList = component.mirrored
                                  ? std::array<int, 2>{0, 1}
                                  : std::array<int, 2>{-1, -1};
        const int sideCount = component.mirrored ? 2 : 1;
        if (garmentComponentIsCutOnly(component.type)) {
            const uint32_t parentGroup =
                groupById.count(component.parentComponent)
                    ? groupById[component.parentComponent]
                    : 0u;
            if (parentGroup == 0u) {
                if (error)
                    *error = "cut component '" + component.id +
                             "' references missing parent component '" +
                             component.parentComponent + "'";
                return {};
            }
            const auto anchorIt = anchorById.find(component.parentComponent);
            const Anchor* parentAnchor = anchorIt != anchorById.end()
                                             ? &anchorIt->second
                                             : nullptr;
            ComponentResult result =
                buildCutComponent(ctx, component, parentAnchor);
            const auto parent = definition.findComponent(component.parentComponent);
            const CharacterRegion parentRegion = parent
                ? regionForAttachment(parent->attachmentRegion)
                : CharacterRegion::Thorax;
            for (CharacterPrimitive& p : result.subtractive) {
                p.surfaceGroup = parentGroup;
                p.style = ctx.style;
                p.layer = AnatomicalLayer::HairClothing;
                p.region = parentRegion;
                p.bone = CharacterBoneId::Chest;
                out.primitives.push_back(std::move(p));
                ++primitiveCountsByGroup[component.parentComponent];
            }
            continue;
        }
        for (int si = 0; si < sideCount; ++si) {
            const int side = component.mirrored ? sideList[si] : -1;
            const std::string groupKey =
                component.mirrored
                    ? component.id + suffixForSide(side)
                    : component.id;
            const uint32_t group =
                static_cast<uint32_t>(out.componentIds.size() + 1u);
            const Anchor* componentParentAnchor = nullptr;
            if (!component.parentComponent.empty()) {
                std::string parentKey = component.parentComponent;
                if (component.mirrored &&
                    groupById.count(parentKey + suffixForSide(side)))
                    parentKey += suffixForSide(side);
                const auto it = anchorById.find(parentKey);
                if (it != anchorById.end())
                    componentParentAnchor = &it->second;
            }
            ComponentResult result;
            switch (component.type) {
                case GarmentComponentType::TorsoShell:
                    result = buildTorsoShell(ctx, component, group);
                    break;
                case GarmentComponentType::Sleeve:
                    result = buildSleeve(ctx, component, side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::Leg:
                    result = buildLeg(ctx, component, side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::Collar:
                    result = buildCollar(ctx, component, group);
                    break;
                case GarmentComponentType::Cuff: {
                    const std::string parentKey =
                        component.parentComponent.empty()
                            ? std::string()
                            : (component.mirrored &&
                                       groupById.count(component.parentComponent +
                                                       suffixForSide(side))
                                   ? component.parentComponent +
                                         suffixForSide(side)
                                   : component.parentComponent);
                    const auto it = anchorById.find(parentKey);
                    result = buildRingDetail(
                        ctx, component, group,
                        it != anchorById.end() ? &it->second : nullptr,
                        0.022f, sanitizedFit.fabricThickness * 2.0f + 0.004f);
                    break;
                }
                case GarmentComponentType::Waistband:
                    result = buildWaistband(ctx, component, group);
                    break;
                case GarmentComponentType::Hem: {
                    const std::string parentKey =
                        component.parentComponent.empty()
                            ? std::string()
                            : (component.mirrored &&
                                       groupById.count(component.parentComponent +
                                                       suffixForSide(side))
                                   ? component.parentComponent +
                                         suffixForSide(side)
                                   : component.parentComponent);
                    const auto it = anchorById.find(parentKey);
                    Anchor guessed = it != anchorById.end()
                                         ? it->second
                                         : Anchor{};
                    if (it == anchorById.end() && component.attachmentRegion == "wrist") {
                        guessed.valid = true;
                        guessed.center = ctx.body.wrist[side < 0 ? 0 : side];
                        guessed.halfWidth = 0.045f;
                        guessed.halfDepth = 0.045f;
                        guessed.radius = 0.045f;
                    }
                    result = buildRingDetail(
                        ctx, component, group,
                        guessed.valid ? &guessed : nullptr, 0.018f,
                        sanitizedFit.fabricThickness * 2.0f + 0.004f);
                    break;
                }
                case GarmentComponentType::Hood:
                    result = buildHood(ctx, component, group);
                    break;
                case GarmentComponentType::ShoeSole:
                    result = buildShoeSole(ctx, component, side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ShoeUpper:
                    result = buildShoeUpper(ctx, component, side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ShoeShaft:
                    result = buildShoeShaft(ctx, component, side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::BeltBand:
                    result = buildBeltBand(ctx, component, group);
                    break;
                case GarmentComponentType::BeltBuckle:
                    result = buildBeltBuckle(ctx, component, group);
                    break;
                case GarmentComponentType::HatCrown:
                    result = buildHatCrown(ctx, component, group);
                    break;
                case GarmentComponentType::HatBrim:
                    result = buildHatBrim(ctx, component, group);
                    break;
                case GarmentComponentType::GloveHand:
                    result = buildGloveHand(ctx, component, side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ScarfLoop:
                    result = buildScarfLoop(ctx, component, group);
                    break;
                case GarmentComponentType::ButtonRow:
                    result = buildButtonRow(ctx, component, group,
                                            componentParentAnchor);
                    break;
                case GarmentComponentType::PocketPatch:
                    result = buildPocketPatch(ctx, component,
                                              side < 0 ? 0 : side, group,
                                              componentParentAnchor);
                    break;
                case GarmentComponentType::Zipper:
                    result = buildZipper(ctx, component, group,
                                         componentParentAnchor);
                    break;
                case GarmentComponentType::NeckOpening:
                case GarmentComponentType::FrontOpening:
                case GarmentComponentType::Count:
                    break;
            }
            if (result.additive.empty()) continue;
            // Apply component local transform to every generated primitive and
            // anchor so details/non-default placements are data-driven.
            const glm::vec3 offset = component.localOffset;
            const glm::quat localRot = quatFromEulerDeg(component.localRotationDeg);
            const bool hasLocal = glm::length(offset) > 1.0e-6f ||
                                  glm::length(component.localRotationDeg) > 1.0e-6f;
            glm::vec3 pivot = result.anchor.valid ? result.anchor.center
                                                  : glm::vec3(0.0f);
            if (hasLocal && result.anchor.valid) result.anchor.center += offset;
            const bool generatedDefaults = component.boneBindings.empty();
            std::vector<GarmentBoneBinding> bindings =
                generatedDefaults
                    ? defaultBindingsFor(component, side < 0 ? 0 : side)
                    : component.boneBindings;
            bindings = normalizeBindings(std::move(bindings),
                                         side < 0 ? 0 : side,
                                         component.mirrored &&
                                             !generatedDefaults);
            CharacterBoneId primaryBone = CharacterBoneId::Root;
            if (!bindings.empty()) bindings.front().resolve(primaryBone);
            // Primitive local transforms were authored in world/rest space;
            // compose the component local rotation about its anchor.
            for (CharacterPrimitive& p : result.additive) {
                p.surfaceGroup = group;
                p.style = ctx.style;
                p.layer = AnatomicalLayer::HairClothing;
                p.region = regionForAttachment(component.attachmentRegion);
                p.bone = primaryBone;
                if (hasLocal && result.anchor.valid) {
                    const glm::vec3 rel = p.center - pivot;
                    p.center = pivot + offset + localRot * rel;
                    p.rotation = glm::normalize(localRot * p.rotation);
                    for (CharacterSweepSample& s : p.sweep) {
                        s.position = localRot * s.position;
                        if (glm::length(s.normal) > 1.0e-6f)
                            s.normal = glm::normalize(localRot * s.normal);
                    }
                }
                out.primitives.push_back(std::move(p));
            }
            // Subtractive cuts must keep the exact same domain group/style.
            for (CharacterPrimitive& p : result.subtractive) {
                p.surfaceGroup = group;
                p.style = ctx.style;
                p.layer = AnatomicalLayer::HairClothing;
                p.region = regionForAttachment(component.attachmentRegion);
                p.bone = primaryBone;
                if (hasLocal && result.anchor.valid) {
                    const glm::vec3 rel = p.center - pivot;
                    p.center = pivot + offset + localRot * rel;
                    p.rotation = glm::normalize(localRot * p.rotation);
                }
                out.primitives.push_back(std::move(p));
            }
            out.componentIds.push_back(groupKey);
            out.componentMaterialSlots.push_back(component.materialSlot);
            out.componentBindings.push_back(std::move(bindings));
            groupById[groupKey] = group;
            if (!component.mirrored) groupById[component.id] = group;
            if (result.anchor.valid) anchorById[groupKey] = result.anchor;
            (void)primitiveCountsByGroup;
        }
    }
    out.garmentId = definition.id;
    out.schemaVersion = definition.schemaVersion;
    out.key.nameSpace = "garment";
    out.key.name = definition.id;
    out.key.schemaVersion = definition.schemaVersion;
    out.key.contentHash = 0u;
    out.buildModel();
    if (!out.valid()) {
        if (error) *error = "garment definition compiled to invalid SDF model";
        return GarmentGeometryTemplate{};
    }
    out.key.contentHash = out.computeContentHash();
    return out;
}

GarmentGeometryTemplate GarmentGeometryBuilder::buildDefault(
    const GarmentDefinition& definition, const CharacterSkeleton& skeleton,
    const BodyProportions& proportions, std::string* error) {
    return build(definition, skeleton, proportions, definition.defaultFit, error);
}

bool GarmentGeometryBuilder::validateDefinition(
    const GarmentDefinition& definition, std::string* error) {
    return definition.validate(error);
}
