#include "src/geometry/sdf/types/SdfPitchGrass.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/sdf/types/SdfContainer.hpp"
#include "src/geometry/sdf/types/SdfInstance.hpp"
#include "src/geometry/sdf/types/SdfPrimitiveType.hpp"

namespace {

float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}

float smoothstepCpu(float e0, float e1, float x) {
    if (e1 <= e0) return (x >= e1) ? 1.0f : 0.0f;
    const float t = clampFinite((x - e0) / (e1 - e0), 0.0f, 1.0f, 0.0f);
    return t * t * (3.0f - 2.0f * t);
}

float segmentDistance2D(float px, float pz, float ax, float az, float bx,
                        float bz) {
    const float bax = bx - ax;
    const float baz = bz - az;
    const float pax = px - ax;
    const float paz = pz - az;
    const float len2 = bax * bax + baz * baz;
    const float t = len2 > 1.0e-12f
        ? std::clamp((pax * bax + paz * baz) / len2, 0.0f, 1.0f)
        : 0.0f;
    const float dx = pax - bax * t;
    const float dz = paz - baz * t;
    return std::sqrt(dx * dx + dz * dz);
}

uint32_t packByte(float normalized) {
    return static_cast<uint32_t>(
        std::clamp(std::lround(normalized * 255.0f), 0L, 255L));
}

float floatFromBits(uint32_t bits) {
    return std::bit_cast<float>(bits);
}

uint32_t bitsFromFloat(float value) {
    return std::bit_cast<uint32_t>(value);
}

uint32_t packRecord(uint32_t b0, uint32_t b1, uint32_t b2, uint32_t b3) {
    return (b0 & 0xFFu) | ((b1 & 0xFFu) << 8u) | ((b2 & 0xFFu) << 16u) |
           ((b3 & 0xFFu) << 24u);
}

} // namespace

float SdfPitchGrass::hash1(float n) {
    // Exact CPU twin of sdfVegHash1() in SdfVegetation.glsl.
    uint32_t u = bitsFromFloat(n + 0.1234567f);
    u = (u ^ (u >> 16u)) * 0x7feb352du;
    u = (u ^ (u >> 15u)) * 0x846ca68bu;
    u = u ^ (u >> 16u);
    return static_cast<float>(u) * (1.0f / 4294967295.0f);
}

