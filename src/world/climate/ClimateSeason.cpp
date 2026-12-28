#include "src/world/climate/ClimateSeason.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
bool equalIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        unsigned char ca = static_cast<unsigned char>(*a);
        unsigned char cb = static_cast<unsigned char>(*b);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + 32);
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}
} // namespace

ClimateSeason climateSeasonFromName(const char* name) {
    if (!name) return ClimateSeason::Summer;
    for (int i = 0; i < kClimateSeasonCount; ++i) {
        if (equalIgnoreCase(name, kClimateSeasonNames[i]))
            return static_cast<ClimateSeason>(i);
    }
    if (equalIgnoreCase(name, "fall")) return ClimateSeason::Autumn;
    return ClimateSeason::Summer;
}

const char* climateSeasonName(ClimateSeason season) {
    const int index = static_cast<int>(season);
    if (index < 0 || index >= kClimateSeasonCount)
        return kClimateSeasonNames[1];
    return kClimateSeasonNames[index];
}

float wrapClimateSeasonPosition(float position) {
    if (!std::isfinite(position)) return 1.0f;
    const float count = static_cast<float>(kClimateSeasonCount);
    float wrapped = std::fmod(position, count);
    if (wrapped < 0.0f) wrapped += count;
    return std::clamp(wrapped, 0.0f, count - 1.0e-5f);
}
