#pragma once

#include <string>

struct InsectProgress {
    bool valid = false;
    bool running = false;
    bool paused = false;
    bool cancelled = false;
    bool failed = false;
    int step = 0;
    double timeYears = 0.0;
    float progress = 0.0f;
    std::string process;
    std::string message;
};
