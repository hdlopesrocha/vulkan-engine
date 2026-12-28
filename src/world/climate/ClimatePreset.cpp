#include "src/world/climate/ClimatePreset.hpp"

#include "src/world/climate/ClimateConfig.hpp"

namespace {
bool equalIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        unsigned char ca = static_cast<unsigned char>(*a);
        unsigned char cb = static_cast<unsigned char>(*b);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + 32);
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}
} // namespace

ClimatePreset climatePresetFromName(const char* name) {
    if (!name) return ClimatePreset::Temperate;
    for (int i = 0; i < kClimatePresetCount; ++i) {
        if (equalIgnoreCase(name, kClimatePresetNames[i]))
            return static_cast<ClimatePreset>(i);
    }
    if (equalIgnoreCase(name, "med") || equalIgnoreCase(name, "mediterranean"))
        return ClimatePreset::Mediterranean;
    if (equalIgnoreCase(name, "temp") || equalIgnoreCase(name, "temperate"))
        return ClimatePreset::Temperate;
    if (equalIgnoreCase(name, "cont") ||
        equalIgnoreCase(name, "continental"))
        return ClimatePreset::Continental;
    if (equalIgnoreCase(name, "alpine")) return ClimatePreset::Alpine;
    if (equalIgnoreCase(name, "arid") || equalIgnoreCase(name, "desert"))
        return ClimatePreset::Arid;
    if (equalIgnoreCase(name, "humid") || equalIgnoreCase(name, "tropical"))
        return ClimatePreset::Humid;
    return ClimatePreset::Temperate;
}

const char* climatePresetName(ClimatePreset preset) {
    const int index = static_cast<int>(preset);
    if (index < 0 || index >= kClimatePresetCount)
        return kClimatePresetNames[1];
    return kClimatePresetNames[index];
}

