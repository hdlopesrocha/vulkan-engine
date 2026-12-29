#include "src/world/botanical/BotanicalEnvironmentalField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

std::uint64_t splitMix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hash01(std::uint64_t x) {
    return static_cast<float>((splitMix(x) >> 40) & 0xffffffu) / 16777216.0f;
}

float valueNoise2(float x, float z, std::uint32_t seed) {
    const float fx = std::floor(x);
    const float fz = std::floor(z);
    const float tx = x - fx;
    const float tz = z - fz;
    const float ux = tx * tx * (3.0f - 2.0f * tx);
    const float uz = tz * tz * (3.0f - 2.0f * tz);
    auto h = [&](float ix, float iz) {
        const std::uint64_t key =
            static_cast<std::uint64_t>(static_cast<std::int32_t>(ix)) *
                0x9e3779b97f4a7c15ull ^
            static_cast<std::uint64_t>(static_cast<std::int32_t>(iz)) *
                0xbf58476d1ce4e5b9ull ^
            static_cast<std::uint64_t>(seed) * 131ull;
        return hash01(key);
    };
    const float a = h(fx, fz);
    const float b = h(fx + 1.0f, fz);
    const float c = h(fx, fz + 1.0f);
    const float d = h(fx + 1.0f, fz + 1.0f);
    return a + (b - a) * ux + (c - a) * uz + (a - b - c + d) * ux * uz;
}

