#pragma once

#include <iosfwd>
#include <vector>

#include "src/core/types/WaterSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/WindSettings.hpp"

// Scene-owned weather/environment document.
//
// Every Scene owns exactly one instance, so switching tabs preserves that
// scene's season/time-of-day/weather state, authored sky/cloud/atmosphere/
// water/wind blocks and its own WeatherSystem palettes. The live renderer
// settings blocks remain the widgets' edit surface; MyApp mirrors them into the
// outgoing scene's environment on deactivation and from the incoming scene's
// environment on activation (see copyLiveToSceneEnvironment /
// copySceneEnvironmentToLive).
struct SceneEnvironment {
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water;
    weather::WindSettings wind;
    // Each scene owns its own weather orchestration state (selection,
    // palettes, transition, snow, foliage tint). It is rebound to the live
    // renderer blocks on activation.
    weather::WeatherSystem weather;
    // False until MyApp has captured a live look into this document. A new tab
    // inherits the look that was current when it was created.
    bool initialized = false;

    // Complete document persistence for the scene-environment block stored
    // inside `.scene` V5 bundles (block format version 8): the authored
    // sky/cloud/atmosphere/water/wind blocks plus the scene's WeatherSystem
    // state.
    void save(std::ostream& out) const;
    bool load(std::istream& in);
};

// Captures the live renderer/widget blocks into a scene environment. Used when
// a tab is deactivated and when a new tab is seeded from the current look.
void copyLiveToSceneEnvironment(SceneEnvironment& environment,
                                const SkySettings& sky,
                                const CloudSettings& clouds,
                                const AtmosphereSettings& atmosphere,
                                const std::vector<WaterSettings>& water,
                                const weather::WindSettings& wind);

// Restores a scene environment into the live renderer/widget blocks. Used when
// a tab becomes active.
void copySceneEnvironmentToLive(const SceneEnvironment& environment,
                                SkySettings& sky,
                                CloudSettings& clouds,
                                AtmosphereSettings& atmosphere,
                                std::vector<WaterSettings>& water,
                                weather::WindSettings& wind);