SdfPitchGrassConfig SdfPitchGrass::configFromConfiguration(
        const geojson::Value& sceneConfiguration) {
    SdfPitchGrassConfig cfg;
    if (!sceneConfiguration.isObject()) return cfg;

    if (const geojson::Value* pitch =
            documentJsonMember(sceneConfiguration, "pitch");
        pitch && pitch->isObject()) {
        double value = 0.0;
        if (documentJsonReadNumber(*pitch, "length", value))
            cfg.length = static_cast<float>(value);
        if (documentJsonReadNumber(*pitch, "width", value))
            cfg.width = static_cast<float>(value);
        if (documentJsonReadNumber(*pitch, "runOff", value))
            cfg.runOff = static_cast<float>(value);
        if (documentJsonReadNumber(*pitch, "topY", value))
            cfg.surfaceY = static_cast<float>(value);
    }

    const geojson::Value* block =
        documentJsonMember(sceneConfiguration, "pitchGrass");
    if (!block || !block->isObject()) {
        cfg.enabled = false;
        sanitize(cfg);
        return cfg;
    }

    cfg.enabled = true;
    documentJsonReadBool(*block, "enabled", cfg.enabled);

    auto readFloat = [&](const char* key, float& out) {
        double value = 0.0;
        if (documentJsonReadNumber(*block, key, value))
            out = static_cast<float>(value);
    };
    auto readVec3 = [&](const char* key, glm::vec3& out) {
        glm::vec3 value = out;
        if (documentJsonReadVec3(documentJsonMember(*block, key), value))
            out = value;
    };

    readFloat("length", cfg.length);
    readFloat("width", cfg.width);
    readFloat("runOff", cfg.runOff);
    readFloat("surfaceY", cfg.surfaceY);
    readFloat("baseLift", cfg.baseLift);
    readFloat("bladeLengthMin", cfg.bladeLengthMin);
    readFloat("bladeLengthMax", cfg.bladeLengthMax);
    bool hasWidth = false;
    {
        double value = 0.0;
        hasWidth = documentJsonReadNumber(*block, "bladeWidthMax", value) ||
                   documentJsonReadNumber(*block, "bladeWidthMin", value);
    }
    readFloat("bladeWidthMin", cfg.bladeWidthMin);
    readFloat("bladeWidthMax", cfg.bladeWidthMax);
    if (!hasWidth) {
        // Optional single-blade thickness alias (round SDF blade: width ==
        // thickness).
        double thickness = 0.0;
        if (documentJsonReadNumber(*block, "bladeThickness", thickness)) {
            cfg.bladeWidthMin = static_cast<float>(thickness);
            cfg.bladeWidthMax = static_cast<float>(thickness);
        }
    }
    {
        double value = 0.0;
        if (documentJsonReadNumber(*block, "bladesPerCell", value))
            cfg.bladesPerCell = static_cast<int>(std::lround(value));
    }
    readFloat("cellSize", cfg.cellSize);
    readFloat("coverage", cfg.coverage);
    readFloat("mowingStripeWidth", cfg.mowingStripeWidth);
    readVec3("stripeColorLight", cfg.stripeColorLight);
    readVec3("stripeColorDark", cfg.stripeColorDark);
    readFloat("greenVariation", cfg.greenVariation);
    readFloat("lineWidth", cfg.lineWidth);
    readVec3("lineColor", cfg.lineColor);
    readFloat("lineWear", cfg.lineWear);
    readFloat("windMaxLean", cfg.windMaxLean);
    readFloat("windGain", cfg.windGain);
    readFloat("lodNear", cfg.lodNear);
    readFloat("lodFar", cfg.lodFar);
    readFloat("boundsPadding", cfg.boundsPadding);
    readFloat("seed", cfg.seed);
    readFloat("turfRoughness", cfg.turfRoughness);

    sanitize(cfg);
    return cfg;
}

