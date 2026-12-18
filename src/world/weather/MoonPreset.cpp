#include "src/world/weather/MoonPreset.hpp"

#include <algorithm>

namespace weather {

void applyMoonPreset(MoonSettings& moon, MoonPreset preset) {
    switch (preset) {
    case MoonPreset::Realistic:
        moon.illusionEnabled = true;
        moon.illusionMaxMagnification = 1.0f; // physical angular size
        moon.illusionHorizonInfluence = 0.35f;
        moon.illusionCurve = 2.2f;
        moon.atmosphericRefraction = true;
        moon.atmosphericCompression = 0.6f;
        moon.haloEnabled = true;
        moon.haloIntensity = 0.15f;
        moon.haloRadiusDeg = 3.0f;
        moon.moonlightEnabled = true;
        moon.moonlightIntensity = 1.0f;
        moon.moonlightPhaseIntensity = true;
        moon.moonlightAtmosphericAttenuation = true;
        moon.moonlightShadows = true;
        moon.moonlightShadowSoftness = 14.0f;
        moon.moonlightColor = glm::vec3(0.90f, 0.93f, 1.0f);
        break;
    case MoonPreset::Cinematic:
        moon.illusionEnabled = true;
        moon.illusionMaxMagnification = 1.35f;
        moon.illusionHorizonInfluence = 0.5f;
        moon.illusionCurve = 2.2f;
        moon.atmosphericRefraction = true;
        moon.atmosphericCompression = 0.65f;
        moon.haloEnabled = true;
        moon.haloIntensity = 0.45f;
        moon.haloRadiusDeg = 5.0f;
        moon.moonlightEnabled = true;
        moon.moonlightIntensity = 1.4f;
        moon.moonlightPhaseIntensity = true;
        moon.moonlightAtmosphericAttenuation = true;
        moon.moonlightShadows = true;
        moon.moonlightShadowSoftness = 20.0f;
        moon.moonlightColor = glm::vec3(0.86f, 0.91f, 1.0f);
        break;
    case MoonPreset::Exaggerated:
        moon.illusionEnabled = true;
        moon.illusionMaxMagnification = 1.6f;
        moon.illusionHorizonInfluence = 0.85f;
        moon.illusionCurve = 2.8f;
        moon.atmosphericRefraction = true;
        moon.atmosphericCompression = 0.8f;
        moon.haloEnabled = true;
        moon.haloIntensity = 0.9f;
        moon.haloRadiusDeg = 8.0f;
        moon.moonlightEnabled = true;
        moon.moonlightIntensity = 2.2f;
        moon.moonlightPhaseIntensity = true;
        moon.moonlightAtmosphericAttenuation = true;
        moon.moonlightShadows = true;
        moon.moonlightShadowSoftness = 24.0f;
        moon.moonlightColor = glm::vec3(0.84f, 0.90f, 1.0f);
        break;
    case MoonPreset::Count:
        break;
    }
    moon = sanitizeMoon(moon);
}

} // namespace weather
