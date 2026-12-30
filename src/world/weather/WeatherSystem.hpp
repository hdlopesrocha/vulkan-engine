#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/lighting/DirectionalLight.hpp"
#include "src/core/types/WaterSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/LightningRuntime.hpp"
#include "src/world/weather/PrecipitationKind.hpp"
#include "src/world/weather/PrecipitationSettings.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/SnowSettings.hpp"
#include "src/world/weather/WeatherPreset.hpp"
#include "src/world/weather/WeatherSeason.hpp"
#include "src/world/weather/WeatherClimateOverrides.hpp"
#include "src/world/weather/WeatherState.hpp"
#include "src/world/weather/WeatherTimeOfDay.hpp"
#include "src/world/weather/WindSettings.hpp"
#include "src/world/weather/WeatherClimateSnapshot.hpp"
#include "src/world/weather/WeatherSimulation.hpp"
#include "src/world/weather/WeatherEvolution.hpp"
#include "src/world/weather/WeatherLabModel.hpp"
#include "src/world/weather/WeatherScenario.hpp"
#include "src/world/weather/document/WeatherDocument.hpp"
#include "src/world/weather/document/WeatherProfileReference.hpp"
#include "src/world/weather/document/WeatherSimulationConfig.hpp"

namespace lighting { class LightCollection; }

namespace weather {

// Scene-owned weather/season/time-of-day driver (one instance per Scene).
//
// The system owns the authored season palettes and the active
// Season/Preset/TimeOfDay selection. On configure()/first rebindTargets() it
// initialises the palettes from the built-in defaults; applyImmediately() /
// apply() then push a look into the live settings blocks:
//
//   DirectionalLight   sun direction, colour, intensity
//   SkySettings        day/night gradient, star field, Milky Way photo, moon
//   CloudSettings      per-tier coverage/density, tint, exposure, lighting
//   AtmosphereSettings fog colour/density, scattering terms
//   WaterSettings      tint/caustic/reflection multipliers over every layer
//   WindSettings       peak fBm speed and temporal evolution
//   SnowSettings       live ground-snow block (temperature/amount/slope)
//   DustSettings       live ground flying-dust block (procedural volume)
//
// A change to the selection blends every driven field over
// `transitionSeconds`; manual edits made through the individual weather tabs
// are left alone once a transition finishes. The edited `State` itself is the
// single source of truth for a season look: the widget writes to the palette
// in place and calls notifySeasonEdited().
class WeatherSystem {
public:
    struct Targets {
        // The active scene's collection. Weather drives its first directional
        // light, resolved under the collection lock on every capture/write so
        // creating, deleting or replacing lights can never leave a dangling
        // target behind.
        lighting::LightCollection* lights = nullptr;
        SkySettings* sky = nullptr;
        CloudSettings* clouds = nullptr;
        AtmosphereSettings* atmosphere = nullptr;
        // Every water layer receives the colour/caustic/reflection of the
        // active look. Null/empty is allowed (headless or no water layer).
        std::vector<WaterSettings>* water = nullptr;
        // Shared src/world/vegetation/cloud/particle wind field. Weather drives the
        // peak fBm speed and the temporal evolution; every other wind term
        // stays authored by the Wind widget. Null is allowed (headless or no
        // vegetation renderer).
        WindSettings* wind = nullptr;
        // Called after the water vector was modified, so the app re-uploads
        // the per-layer GPU parameters (WaterRenderer::updateGPUParamsForLayer).
        std::function<void()> onWaterChanged;
    };

    WeatherSystem() = default;
    explicit WeatherSystem(Targets targets);

    // Binds the live settings and (re)initialises the built-in season
    // palettes. Does not write to the targets; call applyImmediately() for the
    // initial look.
    void configure(Targets targets);

    // Rebinds the live targets (scene switch/reload). Keeps the authored
    // season palettes and selection state; initializes them on the first bind.
    // Cancels any in-flight transition so the incoming scene's independent
    // environment is not overwritten by the outgoing scene's blend.
    void rebindTargets(Targets targets);

    bool enabled() const { return enabled_; }
    void setEnabled(bool value);
    bool transitioning() const { return transitioning_; }
    float transitionProgress() const { return transitionT_; }

