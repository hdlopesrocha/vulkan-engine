#include "src/world/vegetation/VegetationDensityField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "src/core/math/Perlin2D.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float mixValue(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

inline float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0 + 1.0e-8f)) return value >= edge1 ? 1.0f : 0.0f;
    const float t = clamp01((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

// Smooth compact bell: 1 at preferred, 0 at |value - preferred| >= tolerance.
inline float bandBell(float value, float preferred, float tolerance) {
    const float tol = std::max(tolerance, 1.0e-4f);
    const float t = std::fabs(value - preferred) / tol;
    if (!(t < 1.0f)) return 0.0f;
    return 0.5f + 0.5f * std::cos(kPi * t);
}

inline float elevationRamp(float value, const VegetationProfile& profile) {
    if (!(value > profile.minElevationMeters) ||
        !(value < profile.maxElevationMeters)) {
        return 0.0f;
    }
    if (value < profile.preferredMinElevationMeters) {
        return smoothstep(profile.minElevationMeters,
                          profile.preferredMinElevationMeters, value);
    }
    if (value > profile.preferredMaxElevationMeters) {
        return 1.0f - smoothstep(profile.preferredMaxElevationMeters,
                                 profile.maxElevationMeters, value);
    }
    return 1.0f;
}

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint32_t hashText(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ull;
    }
    return static_cast<std::uint32_t>(mix64(hash));
}

float unitFromHash(std::uint64_t hash) {
    return static_cast<float>((hash >> 40) & 0xffffffu) / 16777216.0f;
}

constexpr EnvironmentProperty kDensityFieldProperties =
    EnvironmentProperty::Elevation | EnvironmentProperty::Slope |
    EnvironmentProperty::Orientation | EnvironmentProperty::RidgeValley |
    EnvironmentProperty::GeologicalClass | EnvironmentProperty::RockExposure |
    EnvironmentProperty::RockHardness | EnvironmentProperty::SoilClass |
    EnvironmentProperty::SoilDepth | EnvironmentProperty::Moisture |
    EnvironmentProperty::FormationClass |
    EnvironmentProperty::FormationStructure |
    EnvironmentProperty::FlowDirection |
    EnvironmentProperty::FlowAccumulation |
    EnvironmentProperty::Watershed |
    EnvironmentProperty::ChannelPotential |
    EnvironmentProperty::WaterProximity |
    EnvironmentProperty::HydrologyMoisture |
    EnvironmentProperty::FloodWetland |
    EnvironmentProperty::ErosionPotential |
    EnvironmentProperty::Temperature |
    EnvironmentProperty::Precipitation |
    EnvironmentProperty::ClimateMoisture |
    EnvironmentProperty::Wind |
    EnvironmentProperty::SolarExposure |
    EnvironmentProperty::Snow |
    EnvironmentProperty::RainShadow;

} // namespace

VegetationDensityField::VegetationDensityField(
    std::shared_ptr<const EnvironmentalField> field,
    const VegetationDensityConfig& config,
    std::vector<VegetationProfile> profiles,
    std::shared_ptr<const LinearFeatureNetwork> linearFeatures)
    : field_(std::move(field)),
      linearFeatures_(std::move(linearFeatures)),
      config_(config),
      profiles_(std::move(profiles)) {
    config_.sanitize();
    for (VegetationProfile& profile : profiles_) profile.sanitize();
    valid_ = field_ != nullptr && field_->valid() && !profiles_.empty();
}

bool VegetationDensityField::profileEnabled(std::size_t index) const {
    if (index >= profiles_.size() || index >= 32u) return false;
    return ((config_.enabledProfileMask >> index) & 1u) != 0u;
}

std::size_t VegetationDensityField::enabledProfileCount() const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < profiles_.size() && i < 32u; ++i) {
        if (profileEnabled(i)) ++count;
    }
    return count;
}

bool VegetationDensityField::sampleField(float x, float z,
                                         EnvironmentFieldSample& out) const {
    if (!valid_ || !field_) return false;
    return field_->sample(x, z, kDensityFieldProperties, out);
}

