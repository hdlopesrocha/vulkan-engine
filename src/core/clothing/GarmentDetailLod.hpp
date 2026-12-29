#pragma once

#include <cstdint>

// Distance/projected-size detail LOD policy shared by garment geometry and
// render/UI diagnostics. Close preserves all micro details; Normal removes
// imperceptible micro-stitches/zipper teeth; Distant keeps major construction
// (collars/cuffs/pockets/panels/laces/sole/upper/shaft) and drops tiny
// decorative details or simplifies repeated micro detail counts.
enum class GarmentDetailLod : uint32_t {
    Close = 0,
    Normal,
    Distant,
    Count
};

const char* garmentDetailLodKey(GarmentDetailLod lod);
const char* garmentDetailLodDisplayName(GarmentDetailLod lod);
bool garmentDetailLodFromKey(const char* key, GarmentDetailLod& out);

float garmentProjectedHeightPixels(float distanceMeters,
                                   float heightMeters = 1.75f,
                                   float viewportHeightPixels = 1080.0f,
                                   float fovDeg = 45.0f);
GarmentDetailLod garmentDetailLodForDistance(
    float distanceMeters, float heightMeters = 1.75f,
    float viewportHeightPixels = 1080.0f, float fovDeg = 45.0f);
GarmentDetailLod garmentDetailLodForProjectedPixels(float projectedPixels);
