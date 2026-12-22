#include "src/world/weather/PrecipitationKind.hpp"

#include <cctype>
#include <string>

namespace {
bool sameName(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        const char ca = static_cast<char>(std::tolower(static_cast<unsigned char>(*a)));
        const char cb = static_cast<char>(std::tolower(static_cast<unsigned char>(*b)));
        if (ca == ' ' || ca == '_' || ca == '-') { ++a; continue; }
        if (cb == ' ' || cb == '_' || cb == '-') { ++b; continue; }
        if (ca != cb) return false;
        ++a; ++b;
    }
    while (*a == ' ' || *a == '_' || *a == '-') ++a;
    while (*b == ' ' || *b == '_' || *b == '-') ++b;
    return *a == '\0' && *b == '\0';
}
} // namespace

namespace weather {

int precipitationKindFromString(const char* text) {
    if (!text || !*text) return -1;
    for (int i = 0; i < kPrecipitationKindCount; ++i) {
        if (sameName(text, kPrecipitationKindNames[i]) ||
            sameName(text, kPrecipitationKindDisplayNames[i])) {
            return i;
        }
    }
    const std::string s(text);
    if (sameName(s.c_str(), "none") || sameName(s.c_str(), "clear") ||
        sameName(s.c_str(), "dry")) return static_cast<int>(PrecipitationKind::NoRain);
    if (sameName(s.c_str(), "light")) return static_cast<int>(PrecipitationKind::LightRain);
    if (sameName(s.c_str(), "moderate") || sameName(s.c_str(), "rain") ||
        sameName(s.c_str(), "storm"))
        return static_cast<int>(PrecipitationKind::ModerateRain);
    if (sameName(s.c_str(), "heavy")) return static_cast<int>(PrecipitationKind::HeavyRain);
    if (sameName(s.c_str(), "torrential")) return static_cast<int>(PrecipitationKind::TorrentialRain);
    if (sameName(s.c_str(), "thunder")) return static_cast<int>(PrecipitationKind::Thunderstorm);
    if (sameName(s.c_str(), "severe")) return static_cast<int>(PrecipitationKind::SevereThunderstorm);
    return -1;
}

} // namespace weather
