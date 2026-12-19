#pragma once

#include <string>
#include <vector>

// One imported audio clip positioned on the animation timeline. Times are
// seconds on the project/combined timeline; trim points are relative to the
// source file. The waveform peak cache is display-only and not serialized.
struct AudioClip {
    std::string name;
    std::string path;
    double startTime = 0.0;
    double trimStart = 0.0;
    double trimEnd = -1.0; // -1 = to end of source
    float volume = 1.0f;
    float fadeIn = 0.0f;
    float fadeOut = 0.0f;
    double duration = 0.0; // source duration in seconds (metadata)
    std::vector<float> waveformPeaks;

    double effectiveTrimEnd() const {
        if (duration > 0.0 && (trimEnd < 0.0 || trimEnd > duration)) return duration;
        return trimEnd < 0.0 ? duration : trimEnd;
    }
    double clipDuration() const {
        const double end = effectiveTrimEnd();
        return end > trimStart ? end - trimStart : 0.0;
    }
};
