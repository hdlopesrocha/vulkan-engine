#pragma once

#include <array>
#include <functional>
#include <iosfwd>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/lighting/DirectionalLight.hpp"
#include "src/core/types/WaterSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/SnowSettings.hpp"
#include "src/world/weather/WeatherPreset.hpp"
#include "src/world/weather/WeatherSeason.hpp"
#include "src/world/weather/WeatherState.hpp"
#include "src/world/weather/WeatherTimeOfDay.hpp"
#include "src/world/weather/WindSettings.hpp"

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

    // Live seasonal foliage target/strength for the scene UBO.
    glm::vec3 foliageTint() const { return foliageTint_; }
    float foliageTintStrength() const { return foliageTintStrength_; }

private:
    void capture(State& out) const;
    void write(const State& state);
    // Builds the editable season palettes and captures the water base. Called
    // by configure() and by the first rebindTargets() of a scene-owned system.
    void initializePalettes();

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
    glm::vec3 foliageTint_{0.25f, 0.48f, 0.14f};
    float foliageTintStrength_ = 0.0f;

    Season season_ = Season::Summer;
    float seasonScroll_ = 1.0f;  // Summer peak
    Preset preset_ = Preset::PartlyCloudy;
    TimeOfDay timeOfDay_ = TimeOfDay::Afternoon;

    float transitionSeconds_ = 1.5f;
    bool enabled_ = true;
    bool transitioning_ = false;
    float transitionT_ = 0.0f;
    bool configured_ = false;
    State from_{};
    State to_{};
};

} // namespace weather