    Season season() const { return season_; }
    // Continuous 0..kSeasonCount position: 0 Spring, 1 Summer, 2 Autumn,
    // 3 Winter, wrapping back to Spring. Integer values are the authored
    // season peaks selected by the season buttons; intermediate values blend
    // the adjacent season palettes.
    float seasonScroll() const { return seasonScroll_; }
    Preset preset() const { return preset_; }
    TimeOfDay timeOfDay() const { return timeOfDay_; }

    // Selection changes start a transition when enabled. setSeason snaps the
    // season scroll to that season's peak; setSeasonScroll blends immediately
    // so dragging the single scroll control follows the pointer.
    void setSeason(Season value);
    void setSeasonScroll(float value);
    void setPreset(Preset value);
    void setTimeOfDay(TimeOfDay value);

    // Headless validation overrides: VULKAN_SEASON / VULKAN_WEATHER /
    // VULKAN_TIME select a look, and VULKAN_SNOW* / VULKAN_AURORA* /
    // VULKAN_DUST* tune the live snow, aurora and dust blocks.
    // VULKAN_AURORA_TYPE selects the aurora pattern by name or id.
    // Applies the selection immediately (no transition) and logs one line.
    void applyEnvOverrides();

    void setTransitionSeconds(float seconds);
    float transitionSeconds() const { return transitionSeconds_; }

    // ── Climate profile and deterministic simulation ────────────────────
    // `applyWeatherProfile` attaches a validated `.vkweather` document to this
    // scene. resetClock=true uses the scene simulation configuration's start
    // date/time (initial scene load); false changes climate while preserving
    // day duration, speed, civil date/time, seed, pause and event progress.
    bool applyWeatherProfile(const WeatherDocument& document,
                             const WeatherProfileReference& reference,
                             const WeatherSimulationConfig& config,
                             bool resetClock = true,
                             std::string* error = nullptr,
                             bool applyLook = true);
    void clearWeatherProfile();
    bool hasWeatherProfile() const { return weatherProfileLoaded_; }
    const WeatherDocument* weatherDocument() const {
        return weatherProfileLoaded_ ? &weatherDocument_ : nullptr;
    }
    const WeatherProfileReference& weatherProfileReference() const {
        return weatherProfileReference_;
    }
    const std::string& weatherProfilePath() const { return weatherProfilePath_; }
    void setWeatherProfilePath(std::string path) {
        weatherProfilePath_ = std::move(path);
    }
    WeatherSimulation& weatherSimulation() { return simulation_; }
    const WeatherSimulation& weatherSimulation() const { return simulation_; }

    // Derived climate/meteorology/astronomy/aurora readout at the current
    // simulated time. Re-evaluated lazily when state changes.
    const WeatherClimateSnapshot& climateSnapshot() const;

    float dayDurationMinutes() const { return simulation_.dayDurationMinutes(); }
    void setDayDurationMinutes(float minutes);
    float simulationSpeed() const { return simulation_.simulationSpeed(); }
    void setSimulationSpeed(float speed);
    uint64_t simulationSeed() const { return simulation_.seed(); }
    void setSimulationSeed(uint64_t seed);
    bool simulationPaused() const { return simulation_.paused(); }
    void setSimulationPaused(bool paused);
    void pauseSimulation() { setSimulationPaused(true); }
    void resumeSimulation() { setSimulationPaused(false); }
    void resetSimulation();
    bool autoAdvance() const { return simulation_.autoAdvance(); }
    void setAutoAdvance(bool value);
    bool autoWeather() const { return simulation_.autoWeather(); }
    void setAutoWeather(bool value);
    bool autoAstronomy() const { return simulation_.autoAstronomy(); }
    void setAutoAstronomy(bool value);
    bool manualWeatherOverride() const { return simulation_.manualWeatherOverride(); }
    void setManualWeatherOverride(bool value);
    void returnToAutomaticWeather();
    bool manualAuroraOverride() const { return simulation_.manualAuroraOverride(); }
    void setManualAuroraOverride(bool value);
    void setSimulatedDate(int year, int month, int day);
    void setSimulatedTime(double hour, double minute = 0.0, double second = 0.0);
    double simulatedSeconds() const { return simulation_.simulatedSeconds(); }
    bool exportCurrentAsWeatherDocument(const std::string& id,
                                        const std::string& name,
                                        WeatherDocument& out) const;

