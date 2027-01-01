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
        "agletLength", "angleDeg", "backDrop", "beltLoops", "buttonCount",
        "buttonholes", "calfScale", "columnSpacing", "cornerRadius", "count",
        "curve", "dashes", "depth", "depthScale", "drop", "eyelets", "face",
        "flapButton", "flapHeight", "foldDepth", "frontDrop", "height",
        "heightScale", "heelHeight", "heelWidthScale", "hemFlare", "hemScale",
        "kneeScale", "laceCount", "lapelWidth", "lapelLength", "length",
        "loopWidth", "lowerBody", "offsetX", "offsetY", "openness",
        "openingWidth", "orientationDeg", "path", "pleats", "profilePower",
        "pullTabLength", "radialThickness", "radius", "ribbingScale", "rows",
        "segments", "separation", "shape", "shoulderCapScale", "sliderStyle",
        "soleHeight", "spacing", "spread", "startOffset", "stitchLength",
        "style", "surfaceOffset", "tailLength", "tailWidth", "teeth",
        "thickness", "thighScale", "toeScale", "toeSpring", "trackStyle",
        "volumeScale", "width", "widthScale"};
    return kKeys.find(key) != kKeys.end();
}


namespace {

constexpr float kPi = 3.14159265358979323846f;

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }
float lerp(float a, float b, float t) { return a + (b - a) * t; }
float intensityOr(const GarmentComponent& comp, const char* key,
                  float fallback) {
    return comp.hasParameter(key) ? comp.parameter(key, fallback) : fallback;
}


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
                   CharacterBoneId bone, float profilePower = 2.0f,
                   const glm::quat& orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) {
    constexpr int kSegments = 12;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    positions.reserve(kSegments + 1);
    radii.reserve(kSegments + 1);
    const glm::vec3 up = orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    for (int i = 0; i <= kSegments; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) /
                            static_cast<float>(kSegments);
        const glm::vec3 local(std::cos(angle) * halfX, 0.0f,
                              std::sin(angle) * halfZ);
        positions.push_back(center + orientation * local);
        radii.emplace_back(radialHalfWidth, verticalHalfHeight);
    }
    addSweptTube(out, positions, radii, up, profilePower, 1.0f, style, group,
                 region, bone);
}

struct Anchor {
    bool valid = false;
    bool shell = false;  // torso/pelvis shell with separate hem ellipse
    glm::vec3 center{0.0f};
    glm::vec3 hemCenter{0.0f};
    float halfWidth = 0.0f;
    float halfDepth = 0.0f;
    float radius = 0.0f;
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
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
    glm::vec2 propsBase;
    if (y <= hipY) propsBase = hip;
    else if (y <= waistY)
        propsBase = glm::mix(hip, waist,
            clamp01((y - hipY) / std::max(waistY - hipY, 1.0e-4f)));
    else if (y <= chestY)
        propsBase = glm::mix(waist, chest,
            clamp01((y - waistY) / std::max(chestY - waistY, 1.0e-4f)));
    else if (y <= shoulderY)
        propsBase = glm::mix(chest, shoulder,
            clamp01((y - chestY) / std::max(shoulderY - chestY, 1.0e-4f)));
    else
        propsBase = glm::mix(shoulder, neck,
            clamp01((y - shoulderY) / std::max(body.neck.y - shoulderY, 1.0e-4f)));

    // Calibrated anatomical torso silhouette (front/back/side table mirrored
    // from CharacterAnatomyBuilder::torsoSurfaceAt) scaled by body width and
    // depth proportions. Taking the larger envelope keeps the garment over
    // the pectoral/scapular surface while preserving zero-clearance body
    // penetration semantics for the proportional body test fixture.
    struct TorsoStation { float y, hw, hd; };
    static constexpr TorsoStation kTable[] = {
        {0.805f, 0.118f, 0.078f}, {0.840f, 0.148f, 0.091f},
        {0.875f, 0.166f, 0.101f}, {0.905f, 0.171f, 0.104f},
        {0.945f, 0.169f, 0.101f}, {0.985f, 0.162f, 0.098f},
        {1.025f, 0.148f, 0.093f}, {1.065f, 0.137f, 0.090f},
        {1.105f, 0.135f, 0.090f}, {1.150f, 0.139f, 0.094f},
        {1.200f, 0.141f, 0.099f}, {1.250f, 0.147f, 0.104f},
        {1.300f, 0.152f, 0.109f}, {1.345f, 0.153f, 0.108f},
        {1.385f, 0.153f, 0.099f}, {1.415f, 0.147f, 0.086f},
        {1.442f, 0.118f, 0.072f}, {1.465f, 0.084f, 0.060f},
        {1.485f, 0.066f, 0.054f}};
    const size_t count = sizeof(kTable) / sizeof(kTable[0]);
    const float yc = std::clamp(y, kTable[0].y, kTable[count - 1].y);
    size_t i = 0;
    while (i + 2 < count && yc > kTable[i + 1].y) ++i;
    const float f = clamp01((yc - kTable[i].y) /
        std::max(kTable[i + 1].y - kTable[i].y, 1.0e-5f));
    const float hw0 = lerp(kTable[i].hw, kTable[i + 1].hw, f);
    const float hd0 = lerp(kTable[i].hd, kTable[i + 1].hd, f);
    const float hipR = body.prop.hipWidth / 0.32f;
    const float waistR = body.prop.waistWidth / 0.27f;
    const float chestR = body.prop.chestWidth / 0.30f;
    const float hipD = body.prop.hipDepth / 0.22f;
    const float waistD = body.prop.waistDepth / 0.19f;
    const float chestD = body.prop.chestDepth / 0.21f;
    float wRatio = hipR, dRatio = hipD;
    const auto smooth = [](float e0, float e1, float x) {
        const float t = clamp01((x - e0) / std::max(e1 - e0, 1.0e-5f));
        return t * t * (3.0f - 2.0f * t);
    };
    if (yc > 0.96f) {
        if (yc < 1.16f) {
            const float t = smooth(0.96f, 1.04f, yc);
            wRatio = lerp(hipR, waistR, t);
            dRatio = lerp(hipD, waistD, t);
        } else {
            const float t = smooth(1.16f, 1.30f, yc);
            wRatio = lerp(waistR, chestR, t);
            dRatio = lerp(waistD, chestD, t);
        }
    }
    // Add the calibrated soft-tissue/offset envelope (adipose layer,
    // pectoral/scapular soft tissue and the torso table's forward z centre)
    // so the base garment body covers the anatomical surface, with fit
    // clearance added on top by outerRadii().
    const glm::vec2 anatomical(hw0 * wRatio + 0.015f,
                               hd0 * dRatio + 0.030f);
    return glm::max(propsBase, anatomical);
}

