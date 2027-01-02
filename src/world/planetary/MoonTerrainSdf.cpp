#include "src/world/planetary/MoonTerrainSdf.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include <stb/stb_perlin.h>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kGaussianRimSigma = 0.18f;
constexpr float kGaussianRimCenter = 0.95f;

uint64_t splitmix64(uint64_t& state) {
    state += 0x9e3779b97f4a7c15ull;
    uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

float unitFloat(uint64_t& state) {
    // 24 deterministic mantissa bits in [0, 1].
    return static_cast<float>(splitmix64(state) >> 40) *
           (1.0f / 16777216.0f);
}

glm::vec3 randomUnitDirection(uint64_t& state) {
    const float z = 2.0f * unitFloat(state) - 1.0f;
    const float phi = 2.0f * kPi * unitFloat(state);
    const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    glm::vec3 dir(r * std::cos(phi), z, r * std::sin(phi));
    const float len = glm::length(dir);
    if (!std::isfinite(len) || len < 1.0e-5f)
        return glm::vec3(0.0f, 0.0f, 1.0f);
    return dir / len;
}

glm::vec3 hashOffset(uint64_t seed, uint32_t salt) {
    uint64_t state = seed * 0x9e3779b97f4a7c15ull ^
                     (static_cast<uint64_t>(salt) * 0xbf58476d1ce4e5b9ull) ^
                     0x94d049bb133111ebull;
    auto component = [&](uint32_t index) {
        uint64_t s = state + static_cast<uint64_t>(index) * 0x632be59bd9b4e019ull;
        const uint64_t v = splitmix64(s);
        return static_cast<float>(v >> 40) * (1.0f / 16777216.0f) * 64.0f - 32.0f;
    };
    return glm::vec3(component(0), component(1), component(2));
}

glm::vec3 normalizedOrFallback(const glm::vec3& direction) {
    const float len = glm::length(direction);
    if (!std::isfinite(len) || len < 1.0e-6f)
        return glm::vec3(0.0f, 0.0f, 1.0f);
    return direction / len;
}

} // namespace

MoonTerrainSdf::MoonTerrainSdf(const MoonTerrainParameters& parameters)
    : parameters_(parameters) {
    // Invalid parameters fall back to a safe deterministic default so a
    // misconfigured scene cannot create a non-finite SDF or an empty octree.
    std::string error;
    if (!parameters_.isValid(&error)) {
        parameters_ = MoonTerrainParameters{};
    }
    baseRadius_ = parameters_.baseRadiusMeters;
    buildCraters();
    buildNoiseAndSlopeBounds();
    m_center = glm::vec3(0.0f);
    m_sphere = BoundingSphere(glm::vec3(0.0f),
                              baseRadius_ + maxAbsRelief_ * 1.02f + 64.0f);
}

void MoonTerrainSdf::buildCraters() {
    craters_.clear();
    const int requestedTotal = parameters_.largeCraterCount +
                               parameters_.mediumCraterCount +
                               parameters_.smallCraterCount;
    if (requestedTotal <= 0) return;
    craters_.reserve(static_cast<std::size_t>(requestedTotal));

    uint64_t state = parameters_.seed * 0xd6e8feb86659fd93ull ^
                     0xa0761d6478bd642full;

    struct ClassSpec {
        int count;
        float minRadius;
        float maxRadius;
    };
    const ClassSpec classes[3] = {
        {parameters_.largeCraterCount,
         parameters_.largeCraterMinRadiusMeters,
         parameters_.largeCraterMaxRadiusMeters},
        {parameters_.mediumCraterCount,
         parameters_.mediumCraterMinRadiusMeters,
         parameters_.mediumCraterMaxRadiusMeters},
        {parameters_.smallCraterCount,
         parameters_.smallCraterMinRadiusMeters,
         parameters_.smallCraterMaxRadiusMeters}};

    for (const ClassSpec& spec : classes) {
        int placed = 0;
        const int maxAttempts = std::max(64, spec.count * 512);
        int attempts = 0;
        while (placed < spec.count && attempts < maxAttempts) {
            ++attempts;
            const float u = unitFloat(state);
            const float radius =
                spec.minRadius + (spec.maxRadius - spec.minRadius) * u;
            const glm::vec3 dir = randomUnitDirection(state);
            // Small angular jitter is part of the directional draw; radii are
            // identical-scale in metres so the angular check below uses the
            // Moon reference radius.
            const float support = parameters_.craterSupportFactor * radius;
            bool overlaps = false;
            for (const MoonTerrainCrater& other : craters_) {
                const float cosAngle = std::clamp(glm::dot(dir, other.direction),
                                                  -1.0f, 1.0f);
                const float angle = std::acos(cosAngle);
                const float arc = angle * baseRadius_;
                if (arc < (support + other.supportRadiusMeters) * 0.98f) {
                    overlaps = true;
                    break;
                }
            }
            if (overlaps) continue;

            MoonTerrainCrater crater;
            crater.direction = dir;
            crater.radiusMeters = radius;
            crater.depthMeters = std::clamp(parameters_.craterDepthRatio * radius,
                                            20.0f, 9000.0f);
            crater.rimHeightMeters = std::clamp(
                parameters_.craterRimRatio * crater.depthMeters, 8.0f, 2400.0f);
            crater.supportRadiusMeters = support;
            const float angularSupport =
                std::min(kPi, support / baseRadius_);
            crater.cosSupport = std::cos(angularSupport);
            craters_.push_back(crater);
            ++placed;
        }
    }
}

