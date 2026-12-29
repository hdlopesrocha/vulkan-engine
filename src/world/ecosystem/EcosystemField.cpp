#include "src/world/ecosystem/EcosystemField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentProperty.hpp"
#include "src/world/environment/EnvironmentalField.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

inline float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }
inline float mixValue(float a, float b, float t) { return a + (b - a) * t; }
inline float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0 + 1.0e-8f)) return value >= edge1 ? 1.0f : 0.0f;
    const float t = clamp01((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

// Continuous normalized niche response: 0 below min / above max, 1 on the
// preferred plateau [preferredMin, preferredMax], smooth cosine-free
// smoothstep transitions elsewhere.
float rangeResponse(float value, float minValue, float preferredMin,
                    float preferredMax, float maxValue) {
    if (!std::isfinite(value)) return 0.0f;
    if (!(value >= minValue) || !(value <= maxValue)) return 0.0f;
    const float lower = preferredMin > minValue + 1.0e-5f
        ? smoothstep(minValue, preferredMin, value)
        : (value >= minValue ? 1.0f : 0.0f);
    const float upper = maxValue > preferredMax + 1.0e-5f
        ? 1.0f - smoothstep(preferredMax, maxValue, value)
        : (value <= maxValue ? 1.0f : 0.0f);
    return clamp01(lower * upper);
}

float wrapSeason(float position) {
    float wrapped = std::fmod(position, 4.0f);
    if (wrapped < 0.0f) wrapped += 4.0f;
    return wrapped;
}

float winterLeafDrop(float seasonPosition) {
    const float p = wrapSeason(seasonPosition);
    // Smooth winter window centered on Winter (3.0), zero in late spring/summer.
    const float d = std::fabs(p - 3.0f);
    const float wrapped = std::min(d, 4.0f - d);
    return 1.0f - smoothstep(0.25f, 1.15f, wrapped);
}

std::uint64_t mix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hashUnit(float x, float z, std::uint32_t seed) {
    const std::uint64_t xb = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(std::llround(static_cast<double>(x) * 64.0)));
    const std::uint64_t zb = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(std::llround(static_cast<double>(z) * 64.0)));
    const std::uint64_t h =
        mix64(((xb << 32) | zb) ^ (static_cast<std::uint64_t>(seed) *
                                   0x9e3779b97f4a7c15ull));
    return static_cast<float>((h >> 40) & 0x00ffffffull) / 16777216.0f;
}

float valueNoise(float x, float z, std::uint32_t seed) {
    const float fx = std::floor(x);
    const float fz = std::floor(z);
    const float tx = x - fx;
    const float tz = z - fz;
    const float sx = tx * tx * (3.0f - 2.0f * tx);
    const float sz = tz * tz * (3.0f - 2.0f * tz);
    const float a = hashUnit(fx, fz, seed);
    const float b = hashUnit(fx + 1.0f, fz, seed);
    const float c = hashUnit(fx, fz + 1.0f, seed);
    const float d = hashUnit(fx + 1.0f, fz + 1.0f, seed);
    return mixValue(mixValue(a, b, sx), mixValue(c, d, sx), sz);
}

float soilFertilityClass(int soilClass) {
    switch (soilClass) {
        case 0: return 0.05f; // Bedrock
        case 1: return 0.30f; // ThinSoil
        case 2: return 0.42f; // Sandy
        case 3: return 0.38f; // Gravelly
        case 4: return 0.86f; // Alluvial
        case 5: return 0.95f; // Loam
        default: return 0.45f;
    }
}

float lightResponse(const EcosystemSpeciesProfile& profile, float light) {
    float factor = rangeResponse(light, profile.minUnderstoryLight,
                                 profile.preferredMinUnderstoryLight,
                                 profile.preferredMaxUnderstoryLight,
                                 profile.maxUnderstoryLight);
    if (light < profile.minUnderstoryLight) {
        factor = mixValue(factor, 0.30f + 0.70f * factor,
                          clamp01(profile.shadeTolerance));
    }
    return clamp01(factor);
}

float seasonalFactorForProfile(const EcosystemSpeciesProfile& profile,
                               float temperatureC, float moisture,
                               float snowCoverage, float climateSeasonal,
                               float seasonPosition, float seasonalResponse) {
    const float winter = winterLeafDrop(seasonPosition);
    float factor = 1.0f;
    if (profile.vegetationLayer == VegetationLayer::Grass ||
        profile.vegetationLayer == VegetationLayer::GroundCover) {
        factor = clamp01(climateSeasonal) *
                 (1.0f - 0.50f * winter * (profile.deciduous ? 0.35f : 0.15f));
        factor *= 1.0f - 0.55f * (1.0f - profile.snowTolerance) *
                             clamp01(snowCoverage);
    } else {
        factor = mixValue(0.78f, 1.0f, clamp01(climateSeasonal));
        factor *= 1.0f - 0.35f * (1.0f - profile.snowTolerance) *
                             clamp01(snowCoverage);
        if (profile.deciduous) {
            factor *= 1.0f - 0.32f * winter;
        }
    }
    const float drought = clamp01((20.0f - temperatureC) / 45.0f +
                                  (0.25f - moisture) * 0.8f);
    factor *= 1.0f - 0.18f * drought * (1.0f - profile.droughtTolerance);
    return mixValue(1.0f, clamp01(factor), clamp01(seasonalResponse));
}

glm::vec3 seasonTintForProfile(const EcosystemSpeciesProfile& profile,
                               float seasonPosition, float seasonalResponse) {
    const float p = wrapSeason(seasonPosition);
    glm::vec3 blend;
    if (p < 1.0f) {
        blend = glm::mix(profile.springColor, profile.summerColor, p);
    } else if (p < 2.0f) {
        blend = glm::mix(profile.summerColor, profile.autumnColor, p - 1.0f);
    } else if (p < 3.0f) {
        blend = glm::mix(profile.autumnColor, profile.winterColor, p - 2.0f);
    } else {
        blend = glm::mix(profile.winterColor, profile.springColor, p - 3.0f);
    }
    // Seasonal response scales the departure from the summer baseline.
    return glm::clamp(
        glm::mix(profile.summerColor, blend, clamp01(seasonalResponse)),
        glm::vec3(0.0f), glm::vec3(4.0f));
}

float biomePrior(EcosystemBiome biome, float temperatureC,
                 float precipitationMm, float moisture, float elevation,
                 float waterProximity, float wetland, float solarExposure,
                 float rockExposure, float slope, float windExposure) {
    const float t = temperatureC;
    const float p = precipitationMm;
    switch (biome) {
        case EcosystemBiome::MediterraneanWoodland:
            return rangeResponse(t, 2.0f, 12.0f, 26.0f, 38.0f) *
                   rangeResponse(p, 120.0f, 350.0f, 1200.0f, 2000.0f) *
                   rangeResponse(moisture, 0.05f, 0.18f, 0.68f, 0.95f);
        case EcosystemBiome::TemperateMixedForest:
            return rangeResponse(t, -8.0f, 4.0f, 22.0f, 32.0f) *
                   rangeResponse(p, 280.0f, 600.0f, 1700.0f, 2600.0f) *
                   rangeResponse(moisture, 0.15f, 0.35f, 0.90f, 1.0f);
        case EcosystemBiome::ConiferousForest:
            return rangeResponse(t, -16.0f, -3.0f, 16.0f, 28.0f) *
                   rangeResponse(p, 180.0f, 350.0f, 1300.0f, 2100.0f) *
                   rangeResponse(elevation, 20.0f, 150.0f, 1200.0f, 1800.0f);
        case EcosystemBiome::Alpine:
            return smoothstep(220.0f, 850.0f, elevation) *
                   rangeResponse(t, -28.0f, -8.0f, 10.0f, 22.0f) *
                   (0.65f + 0.35f * clamp01(windExposure));
        case EcosystemBiome::Grassland:
            return rangeResponse(t, -6.0f, 4.0f, 25.0f, 36.0f) *
                   rangeResponse(p, 120.0f, 320.0f, 1300.0f, 2100.0f) *
                   (0.55f + 0.45f * clamp01(1.0f - slope));
        case EcosystemBiome::Shrubland:
            return rangeResponse(t, 2.0f, 11.0f, 28.0f, 40.0f) *
                   rangeResponse(moisture, 0.02f, 0.12f, 0.55f, 0.82f) *
                   (0.55f + 0.45f * clamp01(solarExposure));
        case EcosystemBiome::RiparianWoodland:
            return smoothstep(0.32f, 0.78f, waterProximity) *
                   rangeResponse(elevation, -2.0f, 0.0f, 120.0f, 420.0f) *
                   rangeResponse(moisture, 0.30f, 0.58f, 1.0f, 1.0f);
        case EcosystemBiome::Wetland:
            return smoothstep(0.42f, 0.88f, std::max(wetland, waterProximity)) *
                   rangeResponse(elevation, -2.0f, 0.0f, 35.0f, 160.0f);
        case EcosystemBiome::SemiArid:
            return rangeResponse(moisture, 0.0f, 0.02f, 0.30f, 0.58f) *
                   rangeResponse(p, 20.0f, 80.0f, 650.0f, 1100.0f) *
                   (0.55f + 0.45f * clamp01(solarExposure)) *
                   (0.65f + 0.35f * clamp01(rockExposure + 0.3f));
        default:
            return 0.0f;
    }
}

} // namespace

EcosystemField::EcosystemField() { config_.sanitize(); }

EcosystemField::EcosystemField(
    std::shared_ptr<const EnvironmentalField> field,
    const EcosystemConfig& config,
    std::vector<EcosystemSpeciesProfile> profiles,
    const SurfaceFormationField* surfaceFormation)
    : config_(config), profiles_(std::move(profiles)) {
    config_.sanitize();
    for (EcosystemSpeciesProfile& profile : profiles_) profile.sanitize();
    build(std::move(field), surfaceFormation);
}

const EcosystemSpeciesProfile* EcosystemField::profileAt(
    std::size_t index) const {
    return index < profiles_.size() ? &profiles_[index] : nullptr;
}

bool EcosystemField::profileEnabled(std::size_t index) const {
    if (index >= profiles_.size() || index >= 32u) return false;
    return ((config_.enabledSpeciesMask >> index) & 1u) != 0u;
}

std::size_t EcosystemField::enabledProfileCount() const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < profiles_.size() && i < 32u; ++i) {
        if (profileEnabled(i)) ++count;
    }
    return count;
}

void EcosystemField::build(std::shared_ptr<const EnvironmentalField> field,
                           const SurfaceFormationField* surfaceFormation) {
    valid_ = false;
    cells_.clear();
    baseSuitability_.clear();
    speciesDensity_.clear();
    canopyCoverage_.clear();
    canopyHeight_.clear();
    understoryLight_.clear();
    competitionPressure_.clear();
    soilMoistureEffective_.clear();
    soilFertilityEffective_.clear();
    successionProgress_.clear();
    disturbanceHistory_.clear();
    disturbanceAge_.clear();
    recoveryFactor_.clear();
    leafLitter_.clear();
    deadwood_.clear();
    moss_.clear();
    fern_.clear();
    shrubCoverage_.clear();
    grassCoverage_.clear();
    groundCoverage_.clear();
    exposedSoil_.clear();
    rockCoverage_.clear();
    clearingFraction_.clear();
    rootCohesion_.clear();
    runoffReduction_.clear();
    organicSoil_.clear();
    canopyShade_.clear();
    soilMoistureRetention_.clear();
    erosionResistance_.clear();
    seasonalFactor_.clear();
    seasonalGroundFactor_.clear();
    droughtStress_.clear();
    deciduousLeafLoss_.clear();
    seasonalTint_.clear();
    structuralCoverage_.clear();
    biomeWeights_.clear();
    biomeCoverage_.fill(0.0f);
    simulationSteps_ = 0;
    disturbedCells_ = 0;
    cols_ = 0;
    rows_ = 0;
    if (!field || !field->valid() || profiles_.empty() || !config_.enabled)
        return;

    bounds_ = field->bounds();
    waterLevel_ = field->waterLevelMeters();
    climateField_ = field->climateField();
    baseQuery_ = climateField_ && climateField_->valid()
        ? climateField_->queryFromConfig()
        : ClimateQueryState{};
    step_ = config_.resolutionMeters;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float width = mx.x - mn.x;
    const float depth = mx.z - mn.z;
    if (!std::isfinite(mn.x) || !std::isfinite(mn.z) ||
        !std::isfinite(mx.x) || !std::isfinite(mx.z) || !(width > 0.0f) ||
        !(depth > 0.0f) || !(mx.y >= mn.y) || !(step_ > 0.0f)) {
        return;
    }
    cols_ = std::max(2, static_cast<int>(std::ceil(width / step_)) + 1);
    rows_ = std::max(2, static_cast<int>(std::ceil(depth / step_)) + 1);
    initializeEnvironment(*field, surfaceFormation);
    if (cells_.size() != cellCount()) return;
    computeNicheAndSimulate();
    computeFinalSummaries();
    valid_ = true;
}

