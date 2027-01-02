#include "src/core/character/SkinParameters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

float smooth01(float t) {
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

float smoothStep(float edge0, float edge1, float x) {
    if (std::abs(edge1 - edge0) < 1.0e-8f) return x < edge0 ? 0.0f : 1.0f;
    return smooth01((x - edge0) / (edge1 - edge0));
}

uint32_t hashInt(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

float hashCell(int x, int y, int z, uint32_t seed) {
    uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x8da6b343u) ^
                 (static_cast<uint32_t>(y) * 0xd8163841u) ^
                 (static_cast<uint32_t>(z) * 0xcb1ab31fu);
    return static_cast<float>(hashInt(h) & 0x00FFFFFFu) / 16777215.0f;
}

// Smooth deterministic value noise used only for crease patch modulation and
// domain warping. No frame time, global state or platform randomness enters.
float valueNoise3(const glm::vec3& p, uint32_t seed) {
    const glm::vec3 fl = glm::floor(p);
    const int ix = static_cast<int>(fl.x);
    const int iy = static_cast<int>(fl.y);
    const int iz = static_cast<int>(fl.z);
    const glm::vec3 f = p - fl;
    const float ux = smooth01(f.x);
    const float uy = smooth01(f.y);
    const float uz = smooth01(f.z);
    const auto at = [&](int dx, int dy, int dz) {
        return hashCell(ix + dx, iy + dy, iz + dz, seed);
    };
    const float x00 = glm::mix(at(0, 0, 0), at(1, 0, 0), ux);
    const float x10 = glm::mix(at(0, 1, 0), at(1, 1, 0), ux);
    const float x01 = glm::mix(at(0, 0, 1), at(1, 0, 1), ux);
    const float x11 = glm::mix(at(0, 1, 1), at(1, 1, 1), ux);
    return glm::mix(glm::mix(x00, x10, uy), glm::mix(x01, x11, uy), uz);
}

void configureRegion(SkinRegionModifiers& m, float elasticity, float tension,
                     float roughness, float pore, float wrinkle, float sss,
                     float oiliness, float melanin, float thickness,
                     float poreFrequency, float poreIntensity,
                     float microNormal, float fineDetail, float macroColour,
                     float follicle, float freckle) {
    m.elasticity = elasticity;
    m.tension = tension;
    m.roughness = roughness;
    m.pore = pore;
    m.wrinkle = wrinkle;
    m.sss = sss;
    m.oiliness = oiliness;
    m.melanin = melanin;
    m.thickness = thickness;
    m.poreFrequency = poreFrequency;
    m.poreIntensity = poreIntensity;
    m.microNormal = microNormal;
    m.fineDetail = fineDetail;
    m.macroColour = macroColour;
    m.follicle = follicle;
    m.freckle = freckle;
}

// Explicit anatomical crease families. Each region uses a rest-space
// coordinate, direction and spacing tied to the folds that actually form
// there (forehead lines, periorbital arcs, perioral vertical folds, neck
// rings, flexure creases, abdominal folds) instead of one global band field.
struct CreaseSpec {
    glm::vec3 direction;
    glm::vec3 centre;
    float frequency;
    float weight;
};

CreaseSpec creaseSpecForRegion(CharacterRegion regionId) {
    switch (regionId) {
        case CharacterRegion::Head:
            return {glm::vec3(0.0f, 1.0f, 0.05f), {0.0f, 1.68f, 0.05f},
                    185.0f, 0.90f};
        case CharacterRegion::Face:
            return {glm::vec3(0.06f, 1.0f, 0.04f), {0.0f, 1.65f, 0.08f},
                    205.0f, 0.95f};
        case CharacterRegion::LeftEye:
        case CharacterRegion::RightEye: {
            const bool left = regionId == CharacterRegion::LeftEye;
            return {glm::vec3(0.62f, 0.78f, 0.05f),
                    {left ? 0.0315f : -0.0315f, 1.634f, 0.085f}, 360.0f,
                    1.0f};
        }
        case CharacterRegion::Mouth:
            return {glm::vec3(1.0f, 0.08f, 0.0f), {0.0f, 1.568f, 0.09f},
                    390.0f, 1.0f};
        case CharacterRegion::Nose:
            return {glm::vec3(0.08f, 1.0f, 0.10f), {0.0f, 1.605f, 0.10f},
                    310.0f, 0.95f};
        case CharacterRegion::LeftEar:
        case CharacterRegion::RightEar: {
            const bool left = regionId == CharacterRegion::LeftEar;
            return {glm::vec3(0.30f, 0.95f, 0.08f),
                    {left ? 0.072f : -0.072f, 1.61f, 0.0f}, 295.0f, 0.85f};
        }
        case CharacterRegion::Neck:
            return {glm::vec3(0.0f, 1.0f, 0.06f), {0.0f, 1.50f, 0.03f},
                    145.0f, 1.0f};
        case CharacterRegion::Thorax:
            return {glm::vec3(0.16f, 0.98f, 0.05f), {0.0f, 1.33f, 0.05f},
                    170.0f, 0.75f};
        case CharacterRegion::Abdomen:
            return {glm::vec3(0.08f, 0.99f, 0.08f), {0.0f, 1.12f, 0.06f},
                    128.0f, 1.0f};
        case CharacterRegion::Pelvis:
            return {glm::vec3(0.36f, 0.92f, 0.06f), {0.0f, 0.94f, 0.04f},
                    160.0f, 0.70f};
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
            return {glm::vec3(0.24f, 0.96f, 0.06f),
                    {regionId == CharacterRegion::LeftUpperArm ? 0.18f
                                                               : -0.18f,
                     1.28f, 0.02f},
                    180.0f, 0.60f};
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
            return {glm::vec3(0.12f, 0.99f, 0.06f),
                    {regionId == CharacterRegion::LeftForearm ? 0.18f
                                                              : -0.18f,
                     1.02f, 0.02f},
                    230.0f, 1.0f};
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand:
            return {glm::vec3(0.30f, 0.92f, 0.20f), {0.0f, 0.79f, 0.01f},
                    285.0f, 1.0f};
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
            return {glm::vec3(0.20f, 0.97f, 0.05f),
                    {regionId == CharacterRegion::LeftThigh ? 0.10f
                                                            : -0.10f,
                     0.70f, 0.04f},
                    165.0f, 0.60f};
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg:
            return {glm::vec3(0.10f, 0.99f, 0.04f),
                    {regionId == CharacterRegion::LeftLowerLeg ? 0.09f
                                                               : -0.09f,
                     0.34f, -0.02f},
                    225.0f, 0.95f};
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot:
            return {glm::vec3(0.16f, 0.98f, 0.08f), {0.0f, 0.04f, 0.04f},
                    260.0f, 1.0f};
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::RightFootToes:
            return {glm::vec3(0.25f, 0.94f, 0.12f), {0.0f, 0.035f, 0.11f},
                    330.0f, 0.95f};
        default:
            break;
    }
    if (characterRegionIsHandDigit(regionId)) {
        const bool left = characterRegionIsLeft(regionId);
        return {glm::vec3(0.14f, 0.98f, 0.10f),
                {left ? 0.21f : -0.21f, 0.70f, 0.01f}, 390.0f, 1.0f};
    }
    return {glm::vec3(0.0f, 1.0f, 0.0f), {0.0f, 1.1f, 0.05f}, 175.0f, 0.65f};
}

struct RegionPigmentDefault {
    float eumelanin;
    float pheomelanin;
    float oxyHaemoglobin;
    float deoxyHaemoglobin;
    float carotenoid;
};

RegionPigmentDefault defaultPigmentForRegion(CharacterRegion regionId) {
    switch (regionId) {
        case CharacterRegion::Head:
            return {1.00f, 1.00f, 0.95f, 0.92f, 1.00f};
        case CharacterRegion::Face:
            return {1.00f, 0.96f, 1.14f, 1.04f, 0.95f};
        case CharacterRegion::LeftEye:
        case CharacterRegion::RightEye:
            return {0.88f, 0.88f, 1.22f, 1.02f, 0.85f};
        case CharacterRegion::LeftEar:
        case CharacterRegion::RightEar:
            return {0.98f, 0.98f, 1.32f, 1.10f, 0.92f};
        case CharacterRegion::Mouth:
            return {0.50f, 0.50f, 2.40f, 1.90f, 0.85f};
        case CharacterRegion::Nose:
            return {1.00f, 1.00f, 1.26f, 1.08f, 0.96f};
        case CharacterRegion::Neck:
            return {1.00f, 1.00f, 1.00f, 1.00f, 1.00f};
        case CharacterRegion::Thorax:
            return {0.98f, 1.00f, 1.02f, 1.00f, 1.00f};
        case CharacterRegion::Abdomen:
            return {1.02f, 1.00f, 0.98f, 0.98f, 1.00f};
        case CharacterRegion::Pelvis:
            return {1.04f, 1.00f, 0.96f, 0.98f, 1.00f};
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
            return {1.00f, 1.00f, 0.98f, 0.98f, 1.00f};
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
            return {1.06f, 1.04f, 0.97f, 0.97f, 1.02f};
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand:
            return {1.08f, 1.05f, 1.06f, 0.98f, 1.04f};
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
            return {0.98f, 1.00f, 0.96f, 0.98f, 1.00f};
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg:
            return {1.03f, 1.00f, 0.95f, 0.97f, 1.01f};
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot:
            return {1.06f, 1.00f, 0.92f, 1.00f, 1.06f};
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::RightFootToes:
            return {1.04f, 1.00f, 0.94f, 1.00f, 1.05f};
        default:
            break;
    }
    if (characterRegionIsHandDigit(regionId))
        return {1.06f, 1.04f, 1.14f, 0.98f, 1.03f};
    return {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
}

}  // namespace

SkinParameters::SkinParameters() {
    for (SkinRegionModifiers& m : region)
        configureRegion(m, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    auto set = [&](CharacterRegion r, float e, float t, float ro, float p,
                   float w, float s, float o, float me, float th,
                   float pf, float pi, float mn, float fd, float mc,
                   float fo, float fr) {
        configureRegion(region[static_cast<size_t>(r)], e, t, ro, p, w, s, o,
                        me, th, pf, pi, mn, fd, mc, fo, fr);
    };
    // Existing controls and defaults preserved; appended details encode
    // anatomical variation (thin eyelids/ears/lips/digits, thicker torso and
    // soles, sebaceous facial T-zone/nose, freckled sun-exposed face/arms,
    // fewer vellus follicles on palms/lips/eyelids).
    set(CharacterRegion::Head, 1.0f, 1.0f, 0.95f, 0.95f, 0.90f, 1.05f, 1.0f,
        1.0f, 1.15f, 1.00f, 0.95f, 1.05f, 1.05f, 1.00f, 1.15f, 0.90f);
    set(CharacterRegion::Face, 1.12f, 0.95f, 0.72f, 0.75f, 0.80f, 1.25f,
        1.28f, 1.0f, 0.80f, 1.05f, 0.95f, 1.10f, 1.10f, 1.15f, 0.90f, 1.20f);
    set(CharacterRegion::LeftEye, 0.92f, 0.85f, 0.55f, 0.45f, 0.90f, 1.30f,
        1.35f, 0.92f, 0.55f, 0.90f, 0.35f, 0.65f, 0.75f, 0.80f, 0.20f, 0.50f);
    set(CharacterRegion::RightEye, 0.92f, 0.85f, 0.55f, 0.45f, 0.90f, 1.30f,
        1.35f, 0.92f, 0.55f, 0.90f, 0.35f, 0.65f, 0.75f, 0.80f, 0.20f, 0.50f);
    set(CharacterRegion::LeftEar, 1.05f, 0.9f, 0.85f, 0.7f, 0.65f, 1.25f,
        0.85f, 1.0f, 0.60f, 1.00f, 0.85f, 1.00f, 1.00f, 1.05f, 0.30f, 0.70f);
    set(CharacterRegion::RightEar, 1.05f, 0.9f, 0.85f, 0.7f, 0.65f, 1.25f,
        0.85f, 1.0f, 0.60f, 1.00f, 0.85f, 1.00f, 1.00f, 1.05f, 0.30f, 0.70f);
    set(CharacterRegion::Mouth, 1.25f, 0.90f, 0.55f, 0.45f, 0.95f, 1.38f,
        1.32f, 0.90f, 0.55f, 0.80f, 0.25f, 0.55f, 0.65f, 0.90f, 0.20f, 0.40f);
    set(CharacterRegion::Nose, 1.05f, 1.0f, 0.80f, 1.15f, 0.78f, 1.32f,
        1.42f, 1.0f, 0.75f, 1.15f, 1.35f, 1.15f, 1.10f, 1.10f, 0.75f, 1.25f);
    set(CharacterRegion::LeftHand, 1.20f, 1.08f, 1.32f, 1.28f, 1.18f, 0.82f,
        0.72f, 1.10f, 0.85f, 1.15f, 1.20f, 1.35f, 1.30f, 0.95f, 0.50f, 1.00f);
    set(CharacterRegion::RightHand, 1.20f, 1.08f, 1.32f, 1.28f, 1.18f, 0.82f,
        0.72f, 1.10f, 0.85f, 1.15f, 1.20f, 1.35f, 1.30f, 0.95f, 0.50f, 1.00f);
    set(CharacterRegion::LeftFoot, 1.08f, 1.10f, 1.50f, 1.38f, 1.40f, 0.74f,
        0.55f, 1.05f, 1.10f, 1.10f, 1.20f, 1.40f, 1.35f, 0.95f, 0.35f, 0.60f);
    set(CharacterRegion::RightFoot, 1.08f, 1.10f, 1.50f, 1.38f, 1.40f, 0.74f,
        0.55f, 1.05f, 1.10f, 1.10f, 1.20f, 1.40f, 1.35f, 0.95f, 0.35f, 0.60f);
    set(CharacterRegion::LeftFootToes, 1.12f, 1.08f, 1.45f, 1.30f, 1.35f,
        0.75f, 0.58f, 1.05f, 1.00f, 1.10f, 1.25f, 1.40f, 1.35f, 0.95f, 0.20f,
        0.50f);
    set(CharacterRegion::RightFootToes, 1.12f, 1.08f, 1.45f, 1.30f, 1.35f,
        0.75f, 0.58f, 1.05f, 1.00f, 1.10f, 1.25f, 1.40f, 1.35f, 0.95f, 0.20f,
        0.50f);

    const auto adjust = [&](CharacterRegion r, float e, float t, float th,
                            float pf, float pi, float mn, float fd, float mc,
                            float fo, float fr) {
        SkinRegionModifiers& m = region[static_cast<size_t>(r)];
        m.elasticity = e;
        m.tension = t;
        m.thickness = th;
        m.poreFrequency = pf;
        m.poreIntensity = pi;
        m.microNormal = mn;
        m.fineDetail = fd;
        m.macroColour = mc;
        m.follicle = fo;
        m.freckle = fr;
    };
    const CharacterRegion jointHeavy[] = {
        CharacterRegion::LeftForearm, CharacterRegion::RightForearm,
        CharacterRegion::LeftLowerLeg, CharacterRegion::RightLowerLeg,
        CharacterRegion::Abdomen, CharacterRegion::Neck,
        CharacterRegion::Thorax,
    };
    for (CharacterRegion r : jointHeavy) {
        SkinRegionModifiers& m = region[static_cast<size_t>(r)];
        m.wrinkle = 1.22f;
        m.elasticity = 1.05f;
    }
    adjust(CharacterRegion::LeftForearm, 1.05f, 1.0f, 0.90f, 1.05f, 1.00f,
           1.05f, 1.05f, 1.05f, 0.80f, 0.95f);
    adjust(CharacterRegion::RightForearm, 1.05f, 1.0f, 0.90f, 1.05f, 1.00f,
           1.05f, 1.05f, 1.05f, 0.80f, 0.95f);
    adjust(CharacterRegion::LeftLowerLeg, 1.05f, 1.0f, 0.95f, 1.00f, 1.00f,
           1.05f, 1.00f, 1.00f, 0.65f, 0.80f);
    adjust(CharacterRegion::RightLowerLeg, 1.05f, 1.0f, 0.95f, 1.00f, 1.00f,
           1.05f, 1.00f, 1.00f, 0.65f, 0.80f);
    adjust(CharacterRegion::Abdomen, 1.05f, 1.0f, 1.25f, 0.95f, 0.95f, 0.95f,
           0.95f, 1.05f, 0.80f, 0.90f);
    adjust(CharacterRegion::Neck, 1.05f, 1.0f, 0.85f, 1.00f, 0.90f, 1.00f,
           1.05f, 1.00f, 0.85f, 0.80f);
    adjust(CharacterRegion::Thorax, 1.05f, 1.0f, 1.15f, 0.95f, 0.90f, 1.00f,
           1.05f, 1.10f, 0.75f, 0.80f);
    set(CharacterRegion::Pelvis, 1.0f, 1.0f, 1.05f, 1.15f, 1.0f, 0.80f, 1.15f,
        1.05f, 1.20f, 0.95f, 0.95f, 0.95f, 0.95f, 1.05f, 0.80f, 0.85f);
    set(CharacterRegion::LeftUpperArm, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.00f, 1.00f, 0.90f, 0.95f, 1.00f, 1.05f, 0.80f, 0.85f);
    set(CharacterRegion::RightUpperArm, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.0f, 1.00f, 1.00f, 0.90f, 0.95f, 1.00f, 1.05f, 0.80f, 0.85f);
    set(CharacterRegion::LeftThigh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.10f, 1.00f, 0.90f, 0.95f, 1.00f, 1.00f, 0.70f, 0.80f);
    set(CharacterRegion::RightThigh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.10f, 1.00f, 0.90f, 0.95f, 1.00f, 1.00f, 0.70f, 0.80f);

    const CharacterRegion digits[] = {
        CharacterRegion::LeftThumb, CharacterRegion::LeftIndexFinger,
        CharacterRegion::LeftMiddleFinger, CharacterRegion::LeftRingFinger,
        CharacterRegion::LeftLittleFinger, CharacterRegion::RightThumb,
        CharacterRegion::RightIndexFinger, CharacterRegion::RightMiddleFinger,
        CharacterRegion::RightRingFinger, CharacterRegion::RightLittleFinger,
    };
    for (CharacterRegion r : digits) {
        set(r, 1.18f, 1.05f, 1.28f, 1.20f, 1.30f, 0.82f, 0.70f, 1.10f, 0.65f,
            1.05f, 1.05f, 1.35f, 1.35f, 0.95f, 0.25f, 0.80f);
    }

    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const CharacterRegion r = static_cast<CharacterRegion>(i);
        const RegionPigmentDefault d = defaultPigmentForRegion(r);
        SkinRegionModifiers& m = region[i];
        m.eumelanin = d.eumelanin;
        m.pheomelanin = d.pheomelanin;
        m.oxyHaemoglobin = d.oxyHaemoglobin;
        m.deoxyHaemoglobin = d.deoxyHaemoglobin;
        m.carotenoid = d.carotenoid;
    }
}

void SkinParameters::sanitize() {
    auto clampFinite = [](float v, float lo, float hi, float fallback) {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
    };
    epidermisThicknessMm = clampFinite(epidermisThicknessMm, 0.02f, 0.30f, 0.08f);
    dermisThicknessMm = clampFinite(dermisThicknessMm, 0.4f, 4.0f, 1.4f);
    elasticity = clampFinite(elasticity, 0.0f, 1.0f, 0.55f);
    tension = clampFinite(tension, 0.0f, 1.0f, 0.50f);
    roughness = clampFinite(roughness, 0.0f, 1.0f, 0.45f);
    poreSize = clampFinite(poreSize, 0.0f, 1.0f, 0.50f);
    wrinkleDepth = clampFinite(wrinkleDepth, 0.0f, 1.0f, 0.35f);
    sssStrength = clampFinite(sssStrength, 0.0f, 1.0f, 0.45f);
    oiliness = clampFinite(oiliness, 0.0f, 1.0f, 0.35f);
    melanin = clampFinite(melanin, 0.0f, 1.0f, 0.35f);
    pigmentation.sanitize();
    poreFrequency = clampFinite(poreFrequency, 0.0f, 1.0f, 0.50f);
    poreIntensity = clampFinite(poreIntensity, 0.0f, 1.0f, 0.55f);
    microNormalStrength = clampFinite(microNormalStrength, 0.0f, 1.0f, 0.55f);
    fineDetailScale = clampFinite(fineDetailScale, 0.0f, 1.0f, 0.50f);
    macroColourVariation = clampFinite(macroColourVariation, 0.0f, 1.0f, 0.45f);
    follicleIntensity = clampFinite(follicleIntensity, 0.0f, 1.0f, 0.40f);
    freckleIntensity = clampFinite(freckleIntensity, 0.0f, 1.0f, 0.25f);
    stratumBasaleFraction = clampFinite(stratumBasaleFraction, 0.02f, 0.6f, 0.13f);
    stratumSpinosumFraction = clampFinite(stratumSpinosumFraction, 0.10f, 0.8f, 0.42f);
    stratumGranulosumFraction = clampFinite(stratumGranulosumFraction, 0.02f, 0.4f, 0.10f);
    stratumCorneumFraction = clampFinite(stratumCorneumFraction, 0.05f, 0.8f, 0.35f);
    lucidumThicknessMm = clampFinite(lucidumThicknessMm, 0.0f, 0.10f, 0.012f);
    papillaryDermisFraction = clampFinite(papillaryDermisFraction, 0.05f, 0.8f, 0.25f);
    hairFollicleDensity = clampFinite(hairFollicleDensity, 0.0f, 1.0f, 0.55f);
    sebaceousGlandDensity = clampFinite(sebaceousGlandDensity, 0.0f, 1.0f, 0.45f);
    eccrineGlandDensity = clampFinite(eccrineGlandDensity, 0.0f, 1.0f, 0.55f);
    apocrineGlandDensity = clampFinite(apocrineGlandDensity, 0.0f, 1.0f, 0.22f);
    for (SkinRegionModifiers& m : region) m.sanitize();
}

bool SkinParameters::valid() const {
    SkinParameters copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    if (!eq(copy.epidermisThicknessMm, epidermisThicknessMm) ||
        !eq(copy.dermisThicknessMm, dermisThicknessMm) ||
        !eq(copy.elasticity, elasticity) || !eq(copy.tension, tension) ||
        !eq(copy.roughness, roughness) || !eq(copy.poreSize, poreSize) ||
        !eq(copy.wrinkleDepth, wrinkleDepth) ||
        !eq(copy.sssStrength, sssStrength) ||
        !eq(copy.oiliness, oiliness) || !eq(copy.melanin, melanin) ||
        !(copy.pigmentation == pigmentation) ||
        !eq(copy.poreFrequency, poreFrequency) ||
        !eq(copy.poreIntensity, poreIntensity) ||
        !eq(copy.microNormalStrength, microNormalStrength) ||
        !eq(copy.fineDetailScale, fineDetailScale) ||
        !eq(copy.macroColourVariation, macroColourVariation) ||
        !eq(copy.follicleIntensity, follicleIntensity) ||
        !eq(copy.freckleIntensity, freckleIntensity) ||
        !eq(copy.stratumBasaleFraction, stratumBasaleFraction) ||
        !eq(copy.stratumSpinosumFraction, stratumSpinosumFraction) ||
        !eq(copy.stratumGranulosumFraction, stratumGranulosumFraction) ||
        !eq(copy.stratumCorneumFraction, stratumCorneumFraction) ||
        !eq(copy.lucidumThicknessMm, lucidumThicknessMm) ||
        !eq(copy.papillaryDermisFraction, papillaryDermisFraction) ||
        !eq(copy.hairFollicleDensity, hairFollicleDensity) ||
        !eq(copy.sebaceousGlandDensity, sebaceousGlandDensity) ||
        !eq(copy.eccrineGlandDensity, eccrineGlandDensity) ||
        !eq(copy.apocrineGlandDensity, apocrineGlandDensity))
        return false;
    for (size_t i = 0; i < region.size(); ++i) {
        const SkinRegionModifiers& a = region[i];
        const SkinRegionModifiers& b = copy.region[i];
        if (!eq(a.elasticity, b.elasticity) || !eq(a.tension, b.tension) ||
            !eq(a.roughness, b.roughness) || !eq(a.pore, b.pore) ||
            !eq(a.wrinkle, b.wrinkle) || !eq(a.sss, b.sss) ||
            !eq(a.oiliness, b.oiliness) || !eq(a.melanin, b.melanin) ||
            !eq(a.thickness, b.thickness) ||
            !eq(a.poreFrequency, b.poreFrequency) ||
            !eq(a.poreIntensity, b.poreIntensity) ||
            !eq(a.microNormal, b.microNormal) ||
            !eq(a.fineDetail, b.fineDetail) ||
            !eq(a.macroColour, b.macroColour) ||
            !eq(a.follicle, b.follicle) || !eq(a.freckle, b.freckle) ||
            !eq(a.eumelanin, b.eumelanin) ||
            !eq(a.pheomelanin, b.pheomelanin) ||
            !eq(a.oxyHaemoglobin, b.oxyHaemoglobin) ||
            !eq(a.deoxyHaemoglobin, b.deoxyHaemoglobin) ||
            !eq(a.carotenoid, b.carotenoid))
            return false;
    }
    return true;
}

float SkinParameters::regionElasticity(CharacterRegion r) const {
    return std::clamp(elasticity * region[static_cast<size_t>(r)].elasticity,
                      0.0f, 1.5f);
}

float SkinParameters::regionTension(CharacterRegion r) const {
    return std::clamp(tension * region[static_cast<size_t>(r)].tension,
                      0.0f, 1.5f);
}

float SkinParameters::regionRoughness(CharacterRegion r) const {
    return std::clamp(roughness * region[static_cast<size_t>(r)].roughness,
                      0.0f, 1.5f);
}

float SkinParameters::regionPore(CharacterRegion r) const {
    return std::clamp(poreSize * region[static_cast<size_t>(r)].pore,
                      0.0f, 1.5f);
}

float SkinParameters::regionWrinkle(CharacterRegion r) const {
    return std::clamp(wrinkleDepth * region[static_cast<size_t>(r)].wrinkle,
                      0.0f, 1.5f);
}

float SkinParameters::regionSss(CharacterRegion r) const {
    return std::clamp(sssStrength * region[static_cast<size_t>(r)].sss,
                      0.0f, 1.5f);
}

float SkinParameters::regionOiliness(CharacterRegion r) const {
    return std::clamp(oiliness * region[static_cast<size_t>(r)].oiliness,
                      0.0f, 1.5f);
}

float SkinParameters::regionMelanin(CharacterRegion r) const {
    return std::clamp(melanin * region[static_cast<size_t>(r)].melanin,
                      0.0f, 1.5f);
}

float SkinParameters::regionPoreFrequency(CharacterRegion r) const {
    return std::clamp(
        poreFrequency * region[static_cast<size_t>(r)].poreFrequency, 0.0f,
        1.5f);
}

float SkinParameters::regionPoreIntensity(CharacterRegion r) const {
    return std::clamp(
        poreIntensity * region[static_cast<size_t>(r)].poreIntensity, 0.0f,
        1.5f);
}

float SkinParameters::regionMicroNormal(CharacterRegion r) const {
    return std::clamp(
        microNormalStrength * region[static_cast<size_t>(r)].microNormal,
        0.0f, 1.5f);
}

float SkinParameters::regionFineDetail(CharacterRegion r) const {
    return std::clamp(
        fineDetailScale * region[static_cast<size_t>(r)].fineDetail, 0.0f,
        1.5f);
}

float SkinParameters::regionMacroColour(CharacterRegion r) const {
    return std::clamp(
        macroColourVariation * region[static_cast<size_t>(r)].macroColour,
        0.0f, 1.5f);
}

float SkinParameters::regionFollicle(CharacterRegion r) const {
    return std::clamp(
        follicleIntensity * region[static_cast<size_t>(r)].follicle, 0.0f,
        1.5f);
}

float SkinParameters::regionFreckle(CharacterRegion r) const {
    return std::clamp(
        freckleIntensity * region[static_cast<size_t>(r)].freckle, 0.0f, 1.5f);
}

float SkinParameters::regionThicknessScale(CharacterRegion r) const {
    const float modifier = region[static_cast<size_t>(r)].thickness;
    return std::clamp(modifier, 0.2f, 2.5f);
}

float SkinParameters::regionEumelanin(CharacterRegion r) const {
    const SkinRegionModifiers& m = region[static_cast<size_t>(r)];
    return std::clamp(pigmentation.eumelanin * m.eumelanin * m.melanin,
                      0.0f, 1.5f);
}

float SkinParameters::regionPheomelanin(CharacterRegion r) const {
    const SkinRegionModifiers& m = region[static_cast<size_t>(r)];
    return std::clamp(pigmentation.pheomelanin * m.pheomelanin * m.melanin,
                      0.0f, 1.5f);
}

float SkinParameters::regionOxyHaemoglobin(CharacterRegion r) const {
    const SkinRegionModifiers& m = region[static_cast<size_t>(r)];
    return std::clamp(pigmentation.oxyHaemoglobin * m.oxyHaemoglobin,
                      0.0f, 1.5f);
}

float SkinParameters::regionDeoxyHaemoglobin(CharacterRegion r) const {
    const SkinRegionModifiers& m = region[static_cast<size_t>(r)];
    return std::clamp(pigmentation.deoxyHaemoglobin * m.deoxyHaemoglobin,
                      0.0f, 1.5f);
}

float SkinParameters::regionCarotenoid(CharacterRegion r) const {
    const SkinRegionModifiers& m = region[static_cast<size_t>(r)];
    return std::clamp(pigmentation.carotenoid * m.carotenoid,
                      0.0f, 1.5f);
}

float SkinParameters::wrinkleField(CharacterRegion regionId,
                                   const glm::vec3& restLocal,
                                   float jointBendRad, float expressionWeight,
                                   float fatThicknessM,
                                   float postureStrain) const {
    const float bend = std::abs(std::isfinite(jointBendRad) ? jointBendRad : 0.0f);
    const float compression = clamp01(bend / 1.5f);
    const float expression = clamp01(expressionWeight);
    const float fat = clamp01((std::isfinite(fatThicknessM) ? fatThicknessM : 0.0f) / 0.04f);
    const float posture = clamp01(std::isfinite(postureStrain) ? postureStrain : 0.0f);
    const float skinTension = 0.75f + 0.25f * clamp01(tension);
    const float driver = clamp01((0.55f * compression + 0.55f * expression +
                                  0.35f * fat + 0.30f * posture) * skinTension);
    if (driver <= 1.0e-4f) return 0.0f;

    const float facial = characterRegionIsFacial(regionId) ||
                         regionId == CharacterRegion::Head ||
                         characterRegionIsHandDigit(regionId) ? 1.0f : 0.75f;
    const CreaseSpec spec = creaseSpecForRegion(regionId);
    const uint32_t seed = 0x9e3779b9u ^
        (static_cast<uint32_t>(regionId) * 0x45d9f3bu);
    // Smooth rest-space warp and patch masks break up the fold trains while
    // keeping them deterministic and continuous across surface coordinates.
    const float warpA = valueNoise3(restLocal * 73.0f + glm::vec3(3.1f, 1.7f, 5.3f),
                                    seed) - 0.5f;
    const float warpB = valueNoise3(restLocal * 118.0f + glm::vec3(7.2f, 2.8f, 4.4f),
                                    seed ^ 0x51ed270bu) - 0.5f;
    const float patchNoise =
        valueNoise3(restLocal * 96.0f + glm::vec3(0.7f, 6.3f, 2.1f),
                    seed ^ 0x27d4eb2fu);
    const float patchMask = 0.42f + 0.58f * smoothStep(0.20f, 0.78f, patchNoise);

    // Localised anatomical envelope: forehead/cheek broad, periorbital/
    // perioral/ear creases concentrated around their feature centres with a
    // non-zero floor so the region never drops to zero abruptly.
    float centreMask = 1.0f;
    const CharacterRegion localRegion = regionId;
    if (localRegion == CharacterRegion::LeftEye ||
        localRegion == CharacterRegion::RightEye ||
        localRegion == CharacterRegion::Mouth ||
        localRegion == CharacterRegion::LeftEar ||
        localRegion == CharacterRegion::RightEar ||
        localRegion == CharacterRegion::Nose) {
        const float radius = glm::length(restLocal - spec.centre);
        const float limit = (localRegion == CharacterRegion::LeftEar ||
                             localRegion == CharacterRegion::RightEar)
                                ? 0.075f
                                : 0.085f;
        centreMask = 0.30f + 0.70f * (1.0f - smoothStep(limit * 0.55f,
                                                         limit, radius));
    } else if (localRegion == CharacterRegion::Face ||
               localRegion == CharacterRegion::Head) {
        // Forehead/cheek front surface; keep a broad floor for scalp/back.
        const float front = smoothStep(-0.02f, 0.045f, restLocal.z);
        centreMask = 0.45f + 0.55f * front;
    } else if (localRegion == CharacterRegion::Abdomen ||
               localRegion == CharacterRegion::Thorax ||
               localRegion == CharacterRegion::Pelvis) {
        const float front = smoothStep(-0.06f, 0.03f, restLocal.z);
        centreMask = 0.55f + 0.45f * front;
    }

    // Primary anatomical fold direction plus a weaker cross-fold modulated by
    // the second warp; wrinkles remain absent unless `driver` > 0 above.
    const float coordA = glm::dot(restLocal - spec.centre, spec.direction) *
                             spec.frequency +
                         warpA * 2.4f + float(regionId) * 0.61f;
    const glm::vec3 crossDir = glm::normalize(
        spec.direction + glm::vec3(0.35f, -0.18f, 0.22f));
    const float coordB = glm::dot(restLocal - spec.centre, crossDir) *
                             (spec.frequency * 0.63f) +
                         warpB * 2.0f + float(regionId) * 1.07f;
    const float ridgeA = std::pow(0.5f + 0.5f * std::cos(coordA), 2.3f);
    const float ridgeB = std::pow(0.5f + 0.5f * std::cos(coordB), 3.2f);
    const float shaped = (0.76f * ridgeA + 0.24f * ridgeB) * patchMask *
                         centreMask * facial;
    const float pattern = clamp01(0.28f + 0.72f * shaped);
    return clamp01(driver * pattern * (0.55f + 0.45f * driver));
}

float SkinParameters::wrinkleDepthAt(CharacterRegion regionId,
                                     const glm::vec3& restLocal,
                                     float jointBendRad, float expressionWeight,
                                     float fatThicknessM,
                                     float postureStrain) const {
    const float field = wrinkleField(regionId, restLocal, jointBendRad,
                                     expressionWeight, fatThicknessM,
                                     postureStrain);
    const float regionWrinkleValue = regionWrinkle(regionId);
    return field * regionWrinkleValue * 0.0012f;  // metres
}

float SkinParameters::stratumThicknessMm(CharacterRegion r,
                                          uint32_t stratum) const {
    const float sum = std::max(stratumBasaleFraction + stratumSpinosumFraction +
                               stratumGranulosumFraction + stratumCorneumFraction,
                               0.05f);
    const bool thickSkin = r == CharacterRegion::LeftHand ||
        r == CharacterRegion::RightHand || r == CharacterRegion::LeftFoot ||
        r == CharacterRegion::RightFoot || r == CharacterRegion::LeftFootToes ||
        r == CharacterRegion::RightFootToes;
    float fraction = 0.0f;
    if (stratum == 0u) fraction = stratumBasaleFraction / sum;
    else if (stratum == 1u) fraction = stratumSpinosumFraction / sum;
    else if (stratum == 2u) fraction = stratumGranulosumFraction / sum;
    else if (stratum == 4u) fraction = stratumCorneumFraction / sum;
    const float scale = regionThicknessScale(r);
    if (stratum == 3u)
        return thickSkin ? lucidumThicknessMm * scale : 0.0f;
    return epidermisThicknessMm * scale * fraction;
}

float SkinParameters::papillaryDermisMm(CharacterRegion r) const {
    return dermisThicknessMm * regionThicknessScale(r) *
           std::clamp(papillaryDermisFraction, 0.05f, 0.80f);
}

float SkinParameters::reticularDermisMm(CharacterRegion r) const {
    return dermisThicknessMm * regionThicknessScale(r) *
           (1.0f - std::clamp(papillaryDermisFraction, 0.05f, 0.80f));
}

float SkinParameters::totalThicknessMm(CharacterRegion r) const {
    const SkinRegionModifiers& m = region[static_cast<size_t>(r)];
    const float thicknessScale = 0.5f * (m.elasticity + m.tension);
    return (epidermisThicknessMm + dermisThicknessMm) *
           (0.85f + 0.15f * thicknessScale) *
           regionThicknessScale(r);
}
