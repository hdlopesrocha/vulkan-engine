#include "src/world/environment/EnvironmentalField.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

#include "src/core/math/Perlin2D.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/climate/ClimateField.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kCurvatureClamp = 10.0f;
constexpr float kDegToRad = kPi / 180.0f;
// Bound linear probing so a full cache table cannot turn every unique miss
// into a full-capacity scan (cache results are always recomputable).
constexpr std::size_t kMaxCacheProbe = 64u;

inline float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0)) return value >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint64_t hashPositionBits(float x, float z) {
    const std::uint64_t xb = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(x));
    const std::uint64_t zb = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(z));
    return mix64(xb | (zb << 32));
}

bool finiteFloat(float value) {
    return std::isfinite(value);
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct StrataSample {
    std::uint8_t lithologyId = 0u;
    float hardness = 0.5f;
};

StrataSample sampleStrata(float x, float elevation, float z,
                          const glm::vec3& beddingNormal,
                          const EnvironmentFieldConfig& config) {
    const double normalDot =
        static_cast<double>(x) * beddingNormal.x +
        static_cast<double>(elevation) * beddingNormal.y +
        static_cast<double>(z) * beddingNormal.z;
    double coordinate = normalDot / static_cast<double>(config.strataThicknessMeters);
    std::int64_t layer = 0;
    if (std::isfinite(coordinate) &&
        coordinate > -9.0e15 && coordinate < 9.0e15) {
        layer = static_cast<std::int64_t>(std::floor(coordinate));
    }
    const std::uint64_t seedBits = static_cast<std::uint64_t>(config.seed);
    const std::uint64_t hash = mix64(
        static_cast<std::uint64_t>(layer) ^
        (seedBits * 0x9e3779b97f4a7c15ull) ^ 0x535452415441ull);
    StrataSample sample;
    sample.lithologyId = static_cast<std::uint8_t>(hash & 7u);
    const float unit = static_cast<float>((hash >> 8) & 0xffffffu) /
                       static_cast<float>(0x01000000u);
    sample.hardness = std::clamp(0.25f + 0.70f * unit, 0.25f, 0.95f);
    return sample;
}

float seededNoise(float x, float z, std::uint32_t seed, float inverseWavelength,
                  std::uint32_t channel) {
    const float seedX = static_cast<float>(seed & 0xffffu) * 0.0137f +
                        static_cast<float>(channel) * 73.19f;
    const float seedZ = static_cast<float>((seed >> 16) & 0xffffu) * 0.0113f -
                        static_cast<float>(channel) * 41.73f;
    return Perlin2D::sample(glm::vec2(x * inverseWavelength + seedX,
                                      z * inverseWavelength + seedZ));
}

} // namespace

EnvironmentalField::EnvironmentalField() {
    boundsValid_ = false;
    valid_ = false;
    config_.sanitize();
}

EnvironmentalField::EnvironmentalField(
    std::shared_ptr<const HeightFunction> heightFunction,
    const BoundingBox& bounds,
    const EnvironmentFieldConfig& config,
    float waterLevelMeters,
    std::shared_ptr<const GeologicalFormation> geologicalFormation,
    const GeologicalExposureProvider* geologicalExposureProvider,
    const HydrologicalLandscapeProvider* hydrologicalLandscapeProvider)
    : heightFunction_(std::move(heightFunction)),
      exposureProvider_(geologicalExposureProvider),
      landscapeProvider_(hydrologicalLandscapeProvider),
      bounds_(bounds),
      config_(config),
      waterLevelMeters_(finiteFloat(waterLevelMeters) ? waterLevelMeters : 0.0f) {
    config_.sanitize();
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    boundsValid_ = finiteVec3(mn) && finiteVec3(mx) &&
                   mx.x >= mn.x && mx.y >= mn.y && mx.z >= mn.z;
    valid_ = heightFunction_ != nullptr && boundsValid_;

    if (valid_ && config_.formation.enabled) {
        if (geologicalFormation && geologicalFormation->valid() &&
            geologicalFormation->config().enabled) {
            formation_ = std::move(geologicalFormation);
        } else {
            formation_ = std::make_shared<GeologicalFormation>(
                config_, bounds_, config_.sampleStepMeters);
        }
    }

    const float dip = config_.beddingDipDegrees * kDegToRad;
    const float azimuth = config_.beddingAzimuthDegrees * kDegToRad;
    const float sinDip = std::sin(dip);
    const float cosDip = std::cos(dip);
    beddingNormal_ = glm::normalize(glm::vec3(
        sinDip * std::cos(azimuth), cosDip, sinDip * std::sin(azimuth)));
    if (!finiteVec3(beddingNormal_))
        beddingNormal_ = glm::vec3(0.0f, 1.0f, 0.0f);

    if (config_.cacheCapacity > 0u)
        cache_.resize(static_cast<std::size_t>(config_.cacheCapacity));
}

