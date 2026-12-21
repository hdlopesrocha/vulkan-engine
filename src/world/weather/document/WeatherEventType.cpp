#include "src/world/weather/document/WeatherEventType.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
std::string compact(const std::string& s) {
    std::string out;
    for (char c : lower(s)) if (c != ' ' && c != '_' && c != '-') out.push_back(c);
    return out;
}
} // namespace

const char* weatherEventTypeName(WeatherEventType value) {
    return kWeatherEventTypeNames[std::clamp(static_cast<int>(value), 0,
                                             kWeatherEventTypeCount - 1)];
}

bool weatherEventTypeFromName(const std::string& name, WeatherEventType& out) {
    const std::string key = compact(name);
    for (int i = 0; i < kWeatherEventTypeCount; ++i) {
        if (key == compact(kWeatherEventTypeNames[i])) {
            out = static_cast<WeatherEventType>(i);
            return true;
        }
    }
    return false;
}
