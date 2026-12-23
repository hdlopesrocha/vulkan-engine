#include "src/core/character/FacialExpression.hpp"

#include <cstring>

const char* facialExpressionKey(FacialExpression expression) {
    switch (expression) {
        case FacialExpression::Neutral: return "neutral";
        case FacialExpression::Smile: return "smile";
        case FacialExpression::Frown: return "frown";
        case FacialExpression::Surprise: return "surprise";
        case FacialExpression::Anger: return "anger";
        case FacialExpression::Sadness: return "sadness";
        case FacialExpression::BlinkLeft: return "blink-left";
        case FacialExpression::BlinkRight: return "blink-right";
        case FacialExpression::Squint: return "squint";
        case FacialExpression::Speak: return "speak";
        case FacialExpression::Chew: return "chew";
        case FacialExpression::Count: break;
    }
    return "unknown";
}

const char* facialExpressionDisplayName(FacialExpression expression) {
    switch (expression) {
        case FacialExpression::Neutral: return "Neutral";
        case FacialExpression::Smile: return "Smile";
        case FacialExpression::Frown: return "Frown";
        case FacialExpression::Surprise: return "Surprise";
        case FacialExpression::Anger: return "Anger";
        case FacialExpression::Sadness: return "Sadness";
        case FacialExpression::BlinkLeft: return "Blink Left";
        case FacialExpression::BlinkRight: return "Blink Right";
        case FacialExpression::Squint: return "Squint";
        case FacialExpression::Speak: return "Speak";
        case FacialExpression::Chew: return "Chew";
        case FacialExpression::Count: break;
    }
    return "Unknown";
}

bool facialExpressionFromKey(const char* key, FacialExpression& out) {
    if (!key) return false;
    for (size_t i = 0; i < kFacialExpressionCount; ++i) {
        const auto expression = static_cast<FacialExpression>(i);
        if (std::strcmp(key, facialExpressionKey(expression)) == 0) {
            out = expression;
            return true;
        }
    }
    return false;
}