void EnvironmentalField::attachGeologicalExposureProvider(
    const GeologicalExposureProvider* provider) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    exposureProvider_ = provider;
    for (CacheEntry& entry : cache_) {
        entry.state = 0u;
        entry.sample = EnvironmentFieldSample{};
    }
    cacheCount_ = 0u;
    cacheHits_ = 0u;
    cacheMisses_ = 0u;
}

void EnvironmentalField::attachHydrologicalLandscapeProvider(
    const HydrologicalLandscapeProvider* provider) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    landscapeProvider_ = provider;
    for (CacheEntry& entry : cache_) {
        entry.state = 0u;
        entry.sample = EnvironmentFieldSample{};
    }
    cacheCount_ = 0u;
    cacheHits_ = 0u;
    cacheMisses_ = 0u;
}

void EnvironmentalField::attachHydrologyField(
    std::shared_ptr<const HydrologyField> field) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    hydrology_ = std::move(field);
    for (CacheEntry& entry : cache_) {
        entry.state = 0u;
        entry.sample = EnvironmentFieldSample{};
    }
    cacheCount_ = 0u;
    cacheHits_ = 0u;
    cacheMisses_ = 0u;
}

void EnvironmentalField::attachClimateField(
    std::shared_ptr<const ClimateField> field) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    climate_ = std::move(field);
    for (CacheEntry& entry : cache_) {
        entry.state = 0u;
        entry.sample = EnvironmentFieldSample{};
    }
    cacheCount_ = 0u;
    cacheHits_ = 0u;
    cacheMisses_ = 0u;
}

bool EnvironmentalField::sample(float x, float z,
                                EnvironmentFieldSample& out) const {
    return sample(x, z, EnvironmentProperty::All, out);
}