void EcosystemField::initializeEnvironment(
    const EnvironmentalField& field,
    const SurfaceFormationField* surfaceFormation) {
    const std::size_t n = cellCount();
    cells_.assign(n, CellEnvironment{});
    const glm::vec3 mn = bounds_.getMin();
    EnvironmentProperty mask = EnvironmentProperty::Elevation;
    mask = mask | EnvironmentProperty::Slope;
    mask = mask | EnvironmentProperty::Orientation;
    mask = mask | EnvironmentProperty::GeologicalClass;
    mask = mask | EnvironmentProperty::RockExposure;
    mask = mask | EnvironmentProperty::RockHardness;
    mask = mask | EnvironmentProperty::SoilClass;
    mask = mask | EnvironmentProperty::SoilDepth;
    mask = mask | EnvironmentProperty::Moisture;
    mask = mask | EnvironmentProperty::FormationClass;
    mask = mask | EnvironmentProperty::FormationStructure;
    mask = mask | EnvironmentProperty::ChannelPotential;
    mask = mask | EnvironmentProperty::WaterProximity;
    mask = mask | EnvironmentProperty::HydrologyMoisture;
    mask = mask | EnvironmentProperty::FloodWetland;
    mask = mask | EnvironmentProperty::ErosionPotential;
    mask = mask | EnvironmentProperty::Temperature;
    mask = mask | EnvironmentProperty::Precipitation;
    mask = mask | EnvironmentProperty::ClimateMoisture;
    mask = mask | EnvironmentProperty::Wind;
    mask = mask | EnvironmentProperty::SolarExposure;
    mask = mask | EnvironmentProperty::Snow;
    mask = mask | EnvironmentProperty::RainShadow;

    const float alluvialScale =
        std::max(3.0f * field.config().alluvialBandMeters, 1.0f);
    for (int row = 0; row < rows_; ++row) {
        const float z = mn.z + static_cast<float>(row) * step_;
        for (int col = 0; col < cols_; ++col) {
            const float x = mn.x + static_cast<float>(col) * step_;
            CellEnvironment env;
            EnvironmentFieldSample sample;
            if (!field.sample(x, z, mask, sample)) {
                cells_[cellIndex(col, row)] = env;
                continue;
            }
            env.elevation = std::isfinite(sample.elevationMeters)
                ? sample.elevationMeters : waterLevel_;
            env.heightAboveWater = env.elevation - waterLevel_;
            env.slope = std::max(0.0f, finiteOr(sample.slope, 0.0f));
            env.aspectRadians = finiteOr(sample.aspectRadians, 0.0f);
            env.geologicalClass = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(sample.geologicalClass), 0, 6));
            env.soilClass = static_cast<std::uint8_t>(
                std::clamp(static_cast<int>(sample.soilClass), 0, 5));
            env.formationClass = static_cast<std::uint8_t>(
                std::clamp(
                    static_cast<int>(sample.geologicalFormation.formation),
                    0, 7));
            env.rockExposure = clamp01(sample.rockExposure);
            env.rockHardness = clamp01(sample.rockHardness);
            env.soilDepth = std::max(0.0f, sample.soilDepthMeters);
            env.waterProximity = env.heightAboveWater <= 0.0f
                ? 1.0f
                : std::exp(-env.heightAboveWater / alluvialScale);
            env.moisture = clamp01(sample.moisture);
            env.climateAvailable = sample.climateAvailable;
            env.hydrologyAvailable = sample.hydrologyAvailable;
            const ClimateSample& climate = sample.climate;
            if (env.climateAvailable) {
                env.temperatureC = finiteOr(climate.temperatureC, 12.0f);
                env.precipitationMm =
                    std::max(0.0f, finiteOr(climate.precipitationMmPerYear,
                                            800.0f));
                env.windExposure = clamp01(climate.windExposure);
                env.solarExposure = clamp01(climate.solarExposure);
                env.snowCoverage = clamp01(climate.snowCoverage);
                env.seasonalClimateFactor =
                    clamp01(climate.seasonalVegetationFactor);
                env.moisture = clamp01(
                    0.45f * env.moisture +
                    0.30f * clamp01(climate.soilMoisture) +
                    0.25f * clamp01(climate.moistureAvailability));
            } else {
                env.temperatureC =
                    15.0f - std::max(env.heightAboveWater, 0.0f) * 0.0065f;
                env.precipitationMm =
                    std::clamp(350.0f + env.moisture * 1500.0f, 100.0f,
                               2500.0f);
                env.windExposure =
                    clamp01(0.35f + 0.25f * env.slope +
                            0.15f * std::max(0.0f, env.heightAboveWater) /
                                1500.0f);
                env.solarExposure =
                    clamp01(0.68f - 0.22f * env.slope +
                            0.10f * std::cos(env.aspectRadians));
                env.snowCoverage = env.temperatureC < 0.0f
                    ? clamp01(-env.temperatureC / 8.0f) * 0.6f : 0.0f;
                env.seasonalClimateFactor = 1.0f;
            }
            if (env.hydrologyAvailable) {
                const auto& h = sample.hydrology;
                env.wetland = clamp01(h.wetlandSuitability);
                env.flood = clamp01(h.floodSusceptibility);
                env.channelExposure =
                    (h.channelMember && !h.lake && !h.ocean) ? 1.0f : 0.0f;
                env.waterProximity = std::max(
                    env.waterProximity, clamp01(h.waterProximity));
                env.moisture = clamp01(
                    std::max(env.moisture,
                             0.50f * env.moisture +
                                 0.50f * clamp01(h.hydrologyMoisture)));
                env.waterBody = h.waterBody || h.lake || h.ocean;
            }
            if (env.waterProximity > 0.0f && env.heightAboveWater <= 0.0f)
                env.waterProximity = 1.0f;
            const float soilClassF = soilFertilityClass(env.soilClass);
            float fertility = 0.55f * soilClassF +
                              0.25f * clamp01(env.soilDepth / 2.5f) +
                              0.20f * (1.0f - env.rockExposure);
            if (env.formationClass == 2 /* Basin */ ||
                env.formationClass == 6 /* Valley */)
                fertility += 0.04f;
            env.baseSoilFertility = clamp01(fertility);
            if (surfaceFormation != nullptr && surfaceFormation->valid()) {
                SurfaceFormationSample surface;
                if (surfaceFormation->sample(x, z, surface) && surface.valid) {
                    // Phase 11 Stage F -> G data flow: surface soil/material
                    // composition modestly adjusts the ecological fertility and
                    // moisture inputs; bounded and read-only.
                    const float surfaceFertility = clamp01(
                        0.48f * surface.soilFertility +
                        0.32f * surface.forestSoilPotential +
                        0.20f * surface.organicMatter);
                    env.baseSoilFertility = clamp01(
                        0.55f * env.baseSoilFertility +
                        0.45f * surfaceFertility);
                    env.moisture = clamp01(
                        0.65f * env.moisture + 0.35f * surface.moisture);
                }
            }
            cells_[cellIndex(col, row)] = env;
        }
    }
}

float EcosystemField::evaluateNiche(
    const CellEnvironment& env, const EcosystemSpeciesProfile& profile,
    float understoryLight, bool applyLight, float moistureOverride,
    float temperatureOverride, float precipitationOverride,
    float snowOverride) const {
    const float temperature = std::isfinite(temperatureOverride)
        ? temperatureOverride : env.temperatureC;
    const float precipitation = std::isfinite(precipitationOverride)
        ? precipitationOverride : env.precipitationMm;
    const float moisture = clamp01(std::isfinite(moistureOverride)
        ? moistureOverride : env.moisture);
    const float snow = clamp01(std::isfinite(snowOverride)
        ? snowOverride : env.snowCoverage);

    const float tempF =
        rangeResponse(temperature, profile.minTemperatureC,
                      profile.preferredMinTemperatureC,
                      profile.preferredMaxTemperatureC,
                      profile.maxTemperatureC);
    const float precipF =
        rangeResponse(precipitation, profile.minPrecipitationMm,
                      profile.preferredMinPrecipitationMm,
                      profile.preferredMaxPrecipitationMm,
                      profile.maxPrecipitationMm);
    const float moistureF =
        rangeResponse(moisture, profile.minMoisture,
                      profile.preferredMinMoisture,
                      profile.preferredMaxMoisture, profile.maxMoisture);
    const float elevationF =
        rangeResponse(env.heightAboveWater, profile.minElevationMeters,
                      profile.preferredMinElevationMeters,
                      profile.preferredMaxElevationMeters,
                      profile.maxElevationMeters);
    const float slopeF =
        rangeResponse(env.slope, profile.minSlope, profile.preferredMinSlope,
                      profile.preferredMaxSlope, profile.maxSlope);
    const float rawSolarF =
        rangeResponse(env.solarExposure, profile.minSolarExposure,
                      profile.preferredMinSolarExposure,
                      profile.preferredMaxSolarExposure,
                      profile.maxSolarExposure);
    // Shade-adapted understory species respond primarily to canopy light,
    // not to the open-sky solar exposure proxy; relax that factor so they can
    // establish beneath a developing canopy without becoming hard-zero.
    const float solarF = mixValue(
        rawSolarF, 1.0f, clamp01(profile.shadeTolerance) * 0.85f);
    const float windF =
        rangeResponse(env.windExposure, profile.minWindExposure,
                      profile.preferredMinWindExposure,
                      profile.preferredMaxWindExposure,
                      profile.maxWindExposure);
    const float waterF =
        rangeResponse(env.waterProximity, profile.minWaterProximity,
                      profile.preferredMinWaterProximity,
                      profile.preferredMaxWaterProximity,
                      profile.maxWaterProximity);
    const float fertilityF =
        rangeResponse(env.baseSoilFertility, profile.minSoilFertility,
                      profile.preferredMinSoilFertility,
                      profile.preferredMaxSoilFertility,
                      profile.maxSoilFertility);
    const float rockExpF =
        rangeResponse(env.rockExposure, profile.minRockExposure,
                      profile.preferredMinRockExposure,
                      profile.preferredMaxRockExposure,
                      profile.maxRockExposure);
    const float rockHardF =
        rangeResponse(env.rockHardness, profile.minRockHardness,
                      profile.preferredMinRockHardness,
                      profile.preferredMaxRockHardness,
                      profile.maxRockHardness);

    const std::size_t geoIndex =
        std::min<std::size_t>(env.geologicalClass,
                              profile.geologicalClassWeights.size() - 1);
    const std::size_t soilIndex =
        std::min<std::size_t>(env.soilClass,
                              profile.soilClassWeights.size() - 1);
    const std::size_t formationIndex =
        std::min<std::size_t>(env.formationClass,
                              profile.formationClassWeights.size() - 1);
    const float classF =
        (profile.geologicalClassWeights[geoIndex] +
         profile.soilClassWeights[soilIndex] +
         profile.formationClassWeights[formationIndex]) *
        (1.0f / 3.0f);

    const float floodStress =
        clamp01(std::max(env.wetland, env.flood * 0.8f) +
                (env.waterBody ? 0.35f : 0.0f));
    const float floodF = clamp01(
        1.0f - floodStress * (1.0f - profile.floodingTolerance) * 0.85f);

    float factorProduct =
        tempF * precipF * moistureF * elevationF * slopeF * solarF * windF *
        waterF * fertilityF * rockExpF * rockHardF * floodF * classF;
    float factorCount = 13.0f;
    if (applyLight) {
        factorProduct *= lightResponse(profile, understoryLight);
        factorCount += 1.0f;
    }
    if ((1.0f - profile.snowTolerance) > 0.0f && snow > 0.0f) {
        factorProduct *= 1.0f - 0.45f * (1.0f - profile.snowTolerance) * snow;
        factorCount += 1.0f;
    }
    float core = factorProduct > 0.0f
        ? std::pow(factorProduct, 1.0f / factorCount)
        : 0.0f;
    const float heat = smoothstep(profile.preferredMaxTemperatureC,
                                  profile.maxTemperatureC, temperature);
    const float dry = 1.0f - smoothstep(profile.minMoisture,
                                       profile.preferredMinMoisture, moisture);
    const float droughtPenalty =
        1.0f - 0.38f * heat * dry * (1.0f - profile.droughtTolerance);
    core *= std::clamp(droughtPenalty, 0.35f, 1.0f);
    if (env.waterBody && env.heightAboveWater <= 0.35f) core *= 0.02f;
    return clamp01(core);
}

