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
};
