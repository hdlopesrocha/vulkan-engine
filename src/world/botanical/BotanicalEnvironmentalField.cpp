#include "src/world/botanical/BotanicalEnvironmentalField.hpp"

#include <algorithm>
#include <cmath>

namespace {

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

} // namespace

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
    h.disturbance = 0.0f;
    return h;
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

BotanicalEnvironmentalSample BotanicalEnvironmentalField::sample(
    float x, float z) const {
    BotanicalEnvironmentalSample out;
    const auto& s = settings_;
    const float scale = 1.0f / std::max(s.sizeMeters, 1.0f);
    out.elevationMeters = elevationAt(x, z);
    const float eps = std::max(0.5f, s.sizeMeters * 0.00025f);
    const float dx = (elevationAt(x + eps, z) - elevationAt(x - eps, z)) /
                     (2.0f * eps);
    const float dz = (elevationAt(x, z + eps) - elevationAt(x, z - eps)) /
                     (2.0f * eps);
    out.slope = std::clamp(std::sqrt(dx * dx + dz * dz), 0.0f, 2.0f);

    const float aboveWater = out.elevationMeters - s.waterLevelMeters;
    const float localNoise = valueNoise2(x * scale * 2.2f + 7.0f,
                                         z * scale * 2.2f - 4.0f, s.seed + 53u);
    const float detailNoise = valueNoise2(x * scale * 9.0f,
                                          z * scale * 9.0f, s.seed + 71u);
    // Surface water: low-lying terrain near water level plus river/lake
    // channels from low-frequency noise; continuous, never grid-aligned.
    const float channel = valueNoise2(x * scale * 1.4f - 19.0f,
                                      z * scale * 1.4f + 13.0f, s.seed + 97u);
    const float lakeT = std::clamp(
        (s.riverThreshold - channel) / std::max(0.02f, s.riverThreshold) *
                0.5f + 0.5f,
        0.0f, 1.0f);
    const float lake = lakeT * lakeT * (3.0f - 2.0f * lakeT);
    const float lowLand = aboveWater < 0.0f
                              ? 1.0f
                              : std::exp(-aboveWater /
                                         std::max(2.0f, s.waterLevelMeters * 0.18f));
    out.surfaceWaterFraction =
        std::clamp(std::max(aboveWater <= 0.0f ? 1.0f : 0.0f,
                            lake * 0.85f + lowLand * 0.18f),
                   0.0f, 1.0f);
    out.waterProximity = std::clamp(
        std::max(out.surfaceWaterFraction,
                 std::exp(-std::max(0.0f, aboveWater) /
                          std::max(1.0f, s.waterProximityRangeMeters))),
        0.0f, 1.0f);

    // Climate: temperature follows local gradient + elevation lapse + smooth
    // anomaly; precipitation increases with elevation/orographic windward and
    // decreases in rain-shadow.
    const float tempAnomaly =
        (valueNoise2(x * scale * 1.7f + 3.0f, z * scale * 1.7f + 9.0f,
                     s.seed + 113u) - 0.5f) * 3.0f;
    out.temperatureC = s.baseTemperatureC +
                       s.temperatureGradientX * x +
                       s.temperatureGradientZ * z -
                       s.elevationLapseCPerKm *
                           std::max(0.0f, out.elevationMeters -
                                              s.waterLevelMeters) /
                           1000.0f +
                       tempAnomaly;
    const float windRad = s.prevailingWindDirectionDeg * 3.14159265f / 180.0f;
    const float windX = std::cos(windRad);
    const float windZ = std::sin(windRad);
    const float windSlope = dx * windX + dz * windZ; // positive = windward
    const float rainNoise = valueNoise2(x * scale * 1.1f - 23.0f,
                                        z * scale * 1.1f + 29.0f, s.seed + 131u);
    const float reliefBoost = s.orographicPrecipitation *
                              std::max(0.0f, out.elevationMeters -
                                                 s.waterLevelMeters) /
                              std::max(1.0f, s.reliefMeters) * 0.65f +
                              s.orographicPrecipitation * windSlope * 0.25f;
    out.precipitationMmPerYear = std::clamp(
        s.basePrecipitationMm * (0.55f + 0.85f * rainNoise) *
            (1.0f + reliefBoost) *
            (1.0f + 0.22f * (s.weatherIntensity - 0.35f)),
        20.0f, 6000.0f);
    out.seasonalPrecipVariation = std::clamp(
        0.25f + 0.25f * (1.0f - out.waterProximity) +
            0.15f * (detailNoise - 0.5f),
        0.05f, 0.80f);
    out.cloudCover = std::clamp(
        0.18f + 0.55f * (out.precipitationMmPerYear /
                         std::max(500.0f, s.basePrecipitationMm)) +
            0.22f * s.weatherIntensity,
        0.0f, 1.0f);
    // Sun exposure increases with elevation and decreases with cloud/steep
    // north-facing-ish slopes; terrain normal orientation from dz/dx.
    const float normalY = 1.0f / std::sqrt(1.0f + dx * dx + dz * dz);
    out.solarExposure = std::clamp(
        (1.0f - 0.55f * out.cloudCover) * (0.55f + 0.45f * normalY) *
            (0.75f + 0.25f * (1.0f - std::clamp(out.slope, 0.0f, 1.0f))) +
            0.08f,
        0.03f, 1.0f);

    out.soilDepth = std::clamp(
        s.baseSoilDepth * (0.55f + 0.55f * detailNoise) *
            (1.0f - 0.45f * std::clamp(out.slope, 0.0f, 1.0f)) *
            (1.0f - 0.35f * out.surfaceWaterFraction),
        0.03f, 1.5f);
    out.rockCoverage = std::clamp(
        s.baseRockCoverage + 0.50f * std::clamp(out.slope, 0.0f, 1.0f) +
            0.25f * (1.0f - detailNoise) * (1.0f - out.soilDepth),
        0.0f, 0.95f);

    // Hydrological coherence: runoff = precipitation excess over infiltration
    // (steepness/rock/low soil raise runoff); soil moisture stores remaining
    // precipitation plus local water proximity/diffusion.
    const float precipFraction = std::clamp(
        out.precipitationMmPerYear / 1400.0f, 0.0f, 1.2f);
    const float infiltration = (1.0f - 0.45f * std::clamp(out.slope, 0.0f, 1.0f)) *
                               (0.55f + 0.45f * out.soilDepth) *
                               (1.0f - 0.35f * out.rockCoverage);
    out.runoff = std::clamp(precipFraction * (1.0f - infiltration) *
                                (0.65f + 0.35f * out.surfaceWaterFraction) +
                                0.25f * out.surfaceWaterFraction,
                            0.0f, 1.5f);
    const float retained = precipFraction * infiltration;
    const float localStored =
        s.baseSoilMoisture + s.moistureDiffusion * out.waterProximity +
        s.moistureDiffusion * localNoise * 0.18f;
    out.soilMoisture = std::clamp(
        retained * 0.85f + localStored * (1.0f - 0.35f * out.rockCoverage) -
            out.runoff * 0.20f + out.surfaceWaterFraction * 0.22f -
            0.035f * std::max(0.0f, out.temperatureC - 28.0f),
        0.02f, 0.98f);
    out.soilFertility = std::clamp(
        0.28f + 0.40f * out.soilMoisture + 0.22f * detailNoise -
            0.18f * out.rockCoverage + 0.05f * out.surfaceWaterFraction,
        0.05f, 1.0f);
    out.precipitationIntensity = std::clamp(
        precipFraction * (0.55f + 0.55f * s.weatherIntensity) *
            (0.65f + 0.35f * out.cloudCover),
        0.0f, 1.5f);
    out.droughtStress = std::clamp(
        (0.32f - out.soilMoisture) / 0.32f * 0.9f +
            std::max(0.0f, out.temperatureC - 30.0f) * 0.025f,
        0.0f, 1.0f);

    const float tempFitness = std::clamp(
        1.0f - std::fabs(out.temperatureC - 17.0f) / 28.0f, 0.0f, 1.0f);
    out.vegetationSuitability = std::clamp(
        out.soilMoisture * (0.45f + 0.55f * out.soilFertility) *
            (1.0f - 0.75f * out.rockCoverage) * tempFitness *
            (0.55f + 0.45f * out.solarExposure) *
            (0.65f + 0.35f * (1.0f - out.droughtStress)) *
            (1.0f - 0.55f * out.surfaceWaterFraction),
        0.0f, 1.0f);
    return out;
}

