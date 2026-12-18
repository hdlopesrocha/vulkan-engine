#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/AuroraSettings.hpp"
#include "src/world/weather/MoonSettings.hpp"
#include "src/world/weather/NightSettings.hpp"
#include "src/world/weather/StarSettings.hpp"

// Plain-old-data settings for sky appearance. Intentionally public for easy UI
// binding. The night gradient, the star field / Milky Way photo, the moon and
// the aurora are separate blocks (`night`, `stars`, `moon`, `aurora`) so each
// tab and each weather helper can be shared without threading the whole sky
// through.
struct SkySettings {
    // Mode
    enum class Mode { Gradient = 0, Grid = 1 } mode = Mode::Gradient;

    // Day colors
    glm::vec3 horizonColor = glm::vec3(0.6f, 0.7f, 0.9f);
    glm::vec3 zenithColor = glm::vec3(0.05f, 0.15f, 0.4f);

    // Day controls
    float warmth = 0.0f; // how warm the horizon becomes when sun is low
    float exponent = 1.0f; // gradient power
    float sunFlare = 1.0f; // sun flare intensity

    // Night gradient (shader fades into it as the sun sets).
    NightSettings night;

    // Procedural stars + real Milky Way photograph (assets/textures/sky/milkyway.jpg).
    StarSettings stars;

    // Physically lit moon sphere.
    MoonSettings moon;

    // Procedural aurora curtain (winter season) blended into the night sky.
    AuroraSettings aurora;
};
