#include "src/world/planetary/EarthWeatherState.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

namespace {

std::string normalized(const char* text) {
    if (!text) return {};
    std::string out;
    for (const char* p = text; *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (!std::isalnum(c)) continue;
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

} // namespace

const char* earthWeatherStateName(EarthWeatherState state) {
    switch (state) {
        case EarthWeatherState::Clear: return "Clear";
        case EarthWeatherState::ThinClouds: return "Thin Cloud Cover";
        case EarthWeatherState::DenseClouds: return "Dense Cloud Cover";
        case EarthWeatherState::Storm: return "Storm System";
        case EarthWeatherState::RainBearing: return "Rain-Bearing Clouds";
        case EarthWeatherState::Haze: return "Atmospheric Haze";
        case EarthWeatherState::SunriseSunset: return "Sunrise/Sunset Scattering";
        case EarthWeatherState::Night: return "Night-Side Illumination";
        default: return "Clear";
    }
}

const char* earthWeatherStateSlug(EarthWeatherState state) {
    switch (state) {
        case EarthWeatherState::Clear: return "clear";
        case EarthWeatherState::ThinClouds: return "thin";
        case EarthWeatherState::DenseClouds: return "dense";
        case EarthWeatherState::Storm: return "storm";
        case EarthWeatherState::RainBearing: return "rain";
        case EarthWeatherState::Haze: return "haze";
        case EarthWeatherState::SunriseSunset: return "sunrise-sunset";
        case EarthWeatherState::Night: return "night";
        default: return "clear";
    }
}

bool earthWeatherStateFromString(const char* text, EarthWeatherState& out) {
    const std::string key = normalized(text);
    if (key.empty()) return false;
    if (key == "clear" || key == "clearsky") { out = EarthWeatherState::Clear; return true; }
    if (key == "thin" || key == "thinclouds" || key == "thincloudcover") {
        out = EarthWeatherState::ThinClouds; return true;
    }
    if (key == "dense" || key == "denseclouds" || key == "densecloudcover" ||
        key == "overcast") {
        out = EarthWeatherState::DenseClouds; return true;
    }
    if (key == "storm" || key == "stormsystem" || key == "thunderstorm") {
        out = EarthWeatherState::Storm; return true;
    }
    if (key == "rain" || key == "rainbearing" || key == "rainbearingclouds") {
        out = EarthWeatherState::RainBearing; return true;
    }
    if (key == "haze" || key == "atmospheric haze" || key == "atmospherichaze") {
        out = EarthWeatherState::Haze; return true;
    }
    if (key == "sunrise" || key == "sunset" || key == "sunrisesunset" ||
        key == "sunrisesunsetscattering" || key == "goldenhour") {
        out = EarthWeatherState::SunriseSunset; return true;
    }
    if (key == "night" || key == "nightside" || key == "nightsideillumination") {
        out = EarthWeatherState::Night; return true;
    }
    return false;
}