BotanicalHabitatSample BotanicalEnvironmentalField::habitatAt(float x,
                                                              float z) const {
    return sample(x, z).toHabitatSample();
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::fromEnvironmentField(
    const EnvironmentFieldSample& s) {
    BotanicalEnvironmentalSample e;
    e.elevationMeters = s.elevationMeters;
    e.slope = s.slope;
    e.rockCoverage = s.rockExposure;
    e.soilDepth = std::clamp(s.soilDepthMeters / 1.5f, 0.03f, 1.5f);
    e.soilMoisture = s.moisture;
    if (s.climateAvailable) {
        const ClimateSample& c = s.climate;
        e.temperatureC = c.temperatureC;
        e.precipitationMmPerYear = c.precipitationMmPerYear;
        e.precipitationIntensity = c.precipitationMmPerHour;
        e.cloudCover = c.cloudCoverage;
        e.solarExposure = c.solarExposure;
        e.soilMoisture = std::clamp(
            s.moisture + c.soilMoisture * 0.55f + c.surfaceWetness * 0.25f,
            0.0f, 1.0f);
        e.runoff = std::clamp(c.rainfallRunoff + c.snowmeltRunoff, 0.0f, 1.5f);
    } else {
        e.temperatureC = 18.0f - 5.0f * std::clamp(s.slope, 0.0f, 1.0f);
        e.precipitationMmPerYear = 500.0f + 600.0f * e.soilMoisture;
        e.solarExposure = std::clamp(1.0f - 0.4f * s.slope, 0.1f, 1.0f);
    }
    if (s.hydrologyAvailable) {
        e.waterProximity = std::clamp(
            std::max(e.waterProximity, s.hydrology.waterProximity), 0.0f, 1.0f);
        const float water = s.hydrology.waterBody || s.hydrology.lake
                                ? 1.0f
                                : std::clamp(s.hydrology.hydrologyMoisture *
                                                 0.60f +
                                             (s.hydrology.wetland ? 0.35f : 0.0f),
                                             0.0f, 1.0f);
        e.surfaceWaterFraction = std::clamp(
            std::max(e.surfaceWaterFraction, water), 0.0f, 1.0f);
    }
    e.soilFertility = std::clamp(0.25f + 0.5f * e.soilMoisture, 0.05f, 1.0f);
    e.seasonalPrecipVariation = 0.35f;
    const float tempFitness = std::clamp(
        1.0f - std::fabs(e.temperatureC - 17.0f) / 30.0f, 0.0f, 1.0f);
    e.vegetationSuitability = std::clamp(
        e.soilMoisture * e.soilFertility * (1.0f - 0.7f * e.rockCoverage) *
            tempFitness * e.solarExposure,
        0.0f, 1.0f);
    e.droughtStress = std::clamp((0.3f - e.soilMoisture) / 0.3f, 0.0f, 1.0f);
    return e;
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::fromClimateSample(
    const ClimateSample& c, float elevationMeters, float slope,
    float rockCoverage) {
    BotanicalEnvironmentalSample e;
    e.elevationMeters = elevationMeters;
    e.slope = slope;
    e.temperatureC = c.temperatureC;
    e.precipitationMmPerYear = c.precipitationMmPerYear;
    e.precipitationIntensity = c.precipitationMmPerHour;
    e.cloudCover = c.cloudCoverage;
    e.solarExposure = c.solarExposure;
    e.soilMoisture = c.soilMoisture;
    e.runoff = std::clamp(c.rainfallRunoff + c.snowmeltRunoff, 0.0f, 1.5f);
    e.waterProximity = std::clamp(c.moistureAvailability, 0.0f, 1.0f);
    e.surfaceWaterFraction = std::clamp(c.surfaceWetness * 0.6f, 0.0f, 1.0f);
    e.rockCoverage = std::clamp(rockCoverage, 0.0f, 1.0f);
    e.soilDepth = std::clamp(1.0f - 0.5f * slope - 0.3f * rockCoverage, 0.05f,
                             1.0f);
    e.soilFertility = std::clamp(0.3f + 0.4f * e.soilMoisture +
                                     0.2f * c.relativeHumidity,
                                 0.05f, 1.0f);
    e.seasonalPrecipVariation = 0.35f;
    const float tempFitness = std::clamp(
        1.0f - std::fabs(e.temperatureC - 17.0f) / 30.0f, 0.0f, 1.0f);
    e.vegetationSuitability = std::clamp(
        e.soilMoisture * e.soilFertility * (1.0f - 0.7f * e.rockCoverage) *
            tempFitness * e.solarExposure,
        0.0f, 1.0f);
    e.droughtStress = std::clamp((0.3f - e.soilMoisture) / 0.3f, 0.0f, 1.0f);
    return e;
}

BotanicalEnvironmentalSample BotanicalEnvironmentalField::fromWorldChunk(
    const WorldGenerationChunkSample& s) {
    BotanicalEnvironmentalSample e;
    e.elevationMeters = s.elevationMeters;
    e.slope = s.slope;
    e.temperatureC = s.temperatureC;
    e.precipitationMmPerYear = s.precipitationMmPerYear;
    e.waterProximity = s.waterProximity;
    e.surfaceWaterFraction = s.waterBody ? 0.85f : std::clamp(s.wetland, 0.0f, 1.0f);
    e.soilMoisture = s.soilMoisture;
    e.soilFertility = s.organicMatter;
    e.rockCoverage = static_cast<float>(s.substrate) == 0u ? 0.1f : 0.25f;
    e.soilDepth = std::clamp(s.forestSoilPotential, 0.05f, 1.0f);
    e.solarExposure = std::clamp(1.0f - s.canopyCoverage * 0.7f, 0.15f, 1.0f);
    e.cloudCover = 0.35f;
    e.precipitationIntensity = 0.5f;
    e.seasonalPrecipVariation = 0.35f;
    e.runoff = std::clamp(e.precipitationMmPerYear / 1600.0f *
                              (0.3f + 0.6f * e.slope) +
                              e.surfaceWaterFraction * 0.25f,
                          0.0f, 1.5f);
    e.vegetationSuitability = std::clamp(s.canopyCoverage * 0.5f +
                                             s.grassCoverage * 0.5f,
                                         0.0f, 1.0f);
    e.droughtStress = std::clamp((0.3f - e.soilMoisture) / 0.3f, 0.0f, 1.0f);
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
