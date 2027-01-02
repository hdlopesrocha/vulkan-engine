#include "src/core/character/SkinPigmentation.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clamp01(float value, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, 0.0f, 1.0f);
}

}  // namespace

void SkinPigmentation::sanitize() {
    eumelanin = clamp01(eumelanin, 0.12f);
    pheomelanin = clamp01(pheomelanin, 0.07f);
    oxyHaemoglobin = clamp01(oxyHaemoglobin, 0.45f);
    deoxyHaemoglobin = clamp01(deoxyHaemoglobin, 0.25f);
    carotenoid = clamp01(carotenoid, 0.22f);
}

bool SkinPigmentation::valid() const {
    auto inRange = [](float value) {
        return std::isfinite(value) && value >= 0.0f && value <= 1.0f;
    };
    return inRange(eumelanin) && inRange(pheomelanin) &&
           inRange(oxyHaemoglobin) && inRange(deoxyHaemoglobin) &&
           inRange(carotenoid);
}

void SkinPigmentation::deriveFromLegacyMelanin(float legacyMelanin) {
    const float m = std::isfinite(legacyMelanin)
        ? std::clamp(legacyMelanin, 0.0f, 1.0f) : 0.35f;
    eumelanin = std::clamp(0.10f + 0.85f * m, 0.0f, 1.0f);
    pheomelanin = std::clamp(0.05f + 0.15f * (1.0f - m), 0.0f, 1.0f);
    useChromophoreModel = true;
}

bool SkinPigmentation::operator==(const SkinPigmentation& other) const {
    return useChromophoreModel == other.useChromophoreModel &&
           eumelanin == other.eumelanin &&
           pheomelanin == other.pheomelanin &&
           oxyHaemoglobin == other.oxyHaemoglobin &&
           deoxyHaemoglobin == other.deoxyHaemoglobin &&
           carotenoid == other.carotenoid;
}
