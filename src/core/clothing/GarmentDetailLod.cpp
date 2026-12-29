#include "src/core/clothing/GarmentDetailLod.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

const char* garmentDetailLodKey(GarmentDetailLod lod) {
    switch (lod) {
        case GarmentDetailLod::Close: return "close";
        case GarmentDetailLod::Normal: return "normal";
        case GarmentDetailLod::Distant: return "distant";
        case GarmentDetailLod::Count: break;
    }
    return "unknown";
}

const char* garmentDetailLodDisplayName(GarmentDetailLod lod) {
    switch (lod) {
        case GarmentDetailLod::Close: return "Close";
        case GarmentDetailLod::Normal: return "Normal";
        case GarmentDetailLod::Distant: return "Distant";
        case GarmentDetailLod::Count: break;
    }
    return "Unknown";
}

bool garmentDetailLodFromKey(const char* key, GarmentDetailLod& out) {
    if (!key) return false;
    for (uint32_t i = 0; i < static_cast<uint32_t>(GarmentDetailLod::Count);
         ++i) {
        const auto lod = static_cast<GarmentDetailLod>(i);
        if (std::strcmp(garmentDetailLodKey(lod), key) == 0) {
            out = lod;
            return true;
        }
    }
    return false;
}

float garmentProjectedHeightPixels(float distanceMeters, float heightMeters,
                                   float viewportHeightPixels, float fovDeg) {
    if (!std::isfinite(distanceMeters) || distanceMeters <= 0.01f) return 1.0e6f;
    if (!std::isfinite(heightMeters) || heightMeters <= 0.0f) heightMeters = 1.75f;
    if (!std::isfinite(viewportHeightPixels) || viewportHeightPixels <= 0.0f)
        viewportHeightPixels = 1080.0f;
    if (!std::isfinite(fovDeg) || fovDeg < 5.0f || fovDeg > 160.0f) fovDeg = 45.0f;
    const float halfTan = std::tan(std::max(0.01f, fovDeg) * 0.5f *
                                   (3.14159265358979323846f / 180.0f));
    return heightMeters / (2.0f * distanceMeters * halfTan) *
           viewportHeightPixels;
}

GarmentDetailLod garmentDetailLodForProjectedPixels(float projectedPixels) {
    if (!std::isfinite(projectedPixels)) return GarmentDetailLod::Close;
    if (projectedPixels >= 800.0f) return GarmentDetailLod::Close;
    if (projectedPixels >= 180.0f) return GarmentDetailLod::Normal;
    return GarmentDetailLod::Distant;
}

GarmentDetailLod garmentDetailLodForDistance(
    float distanceMeters, float heightMeters, float viewportHeightPixels,
    float fovDeg) {
    return garmentDetailLodForProjectedPixels(
        garmentProjectedHeightPixels(distanceMeters, heightMeters,
                                     viewportHeightPixels, fovDeg));
}
