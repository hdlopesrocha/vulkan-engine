#pragma once

#include <cstdint>
#include <string>

#include "src/world/botanical/BotanicalGrowthState.hpp"
#include "src/world/botanical/BotanicalGrowthTimeline.hpp"

// Deterministic playback controller for the growth preview. Supports
// play/pause/resume/reset, arbitrary-time scrubbing, speed and serialization;
// no per-frame simulation state is required to reproduce any timestamp.
class BotanicalGrowthPlayer {
public:
    bool playing = false;
    float timeSeconds = 0.0f;
    float speed = 1.0f;
    bool loop = false;

    void play() { playing = true; }
    void pause() { playing = false; }
    void toggle() { playing = !playing; }
    void reset() { timeSeconds = 0.0f; playing = false; }
    void seek(float seconds, float durationSeconds);
    void advance(float deltaSeconds, float durationSeconds);
    BotanicalGrowthState evaluate(const BotanicalGrowthTimeline& timeline) const;

    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool validate(std::string* error = nullptr) const;
};
