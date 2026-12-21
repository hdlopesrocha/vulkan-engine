#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/WeatherState.hpp"
#include "src/world/weather/document/DailyCycleSample.hpp"
#include "src/world/weather/document/MonthlyClimateSample.hpp"
#include "src/world/weather/document/WeatherAstronomyConfig.hpp"
#include "src/world/weather/document/WeatherAuroraConfig.hpp"
#include "src/world/weather/document/WeatherDistribution.hpp"
#include "src/world/weather/document/WeatherDocumentMetadata.hpp"
#include "src/world/weather/document/WeatherEventDefinition.hpp"
#include "src/world/weather/document/WeatherSeasonalPhase.hpp"
#include "src/world/weather/document/WeatherSimulationProfile.hpp"

// Standalone, versioned, Vulkan-free `.vkweather` climate document. It models
// twelve-month climatology, custom seasonal phases with complete weather::State
// palettes, weather distributions/events, daily cycle, astronomy, aurora
// suitability and simulation recommendations. Generated geometry, GPU payloads
// and scene topology are forbidden.
class WeatherDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-weather";

    int formatVersion = kFormatVersion;
    WeatherDocumentMetadata metadata;
    std::array<MonthlyClimateSample, 12> monthly{};
    int defaultYear = 2026;
    int defaultMonth = 6;
    int defaultDay = 21;
    double defaultHour = 12.0;
    std::vector<WeatherSeasonalPhase> seasonalPhases;
    std::map<std::string, weather::State> seasonalPalettes;
    WeatherDistribution weatherDistribution;
    std::vector<WeatherEventDefinition> weatherEvents;
    std::vector<DailyCycleSample> dailyCycle;
    WeatherAstronomyConfig astronomy;
    WeatherAuroraConfig aurora;
    WeatherSimulationProfile simulation;
    geojson::Value extraFields;

    WeatherDocument();

    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    uint64_t contentHash() const;

    const WeatherSeasonalPhase* findPhase(int month, int day) const;
    const WeatherSeasonalPhase* findPhaseByName(const std::string& name) const;
    const weather::State* findPalette(const std::string& name) const;
    const WeatherDistribution& distributionFor(const WeatherSeasonalPhase& phase) const;
    const WeatherDocumentMetadata& meta() const { return metadata; }
};
