#pragma once

#include <cstdint>
#include <memory>

#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"

class Octree;

// Read-only adapter over an SDF octree (any surface layer, not a heightfield).
// It scans downward inside the layer's root cube, detects air->solid crossings
// (positive SDF to negative/zero SDF: the SDF sign convention is negative
// inside solid, positive outside), refines with bounded bisection/gradient
// evaluation, and derives the outward normal from the trilinear gradient. It
// rejects missing nodes, out-of-bounds queries and ceiling/underside crossings
// whose outward normal points downward; steep/wall normals are returned as
// valid surface samples so the pose layer can classify them untraversable. A
// per-query shared tree lock is held only during that query; the Octree is
// kept alive by shared_ptr and never copied or mutated.
class WildlifeSdfOctreeGroundProvider final : public WildlifeGroundProvider {
public:
    WildlifeSdfOctreeGroundProvider(
        std::shared_ptr<const Octree> octree,
        float searchTopMeters, float searchBottomMeters,
        float scanStepMeters = 0.05f, uint32_t maxScanSamples = 96u,
        uint32_t maxRefineIterations = 24u,
        std::uint64_t revisionOverride = 0u);
    ~WildlifeSdfOctreeGroundProvider() override;

    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override;
    std::uint64_t surfaceIdentity() const override { return surfaceIdentity_; }
    WildlifeGroundProviderKind kind() const override {
        return WildlifeGroundProviderKind::SdfOctree;
    }
    const char* name() const override { return "sdf_octree"; }

private:
    std::shared_ptr<const Octree> octree_;
    float searchTop_ = 0.0f;
    float searchBottom_ = 0.0f;
    float scanStep_ = 0.05f;
    std::uint32_t maxScanSamples_ = 96u;
    std::uint32_t maxRefineIterations_ = 24u;
    std::uint64_t revisionOverride_ = 0u;
    std::uint64_t surfaceIdentity_ = 0u;
};