ComponentResult buildTorsoShell(const BuildContext& ctx,
                                const GarmentComponent& comp, uint32_t group) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const bool lowerBody = comp.parameter("lowerBody", 0.0f) > 0.5f;
    // Slim design scales below 1 would shrink the envelope inside the body;
    // keep the calibrated anatomical base as a hard lower bound and apply
    // only widening scales on top of it.
    const float widthScale = std::max(
        1.0f, comp.parameter("widthScale", 1.0f));
    const float depthScale = std::max(
        1.0f, comp.parameter("depthScale", 1.0f));
    const float profilePower = std::clamp(comp.parameter("profilePower", 3.0f),
                                          2.0f, 4.0f);
    const float fade = clamp01(comp.parameter("hemFlare", fit.hemFlare));
    // Cover the anatomical trapezius/shoulder cap; the neck opening cut
    // carves the collar hole from this higher top edge.
    float topY = body.shoulderY() + 0.020f;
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
    if (lowerBody) {
        // Extend the pelvis rise below the hip line so the crotch/fly area
        // between the leg tubes is covered by the trouser shell instead of
        // exposing a body triangle at the centre front.
        const float riseExtension = 0.055f;
        bottomY = topY - std::clamp(
            comp.parameter("length", 0.21f) * body.torsoLengthScale() +
                fit.hemDrop + riseExtension, 0.08f, 0.62f);
    }
    auto outerRadii = [&](float y) {
        glm::vec2 base = torsoBodyHalf(body, y);
        if (lowerBody) {
            const float hipY = body.pelvis.y;
            if (y <= hipY) {
                const float t = clamp01((hipY - y) /
                                        std::max(hipY - bottomY, 0.02f));
                base *= lerp(1.0f, 0.94f, t);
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
        // The calibrated anatomical envelope is in base; weights keep
        // relaxed/oversized profiles graded without ballooning the torso.
        const float easeWeight = lowerBody ? 0.45f : 0.70f;
        const float volumeWeight = lowerBody ? 0.30f : 0.40f;
        const float w = base.x * widthScale +
                        clearance * (lowerBody ? 0.80f : 1.0f) +
                        fit.easeAllowance * easeWeight +
                        (fit.volume - 1.0f) * base.x * widthScale *
                            volumeWeight +
                        flare + fit.fabricThickness;
        const float d = base.y * depthScale +
                        clearance * (lowerBody ? 0.80f : 1.0f) +
                        fit.easeAllowance * easeWeight +
                        (fit.volume - 1.0f) * base.y * depthScale *
                            volumeWeight +
                        flare * 0.75f + fit.fabricThickness;
        return glm::vec2(std::max(w, 0.02f), std::max(d, 0.02f));
    };
    const float topStationY = topY;
    std::vector<float> fractions = {0.0f, 0.14f, 0.30f, 0.47f,
                                    0.64f, 0.80f, 0.92f, 1.0f};
    if (!lowerBody) {
        // Always sample the hip/waist/chest/shoulder silhouettes so garments
        // of different lengths share the same body envelope at key levels.
        for (float keyY : {body.pelvis.y, body.waistY(), body.chest.y,
                           body.shoulderY()}) {
            if (keyY > bottomY + 0.02f && keyY < topStationY - 0.02f) {
                const float t = (keyY - bottomY) /
                                std::max(topStationY - bottomY, 0.08f);
                if (std::none_of(fractions.begin(), fractions.end(),
                                 [&](float f) {
                                     return std::abs(f - t) < 0.012f;
                                 }))
                    fractions.push_back(t);
            }
        }
        std::sort(fractions.begin(), fractions.end());
    }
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
    // Inner cavity follows the same local outer silhouette stations as the
    // torso shell (uniform fabric wall). Five fixed-radius ellipsoid cuts
    // projected chest/hip radii through the narrower waist and carved holes
    // through the front shell; a profile-matched swept cavity keeps the wall
    // continuous and opens the hem by extending one station below bottomY.
    const float thickness = fit.fabricThickness;
    const float cutBlend = std::clamp(thickness * 0.22f, 0.0002f, 0.001f);
    {
        std::vector<glm::vec3> innerPositions;
        std::vector<glm::vec2> innerRadii;
        const glm::vec2 hemOuter = outerRadii(bottomY);
        innerPositions.emplace_back(0.0f, bottomY - 0.035f, 0.0f);
        innerRadii.emplace_back(
            std::max(0.012f, hemOuter.x - thickness * 1.25f - 0.0025f),
            std::max(0.012f, hemOuter.y - thickness * 1.25f - 0.0025f));
        for (size_t i = 0; i < positions.size(); ++i) {
            innerPositions.push_back(positions[i]);
            innerRadii.emplace_back(
                std::max(0.012f, radii[i].x - thickness * 1.25f - 0.0025f),
                std::max(0.012f, radii[i].y - thickness * 1.25f - 0.0025f));
        }
        addSweptTube(result.subtractive, innerPositions, innerRadii,
                     glm::vec3(0.0f, 0.0f, 1.0f), profilePower, 0.35f,
                     ctx.style, group,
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
    const float widthScale = std::max(
        1.0f, comp.parameter("widthScale", 1.0f));
    const float sleeveCapScale = std::max(0.3f, comp.parameter("shoulderCapScale", 1.0f));
    const float sign = side == 0 ? 1.0f : -1.0f;
    const glm::vec3 shoulder = body.shoulder[side];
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
            (fit.sleeveVolume - 1.0f) * baseRadiusAt(distance) * 0.35f;
        return std::max(0.012f, base + clearanceAt(distance) +
                                     fit.easeAllowance * 0.18f + volumeExtra +
                                     thickness);
    };
    // Rest-pose arms hang beside the torso; the sleeve tube must clear the
    // torso body envelope while its profile-matched cavity still contains the
    // arm. Shift the tube only as far outward as needed to clear the chest,
    // and bridge the armpit seam with the shoulder cap.
    const float shoulderAbsX = std::abs(shoulder.x);
    const float torsoHalfX = body.prop.chestWidth * 0.5f;
    const float requiredCenterX =
        torsoHalfX + 0.012f + outerRadiusAt(0.0f);
    const float sleeveCenterX =
        std::max(shoulderAbsX + 0.012f, requiredCenterX);
    const float outwardDistance = sleeveCenterX - shoulderAbsX;
    const glm::vec3 outward(sign * outwardDistance, 0.0f, 0.0f);
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    // Shoulder cap: a compact rounded bridge over the deltoid, not a separate
    // inflated puff above the shoulder line.
    const glm::vec3 capCenter =
        shoulder + glm::vec3(-sign * 0.014f, -0.018f, 0.0f);
    const float capRadius =
        std::max(0.026f,
                 outerRadiusAt(0.0f) *
                     std::clamp(sleeveCapScale * 0.84f, 0.72f, 0.96f));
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
    // Hollow cavity cuts along the sleeve, matching the local outer radius at
    // every station so the fabric wall keeps a uniform thickness instead of a
    // single minimum-radius capsule that lets the arm poke through the shell.
    const float innerStart = 0.02f;
    const float innerEnd = length;
    std::vector<glm::vec3> innerPositions;
    std::vector<glm::vec2> innerRadii;
    auto pushInner = [&](const glm::vec3& p, float outerRadius) {
        const float inner = std::max(
            0.008f, outerRadius - thickness * 1.25f - 0.0025f);
        innerPositions.push_back(p);
        innerRadii.emplace_back(inner, inner);
    };
    pushInner(shoulderStation, outerRadiusAt(innerStart));
    for (float d : sampleDistances) {
        if (d <= innerStart) continue;
        pushInner(armPointAt(body, side, d) + outward, outerRadiusAt(d));
    }
    if (innerPositions.size() >= 2u) {
        const float cutBlend =
            std::clamp(thickness * 0.22f, 0.0002f, 0.001f);
        addSweptTube(result.subtractive, innerPositions, innerRadii,
                     glm::vec3(0.0f, 0.0f, 1.0f), 2.0f, 0.45f, ctx.style,
                     group, region, bone, true, cutBlend);
    }
    // Extend the terminal cavity beyond the sleeve opening.
    const glm::vec3 endPoint = armPointAt(body, side, innerEnd) + outward;
    const float rB = std::max(0.008f,
        outerRadiusAt(innerEnd) - thickness * 1.25f - 0.0025f);
    const glm::vec3 dir =
        glm::length(innerPositions.back() - innerPositions.front()) > 1.0e-4f
            ? glm::normalize(innerPositions.back() - innerPositions.front())
            : glm::vec3(0.0f, -1.0f, 0.0f);
    addEllipsoid(result.subtractive, endPoint + dir * 0.025f,
                 glm::vec3(rB * 0.98f, 0.035f, rB * 0.98f), quatAlignY(dir),
                 ctx.style, group, region, bone, true,
                 std::clamp(thickness * 0.22f, 0.0002f, 0.001f));
    result.anchor.valid = true;
    result.anchor.shell = false;
    result.anchor.center = endPoint;
    result.anchor.hemCenter = endPoint;
    result.anchor.axis = glm::length(endPoint - shoulder) > 1.0e-4f
                             ? glm::normalize(endPoint - shoulder)
                             : glm::vec3(0.0f, -1.0f, 0.0f);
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
    // Slim scales below 1 cannot shrink cloth inside the calibrated leg
    // body; only widening scales (>1) and hem flare are applied.
    const float widthScale = std::max(
        1.0f, comp.parameter("widthScale", 1.0f));
    const float hemScale = std::max(0.4f, comp.parameter("hemScale", 1.0f));
    const float thighScale = std::max(
        1.0f, comp.parameter("thighScale", 1.0f));
    const float kneeScale = std::max(
        1.0f, comp.parameter("kneeScale", 1.0f));
    const float calfScale = std::max(
        1.0f, comp.parameter("calfScale", 1.0f));
    const float thickness = fit.fabricThickness;
    const float sign = side == 0 ? 1.0f : -1.0f;
    const float limbVolumeScale =
        std::clamp(body.muscleVolume[side], 0.8f, 1.3f);
    auto baseRadiusAt = [&](float distance) {
        if (distance <= upperLen) {
            // Follow the anatomical thigh silhouette: it stays full through
            // the upper/mid thigh and tapers mainly into the knee, instead of
            // shrinking linearly and exposing the quadriceps/hamstrings.
            const float u = clamp01(distance / std::max(upperLen, 1.0e-4f));
            static constexpr float kU[6] = {0.0f, 0.35f, 0.55f, 0.70f,
                                            0.85f, 1.0f};
            static constexpr float kR[6] = {0.101f, 0.101f, 0.096f, 0.086f,
                                            0.075f, 0.069f};
            float profile = kR[5];
            for (int i = 0; i + 1 < 6; ++i) {
                if (u <= kU[i + 1]) {
                    const float t = clamp01((u - kU[i]) /
                                            (kU[i + 1] - kU[i]));
                    profile = lerp(kR[i], kR[i + 1], t);
                    break;
                }
            }
            const float scale = lerp(thighScale, kneeScale, u);
            return profile * scale * limbVolumeScale;
        }
        const float u = clamp01((distance - upperLen) /
                                std::max(lowerLen, 1.0e-4f));
        const float kneeR = 0.070f * kneeScale;
        const float calfR = 0.070f * calfScale;
        if (u < 0.35f)
            return lerp(kneeR, calfR, u / 0.35f) * limbVolumeScale;
        return lerp(calfR, 0.044f, (u - 0.35f) / 0.65f) * limbVolumeScale;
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
        const float extra = clearanceAt(distance) +
                            fit.easeAllowance * 0.25f +
                            (fit.volume - 1.0f) * base * 0.35f +
                            fit.waistHipAllowance * hipFade * 0.60f +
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
    // Inner cavity follows the same stations and local outer radius as the
    // leg so the hollow shell keeps a uniform fabric thickness. Using one
    // constant minimum-radius cut made the shell thick enough at the thigh to
    // engulf the leg, exposing the body through the garment.
    std::vector<glm::vec3> innerPositions;
    std::vector<glm::vec2> innerRadii;
    auto pushInner = [&](const glm::vec3& p, float outerRadius) {
        const float inner = std::max(
            0.008f, outerRadius - thickness * 1.25f - 0.0025f);
        innerPositions.push_back(p);
        innerRadii.emplace_back(inner, inner);
    };
    pushInner(top, outerRadiusAt(0.0f));
    for (float f : fractions) {
        const float d = length * f;
        pushInner(legPointAt(body, side, d, upperLen), outerRadiusAt(d));
    }
    if (innerPositions.size() >= 2u) {
        addSweptTube(result.subtractive, innerPositions, innerRadii,
                     glm::vec3(0.0f, 0.0f, 1.0f), 2.2f, 0.35f, ctx.style, group,
                     region, bone, true,
                     std::clamp(thickness * 0.22f, 0.0002f, 0.001f));
    }
    const glm::vec3 endPoint = legPointAt(body, side, length, upperLen);
    const float rB = std::max(0.008f,
        outerRadiusAt(length) - thickness * 1.25f - 0.0025f);
    const glm::vec3 dir =
        glm::length(innerPositions.back() - innerPositions.front()) > 1.0e-4f
            ? glm::normalize(innerPositions.back() - innerPositions.front())
            : glm::vec3(0.0f, -1.0f, 0.0f);
    addEllipsoid(result.subtractive, endPoint + dir * 0.025f,
                 glm::vec3(rB * 0.98f, 0.035f, rB * 0.98f), quatAlignY(dir),
                 ctx.style, group, region, bone, true,
                 std::clamp(thickness * 0.22f, 0.0002f, 0.001f));
    result.anchor.valid = true;
    result.anchor.shell = false;
    result.anchor.center = endPoint;
    result.anchor.hemCenter = endPoint;
    result.anchor.axis = glm::length(endPoint - top) > 1.0e-4f
                             ? glm::normalize(endPoint - top)
                             : glm::vec3(0.0f, -1.0f, 0.0f);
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
    const float openingWidth = std::max(0.0f, comp.parameter("openingWidth", 0.0f));
    const float bodyClearance = fit.shoulderClearance + fit.skinClearance * 0.3f;
    const float y = body.neck.y - 0.025f + height * 0.25f;
    const float halfX = 0.062f + bodyClearance + radial * 0.5f;
    const float halfZ = 0.056f + bodyClearance + radial * 0.5f;
    const float style = comp.parameter("style", 0.0f);
    const float thickness = fit.fabricThickness;
    const CharacterRegion region = regionForAttachment(comp.attachmentRegion);
    const CharacterBoneId bone = CharacterBoneId::Neck;
    // Base neckband ring.
    addClosedRing(result.additive, glm::vec3(0.0f, y, 0.0f), halfX, halfZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group, region, bone);
    const bool shirtFold = (style >= 0.5f && style < 1.5f) ||
                           (style >= 3.5f && style < 5.5f);
    const bool lapel = (style >= 1.5f && style < 2.5f) ||
                       (style >= 5.5f && style < 7.5f);
    const bool turtleneck = style >= 2.5f && style < 3.5f;
    const bool spread = style >= 3.5f && style < 4.5f;
    const bool shawl = style >= 4.5f && style < 5.5f;
    const bool coatLapel = style >= 5.5f && style < 6.5f;
    const bool raisedJacket = style >= 6.5f;
    if (shirtFold || turtleneck || lapel) {
        // Standing/folded/turtleneck collar: second raised ring around neck.
        addClosedRing(result.additive,
                      glm::vec3(0.0f, y + height * (turtleneck || raisedJacket
                                                       ? 0.85f : 0.55f),
                                0.0f),
                      halfX + 0.011f, halfZ + 0.011f, radial * 0.55f,
                      height * (turtleneck || raisedJacket ? 0.60f : 0.45f),
                      ctx.style, group, region, bone);
    }
    if (spread) {
        // Spread/button-down collar: two pointed collar leaves folded forward.
        const float leafW = std::max(0.030f, comp.parameter("lapelWidth", 0.045f));
        const float leafL = std::max(0.045f, comp.parameter("lapelLength", height * 1.7f));
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            const glm::quat rot = quatFromEulerDeg(
                glm::vec3(24.0f, sgn * 18.0f, sgn * -28.0f));
            addCurvedPlate(result.additive,
                           glm::vec3(sgn * (0.034f + openingWidth * 0.22f),
                                     y - leafL * 0.34f,
                                     halfZ + 0.022f),
                           glm::vec3(leafW, leafL, thickness * 2.0f + 0.002f),
                           0.003f, glm::vec2(0.12f, 0.06f), rot, 2.4f, 0.72f,
                           ctx.style, group, region, bone);
            if (comp.parameter("buttons", 0.0f) > 0.5f ||
                comp.parameter("buttonCount", 0.0f) > 0.5f) {
                addEllipsoid(result.additive,
                             glm::vec3(sgn * 0.060f, y - height * 0.85f,
                                       halfZ + 0.036f),
                             glm::vec3(0.0055f, 0.0055f, 0.0025f),
                             glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style,
                             group, region, bone);
            }
        }
    } else if (shawl) {
        // Soft rounded shawl collar sweeping from back of neck to chest.
        const float leafW = std::max(0.032f, comp.parameter("lapelWidth", 0.055f));
        const float leafL = std::max(0.07f, comp.parameter("lapelLength", height * 2.5f));
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            const glm::quat rot = quatFromEulerDeg(
                glm::vec3(16.0f, sgn * 10.0f, sgn * -14.0f));
            addCurvedPlate(result.additive,
                           glm::vec3(sgn * (0.042f + openingWidth * 0.18f),
                                     y - leafL * 0.42f,
                                     halfZ + 0.020f),
                           glm::vec3(leafW, leafL, thickness * 2.2f + 0.002f),
                           0.006f, glm::vec2(0.08f, 0.12f), rot, 2.8f, 0.90f,
                           ctx.style, group, region, bone);
        }
    } else if (lapel) {
        // Jacket/coat lapels: two curved plates angled at the front opening.
        const float plateW = std::max(0.034f, comp.parameter(
            "lapelWidth", coatLapel ? 0.058f : 0.044f));
        const float plateL = std::max(0.055f, comp.parameter(
            "lapelLength", height * (coatLapel ? 2.8f : 2.2f)));
        const float spreadDeg = comp.parameter("spread", coatLapel ? 20.0f : 16.0f);
        for (int s = -1; s <= 1; s += 2) {
            const glm::quat rot = quatFromEulerDeg(
                glm::vec3(18.0f, s * spreadDeg, s * -18.0f));
            addCurvedPlate(result.additive,
                           glm::vec3(s * (0.050f + openingWidth * 0.25f),
                                     y - plateL * 0.45f, halfZ + 0.020f),
                           glm::vec3(plateW, plateL, thickness * 2.0f + 0.002f),
                           0.003f, glm::vec2(coatLapel ? 0.09f : 0.10f, 0.08f),
                           rot, 2.4f, coatLapel ? 0.78f : 0.85f, ctx.style,
                           group, region, bone);
            if (comp.parameter("buttons", 0.0f) > 0.5f) {
                addEllipsoid(result.additive,
                             glm::vec3(s * (0.052f + openingWidth * 0.25f),
                                       y - plateL * 0.72f, halfZ + 0.031f),
                             glm::vec3(0.006f, 0.006f, 0.003f),
                             glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style,
                             group, region, bone);
            }
        }
        addRoundedBox(result.additive,
                      glm::vec3(0.0f, y - height * 0.4f, halfZ + 0.022f),
                      glm::vec3(0.012f, height * 1.6f, 0.005f), 0.004f,
                      glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                      region, bone);
    }
    if (raisedJacket) {
        // Tall raised jacket collar with slightly flared outer lip.
        addClosedRing(result.additive,
                      glm::vec3(0.0f, y + height * 0.78f, 0.0f),
                      halfX + 0.015f, halfZ + 0.015f, radial * 0.75f,
                      height * 0.18f, ctx.style, group, region, bone, 2.6f);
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
    const float style = comp.parameter("style", 0.0f);
    const float profilePower = std::clamp(comp.parameter("profilePower",
        style >= 3.5f ? 3.0f : 2.0f), 2.0f, 4.0f);
    addClosedRing(result.additive, glm::vec3(0.0f, y, 0.0f), halfX, halfZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group,
                  regionForAttachment(comp.attachmentRegion),
                  CharacterBoneId::Pelvis, profilePower);
    if (style >= 2.5f && style < 3.5f) {
        // Ribbed knit waistband: compact vertical rib ridges around front.
        for (int i = 0; i < 4; ++i) {
            const float a = -0.9f + 1.8f * static_cast<float>(i) / 3.0f;
            addRoundedBox(result.additive,
                          glm::vec3(std::sin(a) * (halfX + radial * 0.3f),
                                    y, std::cos(a) * (halfZ + radial * 0.3f)),
                          glm::vec3(0.004f, height * 0.42f, radial * 0.35f),
                          0.002f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style,
                          group, CharacterRegion::Abdomen,
                          CharacterBoneId::Pelvis);
        }
    } else if (style >= 3.5f) {
        // Elastic waistband outer casing and drawcord channel seam.
        addClosedRing(result.additive,
                      glm::vec3(0.0f, y, 0.0f), halfX + radial * 0.15f,
                      halfZ + radial * 0.15f, radial * 0.22f,
                      height * 0.42f, ctx.style, group,
                      CharacterRegion::Abdomen, CharacterBoneId::Pelvis, 3.0f);
    }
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
    const float style = comp.parameter("style", 0.0f);
    const float profilePower = std::clamp(comp.parameter("profilePower", 2.0f),
                                          2.0f, 4.0f);
    const float foldDepth = std::max(0.0f, comp.parameter("foldDepth", 0.008f));
    const float ribbingScale = std::max(1.0f, comp.parameter("ribbingScale", 1.0f));
    const float surfaceOffset = comp.parameter("surfaceOffset", 0.0f);
    const float styleOffset = (style >= 3.0f ? radial * 0.35f : 0.0f) +
                              surfaceOffset;
    glm::vec3 ringAxis(0.0f, 1.0f, 0.0f);
    if (parentAnchor && parentAnchor->valid && !parentAnchor->shell) {
        const glm::vec3 axis = parentAnchor->axis;
        if (glm::length(axis) > 1.0e-4f) ringAxis = glm::normalize(axis);
    }
    const glm::quat ringOrientation = quatAlignY(ringAxis);
    glm::vec3 ringCenter = center + glm::vec3(0.0f, 0.0f, styleOffset);
    if (parentAnchor && parentAnchor->valid && !parentAnchor->shell) {
        // Pull terminal trim slightly up the limb/length axis so the closed
        // ring wraps the tube wall rather than floating off the oblique end.
        ringCenter -= ringAxis * (height * 0.35f);
    }
    const CharacterRegion ringRegion = regionForAttachment(comp.attachmentRegion);
    addClosedRing(result.additive, ringCenter, halfWireX, halfWireZ,
                  radial * 0.5f, height * 0.5f, ctx.style, group, ringRegion,
                  CharacterBoneId::Spine, profilePower, ringOrientation);
    if (style >= 0.5f && style < 1.5f) {
        // Buttoned shirt cuff style: one or two compact buttons on outer face.
        const int buttons = std::clamp(static_cast<int>(std::llround(
            comp.parameter("buttonCount", 1.0f))), 0, 2);
        const float r = std::max(0.0045f, comp.parameter("buttonRadius", 0.0065f));
        for (int i = 0; i < buttons; ++i) {
            const float bx = halfWireX + radial * 0.35f;
            const float by = center.y + (i == 0 ? height * 0.12f : -height * 0.18f);
            const float bz = (i == 0 ? 0.018f : -0.010f);
            addEllipsoid(result.additive, glm::vec3(bx, by, center.z + bz),
                         glm::vec3(r * 0.45f, r, r),
                         glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                         ringRegion, CharacterBoneId::Spine);
        }
    } else if (style >= 1.5f && style < 2.5f) {
        // Folded/rolled cuff or hem: doubled outer lip.
        const float up = comp.parameter("foldDirection", 1.0f) >= 0.0f ? 1.0f : -1.0f;
        addClosedRing(result.additive,
                      ringCenter + ringAxis * (up * (height * 0.5f +
                                                     foldDepth * 0.25f)),
                      halfWireX + radial * 0.35f, halfWireZ + radial * 0.35f,
                      radial * 0.55f, std::max(0.004f, foldDepth * 0.55f),
                      ctx.style, group, ringRegion, CharacterBoneId::Spine,
                      profilePower, ringOrientation);
    } else if (style >= 2.5f && style < 3.5f) {
        // Ribbed knit cuff/hem with compact raised rib ridges.
        const float ribCount = 4.0f;
        for (int i = 0; i < static_cast<int>(ribCount); ++i) {
            const float a = -0.9f + 1.8f * static_cast<float>(i) /
                                       (ribCount - 1.0f);
            const float x = std::sin(a) * (halfWireX + radial * 0.35f);
            const float z = std::cos(a) * (halfWireZ + radial * 0.35f);
            addRoundedBox(result.additive,
                          ringCenter + glm::vec3(x, 0.0f, z),
                          glm::vec3(0.0028f * std::sqrt(ribbingScale),
                                    height * 0.42f,
                                    radial * 0.32f),
                          0.002f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style,
                          group, ringRegion, CharacterBoneId::Spine);
        }
    } else if (style >= 3.5f) {
        // Elastic/ribbed waistband profile: slightly boxier outer ring + seam.
        addClosedRing(result.additive,
                      ringCenter + glm::vec3(0.0f, 0.0f, radial * 0.25f),
                      halfWireX + radial * 0.20f, halfWireZ + radial * 0.20f,
                      radial * 0.28f, height * 0.38f, ctx.style, group,
                      ringRegion, CharacterBoneId::Spine, 3.0f,
                      ringOrientation);
    }
    result.anchor.valid = true;
    result.anchor.center = ringCenter;
    result.anchor.halfWidth = halfWireX;
    result.anchor.halfDepth = halfWireZ;
    result.anchor.radius = std::max(halfWireX, halfWireZ);
    result.anchor.topY = ringCenter.y + height * 0.5f;
    result.anchor.bottomY = ringCenter.y - height * 0.5f;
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
    const float style = comp.parameter("style", 0.0f);
    const bool buttonholes = comp.parameter("buttonholes", 0.0f) > 0.5f;
    const float holeWidth = std::max(0.006f, comp.parameter("holeWidth", 0.010f));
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
        }
        for (int row = 0; row < rows; ++row) {
            const float x = (rows == 1)
                                ? 0.0f
                                : (static_cast<float>(row) -
                                   static_cast<float>(rows - 1) * 0.5f) *
                                      columnSpacing;
            const glm::quat buttonRot = style >= 1.0f
                ? quatFromEulerDeg(glm::vec3(0.0f, 0.0f, 35.0f))
                : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            if (style >= 2.0f) {
                // Large coat/toggle button: slightly domed disc with rim.
                addEllipsoid(result.additive,
                             glm::vec3(x, y, frontZ + radius * 0.25f),
                             glm::vec3(radius * 1.15f, radius * 1.15f,
                                       radius * 0.35f),
                             buttonRot, ctx.style, group, region, bone);
                addRoundedBox(result.additive,
                              glm::vec3(x, y, frontZ + radius * 0.12f),
                              glm::vec3(radius * 1.05f, radius * 1.05f,
                                        thickness * 0.7f),
                              radius * 0.25f, buttonRot, ctx.style, group,
                              region, bone);
            } else {
                addEllipsoid(result.additive,
                             glm::vec3(x, y, frontZ),
                             glm::vec3(radius, radius, radius * 0.45f),
                             buttonRot, ctx.style, group, region, bone);
                if (style >= 1.0f) {
                    // Raised rim profile for flat shirt buttons.
                    addRoundedBox(result.additive,
                                  glm::vec3(x, y, frontZ - thickness * 0.2f),
                                  glm::vec3(radius * 0.9f, radius * 0.9f,
                                            thickness * 0.45f),
                                  radius * 0.35f, buttonRot, ctx.style, group,
                                  region, bone);
                }
            }
            if (buttonholes) {
                addRoundedBox(result.additive,
                              glm::vec3(x, y, frontZ + thickness * 0.25f),
                              glm::vec3(holeWidth * 0.5f, 0.0015f,
                                        thickness * 0.22f),
                              0.001f, buttonRot, ctx.style, group, region,
                              bone);
            }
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
    const float width = std::clamp(comp.parameter("width", 0.125f), 0.04f, 0.36f);
    const float height = std::clamp(comp.parameter("height", 0.13f), 0.04f, 0.34f);
    const float depth = std::clamp(comp.parameter("depth", 0.016f), 0.006f, 0.06f);
    const float offsetX = comp.parameter("offsetX", 0.0f);
    const float offsetY = comp.parameter("offsetY", 0.12f);
    const float surfaceOffset = comp.parameter("surfaceOffset", 0.0f);
    const int face = static_cast<int>(std::llround(comp.parameter("face", 0.0f)));
    const float faceSign = face == 0 ? 1.0f : -1.0f;
    const int style = std::clamp(
        static_cast<int>(std::llround(comp.parameter("style", 0.0f))), 0, 5);
    const float cornerParam = comp.parameter("cornerRadius", 0.12f);
    const float bevel = std::clamp(std::min(width, height) *
                                       std::max(0.02f, cornerParam),
                                   0.002f, std::min(width, height) * 0.45f);
    const float flapHeight = std::max(0.0f, comp.parameter("flapHeight", 0.0f));
    const float openingWidth = comp.parameter("openingWidth", width * 0.72f);
    const float angleDeg = comp.parameter("angleDeg", 0.0f);
    const float thickness = ctx.fit.fabricThickness;
    glm::vec3 center(0.0f);
    float pocketDepth = depth;
    const bool legRegion = comp.attachmentRegion == "thigh" ||
                           comp.attachmentRegion == "knee" ||
                           comp.attachmentRegion == "calf" ||
                           comp.attachmentRegion == "legs";
    const int s = side < 0 ? 0 : side;
    const float sideSign = s == 0 ? 1.0f : -1.0f;
    if (style == 5) {
        // Interior pocket: thin floating pocket bag slightly inside garment.
        pocketDepth = std::min(depth, 0.009f);
    }
    if (legRegion) {
        // Follow the fitted leg's local outer surface at the pocket height so
        // thigh pockets sit on the cloth rather than floating or being buried
        // inside the fitted leg cavity/body volume.
        const float upperLen = std::max(
            0.08f, glm::length(body.knee[s] - body.hip[s]));
        const float lowerLen = std::max(
            0.08f, glm::length(body.ankle[s] - body.knee[s]));
        const float totalLen = upperLen + lowerLen;
        const float pocketY = body.hip[s].y - offsetY;
        float d = body.hip[s].y - pocketY;
        d = std::clamp(d, 0.0f, totalLen);
        float base = 0.0f;
        float clearance = 0.0f;
        const float limbScale =
            std::clamp(body.muscleVolume[s], 0.8f, 1.3f);
        if (d <= upperLen) {
            const float u = clamp01(d / upperLen);
            static constexpr float kU[6] = {0.0f, 0.35f, 0.55f, 0.70f,
                                            0.85f, 1.0f};
            static constexpr float kR[6] = {0.101f, 0.101f, 0.096f, 0.086f,
                                            0.075f, 0.069f};
            float profile = kR[5];
            for (int i = 0; i + 1 < 6; ++i) {
                if (u <= kU[i + 1]) {
                    const float t = clamp01((u - kU[i]) /
                                            (kU[i + 1] - kU[i]));
                    profile = lerp(kR[i], kR[i + 1], t);
                    break;
                }
            }
            const float scales = lerp(1.06f, 1.02f, u);
            base = profile * scales * limbScale;
            clearance = lerp(ctx.fit.thighClearance,
                             ctx.fit.kneeClearance, u);
        } else {
            const float u = clamp01((d - upperLen) / lowerLen);
            const float kneeR = 0.070f * 1.02f;
            const float calfR = 0.070f * 1.02f;
            base = (u < 0.35f
                        ? lerp(kneeR, calfR, u / 0.35f)
                        : lerp(calfR, 0.044f, (u - 0.35f) / 0.65f)) *
                   limbScale;
            clearance = lerp(ctx.fit.kneeClearance,
                             ctx.fit.calfClearance, u);
        }
        const float hipFade = 1.0f - 0.85f *
            clamp01(d / std::max(0.45f * totalLen, 0.05f));
        const float thighRadius = base + clearance +
            ctx.fit.easeAllowance * 0.25f +
            (ctx.fit.volume - 1.0f) * base * 0.35f +
            ctx.fit.waistHipAllowance * hipFade * 0.60f +
            ctx.fit.fabricThickness;
        const float onSurface = thighRadius + pocketDepth * 0.35f +
                                surfaceOffset;
        if (face == 2) {
            center = glm::vec3(
                body.hip[s].x +
                    sideSign * (thighRadius + pocketDepth * 0.35f +
                                surfaceOffset),
                pocketY, (comp.mirrored ? sideSign * offsetX : offsetX));
        } else {
            center = glm::vec3(
                body.hip[s].x +
                    (comp.mirrored ? sideSign * offsetX : offsetX),
                pocketY, faceSign * onSurface);
        }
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
            // Mirrored chest/front pockets follow the garment's widest shell
            // envelope (chest/hip) rather than the narrow shoulder/neck top
            // station, so wider bodies move pockets outward proportionally.
            const float parentHalf = parent->halfWidth > 0.0f
                                         ? parent->halfWidth
                                         : parent->topHalfWidth;
            const float bodyFollow = parentHalf > 0.0f
                ? parentHalf * 0.55f : 0.0f;
            const float baseX = std::abs(offsetX) > 1.0e-4f
                                    ? std::abs(offsetX)
                                    : std::max(width * 0.5f + 0.025f,
                                               bodyFollow);
            x = sideSign * baseX;
        }
        center = glm::vec3(x, y,
                           faceSign * (halfDepth + pocketDepth * 0.35f +
                                       surfaceOffset));
    } else {
        center = glm::vec3(offsetX + (comp.mirrored ? sideSign * width * 0.35f : 0.0f),
                           body.chest.y - offsetY,
                           faceSign * (body.prop.chestDepth * 0.5f +
                                       ctx.fit.chestClearance +
                                       ctx.fit.fabricThickness +
                                       pocketDepth * 0.35f + surfaceOffset));
    }
    const CharacterRegion region = regionForAttachment(comp.attachmentRegion);
    const CharacterBoneId bone = legRegion ? CharacterBoneId::LeftHip
                                           : CharacterBoneId::Chest;
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    if (style == 1) {
        // Welt pocket: slanted opening lip + thin interior bag.
        const glm::quat rot = quatFromEulerDeg(glm::vec3(0.0f, 0.0f, angleDeg +
                                                        (face == 0 ? 12.0f : -12.0f)));
        const float lipWidth = std::max(0.045f, openingWidth);
        addRoundedBox(result.additive, center,
                      glm::vec3(lipWidth * 0.5f, 0.006f, pocketDepth * 0.65f),
                      0.003f, rot, ctx.style, group, region, bone);
        addRoundedBox(result.additive,
                      center - glm::vec3(0.0f, 0.003f, faceSign * 0.008f),
                      glm::vec3(lipWidth * 0.46f, 0.0025f, pocketDepth * 0.25f),
                      0.0015f, rot, ctx.style, group, region, bone);
    } else if (style == 2) {
        // Inset pocket: shallow body, raised welt frame and opening lip.
        addRoundedBox(result.additive, center,
                      glm::vec3(width * 0.5f, height * 0.5f, pocketDepth * 0.30f),
                      bevel, identity, ctx.style, group, region, bone);
        const float frame = std::max(0.004f, comp.parameter("frameWidth", 0.006f));
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, height * 0.5f - frame * 0.5f,
                                         faceSign * (pocketDepth * 0.30f +
                                                     thickness * 0.6f)),
                      glm::vec3(width * 0.5f, frame, thickness * 0.8f),
                      0.002f, identity, ctx.style, group, region, bone);
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, 0.0f,
                                         faceSign * (pocketDepth * 0.30f +
                                                     thickness * 0.55f)),
                      glm::vec3(width * 0.42f, height * 0.42f,
                                thickness * 0.35f),
                      0.001f, identity, ctx.style, group, region, bone);
        for (int fs = -1; fs <= 1; fs += 2) {
            addRoundedBox(result.additive,
                          center + glm::vec3(fs * width * 0.46f, 0.0f,
                                             faceSign * (pocketDepth * 0.20f +
                                                         thickness * 0.50f)),
                          glm::vec3(frame * 0.65f, height * 0.45f,
                                    thickness * 0.65f),
                          0.0015f, identity, ctx.style, group, region, bone);
        }
    } else if (style == 3) {
        // Cargo/bellows pocket with expanded gusset and flap.
        const float bellows = std::max(0.006f, comp.parameter("bellows", 0.014f));
        addRoundedBox(result.additive, center,
                      glm::vec3(width * 0.5f, height * 0.5f, pocketDepth * 0.5f),
                      bevel, identity, ctx.style, group, region, bone);
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, -height * 0.04f,
                                         faceSign * (pocketDepth * 0.45f +
                                                     bellows * 0.35f)),
                      glm::vec3(width * 0.46f, height * 0.42f,
                                bellows * 0.45f),
                      bevel * 0.75f, identity, ctx.style, group, region, bone);
        // Vertical gusset pleats.
        for (int ps = -1; ps <= 1; ps += 2) {
            addRoundedBox(result.additive,
                          center + glm::vec3(ps * width * 0.16f,
                                             -height * 0.02f,
                                             faceSign * (pocketDepth * 0.72f +
                                                         thickness)),
                          glm::vec3(width * 0.025f, height * 0.36f,
                                    thickness * 0.9f),
                          0.002f, identity, ctx.style, group, region, bone);
        }
    } else if (style == 4) {
        // Hoodie kangaroo pocket: broad curved pouch with side hand entries.
        const float pouchW = std::max(width, 0.20f);
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, -height * 0.12f, 0.0f),
                      glm::vec3(pouchW * 0.5f, height * 0.42f,
                                pocketDepth * 0.5f),
                      std::min(pouchW, height) * 0.28f, identity, ctx.style,
                      group, region, bone);
        for (int ss = -1; ss <= 1; ss += 2) {
            addEllipsoid(result.subtractive,
                         center + glm::vec3(ss * pouchW * 0.36f,
                                            height * 0.16f,
                                            faceSign * (pocketDepth * 0.52f)),
                         glm::vec3(pouchW * 0.12f, height * 0.10f,
                                   pocketDepth * 0.75f),
                         quatFromEulerDeg(glm::vec3(0.0f, 0.0f, ss * -18.0f)),
                         ctx.style, group, region, bone, true, 0.004f);
        }
    } else {
        addRoundedBox(result.additive, center,
                      glm::vec3(width * 0.5f, height * 0.5f,
                                pocketDepth * 0.5f),
                      bevel, identity, ctx.style, group, region, bone);
        if (style == 0 && comp.parameter("topStitch", 0.0f) > 0.5f) {
            // Surface topstitch ridge at pocket mouth.
            addRoundedBox(result.additive,
                          center + glm::vec3(0.0f, height * 0.5f - 0.004f,
                                             faceSign * (pocketDepth * 0.46f +
                                                         thickness)),
                          glm::vec3(width * 0.43f, 0.0025f, thickness * 0.9f),
                          0.001f, identity, ctx.style, group, region, bone);
        }
    }
    if (flapHeight > 0.005f) {
        const float flapDepth = std::max(0.005f, intensityOr(comp, "flapThickness", depth * 0.30f));
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, height * 0.5f -
                                               flapHeight * 0.42f,
                                         faceSign * (pocketDepth * 0.55f +
                                                     flapDepth * 0.35f)),
                      glm::vec3(width * 0.52f, flapHeight * 0.5f,
                                flapDepth * 0.5f),
                      std::min(bevel, flapHeight * 0.35f), identity, ctx.style,
                      group, region, bone);
        if (comp.parameter("flapButton", 0.0f) > 0.5f) {
            const float r = std::max(0.004f, comp.parameter("buttonRadius", 0.007f));
            addEllipsoid(result.additive,
                         center + glm::vec3(0.0f, height * 0.5f -
                                                    flapHeight * 0.78f,
                                            faceSign * (pocketDepth * 0.55f +
                                                        flapDepth + r * 0.3f)),
                         glm::vec3(r, r, r * 0.5f), identity, ctx.style, group,
                         region, bone);
        }
        // Top seam of flap.
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, height * 0.5f - 0.004f,
                                         faceSign * (pocketDepth * 0.55f +
                                                     flapDepth * 0.8f)),
                      glm::vec3(width * 0.46f, 0.002f, thickness * 0.8f),
                      0.001f, identity, ctx.style, group, region, bone);
    }
    if (style == 5) {
        // Small interior facing strip visible at the pocket mouth.
        addRoundedBox(result.additive,
                      center + glm::vec3(0.0f, height * 0.5f - 0.003f,
                                         faceSign * (pocketDepth * 0.4f)),
                      glm::vec3(width * 0.45f, 0.002f, thickness * 0.8f),
                      0.001f, identity, ctx.style, group, region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = pocketDepth * 0.5f;
    result.anchor.radius = std::max(result.anchor.halfWidth,
                                    result.anchor.halfDepth);
    return result;
}

ComponentResult buildZipper(const BuildContext& ctx,
                            const GarmentComponent& comp, uint32_t group,
                            const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const int style = std::clamp(
        static_cast<int>(std::llround(comp.parameter("style", 0.0f))), 0, 2);
    const float topY = parent && parent->valid ? parent->topY
                                               : body.shoulderY() - 0.015f;
    const float bottomY = parent && parent->valid
                              ? parent->bottomY
                              : body.pelvis.y - 0.35f;
    const float span = std::max(0.08f, topY - bottomY);
    const float startOffset = comp.parameter("startOffset", 0.025f);
    const float length = std::clamp(comp.parameter("length", span - 0.05f),
                                    0.05f, span);
    const float width = std::clamp(comp.parameter("width", 0.014f), 0.006f, 0.035f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.006f),
                                       0.002f, 0.02f);
    const float offsetX = comp.parameter("offsetX", 0.0f);
    const int s = comp.mirrored ? (comp.parentComponent.empty() ? 0 : 0) : 0;
    (void)s;
    float x = offsetX;
    if (comp.mirrored) {
        // Left/right placement is resolved by the component's instance id
        // suffix in callers that mirror pocket zippers; default to front.
        x = offsetX;
    }
    const float bottom = std::clamp(bottomY + startOffset,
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
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    const float openness = std::clamp(comp.parameter("openness", 0.0f), 0.0f, 1.0f);
    const float effectiveLength = length * (1.0f - 0.12f * openness);
    // Fabric boundary tapes either side of the fastener track.
    const float tapeWidth = std::max(0.004f, width * 0.32f);
    for (int ts = -1; ts <= 1; ts += 2) {
        addRoundedBox(result.additive,
                      glm::vec3(x + ts * (width * 0.5f + tapeWidth * 0.4f),
                                centerY, frontZ - thickness * 0.15f),
                      glm::vec3(tapeWidth, effectiveLength * 0.5f,
                                thickness * 0.35f),
                      0.002f, identity, ctx.style, group,
                      CharacterRegion::Thorax, CharacterBoneId::Chest);
    }
    // Main zipper track (lightweight repeated rail, not hundreds of nodes).
    const float trackW = style == 1 ? width * 0.42f : width * 0.30f;
    addRoundedBox(result.additive,
                  glm::vec3(x, centerY, frontZ),
                  glm::vec3(trackW, effectiveLength * 0.5f,
                            thickness * 0.45f),
                  0.0025f, identity, ctx.style, group,
                  CharacterRegion::Thorax, CharacterBoneId::Chest);
    if (style >= 1 && comp.parameter("teeth", 0.0f) > 0.5f) {
        const int teeth = std::clamp(
            static_cast<int>(std::llround(comp.parameter("toothCount", 6.0f))),
            3, 10);
        for (int i = 0; i < teeth; ++i) {
            const float f = (static_cast<float>(i) + 0.5f) /
                            static_cast<float>(teeth);
            const float ty = bottom + effectiveLength * f;
            addRoundedBox(result.additive,
                          glm::vec3(x + ((i & 1) ? 1.0f : -1.0f) *
                                             trackW * 0.28f, ty,
                                    frontZ + thickness * 0.28f),
                          glm::vec3(width * 0.23f, 0.0022f, thickness * 0.32f),
                          0.0008f, identity, ctx.style, group,
                          CharacterRegion::Thorax, CharacterBoneId::Chest);
        }
    }
    const float sliderY = bottom + effectiveLength * (1.0f - 0.08f * openness);
    addRoundedBox(result.additive,
                  glm::vec3(x, sliderY, frontZ + thickness * 0.6f),
                  glm::vec3(width * 0.72f, width * 0.95f, thickness * 0.7f),
                  0.002f, identity, ctx.style, group,
                  CharacterRegion::Thorax, CharacterBoneId::Chest);
    const float pullLen = std::max(0.008f,
                                   comp.parameter("pullTabLength", width * 1.4f));
    addRoundedBox(result.additive,
                  glm::vec3(x, sliderY - pullLen * 0.5f,
                            frontZ + thickness * 1.05f),
                  glm::vec3(width * 0.38f, pullLen * 0.5f, thickness * 0.28f),
                  0.002f, identity, ctx.style, group,
                  CharacterRegion::Thorax, CharacterBoneId::Chest);
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(x, centerY, frontZ);
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = thickness;
    result.anchor.radius = width * 0.75f;
    return result;
}

ComponentResult buildSeam(const BuildContext& ctx,
                           const GarmentComponent& comp, int side,
                           uint32_t group, const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const int path = std::clamp(
        static_cast<int>(std::llround(comp.parameter("path", 0.0f))), 0, 7);
    const int style = std::clamp(
        static_cast<int>(std::llround(comp.parameter("style", 0.0f))), 0, 1);
    const float width = std::clamp(comp.parameter("width", 0.004f), 0.0015f,
                                   0.020f);
    const float depth = std::clamp(comp.parameter("depth", 0.0025f), 0.001f,
                                   0.012f);
    const float startOffset = comp.parameter("startOffset", 0.0f);
    const float endOffset = comp.parameter("endOffset", 0.0f);
    const float surfaceOffset = comp.parameter("surfaceOffset", 0.004f);
    const float stitchLength = std::clamp(
        comp.parameter("stitchLength", 0.008f), 0.002f, 0.035f);
    const int dashCount = std::clamp(
        static_cast<int>(std::llround(comp.parameter("dashes", 6.0f))), 2, 12);
    const int sIdx = side < 0 ? 0 : side;
    const float sideSign = sIdx == 0 ? 1.0f : -1.0f;
    float topY = body.shoulderY() - 0.015f;
    float bottomY = body.pelvis.y - 0.32f;
    float halfW = body.prop.chestWidth * 0.5f * fit.volume +
                  fit.easeAllowance + depth;
    if (parent && parent->valid) {
        if (parent->topY != 0.0f || parent->bottomY != 0.0f) {
            topY = parent->topY;
            bottomY = parent->bottomY;
        }
        if (parent->halfWidth > 0.0f) halfW = parent->halfWidth + depth;
    }
    const float seamHeight = std::max(0.03f, topY - bottomY);
    glm::vec3 p0(0.0f), p1(0.0f), p2(0.0f);
    bool hasMiddle = false;
    if (path == 0) {  // shoulder seam
        p0 = glm::vec3(sideSign * 0.030f, topY - 0.012f + startOffset,
                       0.012f);
        p1 = glm::vec3(sideSign * (body.shoulder[sIdx].x * 0.92f),
                       topY - 0.038f + endOffset, 0.0f);
    } else if (path == 1) {  // torso side seam bounded by parent garment length
        const float midY = topY - seamHeight * 0.5f;
        const float midW = body.prop.waistWidth * 0.5f + fit.easeAllowance +
                           depth;
        p0 = glm::vec3(sideSign * halfW, topY - 0.03f + startOffset, 0.0f);
        p1 = glm::vec3(sideSign * midW, midY + endOffset, 0.0f);
        p2 = glm::vec3(sideSign * (body.prop.hipWidth * 0.5f +
                                   fit.easeAllowance + depth),
                       bottomY + 0.03f, 0.0f);
        hasMiddle = true;
    } else if (path == 2) {  // sleeve seam
        const glm::vec3 shoulder = body.shoulder[sIdx];
        const glm::vec3 elbow = body.elbow[sIdx];
        const glm::vec3 wrist = body.wrist[sIdx];
        p0 = shoulder + glm::vec3(sideSign * 0.025f, startOffset, 0.012f +
                                  surfaceOffset);
        p1 = 0.5f * (elbow + wrist) +
             glm::vec3(sideSign * 0.010f, endOffset, 0.012f + surfaceOffset);
        (void)elbow;
    } else if (path == 3 || path == 4) {  // trouser inseam/outseam
        const float scale = path == 3 ? -0.55f : 0.92f;
        const float offset = path == 3 ? -0.035f : 0.045f;
        p0 = glm::vec3(body.hip[sIdx].x + sideSign * (offset + startOffset),
                       body.hip[sIdx].y - 0.03f, 0.0f);
        p1 = glm::vec3(body.knee[sIdx].x + sideSign * (offset * scale + 0.045f),
                       body.knee[sIdx].y + endOffset,
                       0.0f);
        p2 = glm::vec3(body.ankle[sIdx].x + sideSign * (offset * 0.75f + 0.035f),
                       body.ankle[sIdx].y, 0.0f);
        hasMiddle = true;
    } else if (path == 5) {  // waistband seam
        const float halfX = body.prop.waistWidth * 0.5f + fit.waistHipAllowance +
                            fit.easeAllowance * 0.5f + surfaceOffset;
        const float halfZ = body.prop.waistDepth * 0.5f + fit.waistHipAllowance +
                            fit.easeAllowance * 0.5f + surfaceOffset;
        const float y = body.waistY() - 0.015f + startOffset;
        p0 = glm::vec3(-halfX * 0.82f, y, halfZ * 0.88f);
        p1 = glm::vec3(0.0f, y, halfZ);
        p2 = glm::vec3(halfX * 0.82f, y, halfZ * 0.88f);
        hasMiddle = true;
    } else if (path == 6) {  // front panel/placket seam
        const float z = (parent && parent->valid && parent->halfDepth > 0.0f
                             ? parent->halfDepth
                             : body.prop.chestDepth * 0.5f) +
                        fit.chestClearance + fit.fabricThickness +
                        surfaceOffset;
        p0 = glm::vec3(0.0f, topY - 0.045f + startOffset, z);
        p1 = glm::vec3(0.0f, bottomY + 0.045f + endOffset, z + 0.012f);
    } else if (path == 8) {  // footwear upper stitch / seam
        const float baseY = std::max(0.0f, body.ankle[sIdx].y - 0.08f);
        const float footLen = body.footLength[sIdx];
        p0 = glm::vec3(body.ankle[sIdx].x + sideSign * 0.050f,
                       baseY + 0.062f + startOffset,
                       body.ankle[sIdx].z + footLen * 0.30f);
        p1 = glm::vec3(body.ankle[sIdx].x + sideSign * 0.054f,
                       baseY + 0.052f + endOffset,
                       body.ankle[sIdx].z - footLen * 0.10f);
    } else {  // decorative diagonal stitch
        const float z = body.prop.chestDepth * 0.5f + fit.chestClearance +
                        fit.fabricThickness + surfaceOffset;
        p0 = glm::vec3(sideSign * 0.035f, body.chestY() + 0.10f + startOffset,
                       z);
        p1 = glm::vec3(sideSign * 0.11f, body.chestY() - 0.06f + endOffset,
                       z + 0.01f);
    }
    if (style == 0) {
        std::vector<glm::vec3> positions{p0, p1};
        if (hasMiddle) positions.push_back(p2);
        std::vector<glm::vec2> radii(positions.size(),
                                     glm::vec2(width * 0.5f, depth * 0.5f));
        addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                     2.0f, 0.75f, ctx.style, group,
                     regionForAttachment(comp.attachmentRegion),
                     CharacterBoneId::Chest);
    } else {
        // Topstitch line: compact dashes, never a per-fibre SDF chain.
        const glm::vec3 start = p0;
        const glm::vec3 end = hasMiddle ? p2 : p1;
        const glm::vec3 dir = end - start;
        const float len = glm::length(dir);
        if (len > 1.0e-4f) {
            const glm::vec3 unit = dir / len;
            const glm::quat rot = quatAlignY(unit);
            const float dashRadius = std::max(0.0012f, width * 0.42f);
            const float dashHalf = std::min(stitchLength * 0.5f,
                                            len / (2.0f * dashCount) * 0.8f);
            for (int i = 0; i < dashCount; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) /
                                static_cast<float>(dashCount);
                addTaperedCapsule(result.additive, start + dir * t, dashRadius,
                                  dashRadius, std::max(0.0015f, dashHalf), rot,
                                  ctx.style, group,
                                  regionForAttachment(comp.attachmentRegion),
                                  CharacterBoneId::Chest);
            }
        }
    }
    result.anchor.valid = true;
    result.anchor.center = hasMiddle ? p1 : 0.5f * (p0 + p1);
    result.anchor.halfWidth = width;
    result.anchor.halfDepth = depth;
    result.anchor.radius = 0.02f;
    return result;
}

