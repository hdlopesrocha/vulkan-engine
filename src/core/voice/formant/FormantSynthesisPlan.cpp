#include "src/core/voice/formant/FormantSynthesisPlan.hpp"

bool FormantSynthesisPlan::valid() const {
    if (sampleRate < 8000 || sampleRate > 192000 || totalFrames == 0u)
        return false;
    uint64_t cursor = 0;
    for (const FormantSegment& s : segments) {
        if (s.startFrame != cursor || s.frameCount == 0u) return false;
        if (s.frameCount > totalFrames ||
            cursor > totalFrames - s.frameCount)
            return false;
        cursor += s.frameCount;
    }
    return cursor == totalFrames;
}

double FormantSynthesisPlan::durationSeconds() const {
    return sampleRate > 0
        ? static_cast<double>(totalFrames) / static_cast<double>(sampleRate)
        : 0.0;
}
