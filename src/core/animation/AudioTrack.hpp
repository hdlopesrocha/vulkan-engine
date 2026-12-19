#pragma once

#include <string>
#include <vector>

#include "src/core/animation/AudioClip.hpp"

struct AudioTrack {
    std::string name = "Audio";
    bool muted = false;
    float gain = 1.0f;
    std::vector<AudioClip> clips;
};
