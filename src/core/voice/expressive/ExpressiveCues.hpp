#pragma once

#include <cstdint>

// Transparent punctuation-derived weak cues from the existing text pipeline:
// question marks, exclamation marks and ellipses. This is shallow textual
// punctuation detection, not semantic understanding or emotion recognition.
struct ExpressiveCues {
    bool question = false;
    bool exclamation = false;
    bool ellipsis = false;
    uint32_t questionCount = 0;
    uint32_t exclamationCount = 0;
    uint32_t ellipsisCount = 0;
};
