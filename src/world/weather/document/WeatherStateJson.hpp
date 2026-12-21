#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/WeatherState.hpp"

// JSON codec for the complete weather::State look. Used by `.vkweather`
// seasonal palettes so every visual field survives a document round-trip.
geojson::Value weatherStateToJson(const weather::State& state);
bool weatherStateFromJson(const geojson::Value& node,
                          weather::State& out,
                          std::string* error = nullptr);
bool weatherStateValidate(const weather::State& state,
                          std::string* error = nullptr);

std::string weatherAuroraTypeSlug(AuroraType type);
bool weatherAuroraTypeFromString(const std::string& text, AuroraType& out);
