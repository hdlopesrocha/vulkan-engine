#include "src/core/character/CharacterThoracicCageLandmarks.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"

namespace {

constexpr float kPi = glm::pi<float>();

const std::array<float, 23> kBodyW = {
    0.019f, 0.020f, 0.021f, 0.022f, 0.023f, 0.025f,
    0.026f, 0.027f, 0.028f, 0.029f, 0.030f, 0.031f,
    0.032f, 0.033f, 0.034f, 0.035f, 0.036f, 0.037f,
    0.039f, 0.041f, 0.043f, 0.045f, 0.047f};
const std::array<float, 23> kBodyD = {
    0.014f, 0.014f, 0.015f, 0.015f, 0.016f, 0.017f,
    0.018f, 0.019f, 0.020f, 0.021f, 0.022f, 0.023f,
    0.024f, 0.025f, 0.026f, 0.027f, 0.028f, 0.029f,
    0.030f, 0.031f, 0.032f, 0.034f, 0.036f};
const std::array<float, 23> kBodyH = {
    0.0155f, 0.0160f, 0.0165f, 0.0165f, 0.0165f, 0.0160f,
    0.0210f, 0.0215f, 0.0220f, 0.0220f, 0.0225f, 0.0225f,
    0.0230f, 0.0230f, 0.0235f, 0.0235f, 0.0240f, 0.0240f,
    0.0215f, 0.0220f, 0.0225f, 0.0225f, 0.0230f};

const std::array<float, 12> kLateralProfile = {
    0.58f, 0.69f, 0.78f, 0.85f, 0.90f, 0.94f,
    0.96f, 0.95f, 0.91f, 0.85f, 0.71f, 0.55f};
const std::array<float, 12> kDropProfile = {
    0.005f, 0.010f, 0.016f, 0.022f, 0.028f, 0.034f,
    0.040f, 0.045f, 0.046f, 0.043f, 0.034f, 0.024f};
const std::array<float, 12> kRibHeight = {
    0.0060f, 0.0052f, 0.0049f, 0.0048f, 0.0049f, 0.0051f,
    0.0053f, 0.0052f, 0.0050f, 0.0047f, 0.0040f, 0.0036f};
const std::array<float, 12> kRibThickness = {
    0.0024f, 0.0021f, 0.0021f, 0.0022f, 0.0022f, 0.0022f,
    0.0022f, 0.0021f, 0.0020f, 0.0019f, 0.0017f, 0.0015f};
const std::array<float, 7> kTrueJunctionX = {
    0.040f, 0.050f, 0.060f, 0.068f, 0.076f, 0.083f, 0.088f};
const std::array<float, 3> kFalseJunctionX = {0.086f, 0.076f, 0.065f};
const std::array<float, 2> kFloatingJunctionX = {0.072f, 0.060f};

glm::vec3 sampleCubic(const std::array<glm::vec3, 4>& p, float t) {
    const float u = 1.0f - t;
    return u * u * u * p[0] + 3.0f * u * u * t * p[1] +
           3.0f * u * t * t * p[2] + t * t * t * p[3];
}

glm::vec3 sampleCatmullRom(const std::array<glm::vec3, 6>& p, float t) {
    const float f = std::clamp(t, 0.0f, 1.0f) *
                    static_cast<float>(p.size() - 1u);
    const int i = std::min(static_cast<int>(p.size()) - 2,
                           std::max(0, static_cast<int>(std::floor(f))));
    const float u = f - static_cast<float>(i);
    const glm::vec3& p0 = p[static_cast<size_t>(std::max(0, i - 1))];
    const glm::vec3& p1 = p[static_cast<size_t>(i)];
    const glm::vec3& p2 = p[static_cast<size_t>(i + 1)];
    const glm::vec3& p3 = p[static_cast<size_t>(std::min(
        static_cast<int>(p.size()) - 1, i + 2))];
    const float u2 = u * u;
    const float u3 = u2 * u;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * u +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u3);
}

