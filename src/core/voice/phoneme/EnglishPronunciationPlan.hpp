#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishBoundaryMarker.hpp"
#include "src/core/voice/phoneme/EnglishDiagnostic.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishToken.hpp"
#include "src/core/voice/phoneme/EnglishWordPronunciation.hpp"
#include "src/core/voice/phoneme/PhonemeStress.hpp"
#include "src/core/voice/phoneme/SpeechDialect.hpp"

// Complete deterministic English text-to-phoneme frontend output. Flat
// phoneme/stress vectors mirror the per-word sequences for synthesis; word and
// boundary indices preserve token, syllable, word and phrase structure.
struct EnglishPronunciationPlan {
    SpeechDialect dialect = SpeechDialect::GeneralAmericanEnglish;
    std::string originalText;
    std::string spokenText;
    std::vector<EnglishToken> tokens;
    std::vector<EnglishWordPronunciation> words;
    std::vector<EnglishPhoneme> phonemes;
    std::vector<PhonemeStress> stress;
    std::vector<EnglishBoundaryMarker> boundaries;
    std::vector<EnglishDiagnostic> diagnostics;

    bool hasWords() const;
    bool hasDiagnostic(const char* code) const;
    std::size_t diagnosticCount(const char* code) const;
    std::string phonemeKey(int index) const;
};
