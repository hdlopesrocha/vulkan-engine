#include "src/world/weather/AtmosphereScaleMode.hpp"

#include <cctype>

namespace {
std::string normalize(const std::string& text) {
    std::string key;
    for (unsigned char c : text) {
        if (c == ' ' || c == '_' || c == '-' || c == '\t') continue;
        key.push_back(static_cast<char>(std::tolower(c)));
    }
    return key;
}
} // namespace

const char* atmosphereScaleModeName(AtmosphereScaleMode mode) {
    switch (mode) {
        case AtmosphereScaleMode::LocalWorld: return "local";
        case AtmosphereScaleMode::PlanetScale: return "planet";
        case AtmosphereScaleMode::Count: break;
    }
    return "local";
}

const char* atmosphereScaleModeDisplayName(AtmosphereScaleMode mode) {
    switch (mode) {
        case AtmosphereScaleMode::LocalWorld: return "Local World";
        case AtmosphereScaleMode::PlanetScale: return "Planet Scale";
        case AtmosphereScaleMode::Count: break;
    }
    return "Local World";
}

bool atmosphereScaleModeFromString(const std::string& text,
                                   AtmosphereScaleMode& out) {
    const std::string key = normalize(text);
    if (key == "local" || key == "localworld" || key == "flat" || key == "0") {
        out = AtmosphereScaleMode::LocalWorld;
        return true;
    }
    if (key == "planet" || key == "planetscale" || key == "planetary" ||
        key == "spherical" || key == "1") {
        out = AtmosphereScaleMode::PlanetScale;
        return true;
    }
    return false;
}