bool EnvironmentalField::sample(float x, float z,
                                EnvironmentProperty properties,
                                EnvironmentFieldSample& out) const {
    out = EnvironmentFieldSample{};
    if (!valid_ || !finiteFloat(x) || !finiteFloat(z)) return false;
    const EnvironmentProperty implemented = properties & EnvironmentProperty::All;
    const std::uint32_t mask = static_cast<std::uint32_t>(implemented);
    if (mask == 0u) {
        out.properties = EnvironmentProperty::None;
        return true;
    }

    if (!cache_.empty()) {
        if (findCached(x, z, mask, out)) return true;
    }

    EnvironmentFieldSample computed;
    if (!sampleUncached(x, z, mask, computed)) return false;
    if (!finiteVec3(computed.normal) ||
        !finiteVec3(computed.geologicalFormation.geologicalOrientation))
        return false;
    if (!finiteFloat(computed.elevationMeters) ||
        !finiteFloat(computed.slope) ||
        !finiteFloat(computed.curvaturePerMeter) ||
        !finiteFloat(computed.ridgeScore) ||
        !finiteFloat(computed.valleyScore) ||
        !finiteFloat(computed.rockExposure) ||
        !finiteFloat(computed.rockHardness) ||
        !finiteFloat(computed.soilDepthMeters) ||
        !finiteFloat(computed.moisture) ||
        !finiteFloat(computed.aspectRadians) ||
        !finiteFloat(computed.geologicalFormation.formationInfluence) ||
        !finiteFloat(computed.geologicalFormation.regionalInfluence) ||
        !finiteFloat(computed.geologicalFormation.ridgeInfluence) ||
        !finiteFloat(computed.geologicalFormation.valleyInfluence) ||
        !finiteFloat(computed.geologicalFormation.erosionInfluence) ||
        !finiteFloat(computed.hydrology.elevationMeters) ||
        !finiteFloat(computed.hydrology.slope) ||
        !finiteFloat(computed.hydrology.flowAccumulation) ||
        !finiteFloat(computed.hydrology.channelInitiationPotential) ||
        !finiteFloat(computed.hydrology.riverWidthMeters) ||
        !finiteFloat(computed.hydrology.relativeFlowStrength) ||
        !finiteFloat(computed.hydrology.runoffPotential) ||
        !finiteFloat(computed.hydrology.waterDistanceMeters) ||
        !finiteFloat(computed.hydrology.waterProximity) ||
        !finiteFloat(computed.hydrology.hydrologyMoisture) ||
        !finiteFloat(computed.hydrology.wetlandSuitability) ||
        !finiteFloat(computed.hydrology.floodSusceptibility) ||
        !finiteFloat(computed.hydrology.drainageDensity) ||
        !finiteFloat(computed.hydrology.erosionPotential) ||
        !finiteFloat(computed.hydrology.sedimentPotential) ||
        !finiteVec3(computed.climate.normal) ||
        !finiteFloat(computed.climate.elevationMeters) ||
        !finiteFloat(computed.climate.slope) ||
        !finiteFloat(computed.climate.meanTemperatureC) ||
        !finiteFloat(computed.climate.seasonalTemperatureOffsetC) ||
        !finiteFloat(computed.climate.temperatureC) ||
        !finiteFloat(computed.climate.precipitationMmPerYear) ||
        !finiteFloat(computed.climate.precipitationMmPerHour) ||
        !finiteFloat(computed.climate.precipitationRelative) ||
        !finiteFloat(computed.climate.orographicFactor) ||
        !finiteFloat(computed.climate.windwardFactor) ||
        !finiteFloat(computed.climate.rainShadow) ||
        !finiteFloat(computed.climate.relativeHumidity) ||
        !finiteFloat(computed.climate.moistureAvailability) ||
        !finiteFloat(computed.climate.soilMoisture) ||
        !finiteFloat(computed.climate.surfaceWetness) ||
        !finiteFloat(computed.climate.cloudCoverage) ||
        !finiteFloat(computed.climate.windDirectionDeg) ||
        !std::isfinite(computed.climate.windDirectionXZ.x) ||
        !std::isfinite(computed.climate.windDirectionXZ.y) ||
        !finiteFloat(computed.climate.windSpeedMps) ||
        !finiteFloat(computed.climate.windGustMps) ||
        !finiteFloat(computed.climate.windExposure) ||
        !finiteFloat(computed.climate.solarExposure) ||
        !finiteFloat(computed.climate.snowProbability) ||
        !finiteFloat(computed.climate.snowlineElevationMeters) ||
        !finiteFloat(computed.climate.snowAccumulationMeters) ||
        !finiteFloat(computed.climate.snowCoverage) ||
        !finiteFloat(computed.climate.snowMeltRate) ||
        !finiteFloat(computed.climate.freezingFraction) ||
        !finiteFloat(computed.climate.rainfallRunoff) ||
        !finiteFloat(computed.climate.snowmeltRunoff) ||
        !finiteFloat(computed.climate.seasonalVegetationFactor)) {
        return false;
    }
    computed.properties = implemented;
    out = computed;
    if (!cache_.empty()) storeCached(x, z, mask, computed);
    return true;
}