void SdfPitchGrass::sanitize(SdfPitchGrassConfig& cfg) {
    cfg.length = clampFinite(cfg.length, 1.0f, 500.0f, 105.0f);
    cfg.width = clampFinite(cfg.width, 1.0f, 500.0f, 68.0f);
    cfg.runOff = clampFinite(cfg.runOff, 0.0f, 50.0f, 9.0f);
    cfg.surfaceY = clampFinite(cfg.surfaceY, -1000.0f, 1000.0f, 0.1f);
    cfg.baseLift = clampFinite(cfg.baseLift, 0.001f, 0.05f, 0.006f);

    cfg.bladeLengthMax = clampFinite(cfg.bladeLengthMax, 0.01f, 0.20f, 0.045f);
    cfg.bladeLengthMin =
        clampFinite(cfg.bladeLengthMin, 0.005f, cfg.bladeLengthMax, 0.025f);
    cfg.bladeWidthMax = clampFinite(cfg.bladeWidthMax, 0.001f, 0.02f, 0.005f);
    cfg.bladeWidthMin =
        clampFinite(cfg.bladeWidthMin, 0.0005f, cfg.bladeWidthMax, 0.003f);
    cfg.bladesPerCell = std::clamp(cfg.bladesPerCell, 8,
                                   kMaxBladesPerCell);
    cfg.coverage = clampFinite(cfg.coverage, 0.0f, 1.0f, 1.0f);
    cfg.greenVariation = clampFinite(cfg.greenVariation, 0.0f, 0.5f, 0.12f);

    cfg.mowingStripeWidth =
        clampFinite(cfg.mowingStripeWidth, 0.5f, 12.75f, 5.25f);
    cfg.lineWidth = clampFinite(cfg.lineWidth, 0.04f, 0.50f, 0.12f);
    cfg.lineWear = clampFinite(cfg.lineWear, 0.0f, 0.9f, 0.22f);
    cfg.windMaxLean = clampFinite(cfg.windMaxLean, 0.0f, 0.40f, 0.10f);
    cfg.windGain = clampFinite(cfg.windGain, 0.0f, 0.127f, 0.025f);
    cfg.lodNear = clampFinite(cfg.lodNear, 1.0f, 120.0f, 25.0f);
    cfg.lodFar = clampFinite(cfg.lodFar, cfg.lodNear + 1.0f, 255.0f, 90.0f);
    cfg.boundsPadding = clampFinite(cfg.boundsPadding, 0.0f, 2.0f, 0.05f);
    cfg.seed = clampFinite(cfg.seed, -1.0e6f, 1.0e6f, 20261221.0f);
    cfg.turfRoughness = clampFinite(cfg.turfRoughness, 0.05f, 1.0f, 0.84f);

    auto sanitizeColor = [](glm::vec3& color, const glm::vec3& fallback) {
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(color[i])) color[i] = fallback[i];
            color[i] = std::clamp(color[i], 0.0f, 1.0f);
        }
    };
    sanitizeColor(cfg.stripeColorLight, glm::vec3(0.15f, 0.32f, 0.085f));
    sanitizeColor(cfg.stripeColorDark, glm::vec3(0.105f, 0.24f, 0.06f));
    sanitizeColor(cfg.lineColor, glm::vec3(0.88f, 0.87f, 0.82f));

    // Keep enough cell size for the conservative root inset (margin + max
    // lateral reach from curve + wind lean + blade radius) to stay positive.
    const float maxLateral =
        (kMaxCurve + std::sin(cfg.windMaxLean)) * cfg.bladeLengthMax +
        0.5f * cfg.bladeWidthMax;
    const float minCell = std::max(0.06f, 3.0f * (maxLateral + 0.002f));
    cfg.cellSize = clampFinite(cfg.cellSize, minCell, 1.0f, 0.125f);
}

glm::vec4 SdfPitchGrass::packParams0(const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    return glm::vec4(cfg.length * 0.5f, cfg.width * 0.5f, cfg.bladeLengthMax,
                     cfg.cellSize);
}

glm::vec4 SdfPitchGrass::packParams1(const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);

    const float coverage = cfg.coverage;
    const float minLenFrac =
        cfg.bladeLengthMax > 1.0e-6f ? cfg.bladeLengthMin / cfg.bladeLengthMax
                                     : 1.0f;
    const float minWidthFrac =
        cfg.bladeWidthMax > 1.0e-6f ? cfg.bladeWidthMin / cfg.bladeWidthMax
                                    : 1.0f;

    const uint32_t recY = packRecord(
        static_cast<uint32_t>(cfg.bladesPerCell), packByte(coverage),
        packByte(minLenFrac), packByte(minWidthFrac));
    const uint32_t recZ = packRecord(
        static_cast<uint32_t>(std::clamp(
            std::lround(cfg.mowingStripeWidth / 0.05f), 1L, 255L)),
        packByte(cfg.greenVariation / 0.5f),
        static_cast<uint32_t>(std::clamp(
            std::lround(cfg.lineWidth / 0.002f), 1L, 255L)),
        packByte(cfg.lineWear));
    const uint32_t recW = packRecord(
        static_cast<uint32_t>(std::clamp(
            std::lround(cfg.windMaxLean / 0.005f), 0L, 255L)),
        static_cast<uint32_t>(std::clamp(
            std::lround(cfg.windGain / 0.0005f), 0L, 255L)),
        static_cast<uint32_t>(std::clamp(
            std::lround(cfg.lodNear / 0.5f), 0L, 255L)),
        static_cast<uint32_t>(std::clamp(
            std::lround(cfg.lodFar), 0L, 255L)));

    return glm::vec4(0.5f * cfg.bladeWidthMax, floatFromBits(recY),
                     floatFromBits(recZ), floatFromBits(recW));
}

