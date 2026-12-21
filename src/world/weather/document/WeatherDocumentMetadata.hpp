#pragma once

#include <optional>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/document/ClimateHemisphere.hpp"

// Identity, Koppen-Geiger classification and representative geographic
// metadata for one `.vkweather` climate profile.
struct WeatherDocumentMetadata {
    std::string id;
    std::string name;
    std::string description;
    std::string classificationSystem = "Koppen-Geiger";
    std::vector<std::string> classificationCodes;
    std::vector<std::string> regions;
    std::optional<double> latitudeDeg;
    std::optional<double> longitudeDeg;
    std::optional<double> elevationMeters;
    ClimateHemisphere hemisphere = ClimateHemisphere::Northern;
    double annualTemperatureMinC = 0.0;
    double annualTemperatureMaxC = 0.0;
    double annualPrecipitationMinMm = 0.0;
    double annualPrecipitationMaxMm = 0.0;
    std::string humidityCharacteristics;
    std::string characteristics;
    geojson::Value extraFields;

    WeatherDocumentMetadata();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherDocumentMetadata& out,
                         std::string* error = nullptr);
};
