#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/weather/WeatherClimateSnapshot.hpp"
#include "src/world/weather/WeatherPreset.hpp"
#include "src/world/weather/WeatherState.hpp"
#include "src/world/weather/document/WeatherDocument.hpp"
#include "src/world/weather/document/WeatherSimulationConfig.hpp"

// Deterministic per-scene climate simulation: civil date/time clock with
// configurable day duration and independent simulation speed, monthly/daily
// meteorology, seasonal phases, seeded weather-event scheduler, solar
// astronomy and climate-aware aurora events. It owns no renderer resources.
class WeatherSimulation {
public:
    WeatherSimulation();

    void setProfile(const WeatherDocument& profile);
    void invalidateProfile();
    void reset(const WeatherDocument& profile);
    void resetClock();
    const WeatherDocument* profile() const { return profile_; }

    void applyConfig(const WeatherSimulationConfig& config);
    const WeatherSimulationConfig& config() const { return config_; }
    WeatherSimulationConfig& config() { return config_; }
    float dayDurationMinutes() const { return config_.dayDurationMinutes; }
    void setDayDurationMinutes(float minutes);
    float simulationSpeed() const { return config_.simulationSpeed; }
    void setSimulationSpeed(float speed);
    uint64_t seed() const { return config_.seed; }
    void setSeed(uint64_t seed);
    double simulatedSecondsPerRealSecond() const {
        return config_.simulatedSecondsPerRealSecond();
    }

    bool paused() const { return paused_; }
    void setPaused(bool paused) { paused_ = paused; }
    void pause() { paused_ = true; }
    void resume() { paused_ = false; }
    bool autoAdvance() const { return autoAdvance_; }
    void setAutoAdvance(bool value) { autoAdvance_ = value; }
    bool autoWeather() const { return autoWeather_; }
    void setAutoWeather(bool value) { autoWeather_ = value; }
    bool autoAstronomy() const { return autoAstronomy_; }
    void setAutoAstronomy(bool value) { autoAstronomy_ = value; }
    bool manualWeatherOverride() const { return manualWeatherOverride_; }
    void setManualWeatherOverride(bool value);
    void setManualPreset(weather::Preset preset);
    weather::Preset manualPreset() const { return manualPreset_; }
    void returnToAutomaticWeather();
    bool manualAuroraOverride() const { return manualAuroraOverride_; }
    void setManualAuroraOverride(bool value) { manualAuroraOverride_ = value; }

    void advance(double realDeltaSeconds, const WeatherDocument& profile);
    double simulatedSeconds() const { return elapsedSimulatedSeconds_; }
    double simulatedHours() const { return elapsedSimulatedSeconds_ / 3600.0; }
    double absoluteSimulatedSeconds() const;
    int year() const { return year_; }
    int month() const { return month_; }
    int day() const { return day_; }
    double hour() const { return hour_; }
    void setDate(int year, int month, int day);
    void setTime(double hour, double minute = 0.0, double second = 0.0);
    void restoreClockState(int year, int month, int day, double hour,
                           double elapsedSimulatedSeconds);

    WeatherClimateSnapshot evaluate(const WeatherDocument& profile) const;
    WeatherClimateSnapshot snapshot(const WeatherDocument& profile) const {
        return evaluate(profile);
    }

private:
    struct WeatherEpisode {
        double start = 0.0;
        double end = 0.0;
        int preset = 1;
        float intensity = 0.5f;
    };
    struct SpecialEpisode {
        double start = 0.0;
        double end = 0.0;
        int definitionIndex = 0;
        float intensity = 1.0f;
    };
    struct AuroraEpisode {
        double start = 0.0;
        double end = 0.0;
        float level = 1.0f;
    };

    void rebuildSchedule(const WeatherDocument& profile) const;
    void ensureSchedule(const WeatherDocument& profile) const;
    double absoluteFromCivil(int year, int month, int day, double hour) const;
    void civilFromAbsolute(double absoluteSeconds, int& year, int& month,
                           int& day, double& hour) const;

    WeatherSimulationConfig config_;
    const WeatherDocument* profile_ = nullptr;
    int year_ = 2026;
    int month_ = 6;
    int day_ = 21;
    double hour_ = 12.0;
    double elapsedSimulatedSeconds_ = 0.0;
    bool paused_ = false;
    bool autoAdvance_ = true;
    bool autoWeather_ = true;
    bool autoAstronomy_ = true;
    bool manualWeatherOverride_ = false;
    weather::Preset manualPreset_ = weather::Preset::PartlyCloudy;
    bool manualAuroraOverride_ = false;

    mutable bool cacheValid_ = false;
    mutable const WeatherDocument* cachedProfile_ = nullptr;
    mutable int cachedYear_ = 0;
    mutable uint64_t cachedSeed_ = 0;
    mutable std::vector<WeatherEpisode> episodes_;
    mutable std::vector<SpecialEpisode> specialEpisodes_;
    mutable std::vector<AuroraEpisode> auroraEpisodes_;
};