std::uint32_t VegetationDensityField::profileSeed(
    std::size_t profileIndex) const {
    if (profileIndex >= profiles_.size()) return 0u;
    return config_.seed ^ hashText(profiles_[profileIndex].id) ^
           static_cast<std::uint32_t>(profileIndex * 0x9e3779b9u);
}

bool VegetationDensityField::hasFeatureClearance() const {
    return linearFeatures_ != nullptr && linearFeatures_->valid() &&
           linearFeatures_->config().vegetationClearanceEnabled;
}

float VegetationDensityField::featureClearanceAt(float x, float z) const {
    if (!hasFeatureClearance()) return 1.0f;
    return linearFeatures_->vegetationClearanceAt(x, z);
}

float VegetationDensityField::spatialVariationAt(
    float x, float z, std::size_t profileIndex) const {
    const float base = spatialVariationBaseAt(x, z, profileIndex);
    if (!(base > 0.0f)) return 0.0f;
    const float clearance = featureClearanceAt(x, z);
    if (!(clearance > 0.0f)) return 0.0f;
    return clamp01(base * clearance);
}

float VegetationDensityField::spatialVariationBaseAt(
    float x, float z, std::size_t profileIndex) const {
    if (!valid_ || profileIndex >= profiles_.size() ||
        !std::isfinite(x) || !std::isfinite(z)) {
        return 0.0f;
    }
    const VegetationProfile& profile = profiles_[profileIndex];
    const float scaleFactor =
        std::clamp(profile.preferredScaleMeters / 256.0f, 0.25f, 2.0f);
    const float scale =
        std::max(4.0f, config_.forestPatchScaleMeters * scaleFactor);
    const std::uint32_t seed = profileSeed(profileIndex);
    const float ox = unitFromHash(mix64(seed ^ 0x11111111ull)) * 19.0f - 9.5f;
    const float oz = unitFromHash(mix64(seed ^ 0x22222222ull)) * 19.0f - 9.5f;
    const float tex =
        unitFromHash(mix64(seed ^ 0x33333333ull)) * 17.0f - 8.5f;
    const float tez =
        unitFromHash(mix64(seed ^ 0x44444444ull)) * 17.0f - 8.5f;

    // Domain warp before a single coherent multi-scale potential. The three
    // octave terms are summed into one potential (not multiplied) so the
    // large-scale structure dominates while fine gaps create irregular edges.
    const float warpX = Perlin2D::sample(
        glm::vec2(x / (scale * 0.85f) + ox,
                  z / (scale * 0.92f) + oz));
    const float warpZ = Perlin2D::sample(
        glm::vec2(x / (scale * 0.90f) - oz + 3.1f,
                  z / (scale * 0.87f) + ox - 5.7f));
    const float px = x + warpX * 0.22f * scale;
    const float pz = z + warpZ * 0.22f * scale;

    const float n1 = Perlin2D::sample(
        glm::vec2(px / (scale * 1.15f) + tex,
                  pz / (scale * 1.15f) + tez));
    const float n2 = Perlin2D::sample(
        glm::vec2(px / (scale * 0.47f) - tez + 7.3f,
                  pz / (scale * 0.47f) + tex - 2.4f));
    const float n3 = Perlin2D::sample(
        glm::vec2(px / (scale * 0.19f) + tex * 0.7f + 1.9f,
                  pz / (scale * 0.19f) - tez * 0.7f + 4.6f));
    const float combined = std::clamp(
        (0.55f * n1 + 0.28f * n2 + 0.17f * n3) * 1.25f, -1.0f, 1.0f);
    const float potential = clamp01(0.5f + 0.5f * combined);

    const float clustering = clamp01(
        config_.clustering * (0.55f + 0.45f * profile.clustering));
    const float width = mixValue(0.48f, 0.10f, clustering);
    const float center = 0.52f - 0.04f * clustering;
    return clamp01(smoothstep(center - width, center + width, potential));
}