bool EnvironmentalField::sampleUncached(float x, float z, std::uint32_t mask,
                                        EnvironmentFieldSample& out) const {
    const EnvironmentProperty properties =
        static_cast<EnvironmentProperty>(mask);
    const bool needElevation =
        hasEnvironmentProperty(properties, EnvironmentProperty::Elevation);
    const bool needSlope =
        hasEnvironmentProperty(properties, EnvironmentProperty::Slope);
    const bool needOrientation =
        hasEnvironmentProperty(properties, EnvironmentProperty::Orientation);
    const bool needCurvature =
        hasEnvironmentProperty(properties, EnvironmentProperty::Curvature);
    const bool needRidgeValley =
        hasEnvironmentProperty(properties, EnvironmentProperty::RidgeValley);
    const bool needGeology =
        hasEnvironmentProperty(properties, EnvironmentProperty::GeologicalClass);
    const bool needRockExposure =
        hasEnvironmentProperty(properties, EnvironmentProperty::RockExposure);
    const bool needLithology =
        hasEnvironmentProperty(properties, EnvironmentProperty::Lithology);
    const bool needHardness =
        hasEnvironmentProperty(properties, EnvironmentProperty::RockHardness);
    const bool needSoilClass =
        hasEnvironmentProperty(properties, EnvironmentProperty::SoilClass);
    const bool needSoilDepth =
        hasEnvironmentProperty(properties, EnvironmentProperty::SoilDepth);
    const bool needMoisture =
        hasEnvironmentProperty(properties, EnvironmentProperty::Moisture);
    const bool needFormationClass =
        hasEnvironmentProperty(properties, EnvironmentProperty::FormationClass);
    const bool needFormationStructure =
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::FormationStructure);
    const bool needGeologicalLayer =
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::GeologicalLayer);
    const bool needGeologicalOrientation =
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::GeologicalOrientation);
    const bool needRefinementLevel =
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::RefinementLevel);
    const bool needFormation = needFormationClass || needFormationStructure ||
        needGeologicalLayer || needGeologicalOrientation || needRefinementLevel;
    const bool needHydrology =
        hasEnvironmentProperty(properties, EnvironmentProperty::FlowDirection) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::FlowAccumulation) ||
        hasEnvironmentProperty(properties, EnvironmentProperty::Watershed) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::ChannelPotential) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::WaterProximity) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::HydrologyMoisture) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::FloodWetland) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::ErosionPotential);

    const bool needClimate =
        hasEnvironmentProperty(properties, EnvironmentProperty::Temperature) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::Precipitation) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::ClimateMoisture) ||
        hasEnvironmentProperty(properties, EnvironmentProperty::Wind) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::SolarExposure) ||
        hasEnvironmentProperty(properties, EnvironmentProperty::Snow) ||
        hasEnvironmentProperty(properties,
                               EnvironmentProperty::RainShadow);

    const bool needDerivedGeometry = needSlope || needOrientation ||
        needCurvature || needRidgeValley || needGeology || needRockExposure ||
        needSoilClass || needSoilDepth || needMoisture;
    const bool needCurvatureInternal = needCurvature || needRidgeValley ||
        needGeology || needRockExposure || needSoilClass || needSoilDepth ||
        needMoisture;
    const bool needHardnessInternal = needHardness || needGeology ||
        needRockExposure || needSoilClass || needSoilDepth || needMoisture;
    const bool needSoilInternal = needGeology || needRockExposure ||
        needSoilClass || needSoilDepth || needMoisture;
    const bool needGeologyInternal =
        needGeology || needRockExposure || needSoilClass;

    const float step = config_.sampleStepMeters;
    const float h0 = heightFunction_->getHeightAt(x, z);
    if (!finiteFloat(h0)) return false;
    if (needElevation) out.elevationMeters = h0;

    float hardness = 0.5f;
    if (needLithology || needHardnessInternal) {
        const StrataSample strata = sampleStrata(
            x, h0, z, beddingNormal_, config_);
        if (needLithology) out.lithologyId = strata.lithologyId;
        hardness = strata.hardness;
        if (needHardness) out.rockHardness = hardness;
    }

    GeologicalFormationSample formationSample;
    if (needFormation) {
        if (formation_ && config_.formation.enabled)
            formationSample = formation_->sample(x, z, h0);
        if (needFormationClass)
            out.geologicalFormation.formation = formationSample.formation;
        if (needFormationStructure) {
            out.geologicalFormation.formationInfluence =
                formationSample.formationInfluence;
            out.geologicalFormation.regionalInfluence =
                formationSample.regionalInfluence;
            out.geologicalFormation.ridgeInfluence =
                formationSample.ridgeInfluence;
            out.geologicalFormation.valleyInfluence =
                formationSample.valleyInfluence;
            out.geologicalFormation.erosionInfluence =
                formationSample.erosionInfluence;
        }
        if (needGeologicalLayer)
            out.geologicalFormation.geologicalLayerId =
                formationSample.geologicalLayerId;
        if (needGeologicalOrientation)
            out.geologicalFormation.geologicalOrientation =
                formationSample.geologicalOrientation;
        if (needRefinementLevel)
            out.geologicalFormation.refinementBand =
                formationSample.refinementBand;
    }

    float gradientX = 0.0f;
    float gradientZ = 0.0f;
    float normalY = 1.0f;
    float slope = 0.0f;
    float curvature = 0.0f;
    float ridgeScore = 0.0f;
    float valleyScore = 0.0f;

    if (needDerivedGeometry) {
        const float hxp = heightFunction_->getHeightAt(x + step, z);
        const float hxm = heightFunction_->getHeightAt(x - step, z);
        const float hzp = heightFunction_->getHeightAt(x, z + step);
        const float hzm = heightFunction_->getHeightAt(x, z - step);
        if (!finiteFloat(hxp) || !finiteFloat(hxm) ||
            !finiteFloat(hzp) || !finiteFloat(hzm)) {
            return false;
        }
        gradientX = (hxp - hxm) / (2.0f * step);
        gradientZ = (hzp - hzm) / (2.0f * step);
        if (!finiteFloat(gradientX) || !finiteFloat(gradientZ)) return false;
        const float gradSq = gradientX * gradientX + gradientZ * gradientZ;
        const float denom = std::sqrt(1.0f + gradSq);
        slope = std::sqrt(gradSq);
        normalY = 1.0f / denom;

        if (needCurvatureInternal) {
            const float hpp = heightFunction_->getHeightAt(x + step, z + step);
            const float hpm = heightFunction_->getHeightAt(x + step, z - step);
            const float hmp = heightFunction_->getHeightAt(x - step, z + step);
            const float hmm = heightFunction_->getHeightAt(x - step, z - step);
            if (!finiteFloat(hpp) || !finiteFloat(hpm) ||
                !finiteFloat(hmp) || !finiteFloat(hmm)) {
                return false;
            }
            const float invStepSq = 1.0f / (step * step);
            const float hxx = (hxp - 2.0f * h0 + hxm) * invStepSq;
            const float hzz = (hzp - 2.0f * h0 + hzm) * invStepSq;
            const float hxz = (hpp - hpm - hmp + hmm) * (0.25f * invStepSq);
            const float curvatureDenom =
                2.0f * std::pow(1.0f + gradSq, 1.5f);
            if (!finiteFloat(curvatureDenom) || !(curvatureDenom > 1.0e-12f))
                return false;
            curvature = ((1.0f + gradientZ * gradientZ) * hxx -
                         2.0f * gradientX * gradientZ * hxz +
                         (1.0f + gradientX * gradientX) * hzz) /
                        curvatureDenom;
            if (!finiteFloat(curvature)) return false;
            curvature = std::clamp(curvature, -kCurvatureClamp, kCurvatureClamp);
            const float reference = config_.curvatureReferencePerMeter;
            ridgeScore = clamp01(-curvature / reference);
            valleyScore = clamp01(curvature / reference);
        }
    }

    if (needSlope) out.slope = slope;
    if (needOrientation) {
        out.normal = glm::normalize(glm::vec3(-gradientX, 1.0f, -gradientZ));
        if (slope > 1.0e-6f) {
            float aspect = std::atan2(-gradientZ, -gradientX);
            if (aspect < 0.0f) aspect += 2.0f * kPi;
            out.aspectRadians = aspect;
        } else {
            out.aspectRadians = 0.0f;
        }
    }
    if (needCurvature) out.curvaturePerMeter = curvature;
    if (needRidgeValley) {
        out.ridgeScore = ridgeScore;
        out.valleyScore = valleyScore;
    }

    // Internal values used by geology/soil/moisture classification.
    float soilDepth = 0.0f;
    if (needSoilInternal) {
        const float flatness =
            smoothstep(config_.soilNormalY, 0.992f, normalY);
        const float valleyRetention = 0.55f + 0.45f * valleyScore;
        const float weathering = 0.55f + 0.45f * (1.0f - hardness);
        const float soilNoise =
            clamp01(0.5f + 0.5f * seededNoise(
                x, z, config_.seed, 1.0f / 180.0f, 1u));
        const float variation = 0.85f + 0.30f * soilNoise;
        soilDepth = std::clamp(
            config_.maxSoilDepthMeters * flatness * valleyRetention *
                weathering * variation,
            0.0f, config_.maxSoilDepthMeters);
        if (needSoilDepth) out.soilDepthMeters = soilDepth;
    }

    GeologicalClass geoClass = GeologicalClass::Unknown;
    if (needGeologyInternal) {
        const float relativeHeight = h0 - waterLevelMeters_;
        if (normalY < config_.exposedRockNormalY) {
            geoClass = GeologicalClass::ExposedRock;
        } else if (normalY < config_.soilNormalY) {
            geoClass = GeologicalClass::Sedimentary;
        } else if (relativeHeight <= config_.alluvialBandMeters &&
                   valleyScore >= 0.15f) {
            geoClass = GeologicalClass::AlluvialDeposit;
        } else if (relativeHeight <= config_.gravelBandMeters &&
                   (ridgeScore >= 0.20f || normalY < 0.985f)) {
            geoClass = GeologicalClass::Gravel;
        } else if (relativeHeight <= config_.sandBandMeters) {
            geoClass = GeologicalClass::Sand;
        } else if (relativeHeight <= config_.alluvialBandMeters &&
                   slope <= 0.05f) {
            geoClass = GeologicalClass::AlluvialDeposit;
        } else if (soilDepth <= 0.18f ||
                   (hardness > 0.82f && soilDepth < 0.35f)) {
            geoClass = GeologicalClass::Sedimentary;
        } else {
            geoClass = GeologicalClass::Soil;
        }
        if (needGeology) out.geologicalClass = geoClass;
    }

    if (needSoilClass) {
        SoilClass soilClass = SoilClass::Bedrock;
        if (geoClass == GeologicalClass::AlluvialDeposit) {
            soilClass = SoilClass::Alluvial;
        } else if (geoClass == GeologicalClass::Sand) {
            soilClass = SoilClass::Sandy;
        } else if (geoClass == GeologicalClass::Gravel) {
            soilClass = SoilClass::Gravelly;
        } else if (geoClass == GeologicalClass::Soil) {
            soilClass = soilDepth < 0.25f * config_.maxSoilDepthMeters
                            ? SoilClass::ThinSoil
                            : SoilClass::Loam;
        } else {
            soilClass = SoilClass::Bedrock;
        }
        out.soilClass = soilClass;
    }

    if (needRockExposure) {
        const float slopeExposure = 1.0f -
            smoothstep(config_.exposedRockNormalY, config_.soilNormalY, normalY);
        const float soilCoverage = config_.maxSoilDepthMeters > 0.0f
            ? clamp01(soilDepth / config_.maxSoilDepthMeters)
            : 0.0f;
        const float ridgeExposure =
            0.35f * clamp01(ridgeScore) * (1.0f - soilCoverage);
        const float classExposure =
            geoClass == GeologicalClass::Sedimentary ? 0.20f
            : (geoClass == GeologicalClass::ExposedRock ? 0.25f : 0.0f);
        out.rockExposure = clamp01(
            slopeExposure + ridgeExposure + classExposure);
    }

    if (needMoisture) {
        const float relativeHeight = h0 - waterLevelMeters_;
        const float waterProximity = relativeHeight <= 0.0f
            ? 1.0f
            : std::exp(-relativeHeight /
                       std::max(config_.alluvialBandMeters * 3.0f, 1.0f));
        const float soilCoverage = config_.maxSoilDepthMeters > 0.0f
            ? clamp01(soilDepth / config_.maxSoilDepthMeters)
            : 0.0f;
        const float slopeDry = slope / (1.0f + slope);
        const float moistureNoise =
            clamp01(0.5f + 0.5f * seededNoise(
                x, z, config_.seed, 1.0f / 140.0f, 2u));
        out.moisture = clamp01(
            0.18f + 0.35f * waterProximity + 0.18f * valleyScore +
            0.17f * soilCoverage - 0.22f * slopeDry + 0.08f * moistureNoise);
    }

    if (exposureProvider_ != nullptr) {
        GeologicalExposureSample exposure;
        if (exposureProvider_->sampleGeologicalExposure(x, z, h0, exposure) &&
            exposure.valid) {
            if (needGeologyInternal) {
                geoClass = exposure.geologicalClass;
                if (needGeology) out.geologicalClass = geoClass;
                hardness = clamp01(exposure.rockHardness);
                if (needHardness) out.rockHardness = hardness;
                if (needLithology)
                    out.lithologyId = exposure.geologicalLayerId;
                soilDepth = std::max(0.0f, exposure.soilDepthMeters);
                if (needSoilDepth) out.soilDepthMeters = soilDepth;
                if (needSoilClass) out.soilClass = exposure.soilClass;
                if (needRockExposure)
                    out.rockExposure = clamp01(exposure.rockExposure);
                if (needGeologicalLayer)
                    out.geologicalFormation.geologicalLayerId =
                        exposure.geologicalLayerId;
            } else {
                if (needHardness) out.rockHardness = clamp01(exposure.rockHardness);
                if (needSoilDepth)
                    out.soilDepthMeters =
                        std::max(0.0f, exposure.soilDepthMeters);
                if (needSoilClass) out.soilClass = exposure.soilClass;
                if (needRockExposure)
                    out.rockExposure = clamp01(exposure.rockExposure);
                if (needLithology)
                    out.lithologyId = exposure.geologicalLayerId;
                if (needGeologicalLayer)
                    out.geologicalFormation.geologicalLayerId =
                        exposure.geologicalLayerId;
            }
        }
    }

    if (needHydrology) {
        HydrologySample hydrologySample;
        if (hydrology_ && hydrology_->valid() &&
            hydrology_->sample(x, z, hydrologySample)) {
            out.hydrology = hydrologySample;
            out.hydrologyAvailable = true;
        }
    }

    HydrologicalLandscapeSample landscapeSample;
    const bool haveLandscape =
        landscapeProvider_ != nullptr &&
        landscapeProvider_->sampleHydrologicalLandscape(x, z, h0,
                                                         landscapeSample) &&
        landscapeSample.valid;
    if (haveLandscape) {
        const bool alluvial =
            landscapeSample.alluvialThicknessMeters > 0.08f ||
            landscapeSample.sedimentDepositionMeters > 0.12f ||
            landscapeSample.deltaThicknessMeters > 0.10f;
        if (alluvial) {
            geoClass = GeologicalClass::AlluvialDeposit;
            if (needGeology) out.geologicalClass = geoClass;
            soilDepth = std::max(
                soilDepth,
                std::min(config_.maxSoilDepthMeters,
                         0.22f +
                             0.45f * landscapeSample.alluvialThicknessMeters +
                             0.25f * landscapeSample.floodplainSoil));
            if (needSoilDepth) out.soilDepthMeters = soilDepth;
            if (needSoilClass) {
                out.soilClass =
                    (landscapeSample.wetland ||
                     landscapeSample.floodplainSoil > 0.55f)
                        ? SoilClass::Alluvial
                        : SoilClass::Loam;
            }
            if (needRockExposure) {
                out.rockExposure = clamp01(
                    out.rockExposure * 0.35f +
                    0.15f *
                        (1.0f -
                         clamp01(landscapeSample.alluvialThicknessMeters)));
            }
            if (needHardness) {
                out.rockHardness = clamp01(std::min(
                    hardness,
                    0.35f + 0.45f * landscapeSample.provenanceResistance));
            }
        } else if (landscapeSample.wetland || landscapeSample.floodplain) {
            soilDepth = std::max(
                soilDepth,
                std::min(config_.maxSoilDepthMeters,
                         0.55f + 0.45f * landscapeSample.floodplainSoil));
            if (needSoilDepth) out.soilDepthMeters = soilDepth;
            if (needSoilClass)
                out.soilClass = landscapeSample.wetland
                    ? SoilClass::Alluvial
                    : SoilClass::Loam;
        }
        if (needMoisture) {
            const float dynamicMoisture = clamp01(
                0.45f * landscapeSample.surfaceMoisture +
                0.22f * landscapeSample.floodExtent +
                0.20f * landscapeSample.saturatedSoil +
                0.13f * landscapeSample.wetlandSuitability);
            out.moisture = clamp01(std::max(out.moisture, dynamicMoisture));
        }
        if (needHydrology) {
            if (!out.hydrologyAvailable) out.hydrology = HydrologySample{};
            out.hydrologyAvailable = true;
            out.hydrology.elevationMeters = h0;
            out.hydrology.slope = slope;
            out.hydrology.hydrologyMoisture = std::max(
                out.hydrology.hydrologyMoisture,
                landscapeSample.surfaceMoisture);
            out.hydrology.wetlandSuitability = std::max(
                out.hydrology.wetlandSuitability,
                landscapeSample.wetlandSuitability);
            out.hydrology.floodSusceptibility = std::max(
                out.hydrology.floodSusceptibility,
                std::max(landscapeSample.floodExtent,
                         landscapeSample.floodFrequency * 0.8f));
            out.hydrology.waterProximity = std::max(
                out.hydrology.waterProximity,
                std::max(landscapeSample.channelProximity,
                         clamp01(1.0f -
                                 landscapeSample.groundwaterDepthMeters /
                                     20.0f)));
            if (out.hydrology.waterDistanceMeters <= 0.0f) {
                out.hydrology.waterDistanceMeters =
                    std::max(0.0f, landscapeSample.groundwaterDepthMeters);
            }
            out.hydrology.channelMember =
                out.hydrology.channelMember || landscapeSample.channel;
            out.hydrology.riverWidthMeters = std::max(
                out.hydrology.riverWidthMeters,
                landscapeSample.channelWidthMeters);
            out.hydrology.wetland =
                out.hydrology.wetland || landscapeSample.wetland;
            out.hydrology.lake =
                out.hydrology.lake ||
                landscapeSample.lakeDepthMeters > 0.05f;
            out.hydrology.waterBody =
                out.hydrology.waterBody || out.hydrology.lake;
            if (landscapeSample.wetland) {
                out.hydrology.wetnessClass = HydrologyWetnessClass::Wetland;
            } else if (landscapeSample.floodExtent > 0.25f) {
                out.hydrology.wetnessClass = HydrologyWetnessClass::FloodProne;
            } else if (landscapeSample.surfaceMoisture > 0.5f &&
                       out.hydrology.wetnessClass ==
                           HydrologyWetnessClass::Dry) {
                out.hydrology.wetnessClass =
                    HydrologyWetnessClass::MoistRiparian;
            }
        }
    }

    if (needClimate) {
        ClimateSample climateSample;
        if (climate_ && climate_->valid() &&
            climate_->sample(x, z, climateSample) && climateSample.valid) {
            out.climate = climateSample;
            out.climateAvailable = true;
        }
    }

    return true;
}

