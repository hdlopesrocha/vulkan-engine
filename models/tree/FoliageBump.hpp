#pragma once

namespace tree {

// Surface displacement applied to the foliage volume. All functions bump the
// surface along a direction that can be rotated around the supporting branch.
enum class FoliageBump {
    None = 0,
    Perlin,
    Sine,
    Saw,
    Decay,
    Bell,
    Spikes,
    Count
};

inline const char* foliageBumpName(FoliageBump bump) {
    switch (bump) {
        case FoliageBump::None:   return "None";
        case FoliageBump::Perlin: return "Perlin noise";
        case FoliageBump::Sine:   return "Sine";
        case FoliageBump::Saw:    return "Saw";
        case FoliageBump::Decay:  return "Decay";
        case FoliageBump::Bell:   return "Bell curve";
        case FoliageBump::Spikes: return "Spikes";
        default:                  return "?";
    }
}

} // namespace tree