float EcosystemField::presetSpeciesWeight(
    const EcosystemSpeciesProfile& profile) const {
    int biomeIndex = static_cast<int>(EcosystemBiome::TemperateMixedForest);
    switch (config_.preset) {
        case EcosystemPreset::MediterraneanWoodland:
            biomeIndex =
                static_cast<int>(EcosystemBiome::MediterraneanWoodland);
            break;
        case EcosystemPreset::TemperateMixedForest:
            biomeIndex =
                static_cast<int>(EcosystemBiome::TemperateMixedForest);
            break;
        case EcosystemPreset::ConiferousForest:
            biomeIndex = static_cast<int>(EcosystemBiome::ConiferousForest);
            break;
        case EcosystemPreset::Alpine:
            biomeIndex = static_cast<int>(EcosystemBiome::Alpine);
            break;
        case EcosystemPreset::Grassland:
            biomeIndex = static_cast<int>(EcosystemBiome::Grassland);
            break;
        case EcosystemPreset::Shrubland:
            biomeIndex = static_cast<int>(EcosystemBiome::Shrubland);
            break;
        case EcosystemPreset::RiparianWoodland:
            biomeIndex = static_cast<int>(EcosystemBiome::RiparianWoodland);
            break;
        case EcosystemPreset::Wetland:
            biomeIndex = static_cast<int>(EcosystemBiome::Wetland);
            break;
        case EcosystemPreset::SemiArid:
            biomeIndex = static_cast<int>(EcosystemBiome::SemiArid);
            break;
        default:
            break;
    }
    const std::size_t index =
        static_cast<std::size_t>(biomeIndex) % profile.biomeAffinities.size();
    const float affinity = clamp01(profile.biomeAffinities[index]);
    float weight = 0.12f + 0.88f * affinity;
    weight = mixValue(1.0f, weight,
                      0.55f + 0.45f * clamp01(config_.speciesDiversity));
    return clamp01(weight);
}

void EcosystemField::computeAggregateArrays(
    const std::vector<float>& densities, std::vector<float>& canopy,
    std::vector<float>& light, std::vector<float>& crowd,
    std::vector<float>& root, std::vector<float>& neighborCrowd,
    std::vector<float>& neighborRoot) const {
    const std::size_t n = cellCount();
    canopy.assign(n, 0.0f);
    light.assign(n, 1.0f);
    crowd.assign(n, 0.0f);
    root.assign(n, 0.0f);
    neighborCrowd.assign(n, 0.0f);
    neighborRoot.assign(n, 0.0f);
    const float canopyCap = clamp01(config_.canopyCoverage);
    const std::size_t speciesCount = profiles_.size();
    for (std::size_t cell = 0; cell < n; ++cell) {
        float coverSum = 0.0f;
        float crowdSum = 0.0f;
        float rootSum = 0.0f;
        for (std::size_t s = 0; s < speciesCount; ++s) {
            if (!profileEnabled(s)) continue;
            const float density = densities[speciesSlot(s, cell)];
            if (!(density > 0.0f)) continue;
            const EcosystemSpeciesProfile& profile = profiles_[s];
            float canopyWeight = 0.0f;
            switch (profile.vegetationLayer) {
                case VegetationLayer::Tree: canopyWeight = 1.0f; break;
                case VegetationLayer::SmallTree: canopyWeight = 0.70f; break;
                case VegetationLayer::Shrub: canopyWeight = 0.46f; break;
                case VegetationLayer::Grass: canopyWeight = 0.06f; break;
                case VegetationLayer::GroundCover: canopyWeight = 0.04f; break;
                default: canopyWeight = 0.02f; break;
            }
            coverSum += density * canopyWeight * profile.crownDensity;
            crowdSum += density *
                (0.35f + 0.65f *
                             clamp01(profile.matureHeightMeters / 20.0f)) *
                (0.5f + 0.5f * profile.competitiveAbility);
            rootSum += density *
                std::clamp(profile.rootRadiusMeters / 8.0f, 0.10f, 2.0f) *
                (0.4f + 0.6f * profile.waterUse);
        }
        canopy[cell] =
            clamp01((1.0f - std::exp(-2.0f * coverSum)) * canopyCap);
        light[cell] = std::clamp(std::exp(-1.8f * canopy[cell]), 0.05f, 1.0f);
        crowd[cell] = clamp01(crowdSum);
        root[cell] = clamp01(rootSum);
    }

    const int radiusCells = std::clamp(
        static_cast<int>(std::lround(config_.competitionRadiusMeters /
                                     std::max(step_, 1.0f))),
        1, 3);
    const float radiusSq =
        static_cast<float>(radiusCells * radiusCells) + 1.0e-4f;
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            float crowdAccum = 0.0f;
            float rootAccum = 0.0f;
            float weightAccum = 0.0f;
            for (int dz = -radiusCells; dz <= radiusCells; ++dz) {
                const int rr = row + dz;
                if (rr < 0 || rr >= rows_) continue;
                for (int dx = -radiusCells; dx <= radiusCells; ++dx) {
                    const int cc = col + dx;
                    if (cc < 0 || cc >= cols_) continue;
                    const float distSq = static_cast<float>(dx * dx + dz * dz);
                    const float weight = 1.0f / (1.0f + distSq / radiusSq);
                    const std::size_t neighbor = cellIndex(cc, rr);
                    crowdAccum += weight * crowd[neighbor];
                    rootAccum += weight * root[neighbor];
                    weightAccum += weight;
                }
            }
            if (weightAccum > 0.0f) {
                const std::size_t cell = cellIndex(col, row);
                neighborCrowd[cell] =
                    clamp01(crowdAccum / weightAccum * 2.2f);
                neighborRoot[cell] =
                    clamp01(rootAccum / weightAccum * 2.2f);
            }
        }
    }
}

