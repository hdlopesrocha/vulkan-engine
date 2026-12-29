#pragma once

#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishDiagnostic.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishToken.hpp"
#include "src/core/voice/phoneme/EnglishWordPronunciation.hpp"

// Deterministic General American grapheme-to-phoneme converter: hand-authored
// exception lexicon first, then documented ordered letter/context rules with
// lexical-stress heuristics, stress reduction and syllabification. Rule outputs
// are marked uncertain and report a diagnostic; no statistical model is used.
class EnglishG2p {
public:
    bool phonemizeToken(const EnglishToken& token,
                        const std::vector<EnglishPhoneme>* previousPhonemes,
                        EnglishWordPronunciation& out,
                        std::vector<EnglishDiagnostic>& diagnostics) const;

    bool phonemizeWord(const std::string& word,
                       EnglishWordPronunciation& out,
                       std::vector<EnglishDiagnostic>& diagnostics) const;
};