SdfDefinition SdfPitchGrass::makeDefinition(
        const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    SdfDefinition d;
    d.prim = SdfPrimitiveType::PitchGrass;
    d.op = SdfOpType::Union;
    d.deformFlags = 0u;
    d.smoothK = 0.5f;
    d.params0 = packParams0(cfg);
    d.params1 = packParams1(cfg);
    return d;
}

SdfMaterial SdfPitchGrass::makeMaterial(const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    SdfMaterial m;
    m.mode = SdfMaterialType::Surface;
    m.baseColor = glm::vec4(cfg.stripeColorLight, 1.0f);
    m.roughness = cfg.turfRoughness;
    m.metallic = 0.0f;
    m.opacity = 1.0f;
    m.emission = cfg.stripeColorDark;
    m.emissionIntensity = 0.0f;
    m.density = cfg.lineColor.r;
    m.absorption = cfg.lineColor.g;
    m.scattering = cfg.lineColor.b;
    m.tempScale = 0.0f;
    m.noiseScale = 1.0f;
    m.turbulence = 0.0f;
    m.riseSpeed = 0.0f;
    m.textureLayer = -1.0f;
    m.textureTiling = 1.0f;
    return m;
}

SdfPitchGrassConfig SdfPitchGrass::decodePacked(
        const SdfDefinition& definition) {
    SdfPitchGrassConfig cfg;
    cfg.enabled = true;
    cfg.length = std::max(definition.params0.x * 2.0f, 0.01f);
    cfg.width = std::max(definition.params0.y * 2.0f, 0.01f);
    cfg.bladeLengthMax = std::max(definition.params0.z, 0.001f);
    cfg.cellSize = std::max(definition.params0.w, 0.001f);
    cfg.bladeWidthMax = std::max(definition.params1.x * 2.0f, 0.0001f);

    const uint32_t recY = bitsFromFloat(definition.params1.y);
    const uint32_t recZ = bitsFromFloat(definition.params1.z);
    const uint32_t recW = bitsFromFloat(definition.params1.w);

    cfg.bladesPerCell = static_cast<int>(recY & 0xFFu);
    cfg.coverage = static_cast<float>((recY >> 8u) & 0xFFu) / 255.0f;
    const float minLenFrac =
        static_cast<float>((recY >> 16u) & 0xFFu) / 255.0f;
    const float minWidthFrac =
        static_cast<float>((recY >> 24u) & 0xFFu) / 255.0f;
    cfg.bladeLengthMin = cfg.bladeLengthMax * minLenFrac;
    cfg.bladeWidthMin = cfg.bladeWidthMax * minWidthFrac;

    cfg.mowingStripeWidth =
        static_cast<float>(recZ & 0xFFu) * 0.05f;
    cfg.greenVariation =
        static_cast<float>((recZ >> 8u) & 0xFFu) / 255.0f * 0.5f;
    cfg.lineWidth =
        static_cast<float>((recZ >> 16u) & 0xFFu) * 0.002f;
    cfg.lineWear = static_cast<float>((recZ >> 24u) & 0xFFu) / 255.0f;

    cfg.windMaxLean = static_cast<float>(recW & 0xFFu) * 0.005f;
    cfg.windGain = static_cast<float>((recW >> 8u) & 0xFFu) * 0.0005f;
    cfg.lodNear = static_cast<float>((recW >> 16u) & 0xFFu) * 0.5f;
    cfg.lodFar = static_cast<float>((recW >> 24u) & 0xFFu);
    return cfg;
}