bool EnvironmentalField::findCached(float x, float z, std::uint32_t mask,
                                    EnvironmentFieldSample& out) const {
    if (cache_.empty()) return false;
    const std::uint64_t hash =
        hashPositionBits(x, z) ^ (static_cast<std::uint64_t>(mask) *
                                 0x9e3779b97f4a7c15ull);
    const std::size_t capacity = cache_.size();
    const std::size_t home =
        static_cast<std::size_t>(hash % static_cast<std::uint64_t>(capacity));
    const std::uint32_t xBits = std::bit_cast<std::uint32_t>(x);
    const std::uint32_t zBits = std::bit_cast<std::uint32_t>(z);
    std::lock_guard<std::mutex> lock(cacheMutex_);
    const std::size_t probeLimit = std::min(capacity, kMaxCacheProbe);
    for (std::size_t probe = 0; probe < probeLimit; ++probe) {
        const std::size_t index = (home + probe) % capacity;
        const CacheEntry& entry = cache_[index];
        if (entry.state == 0u) break;
        if (entry.state != 1u) continue;
        if (entry.mask == mask &&
            std::bit_cast<std::uint32_t>(entry.x) == xBits &&
            std::bit_cast<std::uint32_t>(entry.z) == zBits) {
            out = entry.sample;
            ++cacheHits_;
            return true;
        }
    }
    ++cacheMisses_;
    return false;
}

