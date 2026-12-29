#include "src/world/botanical/BotanicalGrowthCurve.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace {
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
}

float BotanicalGrowthCurve::evaluate(float development) const {
    const float t = clamp01(development);
    float u = 0.0f;
    switch (type) {
        case BotanicalGrowthCurveType::Linear:
            u = std::pow(t, std::max(0.1f, rate * 0.25f));
            break;
        case BotanicalGrowthCurveType::Logistic: {
            const float m = std::clamp(midpoint, 0.05f, 0.95f);
            const float r = std::max(0.1f, rate);
            const float x = r * (t - m);
            const float lo = 1.0f / (1.0f + std::exp(-r * (0.0f - m)));
            const float hi = 1.0f / (1.0f + std::exp(-r * (1.0f - m)));
            const float cur = 1.0f / (1.0f + std::exp(-x));
            u = hi > lo + 1e-6f ? (cur - lo) / (hi - lo) : t;
            break;
        }
        case BotanicalGrowthCurveType::Piecewise:
        default: {
            const float knee = std::clamp(midpoint, 0.05f, 0.95f);
            const float e = std::max(0.05f, earlySlope);
            const float l = std::max(0.05f, lateSlope);
            const float earlyEnd = e * knee;
            const float lateEnd = earlyEnd + l * (1.0f - knee);
            const float total = std::max(1e-5f, lateEnd);
            if (t <= knee) {
                u = (e * t) / total;
            } else {
                u = (earlyEnd + l * (t - knee)) / total;
            }
            break;
        }
    }
    const float base = std::clamp(initialValue, minValue, maxValue);
    return std::clamp(base + (maxValue - minValue) * clamp01(u), minValue,
                      maxValue);
}

bool BotanicalGrowthCurve::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    if (!std::isfinite(minValue) || !std::isfinite(maxValue) ||
        !std::isfinite(rate) || !std::isfinite(midpoint) ||
        !std::isfinite(earlySlope) || !std::isfinite(lateSlope) ||
        !std::isfinite(initialValue))
        return fail("growth curve has non-finite parameter");
    if (maxValue < minValue) return fail("growth curve maxValue < minValue");
    if (rate <= 0.0f || midpoint <= 0.0f || midpoint >= 1.0f ||
        earlySlope <= 0.0f || lateSlope <= 0.0f)
        return fail("growth curve parameter out of range");
    return true;
}
