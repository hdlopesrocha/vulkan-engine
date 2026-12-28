#pragma once

// Continuous four-state seasonal model used by the Phase 8 spatial climate
// field. The integer season is the authored peak; continuous positions in
// [0,4) interpolate Spring(0), Summer(1), Autumn(2), Winter(3) and wrap back
// to Spring. Southern-hemisphere temperature/solar geometry is derived from
// ClimateConfig::latitudeDegrees, not from a separate season enum.
enum class ClimateSeason { Spring = 0, Summer, Autumn, Winter, Count };

inline constexpr const char* kClimateSeasonNames[] = {
    "Spring", "Summer", "Autumn", "Winter"};
inline constexpr int kClimateSeasonCount =
    static_cast<int>(ClimateSeason::Count);

ClimateSeason climateSeasonFromName(const char* name);
const char* climateSeasonName(ClimateSeason season);
float wrapClimateSeasonPosition(float position);
