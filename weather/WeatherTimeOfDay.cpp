#include "WeatherTimeOfDay.hpp"

#include <algorithm>

#include <glm/glm.hpp>

#include "WeatherState.hpp"

namespace weather {
namespace {

// Time-of-day profiles move the sun and tint its light. The base season
// palette supplies the colour identity; these are the diurnal multipliers on
// top of it.
struct TimeOfDayProfile {
    float azimuthDeg;
    float elevationDeg;  // above the horizon
    float warmth;        // additive sky warmth (sunset reddening)
    float sunScale;      // multiplier on the season sun intensity
    glm::vec3 sunTint;   // multiplier on the season sun colour
    float starVisibility;
    float temperatureDelta; // air temperature offset (C)
};

constexpr TimeOfDayProfile kTimeOfDay[kTimeOfDayCount] = {
    // Dawn: low east sun, strong horizon warmth, stars still faintly visible.
    {90.0f, 3.0f, 0.55f, 0.85f, {1.00f, 0.72f, 0.48f}, 0.35f, -2.0f},
    // Morning: climbing east-southeast sun, almost neutral.
    {120.0f, 25.0f, 0.08f, 1.00f, {1.00f, 0.96f, 0.90f}, 0.0f, 0.0f},
    // Noon: high southern sun, maximum intensity and warmth.
    {180.0f, 72.0f, 0.00f, 1.05f, {1.00f, 1.00f, 1.00f}, 0.0f, 3.0f},
    // Afternoon: the engine's original default direction (225 deg, 35 deg).
    {225.0f, 35.0f, 0.00f, 1.00f, {1.00f, 1.00f, 1.00f}, 0.0f, 1.0f},
    // Sunset: low west sun, strongest warmth, twilight stars.
    {270.0f, 3.0f, 0.75f, 0.80f, {1.00f, 0.55f, 0.32f}, 0.40f, -1.0f},
    // Night: sun well below the horizon, cool moonlight, full star field.
    {300.0f, -35.0f, 0.00f, 0.08f, {0.55f, 0.68f, 1.00f}, 1.0f, -4.0f},
};

static_assert(sizeof(kTimeOfDay) / sizeof(kTimeOfDay[0]) == kTimeOfDayCount,
              "time-of-day table must match TimeOfDay::Count");

} // namespace

float applyTimeOfDay(TimeOfDay value, State& s) {
    const TimeOfDayProfile& tod =
        kTimeOfDay[std::clamp(static_cast<int>(value), 0, kTimeOfDayCount - 1)];

    s.sunAzimuthDeg = tod.azimuthDeg;
    s.sunElevationDeg = tod.elevationDeg;
    s.sunColor = glm::max(s.sunColor * tod.sunTint, glm::vec3(0.0f));
    s.sunIntensity = std::max(s.sunIntensity * tod.sunScale, 0.0f);
    s.skyWarmth = std::clamp(s.skyWarmth + tod.warmth, 0.0f, 1.0f);
    s.stars.intensity = std::max(s.stars.intensity * tod.starVisibility, 0.0f);
    // The Milky Way photo is already gated by the day factor in the shader, so
    // time of day must not zero its authored radiance (the Stars tab would
    // otherwise show 0 after selecting a daytime look). Weather still dims it.
    s.stars.mapIntensity = std::max(s.stars.mapIntensity, 0.0f);

    return tod.temperatureDelta;
}

} // namespace weather
