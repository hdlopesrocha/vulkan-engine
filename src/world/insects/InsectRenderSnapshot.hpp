#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/insects/InsectRenderItem.hpp"

class InsectEcologyWorld;

// Immutable renderer-facing snapshot of visible insects/colonies/swarms.
class InsectRenderSnapshot {
public:
    InsectRenderSnapshot() = default;
    bool valid() const { return valid_; }
    std::uint64_t revision() const { return revision_; }
    std::uint32_t seed() const { return seed_; }
    double worldTimeYears() const { return worldTimeYears_; }
    const BoundingBox& bounds() const { return bounds_; }
    float regionSizeMeters() const { return regionSize_; }
    int regionCols() const { return regionCols_; }
    int regionRows() const { return regionRows_; }
    float nearLodDistanceMeters() const { return nearLodDistance_; }
    float farLodDistanceMeters() const { return farLodDistance_; }
    int renderQuality() const { return renderQuality_; }
    int maxRenderBodies() const { return maxRenderBodies_; }
    const std::vector<InsectRenderItem>& items() const { return items_; }
    const std::vector<std::uint32_t>& enabledSpecies() const {
        return enabledSpecies_;
    }
    std::size_t memoryBytes() const;

private:
    friend class InsectEcologyWorld;
    bool valid_ = false;
    std::uint64_t revision_ = 0u;
    std::uint32_t seed_ = 0u;
    double worldTimeYears_ = 0.0;
    BoundingBox bounds_;
    float regionSize_ = 512.0f;
    int regionCols_ = 0;
    int regionRows_ = 0;
    float nearLodDistance_ = 40.0f;
    float farLodDistance_ = 180.0f;
    int renderQuality_ = 1;
    int maxRenderBodies_ = 600;
    std::vector<InsectRenderItem> items_;
    std::vector<std::uint32_t> enabledSpecies_;
};
