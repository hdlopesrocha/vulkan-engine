#pragma once

#include <cstdint>
#include <string>

#include "src/core/animation/AnimationSimulationConfig.hpp"
#include "src/core/animation/AnimationSimulationState.hpp"

// Deterministic fixed-step simulation clock and weather/wind/water/cloud/fog/
// snow/day-night state generator. It never reads wall-clock or render delta;
// state is a pure function of the fixed-step index and recorded seed.
class AnimationSimulationRuntime {
public:
    AnimationSimulationRuntime() = default;

    void configure(const AnimationSimulationConfig& config,
                   double frameDurationSeconds, uint64_t fallbackSeed = 0);
    void reset();
    // Reseek: reset and step from zero to the exact step count at/before time.
    void seekTo(double animationTimeSeconds);
    // Forward fixed-step advance (re-seeks if target is behind current time).
    void advanceTo(double animationTimeSeconds);
    void stepOnce();
    void applyWeatherOverride(bool enabled);
    void setWeatherPreset(const std::string& preset);
    void setSeason(const std::string& season);
    void setTimeOfDay(const std::string& timeOfDay);
    // Logical state restore from a checkpoint/state (must match step count).
    bool restoreState(const AnimationSimulationState& state);

    const AnimationSimulationConfig& config() const { return config_; }
    const AnimationSimulationState& state() const { return state_; }
    double fixedTimeStep() const { return fixedTimeStep_; }
    double simulationTime() const { return state_.simulationTime; }
    uint64_t stepCount() const { return state_.stepCount; }
    uint64_t seed() const { return seed_; }
    static double deterministicNoise(uint64_t seed, uint64_t step,
                                     const std::string& channel);

private:
    void recomputeState();
    void parseBaseConfig();

    AnimationSimulationConfig config_;
    AnimationSimulationState state_;
    double frameDurationSeconds_ = 1.0 / 30.0;
    double fixedTimeStep_ = 1.0 / 30.0;
    uint64_t seed_ = 0;
    double weatherVariation_ = 0.08;
    double dayNightSecondsPerDay_ = 0.0;
    double dayNightStartHour_ = 12.0;
    double dayNightRate_ = 1.0;
    bool dayNightEnabled_ = false;
    double baseRain_ = 0.0;
    double baseSnow_ = 0.0;
    double baseFogDensity_ = 4.0e-5;
    double baseCloudCoverage_ = 0.45;
    double baseWindSpeed_ = 0.75;
    double baseWindAmplitude_ = 16.0;
    double baseWaterWave_ = 1.0;
    double baseTemperature_ = 20.0;
};
