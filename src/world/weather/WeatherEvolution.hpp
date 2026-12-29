#pragma once

#include <cstdint>

#include "src/world/weather/CloudDynamicsSettings.hpp"
#include "src/world/weather/WeatherEvolutionSettings.hpp"
#include "src/world/weather/WeatherEvolutionStage.hpp"
#include "src/world/weather/WeatherEvolutionState.hpp"

// Deterministic fixed-step atmospheric and cloud-evolution model. Owned by the
// scene WeatherSystem (not a second weather system): updates low-order
// atmospheric conditions, cloud water/development, fronts, storm cell,
// precipitation potential and wind from authored boundary conditions and
// climate forcing, and writes the renderer-facing CloudDynamicsSettings.
class WeatherEvolution {
public:
    WeatherEvolution();

    // Applies settings (sanitised) and resets the state to the initial
    // conditions implied by them (surface/cloud/front/storm initialisation).
    void configure(const WeatherEvolutionSettings& settings);
    void reset();
    WeatherEvolutionSettings& settings() { return settings_; }
    const WeatherEvolutionSettings& settings() const { return settings_; }
    WeatherEvolutionState& state() { return state_; }
    const WeatherEvolutionState& state() const { return state_; }

    // Advances by realDeltaSeconds scaled by settings.timeScale in deterministic
    // fixed steps. Pauses when the mode is Disabled or paused=true. Forcing
    // supplies ambient temperature (C), ambient humidity (0..1), wind vector
    // (m/s) and day factor (0..1). Large frame gaps are bounded by maxSubSteps.
    void update(float realDeltaSeconds, float ambientTempC,
                float ambientHumidity, float windX, float windZ,
                float dayFactor, bool paused = false);

    // Writes the current renderer snapshot (enabled = mode != Disabled).
    void writeCloudDynamics(CloudDynamicsSettings& out) const;

    // Classification recomputed after each fixed step.
    void updateStage();
    WeatherEvolutionStage stage() const { return state_.stage; }

private:
    float nextRandom();
    void step(float h, float ambientTempC, float ambientHumidity,
              float windX, float windZ, float dayFactor);

    WeatherEvolutionSettings settings_;
    WeatherEvolutionState state_;
};