void EnvironmentalField::storeCached(float x, float z, std::uint32_t mask,
                                      const EnvironmentFieldSample& sample) const {
    if (cache_.empty()) return;
    const std::uint64_t hash =
        hashPositionBits(x, z) ^ (static_cast<std::uint64_t>(mask) *
                                 0x9e3779b97f4a7c15ull);
    const std::size_t capacity = cache_.size();
    const std::size_t home =
        static_cast<std::size_t>(hash % static_cast<std::uint64_t>(capacity));
    const std::uint32_t xBits = std::bit_cast<std::uint32_t>(x);
    const std::uint32_t zBits = std::bit_cast<std::uint32_t>(z);
    std::lock_guard<std::mutex> lock(cacheMutex_);
    std::size_t insertIndex = capacity;
    const std::size_t probeLimit = std::min(capacity, kMaxCacheProbe);
    for (std::size_t probe = 0; probe < probeLimit; ++probe) {
        const std::size_t index = (home + probe) % capacity;
        CacheEntry& entry = cache_[index];
        if (entry.state == 1u && entry.mask == mask &&
            std::bit_cast<std::uint32_t>(entry.x) == xBits &&
            std::bit_cast<std::uint32_t>(entry.z) == zBits) {
            entry.sample = sample;
            return;
        }
        if (entry.state == 2u && insertIndex == capacity) insertIndex = index;
        if (entry.state == 0u) {
            if (insertIndex == capacity) insertIndex = index;
            break;
        }
    }
    if (insertIndex == capacity) {
        // Table completely full: evict the home slot (still a valid cache,
        // just less efficient); results are unaffected because callers
        // recompute on the next miss.
        insertIndex = home;
    }
    CacheEntry& entry = cache_[insertIndex];
    if (entry.state != 1u) ++cacheCount_;
    entry.state = 1u;
    entry.x = x;
    entry.z = z;
    entry.mask = mask;
    entry.sample = sample;
}

