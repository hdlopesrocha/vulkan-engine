#pragma once

#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishBoundaryMarker.hpp"
#include "src/core/voice/phoneme/EnglishDiagnostic.hpp"
#include "src/core/voice/phoneme/EnglishToken.hpp"
#include "src/core/voice/phoneme/SpeechDialect.hpp"

// Result of English text normalization/tokenization. Punctuation is retained
// as tokens and reflected in boundary markers; `spokenText` is the normalized
// space-separated pronunciation input (punctuation excluded).
struct EnglishNormalizedText {
    SpeechDialect dialect = SpeechDialect::GeneralAmericanEnglish;
    std::string originalText;
    std::string spokenText;
    std::vector<EnglishToken> tokens;
    std::vector<EnglishBoundaryMarker> boundaries;
    std::vector<EnglishDiagnostic> diagnostics;

    bool hasWords() const;
    std::size_t wordTokenCount() const;
};
