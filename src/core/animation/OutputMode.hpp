#pragma once

#include <string_view>

enum class OutputMode {
    ImageSequence = 0,
    Mp4 = 1
};

inline const char* outputModeName(OutputMode mode) {
    switch (mode) {
        case OutputMode::ImageSequence: return "image_sequence";
        case OutputMode::Mp4: return "mp4";
    }
    return "image_sequence";
}

inline bool outputModeFromName(const char* name, OutputMode& out) {
    if (!name) return false;
    if (std::string_view(name) == "image_sequence") { out = OutputMode::ImageSequence; return true; }
    if (std::string_view(name) == "mp4") { out = OutputMode::Mp4; return true; }
    return false;
}
