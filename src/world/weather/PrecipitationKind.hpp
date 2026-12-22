#pragma once

// Precipitation intensity/weather condition selector layered on top of the
// existing seven weather presets. Existing .vkweather documents and
// weather::Preset ids stay unchanged; this enum adds the finer rain/drizzle/
// thunderstorm conditions exposed by the Weather UI and headless overrides.
namespace weather {

enum class PrecipitationKind : int {
    NoRain = 0,
    Drizzle,
    LightRain,
    ModerateRain,
    HeavyRain,
    TorrentialRain,
    Thunderstorm,
    SevereThunderstorm,
    Count
};

inline constexpr const char* kPrecipitationKindNames[] = {
    "NoRain", "Drizzle", "LightRain", "ModerateRain", "HeavyRain",
    "TorrentialRain", "Thunderstorm", "SevereThunderstorm"};
inline constexpr const char* kPrecipitationKindDisplayNames[] = {
    "No rain", "Drizzle", "Light rain", "Moderate rain", "Heavy rain",
    "Torrential rain", "Thunderstorm", "Severe thunderstorm"};
inline constexpr int kPrecipitationKindCount =
    static_cast<int>(PrecipitationKind::Count);

// Case-insensitive name/id parser (accepts display names too), -1 when unknown.
int precipitationKindFromString(const char* text);
inline PrecipitationKind precipitationKindFromIndex(int index) {
    if (index < 0 || index >= kPrecipitationKindCount)
        return PrecipitationKind::NoRain;
    return static_cast<PrecipitationKind>(index);
}

} // namespace weather
