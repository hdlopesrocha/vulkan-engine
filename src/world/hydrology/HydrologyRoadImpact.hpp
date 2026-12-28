#pragma once

#include <cstddef>

// Diagnostic summary of how a LinearFeatureNetwork interacts with hydrology:
// crossings of open channels/lakes and lengths of road/path through
// flood-prone and high-wetland-suitability ground. Approximation sampled at
// regular arc-length steps; intended for route diagnostics, not bridge design.
struct HydrologyRoadImpact {
    std::size_t channelCrossings = 0u;
    std::size_t lakeCrossings = 0u;
    float floodProneLengthMeters = 0.0f;
    float wetlandLengthMeters = 0.0f;
    float channelLengthMeters = 0.0f;
    float totalLengthMeters = 0.0f;
    std::size_t sampledPoints = 0u;
};
