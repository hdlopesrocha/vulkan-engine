#include "src/core/voice/prosody/ProsodyContour.hpp"

const char* prosodyContourKey(ProsodyContour contour) {
    switch (contour) {
        case ProsodyContour::None: return "none";
        case ProsodyContour::Statement: return "statement";
        case ProsodyContour::YesNoQuestion: return "yes-no-question";
        case ProsodyContour::WhQuestion: return "wh-question";
        case ProsodyContour::Exclamation: return "exclamation";
        case ProsodyContour::Continuation: return "continuation";
        case ProsodyContour::Count: return "count";
    }
    return "none";
}
