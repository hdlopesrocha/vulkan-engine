#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <sstream>
#include <string>

#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

namespace {

using Op = ProceduralSdfNodeOp;

bool contains(const char* text, const char* token) {
    return text && token && std::strstr(text, token) != nullptr;
}

float sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
glm::vec3 sat(glm::vec3 v) {
    return glm::vec3(sat(v.x), sat(v.y), sat(v.z));
}
float pos(float v, float fallback = 1.0f) {
    return std::isfinite(v) && v > 0.0f ? v : fallback;
}

struct Builder {
    ProceduralSdfGraph graph{};
    uint32_t base = 0u;
    const ProceduralTextureInfo* info = nullptr;
    ProceduralTextureSettings settings{};
    ProceduralTextureSourceMetrics metrics{};
    uint32_t nextSeed = 1u;

    uint32_t add(Op op, uint32_t material, uint32_t inputA, uint32_t inputB,
                 uint32_t scaleLevel, std::array<float, 4> a,
                 std::array<float, 4> b, uint32_t seed = 0u) {
        if (graph.nodes.size() >= kProceduralSdfGraphMaxNodes)
            return kProceduralSdfNoInput;
        ProceduralSdfGraphNode n = makeProceduralSdfGraphNode(
            op, std::min(material, kProceduralSdfGraphMaxMaterials - 1u));
        n.inputA = inputA;
        n.inputB = inputB;
        n.scaleLevel = std::min(scaleLevel, 2u);
        n.seed = seed ? seed : nextSeed++;
        for (int i = 0; i < 4; ++i) {
            n.paramsA[i] = std::isfinite(a[i]) ? a[i] : 0.0f;
            n.paramsB[i] = std::isfinite(b[i]) ? b[i] : 0.0f;
        }
        graph.nodes.push_back(n);
        return static_cast<uint32_t>(graph.nodes.size() - 1u);
    }

