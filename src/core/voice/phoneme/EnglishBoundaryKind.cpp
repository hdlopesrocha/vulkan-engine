#include "src/core/voice/phoneme/EnglishBoundaryKind.hpp"

const char* englishBoundaryKindKey(EnglishBoundaryKind kind) {
    switch (kind) {
        case EnglishBoundaryKind::Word: return "word";
        case EnglishBoundaryKind::Comma: return "comma";
        case EnglishBoundaryKind::Clause: return "clause";
        case EnglishBoundaryKind::Sentence: return "sentence";
        case EnglishBoundaryKind::Question: return "question";
        case EnglishBoundaryKind::Exclamation: return "exclamation";
        case EnglishBoundaryKind::Count: return "count";
    }
    return "unknown";
}

bool englishBoundaryIsSentence(EnglishBoundaryKind kind) {
    return kind == EnglishBoundaryKind::Sentence ||
           kind == EnglishBoundaryKind::Question ||
           kind == EnglishBoundaryKind::Exclamation;
}