ComponentResult buildPanel(const BuildContext& ctx,
                           const GarmentComponent& comp, int side,
                           uint32_t group, const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const int style = std::clamp(
        static_cast<int>(std::llround(comp.parameter("style", 0.0f))), 0, 8);
    const int face = static_cast<int>(std::llround(comp.parameter("face", 0.0f)));
    const float faceSign = face == 0 ? 1.0f : -1.0f;
    const float width = std::clamp(comp.parameter("width", 0.16f), 0.025f, 0.38f);
    const float height = std::clamp(comp.parameter("height", 0.14f), 0.025f, 0.42f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.006f),
                                       0.002f, 0.025f);
    const float offsetX = comp.parameter("offsetX", 0.0f);
    const float offsetY = comp.parameter("offsetY", 0.06f);
    const float corner = std::clamp(comp.parameter("cornerRadius", 0.14f),
                                    0.02f, 0.5f);
    const float curve = comp.parameter("curve", 0.08f);
    const int sIdx = side < 0 ? 0 : side;
    const float sideSign = sIdx == 0 ? 1.0f : -1.0f;
    const CharacterRegion region = regionForAttachment(comp.attachmentRegion);
    const CharacterBoneId bone = CharacterBoneId::Chest;
    glm::vec3 center(0.0f);
    glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
    if (style == 6 || comp.attachmentRegion == "elbow" ||
        comp.attachmentRegion == "forearm") {  // elbow / sleeve reinforcement
        const glm::vec3 elbow = body.elbow[sIdx];
        center = elbow + glm::vec3(sideSign * (0.042f + fit.forearmClearance +
                                              thickness * 0.5f),
                                   offsetY, 0.0f);
        rot = glm::normalize(quatFromEulerDeg(glm::vec3(0.0f, 0.0f,
            sideSign * 90.0f)));
    } else if (style == 4 || style == 5 || comp.attachmentRegion == "thigh" ||
               comp.attachmentRegion == "knee" ||
               comp.attachmentRegion == "calf" ||
               comp.attachmentRegion == "legs") {  // trouser/leg panel
        const glm::vec3 knee = body.knee[sIdx];
        const float limbScale =
            std::clamp(body.muscleVolume[sIdx], 0.8f, 1.3f);
        const float legR = 0.070f * 1.02f * limbScale +
                           fit.kneeClearance + fit.easeAllowance * 0.25f +
                           (fit.volume - 1.0f) * 0.070f * 0.35f +
                           thickness;
        // Front/back leg panels are centred on the leg axis and sit on the
        // local knee surface; side panels sit at the lateral face.
        if (face == 2) {
            center = glm::vec3(knee.x + sideSign * (legR + thickness * 0.5f),
                               knee.y + offsetY, offsetX);
        } else {
            center = glm::vec3(knee.x + (comp.mirrored ? sideSign * offsetX
                                                       : offsetX),
                               knee.y + offsetY,
                               faceSign * (legR + thickness * 0.55f));
        }
    } else if (style == 7 || style == 8 || comp.attachmentRegion == "foot") {
        const float footLen = body.footLength[sIdx];
        center = glm::vec3(body.ankle[sIdx].x + sideSign * 0.045f,
                           std::max(0.02f, body.ankle[sIdx].y - 0.05f) + offsetY,
                           body.ankle[sIdx].z + footLen * 0.04f);
        rot = glm::normalize(quatFromEulerDeg(glm::vec3(0.0f, 0.0f,
            sideSign * 90.0f)));
    } else if (parent && parent->valid) {  // torso/back/shoulder panels
        const float topY = parent->topY;
        const float bottomY = parent->bottomY;
        const float span = std::max(0.05f, topY - bottomY);
        const float y = topY - offsetY - height * 0.5f;
        const float t = clamp01((y - bottomY) / span);
        const float halfDepth = parent->shell
            ? lerp(parent->hemHalfDepth, parent->topHalfDepth, t)
            : parent->halfDepth;
        float x = offsetX;
        if (comp.mirrored) x = sideSign * std::max(0.025f, std::abs(offsetX));
        center = glm::vec3(x, y, faceSign * (halfDepth + thickness * 0.55f +
                                             0.001f));
        if (faceSign < 0.0f)
            rot = glm::normalize(glm::angleAxis(kPi, glm::vec3(0.0f, 1.0f, 0.0f)));
    } else {
        center = glm::vec3(offsetX, body.chest.y - offsetY,
                           faceSign * (body.prop.chestDepth * 0.5f +
                                       fit.chestClearance +
                                       fit.fabricThickness + thickness * 0.55f));
        if (faceSign < 0.0f)
            rot = glm::normalize(glm::angleAxis(kPi, glm::vec3(0.0f, 1.0f, 0.0f)));
    }
    const glm::quat finalRot = rot;
    if (style == 0 || style == 1 || style == 2 || style == 4) {
        addCurvedPlate(result.additive, center,
                       glm::vec3(width * 0.5f, height * 0.5f,
                                 thickness * 0.5f + 0.001f),
                       std::min(width, height) * corner * 0.25f,
                       glm::vec2(curve, curve * 0.6f), finalRot, 2.6f, 0.88f,
                       ctx.style, group, region, bone);
    } else {
        addRoundedBox(result.additive, center,
                      glm::vec3(width * 0.5f, height * 0.5f, thickness * 0.5f),
                      std::min(width, height) * corner * 0.25f, finalRot,
                      ctx.style, group, region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = thickness * 0.5f;
    result.anchor.radius = std::max(result.anchor.halfWidth,
                                    result.anchor.halfDepth);
    return result;
}

ComponentResult buildFoldPleat(const BuildContext& ctx,
                               const GarmentComponent& comp, int side,
                               uint32_t group, const Anchor* parent,
                               bool pleat) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const int count = std::clamp(
        static_cast<int>(std::llround(comp.parameter(
            "count", pleat ? 2.0f : 3.0f))),
        1, pleat ? 6 : 5);
    const float depth = std::clamp(comp.parameter("depth", 0.010f), 0.002f,
                                   0.030f);
    const float width = std::clamp(comp.parameter("width", 0.018f), 0.006f,
                                   0.062f);
    const float length = std::clamp(comp.parameter("length", 0.24f), 0.04f,
                                    0.55f);
    const float orientationDeg = comp.parameter("orientationDeg", 0.0f);
    const float offsetX = comp.parameter("offsetX", 0.0f);
    const float offsetY = comp.parameter("offsetY", 0.0f);
    const float spacing = std::clamp(comp.parameter("spacing", 0.055f), 0.015f,
                                     0.14f);
    const int face = static_cast<int>(std::llround(comp.parameter("face", 0.0f)));
    const float faceSign = face == 0 ? 1.0f : -1.0f;
    const int sIdx = side < 0 ? 0 : side;
    const float sideSign = sIdx == 0 ? 1.0f : -1.0f;
    const CharacterRegion region = regionForAttachment(comp.attachmentRegion);
    const CharacterBoneId bone = (comp.attachmentRegion == "knee" ||
                                  comp.attachmentRegion == "thigh")
        ? CharacterBoneId::LeftKnee : CharacterBoneId::Chest;
    const bool lower = comp.attachmentRegion == "knee" ||
                       comp.attachmentRegion == "thigh" ||
                       comp.attachmentRegion == "calf" ||
                       comp.attachmentRegion == "waist";
    float baseY = body.chest.y - length * 0.5f;
    float baseZ = body.prop.chestDepth * 0.5f + fit.chestClearance +
                  fit.fabricThickness + depth * 0.5f;
    float halfWidth = body.prop.chestWidth * 0.5f + fit.easeAllowance;
    glm::vec3 centerOffset(offsetX, 0.0f, 0.0f);
    if (parent && parent->valid) {
        baseY = parent->topY - offsetY - length * 0.5f;
        baseZ = (parent->shell ? parent->hemHalfDepth : parent->halfDepth) +
                fit.fabricThickness + depth * 0.5f;
        halfWidth = parent->shell ? parent->hemHalfWidth : parent->halfWidth;
    } else if (lower) {
        const glm::vec3 center = comp.attachmentRegion == "waist"
            ? glm::vec3(0.0f, body.waistY() - offsetY - length * 0.5f, 0.0f)
            : body.knee[sIdx] + glm::vec3(0.0f, offsetY, 0.0f);
        baseY = lower && comp.attachmentRegion != "waist"
            ? center.y - length * 0.45f : center.y;
        baseZ = (comp.attachmentRegion == "waist"
                     ? body.prop.waistDepth * 0.5f + fit.waistHipAllowance +
                           fit.easeAllowance * 0.5f
                     : 0.065f + fit.kneeClearance + fit.fabricThickness) +
                depth * 0.5f;
        halfWidth = comp.attachmentRegion == "waist"
            ? body.prop.waistWidth * 0.5f + fit.waistHipAllowance
            : 0.052f;
        centerOffset.x += sideSign * (comp.attachmentRegion == "waist"
                                          ? 0.0f : 0.042f);
    }
    const glm::vec3 baseCenter = glm::vec3(0.0f, baseY, faceSign * baseZ) +
                                 centerOffset;
    const glm::quat rot = quatFromEulerDeg(glm::vec3(0.0f, 0.0f,
                                                     orientationDeg));
    for (int i = 0; i < count; ++i) {
        const float x = (static_cast<float>(i) -
                         static_cast<float>(count - 1) * 0.5f) * spacing;
        const glm::vec3 pos = baseCenter + glm::vec3(x, 0.0f,
                                                     faceSign * ((i % 2 == 0)
                                                                     ? 0.0f
                                                                     : -depth * 0.15f));
        addCurvedPlate(result.additive, pos,
                       glm::vec3(width * 0.5f, length * 0.5f, depth * 0.45f),
                       0.003f, glm::vec2(0.25f, 0.06f), rot, 2.4f, 0.80f,
                       ctx.style, group, region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = baseCenter;
    result.anchor.halfWidth = halfWidth;
    result.anchor.halfDepth = depth;
    result.anchor.radius = std::max(halfWidth, depth);
    return result;
}

ComponentResult buildDrawstring(const BuildContext& ctx,
                                const GarmentComponent& comp, uint32_t group,
                                const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const float length = std::clamp(comp.parameter("length", 0.20f), 0.05f,
                                    0.36f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.004f),
                                       0.0015f, 0.010f);
    const float separation = std::clamp(comp.parameter("separation", 0.070f),
                                        0.02f, 0.14f);
    const float agletLength = std::clamp(comp.parameter("agletLength", 0.022f),
                                         0.006f, 0.06f);
    const float topY = parent && parent->valid
        ? parent->bottomY - 0.005f
        : body.neck.y - 0.045f;
    const float frontZ = parent && parent->valid
        ? parent->center.z + parent->halfDepth + 0.012f
        : body.prop.chestDepth * 0.5f + fit.chestClearance +
              fit.fabricThickness + 0.012f;
    const CharacterRegion region = CharacterRegion::Neck;
    const CharacterBoneId bone = CharacterBoneId::Neck;
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        const float x = sgn * separation * 0.5f;
        std::vector<glm::vec3> pts;
        std::vector<glm::vec2> radii;
        for (int i = 0; i <= 2; ++i) {
            const float t = static_cast<float>(i) / 2.0f;
            pts.emplace_back(x + sgn * 0.006f * t,
                             topY - length * t,
                             frontZ + 0.003f * std::sin(t * kPi));
            radii.emplace_back(thickness * 0.5f, thickness * 0.5f);
        }
        addSweptTube(result.additive, pts, radii, glm::vec3(0.0f, 0.0f, 1.0f),
                     2.0f, 0.9f, ctx.style, group, region, bone);
        if (agletLength > 0.006f) {
            addRoundedBox(result.additive,
                          glm::vec3(x + sgn * 0.006f,
                                    topY - length - agletLength * 0.35f,
                                    frontZ),
                          glm::vec3(thickness * 0.55f, agletLength * 0.5f,
                                    thickness * 0.55f),
                          0.002f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style,
                          group, region, bone);
        }
        if (comp.parameter("eyelets", 1.0f) > 0.5f) {
            addEllipsoid(result.additive,
                         glm::vec3(x, topY + 0.006f, frontZ - 0.001f),
                         glm::vec3(thickness * 1.5f, thickness * 1.5f, 0.002f),
                         glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                         region, bone);
        }
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, topY - length * 0.5f, frontZ);
    result.anchor.halfWidth = separation * 0.5f;
    result.anchor.halfDepth = thickness;
    result.anchor.radius = separation * 0.5f;
    return result;
}