float smoothStep(float edge0, float edge1, float x) {
    const float delta = edge1 - edge0;
    if (std::fabs(delta) < 1e-6f) return x < edge0 ? 0.0f : 1.0f;
    const float t = std::clamp((x - edge0) / delta, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

BotanicalSoilType soilTypeFromLegacy(SoilClass soil, float rockCoverage) {
    if (rockCoverage > 0.75f) return BotanicalSoilType::Rocky;
    switch (soil) {
    case SoilClass::Bedrock: return BotanicalSoilType::Rocky;
    case SoilClass::ThinSoil: return BotanicalSoilType::SandyLoam;
    case SoilClass::Sandy: return BotanicalSoilType::Sand;
    case SoilClass::Gravelly: return BotanicalSoilType::Rocky;
    case SoilClass::Alluvial: return BotanicalSoilType::SiltLoam;
    case SoilClass::Loam: return BotanicalSoilType::Loam;
    case SoilClass::Count: break;
    }
    return BotanicalSoilType::Loam;
}

void applySoilProperties(BotanicalEnvironmentalSample& e) {
    e.soilRetention = botanicalSoilRetention(e.soilType);
    e.soilDrainage = botanicalSoilDrainage(e.soilType);
    e.soilInfiltration = botanicalSoilInfiltration(e.soilType);
}

void finishDerived(BotanicalEnvironmentalSample& e) {
    e.humidity =
        std::clamp(e.humidity, 0.04f, 0.99f);
    e.soilMoisture = std::clamp(e.soilMoisture, 0.01f, 0.99f);
    e.surfaceWaterFraction =
        std::clamp(e.surfaceWaterFraction, 0.0f, 1.0f);
    e.waterProximity = std::clamp(e.waterProximity, 0.0f, 1.0f);
    e.flowAccumulation = std::clamp(e.flowAccumulation, 0.0f, 1.0f);
    e.rockCoverage = std::clamp(e.rockCoverage, 0.0f, 0.98f);
    e.soilFertility = std::clamp(e.soilFertility, 0.03f, 1.0f);
    const float tempFitness =
        std::clamp(1.0f - std::fabs(e.temperatureC - 17.0f) / 30.0f, 0.0f,
                   1.0f);
    const float waterStress = std::clamp(
        (0.34f - e.soilMoisture) / 0.30f + e.waterScarcityStress * 0.25f,
        0.0f, 1.0f);
    e.droughtStress = std::max(e.droughtStress, waterStress);
    e.vegetationSuitability = std::clamp(
        e.soilMoisture * (0.42f + 0.58f * e.soilFertility) *
            (1.0f - 0.78f * e.rockCoverage) * tempFitness *
            (0.55f + 0.45f * e.solarExposure) *
            (0.65f + 0.35f * e.soilDrainage) *
            (1.0f - 0.55f * e.surfaceWaterFraction) *
            (1.0f - 0.35f * e.droughtStress) *
            (1.0f - 0.25f * e.saturationStress),
        0.0f, 1.0f);
}

std::uint32_t combineHash(std::uint64_t a, std::uint64_t b) {
    return static_cast<std::uint32_t>(splitMix(a ^ (b * 0x9e3779b97f4a7c15ull)) &
                                      0x7fffffffu);
}

} // namespace

BotanicalEnvironmentalSample BotanicalEnvironmentalField::fromEnvironmentField(
    const EnvironmentFieldSample& s) {
    BotanicalEnvironmentalSample e;
    e.elevationMeters = s.elevationMeters;
    e.slope = s.slope;
    e.aspectRadians = s.aspectRadians;
    e.aspectDegrees = s.aspectRadians * 180.0f / kPi;
    const float horizontal = std::hypot(s.normal.x, s.normal.z);
    if (horizontal > 1e-4f) {
        e.drainageDirectionX = s.normal.x / horizontal;
        e.drainageDirectionZ = s.normal.z / horizontal;
    }
    e.rockCoverage = std::clamp(s.rockExposure, 0.0f, 0.98f);
    e.soilDepth = std::clamp(s.soilDepthMeters / 1.5f, 0.03f, 1.5f);
    e.soilType = soilTypeFromLegacy(s.soilClass, e.rockCoverage);
    applySoilProperties(e);
    e.soilMoisture = std::clamp(s.moisture, 0.01f, 0.99f);

    if (s.climateAvailable) {
        const ClimateSample& c = s.climate;
        e.seasonProgress = std::clamp(c.seasonPosition, 0.0f, 0.999f);
        e.temperatureC = c.temperatureC;
        e.meanTemperatureC = c.meanTemperatureC != 0.0f ? c.meanTemperatureC
                                                        : c.temperatureC;
        e.seasonalTemperatureOffsetC = c.seasonalTemperatureOffsetC;
        e.precipitationMmPerYear = c.precipitationMmPerYear;
        e.precipitationIntensity = c.precipitationMmPerHour;
        e.orographicFactor = c.orographicFactor;
        e.windwardFactor = c.windwardFactor;
        e.rainShadow = c.rainShadow;
        e.humidity = c.relativeHumidity;
        e.cloudCover = c.cloudCoverage;
        e.solarExposure = c.solarExposure;
        e.windSpeedMps = c.windSpeedMps;
        e.windExposure = c.windExposure;
        e.snowCoverage = c.snowCoverage;
        e.seasonalPrecipVariation =
            std::clamp(0.20f + 0.45f * std::fabs(1.0f - c.seasonPosition),
                       0.05f, 0.80f);
        e.soilMoisture = std::clamp(s.moisture + c.soilMoisture * 0.55f +
                                        c.surfaceWetness * 0.25f,
                                    0.01f, 0.99f);
        e.surfaceWaterFraction = std::clamp(c.surfaceWetness * 0.8f, 0.0f, 1.0f);
        e.lakeFraction = std::clamp(c.surfaceWetness * 0.35f, 0.0f, 1.0f);
        e.wetlandFraction =
            std::clamp(c.surfaceWetness * (1.0f - std::clamp(s.slope, 0.0f, 1.0f)),
                       0.0f, 1.0f);
        e.waterProximity = std::clamp(c.moistureAvailability, 0.0f, 1.0f);
        e.runoff = std::clamp(c.rainfallRunoff + c.snowmeltRunoff, 0.0f, 1.5f);
        e.soilFertility =
            std::clamp(0.25f + 0.5f * e.soilMoisture +
                           0.18f * c.relativeHumidity,
                       0.05f, 1.0f);
    } else {
        e.temperatureC = 18.0f - 5.0f * std::clamp(s.slope, 0.0f, 1.0f);
        e.meanTemperatureC = e.temperatureC;
        e.precipitationMmPerYear = 500.0f + 600.0f * e.soilMoisture;
        e.precipitationIntensity = 0.5f;
        e.solarExposure =
            std::clamp(1.0f - 0.4f * s.slope, 0.1f, 1.0f);
        e.humidity = std::clamp(0.45f + 0.35f * e.soilMoisture, 0.1f, 0.95f);
        e.cloudCover = 0.35f;
        e.soilFertility =
            std::clamp(0.25f + 0.5f * e.soilMoisture, 0.05f, 1.0f);
    }
    if (s.hydrologyAvailable) {
        const HydrologySample& h = s.hydrology;
        e.waterProximity =
            std::clamp(std::max(e.waterProximity, h.waterProximity), 0.0f, 1.0f);
        e.flowAccumulation = std::clamp(
            std::log1p(std::max(0.0f, h.flowAccumulation)) / 14.0f, 0.0f, 1.0f);
        e.watershedId = h.watershedId != 0u ? h.watershedId : h.drainageBasinId;
        e.streamOrder = h.strahlerOrder;
        e.riverStrength =
            std::clamp(std::max(h.relativeFlowStrength,
                                h.channelMember ? 0.45f : 0.0f),
                       0.0f, 1.0f);
        e.lakeFraction = h.lake || h.waterBody ? 1.0f : 0.0f;
        e.wetlandFraction =
            std::clamp(std::max(h.wetlandSuitability, h.wetland ? 0.65f : 0.0f),
                       0.0f, 1.0f);
        const float water =
            h.waterBody || h.lake
                ? 1.0f
                : std::clamp(h.hydrologyMoisture * 0.60f +
                                 (h.wetland ? 0.35f : 0.0f),
                             0.0f, 1.0f);
        e.surfaceWaterFraction = std::clamp(
            std::max(e.surfaceWaterFraction, water), 0.0f, 1.0f);
        if (!s.climateAvailable) {
            if (h.hydrologyMoisture > 0.0f)
                e.soilMoisture =
                    std::clamp(std::max(e.soilMoisture, h.hydrologyMoisture),
                               0.01f, 0.99f);
            e.runoff = std::clamp(
                std::max(e.runoff, h.runoffPotential), 0.0f, 1.5f);
        }
    }
    e.seasonalMoistureFactor = 1.0f;
    e.seasonalPrecipitationFactor = 1.0f;
    e.waterScarcityStress =
        std::clamp((0.32f - e.soilMoisture) / 0.30f, 0.0f, 1.0f);
    e.floodStress = std::clamp(
        e.surfaceWaterFraction * (1.15f - 0.45f * e.soilDrainage), 0.0f, 1.0f);
    e.saturationStress = std::clamp(
        (e.soilMoisture - 0.75f) / 0.25f * (0.5f + 0.5f * (1.0f - e.soilDrainage)),
        0.0f, 1.0f);
    e.windStress = std::clamp(
        (e.windSpeedMps / 12.0f) * (0.35f + 0.65f * e.windExposure), 0.0f, 1.0f);
    e.disturbanceStress = std::clamp(
        e.droughtStress * 0.4f + e.floodStress * 0.45f +
            e.saturationStress * 0.3f + e.waterScarcityStress * 0.35f +
            e.windStress * 0.25f,
        0.0f, 1.0f);
    finishDerived(e);
    return e;
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::fromClimateSample(
    const ClimateSample& c, float elevationMeters, float slope,
    float rockCoverage) {
    BotanicalEnvironmentalSample e;
    e.elevationMeters = elevationMeters;
    e.slope = slope;
    e.rockCoverage = std::clamp(rockCoverage, 0.0f, 0.98f);
    e.seasonProgress = std::clamp(c.seasonPosition, 0.0f, 0.999f);
    e.temperatureC = c.temperatureC;
    e.meanTemperatureC = c.temperatureC - c.seasonalTemperatureOffsetC;
    e.seasonalTemperatureOffsetC = c.seasonalTemperatureOffsetC;
    e.precipitationMmPerYear = c.precipitationMmPerYear;
    e.precipitationIntensity = c.precipitationMmPerHour;
    e.orographicFactor = c.orographicFactor;
    e.windwardFactor = c.windwardFactor;
    e.rainShadow = c.rainShadow;
    e.humidity = c.relativeHumidity;
    e.cloudCover = c.cloudCoverage;
    e.solarExposure = c.solarExposure;
    e.windSpeedMps = c.windSpeedMps;
    e.windExposure = c.windExposure;
    e.snowCoverage = c.snowCoverage;
    e.soilMoisture = std::clamp(c.soilMoisture, 0.01f, 0.99f);
    e.runoff = std::clamp(c.rainfallRunoff + c.snowmeltRunoff, 0.0f, 1.5f);
    e.waterProximity = std::clamp(c.moistureAvailability, 0.0f, 1.0f);
    e.surfaceWaterFraction = std::clamp(c.surfaceWetness * 0.6f, 0.0f, 1.0f);
    e.lakeFraction = e.surfaceWaterFraction * 0.5f;
    e.wetlandFraction =
        std::clamp(c.surfaceWetness * (1.0f - std::clamp(slope, 0.0f, 1.0f)),
                   0.0f, 1.0f);
    e.soilDepth =
        std::clamp(1.0f - 0.5f * slope - 0.3f * rockCoverage, 0.05f, 1.0f);
    e.soilType = rockCoverage > 0.75f ? BotanicalSoilType::Rocky
                                      : BotanicalSoilType::Loam;
    applySoilProperties(e);
    e.soilFertility = std::clamp(0.3f + 0.4f * e.soilMoisture +
                                     0.2f * c.relativeHumidity,
                                 0.05f, 1.0f);
    e.seasonalPrecipVariation = 0.35f;
    e.seasonalMoistureFactor = 1.0f;
    e.seasonalPrecipitationFactor = 1.0f;
    e.flowAccumulation =
        std::clamp(e.runoff * 0.6f + e.surfaceWaterFraction * 0.4f, 0.0f, 1.0f);
    e.streamOrder = e.flowAccumulation > 0.7f   ? 3u
                    : e.flowAccumulation > 0.4f ? 2u
                    : e.flowAccumulation > 0.2f ? 1u
                                                : 0u;
    e.waterScarcityStress =
        std::clamp((0.3f - e.soilMoisture) / 0.3f, 0.0f, 1.0f);
    e.floodStress = std::clamp(
        e.surfaceWaterFraction * (1.15f - 0.45f * e.soilDrainage), 0.0f, 1.0f);
    e.saturationStress = std::clamp(
        (e.soilMoisture - 0.75f) / 0.25f * (0.5f + 0.5f * (1.0f - e.soilDrainage)),
        0.0f, 1.0f);
    e.windStress = std::clamp(
        (e.windSpeedMps / 12.0f) * (0.35f + 0.65f * e.windExposure), 0.0f, 1.0f);
    e.disturbanceStress = std::clamp(
        e.droughtStress * 0.4f + e.floodStress * 0.45f +
            e.saturationStress * 0.3f + e.waterScarcityStress * 0.35f +
            e.windStress * 0.25f,
        0.0f, 1.0f);
    finishDerived(e);
    return e;
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::fromWorldChunk(
    const WorldGenerationChunkSample& s) {
    BotanicalEnvironmentalSample e;
    e.elevationMeters = s.elevationMeters;
    e.slope = s.slope;
    e.temperatureC = s.temperatureC;
    e.meanTemperatureC = s.temperatureC;
    e.precipitationMmPerYear = s.precipitationMmPerYear;
    e.precipitationIntensity = 0.5f;
    e.waterProximity = std::clamp(s.waterProximity, 0.0f, 1.0f);
    e.surfaceWaterFraction = s.waterBody ? 0.85f : std::clamp(s.wetland, 0.0f, 1.0f);
    e.lakeFraction = s.waterBody ? 0.85f : 0.0f;
    e.wetlandFraction = std::clamp(s.wetland, 0.0f, 1.0f);
    e.watershedId = s.watershedId;
    e.soilMoisture = std::clamp(s.soilMoisture, 0.01f, 0.99f);
    e.soilFertility = std::clamp(s.organicMatter, 0.03f, 1.0f);
    e.rockCoverage = s.substrate == 4u ? 0.75f : (s.substrate == 0u ? 0.10f : 0.25f);
    e.soilDepth = std::clamp(s.forestSoilPotential, 0.05f, 1.5f);
    e.solarExposure = std::clamp(1.0f - s.canopyCoverage * 0.7f, 0.15f, 1.0f);
    e.cloudCover = 0.35f;
    e.humidity = std::clamp(0.42f + 0.42f * e.soilMoisture +
                                0.16f * e.waterProximity,
                            0.08f, 0.98f);
    e.windExposure = 0.40f;
    e.windSpeedMps = 5.0f;
    e.seasonalPrecipVariation = 0.35f;
    e.seasonalMoistureFactor = 1.0f;
    e.seasonalPrecipitationFactor = 1.0f;
    switch (s.substrate % 6u) {
    case 0: e.soilType = BotanicalSoilType::Loam; break;
    case 1: e.soilType = BotanicalSoilType::SandyLoam; break;
    case 2: e.soilType = BotanicalSoilType::Clay; break;
    case 3: e.soilType = BotanicalSoilType::SiltLoam; break;
    case 4: e.soilType = BotanicalSoilType::Rocky; break;
    default: e.soilType = BotanicalSoilType::Sand; break;
    }
    if (e.rockCoverage > 0.7f) e.soilType = BotanicalSoilType::Rocky;
    applySoilProperties(e);
    e.runoff = std::clamp(e.precipitationMmPerYear / 1600.0f *
                                  (0.3f + 0.6f * e.slope) +
                              e.surfaceWaterFraction * 0.25f,
                          0.0f, 1.5f);
    e.flowAccumulation =
        std::clamp(e.runoff * 0.5f + e.surfaceWaterFraction * 0.5f, 0.0f, 1.0f);
    e.streamOrder = e.flowAccumulation > 0.7f   ? 3u
                    : e.flowAccumulation > 0.4f ? 2u
                    : e.flowAccumulation > 0.2f ? 1u
                                                : 0u;
    e.riverStrength = std::clamp(e.surfaceWaterFraction, 0.0f, 1.0f);
    e.droughtStress =
        std::clamp((0.3f - e.soilMoisture) / 0.3f, 0.0f, 1.0f);
    e.waterScarcityStress = e.droughtStress;
    e.floodStress = std::clamp(
        e.surfaceWaterFraction * (1.15f - 0.45f * e.soilDrainage), 0.0f, 1.0f);
    e.saturationStress = std::clamp(
        (e.soilMoisture - 0.75f) / 0.25f * (0.5f + 0.5f * (1.0f - e.soilDrainage)),
        0.0f, 1.0f);
    e.windStress = std::clamp((e.windSpeedMps / 12.0f) * 0.6f, 0.0f, 1.0f);
    e.disturbanceStress = std::clamp(
        e.droughtStress * 0.4f + e.floodStress * 0.45f +
            e.saturationStress * 0.3f + e.waterScarcityStress * 0.35f +
            e.windStress * 0.25f,
        0.0f, 1.0f);
    finishDerived(e);
    return e;
}

BotanicalHabitatSample BotanicalEnvironmentalField::habitatFromEnvironmentField(
    const EnvironmentFieldSample& sample) {
    return fromEnvironmentField(sample).toHabitatSample();
}

BotanicalHabitatSample BotanicalEnvironmentalField::habitatFromWorldChunk(
    const WorldGenerationChunkSample& sample) {
    return fromWorldChunk(sample).toHabitatSample();
}

BotanicalEnvironmentalField::BotanicalEnvironmentalField(
    const BotanicalEnvironmentalSettings& settings)
    : settings_(settings) {}

float BotanicalEnvironmentalField::elevationAt(float x, float z) const {
    const auto& s = settings_;
    const float scale = 1.0f / std::max(s.sizeMeters, 1.0f);
    // Multi-octave smooth planetary/local relief, bounded and independent of
    // chunk/world sampling order.
    const float n = valueNoise2(x * scale * 3.1f + 11.0f,
                                z * scale * 3.1f - 7.0f, s.seed);
    const float n2 = valueNoise2(x * scale * 8.7f - 3.0f,
                                 z * scale * 8.7f + 5.0f, s.seed + 17u);
    const float ridge =
        1.0f - std::fabs(valueNoise2(x * scale * 5.3f,
                                     z * scale * 5.3f, s.seed + 31u) * 2.0f - 1.0f);
    const float h = (n * 0.62f + n2 * 0.18f + ridge * 0.20f - 0.45f) *
                    s.reliefMeters;
    return s.baseElevationMeters + h;
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::sampleAtSeason(
    float x, float z, float seasonProgress) const {
    BotanicalEnvironmentalSample out;
    const auto& s = settings_;
    const float scale = 1.0f / std::max(s.sizeMeters, 1.0f);
    const float season = std::isfinite(seasonProgress)
                             ? seasonProgress - std::floor(seasonProgress)
                             : 0.35f;
    out.seasonProgress = season;
    out.elevationMeters = elevationAt(x, z);
    const float eps = std::max(0.5f, s.sizeMeters * 0.00025f);
    const float dx = (elevationAt(x + eps, z) - elevationAt(x - eps, z)) /
                     (2.0f * eps);
    const float dz = (elevationAt(x, z + eps) - elevationAt(x, z - eps)) /
                     (2.0f * eps);
    out.slope = std::clamp(std::sqrt(dx * dx + dz * dz), 0.0f, 2.0f);
    if (out.slope > 1e-4f) {
        out.drainageDirectionX = -dx / out.slope;
        out.drainageDirectionZ = -dz / out.slope;
        out.aspectRadians = std::atan2(out.drainageDirectionZ,
                                       out.drainageDirectionX);
        if (out.aspectRadians < 0.0f) out.aspectRadians += kTwoPi;
    } else {
        out.drainageDirectionX = 0.0f;
        out.drainageDirectionZ = 1.0f;
        out.aspectRadians = 0.0f;
    }
    out.aspectDegrees = out.aspectRadians * 180.0f / kPi;

    // Orographic precipitation: regional relief rise along the prevailing wind
    // creates a windward lift/rain-shadow contrast instead of a global map.
    const float windRad = s.prevailingWindDirectionDeg * kPi / 180.0f;
    const float windX = std::cos(windRad);
    const float windZ = std::sin(windRad);
    const float reliefDistance = std::max(10.0f, s.regionalReliefDistanceMeters);
    const float upwindElevation =
        elevationAt(x - windX * reliefDistance, z - windZ * reliefDistance);
    const float localSlopeAlongWind = dx * windX + dz * windZ;
    const float regionalRise = (out.elevationMeters - upwindElevation) /
                               reliefDistance;
    const float leeBarrier = std::max(
        0.0f, (upwindElevation - out.elevationMeters) / reliefDistance);
    const float orographicLift =
        localSlopeAlongWind * 1.6f + regionalRise * 1.3f +
        std::max(0.0f, out.elevationMeters - s.waterLevelMeters) /
            std::max(1.0f, s.reliefMeters) * 0.25f;
    out.windwardFactor =
        std::clamp(0.5f + 0.5f * std::tanh(orographicLift * 2.4f), 0.0f, 1.0f);
    out.rainShadow = std::clamp(
        std::max(0.0f, -localSlopeAlongWind) * 2.2f + leeBarrier * 1.6f,
        0.0f, 1.0f);
    out.orographicFactor = std::clamp(
        0.72f + 0.62f * out.windwardFactor - 0.42f * out.rainShadow +
            0.28f * std::max(0.0f, out.elevationMeters - s.waterLevelMeters) /
                std::max(1.0f, s.reliefMeters),
        0.18f, 1.85f);

    // Seasonal thermal cycle: latitude-dependent amplitude and hemisphere-
    // aware phase; no day-by-day history is stored.
    const float latitudeRad = std::clamp(s.latitudeDegrees, -90.0f, 90.0f) *
                              kPi / 180.0f;
    const float latitudeFactor =
        std::clamp(std::fabs(s.latitudeDegrees) / 90.0f, 0.0f, 1.0f);
    const float hemisphere = s.latitudeDegrees >= 0.0f ? 1.0f : -1.0f;
    const float summerCos =
        std::cos(kTwoPi * (season - s.summerPeakSeason));
    const float temperatureAnomaly =
        (valueNoise2(x * scale * 1.7f + 3.0f, z * scale * 1.7f + 9.0f,
                     s.seed + 113u) - 0.5f) * 3.0f;
    const float latitudeTemperatureOffset =
        -0.30f * (std::fabs(s.latitudeDegrees) - 35.0f);
    out.meanTemperatureC =
        s.baseTemperatureC + latitudeTemperatureOffset +
        s.temperatureGradientX * x + s.temperatureGradientZ * z -
        s.elevationLapseCPerKm * std::max(0.0f, out.elevationMeters) / 1000.0f +
        temperatureAnomaly;
    const float seasonAmplitude =
        s.seasonalTemperatureAmplitudeC * (0.35f + 0.65f * latitudeFactor) *
        hemisphere;
    out.seasonalTemperatureOffsetC = seasonAmplitude * summerCos;
    out.temperatureC = out.meanTemperatureC + out.seasonalTemperatureOffsetC;

    const float rainNoise = valueNoise2(x * scale * 1.1f - 23.0f,
                                        z * scale * 1.1f + 29.0f, s.seed + 131u);
    const float latitudePrecipFactor =
        0.85f + 0.30f * std::cos(2.0f * latitudeRad);
    out.seasonalPrecipVariation =
        std::clamp(0.15f + 0.65f * s.seasonalPrecipitationAmplitude, 0.05f, 0.80f);
    out.precipitationMmPerYear = std::clamp(
        s.basePrecipitationMm * (0.55f + 0.85f * rainNoise) *
            latitudePrecipFactor * out.orographicFactor *
            (1.0f + 0.22f * (s.weatherIntensity - 0.35f)),
        20.0f, 6000.0f);
    const float wetCos = std::cos(kTwoPi * (season - s.wetSeasonPeak));
    out.seasonalPrecipitationFactor =
        std::clamp(1.0f + s.seasonalPrecipitationAmplitude * wetCos, 0.15f, 2.0f);
    out.cloudCover = std::clamp(
        0.16f + 0.50f * (out.precipitationMmPerYear /
                         std::max(500.0f, s.basePrecipitationMm)) +
            0.22f * s.weatherIntensity +
            0.10f * (out.seasonalPrecipitationFactor - 1.0f),
        0.0f, 1.0f);
    out.snowCoverage = out.temperatureC < 2.0f
                           ? std::clamp((2.0f - out.temperatureC) / 6.0f *
                                            (0.55f + 0.25f * out.seasonalPrecipitationFactor),
                                        0.0f, 1.0f)
                           : 0.0f;

    // Solar exposure: terrain normal, cloud attenuation and hemisphere-aware
    // aspect orientation along Z (conceptual equator-facing slope).
    const float normalY = 1.0f / std::sqrt(1.0f + dx * dx + dz * dz);
    const float facing = std::clamp(
        0.5f + 0.5f * hemisphere * (-dz) /
                   std::sqrt(1.0f + dz * dz),
        0.0f, 1.0f);
    out.solarExposure = std::clamp(
        (1.0f - 0.55f * out.cloudCover) * (0.45f + 0.45f * normalY + 0.10f * facing) *
            (0.75f + 0.25f * (1.0f - std::clamp(out.slope, 0.0f, 1.0f))) +
            0.04f,
        0.03f, 1.0f);

    // Wind exposure: ridges and windward faces are more exposed; sheltered
    // valleys/wetlands reduce exposure.
    out.windSpeedMps =
        s.windSpeedMps * (0.55f + 0.45f * s.weatherIntensity);
    out.windExposure = std::clamp(
        0.12f + 0.55f * std::clamp(out.slope * 1.4f, 0.0f, 1.0f) +
            0.30f * out.windwardFactor +
            0.12f * std::max(0.0f, out.elevationMeters - s.waterLevelMeters) /
                std::max(1.0f, s.reliefMeters),
        0.0f, 1.0f);

    const float localNoise = valueNoise2(x * scale * 2.2f + 7.0f,
                                         z * scale * 2.2f - 4.0f, s.seed + 53u);
    const float detailNoise = valueNoise2(x * scale * 9.0f,
                                          z * scale * 9.0f, s.seed + 71u);
    const float channelNoise = valueNoise2(x * scale * 1.4f - 19.0f,
                                           z * scale * 1.4f + 13.0f, s.seed + 97u);
    const float aboveWater = out.elevationMeters - s.waterLevelMeters;

    // Soil texture and terrain/rock cover.
    out.soilDepth = std::clamp(
        s.baseSoilDepth * (0.55f + 0.55f * detailNoise) *
            (1.0f - 0.42f * std::clamp(out.slope, 0.0f, 1.0f)) *
            (1.0f - 0.25f * smoothStep(0.0f, 1.0f, s.baseRockCoverage)),
        0.03f, 1.5f);
    out.rockCoverage = std::clamp(
        s.baseRockCoverage + 0.50f * std::clamp(out.slope, 0.0f, 1.0f) +
            0.25f * (1.0f - detailNoise) * (1.0f - out.soilDepth),
        0.0f, 0.95f);
    out.soilType = out.rockCoverage > 0.75f ? BotanicalSoilType::Rocky
                                            : s.baseSoilType;
    applySoilProperties(out);

    // Deterministic basin/watershed partition (world-space grid, independent
    // of chunk ordering). Real watershed ids come from HydrologySample in the
    // engine adapter; this is the standalone lightweight fallback.
    const float basinSize = std::max(512.0f, s.sizeMeters / 6.0f);
    const float basinX = std::floor((x + s.sizeMeters * 2.0f) / basinSize);
    const float basinZ = std::floor((z + s.sizeMeters * 2.0f) / basinSize);
    out.watershedId = 1u + (combineHash(static_cast<std::uint64_t>(
                                           static_cast<std::int32_t>(basinX)),
                                       static_cast<std::uint64_t>(
                                           static_cast<std::int32_t>(basinZ)) ^
                                           s.seed) %
                               999999u);

    // Runoff and infiltration depend on soil texture, slope, rock and season.
    const float precipFraction = std::clamp(
        out.precipitationMmPerYear * out.seasonalPrecipitationFactor / 1400.0f,
        0.0f, 1.5f);
    const float infiltrationCapacity =
        out.soilInfiltration * (1.0f - 0.35f * out.rockCoverage) *
        (1.0f - 0.45f * std::clamp(out.slope, 0.0f, 1.0f));
    out.precipitationIntensity = std::clamp(
        precipFraction * (0.55f + 0.55f * s.weatherIntensity) *
            (0.65f + 0.35f * out.cloudCover),
        0.0f, 1.5f);

    // Concavity and channel convergence give a deterministic, bounded flow
    // accumulation / stream-order proxy.
    const float probe = std::max(8.0f, s.sizeMeters * 0.004f);
    const float neighbours =
        (elevationAt(x + probe, z) + elevationAt(x - probe, z) +
         elevationAt(x, z + probe) + elevationAt(x, z - probe)) *
        0.25f;
    const float concavity = std::clamp(
        (neighbours - out.elevationMeters) /
            std::max(1.0f, s.reliefMeters * 0.025f),
        -1.0f, 1.0f);
    out.flowAccumulation = std::clamp(
        0.10f + 0.34f * std::max(0.0f, concavity) + 0.30f * channelNoise +
            0.18f * precipFraction + 0.10f * (1.0f - std::clamp(out.slope, 0.0f, 1.0f)),
        0.0f, 1.0f);
    out.streamOrder = out.flowAccumulation > 0.82f   ? 4u
                      : out.flowAccumulation > 0.68f ? 3u
                      : out.flowAccumulation > 0.48f ? 2u
                      : out.flowAccumulation > 0.28f ? 1u
                                                     : 0u;

    const float channelBand = std::max(0.025f, s.riverThreshold * 0.65f);
    const float riverFraction =
        smoothStep(s.riverThreshold + channelBand,
                   s.riverThreshold - channelBand, channelNoise) *
        std::clamp(0.35f + 0.65f * out.flowAccumulation, 0.0f, 1.0f);
    const float lowLand =
        aboveWater <= 0.0f
            ? 1.0f
            : std::exp(-aboveWater /
                       std::max(2.0f, s.waterLevelMeters * 0.18f));
    out.lakeFraction = std::clamp(
        aboveWater <= 0.0f ? 1.0f : lowLand * smoothStep(0.20f, 0.55f, channelNoise),
        0.0f, 1.0f);
    assignWaterFallback(out, s, aboveWater, localNoise, riverFraction,
                        season, wetCos);

    // Infiltration, runoff, evapotranspiration and seasonal soil moisture.
    const float evaporationFactor =
        s.evaporationStrength *
        std::clamp((out.temperatureC + 5.0f) / 30.0f, 0.0f, 1.2f);
    out.runoff = std::clamp(
        precipFraction * (1.0f - infiltrationCapacity) *
                (0.65f + 0.45f * std::clamp(out.slope, 0.0f, 1.0f)) +
            out.surfaceWaterFraction * 0.22f + evaporationFactor * 0.10f,
        0.0f, 1.5f);
    out.soilDrainage = std::clamp(
        out.soilDrainage * (1.0f - 0.20f * out.rockCoverage), 0.02f, 0.98f);
    out.soilRetention = std::clamp(
        out.soilRetention * (1.0f - 0.30f * out.rockCoverage), 0.02f, 0.98f);
    out.seasonalMoistureFactor = std::clamp(
        1.0f + s.seasonalMoistureAmplitude * wetCos -
            0.18f * s.evaporationStrength * summerCos,
        0.15f, 1.7f);
    const float retainedPrecip = std::clamp(
        precipFraction *
                (0.30f * out.soilInfiltration + 0.70f * out.soilRetention) -
            evaporationFactor * 0.10f,
        0.0f, 1.25f);
    const float storageBase =
        0.06f + s.baseSoilMoisture + s.moistureDiffusion * out.waterProximity;
    const float storageLoss = evaporationFactor * 0.16f +
                              out.soilDrainage * 0.10f + out.runoff * 0.16f;
    out.soilMoisture = std::clamp(
        (storageBase * (0.70f + 0.30f * localNoise) + retainedPrecip * 0.45f -
         storageLoss + 0.10f * localNoise) *
                out.seasonalMoistureFactor +
            out.surfaceWaterFraction * 0.22f + out.wetlandFraction * 0.10f,
        0.02f, 0.98f);

    out.humidity = std::clamp(
        s.baseHumidity + 0.24f * (out.soilMoisture - 0.45f) +
            0.18f * out.cloudCover + 0.16f * (out.waterProximity - 0.35f) -
            0.12f * out.solarExposure +
            0.10f * (out.seasonalPrecipitationFactor - 1.0f) +
            0.08f * (detailNoise - 0.5f),
        0.04f, 0.99f);
    out.soilFertility = std::clamp(
        0.24f + 0.40f * out.soilMoisture + 0.22f * detailNoise -
            0.18f * out.rockCoverage + 0.06f * out.surfaceWaterFraction +
            (out.soilType == BotanicalSoilType::Peat ? 0.06f : 0.0f) -
            0.08f * (1.0f - out.soilDepth / 1.5f),
        0.04f, 1.0f);

    out.droughtStress = std::clamp(
        (0.38f - out.soilMoisture) / 0.34f +
            std::max(0.0f, out.temperatureC - 28.0f) * 0.03f +
            std::max(0.0f, 0.85f - out.seasonalMoistureFactor) * 0.30f,
        0.0f, 1.0f);
    out.floodStress = std::clamp(
        (out.surfaceWaterFraction * 0.90f +
         std::max(0.0f, out.precipitationIntensity - 0.55f) * 0.60f +
         std::max(0.0f, out.seasonalPrecipitationFactor - 1.10f) * 0.35f) *
            (1.25f - 0.60f * out.soilDrainage),
        0.0f, 1.0f);
    out.saturationStress = std::clamp(
        std::max(0.0f, out.soilMoisture - 0.75f) / 0.25f *
                (0.5f + 0.5f * (1.0f - out.soilDrainage)) +
            out.wetlandFraction * 0.40f,
        0.0f, 1.0f);
    out.waterScarcityStress = std::clamp(
        (0.30f - out.soilMoisture) / 0.28f +
            std::max(0.0f, 1.0f - out.seasonalPrecipitationFactor) * 0.25f,
        0.0f, 1.0f);
    out.windStress = std::clamp(
        (out.windSpeedMps / 12.0f) * (0.35f + 0.65f * out.windExposure) *
            (0.70f + 0.30f * s.weatherIntensity),
        0.0f, 1.0f);
    out.disturbanceStress = std::clamp(
        out.droughtStress * 0.40f + out.floodStress * 0.45f +
            out.saturationStress * 0.30f + out.waterScarcityStress * 0.35f +
            out.windStress * 0.25f,
        0.0f, 1.0f);

    finishDerived(out);
    return out;
}

void BotanicalEnvironmentalField::assignWaterFallback(
    BotanicalEnvironmentalSample& out, const BotanicalEnvironmentalSettings& s,
    float aboveWater, float localNoise, float riverFraction, float season,
    float wetCos) const {
    (void)localNoise;
    const float seasonalWaterGain =
        std::clamp(1.0f + 0.35f * s.seasonalPrecipitationAmplitude * wetCos,
                   0.55f, 1.35f);
    const float range = std::max(1.0f, s.waterProximityRangeMeters);
    const float lowlandProximity =
        aboveWater <= 0.0f ? 1.0f : std::exp(-aboveWater / range);
    out.waterProximity = std::clamp(
        std::max({out.lakeFraction, riverFraction, lowlandProximity}) *
            seasonalWaterGain,
        0.0f, 1.0f);
    const float flatness = 1.0f - std::clamp(out.slope * 1.7f, 0.0f, 1.0f);
    out.wetlandFraction = std::clamp(
        flatness * out.waterProximity *
            (0.35f + 0.45f * out.flowAccumulation) *
            (0.65f + 0.35f * out.precipitationMmPerYear /
                         std::max(500.0f, s.basePrecipitationMm)),
        0.0f, 1.0f);
    out.riverStrength =
        std::clamp(riverFraction * (0.45f + 0.55f * out.flowAccumulation) +
                       0.15f * out.wetlandFraction,
                   0.0f, 1.0f);
    out.surfaceWaterFraction =
        std::clamp(std::max({out.lakeFraction,
                             out.riverStrength,
                             out.wetlandFraction * 0.85f}),
                   0.0f, 1.0f);
    (void)season;
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::sample(float x,
                                                                 float z) const {
    return sampleAtSeason(x, z, settings_.seasonProgress);
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::sampleAtTime(
    float x, float z, float dayOfYear) const {
    const float wrapped = std::isfinite(dayOfYear)
                              ? dayOfYear - std::floor(dayOfYear / 365.0f) * 365.0f
                              : 0.0f;
    return sampleAtSeason(x, z, std::clamp(wrapped / 365.0f, 0.0f, 0.9999f));
}

BotanicalHabitatSample BotanicalEnvironmentalField::habitatAt(float x,
                                                              float z) const {
    return sample(x, z).toHabitatSample();
}

BotanicalClimateWeights BotanicalEnvironmentalField::climateWeights(
    const BotanicalEnvironmentalSample& e) {
    auto gauss = [](float x, float center, float width) {
        const float t = (x - center) / width;
        return std::exp(-0.5f * t * t);
    };
    const float p = e.precipitationMmPerYear;
    const float t = e.temperatureC;
    const float elev = e.elevationMeters;
    const float seasonality =
        std::clamp(e.seasonalPrecipVariation +
                       std::fabs(e.seasonalTemperatureOffsetC) / 24.0f,
                   0.0f, 1.0f);
    std::array<float, static_cast<std::size_t>(BotanicalClimateZone::Count)> w{};
    auto idx = [](BotanicalClimateZone zone) {
        return static_cast<std::size_t>(zone);
    };
    w[idx(BotanicalClimateZone::Arid)] =
        gauss(t, 27.0f, 9.0f) * gauss(p, 150.0f, 180.0f);
    w[idx(BotanicalClimateZone::SemiArid)] =
        gauss(t, 21.0f, 8.0f) * gauss(p, 360.0f, 180.0f) *
        (0.65f + 0.5f * seasonality);
    w[idx(BotanicalClimateZone::Mediterranean)] =
        gauss(t, 16.0f, 5.0f) * gauss(p, 650.0f, 260.0f) *
        (0.55f + 1.10f * std::clamp(e.seasonalPrecipVariation * 1.6f, 0.0f, 1.0f));
    w[idx(BotanicalClimateZone::Temperate)] =
        gauss(t, 11.0f, 6.0f) * gauss(p, 900.0f, 350.0f) *
        (1.0f - 0.25f * seasonality);
    w[idx(BotanicalClimateZone::Continental)] =
        gauss(t, 6.0f, 7.0f) * gauss(p, 550.0f, 250.0f) *
        (0.65f + 1.0f * seasonality);
    w[idx(BotanicalClimateZone::Oceanic)] =
        gauss(t, 11.0f, 4.5f) * gauss(p, 1150.0f, 350.0f) *
        (1.10f - 0.35f * seasonality);
    w[idx(BotanicalClimateZone::Tropical)] =
        gauss(t, 25.0f, 4.5f) * smoothStep(800.0f, 1600.0f, p) * 1.35f;
    w[idx(BotanicalClimateZone::Alpine)] =
        gauss(t, 3.0f, 6.0f) *
        std::clamp((elev - 900.0f) / 1400.0f, 0.0f, 1.5f) *
        (0.65f + 0.35f * gauss(p, 850.0f, 500.0f));
    w[idx(BotanicalClimateZone::Boreal)] =
        gauss(t, -2.5f, 7.5f) * gauss(p, 500.0f, 260.0f);
    float sum = 0.0f;
    for (float& value : w) {
        value = std::max(value, 1e-4f);
        sum += value;
    }
    BotanicalClimateWeights out;
    if (sum > 1e-8f) {
        for (std::size_t i = 0; i < w.size(); ++i)
            out.weights[i] = w[i] / sum;
    } else {
        out.weights[idx(BotanicalClimateZone::Temperate)] = 1.0f;
    }
    return out;
}

BotanicalEnvironmentalRegionSummary
BotanicalEnvironmentalField::summarizeRegion(float minX, float minZ, float maxX,
                                             float maxZ, int samplesPerAxis,
                                             float seasonProgress) const {
    BotanicalEnvironmentalRegionSummary summary;
    summary.minX = std::min(minX, maxX);
    summary.minZ = std::min(minZ, maxZ);
    summary.maxX = std::max(minX, maxX);
    summary.maxZ = std::max(minZ, maxZ);
    summary.seasonProgress = std::isfinite(seasonProgress)
                                 ? seasonProgress - std::floor(seasonProgress)
                                 : 0.35f;
    const int n = std::clamp(samplesPerAxis, 2, 33);
    summary.sampleCount = static_cast<std::uint32_t>(n * n);
    std::array<double, static_cast<std::size_t>(BotanicalClimateZone::Count)>
        climateSum{};
    std::array<std::uint32_t, static_cast<std::size_t>(BotanicalSoilType::Count)>
        soilCount{};
    std::unordered_map<std::uint32_t, std::uint32_t> watershedCount;
    double sumElevation = 0.0, sumTemp = 0.0, sumPrecip = 0.0, sumHumidity = 0.0;
    double sumMoisture = 0.0, sumRunoff = 0.0, sumFlow = 0.0, sumSuit = 0.0;
    for (int iz = 0; iz < n; ++iz) {
        const float tz = static_cast<float>(iz) / static_cast<float>(n - 1);
        const float z = summary.minZ + (summary.maxZ - summary.minZ) * tz;
        for (int ix = 0; ix < n; ++ix) {
            const float tx = static_cast<float>(ix) / static_cast<float>(n - 1);
            const float x = summary.minX + (summary.maxX - summary.minX) * tx;
            const BotanicalEnvironmentalSample e =
                sampleAtSeason(x, z, summary.seasonProgress);
            sumElevation += e.elevationMeters;
            sumTemp += e.temperatureC;
            sumPrecip += e.precipitationMmPerYear;
            sumHumidity += e.humidity;
            sumMoisture += e.soilMoisture;
            sumRunoff += e.runoff;
            sumFlow += e.flowAccumulation;
            sumSuit += e.vegetationSuitability;
            summary.maxDroughtStress =
                std::max(summary.maxDroughtStress, e.droughtStress);
            summary.maxFloodStress =
                std::max(summary.maxFloodStress, e.floodStress);
            const BotanicalClimateWeights weights = climateWeights(e);
            for (std::size_t i = 0; i < weights.weights.size(); ++i)
                climateSum[i] += weights.weights[i];
            ++soilCount[static_cast<std::size_t>(e.soilType)];
            ++watershedCount[e.watershedId];
        }
    }
    const double inv = 1.0 / static_cast<double>(summary.sampleCount);
    summary.meanElevationMeters = static_cast<float>(sumElevation * inv);
    summary.meanTemperatureC = static_cast<float>(sumTemp * inv);
    summary.meanPrecipitationMmPerYear = static_cast<float>(sumPrecip * inv);
    summary.meanHumidity = static_cast<float>(sumHumidity * inv);
    summary.meanSoilMoisture = static_cast<float>(sumMoisture * inv);
    summary.meanRunoff = static_cast<float>(sumRunoff * inv);
    summary.meanFlowAccumulation = static_cast<float>(sumFlow * inv);
    summary.meanVegetationSuitability = static_cast<float>(sumSuit * inv);
    float bestClimate = -1.0f;
    for (std::size_t i = 0; i < climateSum.size(); ++i) {
        if (climateSum[i] > bestClimate) {
            bestClimate = static_cast<float>(climateSum[i]);
            summary.dominantClimate = static_cast<BotanicalClimateZone>(i);
        }
    }
    std::uint32_t bestSoil = 0;
    for (std::size_t i = 1; i < soilCount.size(); ++i) {
        if (soilCount[i] > soilCount[bestSoil]) bestSoil = static_cast<std::uint32_t>(i);
    }
    summary.dominantSoil = static_cast<BotanicalSoilType>(bestSoil);
    std::uint32_t bestWatershedCount = 0;
    for (const auto& [id, count] : watershedCount) {
        if (count > bestWatershedCount ||
            (count == bestWatershedCount && id > summary.dominantWatershedId)) {
            bestWatershedCount = count;
            summary.dominantWatershedId = id;
        }
    }
    summary.valid = true;
    return summary;
}

BotanicalHabitatSample BotanicalEnvironmentalSample::toHabitatSample() const {
    BotanicalHabitatSample h;
    h.temperatureC = temperatureC;
    h.annualPrecipitationMm = precipitationMmPerYear;
    h.seasonalPrecipitationVariation = seasonalPrecipVariation;
    h.soilMoisture = soilMoisture;
    h.soilDepth = soilDepth;
    h.soilFertility = soilFertility;
    h.elevationMeters = elevationMeters;
    h.slope = slope;
    h.solarExposure = solarExposure;
    h.rockCoverage = rockCoverage;
    h.waterProximity = waterProximity;
    h.canopyCoverage = 0.0f;
    h.disturbance = disturbanceStress;
    return h;
}
