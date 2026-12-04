#pragma once

#include <glm/glm.hpp>

// Night-sky gradient authored in the Night tab and blended by the weather
// system. The shader fades the day gradient into this one as the sun drops
// below the horizon; `intensity` scales the whole night colour.
struct NightSettings {
    glm::vec3 horizon{0.02f, 0.03f, 0.06f};
    glm::vec3 zenith{0.0f, 0.02f, 0.08f};
    float intensity = 1.0f; // how dark/strong the night colours are
};

namespace weather {

// Component-wise blend used by WeatherSystem transitions.
NightSettings lerpNight(const NightSettings& from, const NightSettings& to, float t);

} // namespace weather