void MoonTerrainSdf::buildNoiseAndSlopeBounds() {
    baseOctaves_.clear();
    ridgeOctaves_.clear();
    fineOctaves_.clear();

    const float baseScale = parameters_.baseReliefScale;
    const float roughScale = parameters_.roughReliefScale;

    struct OctaveSpec {
        uint32_t salt;
        float frequency;
        float amplitude;
    };
    const OctaveSpec baseSpecs[] = {
        {1u, 1.6f, 1200.0f * baseScale},
        {2u, 3.7f, 550.0f * baseScale},
        {3u, 7.9f, 180.0f * baseScale}};
    const OctaveSpec ridgeSpecs[] = {
        {11u, 5.2f, 800.0f * baseScale},
        {12u, 11.3f, 380.0f * baseScale},
        {13u, 23.7f, 140.0f * baseScale}};
    const OctaveSpec fineSpecs[] = {
        {21u, 40.0f, 85.0f * roughScale},
        {22u, 95.0f, 36.0f * roughScale},
        {23u, 220.0f, 14.0f * roughScale},
        {24u, 520.0f, 5.5f * roughScale},
        {25u, 1200.0f, 2.0f * roughScale},
        {26u, 2800.0f, 0.8f * roughScale},
        {27u, 6000.0f, 0.3f * roughScale}};

    for (const OctaveSpec& spec : baseSpecs) {
        baseOctaves_.push_back({spec.frequency, spec.amplitude,
                                hashOffset(parameters_.seed, spec.salt)});
    }
    for (const OctaveSpec& spec : ridgeSpecs) {
        ridgeOctaves_.push_back({spec.frequency, spec.amplitude,
                                 hashOffset(parameters_.seed, spec.salt)});
    }
    for (const OctaveSpec& spec : fineSpecs) {
        fineOctaves_.push_back({spec.frequency, spec.amplitude,
                                hashOffset(parameters_.seed, spec.salt)});
    }
    mareOffset_ = hashOffset(parameters_.seed, 31u);
    mareBiasMeters_ = -1100.0f * baseScale;

    float baseSum = 0.0f;
    float slopePerRadian = 0.0f;
    float baseRadial = 0.0f;
    for (const NoiseOctave& octave : baseOctaves_) {
        baseSum += octave.amplitude;
        // |grad stb_perlin_noise3| <= 3 per unit frequency; the highland/maria
        // weighting shifts amplitude by at most a factor 2 and adds mask slope.
        slopePerRadian += octave.amplitude * octave.frequency * 3.0f * 2.0f;
        baseRadial += octave.amplitude;
    }
    float ridgeSum = 0.0f;
    for (const NoiseOctave& octave : ridgeOctaves_) {
        ridgeSum += octave.amplitude;
        // d/dn (1-|n|)^2 <= 2, multiplied by 3 per unit frequency and the
        // highland mask factor; 2x safety covers the mask derivative.
        slopePerRadian += octave.amplitude * octave.frequency * 6.0f * 2.0f;
    }
    float fineSum = 0.0f;
    for (const NoiseOctave& octave : fineOctaves_) {
        fineSum += octave.amplitude;
        slopePerRadian += octave.amplitude * octave.frequency * 3.0f;
    }

    float craterRadialExtent = 0.0f;
    float craterSlope = 0.0f;
    for (const MoonTerrainCrater& crater : craters_) {
        craterRadialExtent = std::max(
            craterRadialExtent, crater.depthMeters + crater.rimHeightMeters);
        const float radius = std::max(crater.radiusMeters, 1.0f);
        // Analytic derivatives of the bowl and Gaussian rim profiles, with
        // safety factors; craters are non-overlapping in support so the
        // maximum (not the sum) bounds the crater component at any point.
        const float slope =
            (2.0f * crater.depthMeters + 6.0f * crater.rimHeightMeters) /
            radius;
        craterSlope = std::max(craterSlope, slope);
    }

    maxAbsRelief_ = baseRadial + std::abs(mareBiasMeters_) + ridgeSum +
                    fineSum + craterRadialExtent;
    // Convert the height slope per radian to the 3D p-space tangential
    // gradient (directional derivative / base radius).
    const float dimensionlessSlope =
        (slopePerRadian / baseRadius_) + craterSlope;
    maxSlope_ = dimensionlessSlope;
    // The radial derivative of |p| is 1; the tangential derivative of h is
    // bounded by maxSlope_. The Lipschitz constant of the raw field is
    // sqrt(1 + maxSlope^2); a small safety margin covers float rounding.
    lipschitzFactor_ = std::sqrt(1.0f + maxSlope_ * maxSlope_) * 1.02f;
    if (!std::isfinite(lipschitzFactor_) || lipschitzFactor_ < 1.0f)
        lipschitzFactor_ = 1.0f;
}

