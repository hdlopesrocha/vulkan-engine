#include "src/core/voice/phoneme/EnglishWordPronunciation.hpp"

uint32_t EnglishWordPronunciation::stressPattern() const {
    uint32_t pattern = 0;
    uint32_t syllableIndex = 0;
    for (const EnglishSyllable& syllable : syllables) {
        if (syllableIndex >= 8u) break;
        if (syllable.stress != PhonemeStress::None) {
            const uint32_t digit =
                static_cast<uint32_t>(syllable.stress) + 1u;
            pattern |= (digit & 0x7u) << (syllableIndex * 3u);
        }
        ++syllableIndex;
    }
    return pattern;
}