void EcosystemField::computeNicheAndSimulate() {
    const std::size_t n = cellCount();
    const std::size_t speciesCount = profiles_.size();
    baseSuitability_.assign(speciesCount * n, 0.0f);
    speciesDensity_.assign(speciesCount * n, 0.0f);
    canopyCoverage_.assign(n, 0.0f);
    canopyHeight_.assign(n, 0.0f);
    understoryLight_.assign(n, 1.0f);
    competitionPressure_.assign(n, 0.0f);
    soilMoistureEffective_.assign(n, 0.0f);
    soilFertilityEffective_.assign(n, 0.0f);
    successionProgress_.assign(n, 0.0f);
    disturbanceHistory_.assign(n, 0.0f);
    disturbanceAge_.assign(n, config_.simulationYears);
    recoveryFactor_.assign(n, 1.0f);
    leafLitter_.assign(n, 0.0f);
    deadwood_.assign(n, 0.0f);
    moss_.assign(n, 0.0f);
    fern_.assign(n, 0.0f);
    shrubCoverage_.assign(n, 0.0f);
    grassCoverage_.assign(n, 0.0f);
    groundCoverage_.assign(n, 0.0f);
    exposedSoil_.assign(n, 0.0f);
    rockCoverage_.assign(n, 0.0f);
    clearingFraction_.assign(n, 0.0f);
    rootCohesion_.assign(n, 0.0f);
    runoffReduction_.assign(n, 0.0f);
    organicSoil_.assign(n, 0.0f);
    canopyShade_.assign(n, 0.0f);
    soilMoistureRetention_.assign(n, 0.0f);
    erosionResistance_.assign(n, 0.0f);
    seasonalFactor_.assign(n, 1.0f);
    seasonalGroundFactor_.assign(n, 1.0f);
    droughtStress_.assign(n, 0.0f);
    deciduousLeafLoss_.assign(n, 0.0f);
    seasonalTint_.assign(n, glm::vec3(0.25f, 0.48f, 0.14f));
    structuralCoverage_.assign(kEcosystemStructuralLayerCount * n, 0.0f);
    biomeWeights_.assign(kEcosystemBiomeCount * n, 0.0f);

    for (std::size_t cell = 0; cell < n; ++cell) {
        const CellEnvironment& env = cells_[cell];
        for (std::size_t s = 0; s < speciesCount; ++s) {
            baseSuitability_[speciesSlot(s, cell)] =
                evaluateNiche(env, profiles_[s], 1.0f, false, kNaN, kNaN,
                              kNaN, kNaN);
        }
        soilMoistureEffective_[cell] = env.moisture;
        soilFertilityEffective_[cell] = env.baseSoilFertility;
    }

    const float initialStage =
        config_.initialSuccessionStage < 0
            ? 0.0f
            : static_cast<float>(config_.initialSuccessionStage);
    std::fill(successionProgress_.begin(), successionProgress_.end(),
              initialStage);

    // Deterministic spatially coherent disturbance damage field.
    std::vector<float> damage(n, 0.0f);
    bool hasDisturbance = config_.disturbanceIntensity > 0.0f &&
                          config_.disturbanceType !=
                              EcosystemDisturbanceType::None &&
                          (config_.disturbanceType !=
                               EcosystemDisturbanceType::Fire ||
                           config_.fireEnabled);
    if (hasDisturbance) {
        const float threshold = 1.0f - 0.85f * config_.disturbanceIntensity;
        const float dirAngle =
            static_cast<float>((config_.seed % 360u) * kPi / 180.0);
        const float ca = std::cos(dirAngle);
        const float sa = std::sin(dirAngle);
        for (int row = 0; row < rows_; ++row) {
            const float z = bounds_.getMin().z +
                            static_cast<float>(row) * step_;
            for (int col = 0; col < cols_; ++col) {
                const float x = bounds_.getMin().x +
                                static_cast<float>(col) * step_;
                const float rx = x * ca + z * sa;
                const float rz = -x * sa + z * ca;
                float potential =
                    0.65f * valueNoise(rx / 260.0f, rz / 140.0f,
                                       config_.seed ^ 0x51A7F31Du) +
                    0.35f * valueNoise(x / 78.0f, z / 89.0f,
                                       config_.seed ^ 0x9E3779B9u);
                const std::size_t cell = cellIndex(col, row);
                const CellEnvironment& env = cells_[cell];
                float typeFactor = 1.0f;
                switch (config_.disturbanceType) {
                    case EcosystemDisturbanceType::Windthrow:
                        typeFactor =
                            0.65f + 0.35f * clamp01(env.windExposure + 0.2f);
                        break;
                    case EcosystemDisturbanceType::Drought:
                        typeFactor =
                            0.35f + 0.65f * clamp01(1.0f - env.moisture);
                        break;
                    case EcosystemDisturbanceType::Fire:
                        typeFactor =
                            0.45f + 0.55f * clamp01(1.0f - env.moisture);
                        break;
                    case EcosystemDisturbanceType::Mortality:
                    default:
                        break;
                }
                const float d = smoothstep(threshold - 0.10f,
                                           threshold + 0.14f, potential) *
                                config_.disturbanceIntensity * typeFactor;
                damage[cell] = clamp01(d);
            }
        }
    }

    std::size_t steps = 1;
    float dtYears = 0.0f;
    if (config_.simulationYears > 0.0f) {
        const float nominalStep =
            std::max(1.0f, 5.0f / std::max(config_.regenerationSpeed, 0.05f));
        steps = static_cast<std::size_t>(std::clamp(
            static_cast<int>(std::ceil(config_.simulationYears / nominalStep)),
            1, 64));
        dtYears = config_.simulationYears / static_cast<float>(steps);
    }
    simulationSteps_ = steps;
    const std::size_t eventStep = std::min(steps - 1, steps / 2);
    bool hasEvent = hasDisturbance;
    if (hasEvent) {
        hasEvent = false;
        for (float d : damage) {
            if (d > 0.02f) {
                hasEvent = true;
                break;
            }
        }
    }

    std::vector<float> canopy, light, crowd, root, neighborCrowd, neighborRoot;
    for (std::size_t step = 0; step < steps; ++step) {
        if (hasEvent && step == eventStep) {
            for (std::size_t cell = 0; cell < n; ++cell) {
                const float d = damage[cell];
                if (d <= 0.02f) continue;
                for (std::size_t s = 0; s < speciesCount; ++s) {
                    const EcosystemSpeciesProfile& profile = profiles_[s];
                    float survival = 1.0f;
                    if (profile.vegetationLayer == VegetationLayer::Tree ||
                        profile.vegetationLayer == VegetationLayer::SmallTree ||
                        profile.vegetationLayer == VegetationLayer::Shrub) {
                        survival = 1.0f - 0.85f * d *
                            (0.55f + 0.45f * profile.windThrowRisk);
                    } else {
                        survival = 1.0f - 0.55f * d;
                    }
                    float& density = speciesDensity_[speciesSlot(s, cell)];
                    density = clamp01(density * clamp01(survival));
                }
                successionProgress_[cell] = std::max(
                    0.0f, successionProgress_[cell] -
                              (1.1f + 2.1f * d) * d);
                disturbanceHistory_[cell] =
                    std::max(disturbanceHistory_[cell], d);
                disturbanceAge_[cell] = 0.0f;
            }
        }

        // Update continuous succession progress and effective soil feedback.
        for (std::size_t cell = 0; cell < n; ++cell) {
            const CellEnvironment& env = cells_[cell];
            const float soilMoist = soilMoistureEffective_[cell];
            const float soilFert = soilFertilityEffective_[cell];
            const float thermal =
                clamp01((env.temperatureC + 8.0f) / 24.0f);
            const float water =
                clamp01((env.precipitationMm + 80.0f) / 1300.0f);
            const float topo =
                clamp01(1.0f - 0.35f * env.slope - 0.25f * env.rockExposure);
            const float base = 0.20f + 0.25f * thermal + 0.25f * water +
                               0.25f * clamp01(soilFert) +
                               0.15f * topo + 0.08f * soilMoist;
            const float harsh =
                clamp01(1.0f - 0.35f * env.rockExposure -
                        0.15f * env.slope - 0.10f * env.snowCoverage);
            const float cap =
                std::clamp(5.0f * clamp01(base) * std::clamp(harsh, 0.35f, 1.0f),
                           0.35f, 5.0f);
            if (dtYears > 0.0f) {
                const float envRegen =
                    clamp01(0.45f + 0.35f * soilFert + 0.25f * soilMoist);
                const float alpha = std::exp(
                    -0.045f * dtYears *
                    std::max(config_.regenerationSpeed, 0.05f) * envRegen);
                successionProgress_[cell] =
                    cap - (cap - successionProgress_[cell]) * alpha;
                if (successionProgress_[cell] > cap)
                    successionProgress_[cell] =
                        std::max(cap, successionProgress_[cell] - dtYears * 0.02f);
                successionProgress_[cell] =
                    clamp01(successionProgress_[cell] / 5.0f) * 5.0f;
            }
            if (disturbanceHistory_[cell] > 0.0f && dtYears > 0.0f)
                disturbanceAge_[cell] += dtYears;
        }

        computeAggregateArrays(speciesDensity_, canopy, light, crowd, root,
                               neighborCrowd, neighborRoot);
        const float seasonPosition = baseQuery_.seasonPosition;

        for (std::size_t cell = 0; cell < n; ++cell) {
            const CellEnvironment& env = cells_[cell];
            const float stage = successionProgress_[cell];
            const float lightValue = light[cell];
            const float compCrowd = neighborCrowd[cell];
            const float compRoot = neighborRoot[cell];
            for (std::size_t s = 0; s < speciesCount; ++s) {
                float& density = speciesDensity_[speciesSlot(s, cell)];
                if (!profileEnabled(s)) {
                    density = 0.0f;
                    continue;
                }
                const EcosystemSpeciesProfile& profile = profiles_[s];
                const float niche = baseSuitability_[speciesSlot(s, cell)];
                const float stageFactor =
                    rangeResponse(stage, profile.minSuccessionStage,
                                  profile.preferredMinSuccessionStage,
                                  profile.preferredMaxSuccessionStage,
                                  profile.maxSuccessionStage);
                const float lightFactor =
                    lightResponse(profile, lightValue);
                const float presetWeight = presetSpeciesWeight(profile);
                const float compLoad = clamp01(
                    0.55f * compCrowd + 0.45f * compRoot);
                float competitionFactor = clamp01(
                    1.0f - config_.competitionIntensity * compLoad *
                               (1.0f - 0.65f * profile.competitiveAbility));
                const float waterStress = clamp01(
                    profile.waterUse * compRoot *
                    (1.0f - clamp01(soilMoistureEffective_[cell])));
                competitionFactor *=
                    clamp01(1.0f - 0.30f * config_.competitionIntensity *
                                      waterStress);
                competitionFactor =
                    std::clamp(competitionFactor, 0.08f, 1.0f);
                float feedback = 1.0f;
                if (config_.rootSoilFeedback &&
                    config_.rootSoilInfluence > 0.0f) {
                    const float moistAdj = std::clamp(
                        soilMoistureEffective_[cell] /
                            std::max(env.moisture, 0.08f), 0.65f, 1.35f);
                    const float fertAdj = std::clamp(
                        soilFertilityEffective_[cell] /
                            std::max(env.baseSoilFertility, 0.08f),
                        0.65f, 1.35f);
                    const float raw =
                        clamp01(0.5f * (moistAdj + fertAdj) - 0.35f);
                    feedback = mixValue(
                        1.0f, std::clamp(0.45f + raw * 1.15f, 0.55f, 1.35f),
                        config_.rootSoilInfluence * 0.65f);
                }
                const float seasonal = seasonalFactorForProfile(
                    profile, env.temperatureC, env.moisture, env.snowCoverage,
                    env.seasonalClimateFactor, seasonPosition,
                    config_.seasonalResponse);
                float layerScale = 1.0f;
                if (profile.vegetationLayer == VegetationLayer::Tree ||
                    profile.vegetationLayer == VegetationLayer::SmallTree ||
                    profile.vegetationLayer == VegetationLayer::Shrub) {
                    layerScale = config_.forestDensity;
                }
                float target = profile.baseDensity * niche * presetWeight *
                               stageFactor * lightFactor * competitionFactor *
                               feedback * seasonal * layerScale;
                target = std::clamp(target, 0.0f, profile.maxDensity);
                // Damped fixed-point update avoids oscillation between dense
                // and open light phases while still converging within the
                // deterministic succession steps.
                const float alpha = dtYears > 0.0f ? 0.35f : 1.0f;
                density = mixValue(density, target, alpha);
            }
        }

        // Staged one-way soil/root feedback for the next step.
        if (config_.rootSoilFeedback && config_.rootSoilInfluence > 0.0f) {
            for (std::size_t cell = 0; cell < n; ++cell) {
                const CellEnvironment& env = cells_[cell];
                const float canopyValue = canopy[cell];
                float rootDemand = 0.0f;
                float groundCover = 0.0f;
                for (std::size_t s = 0; s < speciesCount; ++s) {
                    const float d = speciesDensity_[speciesSlot(s, cell)];
                    if (!(d > 0.0f)) continue;
                    const EcosystemSpeciesProfile& profile = profiles_[s];
                    rootDemand +=
                        d * std::clamp(profile.rootRadiusMeters / 8.0f,
                                       0.05f, 2.0f) * profile.waterUse;
                    if (profile.vegetationLayer == VegetationLayer::Grass ||
                        profile.vegetationLayer == VegetationLayer::GroundCover)
                        groundCover += d;
                }
                rootDemand = clamp01(rootDemand);
                groundCover = clamp01(groundCover);
                const float moistureRetention =
                    clamp01(0.50f * canopyValue + 0.25f * groundCover);
                const float organic = clamp01(0.30f * canopyValue +
                                              0.35f * groundCover);
                soilMoistureEffective_[cell] = clamp01(
                    env.moisture +
                    config_.rootSoilInfluence *
                        (0.20f * moistureRetention - 0.16f * rootDemand));
                soilFertilityEffective_[cell] = clamp01(
                    env.baseSoilFertility +
                    config_.rootSoilInfluence *
                        (0.22f * organic - 0.08f * rootDemand));
            }
        } else {
            for (std::size_t cell = 0; cell < n; ++cell) {
                soilMoistureEffective_[cell] = cells_[cell].moisture;
                soilFertilityEffective_[cell] =
                    cells_[cell].baseSoilFertility;
            }
        }
    }

    computeAggregateArrays(speciesDensity_, canopy, light, crowd, root,
                           neighborCrowd, neighborRoot);
    for (std::size_t cell = 0; cell < n; ++cell) {
        finalizeCell(cell, canopy[cell], light[cell], crowd[cell],
                     neighborCrowd[cell], neighborRoot[cell]);
    }
}

