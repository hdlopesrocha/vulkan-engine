#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/wildlife/ground/WildlifeAnalyticTerrain.hpp"
#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"

// Diagnostic/test provider exposing six fixed terrain patches (flat, uphill,
// downhill, cross-slope, uneven, small step) laid out along world X. It uses
// exactly the same analytic height formulas as the Task 05 validation scene's
// HeightMap SDF objects, is immutable/thread-safe and never mutates terrain.
class WildlifeTerrainPatchProvider final : public WildlifeGroundProvider {
public:
    static constexpr std::uint8_t kPatchCount = 6u;
    static constexpr float kPatchPitch = 5.0f;
    static constexpr float kPatchHalfX = 2.2f;
    static constexpr float kPatchHalfZ = 1.6f;
    static constexpr float kSlope = 0.18f;
    static constexpr float kUnevenAmplitude = 0.09f;
    static constexpr float kStepHeight = 0.12f;

    explicit WildlifeTerrainPatchProvider(std::uint64_t revision = 1u,
                                          float normalSampleStepMeters = 0.03f);

    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override { return revision_; }
    std::uint64_t surfaceIdentity() const override { return surfaceIdentity_; }
    WildlifeGroundProviderKind kind() const override {
        return WildlifeGroundProviderKind::AnalyticPatches;
    }
    const char* name() const override { return "analytic_patches"; }

    static WildlifeTerrainShape shapeForPatch(int patchIndex);
    static glm::vec2 patchCenter(int patchIndex);
    static WildlifeAnalyticTerrain terrainForPatch(int patchIndex);
    static int patchIndexAtWorldX(float worldX);
    static const char* patchName(int patchIndex);

private:
    std::uint64_t revision_ = 1u;
    std::uint64_t surfaceIdentity_ = 0u;
    float normalStep_ = 0.03f;
};
