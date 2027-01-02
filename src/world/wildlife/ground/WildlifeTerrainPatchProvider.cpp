#include "src/world/wildlife/ground/WildlifeTerrainPatchProvider.hpp"

#include <cmath>

namespace {

std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

} // namespace

WildlifeTerrainPatchProvider::WildlifeTerrainPatchProvider(
    std::uint64_t revision, float normalSampleStepMeters)
    : revision_(revision ? revision : 1u),
      normalStep_(std::isfinite(normalSampleStepMeters) &&
                          normalSampleStepMeters > 1.0e-5f
                      ? normalSampleStepMeters : 0.03f) {
    std::uint64_t h = hashCombine(0x57544c4450415443ull, kPatchCount);
    h = hashCombine(h, static_cast<std::uint64_t>(
                           static_cast<std::uint8_t>(WildlifeTerrainShape::Flat)));
    surfaceIdentity_ = h;
}

WildlifeTerrainShape WildlifeTerrainPatchProvider::shapeForPatch(
    int patchIndex) {
    switch (patchIndex) {
        case 0: return WildlifeTerrainShape::Flat;
        case 1: return WildlifeTerrainShape::Uphill;
        case 2: return WildlifeTerrainShape::Downhill;
        case 3: return WildlifeTerrainShape::CrossSlope;
        case 4: return WildlifeTerrainShape::Uneven;
        case 5: return WildlifeTerrainShape::Step;
        default: return WildlifeTerrainShape::Flat;
    }
}

glm::vec2 WildlifeTerrainPatchProvider::patchCenter(int patchIndex) {
    const float x = (static_cast<float>(patchIndex) -
                     (static_cast<float>(kPatchCount) - 1.0f) * 0.5f) *
                    kPatchPitch;
    return glm::vec2(x, 0.0f);
}

WildlifeAnalyticTerrain WildlifeTerrainPatchProvider::terrainForPatch(
    int patchIndex) {
    WildlifeAnalyticTerrain t;
    t.shape = shapeForPatch(patchIndex);
    const glm::vec2 c = patchCenter(patchIndex);
    t.originX = c.x;
    t.originZ = c.y;
    t.slope = kSlope;
    t.unevenAmplitude = kUnevenAmplitude;
    t.stepHeight = kStepHeight;
    return t;
}

int WildlifeTerrainPatchProvider::patchIndexAtWorldX(float worldX) {
    if (!std::isfinite(worldX)) return -1;
    for (int i = 0; i < static_cast<int>(kPatchCount); ++i) {
        const float cx = patchCenter(i).x;
        if (worldX >= cx - kPatchHalfX && worldX <= cx + kPatchHalfX)
            return i;
    }
    return -1;
}

const char* WildlifeTerrainPatchProvider::patchName(int patchIndex) {
    if (patchIndex < 0 || patchIndex >= static_cast<int>(kPatchCount))
        return "none";
    return wildlifeTerrainShapeName(shapeForPatch(patchIndex));
}

WildlifeGroundSample WildlifeTerrainPatchProvider::sampleGround(
    float worldX, float worldZ) const {
    WildlifeGroundSample out;
    if (!std::isfinite(worldX) || !std::isfinite(worldZ)) {
        out.status = WildlifeGroundStatus::InvalidQuery;
        return out;
    }
    const int patch = patchIndexAtWorldX(worldX);
    if (patch < 0 || std::fabs(worldZ) > kPatchHalfZ) {
        out.status = WildlifeGroundStatus::OutOfBounds;
        return out;
    }
    const WildlifeAnalyticTerrain terrain = terrainForPatch(patch);
    const float h = terrain.getHeightAt(worldX, worldZ);
    const float hxp = terrain.getHeightAt(worldX + normalStep_, worldZ);
    const float hxm = terrain.getHeightAt(worldX - normalStep_, worldZ);
    const float hzp = terrain.getHeightAt(worldX, worldZ + normalStep_);
    const float hzm = terrain.getHeightAt(worldX, worldZ - normalStep_);
    if (!std::isfinite(h) || !std::isfinite(hxp) || !std::isfinite(hxm) ||
        !std::isfinite(hzp) || !std::isfinite(hzm)) {
        out.status = WildlifeGroundStatus::NoSurface;
        return out;
    }
    const float gx = (hxp - hxm) / (2.0f * normalStep_);
    const float gz = (hzp - hzm) / (2.0f * normalStep_);
    const float len = std::sqrt(gx * gx + 1.0f + gz * gz);
    if (!(len > 1.0e-6f) || !std::isfinite(len)) {
        out.status = WildlifeGroundStatus::InvalidSurface;
        return out;
    }
    out.position = glm::vec3(worldX, h, worldZ);
    out.normal = glm::vec3(-gx / len, 1.0f / len, -gz / len);
    if (!std::isfinite(out.normal.x) || !std::isfinite(out.normal.y) ||
        !std::isfinite(out.normal.z) || out.normal.y <= 0.0f) {
        out.status = WildlifeGroundStatus::InvalidSurface;
        return out;
    }
    out.status = WildlifeGroundStatus::Valid;
    return out;
}
