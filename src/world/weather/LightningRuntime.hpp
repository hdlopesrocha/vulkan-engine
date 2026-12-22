#pragma once

#include <cstdint>

#include <glm/glm.hpp>

namespace weather {

// One deterministic lightning strike in the sky dome around the observer.
// The flash envelope is evaluated by WeatherSystem into `flash` and consumed
// by SkyUniform/shaders; `age`/`duration` drive the procedural bolt.
struct LightningStrike {
    bool active = false;
    uint32_t id = 0;
    uint32_t seed = 0;
    float age = 0.0f;
    float duration = 0.0f;
    float flash = 0.0f;     // instantaneous multi-pulse envelope 0..~2
    float intensity = 1.0f;
    float distance = 1000.0f;
    glm::vec3 color{0.72f, 0.82f, 1.0f};
    glm::vec3 direction{0.0f, 0.7f, -0.7f}; // normalized sky direction from observer
};

// Pending thunder event: created when a strike starts, becomes audible after
// the distance-based speed-of-sound delay. WeatherSystem decrements
// `remainingSeconds`; MyApp pops ready events to trigger audio one-shots.
struct ThunderEvent {
    uint32_t id = 0;
    uint32_t seed = 0;
    float delaySeconds = 0.0f;
    float remainingSeconds = 0.0f;
    float volume = 0.0f;
    float intensity = 0.0f;
    bool ready = false;
};

// Live lightning state, owned by WeatherSystem (like Snow/Dust blocks).
struct LightningRuntime {
    static constexpr int kMaxThunderEvents = 8;

    LightningStrike strike;
    ThunderEvent thunder[kMaxThunderEvents]{};
    int thunderCount = 0;
    uint32_t nextStrikeId = 1;
    uint64_t rngState = 0x9e3779b97f4a7c15ull;
    float cooldownRemaining = 0.0f;
    // Counters for diagnostics/validation.
    uint32_t totalStrikes = 0;
    uint32_t totalThunderEvents = 0;
};

} // namespace weather