void EcosystemField::finalizeCell(std::size_t cellIndex, float canopy,
                                  float light, float crowd,
                                  float neighborCrowd, float neighborRoot) {
    const std::size_t n = cellCount();
    const std::size_t speciesCount = profiles_.size();
    const CellEnvironment& env = cells_[cellIndex];
    canopyCoverage_[cellIndex] = clamp01(canopy);
    understoryLight_[cellIndex] = std::clamp(light, 0.05f, 1.0f);
    canopyShade_[cellIndex] = clamp01(canopy);
    competitionPressure_[cellIndex] = clamp01(
        config_.competitionIntensity *
        (0.55f * neighborCrowd + 0.45f * neighborRoot + 0.20f * crowd));

    // Structural coverage and species diversity.
    std::array<float, kEcosystemStructuralLayerCount> layerTotals{};
    float totalBiomass = 0.0f;
    float weightSum = 0.0f;
    for (std::size_t s = 0; s < speciesCount; ++s) {
        if (!profileEnabled(s)) continue;
        const float d = std::max(0.0f, speciesDensity_[speciesSlot(s, cellIndex)]);
        weightSum += d;
        totalBiomass += d;
        const std::size_t layer = static_cast<std::size_t>(
            std::min(static_cast<int>(profiles_[s].structuralLayer),
                     static_cast<int>(EcosystemStructuralLayer::Count) - 1));
        layerTotals[layer] = clamp01(layerTotals[layer] + d);
    }
    for (std::size_t layer = 0; layer < kEcosystemStructuralLayerCount;
         ++layer) {
        structuralCoverage_[layer * n + cellIndex] = layerTotals[layer];
    }

    float weightedHeight = 0.0f;
    float woodyWeight = 0.0f;
    float treeWeight = 0.0f;
    float deciduousWeight = 0.0f;
    float shrubSum = 0.0f;
    float grassSum = 0.0f;
    float groundSum = 0.0f;
    float mossSum = 0.0f;
    float fernSum = 0.0f;
    float rootDemand = 0.0f;
    float rootPotential = 0.0f;
    float leafLossSum = 0.0f;
    float seasonalSum = 0.0f;
    float seasonalGroundSum = 0.0f;
    float droughtSum = 0.0f;
    glm::vec3 tintSum(0.0f);
    float tintWeight = 0.0f;
    const float stageProgress = successionProgress_[cellIndex];
    const float stageNorm = clamp01(stageProgress / 5.0f);
    const float seasonPosition = baseQuery_.seasonPosition;
    for (std::size_t s = 0; s < speciesCount; ++s) {
        if (!profileEnabled(s)) continue;
        const float d = std::max(0.0f, speciesDensity_[speciesSlot(s, cellIndex)]);
        const EcosystemSpeciesProfile& profile = profiles_[s];
        const bool treeLayer =
            profile.vegetationLayer == VegetationLayer::Tree ||
            profile.vegetationLayer == VegetationLayer::SmallTree;
        if (d > 0.0f) {
            const float effectiveHeight =
                profile.matureHeightMeters * (0.32f + 0.68f * stageNorm);
            if (treeLayer || profile.vegetationLayer == VegetationLayer::Shrub) {
                weightedHeight += d * effectiveHeight;
                woodyWeight += d;
            }
            if (treeLayer) {
                treeWeight += d;
                if (profile.deciduous) deciduousWeight += d;
            }
        }
        rootDemand += d * std::clamp(profile.rootRadiusMeters / 8.0f,
                                     0.05f, 2.0f) * profile.waterUse;
        rootPotential +=
            d * (0.20f * std::clamp(profile.rootRadiusMeters / 8.0f, 0.1f, 2.0f) +
                 0.18f * std::clamp(profile.rootDepthMeters / 3.0f, 0.05f, 1.5f));
        if (profile.vegetationLayer == VegetationLayer::Shrub ||
            profile.structuralLayer == EcosystemStructuralLayer::Shrub) {
            shrubSum += d;
        }
        if (profile.vegetationLayer == VegetationLayer::Grass) {
            grassSum += d;
            seasonalGroundSum += d * seasonalFactorForProfile(
                profile, env.temperatureC, env.moisture, env.snowCoverage,
                env.seasonalClimateFactor, seasonPosition,
                config_.seasonalResponse);
        }
        if (profile.vegetationLayer == VegetationLayer::GroundCover) {
            groundSum += d;
            if (profile.structuralLayer ==
                EcosystemStructuralLayer::ForestFloor) {
                if (profile.matureHeightMeters < 0.30f)
                    mossSum += d;
                else
                    fernSum += d;
            }
            seasonalGroundSum += d * seasonalFactorForProfile(
                profile, env.temperatureC, env.moisture, env.snowCoverage,
                env.seasonalClimateFactor, seasonPosition,
                config_.seasonalResponse);
        }
        if (d > 0.0f) {
            const float sf = seasonalFactorForProfile(
                profile, env.temperatureC, env.moisture, env.snowCoverage,
                env.seasonalClimateFactor, seasonPosition,
                config_.seasonalResponse);
            seasonalSum += d * sf;
            const float winter = winterLeafDrop(seasonPosition);
            const float loss = profile.deciduous
                ? winter * clamp01(config_.seasonalResponse)
                : 0.0f;
            leafLossSum += d * loss;
            const float drought = clamp01(
                smoothstep(profile.preferredMaxTemperatureC,
                           profile.maxTemperatureC, env.temperatureC) *
                (1.0f - smoothstep(profile.minMoisture,
                                   profile.preferredMinMoisture,
                                   env.moisture)));
            droughtSum += d * drought;
            const glm::vec3 tint =
                seasonTintForProfile(profile, seasonPosition,
                                     config_.seasonalResponse);
            tintSum += tint * d;
            tintWeight += d;
        }
    }
    const float biomassNorm = std::max(totalBiomass, 1.0e-4f);
    const float woodyNorm = std::max(woodyWeight, 1.0e-4f);
    canopyHeight_[cellIndex] =
        woodyWeight > 0.0f ? weightedHeight / woodyNorm : 0.0f;
    const float deciduousFraction =
        treeWeight > 0.0f ? deciduousWeight / treeWeight : 0.0f;
    shrubCoverage_[cellIndex] = clamp01(shrubSum);
    grassCoverage_[cellIndex] = clamp01(grassSum);
    groundCoverage_[cellIndex] = clamp01(groundSum);
    moss_[cellIndex] = clamp01(
        mossSum * (0.55f + 0.45f * env.moisture) * (0.45f + 0.55f * canopy));
    fern_[cellIndex] = clamp01(
        fernSum * (0.55f + 0.45f * env.moisture) * (0.45f + 0.55f * canopy));
    leafLitter_[cellIndex] = clamp01(
        canopy * (0.38f + 0.42f * deciduousFraction) *
            (0.55f + 0.45f * env.moisture) +
        0.10f * shrubSum);
    const float disturbance = clamp01(disturbanceHistory_[cellIndex]);
    const float recoveryTime =
        std::max(4.0f, 26.0f / std::max(config_.regenerationSpeed, 0.05f));
    const float recovery = disturbance > 0.0f
        ? clamp01(1.0f - disturbance *
                            std::exp(-disturbanceAge_[cellIndex] / recoveryTime))
        : 1.0f;
    recoveryFactor_[cellIndex] = recovery;
    deadwood_[cellIndex] = clamp01(
        0.75f * disturbance + 0.10f * canopy * (1.0f - recovery) +
        0.08f * canopy);
    rockCoverage_[cellIndex] = clamp01(
        env.rockExposure * 0.85f + clamp01(env.slope) * 0.15f);
    exposedSoil_[cellIndex] = clamp01(
        (1.0f - canopy) * (0.30f + 0.35f * (1.0f - clamp01(totalBiomass))) +
        0.15f * env.rockExposure);
    clearingFraction_[cellIndex] = clamp01(
        (1.0f - canopy) * (0.35f + 0.35f * clamp01(grassSum + shrubSum * 0.5f)));

    const float rootNorm = clamp01(rootPotential);
    rootCohesion_[cellIndex] = rootNorm;
    runoffReduction_[cellIndex] =
        clamp01(0.45f * canopy + 0.35f * rootNorm + 0.20f * leafLitter_[cellIndex]);
    organicSoil_[cellIndex] =
        clamp01(0.68f * leafLitter_[cellIndex] + 0.18f * deadwood_[cellIndex] +
                0.14f * canopy);
    soilMoistureRetention_[cellIndex] =
        clamp01(0.50f * canopy + 0.30f * leafLitter_[cellIndex] +
                0.20f * rootNorm);
    erosionResistance_[cellIndex] =
        clamp01(0.50f * rootNorm + 0.30f * canopy +
                0.20f * leafLitter_[cellIndex]);

    // Final effective soil values are deterministic functions of the final
    // vegetation state and the source environment. They do not mutate the
    // source climate/hydrology/erosion fields.
    if (config_.rootSoilFeedback && config_.rootSoilInfluence > 0.0f) {
        soilMoistureEffective_[cellIndex] = clamp01(
            env.moisture +
            config_.rootSoilInfluence *
                (0.20f * soilMoistureRetention_[cellIndex] -
                 0.16f * clamp01(rootDemand)));
        soilFertilityEffective_[cellIndex] = clamp01(
            env.baseSoilFertility +
            config_.rootSoilInfluence *
                (0.22f * organicSoil_[cellIndex] -
                 0.08f * clamp01(rootDemand)));
    } else {
        soilMoistureEffective_[cellIndex] = env.moisture;
        soilFertilityEffective_[cellIndex] = env.baseSoilFertility;
    }

    seasonalFactor_[cellIndex] =
        weightSum > 0.0f ? clamp01(seasonalSum / biomassNorm) : 1.0f;
    seasonalGroundFactor_[cellIndex] = (grassSum + groundSum) > 0.0f
        ? clamp01(seasonalGroundSum / std::max(grassSum + groundSum, 1.0e-4f))
        : 1.0f;
    droughtStress_[cellIndex] =
        weightSum > 0.0f ? clamp01(droughtSum / biomassNorm) : 0.0f;
    deciduousLeafLoss_[cellIndex] =
        weightSum > 0.0f ? clamp01(leafLossSum / biomassNorm) : 0.0f;
    seasonalTint_[cellIndex] = tintWeight > 0.0f
        ? glm::clamp(tintSum / tintWeight, glm::vec3(0.0f), glm::vec3(4.0f))
        : glm::vec3(0.25f, 0.48f, 0.14f);

    // Continuous biome composition: environmental prior blended with species
    // affinity composition. No hard biome boundary is introduced.
    std::array<float, kEcosystemBiomeCount> weights{};
    float priorSum = 0.0f;
    for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b) {
        const float prior = biomePrior(
            static_cast<EcosystemBiome>(b), env.temperatureC,
            env.precipitationMm, env.moisture, env.heightAboveWater,
            env.waterProximity, env.wetland, env.solarExposure,
            env.rockExposure, env.slope, env.windExposure);
        weights[b] = 0.04f + prior;
        priorSum += weights[b];
    }
    std::array<float, kEcosystemBiomeCount> speciesComposition{};
    float compositionSum = 0.0f;
    for (std::size_t s = 0; s < speciesCount; ++s) {
        if (!profileEnabled(s)) continue;
        const float d = std::max(0.0f, speciesDensity_[speciesSlot(s, cellIndex)]);
        if (!(d > 0.0f)) continue;
        const EcosystemSpeciesProfile& profile = profiles_[s];
        const float w = d * (0.55f + 0.45f * profile.climaxAffinity);
        // Each species distributes its biomass across biomes using a
        // continuous, sharpened affinity distribution (normalized per
        // species) so dominant affinities are not diluted by the long tail of
        // secondary affinities.
        float affinitySqSum = 0.0f;
        for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b) {
            const float affinity = clamp01(profile.biomeAffinities[b]);
            affinitySqSum += affinity * affinity;
        }
        if (!(affinitySqSum > 1.0e-6f)) continue;
        for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b) {
            const float affinity = clamp01(profile.biomeAffinities[b]);
            speciesComposition[b] +=
                w * (affinity * affinity) / affinitySqSum;
        }
        compositionSum += w;
    }
    for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b) {
        float speciesPart = compositionSum > 1.0e-5f
            ? clamp01(speciesComposition[b] / compositionSum) : 0.0f;
        float normalizedPrior =
            priorSum > 1.0e-5f ? clamp01(weights[b] / priorSum) : 1.0f /
                                                           kEcosystemBiomeCount;
        const float blend = totalBiomass > 0.05f
            ? clamp01(0.45f + 0.35f * clamp01(totalBiomass))
            : 0.15f;
        weights[b] = clamp01((1.0f - blend) * normalizedPrior +
                             blend * speciesPart);
    }
    float weightTotal = 0.0f;
    for (float w : weights) weightTotal += w;
    if (weightTotal <= 1.0e-6f) {
        weights[static_cast<std::size_t>(
            EcosystemBiome::TemperateMixedForest)] = 1.0f;
        weightTotal = 1.0f;
    }
    for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b) {
        weights[b] /= weightTotal;
        biomeWeights_[b * n + cellIndex] = weights[b];
    }
}

void EcosystemField::computeFinalSummaries() {
    const std::size_t n = cellCount();
    if (n == 0) return;
    double canopySum = 0.0;
    double diversitySum = 0.0;
    double competitionSum = 0.0;
    double successionSum = 0.0;
    std::array<double, kEcosystemBiomeCount> biomeSum{};
    const std::size_t speciesCount = profiles_.size();
    for (std::size_t cell = 0; cell < n; ++cell) {
        canopySum += canopyCoverage_[cell];
        competitionSum += competitionPressure_[cell];
        successionSum += successionProgress_[cell];
        std::array<float, 12> p{};
        float total = 0.0f;
        for (std::size_t s = 0; s < speciesCount && s < p.size(); ++s) {
            if (!profileEnabled(s)) continue;
            const float d = std::max(0.0f, speciesDensity_[speciesSlot(s, cell)]);
            p[s] = d;
            total += d;
        }
        float effective = 0.0f;
        if (total > 1.0e-5f) {
            for (std::size_t s = 0; s < speciesCount && s < p.size(); ++s) {
                if (!(p[s] > 1.0e-6f)) continue;
                const float pi = p[s] / total;
                effective += -pi * std::log(std::max(pi, 1.0e-8f));
            }
            effective = std::exp(effective);
        }
        diversitySum += effective;
        for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b)
            biomeSum[b] += biomeWeights_[b * n + cell];
    }
    const double inv = 1.0 / static_cast<double>(n);
    meanCanopyCoverage_ = static_cast<float>(canopySum * inv);
    meanSpeciesDiversity_ = static_cast<float>(diversitySum * inv);
    meanCompetitionPressure_ = static_cast<float>(competitionSum * inv);
    meanSuccessionProgress_ = static_cast<float>(successionSum * inv);
    for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b)
        biomeCoverage_[b] = static_cast<float>(biomeSum[b] * inv);
    disturbedCells_ = 0;
    for (float d : disturbanceHistory_) {
        if (d > 0.05f) ++disturbedCells_;
    }
}

