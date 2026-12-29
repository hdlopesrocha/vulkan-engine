#pragma once

#include <cstdint>
#include <string>

enum class BotanicalGrowthCurveType : std::uint8_t {
    Linear = 0,
    Logistic,
    Piecewise
};

// Reusable normalized growth curve evaluated at development t in [0,1].
// Logistic curves are clamped to their endpoint values; piecewise curves use
// two linear rates meeting at a knee fraction.
struct BotanicalGrowthCurve {
    BotanicalGrowthCurveType type = BotanicalGrowthCurveType::Logistic;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    float rate = 6.0f;      // logistic steepness / linear exponent
    float midpoint = 0.35f; // logistic midpoint or piecewise knee
    float earlySlope = 1.4f;
    float lateSlope = 0.65f;
    float initialValue = 0.0f;

    float evaluate(float development) const;
    bool validate(std::string* error = nullptr) const;
};