void applyClimatePreset(ClimatePreset preset, ClimateConfig& config) {
    const int index = static_cast<int>(preset);
    if (index < 0 || index >= kClimatePresetCount)
        preset = ClimatePreset::Temperate;
    config.preset = preset;
    switch (preset) {
        case ClimatePreset::Mediterranean:
            config.latitudeDegrees = 38.0f;
            config.baseTemperatureC = 17.0f;
            config.seasonalTemperatureAmplitudeC = 8.0f;
            config.precipitationMmPerYear = 650.0f;
            config.precipitationIntensity = 1.0f;
            config.orographicStrength = 0.9f;
            config.rainShadowStrength = 0.8f;
            config.elevationPrecipitationGain = 0.22f;
            config.regionalMoisture = 0.48f;
            config.humidityBaseline = 0.58f;
            config.prevailingWindDirectionDeg = 240.0f;
            config.windIntensity = 5.5f;
            config.gustStrength = 0.35f;
            config.windShelterStrength = 0.62f;
            config.cloudCoverage = 0.32f;
            config.solarExposureStrength = 0.75f;
            config.snowAccumulation = 0.8f;
            config.snowMelt = 1.2f;
            config.snowlineOffsetMeters = 100.0f;
            config.seasonalPrecipitationAmplitude = 0.35f;
            config.weatherState = ClimateWeatherState::Clear;
            config.season = ClimateSeason::Summer;
            config.seasonTransition = 0.0f;
            break;
        case ClimatePreset::Temperate:
            config.latitudeDegrees = 45.0f;
            config.baseTemperatureC = 12.0f;
            config.seasonalTemperatureAmplitudeC = 10.0f;
            config.precipitationMmPerYear = 950.0f;
            config.precipitationIntensity = 1.0f;
            config.orographicStrength = 1.0f;
            config.rainShadowStrength = 0.75f;
            config.elevationPrecipitationGain = 0.25f;
            config.regionalMoisture = 0.58f;
            config.humidityBaseline = 0.65f;
            config.prevailingWindDirectionDeg = 250.0f;
            config.windIntensity = 6.0f;
            config.gustStrength = 0.35f;
            config.windShelterStrength = 0.65f;
            config.cloudCoverage = 0.45f;
            config.solarExposureStrength = 0.60f;
            config.snowAccumulation = 1.0f;
            config.snowMelt = 1.0f;
            config.snowlineOffsetMeters = 0.0f;
            config.seasonalPrecipitationAmplitude = 0.20f;
            config.weatherState = ClimateWeatherState::Clear;
            config.season = ClimateSeason::Summer;
            config.seasonTransition = 0.0f;
            break;
        case ClimatePreset::Continental:
            config.latitudeDegrees = 52.0f;
            config.baseTemperatureC = 8.0f;
            config.seasonalTemperatureAmplitudeC = 16.0f;
            config.precipitationMmPerYear = 550.0f;
            config.precipitationIntensity = 1.0f;
            config.orographicStrength = 0.9f;
            config.rainShadowStrength = 0.8f;
            config.elevationPrecipitationGain = 0.20f;
            config.regionalMoisture = 0.42f;
            config.humidityBaseline = 0.52f;
            config.prevailingWindDirectionDeg = 270.0f;
            config.windIntensity = 5.0f;
            config.gustStrength = 0.45f;
            config.windShelterStrength = 0.60f;
            config.cloudCoverage = 0.38f;
            config.solarExposureStrength = 0.65f;
            config.snowAccumulation = 1.2f;
            config.snowMelt = 0.9f;
            config.snowlineOffsetMeters = -150.0f;
            config.seasonalPrecipitationAmplitude = 0.30f;
            config.weatherState = ClimateWeatherState::Clear;
            config.season = ClimateSeason::Summer;
            config.seasonTransition = 0.0f;
            break;
        case ClimatePreset::Alpine:
            config.latitudeDegrees = 46.0f;
            config.baseTemperatureC = 4.0f;
            config.seasonalTemperatureAmplitudeC = 12.0f;
            config.precipitationMmPerYear = 1150.0f;
            config.precipitationIntensity = 1.0f;
            config.orographicStrength = 1.5f;
            config.rainShadowStrength = 1.15f;
            config.elevationPrecipitationGain = 0.35f;
            config.regionalMoisture = 0.62f;
            config.humidityBaseline = 0.68f;
            config.prevailingWindDirectionDeg = 290.0f;
            config.windIntensity = 8.0f;
            config.gustStrength = 0.55f;
            config.windShelterStrength = 0.72f;
            config.cloudCoverage = 0.50f;
            config.solarExposureStrength = 0.50f;
            config.snowAccumulation = 1.8f;
            config.snowMelt = 0.7f;
            config.snowlineOffsetMeters = -350.0f;
            config.seasonalPrecipitationAmplitude = 0.22f;
            config.weatherState = ClimateWeatherState::Clear;
            config.season = ClimateSeason::Winter;
            config.seasonTransition = 0.0f;
            break;
        case ClimatePreset::Arid:
            config.latitudeDegrees = 25.0f;
            config.baseTemperatureC = 22.0f;
            config.seasonalTemperatureAmplitudeC = 12.0f;
            config.precipitationMmPerYear = 160.0f;
            config.precipitationIntensity = 1.0f;
            config.orographicStrength = 0.55f;
            config.rainShadowStrength = 0.90f;
            config.elevationPrecipitationGain = 0.18f;
            config.regionalMoisture = 0.15f;
            config.humidityBaseline = 0.28f;
            config.prevailingWindDirectionDeg = 200.0f;
            config.windIntensity = 7.0f;
            config.gustStrength = 0.50f;
            config.windShelterStrength = 0.55f;
            config.cloudCoverage = 0.16f;
            config.solarExposureStrength = 0.90f;
            config.snowAccumulation = 0.3f;
            config.snowMelt = 1.5f;
            config.snowlineOffsetMeters = 600.0f;
            config.seasonalPrecipitationAmplitude = 0.18f;
            config.weatherState = ClimateWeatherState::Clear;
            config.season = ClimateSeason::Summer;
            config.seasonTransition = 0.0f;
            break;
        case ClimatePreset::Humid:
            config.latitudeDegrees = 3.0f;
            config.baseTemperatureC = 20.0f;
            config.seasonalTemperatureAmplitudeC = 7.0f;
            config.precipitationMmPerYear = 1800.0f;
            config.precipitationIntensity = 1.0f;
            config.orographicStrength = 1.1f;
            config.rainShadowStrength = 0.60f;
            config.elevationPrecipitationGain = 0.18f;
            config.regionalMoisture = 0.82f;
            config.humidityBaseline = 0.82f;
            config.prevailingWindDirectionDeg = 180.0f;
            config.windIntensity = 4.5f;
            config.gustStrength = 0.30f;
            config.windShelterStrength = 0.60f;
            config.cloudCoverage = 0.70f;
            config.solarExposureStrength = 0.45f;
            config.snowAccumulation = 0.7f;
            config.snowMelt = 1.3f;
            config.snowlineOffsetMeters = 400.0f;
            config.seasonalPrecipitationAmplitude = 0.15f;
            config.weatherState = ClimateWeatherState::Rain;
            config.season = ClimateSeason::Summer;
            config.seasonTransition = 0.0f;
            break;
        case ClimatePreset::Count:
        default:
            applyClimatePreset(ClimatePreset::Temperate, config);
            break;
    }
    config.temperatureOffsetC = 0.0f;
    config.waterMoistureInfluence = 0.35f;
    config.hydrologyInfluence = 0.65f;
    config.weatherTransitionSeconds = 2.5f;
}