ComponentResult buildBeltLoop(const BuildContext& ctx,
                              const GarmentComponent& comp, uint32_t group,
                              const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const int count = std::clamp(
        static_cast<int>(std::llround(comp.parameter("count", 5.0f))), 3, 7);
    const float width = std::clamp(comp.parameter("width", 0.013f), 0.006f,
                                   0.026f);
    const float height = std::clamp(comp.parameter("height", 0.046f), 0.025f,
                                    0.080f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.0040f),
                                       0.0015f, 0.009f);
    const float offsetY = comp.parameter("offsetY", 0.0f);
    const float halfX = parent && parent->valid && parent->shell
        ? parent->halfWidth : body.prop.waistWidth * 0.5f +
              fit.waistHipAllowance + fit.easeAllowance * 0.5f;
    const float halfZ = parent && parent->valid && parent->shell
        ? parent->halfDepth : body.prop.waistDepth * 0.5f +
              fit.waistHipAllowance + fit.easeAllowance * 0.5f;
    const float y = body.waistY() - 0.012f + offsetY;
    const float radial = thickness * 0.5f + 0.0015f;
    for (int i = 0; i < count; ++i) {
        const float angle = -0.95f +
            (kPi * 2.0f - 1.9f) * static_cast<float>(i) /
                static_cast<float>(std::max(1, count - 1));
        const float x = std::sin(angle) * (halfX + radial);
        const float z = std::cos(angle) * (halfZ + radial);
        const glm::quat rot = glm::angleAxis(-angle, glm::vec3(0.0f, 1.0f, 0.0f));
        addRoundedBox(result.additive, glm::vec3(x, y, z),
                      glm::vec3(thickness * 0.5f, height * 0.5f, width * 0.5f),
                      0.002f, rot, ctx.style, group, CharacterRegion::Abdomen,
                      CharacterBoneId::Pelvis);
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, y, halfZ);
    result.anchor.halfWidth = halfX;
    result.anchor.halfDepth = halfZ;
    result.anchor.radius = std::max(halfX, halfZ);
    return result;
}

