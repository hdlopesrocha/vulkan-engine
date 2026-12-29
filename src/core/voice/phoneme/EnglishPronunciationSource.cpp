#include "src/core/voice/phoneme/EnglishPronunciationSource.hpp"

const char* englishPronunciationSourceKey(EnglishPronunciationSource source) {
    switch (source) {
        case EnglishPronunciationSource::ExceptionLexicon: return "exception-lexicon";
        case EnglishPronunciationSource::RuleG2p: return "rule-g2p";
        case EnglishPronunciationSource::NumberExpansion: return "number-expansion";
        case EnglishPronunciationSource::CliticRule: return "clitic-rule";
        case EnglishPronunciationSource::Count: return "count";
    }
    return "unknown";
}