sdf_gpu::SdfScene SdfPitchGrass::buildScene(
        const SdfPitchGrassConfig& raw, float surfaceY) {
    SdfPitchGrassConfig cfg = raw;
    cfg.surfaceY = surfaceY;
    sanitize(cfg);
    sdf_gpu::SdfScene scene;
    if (!cfg.enabled) return scene;

    const uint32_t defIdx = scene.addDefinition(makeDefinition(cfg));
    const uint32_t matIdx = scene.addMaterial(makeMaterial(cfg));
    const float halfX = cfg.length * 0.5f;
    const float halfZ = cfg.width * 0.5f;
    const float halfH =
        std::max(cfg.bladeLengthMax, kSlabThickness);
    const float pad = cfg.boundsPadding;
    const float baseY = cfg.surfaceY + cfg.baseLift;
    // Tight single-container box around the pitch: rays enter close to the
    // turf so the 64-step budget never wastes steps crossing air.
    const uint32_t container = scene.addContainer(
        glm::vec3(-halfX - pad, baseY - halfH - pad, -halfZ - pad),
        glm::vec3(halfX + pad, baseY + halfH + pad, halfZ + pad),
        glm::uvec3(1u, 1u, 1u), kSdfContainerFlagsText);

    SdfInstance inst;
    inst.position = glm::vec3(0.0f, baseY, 0.0f);
    inst.scale = 1.0f;
    inst.rotation = glm::vec3(0.0f);
    inst.heightScale = 1.0f;
    inst.radiusScale = 1.0f;
    inst.intensity = 1.0f;
    inst.seed = cfg.seed;
    inst.defIdx = defIdx;
    inst.matIdx = matIdx;
    inst.containerIdx = container;
    inst.glyphIdx = 0u;
    scene.addInstance(inst);
    scene.rebuild();
    return scene;
}

float SdfPitchGrass::bladeDensityPerSquareMeter(
        const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    const float fullX = 2.0f * cfg.length * 0.5f;
    const float fullZ = 2.0f * cfg.width * 0.5f;
    const float gridNx =
        std::max(std::ceil(fullX / cfg.cellSize - 1.0e-4f), 1.0f);
    const float gridNz =
        std::max(std::ceil(fullZ / cfg.cellSize - 1.0e-4f), 1.0f);
    const float cellX = fullX / gridNx;
    const float cellZ = fullZ / gridNz;
    return static_cast<float>(cfg.bladesPerCell) * cfg.coverage /
           std::max(cellX * cellZ, 1.0e-6f);
}