bool EcosystemField::sampleSpecies(
    float x, float z, std::size_t speciesIndex,
    EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    if (!valid_ || speciesIndex >= profiles_.size() || !std::isfinite(x) ||
        !std::isfinite(z)) {
        return false;
    }
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const std::size_t c00 = cellIndex(col, row);
    const std::size_t c10 = cellIndex(std::min(col + 1, cols_ - 1), row);
    const std::size_t c01 = cellIndex(col, std::min(row + 1, rows_ - 1));
    const std::size_t c11 = cellIndex(std::min(col + 1, cols_ - 1),
                                      std::min(row + 1, rows_ - 1));
    auto bilinear = [&](const std::vector<float>& values,
                        std::size_t slotA, std::size_t slotB,
                        std::size_t slotC, std::size_t slotD) {
        const float a = values[slotA];
        const float b = values[slotB];
        const float c = values[slotC];
        const float d = values[slotD];
        return mixValue(mixValue(a, b, tx), mixValue(c, d, tx), tz);
    };
    const float niche = bilinear(baseSuitability_, speciesSlot(speciesIndex, c00),
                                 speciesSlot(speciesIndex, c10),
                                 speciesSlot(speciesIndex, c01),
                                 speciesSlot(speciesIndex, c11));
    const float density = bilinear(speciesDensity_, speciesSlot(speciesIndex, c00),
                                   speciesSlot(speciesIndex, c10),
                                   speciesSlot(speciesIndex, c01),
                                   speciesSlot(speciesIndex, c11));
    const float stageProgress =
        bilinear(successionProgress_, c00, c10, c01, c11);
    const float light = bilinear(understoryLight_, c00, c10, c01, c11);
    const float recovery = bilinear(recoveryFactor_, c00, c10, c01, c11);
    const CellEnvironment env = interpolateEnvironment(x, z);
    const EcosystemSpeciesProfile& profile = profiles_[speciesIndex];
    const bool enabled = profileEnabled(speciesIndex);
    const float stageFactor =
        rangeResponse(stageProgress, profile.minSuccessionStage,
                      profile.preferredMinSuccessionStage,
                      profile.preferredMaxSuccessionStage,
                      profile.maxSuccessionStage);
    const float canopyFactor = lightResponse(profile, light);
    const float seasonalFactor = seasonalFactorForProfile(
        profile, env.temperatureC, env.moisture, env.snowCoverage,
        env.seasonalClimateFactor, baseQuery_.seasonPosition,
        config_.seasonalResponse);
    const float seasonPosition = baseQuery_.seasonPosition;
    const float winter = winterLeafDrop(seasonPosition);
    const float leafLoss = profile.deciduous
        ? winter * clamp01(config_.seasonalResponse)
        : 0.0f;
    const glm::vec3 tint =
        seasonTintForProfile(profile, seasonPosition, config_.seasonalResponse);
    const float baseExpected =
        std::max(profile.baseDensity *
                     (profile.vegetationLayer == VegetationLayer::Tree ||
                              profile.vegetationLayer ==
                                  VegetationLayer::SmallTree ||
                              profile.vegetationLayer == VegetationLayer::Shrub
                          ? std::max(config_.forestDensity, 0.05f)
                          : 1.0f),
                 0.05f);
    const float relative = enabled ? clamp01(density / baseExpected) : 0.0f;
    out.valid = true;
    out.speciesIndex = speciesIndex;
    out.treeFamily = profile.treeFamily;
    out.vegetationLayer = profile.vegetationLayer;
    out.structuralLayer = profile.structuralLayer;
    out.nicheSuitability = clamp01(niche * canopyFactor);
    out.seasonalSuitability = seasonalFactor;
    out.successionFactor = stageFactor;
    out.competitionFactor =
        clamp01(1.0f - sampleField(competitionPressure_, x, z, 0.0f));
    out.disturbanceFactor = clamp01(recovery);
    out.canopyFactor = canopyFactor;
    out.seasonalFactor = seasonalFactor;
    out.seasonalGroundFactor = seasonalFactor;
    out.leafLoss = leafLoss;
    out.droughtStress = clamp01((1.0f - env.moisture) *
                                profile.droughtSensitivity *
                                (0.4f + 0.6f * config_.seasonalResponse));
    out.density = enabled ? clamp01(density) : 0.0f;
    out.placementMultiplier = enabled ? relative : 0.0f;
    out.relativeSuitability = enabled ? relative : 0.0f;
    const float heightScale =
        std::clamp(profile.matureHeightMeters / 16.0f, 0.35f, 1.75f);
    out.scaleMultiplier =
        heightScale * (0.82f + 0.18f * clamp01(stageProgress / 5.0f));
    int generation = 1;
    switch (profile.structuralLayer) {
        case EcosystemStructuralLayer::Emergent: generation = 2; break;
        case EcosystemStructuralLayer::Canopy: generation = 1; break;
        case EcosystemStructuralLayer::SubCanopy:
        case EcosystemStructuralLayer::Understory: generation = 0; break;
        default: generation = 0; break;
    }
    if (stageProgress < 2.5f) generation = 0;
    else if (stageProgress < 3.8f) generation = std::min(generation, 1);
    out.recommendedGeneration = std::clamp(generation, 0, 2);
    out.foliageTint = tint;
    return true;
}

bool EcosystemField::sampleSpecies(
    float x, float z, std::size_t speciesIndex,
    const ClimateQueryState& query, EcosystemSpeciesSample& out) const {
    if (!sampleSpecies(x, z, speciesIndex, out)) return false;
    if (!out.valid) return false;
    const EcosystemSpeciesProfile& profile = profiles_[speciesIndex];
    const CellEnvironment env = interpolateEnvironment(x, z);
    float temperature = env.temperatureC + query.temperatureOffsetC;
    float precipitation = env.precipitationMm *
                          std::max(query.precipitationIntensity, 0.05f);
    float moisture = env.moisture;
    float snow = env.snowCoverage;
    float climateSeasonal = env.seasonalClimateFactor;
    const float seasonPosition = wrapSeason(query.seasonPosition);
    if (climateField_ && climateField_->valid()) {
        ClimateSample cs;
        if (climateField_->sample(x, z, query, cs) && cs.valid) {
            temperature = cs.temperatureC;
            precipitation = std::max(0.0f, cs.precipitationMmPerYear);
            moisture = clamp01(
                0.55f * env.moisture + 0.25f * clamp01(cs.soilMoisture) +
                0.20f * clamp01(cs.moistureAvailability));
            snow = clamp01(cs.snowCoverage);
            climateSeasonal = clamp01(cs.seasonalVegetationFactor);
        }
    } else {
        const float seasonOffset =
            std::sin((seasonPosition / 4.0f) * 2.0f * kPi - kPi * 0.5f);
        temperature += 6.0f * seasonOffset *
                      std::clamp(config_.seasonalResponse, 0.0f, 1.0f);
    }
    const float light = sampleField(understoryLight_, x, z, 1.0f);
    const float baseNiche =
        evaluateNiche(env, profile, light, true, env.moisture,
                      env.temperatureC, env.precipitationMm, env.snowCoverage);
    const float newNiche =
        evaluateNiche(env, profile, light, true, moisture, temperature,
                      precipitation, snow);
    float ratio = 1.0f;
    if (baseNiche > 1.0e-4f) {
        ratio = std::clamp(newNiche / baseNiche, 0.05f, 1.5f);
    } else if (newNiche > 1.0e-4f) {
        ratio = 1.0f;
    } else {
        ratio = 0.0f;
    }
    const float seasonal =
        mixValue(1.0f, ratio, clamp01(config_.seasonalResponse));
    const float seasonalGround = mixValue(
        1.0f,
        clamp01(seasonalFactorForProfile(
            profile, temperature, moisture, snow, climateSeasonal,
            seasonPosition, config_.seasonalResponse)),
        clamp01(config_.seasonalResponse));
    out.seasonalSuitability = clamp01(ratio);
    out.seasonalFactor = clamp01(seasonal);
    out.seasonalGroundFactor = clamp01(seasonalGround);
    out.nicheSuitability = clamp01(newNiche);
    out.density = clamp01(out.density * seasonal);
    out.placementMultiplier =
        clamp01(out.placementMultiplier * seasonal);
    out.relativeSuitability = out.placementMultiplier;
    const float winter = winterLeafDrop(seasonPosition);
    out.leafLoss = profile.deciduous ? winter * clamp01(config_.seasonalResponse)
                                     : 0.0f;
    out.foliageTint =
        seasonTintForProfile(profile, seasonPosition, config_.seasonalResponse);
    out.droughtStress = clamp01(
        std::max(0.0f, (1.0f - moisture) * profile.droughtSensitivity) +
        std::max(0.0f,
                 (temperature - profile.preferredMaxTemperatureC) /
                     std::max(profile.maxTemperatureC -
                                  profile.preferredMaxTemperatureC,
                              1.0f)) *
            (1.0f - profile.droughtTolerance) * 0.5f);
    return true;
}

bool EcosystemField::sampleTreeFamily(
    float x, float z, int treeFamily, EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    bool found = false;
    float sumDensity = 0.0f;
    float weightedPlacement = 0.0f;
    float weightedScale = 0.0f;
    float weightSum = 0.0f;
    int weightedGeneration = 0;
    EcosystemSpeciesSample best;
    float bestDensity = -1.0f;
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (!profileEnabled(s)) continue;
        const EcosystemSpeciesProfile& profile = profiles_[s];
        if (profile.treeFamily != treeFamily) continue;
        if (profile.vegetationLayer != VegetationLayer::Tree &&
            profile.vegetationLayer != VegetationLayer::SmallTree)
            continue;
        EcosystemSpeciesSample candidate;
        if (!sampleSpecies(x, z, s, candidate) || !candidate.valid) continue;
        found = true;
        sumDensity += candidate.density;
        weightedPlacement += candidate.placementMultiplier * candidate.density;
        weightedScale += candidate.scaleMultiplier * candidate.density;
        weightedGeneration += candidate.recommendedGeneration *
                             std::max(candidate.density, 1.0e-4f);
        weightSum += candidate.density;
        if (candidate.density > bestDensity) {
            bestDensity = candidate.density;
            best = candidate;
        }
    }
    if (!found) return false;
    out = best;
    out.valid = true;
    out.density = clamp01(sumDensity);
    if (weightSum > 1.0e-5f) {
        out.placementMultiplier = clamp01(weightedPlacement / weightSum);
        out.scaleMultiplier = weightedScale / weightSum;
        out.recommendedGeneration = std::clamp(
            static_cast<int>(std::lround(weightedGeneration / weightSum)), 0, 2);
    } else {
        out.placementMultiplier = 0.0f;
    }
    out.relativeSuitability = out.placementMultiplier;
    return true;
}

