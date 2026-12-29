#include "src/world/botanical/BotanicalClimateWeights.hpp"

#include <algorithm>
#include <cmath>

namespace {
std::size_t indexOf(BotanicalClimateZone zone) {
    return static_cast<std::size_t>(zone);
}
} // namespace

float BotanicalClimateWeights::weight(BotanicalClimateZone zone) const {
    return weights[indexOf(zone)];
}

float& BotanicalClimateWeights::weight(BotanicalClimateZone zone) {
    return weights[indexOf(zone)];
}

BotanicalClimateZone BotanicalClimateWeights::dominant() const {
    BotanicalClimateZone best = BotanicalClimateZone::Temperate;
    float bestWeight = -1.0f;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] > bestWeight) {
            bestWeight = weights[i];
            best = static_cast<BotanicalClimateZone>(i);
        }
    }
    return best;
}

float BotanicalClimateWeights::normalizedEntropy() const {
    constexpr float kLn = 2.1972245773362196f; // ln(9)
    float entropy = 0.0f;
    for (float w : weights) {
        if (w > 1e-6f)
            entropy -= w * std::log(w);
    }
    return std::clamp(entropy / kLn, 0.0f, 1.0f);
}

bool BotanicalClimateWeights::valid() const {
    float sum = 0.0f;
    for (float w : weights) {
        if (!std::isfinite(w) || w < 0.0f) return false;
        sum += w;
    }
    return std::fabs(sum - 1.0f) < 1e-3f;
}
