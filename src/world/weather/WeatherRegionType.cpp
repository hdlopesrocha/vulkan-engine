#include "src/world/weather/WeatherRegionType.hpp"

#include <cctype>

const char* const kWeatherRegionTypeNames[kWeatherRegionTypeCount] = {
    "High Pressure", "Low Pressure", "Cold Front", "Warm Front",
    "Stationary Front", "Occluded Front", "Storm Cell", "Convective Cell",
    "Precipitation Region", "Wind Zone"};

const char* weatherRegionTypeName(WeatherRegionType type) {
    switch (type) {
        case WeatherRegionType::HighPressure: return "high-pressure";
        case WeatherRegionType::LowPressure: return "low-pressure";
        case WeatherRegionType::ColdFront: return "cold-front";
        case WeatherRegionType::WarmFront: return "warm-front";
        case WeatherRegionType::StationaryFront: return "stationary-front";
        case WeatherRegionType::OccludedFront: return "occluded-front";
        case WeatherRegionType::StormCell: return "storm-cell";
        case WeatherRegionType::ConvectiveCell: return "convective-cell";
        case WeatherRegionType::PrecipitationRegion: return "precipitation-region";
        case WeatherRegionType::WindZone: return "wind-zone";
        case WeatherRegionType::Count: break;
    }
    return "high-pressure";
}

const char* weatherRegionTypeDisplayName(WeatherRegionType type) {
    switch (type) {
        case WeatherRegionType::HighPressure: return "High Pressure";
        case WeatherRegionType::LowPressure: return "Low Pressure";
        case WeatherRegionType::ColdFront: return "Cold Front";
        case WeatherRegionType::WarmFront: return "Warm Front";
        case WeatherRegionType::StationaryFront: return "Stationary Front";
        case WeatherRegionType::OccludedFront: return "Occluded Front";
        case WeatherRegionType::StormCell: return "Storm Cell";
        case WeatherRegionType::ConvectiveCell: return "Convective Cell";
        case WeatherRegionType::PrecipitationRegion: return "Precipitation Region";
        case WeatherRegionType::WindZone: return "Wind Zone";
        case WeatherRegionType::Count: break;
    }
    return "High Pressure";
}

bool weatherRegionTypeFromString(const std::string& text,
                                 WeatherRegionType& out) {
    std::string key;
    for (unsigned char c : text) {
        if (c == ' ' || c == '_' || c == '-' || c == '\t') continue;
        key.push_back(static_cast<char>(std::tolower(c)));
    }
    if (key == "highpressure" || key == "high" || key == "0") {
        out = WeatherRegionType::HighPressure; return true;
    }
    if (key == "lowpressure" || key == "low" || key == "1") {
        out = WeatherRegionType::LowPressure; return true;
    }
    if (key == "coldfront" || key == "cold" || key == "2") {
        out = WeatherRegionType::ColdFront; return true;
    }
    if (key == "warmfront" || key == "warm" || key == "3") {
        out = WeatherRegionType::WarmFront; return true;
    }
    if (key == "stationaryfront" || key == "stationary" || key == "4") {
        out = WeatherRegionType::StationaryFront; return true;
    }
    if (key == "occludedfront" || key == "occluded" || key == "5") {
        out = WeatherRegionType::OccludedFront; return true;
    }
    if (key == "stormcell" || key == "storm" || key == "6") {
        out = WeatherRegionType::StormCell; return true;
    }
    if (key == "convectivecell" || key == "convection" || key == "convective" ||
        key == "7") {
        out = WeatherRegionType::ConvectiveCell; return true;
    }
    if (key == "precipitationregion" || key == "precipitation" ||
        key == "precip" || key == "rain" || key == "8") {
        out = WeatherRegionType::PrecipitationRegion; return true;
    }
    if (key == "windzone" || key == "wind" || key == "9") {
        out = WeatherRegionType::WindZone; return true;
    }
    return false;
}