bool EcosystemField::sampleTreeFamily(
    float x, float z, int treeFamily, const ClimateQueryState& query,
    EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    bool found = false;
    float sumDensity = 0.0f;
    float weightedPlacement = 0.0f;
    float weightedScale = 0.0f;
    float weightSum = 0.0f;
    int weightedGeneration = 0;
    EcosystemSpeciesSample best;
    float bestDensity = -1.0f;
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (!profileEnabled(s)) continue;
        const EcosystemSpeciesProfile& profile = profiles_[s];
        if (profile.treeFamily != treeFamily) continue;
        if (profile.vegetationLayer != VegetationLayer::Tree &&
            profile.vegetationLayer != VegetationLayer::SmallTree)
            continue;
        EcosystemSpeciesSample candidate;
        if (!sampleSpecies(x, z, s, query, candidate) || !candidate.valid)
            continue;
        found = true;
        sumDensity += candidate.density;
        weightedPlacement += candidate.placementMultiplier * candidate.density;
        weightedScale += candidate.scaleMultiplier * candidate.density;
        weightedGeneration += candidate.recommendedGeneration *
                             std::max(candidate.density, 1.0e-4f);
        weightSum += candidate.density;
        if (candidate.density > bestDensity) {
            bestDensity = candidate.density;
            best = candidate;
        }
    }
    if (!found) return false;
    out = best;
    out.valid = true;
    out.density = clamp01(sumDensity);
    if (weightSum > 1.0e-5f) {
        out.placementMultiplier = clamp01(weightedPlacement / weightSum);
        out.scaleMultiplier = weightedScale / weightSum;
        out.recommendedGeneration = std::clamp(
            static_cast<int>(std::lround(weightedGeneration / weightSum)), 0, 2);
    } else {
        out.placementMultiplier = 0.0f;
    }
    out.relativeSuitability = out.placementMultiplier;
    return true;
}

bool EcosystemField::sampleGroundCover(
    float x, float z, EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    bool found = false;
    float bestDensity = -1.0f;
    EcosystemSpeciesSample best;
    float sumDensity = 0.0f;
    float weightedPlacement = 0.0f;
    float weightSum = 0.0f;
    float weightedTintWeight = 0.0f;
    glm::vec3 tintSum(0.0f);
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (!profileEnabled(s)) continue;
        const EcosystemSpeciesProfile& profile = profiles_[s];
        if (profile.vegetationLayer != VegetationLayer::Grass &&
            profile.vegetationLayer != VegetationLayer::GroundCover &&
            profile.vegetationLayer != VegetationLayer::Shrub)
            continue;
        EcosystemSpeciesSample candidate;
        if (!sampleSpecies(x, z, s, candidate) || !candidate.valid) continue;
        found = true;
        sumDensity += candidate.density;
        weightedPlacement += candidate.placementMultiplier * candidate.density;
        tintSum += candidate.foliageTint * candidate.density;
        weightedTintWeight += candidate.density;
        weightSum += candidate.density;
        if (candidate.density > bestDensity) {
            bestDensity = candidate.density;
            best = candidate;
        }
    }
    if (!found) return false;
    out = best;
    out.valid = true;
    out.density = clamp01(sumDensity);
    if (weightSum > 1.0e-5f) {
        out.placementMultiplier = clamp01(weightedPlacement / weightSum);
        if (weightedTintWeight > 1.0e-5f)
            out.foliageTint = tintSum / weightedTintWeight;
    } else {
        out.placementMultiplier = 0.0f;
    }
    out.relativeSuitability = out.placementMultiplier;
    return true;
}

bool EcosystemField::sampleGroundCover(
    float x, float z, const ClimateQueryState& query,
    EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    bool found = false;
    float bestDensity = -1.0f;
    EcosystemSpeciesSample best;
    float sumDensity = 0.0f;
    float weightedPlacement = 0.0f;
    float weightSum = 0.0f;
    float tintWeight = 0.0f;
    glm::vec3 tintSum(0.0f);
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (!profileEnabled(s)) continue;
        const EcosystemSpeciesProfile& profile = profiles_[s];
        if (profile.vegetationLayer != VegetationLayer::Grass &&
            profile.vegetationLayer != VegetationLayer::GroundCover &&
            profile.vegetationLayer != VegetationLayer::Shrub)
            continue;
        EcosystemSpeciesSample candidate;
        if (!sampleSpecies(x, z, s, query, candidate) || !candidate.valid)
            continue;
        found = true;
        sumDensity += candidate.density;
        weightedPlacement += candidate.placementMultiplier * candidate.density;
        tintSum += candidate.foliageTint * candidate.density;
        tintWeight += candidate.density;
        weightSum += candidate.density;
        if (candidate.density > bestDensity) {
            bestDensity = candidate.density;
            best = candidate;
        }
    }
    if (!found) return false;
    out = best;
    out.valid = true;
    out.density = clamp01(sumDensity);
    if (weightSum > 1.0e-5f) {
        out.placementMultiplier = clamp01(weightedPlacement / weightSum);
        if (tintWeight > 1.0e-5f) out.foliageTint = tintSum / tintWeight;
    } else {
        out.placementMultiplier = 0.0f;
    }
    out.relativeSuitability = out.placementMultiplier;
    return true;
}

bool EcosystemField::sample(float x, float z, EcosystemSample& out) const {
    out = EcosystemSample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const CellEnvironment env = interpolateEnvironment(x, z);
    out.valid = true;
    out.elevationMeters = env.elevation;
    out.heightAboveWaterMeters = env.heightAboveWater;
    out.slope = env.slope;
    out.temperatureC = env.temperatureC;
    out.precipitationMmPerYear = env.precipitationMm;
    out.moisture = env.moisture;
    out.windExposure = env.windExposure;
    out.solarExposure = env.solarExposure;
    out.waterProximity = env.waterProximity;
    out.wetlandInfluence = std::max(env.wetland, env.flood * 0.8f);
    out.soilMoisture = sampleField(soilMoistureEffective_, x, z, 0.0f);
    out.soilFertility = sampleField(soilFertilityEffective_, x, z, 0.0f);
    out.canopyCoverage = sampleField(canopyCoverage_, x, z, 0.0f);
    out.canopyHeightMeters = sampleField(canopyHeight_, x, z, 0.0f);
    out.understoryLight = sampleField(understoryLight_, x, z, 1.0f);
    out.competitionPressure = sampleField(competitionPressure_, x, z, 0.0f);
    out.successionProgress = sampleField(successionProgress_, x, z, 0.0f);
    out.successionStage =
        ecosystemSuccessionStageFromProgress(out.successionProgress);
    out.disturbanceHistory = sampleField(disturbanceHistory_, x, z, 0.0f);
    out.disturbanceAgeYears = sampleField(disturbanceAge_, x, z, 0.0f);
    out.recoveryFactor = sampleField(recoveryFactor_, x, z, 1.0f);
    out.shrubCoverage = sampleField(shrubCoverage_, x, z, 0.0f);
    out.grassCoverage = sampleField(grassCoverage_, x, z, 0.0f);
    out.groundCoverage = sampleField(groundCoverage_, x, z, 0.0f);
    out.leafLitterCoverage = sampleField(leafLitter_, x, z, 0.0f);
    out.deadwoodCoverage = sampleField(deadwood_, x, z, 0.0f);
    out.mossCoverage = sampleField(moss_, x, z, 0.0f);
    out.fernCoverage = sampleField(fern_, x, z, 0.0f);
    out.exposedSoilCoverage = sampleField(exposedSoil_, x, z, 0.0f);
    out.rockCoverage = sampleField(rockCoverage_, x, z, 0.0f);
    out.clearingFraction = sampleField(clearingFraction_, x, z, 0.0f);
    out.rootCohesion = sampleField(rootCohesion_, x, z, 0.0f);
    out.runoffReduction = sampleField(runoffReduction_, x, z, 0.0f);
    out.organicSoil = sampleField(organicSoil_, x, z, 0.0f);
    out.canopyShade = sampleField(canopyShade_, x, z, 0.0f);
    out.soilMoistureRetention =
        sampleField(soilMoistureRetention_, x, z, 0.0f);
    out.erosionResistanceModifier =
        sampleField(erosionResistance_, x, z, 0.0f);
    out.seasonalFactor = sampleField(seasonalFactor_, x, z, 1.0f);
    out.seasonalGroundFactor =
        sampleField(seasonalGroundFactor_, x, z, 1.0f);
    out.droughtStress = sampleField(droughtStress_, x, z, 0.0f);
    out.deciduousLeafLoss =
        sampleField(deciduousLeafLoss_, x, z, 0.0f);
    out.snowCoverage = env.snowCoverage;
    const std::size_t n = cellCount();
    {
        const std::size_t c00 = cellIndex(col, row);
        const std::size_t c10 =
            cellIndex(std::min(col + 1, cols_ - 1), row);
        const std::size_t c01 =
            cellIndex(col, std::min(row + 1, rows_ - 1));
        const std::size_t c11 =
            cellIndex(std::min(col + 1, cols_ - 1),
                      std::min(row + 1, rows_ - 1));
        const glm::vec3 top =
            glm::mix(seasonalTint_[c00], seasonalTint_[c10], tx);
        const glm::vec3 bottom =
            glm::mix(seasonalTint_[c01], seasonalTint_[c11], tx);
        out.seasonalFoliageTint = glm::mix(top, bottom, tz);
    }
    for (std::size_t layer = 0; layer < kEcosystemStructuralLayerCount;
         ++layer) {
        out.structuralCoverage[layer] =
            bilinearArray(structuralCoverage_, layer * n, col, row, tx, tz);
    }
    float biomeTotal = 0.0f;
    for (std::size_t b = 0; b < kEcosystemBiomeCount; ++b) {
        out.biomeWeights[b] =
            bilinearArray(biomeWeights_, b * n, col, row, tx, tz);
        biomeTotal += out.biomeWeights[b];
    }
    if (biomeTotal > 1.0e-5f) {
        for (float& w : out.biomeWeights) w = clamp01(w / biomeTotal);
    } else {
        out.biomeWeights[static_cast<std::size_t>(
            EcosystemBiome::TemperateMixedForest)] = 1.0f;
    }
    std::size_t dominantBiome = 0;
    for (std::size_t b = 1; b < kEcosystemBiomeCount; ++b) {
        if (out.biomeWeights[b] > out.biomeWeights[dominantBiome])
            dominantBiome = b;
    }
    out.dominantBiome = static_cast<std::uint8_t>(dominantBiome);

    // Species diversity / dominance from interpolated densities.
    std::vector<float> p(profiles_.size(), 0.0f);
    float total = 0.0f;
    std::size_t dominantSpecies = 0;
    float dominantDensity = -1.0f;
    std::size_t enabledCount = 0;
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (!profileEnabled(s)) continue;
        ++enabledCount;
        const float d =
            bilinearArray(speciesDensity_, speciesSlot(s, 0), col, row, tx, tz);
        p[s] = std::max(0.0f, d);
        total += p[s];
        if (p[s] > dominantDensity) {
            dominantDensity = p[s];
            dominantSpecies = s;
        }
    }
    float effectiveCount = 0.0f;
    if (total > 1.0e-5f) {
        float entropy = 0.0f;
        for (std::size_t s = 0; s < profiles_.size(); ++s) {
            if (!(p[s] > 1.0e-6f)) continue;
            const float pi = p[s] / total;
            entropy += -pi * std::log(std::max(pi, 1.0e-8f));
        }
        effectiveCount = std::exp(entropy);
    }
    out.effectiveSpeciesCount = effectiveCount;
    out.speciesDiversity = enabledCount > 0
        ? clamp01(effectiveCount / static_cast<float>(enabledCount)) : 0.0f;
    out.dominantSpecies = static_cast<std::uint8_t>(dominantSpecies);
    out.dominantSpeciesSuitability = total > 1.0e-5f
        ? bilinearArray(baseSuitability_, speciesSlot(dominantSpecies, 0),
                        col, row, tx, tz)
        : 0.0f;
    out.valid = true;
    return true;
}