    // Complete authored weather-system state for the scene bundle. Targets are
    // borrowed live pointers and are deliberately not serialized; the live
    // blocks are restored/rebound after scene activation.
    void save(std::ostream& out) const;
    bool load(std::istream& in);

    // Recompute the target from Season + Preset + TimeOfDay and start (or
    // skip) the blend. applyImmediately() is used for the initial state and
    // for live palette edits.
    void apply();
    void applyImmediately();
    void update(float deltaTime);

    // Full look the current selection produces, without touching the targets.
    State computeTarget() const;

    // Editable per-season palette (the built-in defaults are copied in by
    // configure()). `notifySeasonEdited()` writes the active season back when
    // that season is selected, so palette edits preview immediately.
    State& seasonState(Season value);
    const State& seasonState(Season value) const;
    State& activeSeasonState() { return seasonState(season_); }
    void notifySeasonEdited();
    void resetSeason(Season value);

    // Live snow block uploaded to the sky UBO. Always owned here; the sky
    // renderer keeps a pointer, so the address must stay stable (it is a
    // member, not a vector element).
    SnowSettings& snowSettings() { return snow_; }
    const SnowSettings& snowSettings() const { return snow_; }

    // Live dust block uploaded to the sky UBO (same pattern as snowSettings).
    DustSettings& dustSettings() { return dust_; }
    const DustSettings& dustSettings() const { return dust_; }
    // Optional Phase 8 climate scalar overlay; disabled by default (exact
    // legacy behavior). Applied in write() after seasonal/preset state.
    void setClimateOverrides(const WeatherClimateOverrides& overrides) {
        climateOverrides_ = overrides;
        if (climateOverrides_.enabled) {
            climateOverrides_.cloudCoverage =
                std::clamp(climateOverrides_.cloudCoverage, 0.0f, 1.0f);
            climateOverrides_.windScale =
                std::clamp(climateOverrides_.windScale, 0.0f, 4.0f);
            climateOverrides_.temperatureOffsetC = std::clamp(
                climateOverrides_.temperatureOffsetC, -30.0f, 30.0f);
        }
    }
    const WeatherClimateOverrides& climateOverrides() const {
        return climateOverrides_;
    }

    // ── Thunderstorms, GPU rain, lightning and dynamic surface water ─────
    // Live blocks owned by the scene weather system. The sky/rain/surface
    // water renderers keep pointers/read these values every frame.
    PrecipitationSettings& precipitationSettings() { return precipitation_; }
    const PrecipitationSettings& precipitationSettings() const { return precipitation_; }
    const PrecipitationSettings& precipitationTarget() const { return precipitationTarget_; }
    SurfaceWaterSettings& surfaceWaterSettings() { return surfaceWater_; }
    const SurfaceWaterSettings& surfaceWaterSettings() const { return surfaceWater_; }
    LightningRuntime& lightningRuntime() { return lightning_; }
    const LightningRuntime& lightningRuntime() const { return lightning_; }

    // Selects a precipitation condition. manual=true makes the selection an
    // explicit override (automatic weather no longer overwrites it); the
    // continuous rain intensity smoothly approaches the new condition target
    // in update(). manual=false leaves automatic weather in control.
    void setPrecipitationKind(PrecipitationKind kind, bool manual = true);
    void setAutomaticPrecipitation(bool automatic);
    void setPrecipitationIntensityOverride(float intensity); // <0 returns to condition target
    // Returns true and removes one ready thunder audio event (distance-delayed
    // speed-of-sound event generated by a strike).
    bool popThunderEvent(ThunderEvent& out);

