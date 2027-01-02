#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"
#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"

// Read-only adapter over the shared TerrainColumnGrid bilinear height field. It
// queries heightAt() only (never mutates the grid); normals are central finite
// differences of the same bilinear surface.
class WildlifeColumnGridGroundProvider final : public WildlifeGroundProvider {
public:
    WildlifeColumnGridGroundProvider(std::shared_ptr<const TerrainColumnGrid> grid,
                                     std::optional<BoundingBox> bounds,
                                     std::uint64_t revision = 1u,
                                     float normalSampleStepMeters = 0.10f);

    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override { return revision_; }
    std::uint64_t surfaceIdentity() const override { return surfaceIdentity_; }
    WildlifeGroundProviderKind kind() const override {
        return WildlifeGroundProviderKind::ColumnGrid;
    }
    const char* name() const override { return "column_grid"; }

private:
    std::shared_ptr<const TerrainColumnGrid> grid_;
    std::optional<BoundingBox> bounds_;
    std::uint64_t revision_ = 1u;
    std::uint64_t surfaceIdentity_ = 0u;
    float normalStep_ = 0.10f;
};
