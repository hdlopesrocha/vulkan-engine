#include "SceneEnvironment.hpp"

void copyLiveToSceneEnvironment(SceneEnvironment& environment,
                                const SkySettings& sky,
                                const CloudSettings& clouds,
                                const AtmosphereSettings& atmosphere,
                                const std::vector<WaterSettings>& water,
                                const weather::WindSettings& wind) {
    environment.sky = sky;
    environment.clouds = clouds;
    environment.atmosphere = atmosphere;
    environment.water = water;
    environment.wind = wind;
    environment.initialized = true;
}

void copySceneEnvironmentToLive(const SceneEnvironment& environment,
                                SkySettings& sky,
                                CloudSettings& clouds,
                                AtmosphereSettings& atmosphere,
                                std::vector<WaterSettings>& water,
                                weather::WindSettings& wind) {
    if (!environment.initialized) return;
    sky = environment.sky;
    clouds = environment.clouds;
    atmosphere = environment.atmosphere;
    water = environment.water;
    wind = environment.wind;
}

