#include "src/core/voice/expressive/ExpressiveCueAnalyzer.hpp"

#include <string>

#include "src/core/voice/phoneme/EnglishBoundaryKind.hpp"
#include "src/core/voice/phoneme/SpeechTokenKind.hpp"

ExpressiveCues ExpressiveCueAnalyzer::analyze(
    const EnglishPronunciationPlan& plan) {
    ExpressiveCues cues;
    for (const EnglishToken& token : plan.tokens) {
        if (token.kind != SpeechTokenKind::Punctuation &&
            std::string(token.original).find("...") == std::string::npos)
            continue;
        const std::string& text =
            token.normalized.empty() ? token.original : token.normalized;
        if (text == "?") {
            cues.question = true;
            ++cues.questionCount;
        } else if (text == "!") {
            cues.exclamation = true;
            ++cues.exclamationCount;
        } else if (text == "..." ||
                   token.original.find("...") != std::string::npos) {
            cues.ellipsis = true;
            ++cues.ellipsisCount;
        }
    }
    for (const EnglishBoundaryMarker& boundary : plan.boundaries) {
        if (boundary.kind == EnglishBoundaryKind::Question) {
            if (cues.questionCount == 0u) {
                cues.question = true;
                ++cues.questionCount;
            }
        } else if (boundary.kind == EnglishBoundaryKind::Exclamation) {
            if (cues.exclamationCount == 0u) {
                cues.exclamation = true;
                ++cues.exclamationCount;
            }
        }
    }
    if (cues.ellipsisCount == 0u &&
        plan.originalText.find("...") != std::string::npos) {
        cues.ellipsis = true;
        ++cues.ellipsisCount;
    }
    return cues;
}
