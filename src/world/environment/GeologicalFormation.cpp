#include "src/world/environment/GeologicalFormation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/core/math/Perlin2D.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kPerlinNormalize = 1.41421356237f;
constexpr float kWarpMaxJacobianAlpha = 0.20f;
constexpr float kWarpEdgeGradientBudget = 0.09375f;
constexpr float kWarpGradientBound = 14.0f;

inline float clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

inline float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0)) return value >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

bool finiteFloat(float value) {
    return std::isfinite(value);
}

bool finiteVec3(const glm::vec3& v) {
    return finiteFloat(v.x) && finiteFloat(v.y) && finiteFloat(v.z);
}

struct NoiseOffsets {
    float x = 0.0f;
    float z = 0.0f;
};

NoiseOffsets channelOffsets(std::uint32_t seed, std::uint32_t channel) {
    return {
        static_cast<float>(seed & 0xffffu) * 0.0137f +
            static_cast<float>(channel) * 41.73f,
        static_cast<float>((seed >> 16) & 0xffffu) * 0.0113f -
            static_cast<float>(channel) * 29.11f
    };
}

float seededPerlin(float a, float b, std::uint32_t seed,
                   std::uint32_t channel) {
    const NoiseOffsets offset = channelOffsets(seed, channel);
    const float value = Perlin2D::sample(glm::vec2(a + offset.x, b + offset.z));
    return std::clamp(value * kPerlinNormalize, -1.0f, 1.0f);
}

float anisotropicNoise(float u, float v, float wavelength, float alongFactor,
                       float acrossFactor, std::uint32_t seed,
                       std::uint32_t channel) {
    const float lambda = std::max(wavelength, 1.0e-3f);
    return seededPerlin(u / (lambda * alongFactor),
                        v / (lambda * acrossFactor), seed, channel);
}

} // namespace