float MoonTerrainSdf::noiseFbm(const glm::vec3& unitDirection,
                               const std::vector<NoiseOctave>& octaves) const {
    float total = 0.0f;
    for (const NoiseOctave& octave : octaves) {
        const glm::vec3 q = unitDirection * octave.frequency + octave.offset;
        total += octave.amplitude *
                 stb_perlin_noise3(q.x, q.y, q.z, 0, 0, 0);
    }
    return total;
}

float MoonTerrainSdf::ridgeFbm(const glm::vec3& unitDirection,
                               const std::vector<NoiseOctave>& octaves) const {
    float total = 0.0f;
    for (const NoiseOctave& octave : octaves) {
        const glm::vec3 q = unitDirection * octave.frequency + octave.offset;
        const float n = stb_perlin_noise3(q.x, q.y, q.z, 0, 0, 0);
        const float ridge = 1.0f - std::fabs(n);
        total += octave.amplitude * ridge * ridge;
    }
    return total;
}

float MoonTerrainSdf::craterElevation(const glm::vec3& unitDirection) const {
    float total = 0.0f;
    for (const MoonTerrainCrater& crater : craters_) {
        const float cosAngle = glm::dot(unitDirection, crater.direction);
        if (cosAngle < crater.cosSupport) continue;
        const float angle = std::acos(std::clamp(cosAngle, -1.0f, 1.0f));
        const float distance = angle * baseRadius_;
        const float x = distance / std::max(crater.radiusMeters, 1.0f);
        const float support = parameters_.craterSupportFactor;
        if (x >= support) continue;
        float height = 0.0f;
        if (x < 1.0f) {
            const float t = 1.0f - x * x;
            height -= crater.depthMeters * t * t;
        }
        const float y = (x - kGaussianRimCenter) / kGaussianRimSigma;
        height += crater.rimHeightMeters * std::exp(-y * y);
        total += height;
    }
    return total;
}

float MoonTerrainSdf::elevationAtDirection(const glm::vec3& direction) const {
    const glm::vec3 dir = normalizedOrFallback(direction);
    const float base = noiseFbm(dir, baseOctaves_);
    const float mareNoise = stb_perlin_noise3(
        dir.x * 1.15f + mareOffset_.x, dir.y * 1.15f + mareOffset_.y,
        dir.z * 1.15f + mareOffset_.z, 0, 0, 0);
    const float t = std::clamp((mareNoise - 0.02f) / 0.42f, 0.0f, 1.0f);
    const float mare = t * t * (3.0f - 2.0f * t);
    const float highland = 1.0f - mare;
    float height = base * (0.68f + 0.32f * highland) +
                   mareBiasMeters_ * mare;
    height += ridgeFbm(dir, ridgeOctaves_) * highland;
    height += noiseFbm(dir, fineOctaves_);
    height += craterElevation(dir);
    return height;
}

float MoonTerrainSdf::distance(const glm::vec3& p) const {
    const float radial = glm::length(p);
    if (!std::isfinite(radial) || radial < 1.0e-4f) {
        return -(baseRadius_ + maxAbsRelief_) / lipschitzFactor_;
    }
    const glm::vec3 dir = p / radial;
    const float raw = radial - baseRadius_ - elevationAtDirection(dir);
    return raw / lipschitzFactor_;
}

float MoonTerrainSdf::surfaceRadiusAtDirection(
    const glm::vec3& direction) const {
    return baseRadius_ + elevationAtDirection(direction);
}

glm::vec3 MoonTerrainSdf::surfacePointAtDirection(
    const glm::vec3& direction) const {
    const glm::vec3 dir = normalizedOrFallback(direction);
    return dir * surfaceRadiusAtDirection(dir);
}

ContainmentType MoonTerrainSdf::check(const BoundingCube& cube) const {
    return m_sphere.test(cube);
}

bool MoonTerrainSdf::isContained(const BoundingCube& cube) const {
    return cube.contains(m_sphere);
}
