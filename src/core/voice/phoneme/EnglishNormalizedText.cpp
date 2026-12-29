#include "src/core/voice/phoneme/EnglishNormalizedText.hpp"

bool EnglishNormalizedText::hasWords() const {
    return wordTokenCount() > 0u;
}

std::size_t EnglishNormalizedText::wordTokenCount() const {
    std::size_t count = 0;
    for (const EnglishToken& token : tokens)
        if (token.isWordLike()) ++count;
    return count;
}
