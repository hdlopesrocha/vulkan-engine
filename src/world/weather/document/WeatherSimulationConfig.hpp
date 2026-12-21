#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-owned weather simulation clock configuration. dayDurationMinutes is
// the real-world duration of one complete 24-simulated-hour day (default
// exactly 24 minutes); simulationSpeed is an independent multiplier. Both
// persist per scene and are never overwritten by climate selection.
struct WeatherSimulationConfig {
    static constexpr float kDefaultDayDurationMinutes = 24.0f;
    static constexpr float kMinDayDurationMinutes = 1.0f;
    static constexpr float kMaxDayDurationMinutes = 1440.0f;
    static constexpr float kDefaultSimulationSpeed = 1.0f;
    static constexpr uint64_t kDefaultSeed = 12345ull;

    float dayDurationMinutes = kDefaultDayDurationMinutes;
    float simulationSpeed = kDefaultSimulationSpeed;
    uint64_t seed = kDefaultSeed;
    int startYear = 2026;
    int startMonth = 6;
    int startDay = 21;
    double startHour = 12.0;

    static bool isLeapYear(int year);
    static int daysInMonth(int year, int month);
    static int daysInYear(int year);
    bool validDate() const;
    void clamp();
    bool validate(std::string* error = nullptr) const;
    double simulatedSecondsPerRealSecond() const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherSimulationConfig& out,
                         std::string* error = nullptr);
};
