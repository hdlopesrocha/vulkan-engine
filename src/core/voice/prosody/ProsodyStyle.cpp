#include "src/core/voice/prosody/ProsodyStyle.hpp"

#include <cstring>

const char* prosodyStyleKey(ProsodyStyle style) {
    switch (style) {
        case ProsodyStyle::Neutral: return "neutral";
        case ProsodyStyle::Question: return "question";
        case ProsodyStyle::Emphatic: return "emphatic";
        case ProsodyStyle::Calm: return "calm";
        case ProsodyStyle::Excited: return "excited";
        case ProsodyStyle::Count: return "count";
    }
    return "neutral";
}

bool prosodyStyleFromKey(const char* key, ProsodyStyle& out) {
    if (!key) return false;
    for (int i = 0; i < static_cast<int>(ProsodyStyle::Count); ++i) {
        const ProsodyStyle style = static_cast<ProsodyStyle>(i);
        if (std::strcmp(key, prosodyStyleKey(style)) == 0) {
            out = style;
            return true;
        }
    }
    return false;
}
