#pragma once

#include <cstdint>

#include <cstddef>

// Named facial expression presets mapped to anatomical muscle group weights.
enum class FacialExpression : uint32_t {
    Neutral = 0,
    Smile,
    Frown,
    Surprise,
    Anger,
    Sadness,
    BlinkLeft,
    BlinkRight,
    Squint,
    Speak,
    Chew,
    Count
};

inline constexpr size_t kFacialExpressionCount =
    static_cast<size_t>(FacialExpression::Count);

const char* facialExpressionKey(FacialExpression expression);
const char* facialExpressionDisplayName(FacialExpression expression);
bool facialExpressionFromKey(const char* key, FacialExpression& out);
