#pragma once

#include <string>

// Cooperative progress/cancellation snapshot for dynamic hydrological
// landscape simulation (CPU preprocessing on the background build thread).
struct HydrologyEvolutionProgress {
    bool valid = false;
    bool running = false;
    bool paused = false;
    bool cancelled = false;
    bool failed = false;
    int step = 0;
    int totalSteps = 0;
    double timeYears = 0.0;
    float season = 0.0f;
    float progress = 0.0f;
    std::string process;
    std::string message;
};