ComponentResult buildLapel(const BuildContext& ctx,
                           const GarmentComponent& comp, uint32_t group,
                           const Anchor* parent) {
    ComponentResult result;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    const int style = std::clamp(
        static_cast<int>(std::llround(comp.parameter("style", 0.0f))), 0, 2);
    const float height = std::clamp(comp.parameter("height", 0.16f), 0.06f,
                                    0.30f);
    const float width = std::clamp(comp.parameter("width", 0.060f), 0.03f,
                                   0.14f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.006f),
                                       0.002f, 0.02f);
    const float spread = comp.parameter("spread", 18.0f);
    const float openingWidth = comp.parameter("openingWidth", 0.0f);
    const float topY = parent && parent->valid
        ? parent->topY - 0.035f
        : body.shoulderY() - 0.04f;
    const float frontZ = parent && parent->valid
        ? parent->center.z + parent->halfDepth + thickness + 0.006f
        : body.prop.chestDepth * 0.5f + fit.chestClearance +
              fit.fabricThickness + thickness + 0.006f;
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        const float x = sgn * (0.040f + openingWidth * 0.25f +
                               width * 0.15f);
        const glm::vec3 center(x, topY - height * 0.5f, frontZ);
        if (style == 2) {
            const glm::quat rot = quatFromEulerDeg(
                glm::vec3(14.0f, sgn * 8.0f, sgn * -12.0f));
            addCurvedPlate(result.additive, center,
                           glm::vec3(width * 0.5f, height * 0.5f,
                                     thickness * 0.5f + 0.001f),
                           0.004f, glm::vec2(0.10f, 0.08f), rot, 2.8f, 0.9f,
                           ctx.style, group, CharacterRegion::Neck,
                           CharacterBoneId::Chest);
        } else {
            const glm::quat rot = quatFromEulerDeg(
                glm::vec3(style == 1 ? 12.0f : 18.0f, sgn * spread,
                          sgn * -18.0f));
            addCurvedPlate(result.additive, center,
                           glm::vec3(width * 0.5f, height * 0.5f,
                                     thickness * 0.5f + 0.001f),
                           0.003f, glm::vec2(0.10f, 0.08f), rot, 2.4f, 0.84f,
                           ctx.style, group, CharacterRegion::Neck,
                           CharacterBoneId::Chest);
            if (comp.parameter("buttons", 0.0f) > 0.5f) {
                addEllipsoid(result.additive,
                             center + glm::vec3(0.0f, -height * 0.35f, 0.008f),
                             glm::vec3(0.006f, 0.006f, 0.003f),
                             glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style,
                             group, CharacterRegion::Neck,
                             CharacterBoneId::Chest);
            }
        }
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(0.0f, topY - height * 0.5f, frontZ);
    result.anchor.halfWidth = width + openingWidth * 0.25f;
    result.anchor.halfDepth = thickness;
    result.anchor.radius = result.anchor.halfWidth;
    return result;
}