bool EcosystemField::sample(float x, float z, const ClimateQueryState& query,
                            EcosystemSample& out) const {
    if (!sample(x, z, out)) return false;
    if (!out.valid) return false;
    // Recompute weighted seasonal community response analytically from the
    // per-profile seasonal evaluation; no field rebake is performed.
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    float weightSum = 0.0f;
    float seasonalSum = 0.0f;
    float seasonalGroundSum = 0.0f;
    float leafLossSum = 0.0f;
    float droughtSum = 0.0f;
    glm::vec3 tintSum(0.0f);
    float tintWeight = 0.0f;
    float groundWeight = 0.0f;
    for (std::size_t s = 0; s < profiles_.size(); ++s) {
        if (!profileEnabled(s)) continue;
        const float w = std::max(
            0.0f, bilinearArray(speciesDensity_, speciesSlot(s, 0), col, row,
                                tx, tz));
        EcosystemSpeciesSample ss;
        if (!sampleSpecies(x, z, s, query, ss) || !ss.valid) continue;
        weightSum += w;
        seasonalSum += w * ss.seasonalFactor;
        leafLossSum += w * ss.leafLoss;
        droughtSum += w * ss.droughtStress;
        tintSum += ss.foliageTint * w;
        tintWeight += w;
        if (profiles_[s].vegetationLayer == VegetationLayer::Grass ||
            profiles_[s].vegetationLayer == VegetationLayer::GroundCover ||
            profiles_[s].vegetationLayer == VegetationLayer::Shrub) {
            seasonalGroundSum += w * ss.seasonalGroundFactor;
            groundWeight += w;
        }
    }
    if (weightSum > 1.0e-5f) {
        out.seasonalFactor = clamp01(seasonalSum / weightSum);
        out.deciduousLeafLoss = clamp01(leafLossSum / weightSum);
        out.droughtStress = clamp01(droughtSum / weightSum);
        if (tintWeight > 1.0e-5f) out.seasonalFoliageTint = tintSum / tintWeight;
    }
    if (groundWeight > 1.0e-5f) {
        out.seasonalGroundFactor =
            clamp01(seasonalGroundSum / groundWeight);
    }
    if (climateField_ && climateField_->valid()) {
        ClimateSample cs;
        if (climateField_->sample(x, z, query, cs) && cs.valid)
            out.snowCoverage = clamp01(cs.snowCoverage);
    }
    return true;
}

bool EcosystemField::rebuildRegion(float minX, float minZ, float maxX,
                                   float maxZ) {
    if (!valid_ || !std::isfinite(minX) || !std::isfinite(minZ) ||
        !std::isfinite(maxX) || !std::isfinite(maxZ))
        return false;
    if (maxX < minX) std::swap(minX, maxX);
    if (maxZ < minZ) std::swap(minZ, maxZ);
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    minX = std::max(minX, mn.x);
    minZ = std::max(minZ, mn.z);
    maxX = std::min(maxX, mx.x);
    maxZ = std::min(maxZ, mx.z);
    if (!(maxX >= minX) || !(maxZ >= minZ)) return false;
    int c0 = static_cast<int>(std::floor((minX - mn.x) / step_));
    int c1 = static_cast<int>(std::floor((maxX - mn.x) / step_));
    int r0 = static_cast<int>(std::floor((minZ - mn.z) / step_));
    int r1 = static_cast<int>(std::floor((maxZ - mn.z) / step_));
    c0 = std::clamp(c0, 0, cols_ - 1);
    c1 = std::clamp(c1, 0, cols_ - 1);
    r0 = std::clamp(r0, 0, rows_ - 1);
    r1 = std::clamp(r1, 0, rows_ - 1);
    std::vector<float> canopy, light, crowd, root, neighborCrowd, neighborRoot;
    computeAggregateArrays(speciesDensity_, canopy, light, crowd, root,
                           neighborCrowd, neighborRoot);
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const std::size_t cell = cellIndex(col, row);
            finalizeCell(cell, canopy[cell], light[cell], crowd[cell],
                         neighborCrowd[cell], neighborRoot[cell]);
        }
    }
    computeFinalSummaries();
    return true;
}

bool EcosystemField::cellCoords(float x, float z, int& col, int& row,
                                float& tx, float& tz) const {
    const glm::vec3 mn = bounds_.getMin();
    const float gx = (x - mn.x) / step_;
    const float gz = (z - mn.z) / step_;
    if (!std::isfinite(gx) || !std::isfinite(gz) || cols_ < 2 || rows_ < 2)
        return false;
    const float clampedX = std::clamp(gx, 0.0f,
                                      static_cast<float>(cols_ - 1));
    const float clampedZ = std::clamp(gz, 0.0f,
                                      static_cast<float>(rows_ - 1));
    col = std::min(cols_ - 2, static_cast<int>(std::floor(clampedX)));
    row = std::min(rows_ - 2, static_cast<int>(std::floor(clampedZ)));
    tx = clamp01(clampedX - static_cast<float>(col));
    tz = clamp01(clampedZ - static_cast<float>(row));
    return true;
}

float EcosystemField::bilinearArray(const std::vector<float>& values,
                                     std::size_t offset, int col, int row,
                                     float tx, float tz) const {
    const std::size_t n = cellCount();
    if (offset + n > values.size()) return 0.0f;
    const std::size_t c00 = static_cast<std::size_t>(offset) + cellIndex(col, row);
    const std::size_t c10 = static_cast<std::size_t>(offset) +
        cellIndex(std::min(col + 1, cols_ - 1), row);
    const std::size_t c01 = static_cast<std::size_t>(offset) +
        cellIndex(col, std::min(row + 1, rows_ - 1));
    const std::size_t c11 = static_cast<std::size_t>(offset) +
        cellIndex(std::min(col + 1, cols_ - 1), std::min(row + 1, rows_ - 1));
    const float top = mixValue(values[c00], values[c10], tx);
    const float bottom = mixValue(values[c01], values[c11], tx);
    return mixValue(top, bottom, tz);
}

float EcosystemField::sampleField(const std::vector<float>& values, float x,
                                  float z, float fallback) const {
    if (values.size() != cellCount() || !valid_) return fallback;
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return fallback;
    const std::size_t c00 = cellIndex(col, row);
    const std::size_t c10 = cellIndex(std::min(col + 1, cols_ - 1), row);
    const std::size_t c01 = cellIndex(col, std::min(row + 1, rows_ - 1));
    const std::size_t c11 = cellIndex(std::min(col + 1, cols_ - 1),
                                      std::min(row + 1, rows_ - 1));
    const float top = mixValue(values[c00], values[c10], tx);
    const float bottom = mixValue(values[c01], values[c11], tx);
    return mixValue(top, bottom, tz);
}

EcosystemField::CellEnvironment EcosystemField::interpolateEnvironment(
    float x, float z) const {
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!valid_ || !cellCoords(x, z, col, row, tx, tz))
        return CellEnvironment{};
    const int c1 = std::min(col + 1, cols_ - 1);
    const int r1 = std::min(row + 1, rows_ - 1);
    const CellEnvironment& a = cells_[cellIndex(col, row)];
    const CellEnvironment& b = cells_[cellIndex(c1, row)];
    const CellEnvironment& c = cells_[cellIndex(col, r1)];
    const CellEnvironment& d = cells_[cellIndex(c1, r1)];
    auto mix4 = [&](auto getter) {
        const float top = mixValue(getter(a), getter(b), tx);
        const float bottom = mixValue(getter(c), getter(d), tx);
        return mixValue(top, bottom, tz);
    };
    CellEnvironment out;
    out.elevation = mix4([](const CellEnvironment& e) { return e.elevation; });
    out.heightAboveWater =
        mix4([](const CellEnvironment& e) { return e.heightAboveWater; });
    out.slope = mix4([](const CellEnvironment& e) { return e.slope; });
    out.aspectRadians =
        mix4([](const CellEnvironment& e) { return e.aspectRadians; });
    out.temperatureC =
        mix4([](const CellEnvironment& e) { return e.temperatureC; });
    out.precipitationMm =
        mix4([](const CellEnvironment& e) { return e.precipitationMm; });
    out.moisture = mix4([](const CellEnvironment& e) { return e.moisture; });
    out.windExposure =
        mix4([](const CellEnvironment& e) { return e.windExposure; });
    out.solarExposure =
        mix4([](const CellEnvironment& e) { return e.solarExposure; });
    out.waterProximity =
        mix4([](const CellEnvironment& e) { return e.waterProximity; });
    out.wetland = mix4([](const CellEnvironment& e) { return e.wetland; });
    out.flood = mix4([](const CellEnvironment& e) { return e.flood; });
    out.channelExposure =
        mix4([](const CellEnvironment& e) { return e.channelExposure; });
    out.rockExposure =
        mix4([](const CellEnvironment& e) { return e.rockExposure; });
    out.rockHardness =
        mix4([](const CellEnvironment& e) { return e.rockHardness; });
    out.soilDepth = mix4([](const CellEnvironment& e) { return e.soilDepth; });
    out.baseSoilFertility =
        mix4([](const CellEnvironment& e) { return e.baseSoilFertility; });
    out.snowCoverage =
        mix4([](const CellEnvironment& e) { return e.snowCoverage; });
    out.seasonalClimateFactor =
        mix4([](const CellEnvironment& e) { return e.seasonalClimateFactor; });
    out.geologicalClass = a.geologicalClass;
    out.soilClass = a.soilClass;
    out.formationClass = a.formationClass;
    out.climateAvailable = a.climateAvailable;
    out.hydrologyAvailable = a.hydrologyAvailable;
    out.waterBody = a.waterBody;
    return out;
}

float EcosystemField::speciesSeasonalSuitability(
    const CellEnvironment& env, const EcosystemSpeciesProfile& profile,
    const ClimateQueryState* query) const {
    if (!query) return 1.0f;
    const float seasonPosition = wrapSeason(query->seasonPosition);
    const float seasonOffset =
        std::sin((seasonPosition / 4.0f) * 2.0f * kPi - kPi * 0.5f);
    const float temperature =
        env.temperatureC + query->temperatureOffsetC +
        6.0f * seasonOffset * clamp01(config_.seasonalResponse);
    const float precipitation =
        env.precipitationMm * std::max(query->precipitationIntensity, 0.05f);
    const float moisture = clamp01(
        env.moisture * (0.85f + 0.15f * std::cos(
                            seasonPosition * kPi * 0.5f)));
    const float snow = clamp01(
        env.snowCoverage + (temperature < 0.0f ? 0.20f : 0.0f));
    const float baseNiche = baseSuitability_.empty()
        ? evaluateNiche(env, profile, 1.0f, false, env.moisture,
                        env.temperatureC, env.precipitationMm,
                        env.snowCoverage)
        : evaluateNiche(env, profile, 1.0f, false, env.moisture,
                        env.temperatureC, env.precipitationMm,
                        env.snowCoverage);
    const float newNiche = evaluateNiche(env, profile, 1.0f, false, moisture,
                                         temperature, precipitation, snow);
    if (baseNiche > 1.0e-4f)
        return clamp01(std::clamp(newNiche / baseNiche, 0.05f, 1.5f));
    return newNiche > 1.0e-4f ? 1.0f : 0.0f;
}

glm::vec3 EcosystemField::speciesSeasonalTint(
    const EcosystemSpeciesProfile& profile, float seasonPosition,
    float seasonalResponse) const {
    return seasonTintForProfile(profile, seasonPosition, seasonalResponse);
}

std::array<float, kEcosystemBiomeCount> EcosystemField::biomeCoverage() const {
    return biomeCoverage_;
}

std::size_t EcosystemField::memoryBytes() const {
    std::size_t bytes = sizeof(*this);
    bytes += cells_.capacity() * sizeof(CellEnvironment);
    bytes += baseSuitability_.capacity() * sizeof(float);
    bytes += speciesDensity_.capacity() * sizeof(float);
    const std::vector<float>* arrays[] = {
        &canopyCoverage_, &canopyHeight_, &understoryLight_,
        &competitionPressure_, &soilMoistureEffective_, &soilFertilityEffective_,
        &successionProgress_, &disturbanceHistory_, &disturbanceAge_,
        &recoveryFactor_, &leafLitter_, &deadwood_, &moss_, &fern_,
        &shrubCoverage_, &grassCoverage_, &groundCoverage_, &exposedSoil_,
        &rockCoverage_, &clearingFraction_, &rootCohesion_, &runoffReduction_,
        &organicSoil_, &canopyShade_, &soilMoistureRetention_,
        &erosionResistance_, &seasonalFactor_, &seasonalGroundFactor_,
        &droughtStress_, &deciduousLeafLoss_, &structuralCoverage_,
        &biomeWeights_};
    for (const std::vector<float>* array : arrays)
        bytes += array->capacity() * sizeof(float);
    bytes += seasonalTint_.capacity() * sizeof(glm::vec3);
    for (const EcosystemSpeciesProfile& profile : profiles_)
        bytes += profile.id.capacity() + profile.displayName.capacity();
    return bytes;
}