void VegetationDensityField::computeProfile(
    const EnvironmentFieldSample& fieldSample, float x, float z,
    std::size_t profileIndex, bool enabled, VegetationDensitySample& out) const {
    out = VegetationDensitySample{};
    const VegetationProfile& profile = profiles_[profileIndex];
    out.profileIndex = static_cast<int>(profileIndex);
    out.layer = profile.layer;
    out.enabled = enabled;
    out.valid = true;

    const float heightAboveWater =
        fieldSample.elevationMeters - field_->waterLevelMeters();
    const float alluvialScale =
        std::max(3.0f * field_->config().alluvialBandMeters, 1.0f);
    float waterProximity =
        heightAboveWater <= 0.0f
            ? 1.0f
            : std::exp(-heightAboveWater / alluvialScale);
    float moistureValue = fieldSample.moisture;
    const bool hydrologyActive = fieldSample.hydrologyAvailable;
    float hydropMoisture = 0.0f;
    float wetlandSuitability = 0.0f;
    float floodSusceptibility = 0.0f;
    float waterDistanceMeters = 0.0f;
    float channelExposure = 0.0f;
    float channelSuppression = 1.0f;
    if (hydrologyActive) {
        hydropMoisture = clamp01(fieldSample.hydrology.hydrologyMoisture);
        wetlandSuitability =
            clamp01(fieldSample.hydrology.wetlandSuitability);
        floodSusceptibility =
            clamp01(fieldSample.hydrology.floodSusceptibility);
        waterDistanceMeters =
            std::max(0.0f, fieldSample.hydrology.waterDistanceMeters);
        waterProximity = std::max(
            waterProximity, clamp01(fieldSample.hydrology.waterProximity));
        moistureValue = clamp01(std::max(
            moistureValue, 0.45f * moistureValue + 0.55f * hydropMoisture));
        const bool lakeOrOcean =
            fieldSample.hydrology.lake || fieldSample.hydrology.ocean;
        channelExposure =
            (fieldSample.hydrology.channelMember && !lakeOrOcean) ? 1.0f : 0.0f;
        channelSuppression =
            lakeOrOcean ? 0.0f : (channelExposure > 0.5f ? 0.05f : 1.0f);
    }
    // Phase 8 spatial climate response. Absent climate (default/disabled)
    // leaves all legacy computations bit-identical.
    const bool climateActive = fieldSample.climateAvailable;
    float climateAvailableCore = 1.0f;
    if (climateActive) {
        const ClimateSample& climate = fieldSample.climate;
        const float tempSuit = bandBell(
            climate.temperatureC, profile.temperaturePreferenceC,
            profile.temperatureToleranceC);
        const float precipNorm =
            clamp01(climate.precipitationMmPerYear / 2500.0f);
        const float precipSuit = bandBell(
            precipNorm, profile.precipitationPreference,
            profile.precipitationTolerance);
        const float climateMoistSuit = bandBell(
            climate.moistureAvailability, profile.moisturePreference,
            profile.moistureTolerance);
        const float windSuit = bandBell(
            climate.windExposure, profile.windExposurePreference,
            profile.windExposureTolerance);
        const float product =
            tempSuit * precipSuit * climateMoistSuit * windSuit;
        climateAvailableCore = product > 0.0f
            ? std::pow(product, 1.0f / 4.0f)
            : 0.0f;
        const float snowSuppression = clamp01(
            1.0f - (1.0f - clamp01(profile.snowTolerance)) *
                       clamp01(climate.snowCoverage) * 0.85f);
        const bool groundLayer =
            profile.layer == VegetationLayer::Grass ||
            profile.layer == VegetationLayer::GroundCover;
        const float seasonalBase =
            clamp01(climate.seasonalVegetationFactor);
        float seasonal = groundLayer
            ? seasonalBase * snowSuppression
            : mixValue(0.75f, 1.0f, seasonalBase) *
                  (1.0f - 0.50f *
                             (1.0f - clamp01(profile.snowTolerance)) *
                             clamp01(climate.snowCoverage));
        seasonal = clamp01(seasonal);
        out.climateActive = true;
        out.climateTemperatureC = climate.temperatureC;
        out.climatePrecipitationMmPerYear = climate.precipitationMmPerYear;
        out.climateSnowCoverage = climate.snowCoverage;
        out.climateMoistureAvailability = climate.moistureAvailability;
        out.climateTemperatureSuitability = tempSuit;
        out.climatePrecipitationSuitability = precipSuit;
        out.climateMoistureSuitability = climateMoistSuit;
        out.climateWindSuitability = windSuit;
        out.climateSuitability = climateAvailableCore;
        out.climateSnowSuppression = snowSuppression;
        out.climateSeasonalFactor = seasonal;
    }
    const float elevation = elevationRamp(heightAboveWater, profile);
    const float slope =
        bandBell(fieldSample.slope, profile.preferredSlope,
                 profile.slopeTolerance);
    const float moisture =
        bandBell(moistureValue, profile.moisturePreference,
                 profile.moistureTolerance) *
        bandBell(waterProximity, profile.waterProximityPreference,
                 profile.waterProximityTolerance);
    const float rockExposure =
        bandBell(fieldSample.rockExposure, profile.rockExposurePreference,
                 profile.rockExposureTolerance);
    const float soilDepth =
        bandBell(fieldSample.soilDepthMeters, profile.soilDepthPreference,
                 profile.soilDepthTolerance);
    const std::size_t soilIndex = static_cast<std::size_t>(fieldSample.soilClass);
    const float soilWeight =
        soilIndex < profile.soilClassWeights.size()
            ? profile.soilClassWeights[soilIndex]
            : 1.0f;
    const float soil = soilDepth * soilWeight;

    const float morphology =
        fieldSample.ridgeScore - fieldSample.valleyScore;
    const float ridgeValley =
        bandBell(morphology, profile.ridgeValleyPreference,
                 profile.ridgeValleyTolerance);

    float aspect = 1.0f;
    if (profile.aspectWeight > 0.0f) {
        const float delta =
            fieldSample.aspectRadians - profile.preferredAspectRadians;
        const float angular = std::fabs(
            std::atan2(std::sin(delta), std::cos(delta)));
        const float bell = bandBell(angular, 0.0f,
                                    profile.aspectToleranceRadians);
        aspect = 1.0f - profile.aspectWeight +
                 profile.aspectWeight * bell;
    }

    const std::size_t geoIndex =
        static_cast<std::size_t>(fieldSample.geologicalClass);
    const float geoClassWeight =
        geoIndex < profile.geologicalClassWeights.size()
            ? profile.geologicalClassWeights[geoIndex]
            : 1.0f;
    float formationWeight = 1.0f;
    if (field_->geologicalFormationEnabled()) {
        const std::size_t formationIndex =
            static_cast<std::size_t>(
                fieldSample.geologicalFormation.formation);
        if (formationIndex < profile.formationClassWeights.size())
            formationWeight = profile.formationClassWeights[formationIndex];
    }
    const float hardness =
        bandBell(fieldSample.rockHardness, profile.rockHardnessPreference,
                 profile.rockHardnessTolerance);

    const float elevationSuit =
        mixValue(1.0f, elevation, config_.elevationInfluence);
    const float slopeSuit =
        mixValue(1.0f, slope, config_.slopeInfluence);
    const float moistureSuit =
        mixValue(1.0f, moisture, config_.moistureInfluence);
    // The factors are combined as a geometric mean rather than a raw product
    // so several moderate preferences do not stack into near-zero density;
    // any genuinely unsuitable factor (value 0) still forces suitability 0.
    const float environmentalProduct =
        elevationSuit * slopeSuit * moistureSuit * rockExposure * soil *
        ridgeValley * aspect;
    const float environmentalCore = environmentalProduct > 0.0f
        ? std::pow(environmentalProduct, 1.0f / 7.0f)
        : 0.0f;
    float environmentalSuit =
        mixValue(1.0f, environmentalCore, config_.environmentalInfluence);
    if (hydrologyActive) {
        const float wetlandAffinity =
            clamp01((profile.moisturePreference - 0.50f) / 0.50f) *
            clamp01((profile.waterProximityPreference - 0.50f) / 0.50f);
        // Non-negative riparian/wetland affinity boost: wet ground near
        // channels/lakes favors moisture/water-loving profiles without
        // penalizing dry upland sites. Exposed channel/open-water suppression
        // is applied separately through channelSuppression.
        const float hydrologyBoost =
            1.0f + wetlandAffinity *
                       clamp01(0.45f * wetlandSuitability +
                               0.15f * hydropMoisture);
        environmentalSuit =
            clamp01(environmentalSuit * hydrologyBoost);
    }
    if (climateActive) {
        environmentalSuit = clamp01(
            environmentalSuit *
            mixValue(1.0f, climateAvailableCore,
                     clamp01(profile.climateInfluence)) *
            out.climateSeasonalFactor);
    }
    const float geologicalProduct =
        geoClassWeight * formationWeight * hardness;
    const float geologicalCore = geologicalProduct > 0.0f
        ? std::pow(geologicalProduct, 1.0f / 3.0f)
        : 0.0f;
    const float geologicalSuit =
        mixValue(1.0f, geologicalCore, config_.geologicalInfluence);
    const float clearance = featureClearanceAt(x, z);
    const float spatial =
        clamp01(spatialVariationBaseAt(x, z, profileIndex) * clearance);

    float layerScale = 1.0f;
    switch (profile.layer) {
        case VegetationLayer::Tree:
        case VegetationLayer::SmallTree:
        case VegetationLayer::Shrub:
            layerScale = config_.forestDensity;
            break;
        case VegetationLayer::Grass:
        case VegetationLayer::GroundCover:
            layerScale = config_.grassDensity;
            break;
        case VegetationLayer::Rock:
        case VegetationLayer::Count:
        default:
            layerScale = 1.0f;
            break;
    }
    const float intrinsic = enabled
        ? std::clamp(profile.baseDensity * environmentalSuit *
                         geologicalSuit * config_.globalDensity * layerScale *
                         channelSuppression,
                     0.0f, profile.maxDensity)
        : 0.0f;
    const float density = enabled
        ? std::clamp(intrinsic * spatial, 0.0f, profile.maxDensity)
        : 0.0f;

    out.density = density;
    out.intrinsicDensity = intrinsic;
    out.environmentalSuitability = environmentalSuit;
    out.geologicalSuitability = geologicalSuit;
    out.elevationSuitability = elevationSuit;
    out.slopeSuitability = slopeSuit;
    out.moistureSuitability = moistureSuit;
    out.rockExposureSuitability = rockExposure;
    out.soilSuitability = soil;
    out.geologicalClassSuitability = geoClassWeight;
    out.formationSuitability = formationWeight;
    out.ridgeValleySuitability = ridgeValley;
    out.aspectSuitability = aspect;
    out.hardnessSuitability = hardness;
    out.spatialVariation = spatial;
    out.featureClearance = clearance;
    out.moisture = fieldSample.moisture;
    out.rockExposure = fieldSample.rockExposure;
    out.formationInfluence =
        fieldSample.geologicalFormation.formationInfluence;
    out.waterProximity = waterProximity;
    out.heightAboveWaterMeters = heightAboveWater;
    out.slope = fieldSample.slope;
    out.hydrologyMoisture = hydropMoisture;
    out.wetlandSuitability = wetlandSuitability;
    out.floodSusceptibility = floodSusceptibility;
    out.waterDistanceMeters = waterDistanceMeters;
    out.channelExposure = channelExposure;
    out.hydrologyActive = hydrologyActive;
}

