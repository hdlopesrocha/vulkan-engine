#include "src/core/voice/phoneme/EnglishPronunciationPlan.hpp"

#include <string>

bool EnglishPronunciationPlan::hasWords() const {
    return !words.empty();
}

bool EnglishPronunciationPlan::hasDiagnostic(const char* code) const {
    return diagnosticCount(code) > 0u;
}

std::size_t EnglishPronunciationPlan::diagnosticCount(const char* code) const {
    if (!code) return 0u;
    std::size_t count = 0;
    for (const EnglishDiagnostic& diagnostic : diagnostics)
        if (diagnostic.code == code) ++count;
    return count;
}

std::string EnglishPronunciationPlan::phonemeKey(int index) const {
    if (index < 0 || static_cast<std::size_t>(index) >= phonemes.size())
        return {};
    std::string out = englishPhonemeKey(phonemes[static_cast<std::size_t>(index)]);
    const PhonemeStress s = stress[static_cast<std::size_t>(index)];
    out += static_cast<char>('0' + phonemeStressToDigit(s));
    return out;
}
