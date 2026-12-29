#include "src/world/weather/WeatherEvolutionMode.hpp"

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

const char* weatherEvolutionModeName(WeatherEvolutionMode mode) {
    switch (mode) {
        case WeatherEvolutionMode::Disabled: return "disabled";
        case WeatherEvolutionMode::Natural: return "natural";
        case WeatherEvolutionMode::Assisted: return "assisted";
        case WeatherEvolutionMode::DirectOverride: return "direct-override";
        case WeatherEvolutionMode::Count: break;
    }
    return "disabled";
}

const char* weatherEvolutionModeDisplayName(WeatherEvolutionMode mode) {
    switch (mode) {
        case WeatherEvolutionMode::Disabled: return "Disabled";
        case WeatherEvolutionMode::Natural: return "Natural";
        case WeatherEvolutionMode::Assisted: return "Assisted";
        case WeatherEvolutionMode::DirectOverride: return "Direct Override";
        case WeatherEvolutionMode::Count: break;
    }
    return "Disabled";
}

bool weatherEvolutionModeFromString(const std::string& text,
                                    WeatherEvolutionMode& out) {
    const std::string key = normalize(text);
    if (key == "disabled" || key == "off" || key == "0") {
        out = WeatherEvolutionMode::Disabled;
        return true;
    }
    if (key == "natural" || key == "on" || key == "1") {
        out = WeatherEvolutionMode::Natural;
        return true;
    }
    if (key == "assisted" || key == "2") {
        out = WeatherEvolutionMode::Assisted;
        return true;
    }
    if (key == "directoverride" || key == "override" || key == "direct" ||
        key == "3") {
        out = WeatherEvolutionMode::DirectOverride;
        return true;
    }
    return false;
}