struct GeologicalFormation::Fields {
    float bandOffsets[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float upliftMask = 0.0f;
    float basinMask = 0.0f;
    float regionalValleyInfluence = 0.0f;
    float regionalInfluence = 0.0f;
    float majorRidgeInfluence = 0.0f;
    float majorValleyInfluence = 0.0f;
    float escarpmentInfluence = 0.0f;
    float mediumRidgeInfluence = 0.0f;
    float mediumValleyInfluence = 0.0f;
    float fineMask = 0.0f;
    float fineRidgeInfluence = 0.0f;
    float fineChannelInfluence = 0.0f;
    float ridgeInfluence = 0.0f;
    float valleyInfluence = 0.0f;
    float erosionInfluence = 0.0f;
    float formationInfluence = 0.0f;
    GeologicalFormationClass formation = GeologicalFormationClass::Unknown;
    std::uint8_t activeBand = 0;
};

GeologicalFormation::GeologicalFormation() {
    config_.sanitize();
    valid_ = false;
}

GeologicalFormation::GeologicalFormation(
    const EnvironmentFieldConfig& environmentConfig,
    const BoundingBox& mapBounds,
    float columnStepMeters)
    : config_(environmentConfig),
      bounds_(mapBounds) {
    config_.sanitize();
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const bool boundsValid = finiteVec3(mn) && finiteVec3(mx) &&
                             mx.x > mn.x && mx.z > mn.z &&
                             mx.y >= mn.y;
    const float requestedStep = finiteFloat(columnStepMeters) &&
                                        columnStepMeters > 0.0f
                                    ? columnStepMeters
                                    : config_.sampleStepMeters;
    columnStep_ = std::max(requestedStep, 1.0f);
    valid_ = boundsValid;
    if (!valid_) return;

    seed_ = config_.seed;
    strataThicknessMeters_ = config_.strataThicknessMeters;

    const float dip = config_.beddingDipDegrees * kDegToRad;
    const float azimuth = config_.beddingAzimuthDegrees * kDegToRad;
    const float sinDip = std::sin(dip);
    const float cosDip = std::cos(dip);
    beddingNormal_ = glm::normalize(glm::vec3(
        sinDip * std::cos(azimuth), cosDip, sinDip * std::sin(azimuth)));
    if (!finiteVec3(beddingNormal_))
        beddingNormal_ = glm::vec3(0.0f, 1.0f, 0.0f);

    const float scale = config_.formation.regionalStructureScaleMeters;
    lambda3_ = std::max(scale / 64.0f, 4.0f * columnStep_);
    lambda2_ = std::max(scale / 16.0f, 2.0f * lambda3_);
    lambda1_ = std::max(scale / 4.0f, 2.0f * lambda2_);
    lambda0_ = std::max(scale, 2.0f * lambda1_);

    const float seedUnit =
        static_cast<float>(seed_ & 0xffffu) / 65535.0f;
    baseStrike_ = (seedUnit - 0.5f) * 1.8f;

    // Bake-time horizontal displacement safety: the analytic Perlin gradient
    // bound plus the smooth map-edge fade stay strictly below alpha 0.35.
    const float requestedWarp = config_.formation.horizontalDisplacementMeters;
    warpWavelengthMeters_ = std::max(scale * 0.5f, 8.0f * columnStep_);
    const float maxSafeWarp =
        kWarpMaxJacobianAlpha * warpWavelengthMeters_ / kWarpGradientBound;
    warpAmplitudeMeters_ = std::min(requestedWarp, maxSafeWarp);
    const float edgeGradientBudget = std::max(
        1.0e-4f, kWarpEdgeGradientBudget);
    // smoothstep max derivative 1.5/edge; keep A*1.5/edge <= budget.
    warpEdgeFadeMeters_ = std::max(
        8.0f * columnStep_,
        warpAmplitudeMeters_ * 1.5f / edgeGradientBudget);
}

glm::vec2 GeologicalFormation::horizontalWarpAt(float x, float z) const {
    if (!valid_ || !config_.formation.enabled ||
        warpAmplitudeMeters_ <= 0.0f ||
        !finiteFloat(x) || !finiteFloat(z)) {
        return glm::vec2(0.0f);
    }
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    if (x <= mn.x || x >= mx.x || z <= mn.z || z >= mx.z)
        return glm::vec2(0.0f);
    const float edgeDistance = std::min(
        std::min(x - mn.x, mx.x - x),
        std::min(z - mn.z, mx.z - z));
    const float fade = smoothstep(0.0f, warpEdgeFadeMeters_, edgeDistance);
    if (!(fade > 0.0f)) return glm::vec2(0.0f);

    const float wx = seededPerlin(x / warpWavelengthMeters_,
                                  z / warpWavelengthMeters_, seed_, 30u);
    const float wz = seededPerlin(x / warpWavelengthMeters_,
                                  z / warpWavelengthMeters_, seed_, 31u);
    const float amplitude = warpAmplitudeMeters_ * fade;
    return glm::vec2(wx * amplitude, wz * amplitude);
}

float GeologicalFormation::layerHardness(std::uint64_t layer) const {
    const std::uint64_t hash = mix64(
        layer ^
        (static_cast<std::uint64_t>(seed_) * 0x9e3779b97f4a7c15ull) ^
        0x535452415441ull);
    const float unit = static_cast<float>((hash >> 8) & 0xffffffu) /
                       static_cast<float>(0x01000000u);
    return std::clamp(0.25f + 0.70f * unit, 0.25f, 0.95f);
}

std::uint8_t GeologicalFormation::layerIdAt(float x, float elevation,
                                             float z) const {
    if (!valid_ || !finiteFloat(x) || !finiteFloat(z) ||
        !finiteFloat(elevation)) {
        return 0u;
    }
    const double dot =
        static_cast<double>(x) * beddingNormal_.x +
        static_cast<double>(elevation) * beddingNormal_.y +
        static_cast<double>(z) * beddingNormal_.z;
    const double coordinate =
        dot / static_cast<double>(strataThicknessMeters_);
    if (!std::isfinite(coordinate) ||
        coordinate <= -9.0e15 || coordinate >= 9.0e15) {
        return 0u;
    }
    const std::int64_t layer = static_cast<std::int64_t>(
        std::floor(coordinate));
    const std::int64_t wrapped = ((layer % 16) + 16) % 16;
    return static_cast<std::uint8_t>(wrapped);
}

GeologicalFormation::Fields GeologicalFormation::computeFields(
    float x, float z) const {
    Fields f;
    if (!valid_ || !config_.formation.enabled ||
        !finiteFloat(x) || !finiteFloat(z)) {
        return f;
    }
    const GeologicalFormationConfig& formationConfig = config_.formation;
    const float intensity = formationConfig.intensity;
    const float mountainStrength = formationConfig.mountainFormationStrength;
    const float valleyStrength = formationConfig.valleyFormationStrength;
    const float ridgeDefinition = formationConfig.ridgeDefinition;
    const float layerInfluence = formationConfig.geologicalLayerInfluence;
    const float fineIntensity = formationConfig.fineDetailIntensity;
    const int bands = formationConfig.effectiveRefinementLevel();

    const float strikeWobble = seededPerlin(
        x / (lambda0_ * 1.5f), z / (lambda0_ * 1.5f), seed_, 40u);
    const float strike = baseStrike_ + 0.35f * strikeWobble;
    const float cs = std::cos(strike);
    const float sn = std::sin(strike);
    const float warpU = seededPerlin(
        x / (lambda0_ * 0.8f), z / (lambda0_ * 0.8f), seed_, 41u) *
        0.08f * lambda0_;
    const float warpV = seededPerlin(
        x / (lambda0_ * 0.8f), z / (lambda0_ * 0.8f), seed_, 42u) *
        0.08f * lambda0_;
    const float px = x + warpU;
    const float pz = z + warpV;
    const float u = px * cs + pz * sn;
    const float v = -px * sn + pz * cs;

    // Band 1 (regional): broad uplift/basin systems, elongated along strike.
    const float reg1 = anisotropicNoise(
        u, v, lambda0_, 1.0f, 0.52f, seed_, 3u);
    const float reg2 = anisotropicNoise(
        u, v, lambda0_ * 0.55f, 1.25f, 0.55f, seed_, 4u);
    const float upliftSignal = 0.72f * reg1 + 0.28f * reg2;
    f.upliftMask = smoothstep(0.02f, 0.42f, upliftSignal);
    f.basinMask = smoothstep(0.03f, 0.38f, -upliftSignal);
    const float regRidgeN = anisotropicNoise(
        u, v, lambda0_ * 0.55f, 1.6f, 0.50f, seed_, 5u);
    const float regRidged = std::pow(
        clamp01(1.0f - std::fabs(regRidgeN)), 1.4f);
    const float regValleyN = anisotropicNoise(
        u, v, lambda0_ * 0.75f, 1.55f, 0.60f, seed_, 6u);
    const float regionalValley = std::pow(
        clamp01(1.0f - std::fabs(regValleyN)), 2.2f);
    const float mountainSystem =
        f.upliftMask * (0.55f + 0.45f * regRidged);
    f.regionalValleyInfluence = clamp01(
        regionalValley * (0.55f + 0.45f * (1.0f - f.upliftMask)));
    f.bandOffsets[0] = intensity *
        (mountainStrength * 150.0f * mountainSystem -
         valleyStrength * 85.0f * f.basinMask -
         valleyStrength * 38.0f * f.regionalValleyInfluence);

    // Band 2 (major geological formations): ridges, valleys, escarpments.
    if (bands >= 2) {
        const float ridgeN1 = anisotropicNoise(
            u, v, lambda1_, 1.7f, 0.52f, seed_, 7u);
        const float ridgeN2 = anisotropicNoise(
            u, v, lambda1_ * 0.5f, 1.45f, 0.55f, seed_, 8u);
        const float ridgeExponent = 1.0f + 2.6f * ridgeDefinition;
        const float ridgeCore =
            0.68f * std::pow(clamp01(1.0f - std::fabs(ridgeN1)),
                             ridgeExponent) +
            0.32f * std::pow(clamp01(1.0f - std::fabs(ridgeN2)),
                             ridgeExponent * 1.15f);
        const float ridgeMask = f.upliftMask *
            (1.0f - 0.55f * clamp01(f.basinMask +
                                    regionalValley * 0.5f));
        f.majorRidgeInfluence = clamp01(ridgeCore * ridgeMask);

        const float valleyN1 = anisotropicNoise(
            u, v, lambda1_, 1.5f, 0.62f, seed_, 9u);
        const float majorValleyLine = std::pow(
            clamp01(1.0f - std::fabs(valleyN1)), 1.9f);
        f.majorValleyInfluence = clamp01(
            majorValleyLine *
            (0.55f + 0.45f * std::max(
                f.basinMask, 1.0f - f.upliftMask * 0.6f)));

        const float escN = anisotropicNoise(
            u, v, lambda1_ * 1.3f, 1.6f, 0.52f, seed_, 10u);
        const float escWidth = 0.02f;
        const float escStep = smoothstep(-escWidth, escWidth, escN);
        f.escarpmentInfluence = clamp01(
            (1.0f - smoothstep(0.0f, 0.12f, std::fabs(escN))) *
            f.upliftMask);
        f.bandOffsets[1] = intensity *
            (mountainStrength * (0.62f + 0.38f * ridgeDefinition) *
                 95.0f * f.majorRidgeInfluence -
             valleyStrength * 42.0f * f.majorValleyInfluence) +
            (escStep - 0.5f) * 26.0f *
                intensity * (0.35f + 0.65f * layerInfluence) *
                f.upliftMask;
    }

    // Band 3 (medium geological detail): secondary ridges/ravines; the
    // base-height-dependent strata terraces are applied in heightOffsetAt.
    if (bands >= 3) {
        const float secRidgeN = anisotropicNoise(
            u, v, lambda2_, 1.55f, 0.60f, seed_, 11u);
        const float secRidge = std::pow(
            clamp01(1.0f - std::fabs(secRidgeN)),
            1.25f + 1.8f * ridgeDefinition);
        f.mediumRidgeInfluence = clamp01(
            secRidge * f.upliftMask *
            (1.0f - 0.5f * f.majorValleyInfluence));
        const float medValleyN = anisotropicNoise(
            u, v, lambda2_, 1.45f, 0.65f, seed_, 12u);
        const float medValley = std::pow(
            clamp01(1.0f - std::fabs(medValleyN)), 1.8f);
        f.mediumValleyInfluence = clamp01(
            medValley *
            (0.5f + 0.5f * std::max(f.upliftMask, f.basinMask)));
        f.bandOffsets[2] = intensity *
            (mountainStrength * (0.35f + 0.65f * ridgeDefinition) *
                 20.0f * f.mediumRidgeInfluence -
             valleyStrength * 13.0f * f.mediumValleyInfluence);
    }

    f.ridgeInfluence = clamp01(
        0.35f * f.upliftMask * regRidged +
        0.65f * f.majorRidgeInfluence +
        (bands >= 3 ? 0.25f * f.mediumRidgeInfluence : 0.0f));
    f.valleyInfluence = clamp01(std::max(
        std::max(0.75f * f.regionalValleyInfluence, 0.65f * f.basinMask),
        std::max(0.75f * f.majorValleyInfluence,
                 (bands >= 3 ? 0.45f * f.mediumValleyInfluence : 0.0f))));
    f.erosionInfluence = clamp01(
        0.35f * f.valleyInfluence +
        0.25f * f.escarpmentInfluence +
        0.20f * f.ridgeInfluence * (1.0f - 0.5f * f.valleyInfluence) +
        0.20f * layerInfluence * clamp01(f.upliftMask + 0.25f));

    // Band 4 (fine surface structure): bounded rock fractures/channels.
    if (bands >= 4 && fineIntensity > 0.0f) {
        f.fineMask = clamp01(
            (0.25f + 0.75f * f.upliftMask) *
            (0.45f + 0.55f * std::max(f.majorRidgeInfluence,
                                      f.escarpmentInfluence)));
        const float fineN = anisotropicNoise(
            u, v, lambda3_, 1.7f, 0.65f, seed_, 13u);
        const float fineValleyN = anisotropicNoise(
            u, v, lambda3_, 1.45f, 0.70f, seed_, 14u);
        const float fineRidge = std::pow(
            clamp01(1.0f - std::fabs(fineN)),
            1.5f + 1.5f * ridgeDefinition);
        const float fineChannel = std::pow(
            clamp01(1.0f - std::fabs(fineValleyN)), 2.2f);
        f.fineRidgeInfluence = clamp01(fineRidge * f.fineMask);
        f.fineChannelInfluence = clamp01(
            fineChannel * (0.35f + 0.65f * f.fineMask));
        f.bandOffsets[3] = intensity * fineIntensity *
            ((4.5f + 2.5f * ridgeDefinition) * f.fineRidgeInfluence -
             (3.0f + 1.5f * std::min(valleyStrength, 1.5f)) *
                 f.fineChannelInfluence) *
            (0.70f + 0.30f * f.erosionInfluence);
    }

    f.regionalInfluence = clamp01(
        std::max(f.upliftMask, std::max(f.basinMask,
                                        f.regionalValleyInfluence)));
    f.formationInfluence = clamp01(
        clamp01(intensity) *
        (0.35f * f.regionalInfluence +
         0.35f * f.ridgeInfluence +
         0.25f * f.valleyInfluence +
         0.15f * f.erosionInfluence +
         0.10f * layerInfluence));

    GeologicalFormationClass cls = GeologicalFormationClass::Lowland;
    if (f.basinMask > 0.48f) {
        cls = GeologicalFormationClass::Basin;
    } else if (f.escarpmentInfluence > 0.55f &&
               f.upliftMask > 0.20f && layerInfluence > 0.05f) {
        cls = GeologicalFormationClass::Escarpment;
    } else if (f.majorRidgeInfluence > 0.50f && f.upliftMask > 0.35f) {
        cls = GeologicalFormationClass::RidgeBelt;
    } else if (f.upliftMask > 0.50f) {
        cls = GeologicalFormationClass::MountainRange;
    } else if (f.valleyInfluence > 0.55f) {
        cls = GeologicalFormationClass::Valley;
    } else if (layerInfluence > 0.15f &&
               f.upliftMask + 0.4f * f.escarpmentInfluence > 0.20f) {
        cls = GeologicalFormationClass::StrataBench;
    }
    f.formation = cls;

    int activeBand = 1;
    if (bands >= 2 &&
        (f.majorRidgeInfluence > 0.15f ||
         f.majorValleyInfluence > 0.15f ||
         f.escarpmentInfluence > 0.25f)) {
        activeBand = 2;
    }
    if (bands >= 3 &&
        (f.mediumRidgeInfluence > 0.20f ||
         f.mediumValleyInfluence > 0.20f ||
         (layerInfluence > 0.20f && f.upliftMask > 0.25f))) {
        activeBand = 3;
    }
    if (bands >= 4 && f.fineMask > 0.25f &&
        (f.fineRidgeInfluence > 0.15f ||
         f.fineChannelInfluence > 0.20f)) {
        activeBand = 4;
    }
    f.activeBand = static_cast<std::uint8_t>(activeBand);
    return f;
}

GeologicalFormationSample GeologicalFormation::sample(
    float x, float z, float surfaceHeightMeters) const {
    GeologicalFormationSample out;
    if (!valid_ || !config_.formation.enabled ||
        !finiteFloat(x) || !finiteFloat(z)) {
        return out;
    }
    out.geologicalOrientation = beddingNormal_;
    out.geologicalLayerId =
        layerIdAt(x, finiteFloat(surfaceHeightMeters) ? surfaceHeightMeters
                                                      : 0.0f,
                  z);
    const Fields f = computeFields(x, z);
    out.formation = f.formation;
    out.formationInfluence = f.formationInfluence;
    out.regionalInfluence = f.regionalInfluence;
    out.ridgeInfluence = f.ridgeInfluence;
    out.valleyInfluence = f.valleyInfluence;
    out.erosionInfluence = f.erosionInfluence;
    out.refinementBand = f.activeBand;
    return out;
}

float GeologicalFormation::heightOffsetAt(float x, float z,
                                           float baseHeightMeters) const {
    if (!valid_ || !config_.formation.enabled ||
        !finiteFloat(x) || !finiteFloat(z) ||
        !finiteFloat(baseHeightMeters)) {
        return 0.0f;
    }
    const GeologicalFormationConfig& formationConfig = config_.formation;
    const float intensity = formationConfig.intensity;
    const float layerInfluence = formationConfig.geologicalLayerInfluence;
    const int bands = formationConfig.effectiveRefinementLevel();
    if (bands <= 0) return 0.0f;

    const Fields f = computeFields(x, z);
    float offset = f.bandOffsets[0] + f.bandOffsets[1] + f.bandOffsets[2];

    if (bands >= 3 && layerInfluence > 0.0f) {
        const float preStrataHeight = baseHeightMeters + offset;
        const float xi = (x * beddingNormal_.x +
                          preStrataHeight * beddingNormal_.y +
                          z * beddingNormal_.z) /
                         strataThicknessMeters_;
        if (std::isfinite(xi) && xi > -9.0e6f && xi < 9.0e6f) {
            const float floorXi = std::floor(xi);
            const float frac = xi - floorXi;
            const float qfrac = smoothstep(0.32f, 0.68f, frac);
            const float deltaXi = (floorXi + qfrac) - xi;
            const std::int64_t layer = static_cast<std::int64_t>(floorXi);
            const float hardness = layerHardness(
                static_cast<std::uint64_t>(layer));
            const float verticalScale = strataThicknessMeters_ /
                std::max(beddingNormal_.y, 0.25f);
            const float layerMask =
                0.35f + 0.65f * clamp01(
                    std::max(f.upliftMask,
                             f.escarpmentInfluence * 0.8f) +
                    0.25f * f.basinMask);
            const float hardnessScale = 0.75f + 0.50f * hardness;
            offset += std::clamp(
                deltaXi * verticalScale * layerInfluence *
                    layerMask * hardnessScale * intensity,
                -strataThicknessMeters_, strataThicknessMeters_);
        }
    }

    offset += f.bandOffsets[3];
    if (!std::isfinite(offset)) return 0.0f;
    return offset;
}