float SdfPitchGrass::lineMask(float x, float z,
                              const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    const float halfL = cfg.length * 0.5f;
    const float halfW = cfg.width * 0.5f;

    float d = 1.0e5f;
    // Touchlines (z = +/- halfW) and goal lines (x = +/- halfL).
    d = std::min(d, segmentDistance2D(x, z, -halfL, halfW, halfL, halfW));
    d = std::min(d, segmentDistance2D(x, z, -halfL, -halfW, halfL, -halfW));
    d = std::min(d, segmentDistance2D(x, z, halfL, -halfW, halfL, halfW));
    d = std::min(d, segmentDistance2D(x, z, -halfL, -halfW, -halfL, halfW));
    // Halfway line.
    d = std::min(d, segmentDistance2D(x, z, 0.0f, -halfW, 0.0f, halfW));
    // Centre circle (9.15 m radius).
    const float centerRadius =
        std::sqrt(x * x + z * z);
    d = std::min(d, std::fabs(centerRadius - 9.15f));

    for (int end = 0; end < 2; ++end) {
        const float sgn = (end == 0) ? 1.0f : -1.0f;
        const float goalX = sgn * halfL;
        const float penFrontX = sgn * (halfL - 16.5f);
        const float sixFrontX = sgn * (halfL - 5.5f);
        // Penalty area 16.5 m deep x 40.32 m wide.
        d = std::min(d, segmentDistance2D(x, z, penFrontX, -20.16f,
                                          penFrontX, 20.16f));
        d = std::min(d, segmentDistance2D(x, z, penFrontX, -20.16f,
                                          goalX, -20.16f));
        d = std::min(d, segmentDistance2D(x, z, penFrontX, 20.16f,
                                          goalX, 20.16f));
        // Six-yard area 5.5 m deep x 18.32 m wide.
        d = std::min(d, segmentDistance2D(x, z, sixFrontX, -9.16f,
                                          sixFrontX, 9.16f));
        d = std::min(d, segmentDistance2D(x, z, sixFrontX, -9.16f,
                                          goalX, -9.16f));
        d = std::min(d, segmentDistance2D(x, z, sixFrontX, 9.16f,
                                          goalX, 9.16f));
        // Penalty arc: 9.15 m ring around the 11 m spot, only outside the
        // penalty box front line.
        const float spotX = sgn * (halfL - 11.0f);
        const float spotDx = x - spotX;
        const float spotR = std::sqrt(spotDx * spotDx + z * z);
        const bool outsideBox = (end == 0) ? (x <= halfL - 16.5f)
                                          : (x >= -(halfL - 16.5f));
        if (outsideBox)
            d = std::min(d, std::fabs(spotR - 9.15f));
    }

    // Corner arcs: 1 m quarter circles at the four corners.
    for (int cx = 0; cx < 2; ++cx) {
        const float sx = (cx == 0) ? 1.0f : -1.0f;
        for (int cz = 0; cz < 2; ++cz) {
            const float sz = (cz == 0) ? 1.0f : -1.0f;
            const float rx = x - sx * halfL;
            const float rz = z - sz * halfW;
            if (sx * rx <= 0.0f && sz * rz <= 0.0f) {
                const float r = std::sqrt(rx * rx + rz * rz);
                d = std::min(d, std::fabs(r - 1.0f));
            }
        }
    }

    const float halfLine = cfg.lineWidth * 0.5f;
    const float edge = 0.004f;
    float mask = 1.0f - smoothstepCpu(halfLine - edge, halfLine + edge, d);

    // Centre spot and two penalty spots (filled discs).
    const float centerSpot = std::sqrt(x * x + z * z);
    const float penSpot1 = std::hypot(x - (halfL - 11.0f), z);
    const float penSpot2 = std::hypot(x + (halfL - 11.0f), z);
    const float spotD = std::min(centerSpot, std::min(penSpot1, penSpot2));
    mask = std::max(
        mask,
        1.0f - smoothstepCpu(kSpotRadius - edge, kSpotRadius + edge, spotD));

    // Deterministic worn-paint grain (grain ~5 mm, patch ~3.5 cm). Mirrors
    // the shader formula.
    const float grain = hash1(std::floor(x * 180.0f) * 13.7f +
                              std::floor(z * 180.0f) * 71.3f +
                              cfg.seed * 0.17f);
    const float patch = hash1(std::floor(x * 29.0f) * 7.3f +
                              std::floor(z * 29.0f) * 39.1f +
                              cfg.seed * 0.31f);
    const float wearAmount =
        cfg.lineWear * smoothstepCpu(0.45f, 0.85f, patch) *
        (0.55f + 0.45f * grain);
    mask *= 1.0f - 0.55f * wearAmount;
    // Subtle breakup everywhere on paint.
    mask *= 1.0f - 0.12f * cfg.lineWear * grain;
    return std::clamp(mask, 0.0f, 1.0f);
}

float SdfPitchGrass::stripeFactor(float x,
                                  const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    const float halfL = cfg.length * 0.5f;
    const float phase = (x + halfL) / cfg.mowingStripeWidth;
    const long index = static_cast<long>(std::floor(phase));
    return (index & 1L) ? 1.0f : 0.0f;
}

glm::vec3 SdfPitchGrass::stripeColor(float x,
                                     const SdfPitchGrassConfig& raw) {
    SdfPitchGrassConfig cfg = raw;
    sanitize(cfg);
    return glm::mix(cfg.stripeColorLight, cfg.stripeColorDark,
                    stripeFactor(x, cfg));
}