    // ── Phase 3 dynamic weather / cloud evolution ───────────────────────
    // Owned evolution layer integrated into WeatherSystem::update(): consumes
    // climate forcing, updates deterministic fixed-step state, writes the
    // renderer snapshot into CloudSettings::dynamics and optionally drives
    // automatic precipitation/lightning targets.
    WeatherEvolution& weatherEvolution() { return evolution_; }
    const WeatherEvolution& weatherEvolution() const { return evolution_; }
    void applyWeatherEvolutionSettings(const WeatherEvolutionSettings& settings,
                                       bool resetState = true);
    void resetWeatherEvolution();
    void syncWeatherEvolutionDynamics();
    WeatherLabModel& weatherLab() { return lab_; }
    const WeatherLabModel& weatherLab() const { return lab_; }
    // Advances the smooth precipitation transition and deterministic
    // lightning/thunder state by deltaSeconds (called from update()).
    void updateWeatherEffects(float deltaTime);

    // Live seasonal foliage target/strength for the scene UBO.
    glm::vec3 foliageTint() const { return foliageTint_; }
    float foliageTintStrength() const { return foliageTintStrength_; }

private:
    void capture(State& out) const;
    void write(const State& state);
    void refreshClimateSnapshot() const;
    bool applyClimateToTargets(bool explicitApply);
    // Builds the editable season palettes and captures the water base. Called
    // by configure() and by the first rebindTargets() of a scene-owned system.
    void initializePalettes();
    void syncPresetPrecipitationTarget();
    void syncClimatePrecipitationTarget();
    void applyWeatherEvolutionForcingAndEffects(float deltaTime);
    void applyAutomaticPrecipitationTarget(PrecipitationKind kind,
                                           float targetIntensity);
    void spawnLightningStrike(float scale);
    void updateLightning(float dt);

    static State builtInSeason(Season value);

    // Authored per-layer water look captured by configure(): the season water
    // tint/caustic/reflection scales are applied relative to these values, so
    // extra demo/special layers keep their identity under a weather change.
    struct WaterBase {
        glm::vec3 color{0.0f};
        glm::vec3 caustic{1.0f};
        float reflection = 0.0f;
    };

    Targets targets_{};
    std::array<State, kSeasonCount> seasons_{};
    std::vector<WaterBase> waterBase_;
    // Current ground-snow block (State::snow is the authored palette value).
    SnowSettings snow_{};
    // Current ground flying-dust block (State::dust is the palette value).
    DustSettings dust_{};
    // Thunderstorm/rain/precipitation live + transition target blocks.
    PrecipitationSettings precipitation_{};
    PrecipitationSettings precipitationTarget_{};
    SurfaceWaterSettings surfaceWater_{};
    LightningRuntime lightning_{};
    WeatherEvolution evolution_;
    WeatherLabModel lab_;
    float effectClock_ = 0.0f;
    float lightningTimer_ = 0.0f;
    float precipitationSmoothTau_ = 1.2f;
    // Headless-only deterministic strike direction overrides (degrees).
    float lightningAzimuthOverrideDeg_ = -1.0f;
    float lightningElevationOverrideDeg_ = -1.0f;
    glm::vec3 foliageTint_{0.25f, 0.48f, 0.14f};
    float foliageTintStrength_ = 0.0f;
    WeatherClimateOverrides climateOverrides_{};

    Season season_ = Season::Summer;
    float seasonScroll_ = 1.0f;  // Summer peak
    Preset preset_ = Preset::PartlyCloudy;
    TimeOfDay timeOfDay_ = TimeOfDay::Afternoon;

    float transitionSeconds_ = 1.5f;
    // Headless cloud-coverage override (VULKAN_CLOUD_COVERAGE): kept
    // authoritative across automatic climate/weather writes so captures are
    // deterministic instead of being overwritten by the monthly profile.
    float cloudCoverageOverride_ = -1.0f;
    bool enabled_ = true;
    bool transitioning_ = false;
    float transitionT_ = 0.0f;
    bool configured_ = false;
    State from_{};
    State to_{};

    // Optional climate document/profile for this scene. The profile document
    // is kept with the scene's owned WeatherSystem and is copied per scene.
    WeatherDocument weatherDocument_;
    WeatherProfileReference weatherProfileReference_;
    std::string weatherProfilePath_;
    bool weatherProfileLoaded_ = false;
    WeatherSimulation simulation_;
    mutable WeatherClimateSnapshot climateSnapshot_;
    mutable bool climateSnapshotValid_ = false;
};

} // namespace weather