bool VegetationDensityField::sampleProfile(
    float x, float z, std::size_t profileIndex,
    VegetationDensitySample& out) const {
    out = VegetationDensitySample{};
    if (!valid_ || profileIndex >= profiles_.size() ||
        !std::isfinite(x) || !std::isfinite(z)) {
        return false;
    }
    EnvironmentFieldSample fieldSample;
    if (!sampleField(x, z, fieldSample)) return false;
    computeProfile(fieldSample, x, z, profileIndex,
                   profileEnabled(profileIndex), out);
    return true;
}

bool VegetationDensityField::selectProfile(
    float x, float z, VegetationLayer layer, float pick,
    VegetationDensitySample& out) const {
    out = VegetationDensitySample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    EnvironmentFieldSample fieldSample;
    if (!sampleField(x, z, fieldSample)) return false;

    // The profile selection mask is 32-bit, so at most 32 samples are live.
    // A fixed stack buffer avoids a heap allocation in the per-cell path.
    std::array<VegetationDensitySample, 32> candidates{};
    std::size_t candidateCount = 0;
    float total = 0.0f;
    const std::size_t count = std::min<std::size_t>(profiles_.size(), 32u);
    for (std::size_t i = 0; i < count; ++i) {
        if (!profileEnabled(i)) continue;
        if (profiles_[i].layer != layer) continue;
        VegetationDensitySample sample;
        computeProfile(fieldSample, x, z, i, true, sample);
        if (sample.density <= 1.0e-6f) continue;
        total += sample.density;
        candidates[candidateCount++] = sample;
    }
    if (!(total > 1.0e-6f)) return false;
    const float target =
        std::clamp(std::isfinite(pick) ? pick : 0.0f, 0.0f, 0.999999f) *
        total;
    float accumulated = 0.0f;
    for (std::size_t i = 0; i < candidateCount; ++i) {
        accumulated += candidates[i].density;
        if (target < accumulated) {
            out = candidates[i];
            return true;
        }
    }
    out = candidates[candidateCount - 1];
    return true;
}

