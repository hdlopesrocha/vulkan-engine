#include "src/core/voice/phoneme/SpeechTokenKind.hpp"

const char* speechTokenKindKey(SpeechTokenKind kind) {
    switch (kind) {
        case SpeechTokenKind::Word: return "word";
        case SpeechTokenKind::Contraction: return "contraction";
        case SpeechTokenKind::Possessive: return "possessive";
        case SpeechTokenKind::Number: return "number";
        case SpeechTokenKind::Abbreviation: return "abbreviation";
        case SpeechTokenKind::Clitic: return "clitic";
        case SpeechTokenKind::Punctuation: return "punctuation";
        case SpeechTokenKind::Symbol: return "symbol";
        case SpeechTokenKind::Unsupported: return "unsupported";
        case SpeechTokenKind::Count: return "count";
    }
    return "unknown";
}
