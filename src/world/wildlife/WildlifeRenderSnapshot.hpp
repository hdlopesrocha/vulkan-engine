#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/wildlife/WildlifeRenderAnimal.hpp"

// Immutable renderer-facing snapshot. Plain CPU value independent of Vulkan
// resources and simulation ownership.
class WildlifeRenderSnapshot {
public:
    WildlifeRenderSnapshot() = default;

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
    const std::vector<WildlifeRenderAnimal>& animals() const {
        return animals_;
    }
    const std::vector<std::uint32_t>& enabledSpecies() const {
        return enabledSpecies_;
    }
    std::size_t memoryBytes() const;

    // Diagnostic-only capture helper: constructs an immutable snapshot from
    // explicit renderer animals without touching WildlifeWorld state. Used by
    // the isolated wildlife anatomy baseline validation scene; simulation and
    // population code never calls this factory.
    static WildlifeRenderSnapshot createDiagnostic(
        std::vector<WildlifeRenderAnimal> animals,
        int renderQuality, float nearLodDistanceMeters,
        float farLodDistanceMeters, int maxRenderBodies);

private:
    friend class WildlifeWorld;
    bool valid_ = false;
    std::uint64_t revision_ = 0u;
    std::uint32_t seed_ = 0u;
    double worldTimeYears_ = 0.0;
    BoundingBox bounds_;
    float regionSize_ = 512.0f;
    int regionCols_ = 0;
    int regionRows_ = 0;
    float nearLodDistance_ = 120.0f;
    float farLodDistance_ = 600.0f;
    int renderQuality_ = 1;
    int maxRenderBodies_ = 1200;
    std::vector<WildlifeRenderAnimal> animals_;
    std::vector<std::uint32_t> enabledSpecies_;
};