struct ShoeMetrics {
    float ankleX = 0.0f;
    float ankleY = 0.0f;
    float ankleZ = 0.0f;
    float length = 0.265f;
    float width = 0.100f;
    float baseY = 0.0f;
    float soleHeight = 0.030f;
    float topBase = 0.030f;
    float upperHeight = 0.085f;
    CharacterRegion region = CharacterRegion::LeftFoot;
    CharacterBoneId bone = CharacterBoneId::LeftAnkle;
};

ShoeMetrics shoeMetricsFor(const BuildContext& ctx,
                           const GarmentComponent& comp, int side) {
    ShoeMetrics m;
    const int s = side < 0 ? 0 : side;
    const BodyRef& body = ctx.body;
    const GarmentFitParameters& fit = ctx.fit;
    m.ankleX = body.ankle[s].x;
    m.ankleY = body.ankle[s].y;
    m.ankleZ = body.ankle[s].z;
    const float footPad = std::max(0.0f, fit.hemClearance) + fit.fabricThickness;
    m.soleHeight = std::max(0.012f,
        comp.parameter("soleHeight", 0.030f) + fit.fabricThickness * 1.5f);
    m.length = std::max(0.12f,
        comp.parameter("length", 0.265f) * (body.footLength[s] / 0.26f) +
            2.0f * footPad);
    m.width = std::max(0.055f,
        comp.parameter("width", 0.100f) * (body.footWidth[s] / 0.10f) +
            2.0f * footPad);
    m.baseY = std::max(0.0f, m.ankleY - 0.08f);
    const float upperScale = comp.hasParameter("upperHeight")
        ? comp.parameter("upperHeight", 1.0f)
        : comp.parameter("heightScale", 1.0f);
    m.upperHeight = 0.085f * std::max(0.55f, upperScale);
    m.topBase = m.baseY + m.soleHeight;
    m.region = s == 0 ? CharacterRegion::LeftFoot : CharacterRegion::RightFoot;
    m.bone = s == 0 ? CharacterBoneId::LeftAnkle
                    : CharacterBoneId::RightAnkle;
    return m;
}

