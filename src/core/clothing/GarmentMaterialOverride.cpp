#include "src/core/clothing/GarmentMaterialOverride.hpp"

#include <cmath>

void GarmentMaterialOverride::sanitize() {
    if (slot.empty()) slot = "body";
    auto clamp = [](float v, float lo, float hi, float fallback) {
        if (!std::isfinite(v)) return fallback;
        return std::max(lo, std::min(hi, v));
    };
    baseColor.r = clamp(baseColor.r, 0.0f, 1.0f, 0.5f);
    baseColor.g = clamp(baseColor.g, 0.0f, 1.0f, 0.5f);
    baseColor.b = clamp(baseColor.b, 0.0f, 1.0f, 0.5f);
    if (roughness >= 0.0f) roughness = clamp(roughness, 0.02f, 1.0f, 0.8f);
    if (surfaceDetail >= 0.0f) surfaceDetail = clamp(surfaceDetail, 0.0f, 2.0f, 1.0f);
    if (textileScale >= 0.0f) textileScale = clamp(textileScale, 0.1f, 2000.0f, 100.0f);
    if (bumpStrength >= 0.0f) bumpStrength = clamp(bumpStrength, 0.0f, 2.0f, 0.25f);
    if (normalStrength >= 0.0f) normalStrength = clamp(normalStrength, 0.0f, 2.0f, 0.32f);
    if (wearEnabled < 0) wearEnabled = -1;
    else if (wearEnabled > 1) wearEnabled = 1;
}

bool GarmentMaterialOverride::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (slot.empty()) return fail("material override slot is empty");
    if (roughness >= 0.0f && (!std::isfinite(roughness) || roughness < 0.02f ||
                              roughness > 1.0f))
        return fail("material override roughness out of range");
    if (surfaceDetail >= 0.0f &&
        (!std::isfinite(surfaceDetail) || surfaceDetail < 0.0f ||
         surfaceDetail > 2.0f))
        return fail("material override surfaceDetail out of range");
    if (textileScale >= 0.0f &&
        (!std::isfinite(textileScale) || textileScale < 0.1f ||
         textileScale > 2000.0f))
        return fail("material override textileScale out of range");
    if (bumpStrength >= 0.0f &&
        (!std::isfinite(bumpStrength) || bumpStrength < 0.0f ||
         bumpStrength > 2.0f))
        return fail("material override bumpStrength out of range");
    if (normalStrength >= 0.0f &&
        (!std::isfinite(normalStrength) || normalStrength < 0.0f ||
         normalStrength > 2.0f))
        return fail("material override normalStrength out of range");
    if (wearEnabled < -1 || wearEnabled > 1)
        return fail("material override wearEnabled invalid");
    if (hasBaseColor &&
        (!std::isfinite(baseColor.r) || !std::isfinite(baseColor.g) ||
         !std::isfinite(baseColor.b) || baseColor.r < 0.0f ||
         baseColor.g < 0.0f || baseColor.b < 0.0f || baseColor.r > 1.0f ||
         baseColor.g > 1.0f || baseColor.b > 1.0f))
        return fail("material override colour out of range");
    return true;
}