bool VegetationDensityField::sampleLayerMaximum(
    float x, float z, VegetationLayer layer,
    VegetationDensitySample& out) const {
    out = VegetationDensitySample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    EnvironmentFieldSample fieldSample;
    if (!sampleField(x, z, fieldSample)) return false;

    bool found = false;
    float bestDensity = -1.0f;
    for (std::size_t i = 0; i < profiles_.size(); ++i) {
        if (!profileEnabled(i)) continue;
        if (profiles_[i].layer != layer) continue;
        VegetationDensitySample sample;
        computeProfile(fieldSample, x, z, i, true, sample);
        if (!found || sample.density > bestDensity) {
            found = true;
            bestDensity = sample.density;
            out = sample;
        }
    }
    return found;
}

bool VegetationDensityField::sampleTreeFamilyMaximum(
    float x, float z, int treeFamily,
    VegetationDensitySample& out) const {
    out = VegetationDensitySample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    EnvironmentFieldSample fieldSample;
    if (!sampleField(x, z, fieldSample)) return false;

    bool found = false;
    float bestDensity = -1.0f;
    for (std::size_t i = 0; i < profiles_.size(); ++i) {
        if (!profileEnabled(i)) continue;
        if (profiles_[i].layer != VegetationLayer::Tree &&
            profiles_[i].layer != VegetationLayer::SmallTree) {
            continue;
        }
        if (profiles_[i].treeFamily != treeFamily) continue;
        VegetationDensitySample sample;
        computeProfile(fieldSample, x, z, i, true, sample);
        if (!found || sample.density > bestDensity) {
            found = true;
            bestDensity = sample.density;
            out = sample;
        }
    }
    return found;
}

std::size_t VegetationDensityField::memoryBytes() const {
    std::size_t bytes = sizeof(*this) +
                        profiles_.capacity() * sizeof(VegetationProfile);
    // The shared linear-feature network is owned externally; its memory is
    // reported by LinearFeatureNetwork::memoryBytes().
    for (const VegetationProfile& profile : profiles_) {
        bytes += profile.id.capacity() + profile.displayName.capacity();
    }
    return bytes;
}
