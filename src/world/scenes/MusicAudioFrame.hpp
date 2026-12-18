#pragma once

namespace scene {

// Compact per-frame music analysis consumed by the scene's material layer.
struct MusicAudioFrame {
    float amplitude = 0.0f;
    float bass = 0.0f;
    float mid = 0.0f;
    float high = 0.0f;
    float beat = 0.0f;
    bool playing = false;
};

} // namespace scene
