#pragma once

#include <cstdint>

// Intonational phrase contour classes produced from punctuation/sentence type.
enum class ProsodyContour : uint8_t {
    None = 0,
    Statement,
    YesNoQuestion,
    WhQuestion,
    Exclamation,
    Continuation,
    Count
};

const char* prosodyContourKey(ProsodyContour contour);
