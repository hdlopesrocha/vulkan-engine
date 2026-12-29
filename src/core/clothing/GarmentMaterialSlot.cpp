#include "src/core/clothing/GarmentMaterialSlot.hpp"

#include <algorithm>
#include <cmath>

namespace {

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

}  // namespace

void GarmentMaterialSlot::sanitize() {
    if (slot.empty()) slot = "body";
    if (profile.empty()) profile = "cotton";
    if (pattern.empty()) pattern = "solid";
    auto clampFinite = [](float v, float lo, float hi, float fallback) {
        if (!std::isfinite(v)) return fallback;
        return std::max(lo, std::min(hi, v));
    };
    baseColor.r = clampFinite(baseColor.r, 0.0f, 1.0f, 0.55f);
    baseColor.g = clampFinite(baseColor.g, 0.0f, 1.0f, 0.55f);
    baseColor.b = clampFinite(baseColor.b, 0.0f, 1.0f, 0.55f);
    colorVariation = clampFinite(colorVariation, 0.0f, 1.0f, 0.35f);
    surfaceDetail = clampFinite(surfaceDetail, 0.0f, 2.0f, 1.0f);
}

bool GarmentMaterialSlot::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (slot.empty()) return fail("material slot name is empty");
    if (profile.empty()) return fail("material profile is empty");
    for (float c : {baseColor.r, baseColor.g, baseColor.b}) {
        if (!std::isfinite(c) || c < 0.0f || c > 1.0f)
            return fail("material colour out of range");
    }
    if (!std::isfinite(colorVariation) || colorVariation < 0.0f ||
        colorVariation > 1.0f)
        return fail("colorVariation out of range");
    if (!std::isfinite(surfaceDetail) || surfaceDetail < 0.0f ||
        surfaceDetail > 2.0f)
        return fail("surfaceDetail out of range");
    return true;
}

uint64_t GarmentMaterialSlot::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvMix(hash, slot.data(), slot.size());
    hash = fnvMix(hash, profile.data(), profile.size());
    hash = fnvMix(hash, materialReference.data(), materialReference.size());
    hash = fnvMix(hash, &baseColor, sizeof(baseColor));
    hash = fnvMix(hash, pattern.data(), pattern.size());
    hash = fnvMix(hash, &colorVariation, sizeof(colorVariation));
    hash = fnvMix(hash, &surfaceDetail, sizeof(surfaceDetail));
    hash = fnvMix(hash, &wearEnabled, sizeof(wearEnabled));
    return hash;
}
