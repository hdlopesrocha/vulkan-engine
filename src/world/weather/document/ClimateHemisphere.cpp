#include "src/world/weather/document/ClimateHemisphere.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

const char* climateHemisphereName(ClimateHemisphere value) {
    const int index = std::clamp(static_cast<int>(value), 0,
                                 kClimateHemisphereCount - 1);
    return kClimateHemisphereNames[index];
}

bool climateHemisphereFromName(const std::string& name,
                               ClimateHemisphere& out) {
    const std::string n = lower(name);
    if (n == "north" || n == "northern" || n == "n") {
        out = ClimateHemisphere::Northern;
        return true;
    }
    if (n == "south" || n == "southern" || n == "s") {
        out = ClimateHemisphere::Southern;
        return true;
    }
    if (n == "equatorial" || n == "equator" || n == "eq") {
        out = ClimateHemisphere::Equatorial;
        return true;
    }
    return false;
}
