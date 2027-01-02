#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"

// Read-only adapter over an authoritative HeightFunction (OpenWorldSurface,
// FibonacciTerrainSurface, GeologicalTerrainSurface, road/erosion wrappers or
// an analytic test surface). Heights come from getHeightAt; normals are the
// central finite-difference gradient of the same function. The shared_ptr
// guarantees the backing surface outlives the provider.
class WildlifeHeightFunctionGroundProvider final
    : public WildlifeGroundProvider {
public:
    WildlifeHeightFunctionGroundProvider(
        std::shared_ptr<const HeightFunction> heightFunction,
        std::optional<BoundingBox> bounds = std::nullopt,
        std::uint64_t revision = 1u,
        float normalSampleStepMeters = 0.10f);

    WildlifeGroundSample sampleGround(float worldX, float worldZ) const override;
    std::uint64_t revision() const override { return revision_; }
    std::uint64_t surfaceIdentity() const override { return surfaceIdentity_; }
    WildlifeGroundProviderKind kind() const override {
        return WildlifeGroundProviderKind::HeightFunction;
    }
    const char* name() const override { return "height_function"; }

private:
    std::shared_ptr<const HeightFunction> heightFunction_;
    std::optional<BoundingBox> bounds_;
    std::uint64_t revision_ = 1u;
    std::uint64_t surfaceIdentity_ = 0u;
    float normalStep_ = 0.10f;
};