ComponentResult buildShoeTongue(const BuildContext& ctx,
                                const GarmentComponent& comp, int side,
                                uint32_t group) {
    ComponentResult result;
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const float width = std::clamp(comp.parameter("width", m.width * 0.62f),
                                   0.03f, m.width * 0.95f);
    const float length = std::clamp(comp.parameter("length", m.length * 0.36f),
                                    0.04f, m.length * 0.65f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.006f),
                                       0.002f, 0.02f);
    const glm::quat rot = quatFromEulerDeg(glm::vec3(-22.0f, 0.0f, 0.0f));
    const glm::vec3 center(m.ankleX,
                           m.topBase + m.upperHeight * 0.48f +
                               comp.parameter("offsetY", 0.0f),
                           m.ankleZ + m.length * 0.02f);
    addCurvedPlate(result.additive, center,
                   glm::vec3(width * 0.5f, length * 0.5f,
                             thickness * 0.5f + 0.001f),
                   0.003f, glm::vec2(0.10f, 0.18f), rot, 2.6f, 0.86f,
                   ctx.style, group, m.region, m.bone);
    addRoundedBox(result.additive,
                  center + glm::vec3(0.0f, m.upperHeight * 0.22f,
                                     m.length * 0.12f),
                  glm::vec3(width * 0.38f, 0.006f, length * 0.22f),
                  0.003f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  m.region, m.bone);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = length * 0.4f;
    result.anchor.radius = width * 0.5f;
    return result;
}

ComponentResult buildShoeLace(const BuildContext& ctx,
                              const GarmentComponent& comp, int side,
                              uint32_t group) {
    ComponentResult result;
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const int laces = std::clamp(
        static_cast<int>(std::llround(comp.parameter("laceCount", 4.0f))), 2, 6);
    const float width = std::clamp(comp.parameter("width", m.width * 0.62f),
                                   0.03f, m.width * 0.95f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.0026f),
                                       0.0012f, 0.008f);
    const float spacing = std::clamp(comp.parameter("spacing", 0.014f),
                                     0.006f, 0.03f);
    for (int i = 0; i < laces; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(std::max(1, laces - 1));
        const float z = m.ankleZ + m.length * (0.22f - 0.20f * t);
        const float y = m.topBase + m.upperHeight * (0.72f - 0.25f * t) +
                        comp.parameter("offsetY", 0.0f);
        const glm::quat rot = quatFromEulerDeg(
            glm::vec3(0.0f, 0.0f, 90.0f + ((i & 1) ? 12.0f : -12.0f)));
        addTaperedCapsule(result.additive, glm::vec3(m.ankleX, y, z),
                          thickness, thickness, width * 0.46f, rot, ctx.style,
                          group, m.region, m.bone);
        if (i + 1 < laces) {
            const float zNext = m.ankleZ + m.length * (0.22f - 0.20f *
                (static_cast<float>(i + 1) / static_cast<float>(std::max(1, laces - 1))));
            const float yNext = m.topBase + m.upperHeight * (0.72f - 0.25f *
                (static_cast<float>(i + 1) / static_cast<float>(std::max(1, laces - 1))));
            // One diagonal crossing lace per gap, compact and bounded.
            const glm::vec3 a(m.ankleX - width * 0.42f, y, z);
            const glm::vec3 b(m.ankleX + width * 0.42f, yNext, zNext);
            const glm::vec3 mid = 0.5f * (a + b);
            const glm::vec3 dir = b - a;
            const float half = 0.5f * glm::length(dir);
            addTaperedCapsule(result.additive, mid, thickness * 0.8f,
                              thickness * 0.8f, half, quatAlignY(dir),
                              ctx.style, group, m.region, m.bone);
        }
        (void)spacing;
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(m.ankleX,
                                     m.topBase + m.upperHeight * 0.55f,
                                     m.ankleZ + m.length * 0.12f);
    result.anchor.halfWidth = width * 0.5f;
    result.anchor.halfDepth = m.length * 0.18f;
    result.anchor.radius = width * 0.5f;
    return result;
}

ComponentResult buildShoeToeCap(const BuildContext& ctx,
                                const GarmentComponent& comp, int side,
                                uint32_t group) {
    ComponentResult result;
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const float widthScale = std::clamp(comp.parameter("widthScale", 0.92f),
                                        0.5f, 1.2f);
    const float heightScale = std::clamp(comp.parameter("heightScale", 0.62f),
                                         0.25f, 1.2f);
    const float lengthScale = std::clamp(comp.parameter("lengthScale", 0.27f),
                                         0.10f, 0.5f);
    const glm::vec3 center(m.ankleX, m.topBase + m.upperHeight * heightScale * 0.5f,
                           m.ankleZ + m.length * 0.37f);
    addRoundedBox(result.additive, center,
                  glm::vec3(m.width * 0.48f * widthScale,
                            m.upperHeight * heightScale * 0.42f,
                            m.length * 0.5f * lengthScale),
                  std::min(m.width, m.length) * 0.16f,
                  glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  m.region, m.bone);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = m.width * 0.48f * widthScale;
    result.anchor.halfDepth = m.length * 0.5f * lengthScale;
    result.anchor.radius = m.width * 0.5f;
    return result;
}

ComponentResult buildShoeHeel(const BuildContext& ctx,
                              const GarmentComponent& comp, int side,
                              uint32_t group) {
    ComponentResult result;
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const float height = std::clamp(comp.parameter("height", 0.018f), 0.005f,
                                    0.06f);
    const float widthScale = std::clamp(comp.parameter("widthScale", 0.68f),
                                        0.4f, 1.0f);
    const float lengthScale = std::clamp(comp.parameter("lengthScale", 0.24f),
                                         0.12f, 0.45f);
    const glm::vec3 center(m.ankleX,
                           m.baseY + (m.soleHeight + height) * 0.5f,
                           m.ankleZ - m.length * 0.29f);
    addRoundedBox(result.additive, center,
                  glm::vec3(m.width * 0.5f * widthScale,
                            (m.soleHeight + height) * 0.5f,
                            m.length * 0.5f * lengthScale),
                  0.004f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  m.region, m.bone);
    addRoundedBox(result.additive,
                  center + glm::vec3(0.0f, -((m.soleHeight + height) * 0.42f),
                                     0.0f),
                  glm::vec3(m.width * 0.42f * widthScale, 0.0035f,
                            m.length * 0.5f * lengthScale),
                  0.002f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  m.region, m.bone);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = m.width * 0.5f * widthScale;
    result.anchor.halfDepth = m.length * 0.5f * lengthScale;
    result.anchor.radius = m.width * 0.4f;
    return result;
}

