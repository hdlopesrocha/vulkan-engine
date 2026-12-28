#pragma once

// Per-cell route suitability evaluation used both by the bounded A* planner
// and by debug cost/hard-constraint maps. Values come from the existing
// EnvironmentalField; no new physical terrain simulation is introduced.
struct LinearRouteCellSample {
    bool valid = false;
    bool hardBlocked = false;
    bool slopeBlocked = false;
    bool waterBlocked = false;
    float cost = 0.0f;
    float elevation = 0.0f;
    float slope = 0.0f;
    float curvature = 0.0f;
    float rockExposure = 0.0f;
    float ridgeScore = 0.0f;
    float valleyScore = 0.0f;
    float moisture = 0.0f;
    float formationInfluence = 0.0f;
    // Phase 5 hydrology diagnostics/penalties (zero when unavailable).
    bool hydrologyAvailable = false;
    bool channelMember = false;
    bool lake = false;
    float flowAccumulation = 0.0f;
    float waterProximity = 0.0f;
    float wetlandSuitability = 0.0f;
    float floodSusceptibility = 0.0f;
};
