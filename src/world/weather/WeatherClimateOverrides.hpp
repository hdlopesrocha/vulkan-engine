#pragma once

// Optional scalar climate overrides applied by WeatherSystem::write() on top
// of the seasonal/preset look. Used by the Phase 8 Open World climate
// integration so its controls remain authoritative while the existing weather
// system still owns transitions, sky/cloud/fog/water/wind/snow/foliage blocks.
struct WeatherClimateOverrides {
    bool enabled = false;
    float cloudCoverage = 0.45f;       // absolute [0,1]
    float windScale = 1.0f;            // multiplier on palette wind amplitude
    float temperatureOffsetC = 0.0f;   // °C shift applied to snow temperature
};