void EnvironmentalField::clearCache() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    for (CacheEntry& entry : cache_) entry.state = 0u;
    cacheCount_ = 0;
    cacheHits_ = 0;
    cacheMisses_ = 0;
}

void EnvironmentalField::invalidateRegion(float minX, float minZ,
                                          float maxX, float maxZ) const {
    if (!finiteFloat(minX) || !finiteFloat(minZ) ||
        !finiteFloat(maxX) || !finiteFloat(maxZ)) {
        return;
    }
    if (minX > maxX) std::swap(minX, maxX);
    if (minZ > maxZ) std::swap(minZ, maxZ);
    std::lock_guard<std::mutex> lock(cacheMutex_);
    for (CacheEntry& entry : cache_) {
        if (entry.state != 1u) continue;
        if (entry.x >= minX && entry.x <= maxX &&
            entry.z >= minZ && entry.z <= maxZ) {
            entry.state = 2u;
            if (cacheCount_ > 0) --cacheCount_;
        }
    }
}

std::size_t EnvironmentalField::cacheEntryCount() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    return cacheCount_;
}

std::size_t EnvironmentalField::cacheCapacity() const {
    return config_.cacheCapacity;
}

std::uint64_t EnvironmentalField::cacheHits() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    return cacheHits_;
}

std::uint64_t EnvironmentalField::cacheMisses() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    return cacheMisses_;
}

std::size_t EnvironmentalField::memoryBytes() const {
    return sizeof(*this) + cache_.capacity() * sizeof(CacheEntry);
}
