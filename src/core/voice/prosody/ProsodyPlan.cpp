#include "src/core/voice/prosody/ProsodyPlan.hpp"

#include <algorithm>
#include <cmath>

bool ProsodyPlan::valid() const {
    if (sampleRate != 48000 || phonemes.empty() || totalDurationSeconds <= 0.0 ||
        totalFrames == 0u)
        return false;
    if (!expressive.valid()) return false;
    double phonemeTotal = 0.0;
    double previousEnd = -1.0;
    for (const ProsodyPhoneme& p : phonemes) {
        if (!std::isfinite(p.startSeconds) || !std::isfinite(p.durationSeconds) ||
            p.durationSeconds <= 0.0 || !std::isfinite(p.amplitude) ||
            p.amplitude < 0.0f)
            return false;
        if (p.startSeconds < previousEnd - 1.0e-5) return false;
        previousEnd = p.startSeconds + p.durationSeconds;
        phonemeTotal += p.durationSeconds;
    }
    double pauseTotal = 0.0;
    for (const ProsodyPause& pause : pauses) {
        if (!std::isfinite(pause.startSeconds) ||
            !std::isfinite(pause.durationSeconds) ||
            pause.durationSeconds <= 0.0 || pause.startSeconds < 0.0)
            return false;
        pauseTotal += pause.durationSeconds;
    }
    if (std::abs(totalDurationSeconds - (phonemeTotal + pauseTotal)) > 5.0e-4)
        return false;
    if (previousEnd > totalDurationSeconds + 5.0e-4) return false;
    return true;
}

uint64_t ProsodyPlan::framesAt(int rate) const {
    if (rate <= 0) return 0u;
    return static_cast<uint64_t>(
        std::llround(totalDurationSeconds * static_cast<double>(rate)));
}
