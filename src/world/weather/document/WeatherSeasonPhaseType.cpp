#include "src/world/weather/document/WeatherSeasonPhaseType.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::string compact(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (c == ' ' || c == '_' || c == '-') continue;
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}
} // namespace

const char* weatherSeasonPhaseTypeName(WeatherSeasonPhaseType value) {
    return kWeatherSeasonPhaseTypeNames[std::clamp(static_cast<int>(value), 0,
                                                   kWeatherSeasonPhaseTypeCount - 1)];
}

bool weatherSeasonPhaseTypeFromName(const std::string& name,
                                    WeatherSeasonPhaseType& out) {
    const std::string key = compact(name);
    for (int i = 0; i < kWeatherSeasonPhaseTypeCount; ++i) {
        if (key == compact(kWeatherSeasonPhaseTypeNames[i])) {
            out = static_cast<WeatherSeasonPhaseType>(i);
            return true;
        }
    }
    return false;
}