ComponentResult buildShoePanel(const BuildContext& ctx,
                               const GarmentComponent& comp, int side,
                               uint32_t group) {
    ComponentResult result;
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const int face = static_cast<int>(std::llround(comp.parameter("face", 0.0f)));
    const int s = side < 0 ? 0 : side;
    const float sideSign = (s == 0 ? 1.0f : -1.0f) * (face == 1 ? -1.0f : 1.0f);
    const float width = std::clamp(comp.parameter("width", m.width * 0.32f),
                                   0.02f, m.width * 0.65f);
    const float height = std::clamp(comp.parameter("height", m.upperHeight * 0.7f),
                                    0.02f, m.upperHeight * 1.2f);
    const float thickness = std::clamp(comp.parameter("thickness", 0.004f),
                                       0.0015f, 0.015f);
    const float offsetZ = comp.parameter("offsetZ", 0.02f);
    const glm::vec3 center(m.ankleX + sideSign * (m.width * 0.43f),
                           m.topBase + m.upperHeight * 0.42f +
                               comp.parameter("offsetY", 0.0f),
                           m.ankleZ + m.length * offsetZ);
    const glm::quat rot = glm::angleAxis(
        glm::radians(-sideSign * 8.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    addRoundedBox(result.additive, center,
                  glm::vec3(thickness * 0.5f, height * 0.5f, width * 0.5f),
                  std::min(width, height) * 0.22f, rot, ctx.style, group,
                  m.region, m.bone);
    result.anchor.valid = true;
    result.anchor.center = center;
    result.anchor.halfWidth = thickness;
    result.anchor.halfDepth = width * 0.5f;
    result.anchor.radius = width * 0.5f;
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
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const float soleHeight = m.soleHeight;
    const float heelHeight = std::max(0.0f, comp.parameter("heelHeight", 0.0f));
    const float heelWidthScale =
        std::max(0.5f, comp.parameter("heelWidthScale", 0.42f));
    const float toeSpring = comp.parameter("toeSpring", 0.0f);
    const float baseY = m.baseY;
    const float ankleZ = m.ankleZ;
    const CharacterRegion region = m.region;
    const CharacterBoneId bone = m.bone;
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    // Sole box is centred on the foot's Z envelope around the ankle joint;
    // using the ankle height here (old wiring) shifted the sole far forward
    // and detached it from the upper and foot.
    addRoundedBox(result.additive,
                  glm::vec3(m.ankleX, baseY + soleHeight * 0.5f,
                            ankleZ + m.length * 0.22f),
                  glm::vec3(m.width * 0.5f, soleHeight * 0.5f,
                            m.length * 0.5f),
                  0.014f, identity, ctx.style, group, region, bone);
    if (heelHeight > 0.004f) {
        addRoundedBox(result.additive,
                      glm::vec3(m.ankleX,
                                baseY + soleHeight + heelHeight * 0.4f,
                                ankleZ - m.length * 0.12f),
                      glm::vec3(m.width * heelWidthScale,
                                heelHeight * 0.4f, m.length * 0.19f),
                      0.008f, identity, ctx.style, group, region, bone);
    }
    if (toeSpring > 0.004f) {
        addRoundedBox(result.additive,
                      glm::vec3(m.ankleX,
                                baseY + soleHeight * 0.75f + toeSpring * 0.4f,
                                ankleZ + m.length * 0.68f),
                      glm::vec3(m.width * 0.44f, soleHeight * 0.42f,
                                m.length * 0.14f),
                      0.010f, identity, ctx.style, group, region, bone);
    }
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(m.ankleX, baseY + soleHeight,
                                     ankleZ + m.length * 0.22f);
    result.anchor.halfWidth = m.width * 0.5f;
    result.anchor.halfDepth = m.length * 0.5f;
    result.anchor.radius = 0.0f;
    result.anchor.bottomY = baseY;
    result.anchor.topY = baseY + soleHeight + heelHeight;
    return result;
}

ComponentResult buildShoeUpper(const BuildContext& ctx,
                               const GarmentComponent& comp, int side,
                               uint32_t group) {
    ComponentResult result;
    const ShoeMetrics m = shoeMetricsFor(ctx, comp, side);
    const float topBase = m.topBase;
    const float toeScale = std::max(0.6f, comp.parameter("toeScale", 1.0f));
    const float upperWidthScale =
        std::max(0.6f, comp.parameter("widthScale", 1.0f));
    const CharacterRegion region = m.region;
    const CharacterBoneId bone = m.bone;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> radii;
    const std::array<float, 5> zFractions = {0.0f, 0.25f, 0.50f, 0.78f, 1.0f};
    for (float f : zFractions) {
        const float z = m.ankleZ - m.length * 0.26f + m.length * 1.0f * f;
        float height = 0.088f;
        if (f <= 0.25f) height = 0.088f;
        else if (f <= 0.5f) height = 0.075f;
        else if (f <= 0.78f) height = 0.060f;
        else height = 0.044f;
        height *= (m.upperHeight / 0.085f) * (f > 0.75f ? toeScale : 1.0f);
        const float halfWidth = m.width *
            (f < 0.2f ? 0.42f : (f > 0.8f ? 0.39f : 0.46f)) * upperWidthScale;
        positions.emplace_back(m.ankleX, topBase + height * 0.45f, z);
        radii.emplace_back(halfWidth, height * 0.5f);
    }
    addSweptTube(result.additive, positions, radii, glm::vec3(0.0f, 1.0f, 0.0f),
                 2.4f, 0.45f, ctx.style, group, region, bone);
    // Lower foot welt: fills the side gap between the curved upper walls
    // and the sole slab so the foot cannot show between upper and sole.
    addRoundedBox(result.additive,
                  glm::vec3(m.ankleX, topBase + 0.002f,
                            m.ankleZ + m.length * 0.05f),
                  glm::vec3(m.width * 0.49f * upperWidthScale, 0.020f,
                            m.length * 0.46f),
                  0.010f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group,
                  region, bone);
    // Inner foot cavity follows the outer upper profile with a uniform wall
    // thickness, so low toe/instep sections are not cut through (a fixed
    // ellipsoid taller than the toe exposed the foot skin).
    {
        std::vector<glm::vec3> innerPositions;
        std::vector<glm::vec2> innerRadii;
        const float thickness = ctx.fit.fabricThickness;
        for (size_t i = 0; i < positions.size(); ++i) {
            const float innerX = std::max(
                0.006f, radii[i].x - thickness * 1.25f - 0.0015f);
            const float innerY = std::max(
                0.006f, radii[i].y - thickness * 1.25f - 0.0015f);
            innerPositions.push_back(positions[i]);
            innerRadii.emplace_back(innerX, innerY);
        }
        addSweptTube(result.subtractive, innerPositions, innerRadii,
                     glm::vec3(0.0f, 1.0f, 0.0f), 2.4f, 0.45f, ctx.style,
                     group, region, bone, true,
                     std::clamp(thickness * 0.22f, 0.0002f, 0.001f));
    }
    // Ankle opening cut at the heel/top so the foot/ankle can enter.
    addEllipsoid(result.subtractive,
                 glm::vec3(m.ankleX, topBase + 0.068f,
                           m.ankleZ - m.length * 0.14f),
                 glm::vec3(m.width * 0.29f, 0.048f, m.length * 0.17f),
                 glm::quat(1.0f, 0.0f, 0.0f, 0.0f), ctx.style, group, region,
                 bone, true,
                 std::clamp(ctx.fit.fabricThickness * 0.22f, 0.0002f,
                            0.001f));
    result.anchor.valid = true;
    result.anchor.center = glm::vec3(m.ankleX, topBase + 0.02f,
                                     m.ankleZ + m.length * 0.05f);
    result.anchor.halfWidth = m.width * 0.42f;
    result.anchor.halfDepth = m.length * 0.42f;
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
    const float outerR = 0.066f + fit.calfClearance + thickness;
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
    // Inner cavity follows the same taper and extends above the shaft top to
    // open the boot while keeping a uniform fabric wall around the calf.
    std::vector<glm::vec3> innerPositions;
    std::vector<glm::vec2> innerRadii;
    for (int i = 0; i <= 5; ++i) {
        const float t = static_cast<float>(i) / 5.0f;
        const float y = lerp(bottomY, topY + 0.03f, t);
        const float outerT = std::min(1.0f, t * 1.2f);
        const float outer = lerp(outerR * 1.02f, outerR * 0.95f, outerT);
        const float inner = std::max(
            0.012f, outer - thickness * 1.25f - 0.0025f);
        innerPositions.emplace_back(ankleX, y, 0.0f);
        innerRadii.emplace_back(inner, inner * 1.03f);
    }
    addSweptTube(result.subtractive, innerPositions, innerRadii,
                 glm::vec3(0.0f, 0.0f, 1.0f), 2.0f, 0.35f, ctx.style, group,
                 region, bone, true,
                 std::clamp(thickness * 0.22f, 0.0002f, 0.001f));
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
            if (comp.parameter("fringe", 0.0f) > 0.5f) {
                const int tassels = std::clamp(static_cast<int>(std::llround(
                    comp.parameter("fringeCount", 3.0f))), 1, 4);
                const float fringeLen = std::clamp(
                    comp.parameter("fringeLength", 0.035f), 0.01f, 0.08f);
                const float yEnd = y - 0.01f - tailLength;
                for (int fi = 0; fi < tassels; ++fi) {
                    const float fx = s * 0.040f + (static_cast<float>(fi) -
                        static_cast<float>(tassels - 1) * 0.5f) *
                        (tailWidth / static_cast<float>(tassels + 1));
                    addTaperedCapsule(result.additive,
                                      glm::vec3(fx, yEnd - fringeLen * 0.5f,
                                                frontZ + 0.006f * s),
                                      thickness * 0.28f, thickness * 0.18f,
                                      fringeLen * 0.5f,
                                      glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                      ctx.style, group,
                                      CharacterRegion::Thorax,
                                      CharacterBoneId::Chest);
                }
            }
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
        case GarmentComponentType::Seam:
        case GarmentComponentType::Panel:
        case GarmentComponentType::Fold:
        case GarmentComponentType::Pleat:
        case GarmentComponentType::Lapel:
            bindings = {make(CharacterBoneId::Chest, 0.60f),
                        make(CharacterBoneId::Spine, 0.40f)};
            break;
        case GarmentComponentType::Drawstring:
            bindings = {make(CharacterBoneId::Neck, 0.60f),
                        make(CharacterBoneId::Chest, 0.40f)};
            break;
        case GarmentComponentType::BeltLoop:
            bindings = {make(CharacterBoneId::Pelvis, 0.65f),
                        make(CharacterBoneId::Spine, 0.35f)};
            break;
        case GarmentComponentType::ShoeTongue:
        case GarmentComponentType::ShoeLace:
        case GarmentComponentType::ShoeToeCap:
        case GarmentComponentType::ShoeHeel:
        case GarmentComponentType::ShoePanel:
            bindings = {
                make(left ? CharacterBoneId::LeftAnkle
                          : CharacterBoneId::RightAnkle,
                     0.70f),
                make(left ? CharacterBoneId::LeftTarsals
                          : CharacterBoneId::RightTarsals,
                     0.30f)};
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

GarmentDefinition filterDefinitionForDetailLod(
    const GarmentDefinition& source, GarmentDetailLod lod) {
    if (lod == GarmentDetailLod::Close) return source;
    GarmentDefinition def = source;
    std::vector<GarmentComponent> kept;
    kept.reserve(def.components.size());
    for (GarmentComponent c : def.components) {
        if (lod == GarmentDetailLod::Normal) {
            if (c.type == GarmentComponentType::ButtonRow)
                c.setParameter("buttonholes", 0.0f);
            else if (c.type == GarmentComponentType::Zipper)
                c.setParameter("teeth", 0.0f);
            else if (c.type == GarmentComponentType::Drawstring)
                c.setParameter("eyelets", 0.0f);
            else if (c.type == GarmentComponentType::Seam &&
                     c.parameter("style", 0.0f) > 0.5f) {
                c.setParameter("dashes", std::min(
                    4.0f, c.parameter("dashes", 6.0f)));
            } else if (c.type == GarmentComponentType::ShoeLace) {
                c.setParameter("laceCount", std::min(
                    4.0f, c.parameter("laceCount", 4.0f)));
            }
        } else {  // Distant: retain major construction, simplify/remove micro detail
            if (c.type == GarmentComponentType::Seam &&
                c.parameter("style", 0.0f) > 0.5f)
                continue;  // pure topstitch lines are sub-pixel at distance
            if (c.type == GarmentComponentType::BeltLoop)
                continue;
            if (c.type == GarmentComponentType::ButtonRow) {
                c.setParameter("buttonholes", 0.0f);
                c.setParameter("rows", 1.0f);
                if (c.parameter("count", 0.0f) > 0.0f)
                    c.setParameter("count", std::min(
                        4.0f, c.parameter("count", 4.0f)));
            } else if (c.type == GarmentComponentType::Zipper) {
                c.setParameter("teeth", 0.0f);
                c.setParameter("style", 0.0f);
            } else if (c.type == GarmentComponentType::PocketPatch) {
                c.setParameter("flapButton", 0.0f);
                c.setParameter("topStitch", 0.0f);
            } else if (c.type == GarmentComponentType::Drawstring) {
                c.setParameter("eyelets", 0.0f);
                c.setParameter("agletLength", 0.006f);
            } else if (c.type == GarmentComponentType::ShoeLace) {
                c.setParameter("laceCount", std::min(
                    2.0f, c.parameter("laceCount", 4.0f)));
            } else if (c.type == GarmentComponentType::Fold ||
                       c.type == GarmentComponentType::Pleat) {
                c.setParameter("count", std::min(
                    2.0f, c.parameter("count", 2.0f)));
            } else if (c.type == GarmentComponentType::Cuff ||
                       c.type == GarmentComponentType::Hem ||
                       c.type == GarmentComponentType::Waistband) {
                if (c.parameter("style", 0.0f) >= 2.5f)
                    c.setParameter("style", 0.0f);
            }
        }
        kept.push_back(std::move(c));
    }
    def.components = std::move(kept);
    return def;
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
    return buildAtDetailLod(definition, measurements, fit,
                            GarmentDetailLod::Close, error);
}

GarmentGeometryTemplate GarmentGeometryBuilder::buildAtDetailLod(
    const GarmentDefinition& sourceDefinition,
    const GarmentBodyMeasurements& measurements,
    const GarmentFitParameters& fit, GarmentDetailLod lod,
    std::string* error) {
    GarmentGeometryTemplate out;
    if (!validateDefinition(sourceDefinition, error)) return out;
    const GarmentDefinition filtered = filterDefinitionForDetailLod(
        sourceDefinition, lod);
    const GarmentDefinition& definition = filtered;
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
                case GarmentComponentType::Seam:
                    result = buildSeam(ctx, component, side, group,
                                       componentParentAnchor);
                    break;
                case GarmentComponentType::Panel:
                    result = buildPanel(ctx, component, side, group,
                                        componentParentAnchor);
                    break;
                case GarmentComponentType::Fold:
                    result = buildFoldPleat(ctx, component, side, group,
                                            componentParentAnchor, false);
                    break;
                case GarmentComponentType::Pleat:
                    result = buildFoldPleat(ctx, component, side, group,
                                            componentParentAnchor, true);
                    break;
                case GarmentComponentType::Drawstring:
                    result = buildDrawstring(ctx, component, group,
                                             componentParentAnchor);
                    break;
                case GarmentComponentType::BeltLoop:
                    result = buildBeltLoop(ctx, component, group,
                                           componentParentAnchor);
                    break;
                case GarmentComponentType::Lapel:
                    result = buildLapel(ctx, component, group,
                                        componentParentAnchor);
                    break;
                case GarmentComponentType::ShoeTongue:
                    result = buildShoeTongue(ctx, component,
                                             side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ShoeLace:
                    result = buildShoeLace(ctx, component,
                                           side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ShoeToeCap:
                    result = buildShoeToeCap(ctx, component,
                                             side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ShoeHeel:
                    result = buildShoeHeel(ctx, component,
                                           side < 0 ? 0 : side, group);
                    break;
                case GarmentComponentType::ShoePanel:
                    result = buildShoePanel(ctx, component,
                                            side < 0 ? 0 : side, group);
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