struct Frame {
    glm::vec3 center{0.0f};
    glm::vec3 x{1.0f, 0.0f, 0.0f};
    glm::vec3 y{0.0f, 1.0f, 0.0f};
    glm::vec3 z{0.0f, 0.0f, 1.0f};
    glm::quat q{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 local(float lx, float ly, float lz) const {
        return center + x * lx + y * ly + z * lz;
    }
};

Frame makeFrame(const glm::vec3& center, const glm::vec3& upHint) {
    Frame f;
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
    f.q = glm::normalize(glm::quat_cast(glm::mat3(f.x, f.y, f.z)));
    return f;
}

void fillRib(const CharacterThoracicCageLandmarks::Layout& layout,
             int level, bool left,
             const CharacterThoracicCageLandmarks::RibShape* parent,
             CharacterThoracicCageLandmarks::RibShape& out,
             const std::array<glm::mat4, kCharacterBoneCount>& restWorld) {
    using RibShape = CharacterThoracicCageLandmarks::RibShape;
    const int li = level - 1;
    const int sx = left ? 1 : -1;
    out = RibShape{};
    out.level = level;
    out.left = left;
    out.side = sx;
    out.bone = static_cast<CharacterBoneId>(
        (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
              : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
        static_cast<uint32_t>(li));
    const auto& lev = layout.levels[static_cast<size_t>(li)];
    const float base = layout.base;
    const float lenScale = layout.lengthScale;
    const float widthScale = layout.ribWidthScale;
    const float depthScale = layout.depthScale;
    const float sideAsym = 1.0f + static_cast<float>(sx) *
                                      layout.asymmetry * 0.02f;
    const float seedWave = 1.0f + 0.008f * std::sin(
        1.37f * static_cast<float>(level) +
        0.71f * static_cast<float>(layout.variationSeed % 97u));
    const float lateralHalf = 0.5f * layout.thorW *
        kLateralProfile[static_cast<size_t>(li)] *
        (0.96f + 0.04f * layout.ribScale) * sideAsym * seedWave;
    const float drop = kDropProfile[static_cast<size_t>(li)] * lenScale *
                       (0.97f + 0.03f * layout.ribScale) * sideAsym;
    const float ribScale = layout.ribScale;
    out.height = kRibHeight[static_cast<size_t>(li)] * ribScale;
    out.thickness = kRibThickness[static_cast<size_t>(li)] * ribScale;
    out.hasCostalGroove = level >= 3 && level <= 10;
    out.articulatesTransverse = level <= 10;

    const glm::vec3 headRest =
        glm::vec3(restWorld[static_cast<size_t>(out.bone)][3]);
    const glm::vec3 facet = glm::vec3(
        static_cast<float>(sx) * std::abs(lev.facetLeft.x),
        lev.facetLeft.y, lev.facetLeft.z);
    out.headRest = headRest;
    out.facetContact = facet;
    out.headCenter = glm::mix(headRest, facet, 0.55f);
    out.pivot = facet;

    if (level <= 10) {
        const glm::vec3 tpFacet = glm::vec3(
            static_cast<float>(sx) * std::abs(lev.transverseFacetLeft.x),
            lev.transverseFacetLeft.y, lev.transverseFacetLeft.z);
        out.tubercle = glm::mix(tpFacet, headRest, 0.25f) +
            glm::vec3(static_cast<float>(sx) * 0.0010f * base,
                      -0.0015f * base, -0.0010f * base);
    } else {
        out.tubercle = headRest + glm::vec3(
            static_cast<float>(sx) * 0.008f * base, 0.0015f * base,
            -0.004f * base);
    }

    const float yTop = headRest.y;
    const float chestZ = 0.0f; // chest anchor z
    const float frontZ = (level <= 7)
        ? layout.sternumZ - 0.004f * depthScale
        : (level <= 10
               ? layout.sternumZ - (0.014f + 0.0015f *
                                        static_cast<float>(level - 8)) * depthScale
               : std::max(0.030f * base, 0.040f * depthScale));
    float junctionX = 0.0f;
    if (level <= 7)
        junctionX = kTrueJunctionX[static_cast<size_t>(level - 1)] *
                    widthScale * sideAsym;
    else if (level <= 10)
        junctionX = kFalseJunctionX[static_cast<size_t>(level - 8)] *
                    widthScale * sideAsym;
    else
        junctionX = kFloatingJunctionX[static_cast<size_t>(level - 11)] *
                    widthScale * sideAsym;
    junctionX = std::min(junctionX, lateralHalf * 0.92f);
    const float zLateral = chestZ + 0.020f * depthScale;

    out.shaft[0] = out.tubercle;
    out.shaft[1] = glm::vec3(
        static_cast<float>(sx) * 0.44f * lateralHalf,
        yTop - 0.18f * drop,
        headRest.z - 0.014f * depthScale);
    out.shaft[2] = glm::vec3(
        static_cast<float>(sx) * 0.72f * lateralHalf,
        yTop - 0.38f * drop,
        headRest.z + 0.006f * depthScale);
    out.shaft[3] = glm::vec3(
        static_cast<float>(sx) * lateralHalf,
        yTop - 0.58f * drop, zLateral);
    out.shaft[4] = glm::vec3(
        static_cast<float>(sx) * (0.82f * lateralHalf + 0.18f * junctionX),
        yTop - 0.80f * drop,
        frontZ - 0.024f * depthScale);
    out.shaft[5] = glm::vec3(
        static_cast<float>(sx) * junctionX,
        yTop - drop, frontZ);
    out.anteriorEnd = out.shaft[5];
    out.cartilageCount = 0;
    out.parentLevel = 0;

    if (level <= 7) {
        const glm::vec3 start = out.shaft[5];
        const glm::vec3 notch = glm::vec3(
            static_cast<float>(sx) * std::abs(layout.notchLeft[static_cast<size_t>(li)].x),
            layout.notchLeft[static_cast<size_t>(li)].y,
            layout.notchLeft[static_cast<size_t>(li)].z);
        const glm::vec3 mid = 0.5f * (start + notch) +
            glm::vec3(0.0f,
                      (level <= 2 ? 0.0015f : 0.0035f) * base,
                      0.0045f * depthScale);
        out.cartilage[0] = start;
        out.cartilage[1] = start + 0.58f * (mid - start);
        out.cartilage[2] = notch + 0.58f * (mid - notch);
        out.cartilage[3] = notch;
        out.cartilageCount = 4;
    } else if (level <= 10 && parent) {
        const glm::vec3 start = out.shaft[5];
        const glm::vec3 attach =
            CharacterThoracicCageLandmarks::sampleCartilage(*parent, 0.58f);
        const glm::vec3 ctrl = 0.5f * (start + attach) +
            glm::vec3(0.0f, 0.0010f * base, 0.0035f * depthScale);
        // Quadratic Bezier converted exactly to cubic Bezier controls.
        out.cartilage[0] = start;
        out.cartilage[1] = start + (2.0f / 3.0f) * (ctrl - start);
        out.cartilage[2] = attach + (2.0f / 3.0f) * (ctrl - attach);
        out.cartilage[3] = attach;
        out.cartilageCount = 4;
        out.parentLevel = level - 1;
        out.cartilageAttach = attach;
    }
}

}  // namespace

CharacterThoracicCageLandmarks::Layout
CharacterThoracicCageLandmarks::build(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile) {
    Layout layout;
    const auto& restWorld = skeleton.restWorld();
    const auto rest = [&](CharacterBoneId bone) {
        return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
    };
    const SkeletalMorphology& morph = profile.skeletal;
    const float stature = std::clamp(profile.proportions.height, 1.35f, 2.15f);
    const float base = stature / 1.75f;
    const float robust = std::clamp(morph.robusticity, 0.80f, 1.20f);
    const float ribScale = base * std::pow(robust, 0.35f);
    const float lengthScale = base *
        std::clamp(morph.ribcageLengthScale, 0.88f, 1.12f);
    const float thorW = morph.thoracicWidthM(stature);
    const float thorD = morph.thoracicDepthM(stature);
    layout.base = base;
    layout.lengthScale = lengthScale;
    layout.ribScale = ribScale;
    layout.ribWidthScale = thorW / 0.30f;
    layout.thorW = thorW;
    layout.thorD = thorD;
    layout.depthScale = thorD / 0.21f;
    layout.asymmetry = std::clamp(morph.asymmetry, -1.0f, 1.0f);
    layout.variationSeed = morph.variationSeed;

    // Thoracic spine frames matching the Task 05 vertebral builder tables.
    const std::array<CharacterBoneId, 24> column = {
        CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
        CharacterBoneId::Cervical3, CharacterBoneId::Cervical4,
        CharacterBoneId::Cervical5, CharacterBoneId::Cervical6,
        CharacterBoneId::Cervical7, CharacterBoneId::Thoracic1,
        CharacterBoneId::Thoracic2, CharacterBoneId::Thoracic3,
        CharacterBoneId::Thoracic4, CharacterBoneId::Thoracic5,
        CharacterBoneId::Thoracic6, CharacterBoneId::Thoracic7,
        CharacterBoneId::Thoracic8, CharacterBoneId::Thoracic9,
        CharacterBoneId::Thoracic10, CharacterBoneId::Thoracic11,
        CharacterBoneId::Thoracic12, CharacterBoneId::Lumbar1,
        CharacterBoneId::Lumbar2, CharacterBoneId::Lumbar3,
        CharacterBoneId::Lumbar4, CharacterBoneId::Lumbar5};
    std::array<glm::vec3, 24> centers{};
    for (size_t i = 0; i < 24; ++i) centers[i] = rest(column[i]);
    std::array<Frame, 24> frames{};
    for (size_t i = 0; i < 24; ++i) {
        glm::vec3 up;
        if (i == 0) up = centers[0] - centers[1];
        else if (i + 1 == 24) up = centers[i - 1] - centers[i];
        else up = centers[i - 1] - centers[i + 1];
        frames[i] = makeFrame(centers[i], up);
    }
    const float s = ribScale;
    const float canalR = 0.005f * s;
    const float pedR = 0.003f * s;
    const float pillarX = canalR + pedR * 0.85f;
    for (int i = 0; i < 12; ++i) {
        const size_t vi = 7u + static_cast<size_t>(i);
        const auto& f = frames[vi];
        Level& lev = layout.levels[static_cast<size_t>(i)];
        lev.vertebra = column[vi];
        lev.center = f.center;
        lev.x = f.x;
        lev.y = f.y;
        lev.z = f.z;
        lev.rotation = f.q;
        lev.bodyW = kBodyW[static_cast<size_t>(6 + i)] * s;
        lev.bodyD = kBodyD[static_cast<size_t>(6 + i)] * s;
        lev.bodyH = kBodyH[static_cast<size_t>(6 + i)] * s;
        const float w = lev.bodyW, d = lev.bodyD, h = lev.bodyH;
        const float facetY = (i <= 1 ? 0.18f : (i >= 10 ? -0.18f : 0.36f)) * h;
        lev.facetLeft = f.local(0.46f * w, facetY, -0.30f * d);
        const float canalZ = -(0.5f * d + canalR + 0.0012f * s);
        const float transLen = 0.021f * s *
            (0.84f + 0.026f * static_cast<float>(i));
        lev.transverseTipLeft = f.local(pillarX + transLen, 0.0f, canalZ);
        lev.transverseFacetLeft = lev.transverseTipLeft + f.z * (0.0022f * s);
    }

    // Sternum landmarks (three distinct regions and two cartilaginous
    // junctions). Lengths follow ribcage length; widths follow the
    // centralized stature/robusticity profile.
    const glm::vec3 sternumRest = rest(CharacterBoneId::Sternum);
    layout.sternumRest = sternumRest;
    layout.sternumZ = sternumRest.z;
    layout.manubriumTop = sternumRest.y + 0.056f * lengthScale;
    layout.manubriumBottom = sternumRest.y + 0.012f * lengthScale;
    layout.bodyTop = layout.manubriumBottom - 0.004f * lengthScale;
    layout.bodyBottom = sternumRest.y - 0.102f * lengthScale;
    const float seedFrac = static_cast<float>(
        (layout.variationSeed * 2654435761u) % 1000u) / 1000.0f;
    const float xiphLength = std::clamp(
        (0.036f + 0.010f * seedFrac + 0.004f * layout.asymmetry) * lengthScale,
        0.028f * lengthScale, 0.052f * lengthScale);
    layout.xiphoidTipY = layout.bodyBottom - xiphLength;
    layout.manubriumHalfW = 0.026f * base * (0.94f + 0.06f * robust);
    layout.bodyHalfW = 0.0225f * base * (0.94f + 0.06f * robust);
    layout.xiphoidTipPoint = {
        layout.asymmetry * 0.004f * base, layout.xiphoidTipY,
        layout.sternumZ - 0.008f * layout.depthScale};
    layout.notchY = {
        layout.manubriumTop - 0.010f * lengthScale,
        layout.manubriumBottom + 0.002f * lengthScale,
        layout.bodyTop - 0.018f * lengthScale,
        layout.bodyTop - 0.045f * lengthScale,
        layout.bodyTop - 0.070f * lengthScale,
        layout.bodyTop - 0.093f * lengthScale,
        layout.bodyTop - 0.104f * lengthScale};
    for (int i = 0; i < 7; ++i) {
        const float halfW = i <= 1 ? layout.manubriumHalfW
                                  : layout.bodyHalfW;
        layout.notchLeft[static_cast<size_t>(i)] = {
            halfW + 0.001f * base, layout.notchY[static_cast<size_t>(i)],
            layout.sternumZ + 0.004f * layout.depthScale};
    }

    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        RibShape previous{};
        bool hasPrevious = false;
        for (int level = 1; level <= 12; ++level) {
            RibShape shape{};
            fillRib(layout, level, left,
                    hasPrevious ? &previous : nullptr, shape, restWorld);
            layout.ribs[static_cast<size_t>(side * 12 + level - 1)] = shape;
            previous = shape;
            hasPrevious = true;
        }
    }
    return layout;
}

CharacterThoracicCageLandmarks::RibShape
CharacterThoracicCageLandmarks::ribShape(const Layout& layout, int level,
                                         bool left) {
    const int l = std::clamp(level, 1, 12);
    const int side = left ? 0 : 1;
    const auto& stored = layout.ribs[static_cast<size_t>(side * 12 + l - 1)];
    if (stored.level == l && stored.left == left) return stored;
    return {};
}

glm::vec3 CharacterThoracicCageLandmarks::sampleCartilage(const RibShape& rib,
                                                          float t) {
    if (rib.cartilageCount <= 0) return rib.cartilage[3];
    return sampleCubic(rib.cartilage, t);
}

glm::vec3 CharacterThoracicCageLandmarks::sampleShaft(const RibShape& rib,
                                                      float t) {
    return sampleCatmullRom(rib.shaft, t);
}
