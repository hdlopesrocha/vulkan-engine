#include "src/core/voice/phoneme/SpeechDialect.hpp"

#include <cstring>

const char* speechDialectKey(SpeechDialect dialect) {
    switch (dialect) {
        case SpeechDialect::GeneralAmericanEnglish: return "en-GA";
    }
    return "en-GA";
}

bool speechDialectFromKey(const char* key, SpeechDialect& out) {
    if (!key) return false;
    if (std::strcmp(key, "en-GA") == 0 ||
        std::strcmp(key, "en-US") == 0 ||
        std::strcmp(key, "general-american") == 0) {
        out = SpeechDialect::GeneralAmericanEnglish;
        return true;
    }
    return false;
}