    uint32_t addScalar(Op op, uint32_t material, uint32_t inputA,
                       uint32_t scaleLevel, float strength, float freq,
                       float width, float seedOffset, float bias = 0.0f,
                       float anisotropy = 0.0f) {
        return add(op, material, inputA, kProceduralSdfNoInput, scaleLevel,
                   {strength, freq, width, seedOffset},
                   {anisotropy, 0.55f, bias, 0.5f},
                   static_cast<uint32_t>(base * 977u + graph.nodes.size() * 37u));
    }
};

std::array<float, 4> v4(float x, float y, float z, float w) {
    return {x, y, z, w};
}

void assignMaterials(Builder& b) {
    const ProceduralTextureSettings& s = b.settings;
    const ProceduralTextureSourceMetrics& m = b.metrics;
    auto& mats = b.graph.materials;
    auto safe = [](glm::vec3 c) {
        c.r = sat(std::isfinite(c.r) ? c.r : 0.3f);
        c.g = sat(std::isfinite(c.g) ? c.g : 0.3f);
        c.b = sat(std::isfinite(c.b) ? c.b : 0.3f);
        return c;
    };
    glm::vec3 primary = safe(s.primaryColor);
    glm::vec3 secondary = safe(s.secondaryColor);
    glm::vec3 joint = safe(s.jointColor);
    glm::vec3 accent = safe(s.accentColor);
    // Anchor every material slot in the measured source palette as well as the
    // authored profile so individual textures keep their own identity.
    if (m.paletteWeight[0] > 0.0f) {
        primary = sat(primary * 0.72f + safe(m.palette[0]) * 0.28f);
        secondary = sat(secondary * 0.68f + safe(m.palette[1]) * 0.32f);
        joint = sat(joint * 0.82f + safe(m.palette[2]) * 0.18f);
    }
    const bool metal = b.info && (b.info->family == ProceduralTextureFamily::Metal ||
                                  contains(b.metrics.name, "Metal") ||
                                  contains(b.metrics.name, "Sci-fi") ||
                                  contains(b.metrics.name, "Sci-Fi"));
    const bool crystal = contains(b.metrics.name, "Crystal") ||
                         contains(b.metrics.name, "Sapphire");
    const bool lava = contains(b.metrics.name, "Lava");

    mats[0] = {primary, sat(std::isfinite(s.roughness) ? s.roughness : 0.75f),
               sat(s.metallic), sat(s.wetness), 1.0f,
               sat(s.aoStrength), 0u};
    mats[1] = {secondary, sat(s.roughness + 0.07f + m.roughnessStd * 0.25f),
               sat(s.metallic * 0.8f), 0.0f, 0.86f,
               sat(s.aoStrength * 0.9f), 1u};
    mats[2] = {joint, sat(0.78f + (1.0f - m.luminanceMean) * 0.12f),
               0.0f, sat(s.wetness * 0.5f), 0.58f,
               sat(0.75f + s.aoStrength * 0.2f), 2u};
    mats[3] = {accent, sat(0.86f + m.saturation * 0.08f), 0.0f,
               0.0f, 0.80f, sat(s.aoStrength * 0.95f), 3u};

    glm::vec3 waterColor = sat(glm::mix(primary * 0.22f,
                                        glm::vec3(0.020f, 0.045f, 0.055f),
                                        0.62f));
    mats[4] = {waterColor, 0.035f, 0.0f,
               std::max(sat(s.wetness), sat(m.wetnessTarget)),
               0.0f, 1.0f, 4u};

    glm::vec3 special = accent;
    if (lava) special = glm::vec3(1.0f, 0.30f, 0.035f);
    else if (crystal) special = sat(glm::mix(accent, m.palette[1], 0.5f) +
                                    glm::vec3(0.06f, 0.10f, 0.16f));
    else if (metal) special = sat(glm::mix(secondary, m.palette[1], 0.35f) *
                                  glm::vec3(1.05f, 0.92f, 0.78f));
    mats[5] = {special, metal ? 0.42f : (crystal ? 0.22f : 0.64f),
               metal ? sat(0.45f + s.metallic * 0.45f) : 0.0f,
               sat(m.wetnessTarget * 0.35f), 0.72f,
               sat(0.8f + s.aoStrength * 0.15f), 5u};
}

void setupDomain(Builder& b, uint32_t& domainOut) {
    const ProceduralTextureInfo* info = b.info;
    const ProceduralTextureSettings& s = b.settings;
    const uint32_t base = b.base;
    const ProceduralTextureFamily fam =
        info ? info->family : ProceduralTextureFamily::Ground;
    const uint32_t sub = info ? info->defaultSubtype : 0u;
    const char* name = b.metrics.name;
    const float aspect = std::clamp(pos(s.patternAspect, 1.0f), 0.35f, 3.0f);
    const float ps = std::clamp(pos(s.patternScale, 4.0f), 1.0f, 32.0f);

    // Per-pack deterministic offset/rotation keeps individual graphs unique
    // while staying integer-periodic (offset never breaks tile wrapping).
    const float ox = static_cast<float>((base * 37u) % 101u) / 101.0f * 0.07f;
    const float oy = static_cast<float>((base * 53u) % 97u) / 97.0f * 0.07f;
    const float oz = static_cast<float>((base * 71u) % 89u) / 89.0f * 0.05f;
    float rz = 0.0f;
    float ry = static_cast<float>((base % 7u) - 3u) * 0.015f;
    float rx = static_cast<float>((base % 5u) - 2u) * 0.012f;
    if (fam == ProceduralTextureFamily::Metal && sub == 7) rz = 0.15f;
    if (fam == ProceduralTextureFamily::Organic && sub == 8) rz = 0.785f;
    if (fam == ProceduralTextureFamily::Organic && sub == 9) rz = 0.0f;
    if (fam == ProceduralTextureFamily::Wood &&
        (contains(name, "floor_004") || contains(name, "floor_002")))
        rz = 1.5707963f;
    if (fam == ProceduralTextureFamily::Masonry && contains(name, "Portuguese_Floor"))
        rz = 0.785398f * 0.0f;
    const float scale = std::clamp(1.0f + (static_cast<float>(base % 11u) - 5.0f) *
                                            0.018f, 0.72f, 1.32f);
    const uint32_t transform = b.add(
        Op::Transform, 0u, kProceduralSdfNoInput, kProceduralSdfNoInput, 0u,
        v4(ox, oy, oz, scale), v4(rx, ry, rz, sat(s.warp * 0.45f)),
        static_cast<uint32_t>(base * 131u + 3u));

    int mode = 0;  // 0 lattice, 1 staggered, 2 hex, 3 radial
    glm::vec3 counts(1.0f);
    bool instance = false;
    float jitter = sat(s.cellJitter);
    switch (fam) {
        case ProceduralTextureFamily::Masonry: {
            const float cx = std::clamp(std::round(ps * std::clamp(aspect, 0.6f, 1.8f) * 0.55f),
                                        2.0f, 10.0f);
            const float cy = std::clamp(std::round(ps * 0.55f), 2.0f, 10.0f);
            counts = {cx, cy, 1.0f};
            mode = (sub == 2 || sub == 0) ? 1 : 0;
            if (contains(name, "Concrete_Blocks")) mode = 2;
            if (sub == 5 || sub == 6 || sub == 9 || sub == 4) instance = true;
            break;
        }
        case ProceduralTextureFamily::Tile: {
            const float cx = std::clamp(std::round(ps * std::clamp(aspect, 0.5f, 1.8f) * 0.6f),
                                        2.0f, 12.0f);
            const float cy = std::clamp(std::round(ps * 0.6f), 2.0f, 12.0f);
            counts = {cx, cy, 1.0f};
            mode = (sub == 2 || sub == 3 || sub == 4) ? 1 : 0;
            if (sub == 2 || sub == 4) counts.y = std::max(1.0f, std::round(cy * 0.5f));
            if (contains(name, "Wood_012")) mode = 2;
            break;
        }
        case ProceduralTextureFamily::Ground: {
            if (sub == 2 || sub == 3) { counts = {4.0f, 4.0f, 1.0f}; instance = true; }
            else if (sub == 1) counts = {2.0f, 2.0f, 1.0f};
            else counts = {1.0f, 1.0f, 1.0f};
            if (contains(name, "Wet_002") || contains(name, "Wet_003"))
                counts = {2.0f, 2.0f, 1.0f};
            break;
        }
        case ProceduralTextureFamily::Grass: {
            const float n = std::clamp(std::round(ps * 0.9f), 3.0f, 9.0f);
            counts = {n, n, 1.0f};
            jitter = std::max(jitter, 0.78f);
            instance = true;
            break;
        }
        case ProceduralTextureFamily::Rock: {
            const float n = sub == 6 || sub == 0 ? 3.0f : 4.0f;
            counts = {n, n, 1.0f};
            instance = true;
            break;
        }
        case ProceduralTextureFamily::Sand: {
            counts = {1.0f, 1.0f, 1.0f};
            break;
        }
        case ProceduralTextureFamily::Mud: {
            counts = {4.0f, 4.0f, 1.0f};
            mode = 0;
            instance = sub == 2;
            break;
        }
        case ProceduralTextureFamily::Gravel: {
            const float n = sub == 2 ? 6.0f : 5.0f;
            counts = {n, n, 1.0f};
            jitter = std::max(jitter, 0.85f);
            instance = true;
            break;
        }
        case ProceduralTextureFamily::Wood: {
            if (sub == 8) {  // hex wood tiles
                counts = {std::clamp(std::round(ps * 0.55f), 2.0f, 10.0f),
                          std::clamp(std::round(ps * 0.55f), 2.0f, 10.0f), 1.0f};
                mode = 2;
            } else if (sub == 7) {
                counts = {2.0f, 2.0f, 1.0f};
            } else {
                const float planks = std::clamp(std::round(ps * 0.85f), 3.0f, 10.0f);
                if (contains(name, "floor_004") || contains(name, "floor_002"))
                    counts = {1.0f, planks, 1.0f};
                else
                    counts = {planks, 1.0f, 1.0f};
                mode = 0;
                rz = 0.0f;
            }
            break;
        }
        case ProceduralTextureFamily::Bark: {
            const float n = sub == 2 ? 2.0f : 4.0f;
            counts = {n, std::max(1.0f, n * 0.75f), 1.0f};
            mode = (sub == 4 || sub == 6) ? 1 : 0;
            instance = sub == 3 || sub == 6;
            break;
        }
        case ProceduralTextureFamily::Metal: {
            const float n = sub == 10 ? 6.0f : std::clamp(std::round(ps * 0.55f), 2.0f, 8.0f);
            counts = {n, n, 1.0f};
            if (sub == 10) mode = 1;
            if (sub == 5) mode = 2;
            if (sub == 2 && contains(name, "Sci-fi")) counts = {2.0f, 2.0f, 1.0f};
            break;
        }
        case ProceduralTextureFamily::Coating: {
            counts = {1.0f, 1.0f, 1.0f};
            if (sub == 4) { counts = {4.0f, 4.0f, 1.0f}; }  // linoleum squares
            break;
        }
        case ProceduralTextureFamily::Organic: {
            if (sub == 1) {  // cellular abstract / alien metal cells
                const float n = 4.0f;
                counts = {n, n, 1.0f};
                instance = true;
            } else if (sub == 9) {
                counts = {2.0f, 2.0f, 1.0f};
                mode = 3;
            } else if (sub == 8) {
                counts = {3.0f, 3.0f, 1.0f};
                mode = 1;
            } else if (sub == 5 || sub == 6) {
                counts = {3.0f, 3.0f, 1.0f};
                instance = true;
            } else {
                counts = {2.0f, 2.0f, 1.0f};
            }
            break;
        }
        case ProceduralTextureFamily::Count:
            break;
    }
    if (counts.x < 0.25f) counts.x = 1.0f;
    if (counts.y < 0.25f) counts.y = 1.0f;
    if (counts.z < 0.25f) counts.z = 1.0f;
    const Op repeatOp = instance ? Op::Instance : Op::Repeat;
    const uint32_t repeat = b.add(
        repeatOp, 0u, kProceduralSdfNoInput, kProceduralSdfNoInput, 0u,
        v4(counts.x, counts.y, counts.z, jitter),
        v4(0.5f, static_cast<float>(mode),
           static_cast<float>(base) * 0.017f + 0.13f,
           static_cast<float>((base * 29u) % 251u) * 0.1f),
        static_cast<uint32_t>(base * 173u + 11u));
    domainOut = repeat != kProceduralSdfNoInput ? repeat : transform;
}

void addNoiseLayers(Builder& b, uint32_t& current) {
    const ProceduralTextureFamily fam =
        b.info ? b.info->family : ProceduralTextureFamily::Ground;
    const uint32_t sub = b.info ? b.info->defaultSubtype : 0u;
    const ProceduralTextureSettings& s = b.settings;
    const uint32_t base = b.base;
    const char* name = b.metrics.name;
    const float macro = std::clamp(pos(s.macroScale, 1.5f), 1.0f, 16.0f);
    const float medium = std::clamp(pos(s.detailScale, 4.0f), 2.0f, 32.0f);
    const float micro = std::clamp(pos(s.grainScale, 18.0f), 6.0f, 64.0f);
    const float aspect = std::clamp(pos(s.patternAspect, 1.0f), 0.35f, 3.0f);

    auto pickNoise = [&](int scale, int variant) -> Op {
        // Family/subtype-aware noise palette with deterministic per-pack
        // variation (variant derived from base index/scale).
        if (fam == ProceduralTextureFamily::Wood || fam == ProceduralTextureFamily::Bark) {
            if (scale == 0) return (variant & 1) ? Op::NoiseDirectional : Op::NoiseAnisotropic;
            if (scale == 1) return (variant & 1) ? Op::NoiseFbm : Op::NoiseRidged;
            return (variant % 3 == 0) ? Op::NoiseWorley : Op::NoisePerlin;
        }
        if (fam == ProceduralTextureFamily::Metal || fam == ProceduralTextureFamily::Coating) {
            if (scale == 0) return (variant & 1) ? Op::NoiseDirectional : Op::NoiseFbm;
            if (scale == 1) return (variant & 1) ? Op::NoiseTurbulence : Op::NoisePerlin;
            return (variant % 3 == 0) ? Op::NoiseWorley : Op::NoiseTurbulence;
        }
        if (fam == ProceduralTextureFamily::Rock || fam == ProceduralTextureFamily::Masonry ||
            fam == ProceduralTextureFamily::Tile) {
            if (scale == 0) return (variant & 1) ? Op::NoiseRidged : Op::NoiseFbm;
            if (scale == 1) return (variant & 1) ? Op::NoiseFbm : Op::NoiseTurbulence;
            return (variant % 3 == 0) ? Op::NoiseWorley : Op::NoisePerlin;
        }
        if (fam == ProceduralTextureFamily::Sand) {
            if (scale == 0) return Op::NoiseWave;
            if (scale == 1) return (variant & 1) ? Op::NoiseFbm : Op::NoiseWave;
            return Op::NoisePerlin;
        }
        if (fam == ProceduralTextureFamily::Organic) {
            if (sub == 5 || sub == 6) {
                if (scale == 0) return Op::NoiseRidged;
                if (scale == 1) return Op::NoiseFbm;
                return Op::NoiseTurbulence;
            }
            if (sub == 1 || contains(name, "Cellular") || contains(name, "Alien"))
                return scale == 0 ? Op::NoiseVoronoi
                                  : (scale == 1 ? Op::NoiseWorley : Op::NoisePerlin);
            if (sub == 8 || sub == 9 || contains(name, "Abstract"))
                return scale == 0 ? Op::NoiseWave
                                  : (scale == 1 ? Op::NoiseFbm : Op::NoisePerlin);
            return scale == 0 ? Op::NoiseFbm
                              : (scale == 1 ? Op::NoiseRidged : Op::NoisePerlin);
        }
        // Ground / Grass / Mud / Gravel
        if (scale == 0) return (variant % 3 == 0) ? Op::NoiseRidged : Op::NoiseFbm;
        if (scale == 1) return (variant % 2 == 0) ? Op::NoiseTurbulence : Op::NoiseFbm;
        return (variant % 3 == 0) ? Op::NoiseWorley : Op::NoisePerlin;
    };

    const uint32_t variant = (base * 2654435761u) >> 24;
    (void)pickNoise;  // Silence unused lambda warning in some configurations.
    for (int scale = 0; scale < 3; ++scale) {
        Op op = pickNoise(scale, static_cast<int>((variant + static_cast<uint32_t>(scale) * 37u) % 3u));
        if (fam == ProceduralTextureFamily::Organic && sub == 5 && scale == 0)
            op = Op::NoiseWorley;
        const float baseFreq = scale == 0 ? std::max(1.0f, std::round(macro * 0.55f))
                              : scale == 1 ? std::max(2.0f, std::round(medium * 0.7f))
                                           : std::max(4.0f, std::round(micro * 0.55f));
        float fx = baseFreq;
        float fy = baseFreq;
        float fz = baseFreq;
        if (op == Op::NoiseDirectional) {
            fx = std::max(2.0f, std::round(baseFreq * (1.0f + aspect)));
            fy = std::max(1.0f, std::round(baseFreq * 0.35f));
            fz = std::max(1.0f, std::round(baseFreq * 0.5f));
        } else if (op == Op::NoiseAnisotropic) {
            fx = std::max(2.0f, std::round(baseFreq * 1.8f));
            fy = std::max(1.0f, std::round(baseFreq * 0.45f));
            fz = std::max(1.0f, std::round(baseFreq * 0.8f));
        }
        fx = std::clamp(fx, 1.0f, 48.0f);
        fy = std::clamp(fy, 1.0f, 48.0f);
        fz = std::clamp(fz, 1.0f, 48.0f);
        const float amp = (scale == 0 ? 0.070f : scale == 1 ? 0.038f : 0.018f) *
                          std::clamp(s.bumpAmplitude, 0.1f, 2.0f) *
                          (0.65f + b.metrics.heightStd * 1.4f);
        const uint32_t idx = b.add(
            op, scale == 0 ? 1u : 0u, current, kProceduralSdfNoInput,
            static_cast<uint32_t>(scale),
            v4(fx, fy, fz, amp),
            v4(scale == 0 ? 3.0f : (scale == 1 ? 2.0f : 1.0f),
               sat(s.warp * 0.8f + 0.15f),
               (static_cast<float>(base % 13u) - 6.0f) * 0.035f,
               static_cast<float>((base * 41u + scale * 19u) % 997u) * 0.1f),
            static_cast<uint32_t>(base * 211u + scale * 31u + 5u));
        if (idx != kProceduralSdfNoInput) current = idx;
    }
}

void addDisplacement(Builder& b, uint32_t& current) {
    const ProceduralTextureFamily fam =
        b.info ? b.info->family : ProceduralTextureFamily::Ground;
    const uint32_t sub = b.info ? b.info->defaultSubtype : 0u;
    const ProceduralTextureSettings& s = b.settings;
    const char* name = b.metrics.name;
    const uint32_t base = b.base;
    Op op = Op::Erosion;
    uint32_t level = 1u;
    float strength = 0.25f + s.erosion * 0.55f;
    float freq = 4.0f;
    float width = 0.25f;
    if (fam == ProceduralTextureFamily::Rock && (sub == 0 || sub == 6)) {
        op = Op::Strata;
        strength = 0.35f + s.strataScale * 0.04f;
        freq = std::clamp(std::round(s.strataScale), 1.0f, 16.0f);
        level = 0u;
    } else if (fam == ProceduralTextureFamily::Rock) {
        op = (sub == 1 || sub == 5) ? Op::Fracture : Op::Erosion;
        freq = std::clamp(std::round(s.detailScale), 2.0f, 24.0f);
        width = 0.18f + s.crackAmount * 0.35f;
    } else if (fam == ProceduralTextureFamily::Mud ||
               (fam == ProceduralTextureFamily::Coating &&
                (sub == 2 || sub == 3 || contains(name, "Plaster_001")))) {
        op = Op::Fracture;
        strength = 0.30f + s.crackAmount * 0.65f;
        freq = std::clamp(std::round(s.detailScale * 0.8f), 2.0f, 20.0f);
        width = 0.10f + s.jointWidth;
    } else if (fam == ProceduralTextureFamily::Masonry ||
               fam == ProceduralTextureFamily::Tile) {
        op = contains(name, "Stone_Tiles_006") || contains(name, "Tiles_Stone_006")
                 ? Op::Terrace
                 : (contains(name, "Rough") ? Op::Erosion : Op::Terrace);
        strength = 0.22f + s.erosion * 0.40f;
        freq = std::clamp(std::round(std::max(2.0f, s.detailScale * 0.75f)), 2.0f, 20.0f);
        width = 0.18f + s.bevel * 0.25f;
    } else if (fam == ProceduralTextureFamily::Wood ||
               fam == ProceduralTextureFamily::Bark) {
        op = contains(name, "Rough") || contains(name, "Bark_00") ? Op::Erosion : Op::Terrace;
        strength = 0.25f + s.edgeWear * 0.45f;
        freq = std::clamp(std::round(std::max(2.0f, s.fiberScale * 0.5f)), 2.0f, 24.0f);
        width = 0.12f + s.crackAmount * 0.30f;
    } else if (fam == ProceduralTextureFamily::Organic) {
        if (sub == 4) { op = Op::Fracture; freq = 4.0f; width = 0.12f; }
        else if (sub == 5 || sub == 6) { op = Op::Strata; level = 1u; freq = 3.0f; }
        else { op = (sub == 1 || sub == 2 || sub == 8 || sub == 9) ? Op::Terrace : Op::Erosion; }
        strength = 0.25f + s.erosion * 0.45f;
    } else if (fam == ProceduralTextureFamily::Sand) {
        op = Op::Terrace;
        strength = 0.20f + s.grainScale * 0.004f;
        freq = 3.0f;
        width = 0.30f;
    } else if (fam == ProceduralTextureFamily::Sand) {
        op = Op::Erosion;
    }
    const uint32_t idx = b.addScalar(
        op, 0u, current, level, strength, std::clamp(freq, 1.0f, 32.0f),
        width, static_cast<float>(base) * 0.37f + 0.2f,
        static_cast<float>(b.metrics.heightStd + b.metrics.cavityStrength) * 0.25f,
        sat(s.patternAspect - 1.0f));
    if (idx != kProceduralSdfNoInput) current = idx;
}

void addRealism(Builder& b, uint32_t& current) {
    const ProceduralTextureFamily fam =
        b.info ? b.info->family : ProceduralTextureFamily::Ground;
    const ProceduralTextureSettings& s = b.settings;
    const ProceduralTextureSourceMetrics& m = b.metrics;
    const char* name = m.name;
    const uint32_t base = b.base;
    const bool wetFlag = hasSourceFlag(m.flags, ProceduralTextureSourceFlag::WetTarget);
    const bool puddle = hasSourceFlag(m.flags, ProceduralTextureSourceFlag::PuddleTarget);
    const bool crevice = hasSourceFlag(m.flags, ProceduralTextureSourceFlag::CreviceWaterTarget);
    const bool lava = hasSourceFlag(m.flags, ProceduralTextureSourceFlag::NonWaterFluid) ||
                      contains(name, "Lava");
    const bool frozen = hasSourceFlag(m.flags, ProceduralTextureSourceFlag::FrozenSnow) ||
                        contains(name, "Snow");
    const bool metal = fam == ProceduralTextureFamily::Metal ||
                       contains(name, "Metal") || contains(name, "Sci-fi") ||
                       contains(name, "Sci-Fi");
    const bool crystal = contains(name, "Crystal") || contains(name, "Sapphire");
    const bool wood = fam == ProceduralTextureFamily::Wood ||
                      fam == ProceduralTextureFamily::Bark;

    struct Candidate {
        Op op;
        uint32_t material;
        uint32_t level;
        float strength;
        float freq;
        float width;
        float bias;
        float priority;
    };
    std::vector<Candidate> cand;
    const float detail = std::clamp(pos(s.detailScale, 4.0f), 2.0f, 32.0f);
    const float macro = std::clamp(pos(s.macroScale, 1.5f), 1.0f, 16.0f);
    const float grain = std::clamp(pos(s.grainScale, 18.0f), 4.0f, 64.0f);
    auto push = [&](Op op, uint32_t mat, uint32_t level, float strength,
                    float freq, float width, float bias, float priority) {
        cand.push_back({op, mat, level, sat(strength), std::clamp(freq, 1.0f, 48.0f),
                        std::clamp(width, 0.02f, 2.0f), bias, priority});
    };

    // Base weathering / edge aging is always present so every graph has at
    // least one realism operator.
    if (wood || fam == ProceduralTextureFamily::Metal) {
        push(Op::RealismDirectionalWear, 5u, 1u,
             std::max(0.28f, s.edgeWear + 0.25f), detail,
             std::max(0.12f, s.fiberScale * 0.04f), 0.15f, 8.0f);
    } else if (fam == ProceduralTextureFamily::Rock ||
               fam == ProceduralTextureFamily::Masonry ||
               fam == ProceduralTextureFamily::Tile ||
               fam == ProceduralTextureFamily::Coating) {
        push(Op::RealismWeathering, 2u, 1u,
             std::max(0.25f, s.erosion * 0.7f + m.gradientRms * 0.006f),
             detail * 0.8f, 0.28f, m.cavityStrength * 0.35f, 8.5f);
    } else {
        push(Op::RealismWeathering, 2u, 1u,
             std::max(0.22f, s.erosion * 0.6f + 0.12f), detail * 0.75f,
             0.30f, 0.10f, 8.5f);
    }
    if (s.edgeWear > 0.12f || metal || fam == ProceduralTextureFamily::Tile) {
        push(Op::RealismEdgeWear, 5u, 2u, 0.20f + s.edgeWear * 0.65f,
             grain * 0.7f, 0.16f + s.bevel * 0.20f, 0.2f,
             6.0f + static_cast<float>(base % 5u) * 0.05f);
    }
    if (s.crackAmount > 0.10f || fam == ProceduralTextureFamily::Mud ||
        contains(name, "Cracked") || contains(name, "Asphalt") ||
        contains(name, "Rock") || contains(name, "Stone_Path") ||
        contains(name, "Plaster_001") || contains(name, "Bark")) {
        push(Op::RealismCracks, 2u, 1u,
             0.18f + s.crackAmount * 0.85f + m.cavityStrength * 0.12f,
             detail * 0.9f, 0.05f + s.jointWidth * 0.9f, 0.3f,
             7.4f + static_cast<float>(base % 3u) * 0.05f);
    }
    if (s.mossAmount > 0.08f || contains(name, "Moss") || contains(name, "Forest") ||
        contains(name, "Roof") || contains(name, "Bark_003") ||
        contains(name, "Bark_006")) {
        push(Op::RealismMoss, 3u, 2u,
             std::max(0.25f, s.mossAmount * 0.9f + s.accentAmount * 0.25f),
             detail * 1.15f, 0.24f, 0.25f + m.cavityStrength * 0.20f,
             7.0f + static_cast<float>(base % 4u) * 0.04f);
    }
    if (wetFlag || crevice || puddle || s.wetness > 0.02f) {
        push(Op::RealismWetFilm, 4u, 1u,
             std::max(s.wetness, m.wetnessTarget) * 0.92f + 0.08f,
             detail * 0.9f, 0.28f, crevice ? 0.42f : 0.18f,
             9.4f + m.wetnessTarget * 0.4f);
        if (puddle || (wetFlag && m.wetnessTarget >= 0.80f &&
                       (contains(name, "Wet_002") || contains(name, "Wet_003")))) {
            push(Op::RealismPuddles, 4u, 0u,
                 m.wetnessTarget, macro * 0.8f, 0.26f, 0.55f,
                 9.8f + m.wetnessTarget * 0.3f);
        }
    }
    if (lava) {
        push(Op::RealismLava, 5u, 1u, 1.0f, detail * 0.35f, 0.16f, 0.4f, 10.0f);
    }
    if (crystal) {
        push(Op::RealismMineral, 5u, 1u, 0.65f + s.glaze * 0.3f,
             detail * 0.6f, 0.14f, 0.35f, 9.3f);
    }
    if (metal && !crystal) {
        if (contains(name, "Rust") || contains(name, "Greeble") ||
            (base % 3u) == 0u)
            push(Op::RealismRust, 5u, 1u, 0.25f + s.porosity * 0.4f + s.wetness * 0.2f,
                 detail, 0.25f, 0.30f, 7.8f);
        else
            push(Op::RealismCorrosion, 5u, 2u,
                 0.20f + s.porosity * 0.55f + m.cavityStrength * 0.15f,
                 grain * 0.65f, 0.18f, 0.25f, 7.8f);
        push(Op::RealismManufacturingDefects, 2u, 2u,
             0.18f + s.porosity * 0.30f + s.edgeWear + s.bevel * 0.2f,
             grain * 0.55f, 0.12f, 0.18f, 6.6f);
    } else if (fam == ProceduralTextureFamily::Tile ||
               fam == ProceduralTextureFamily::Masonry ||
               fam == ProceduralTextureFamily::Coating ||
               contains(name, "Sci")) {
        push(Op::RealismManufacturingDefects, 2u, 2u,
             0.14f + s.porosity * 0.35f + s.bevel * 0.2f,
             grain * 0.6f, 0.10f + s.jointWidth * 0.5f, 0.20f,
             6.3f + static_cast<float>(base % 4u) * 0.04f);
    }
    if (fam == ProceduralTextureFamily::Gravel ||
        fam == ProceduralTextureFamily::Rock ||
        fam == ProceduralTextureFamily::Masonry ||
        fam == ProceduralTextureFamily::Coating ||
        fam == ProceduralTextureFamily::Ground ||
        fam == ProceduralTextureFamily::Mud ||
        fam == ProceduralTextureFamily::Grass) {
        push(Op::RealismInclusions, 1u, 1u,
             0.16f + s.secondaryMix * 0.28f + m.roughnessHighFraction * 0.12f,
             detail * 1.2f, 0.20f, 0.30f, 6.0f + static_cast<float>(base % 3u) * 0.05f);
    }
    if ((fam == ProceduralTextureFamily::Ground ||
         fam == ProceduralTextureFamily::Mud ||
         fam == ProceduralTextureFamily::Gravel ||
         fam == ProceduralTextureFamily::Grass ||
         fam == ProceduralTextureFamily::Sand) && !frozen) {
        push(Op::RealismSediment, 2u, 1u,
             0.16f + (1.0f - m.heightMean) * 0.20f + s.wetness * 0.18f,
             detail * 0.7f, 0.24f, 0.35f, 5.6f);
    }
    if (fam == ProceduralTextureFamily::Masonry ||
        fam == ProceduralTextureFamily::Tile ||
        fam == ProceduralTextureFamily::Wood ||
        fam == ProceduralTextureFamily::Bark ||
        contains(name, "Stone_Path")) {
        push(Op::RealismCavityDirt, 2u, 2u,
             0.15f + s.jointFraction * 0.004f + m.cavityStrength * 0.18f,
             detail, 0.18f, 0.4f, 5.8f + static_cast<float>(base % 4u) * 0.04f);
    }

    std::sort(cand.begin(), cand.end(), [](const Candidate& ca, const Candidate& cb) {
        if (ca.priority != cb.priority) return ca.priority > cb.priority;
        return static_cast<uint32_t>(ca.op) < static_cast<uint32_t>(cb.op);
    });

    // Node budget leaves room for the final material tint node.
    const size_t maxRealism = std::min<size_t>(5u, 22u - b.graph.nodes.size());
    size_t added = 0u;
    for (const Candidate& c : cand) {
        if (added >= maxRealism) break;
        // Keep one guaranteed base weathering; skip duplicates of the same op
        // and avoid piling too many overlapping wet overlays.
        bool duplicate = false;
        for (uint32_t i = 0; i <= current && i < b.graph.nodes.size(); ++i) {
            if (b.graph.nodes[i].op == c.op) { duplicate = true; break; }
        }
        if (duplicate) continue;
        const uint32_t idx = b.add(
            c.op, c.material, current, kProceduralSdfNoInput, c.level,
            v4(c.strength, c.freq, c.width,
               static_cast<float>((base * 59u + added * 17u) % 991u) * 0.1f),
            v4(static_cast<float>(base % 7u) * 0.05f, 0.55f, c.bias, 0.55f),
            static_cast<uint32_t>(base * 307u + added * 43u + 9u));
        if (idx == kProceduralSdfNoInput) break;
        current = idx;
        ++added;
    }
    // Guarantee at least one realism operator even for unusual future packs.
    if (added == 0u && b.graph.nodes.size() < kProceduralSdfGraphMaxNodes) {
        const uint32_t idx = b.addScalar(
            Op::RealismWeathering, 2u, current, 1u, 0.30f, detail, 0.25f,
            static_cast<float>(base) * 0.21f + 0.4f, 0.1f);
        if (idx != kProceduralSdfNoInput) current = idx;
    }
}

// Helper: build per-family primary + secondary geometry + CSG nodes.
void addGeometry(Builder& b, uint32_t& current) {
    const ProceduralTextureFamily fam =
        b.info ? b.info->family : ProceduralTextureFamily::Ground;
    const uint32_t sub = b.info ? b.info->defaultSubtype : 0u;
    const ProceduralTextureSettings& s = b.settings;
    const ProceduralTextureSourceMetrics& m = b.metrics;
    const char* name = m.name;
    const uint32_t base = b.base;
    const float aspect = std::clamp(pos(s.patternAspect, 1.0f), 0.35f, 3.0f);
    const float bevel = std::clamp(s.bevel * 0.35f + 0.015f, 0.005f, 0.12f);

    Op primaryOp = Op::RoundBox;
    std::array<float, 4> pa = v4(0.42f, 0.36f, 0.42f, bevel);
    std::array<float, 4> pb = v4(1.0f, 0.0f, 0.0f,
                                 static_cast<float>((base * 23u) % 101u) * 0.01f);
    Op secondaryOp = Op::Pebble;
    std::array<float, 4> sa = v4(0.24f, 0.18f, 0.24f, 0.35f);
    std::array<float, 4> sb = v4(0.35f, 0.2f, 0.0f, 0.15f);
    Op csgOp = Op::CsgMaterialUnion;
    uint32_t primaryMat = 0u;
    uint32_t secondaryMat = 1u;
    bool addThird = false;
    Op thirdOp = Op::Blade;
    std::array<float, 4> ta = v4(0.08f, 0.4f, 0.06f, 0.3f);
    uint32_t thirdMat = 2u;

    switch (fam) {
        case ProceduralTextureFamily::Masonry: {
            primaryOp = (sub == 0 || sub == 2 || sub == 10) ? Op::Brick : Op::RoundBox;
            if (sub == 6 || sub == 5 || sub == 9 || sub == 4) primaryOp = Op::Pebble;
            if (contains(name, "Portuguese_Floor")) primaryOp = Op::RoundBox;
            const float bx = std::min(0.47f, 0.43f * std::clamp(aspect, 0.65f, 1.6f));
            pa = v4(bx, 0.41f, 0.44f, bevel);
            pb = v4(std::clamp(s.cellJitter, 0.0f, 1.0f), 0.0f, 0.0f,
                    static_cast<float>(base) * 0.017f);
            if (s.technique == ProceduralCompositionTechnique::Intersection ||
                contains(name, "Stone_Tiles_004")) {
                secondaryOp = Op::RoundBox;
                sa = v4(bx * 0.72f, 0.30f, 0.30f, 0.02f);
                sb = v4(0.0f, 0.0f, 0.08f, 0.0f);
                secondaryMat = 2u;
                csgOp = Op::CsgSubtraction;
            } else if (sub == 6 || sub == 5 || sub == 9 || sub == 4 ||
                       contains(name, "Stone_Path") || contains(name, "Wall_Stone_027") ||
                       contains(name, "Stone_Floor_003")) {
                secondaryOp = Op::Pebble;
                sa = v4(0.28f, 0.20f, 0.30f, 0.45f);
                sb = v4(0.40f, 0.15f, 0.05f, 0.25f);
                csgOp = Op::CsgMaterialUnion;
            } else {
                secondaryOp = contains(name, "Concrete") ? Op::HexPrism : Op::RoundBox;
                sa = v4(bx * 0.64f, 0.20f, 0.30f, 0.03f);
                sb = v4(1.0f, 0.0f, 0.10f, 0.0f);
                csgOp = Op::CsgUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Tile: {
            if (sub == 2 || sub == 4) {
                primaryOp = Op::RoundBox;
                pa = v4(std::min(0.46f, 0.38f * aspect), 0.42f, 0.44f, 0.02f);
                secondaryOp = sub == 4 ? Op::Capsule : Op::Cylinder;
                sa = v4(0.34f, 0.36f, 0.24f, 0.02f);
                sb = v4(0.0f, 0.0f, 0.0f, 0.0f);
                csgOp = Op::CsgIntersection;
                secondaryMat = 0u;
            } else if (sub == 5) {
                primaryOp = Op::Plank;
                pa = v4(0.40f, 0.44f, 0.20f, 0.025f);
                secondaryOp = Op::Pebble;
                sa = v4(0.22f, 0.16f, 0.18f, 0.35f);
                sb = v4(0.3f, 0.15f, 0.05f, 0.1f);
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 6 || sub == 7 || sub == 12) {
                primaryOp = Op::RoundBox;
                pa = v4(0.44f, 0.43f, 0.44f, std::max(0.012f, bevel * 0.7f));
                const bool patch = sub == 12;
                secondaryOp = patch ? Op::Box : (sub == 7 ? Op::Torus : Op::Ellipsoid);
                sa = patch ? v4(0.24f, 0.24f, 0.06f, 0.0f)
                           : (sub == 7 ? v4(0.24f, 0.08f, 0.0f, 0.0f)
                                       : v4(0.26f, 0.26f, 0.08f, 0.0f));
                sb = v4(0.0f, 0.0f, 0.12f, 0.0f);
                secondaryMat = patch ? 1u : 1u;
                csgOp = (s.technique == ProceduralCompositionTechnique::Intersection)
                            ? Op::CsgSubtraction : Op::CsgMaterialUnion;
            } else if (sub == 3) {
                primaryOp = Op::RoundBox;
                pa = v4(0.43f, 0.43f, 0.43f, bevel);
                secondaryOp = Op::RoundBox;
                sa = v4(0.36f, 0.08f, 0.36f, 0.015f);
                sb = v4(0.0f, 0.0f, 0.10f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else {
                primaryOp = sub == 1 ? Op::Brick : Op::RoundBox;
                pa = v4(std::min(0.46f, 0.42f * std::clamp(aspect, 0.7f, 1.5f)),
                        0.42f, 0.44f, bevel);
                secondaryOp = Op::RoundBox;
                sa = v4(0.28f, 0.16f, 0.28f, 0.02f);
                sb = v4(0.0f, 0.0f, 0.08f, 0.0f);
                secondaryMat = (s.technique == ProceduralCompositionTechnique::Intersection)
                                   ? 2u : 1u;
                csgOp = (s.technique == ProceduralCompositionTechnique::Intersection)
                            ? Op::CsgSubtraction : Op::CsgUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Ground: {
            primaryOp = Op::RoundBox;
            pa = v4(0.52f, 0.50f, 0.52f, 0.035f);
            pb = v4(1.0f, 0.0f, 0.0f, 0.0f);
            if (sub == 3 || (sub == 2 && contains(name, "Dead"))) {
                secondaryOp = Op::Leaf;
                sa = v4(0.30f, 0.06f, 0.20f, 0.0f);
                sb = v4(0.35f, 0.30f, 0.05f, 0.1f);
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 5) {
                secondaryOp = Op::Ellipsoid;
                sa = v4(0.34f, 0.10f, 0.34f, 0.0f);
                sb = v4(0.0f, 0.2f, 0.10f, 0.0f);
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 6 || sub == 2) {
                secondaryOp = Op::Pebble;
                sa = v4(0.26f, 0.17f, 0.26f, 0.35f);
                sb = v4(0.4f, 0.2f, 0.10f, 0.2f);
                secondaryMat = sub == 6 ? 3u : 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 4) {
                secondaryOp = Op::Ellipsoid;
                sa = v4(0.34f, 0.10f, 0.34f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.0f, 0.0f);
                secondaryMat = 2u;
                csgOp = Op::CsgMaterialUnion;
            } else {
                secondaryOp = Op::Pebble;
                sa = v4(0.20f, 0.14f, 0.20f, 0.30f);
                sb = v4(0.35f, 0.2f, 0.06f, 0.15f);
                csgOp = Op::CsgMaterialUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Grass: {
            primaryOp = Op::RoundBox;
            pa = v4(0.54f, 0.50f, 0.54f, 0.03f);
            secondaryOp = Op::Blade;
            const float lean = sub == 3 ? 0.28f : (sub == 1 ? 0.14f : 0.20f);
            sa = v4(0.055f, 0.46f, 0.045f, 0.0f);
            sb = v4(lean, 0.12f, 0.04f, 0.2f);
            csgOp = Op::CsgUnion;
            addThird = true;
            thirdOp = Op::Blade;
            ta = v4(0.045f, 0.38f, 0.040f, 0.0f);
            thirdMat = 2u;
            break;
        }
        case ProceduralTextureFamily::Rock: {
            primaryOp = (sub == 0 || sub == 6) ? Op::FracturedSolid
                       : (sub == 8 ? Op::Pebble : Op::FracturedSolid);
            pa = v4(std::min(0.47f, 0.42f * std::clamp(aspect, 0.7f, 1.5f)),
                    0.39f, 0.43f, 0.24f);
            pb = v4(static_cast<float>(base % 7u) * 0.08f, 0.0f, 0.0f, 0.2f);
            secondaryOp = (sub == 8 || sub == 1 || sub == 5) ? Op::Pebble : Op::Ellipsoid;
            sa = v4(0.25f, 0.16f, 0.24f, 0.38f);
            sb = v4(0.4f, 0.15f, 0.08f, 0.25f);
            secondaryMat = 1u;
            csgOp = (sub == 0 || sub == 6) ? Op::CsgMaterialUnion : Op::CsgSmoothUnion;
            break;
        }
        case ProceduralTextureFamily::Sand: {
            primaryOp = Op::RoundBox;
            pa = v4(0.52f, 0.50f, 0.52f, 0.015f);
            secondaryOp = sub == 2 ? Op::Pebble : Op::Ellipsoid;
            sa = sub == 2 ? v4(0.18f, 0.10f, 0.16f, 0.32f)
                          : v4(0.28f, 0.055f, 0.24f, 0.0f);
            sb = v4(0.3f, 0.1f, 0.04f, 0.05f);
            secondaryMat = 1u;
            csgOp = Op::CsgMaterialUnion;
            break;
        }
        case ProceduralTextureFamily::Mud: {
            primaryOp = Op::RoundBox;
            pa = v4(0.42f, 0.36f, 0.42f, std::max(0.03f, bevel));
            secondaryOp = sub == 2 ? Op::Pebble : Op::Box;
            sa = sub == 2 ? v4(0.25f, 0.17f, 0.24f, 0.35f)
                          : v4(0.08f, 0.42f, 0.42f, 0.0f);
            sb = v4(0.4f, 0.15f, 0.06f, 0.1f);
            secondaryMat = sub == 2 ? 1u : 2u;
            csgOp = sub == 2 ? Op::CsgMaterialUnion : Op::CsgSubtraction;
            break;
        }
        case ProceduralTextureFamily::Gravel: {
            primaryOp = Op::Pebble;
            pa = v4(0.31f, 0.24f, 0.31f, sub == 1 ? 0.65f : 0.35f);
            pb = v4(0.45f, 0.15f, 0.0f, 0.25f);
            secondaryOp = Op::Pebble;
            sa = v4(0.20f, 0.15f, 0.20f, sub == 1 ? 0.55f : 0.25f);
            sb = v4(0.35f, 0.18f, 0.10f, 0.18f);
            secondaryMat = 1u;
            csgOp = Op::CsgMaterialUnion;
            break;
        }
        case ProceduralTextureFamily::Wood: {
            if (sub == 8) {
                primaryOp = Op::HexPrism;
                pa = v4(0.42f, 0.42f, 0.42f, 0.02f);
                secondaryOp = Op::Cylinder;
                sa = v4(0.10f, 0.44f, 0.0f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.08f, 0.0f);
                secondaryMat = 2u;
                csgOp = Op::CsgSubtraction;
            } else if (sub == 7 || contains(name, "Wood_015") || contains(name, "Wood_007")) {
                primaryOp = contains(name, "Wood_007") ? Op::Plank : Op::RoundBox;
                pa = contains(name, "Wood_007") ? v4(0.42f, 0.44f, 0.24f, 0.02f)
                                                 : v4(0.50f, 0.50f, 0.50f, 0.02f);
                secondaryOp = contains(name, "Wood_007") ? Op::Torus : Op::Ellipsoid;
                sa = contains(name, "Wood_007") ? v4(0.13f, 0.045f, 0.0f, 0.0f)
                                                 : v4(0.30f, 0.08f, 0.24f, 0.0f);
                sb = v4(0.35f, 0.15f, 0.06f, 0.1f);
                secondaryMat = 2u;
                csgOp = contains(name, "Wood_007") ? Op::CsgSubtraction : Op::CsgMaterialUnion;
            } else {
                primaryOp = Op::Plank;
                pa = contains(name, "floor_004") || contains(name, "floor_002")
                         ? v4(0.46f, 0.31f, 0.44f, 0.018f)
                         : v4(0.31f, 0.46f, 0.44f, 0.018f);
                secondaryOp = (contains(name, "Planks_008") || (base % 2u) == 0u)
                                  ? Op::Torus : Op::Ellipsoid;
                sa = secondaryOp == Op::Torus ? v4(0.11f, 0.035f, 0.0f, 0.0f)
                                               : v4(0.16f, 0.07f, 0.16f, 0.0f);
                sb = v4(0.35f, 0.15f, 0.06f, 0.1f);
                secondaryMat = 2u;
                csgOp = Op::CsgMaterialUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Bark: {
            if (sub == 2) {
                primaryOp = Op::RoundBox;
                pa = v4(0.50f, 0.50f, 0.50f, 0.03f);
                secondaryOp = Op::Capsule;
                sa = v4(0.05f, 0.40f, 0.07f, 0.05f);
                sb = v4(0.2f, 0.1f, 0.05f, 0.1f);
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 3) {
                primaryOp = Op::Pebble;
                pa = v4(0.34f, 0.13f, 0.30f, 0.45f);
                pb = v4(0.4f, 0.2f, 0.0f, 0.2f);
                secondaryOp = Op::Capsule;
                sa = v4(0.06f, 0.42f, 0.07f, 0.04f);
                sb = v4(0.2f, 0.12f, 0.04f, 0.15f);
                secondaryMat = 2u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 4 || sub == 6) {
                primaryOp = Op::RoundBox;
                pa = v4(0.40f, 0.33f, 0.39f, 0.06f);
                secondaryOp = sub == 6 ? Op::Pebble : Op::Box;
                sa = v4(0.28f, 0.20f, 0.28f, 0.35f);
                sb = v4(0.3f, 0.15f, 0.06f, 0.1f);
                secondaryMat = sub == 6 ? 1u : 2u;
                csgOp = sub == 6 ? Op::CsgMaterialUnion : Op::CsgSubtraction;
            } else {
                primaryOp = Op::Capsule;
                pa = v4(0.065f, 0.43f, 0.085f, 0.06f);
                pb = v4(0.25f + static_cast<float>(base % 4u) * 0.04f,
                        0.10f, 0.04f, 0.15f);
                secondaryOp = Op::Capsule;
                sa = v4(0.05f, 0.36f, 0.065f, 0.04f);
                sb = v4(0.35f, 0.12f, 0.08f, 0.12f);
                secondaryMat = 2u;
                csgOp = Op::CsgMaterialUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Metal: {
            if (sub == 1) {
                primaryOp = Op::RoundBox;
                pa = v4(0.45f, 0.42f, 0.45f, 0.03f);
                secondaryOp = Op::HexPrism;
                sa = v4(0.30f, 0.32f, 0.0f, 0.0f);
                sb = v4(1.0f, 0.0f, 0.10f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 5) {
                primaryOp = Op::HexPrism;
                pa = v4(0.42f, 0.36f, 0.0f, 0.0f);
                secondaryOp = Op::RoundBox;
                sa = v4(0.28f, 0.26f, 0.20f, 0.02f);
                sb = v4(0.0f, 0.0f, 0.10f, 0.0f);
                secondaryMat = 2u;
                csgOp = Op::CsgSubtraction;
            } else if (sub == 4) {
                primaryOp = Op::RoundBox;
                pa = v4(0.46f, 0.42f, 0.44f, 0.03f);
                secondaryOp = Op::Box;
                sa = v4(0.26f, 0.10f, 0.26f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.10f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgUnion;
            } else if (sub == 10) {
                primaryOp = Op::RoundBox;
                pa = v4(0.47f, 0.47f, 0.47f, 0.02f);
                secondaryOp = Op::Box;
                sa = v4(0.12f, 0.30f, 0.12f, 0.0f);
                sb = v4(0.785398f, 0.0f, 0.0f, 0.0f);
                secondaryMat = 0u;
                csgOp = Op::CsgSubtraction;
            } else if (sub == 6) {
                primaryOp = Op::RoundBox;
                pa = v4(0.44f, 0.43f, 0.44f, 0.025f);
                secondaryOp = Op::RoundBox;
                sa = v4(0.32f, 0.30f, 0.08f, 0.015f);
                sb = v4(0.0f, 0.0f, 0.12f, 0.0f);
                secondaryMat = 2u;
                csgOp = (base % 2u == 0u) ? Op::CsgSubtraction : Op::CsgMaterialUnion;
            } else if (sub == 2) {
                primaryOp = Op::RoundBox;
                pa = v4(0.44f, 0.42f, 0.44f, 0.025f);
                secondaryOp = Op::Sphere;
                sa = v4(0.11f, 0.0f, 0.0f, 0.0f);
                sb = v4(0.25f, 0.0f, 0.12f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 7) {
                primaryOp = Op::RoundBox;
                pa = v4(0.44f, 0.42f, 0.44f, 0.025f);
                secondaryOp = Op::Sphere;
                sa = v4(0.09f, 0.0f, 0.0f, 0.0f);
                sb = v4(0.2f, 0.0f, 0.12f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else {
                primaryOp = Op::RoundBox;
                pa = v4(0.44f, 0.43f, 0.44f, 0.025f);
                secondaryOp = Op::RoundBox;
                sa = v4(0.36f, 0.36f, 0.07f, 0.012f);
                sb = v4(0.0f, 0.0f, 0.10f, 0.0f);
                secondaryMat = 2u;
                csgOp = Op::CsgSubtraction;
            }
            break;
        }
        case ProceduralTextureFamily::Coating: {
            primaryOp = Op::RoundBox;
            pa = v4(0.52f, 0.50f, 0.52f, 0.03f);
            if (sub == 3) {
                secondaryOp = Op::Pebble;
                sa = v4(0.16f, 0.10f, 0.15f, 0.55f);
                sb = v4(0.35f, 0.15f, 0.05f, 0.15f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 4) {
                secondaryOp = Op::RoundBox;
                sa = v4(0.30f, 0.30f, 0.06f, 0.01f);
                sb = v4(0.0f, 0.0f, 0.10f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 2) {
                secondaryOp = Op::Box;
                sa = v4(0.06f, 0.42f, 0.42f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.05f, 0.0f);
                secondaryMat = 2u;
                csgOp = Op::CsgSubtraction;
            } else {
                secondaryOp = Op::Ellipsoid;
                sa = v4(0.24f, 0.07f, 0.24f, 0.0f);
                sb = v4(0.35f, 0.2f, 0.05f, 0.15f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Organic: {
            if (sub == 0) {
                primaryOp = Op::RoundBox;
                pa = v4(0.50f, 0.48f, 0.50f, 0.04f);
                secondaryOp = Op::Torus;
                sa = v4(0.30f, 0.07f, 0.0f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.06f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 1) {
                primaryOp = contains(name, "Metal") ? Op::Pebble : Op::Sphere;
                pa = v4(0.29f, 0.24f, 0.29f, 0.35f);
                pb = v4(0.4f, 0.2f, 0.0f, 0.2f);
                secondaryOp = Op::Ellipsoid;
                sa = v4(0.21f, 0.15f, 0.21f, 0.0f);
                sb = v4(0.35f, 0.18f, 0.08f, 0.15f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 2) {
                primaryOp = Op::RoundBox;
                pa = v4(0.51f, 0.49f, 0.51f, 0.05f);
                secondaryOp = Op::Torus;
                sa = v4(0.27f, 0.06f, 0.0f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.06f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 3) {
                primaryOp = Op::Capsule;
                pa = v4(0.10f, 0.35f, 0.10f, 0.10f);
                pb = v4(0.45f, 0.20f, 0.0f, 0.2f);
                secondaryOp = Op::Ellipsoid;
                sa = v4(0.26f, 0.22f, 0.24f, 0.0f);
                sb = v4(0.35f, 0.20f, 0.08f, 0.15f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 4) {
                primaryOp = Op::FracturedSolid;
                pa = v4(0.43f, 0.36f, 0.43f, 0.28f);
                pb = v4(0.15f, 0.0f, 0.0f, 0.2f);
                secondaryOp = Op::Box;
                sa = v4(0.12f, 0.40f, 0.40f, 0.0f);
                sb = v4(0.35f, 0.0f, 0.06f, 0.0f);
                secondaryMat = 5u;
                csgOp = Op::CsgSubtraction;
            } else if (sub == 5) {
                primaryOp = Op::Crystal;
                pa = v4(0.36f, 0.44f, 6.0f, 0.24f);
                pb = v4(0.15f, 0.0f, 0.0f, 0.2f);
                secondaryOp = Op::RoundBox;
                sa = v4(0.34f, 0.34f, 0.36f, 0.03f);
                sb = v4(0.0f, 0.0f, 0.12f, 0.0f);
                secondaryMat = 0u;
                csgOp = Op::CsgIntersection;
            } else if (sub == 6) {
                primaryOp = Op::Crystal;
                pa = v4(0.33f, 0.40f, 6.0f, 0.22f);
                pb = v4(0.20f, 0.0f, 0.0f, 0.2f);
                secondaryOp = Op::Pebble;
                sa = v4(0.26f, 0.20f, 0.26f, 0.42f);
                sb = v4(0.4f, 0.15f, 0.08f, 0.15f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else if (sub == 8) {
                primaryOp = Op::RoundBox;
                pa = v4(0.50f, 0.50f, 0.50f, 0.02f);
                secondaryOp = Op::Box;
                sa = v4(0.34f, 0.09f, 0.36f, 0.0f);
                sb = v4(0.785398f, 0.0f, 0.06f, 0.0f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
                addThird = true;
                thirdOp = Op::Box;
                ta = v4(0.09f, 0.34f, 0.36f, 0.0f);
                thirdMat = 2u;
            } else if (sub == 9) {
                primaryOp = Op::Torus;
                pa = v4(0.34f, 0.055f, 0.0f, 0.0f);
                pb = v4(0.0f, 0.0f, 0.0f, 0.1f);
                secondaryOp = Op::Torus;
                sa = v4(0.20f, 0.045f, 0.0f, 0.0f);
                sb = v4(0.0f, 0.0f, 0.06f, 0.1f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            } else {
                primaryOp = Op::RoundBox;
                pa = v4(0.42f, 0.40f, 0.42f, 0.04f);
                secondaryOp = Op::Ellipsoid;
                sa = v4(0.25f, 0.18f, 0.25f, 0.0f);
                sb = v4(0.35f, 0.18f, 0.08f, 0.15f);
                secondaryMat = 1u;
                csgOp = Op::CsgMaterialUnion;
            }
            break;
        }
        case ProceduralTextureFamily::Count:
            break;
    }

    primaryMat = 0u;
    const uint32_t primary = b.add(
        primaryOp, primaryMat, kProceduralSdfNoInput, kProceduralSdfNoInput,
        1u, pa, pb, static_cast<uint32_t>(base * 313u + 7u));
    const uint32_t secondary = b.add(
        secondaryOp, secondaryMat, kProceduralSdfNoInput, kProceduralSdfNoInput,
        sub == 0 && fam == ProceduralTextureFamily::Tile ? 1u : 1u, sa, sb,
        static_cast<uint32_t>(base * 197u + 13u));
    uint32_t result = primary;
    if (primary != kProceduralSdfNoInput && secondary != kProceduralSdfNoInput) {
        const float blend = 0.02f + std::clamp(s.organicBlend, 0.0f, 1.0f) * 0.10f +
                            std::clamp(s.bevel, 0.0f, 1.0f) * 0.04f;
        const uint32_t csg = b.add(
            csgOp, 0u, primary, secondary, 1u,
            v4(blend, 0.5f + s.organicBlend * 0.4f, 1.0f, 0.0f),
            v4(std::clamp(s.detailScale * 0.05f, 0.1f, 1.0f),
               sat(s.roughnessVariation), sat(s.wetness), 0.0f),
            static_cast<uint32_t>(base * 233u + 17u));
        if (csg != kProceduralSdfNoInput) result = csg;
    }
    if (addThird && b.graph.nodes.size() < kProceduralSdfGraphMaxNodes) {
        const uint32_t third = b.add(
            thirdOp, thirdMat, kProceduralSdfNoInput, kProceduralSdfNoInput,
            1u, ta, v4(0.45f, 0.18f, 0.06f, 0.25f),
            static_cast<uint32_t>(base * 269u + 19u));
        if (third != kProceduralSdfNoInput && result != kProceduralSdfNoInput) {
            const uint32_t csg = b.add(
                Op::CsgMaterialUnion, 0u, result, third, 1u,
                v4(0.05f, sat(s.organicBlend), 1.0f, 0.0f),
                v4(0.3f, 0.4f, 0.2f, 0.0f),
                static_cast<uint32_t>(base * 271u + 23u));
            if (csg != kProceduralSdfNoInput) result = csg;
        }
    }
    current = result;
}

void addMaterialTint(Builder& b, uint32_t& current) {
    if (b.graph.nodes.size() >= kProceduralSdfGraphMaxNodes) return;
    const ProceduralTextureSettings& s = b.settings;
    const uint32_t base = b.base;
    const float strength = std::clamp(0.08f + s.accentAmount * 0.42f +
                                          s.hueJitter * 0.16f, 0.06f, 0.55f);
    const uint32_t idx = b.add(
        Op::MaterialTint, 5u, current, kProceduralSdfNoInput, 2u,
        v4(strength, std::clamp(s.grainScale, 2.0f, 48.0f),
           0.25f, static_cast<float>(base) * 0.13f + 0.5f),
        v4(0.0f, 0.55f, 0.0f, 0.55f),
        static_cast<uint32_t>(base * 401u + 29u));
    if (idx != kProceduralSdfNoInput) current = idx;
}

std::array<ProceduralTextureReferenceMap, 5> buildReferenceMaps(
    uint32_t base, const ProceduralTextureStudioDefinition& def) {
    const ProceduralTextureSourceMetrics& m = def.source;
    std::array<ProceduralTextureReferenceMap, 5> maps;
    const char* names[5] = {"COLOR", "HEIGHT", "NORMAL", "OCC", "ROUGH"};
    const char* files[5] = {"COLOR.jpg", "HEIGHT.jpg", "NORMAL.jpg", "OCC.jpg", "ROUGH.jpg"};
    const char* roles[5] = {"Albedo / base colour", "Height / displacement",
                            "Tangent-space normal", "Ambient occlusion", "Roughness"};
    const char* channels[5] = {"sRGB RGB", "linear red", "unit RGB vector",
                               "linear red", "linear red"};
    for (int i = 0; i < 5; ++i) {
        ProceduralTextureReferenceMap& r = maps[static_cast<size_t>(i)];
        r.mapName = names[i];
        r.relativePath = std::string("assets/textures/") + def.name + "/" + files[i];
        r.role = roles[i];
        r.channelSemantics = channels[i];
        r.width = 1024u;
        r.height = 1024u;
        r.present = true;
        if (def.name == "Plaster_002") { r.width = r.height = 256u; r.anomaly = true; }
        if (def.name == "Plaster_001") { r.width = r.height = 1025u; r.anomaly = true; }
        if (def.name == "Azulejos_001" || def.name == "Forest_Floor_004") {
            r.width = r.height = 2048u; r.anomaly = true;
        }
        if (def.name == "Grass_003" && i == 3) {
            r.width = r.height = 512u;
            r.generatedFallback = true;
            r.anomaly = true;
            r.note = "Generated neutral white ambient occlusion fallback.";
        }
        if (i == 4 && hasSourceFlag(m.flags, ProceduralTextureSourceFlag::SpecDerivedRoughness)) {
            r.derivedFromSpec = true;
            r.anomaly = true;
            r.note = "ROUGH is the inverted source SPEC map.";
        }
        if (i == 1) {
            if (hasSourceFlag(m.flags, ProceduralTextureSourceFlag::ConstantHeight) ||
                hasSourceFlag(m.flags, ProceduralTextureSourceFlag::LowHeightRelief)) {
                r.anomaly = true; r.note = "Source height is degenerate or low-relief; geometry authored in SDF graph.";
            }
            if (hasSourceFlag(m.flags, ProceduralTextureSourceFlag::NormalCarriesRelief)) {
                r.anomaly = true;
                if (r.note.empty()) r.note = "Normal carries relief absent from source height.";
            }
        }
        if (i == 2 && hasSourceFlag(m.flags, ProceduralTextureSourceFlag::FlatNormal)) {
            r.anomaly = true; r.note = "Source normal map is nearly flat.";
        }
        if (i == 4 &&
            (hasSourceFlag(m.flags, ProceduralTextureSourceFlag::UniformRoughness) ||
             hasSourceFlag(m.flags, ProceduralTextureSourceFlag::NearZeroRoughness) ||
             hasSourceFlag(m.flags, ProceduralTextureSourceFlag::NearOneRoughness))) {
            r.anomaly = true;
            if (r.note.empty()) r.note = "Source roughness is constant/extreme; response authored from visuals.";
        }
        if (i == 0 && hasSourceFlag(m.flags, ProceduralTextureSourceFlag::CatalogMismatch)) {
            r.anomaly = true;
            r.note = "Catalogue subtype mismatch noted in analysis; definition overrides geometry.";
        }
        (void)base;
    }
    return maps;
}

ProceduralTextureStudioDefinition buildDefinition(uint32_t base) {
    ProceduralTextureStudioDefinition def;
    def.id = base;
    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
    def.name = info ? info->name : "Unknown";
    def.source = proceduralTextureSourceMetrics(base);
    def.description = def.source.description ? def.source.description : "";
    if (info) {
        def.category = proceduralTextureFamilyName(info->family);
        def.subtype = proceduralTextureSubtypeName(info->family, info->defaultSubtype);
    }
    std::string famSub = def.source.familySubtype ? def.source.familySubtype : "";
    const size_t sep = famSub.find(" :: ");
    if (sep != std::string::npos && def.category.empty()) {
        def.category = famSub.substr(0, sep);
        def.subtype = famSub.substr(sep + 4);
    }

    Builder b;
    b.base = base;
    b.info = info;
    resetProceduralTextureSettings(base, b.settings);
    b.metrics = def.source;
    b.graph.version = kProceduralSdfGraphVersion;
    b.graph.macroScale = std::max(0.5f, b.settings.macroScale);
    b.graph.mediumScale = std::max(1.0f, b.settings.detailScale);
    b.graph.microScale = std::max(2.0f, b.settings.grainScale);
    assignMaterials(b);

    uint32_t domain = kProceduralSdfNoInput;
    setupDomain(b, domain);
    uint32_t current = domain;
    addGeometry(b, current);
    if (current == kProceduralSdfNoInput) {
        // Defensive fallback: append a minimal valid primitive/domain sequence.
        current = b.add(Op::RoundBox, 0u, kProceduralSdfNoInput,
                        kProceduralSdfNoInput, 1u, v4(0.4f, 0.4f, 0.4f, 0.04f),
                        v4(1.0f, 0.0f, 0.0f, 0.0f));
    }
    addNoiseLayers(b, current);
    addDisplacement(b, current);
    addRealism(b, current);
    addMaterialTint(b, current);
    b.graph.outputNode = current;

    def.graph = b.graph;
    def.graphHash = proceduralSdfGraphHash(def.graph);
    def.referenceMaps = buildReferenceMaps(base, def);

    // Parameter metadata: every node parameter exposed with bounds.
    for (uint32_t ni = 0; ni < def.graph.nodes.size(); ++ni) {
        const ProceduralSdfGraphNode& n = def.graph.nodes[ni];
        for (int bank = 0; bank < 2; ++bank) {
            for (int c = 0; c < 4; ++c) {
                ProceduralTextureStudioParameter p;
                p.nodeIndex = ni;
                p.bank = static_cast<uint32_t>(bank);
                p.component = static_cast<uint32_t>(c);
                p.label = proceduralSdfNodeParamName(n.op, bank, c);
                p.value = bank == 0 ? n.paramsA[c] : n.paramsB[c];
                p.scaleLevel = n.scaleLevel;
                p.material = n.material;
                const bool frequency = proceduralSdfNodeOpIsNoise(n.op) && bank == 0 && c < 3;
                const bool count = (n.op == Op::Repeat || n.op == Op::Instance) && bank == 0 && c < 3;
                p.minValue = frequency || count ? 1.0f : -4.0f;
                p.maxValue = frequency ? 48.0f : (count ? 16.0f : 8.0f);
                def.parameters.push_back(p);
            }
        }
    }

    ProceduralSdfGraphValidation val;
    validateProceduralSdfGraph(def.graph, &val);
    def.validationSummary = val.valid ? (val.complete ? "valid/complete" : "valid/incomplete")
                                      : "invalid";
    if (!val.valid && !val.errors.empty())
        def.validationSummary += ": " + val.errors.front();
    else if (!val.warnings.empty())
        def.validationSummary += ": " + val.warnings.front();

    ProceduralTextureQualityInfo& q = def.quality;
    q.tier = ProceduralTextureQualityTier::Standard;
    if (val.valid && val.complete && val.qualityScore >= 0.72f &&
        (hasSourceFlag(def.source.flags, ProceduralTextureSourceFlag::WetTarget) ||
         (info && (info->family == ProceduralTextureFamily::Organic ||
                   info->family == ProceduralTextureFamily::Rock))))
        q.tier = ProceduralTextureQualityTier::High;
    if (!val.complete || !val.valid)
        q.tier = ProceduralTextureQualityTier::Draft;
    q.graphNodeCount = val.nodeCount;
    q.geometryNodes = val.geometryNodes;
    q.noiseNodes = val.noiseNodes;
    q.csgNodes = val.csgNodes;
    q.realismNodes = val.realismNodes;
    q.materialNodes = val.materialNodes;
    q.materialSlotsUsed = val.uniqueMaterials;
    q.mapCount = 5u;
    for (const ProceduralTextureReferenceMap& r : def.referenceMaps)
        if (r.anomaly || !r.present || r.derivedFromSpec || r.generatedFallback)
            ++q.mapAnomalyCount;
    for (uint32_t bit = 0; bit < 16u; ++bit) {
        const auto flag = static_cast<ProceduralTextureSourceFlag>(1u << bit);
        if (hasSourceFlag(def.source.flags, flag)) ++q.anomalyFlagCount;
    }
    q.authoringScore = val.qualityScore;
    q.referenceMatchTarget = std::clamp(0.78f + 0.10f * val.qualityScore, 0.75f, 0.92f);
    q.structurallyValid = val.valid;
    q.complete = val.complete;
    q.validationSummary = def.validationSummary;
    return def;
}

}  // namespace

const std::vector<ProceduralTextureStudioDefinition>&
proceduralTextureStudioDefinitions() {
    static const std::vector<ProceduralTextureStudioDefinition> defs = [] {
        std::vector<ProceduralTextureStudioDefinition> out;
        out.reserve(kProceduralTextureBaseCount);
        for (uint32_t i = 0; i < kProceduralTextureBaseCount; ++i)
            out.push_back(buildDefinition(i));
        return out;
    }();
    return defs;
}

const ProceduralTextureStudioDefinition* proceduralTextureStudioDefinition(
    uint32_t baseIndex) {
    const auto& defs = proceduralTextureStudioDefinitions();
    if (baseIndex >= defs.size()) return nullptr;
    return &defs[baseIndex];
}

bool copyProceduralTextureStudioGraph(uint32_t baseIndex,
                                      ProceduralSdfGraph& out) {
    const ProceduralTextureStudioDefinition* d =
        proceduralTextureStudioDefinition(baseIndex);
    if (!d) return false;
    out = d->graph;
    return true;
}
