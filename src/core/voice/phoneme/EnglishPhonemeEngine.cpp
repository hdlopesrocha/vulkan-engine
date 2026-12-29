#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishG2p.hpp"
#include "src/core/voice/phoneme/EnglishNormalizer.hpp"

bool EnglishPhonemeEngine::analyze(const std::string& text,
                                   EnglishPronunciationPlan& out,
                                   std::string* error) {
    return analyze(text, SpeechDialect::GeneralAmericanEnglish, out, error);
}

bool EnglishPhonemeEngine::analyze(const std::string& text,
                                   SpeechDialect dialect,
                                   EnglishPronunciationPlan& out,
                                   std::string* error) {
    out = EnglishPronunciationPlan{};
    out.dialect = dialect;
    EnglishNormalizedText normalized;
    if (!EnglishNormalizer::normalize(text, dialect, normalized, error)) {
        out.tokens = std::move(normalized.tokens);
        out.boundaries = std::move(normalized.boundaries);
        out.diagnostics = std::move(normalized.diagnostics);
        out.originalText = normalized.originalText;
        out.spokenText = normalized.spokenText;
        return false;
    }
    out.originalText = normalized.originalText;
    out.spokenText = normalized.spokenText;
    out.tokens = std::move(normalized.tokens);
    out.diagnostics = std::move(normalized.diagnostics);

    EnglishG2p g2p;
    for (std::size_t ti = 0; ti < out.tokens.size(); ++ti) {
        const EnglishToken& token = out.tokens[ti];
        if (!token.isWordLike()) continue;
        EnglishWordPronunciation word;
        const bool ok = g2p.phonemizeToken(
            token, &out.phonemes, word, out.diagnostics);
        if (!ok) continue;
        word.tokenIndex = static_cast<uint32_t>(ti);
        word.startPhoneme = static_cast<uint32_t>(out.phonemes.size());
        for (const EnglishPhoneme p : word.phonemes)
            out.phonemes.push_back(p);
        for (const PhonemeStress s : word.stress)
            out.stress.push_back(s);
        out.words.push_back(std::move(word));
    }
    if (out.words.empty()) {
        if (error) *error = "text contains no pronounceable English words";
        return false;
    }
    // Prefix phoneme counts per word for boundary mapping.
    std::vector<uint32_t> wordEndPhoneme(out.words.size() + 1u, 0u);
    for (std::size_t wi = 0; wi < out.words.size(); ++wi) {
        wordEndPhoneme[wi + 1u] =
            wordEndPhoneme[wi] +
            static_cast<uint32_t>(out.words[wi].phonemes.size());
    }
    std::vector<std::uint32_t> tokenWordEnd(out.tokens.size() + 1u, 0u);
    std::size_t wordCursor = 0;
    for (std::size_t ti = 0; ti < out.tokens.size(); ++ti) {
        if (wordCursor < out.words.size() &&
            out.words[wordCursor].tokenIndex == ti) {
            ++wordCursor;
        }
        tokenWordEnd[ti + 1u] = static_cast<std::uint32_t>(wordCursor);
    }
    for (EnglishBoundaryMarker marker : normalized.boundaries) {
        const std::size_t tokenIdx = marker.tokenIndex < out.tokens.size()
            ? marker.tokenIndex : (out.tokens.empty() ? 0u : out.tokens.size() - 1u);
        const std::uint32_t wordsUpTo =
            out.tokens.empty() ? 0u : tokenWordEnd[tokenIdx + 1u];
        marker.wordIndex = wordsUpTo;
        marker.phonemeIndex = wordEndPhoneme[wordsUpTo];
        out.boundaries.push_back(marker);
    }
    return true;
}
