#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/GeologicalFormation.hpp"
#include "src/world/environment/GeologicalExposureProvider.hpp"
#include "src/world/environment/HydrologicalLandscapeProvider.hpp"

// Scene-local, deterministic CPU environmental field. It samples terrain
// heights from an existing HeightFunction (no duplicate terrain generator) and
// derives slope/normal/curvature/geological/soil/moisture properties. It does
// not mutate terrain, does not touch the SDF octree and is safe to share
// read-only; the optional exact-point cache is mutex-protected.
class HydrologyField;
class ClimateField;

class EnvironmentalField {
public:
    EnvironmentalField();
    EnvironmentalField(
        std::shared_ptr<const HeightFunction> heightFunction,
        const BoundingBox& bounds,
        const EnvironmentFieldConfig& config = {},
        float waterLevelMeters = 0.0f,
        std::shared_ptr<const GeologicalFormation> geologicalFormation = {},
        const GeologicalExposureProvider* geologicalExposureProvider = nullptr,
        const HydrologicalLandscapeProvider* hydrologicalLandscapeProvider =
            nullptr);

    bool valid() const { return valid_; }
    const EnvironmentFieldConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevelMeters_; }
    bool geologicalFormationEnabled() const {
        return formation_ && config_.formation.enabled;
    }
    const std::shared_ptr<const GeologicalFormation>& geologicalFormation()
        const {
        return formation_;
    }
    const GeologicalExposureProvider* geologicalExposureProvider() const {
        return exposureProvider_;
    }
    void attachGeologicalExposureProvider(
        const GeologicalExposureProvider* provider);
    const HydrologicalLandscapeProvider* hydrologicalLandscapeProvider() const {
        return landscapeProvider_;
    }
    void attachHydrologicalLandscapeProvider(
        const HydrologicalLandscapeProvider* provider);
    const std::shared_ptr<const HydrologyField>& hydrologyField() const {
        return hydrology_;
    }
    // Attaches an already-baked hydrology field for Phase 5 query channels and
    // invalidates cached samples so subsequent requests include hydrology.
    // Call before sharing the field across consumers; null detaches hydrology.
    void attachHydrologyField(std::shared_ptr<const HydrologyField> field);
    // Attaches an already-baked Phase 8 ClimateField for spatial climate
    // query channels and invalidates cached samples. Call before sharing the
    // field; null detaches climate. Climate queries add zero terrain
    // height calls.
    void attachClimateField(std::shared_ptr<const ClimateField> field);
    const std::shared_ptr<const ClimateField>& climateField() const {
        return climate_;
    }

    // Samples all implemented properties.
    bool sample(float x, float z, EnvironmentFieldSample& out) const;
    // Samples only the requested properties; unrelated calculations are
    // skipped. Returns false and resets out on invalid field/input/height.
    bool sample(float x, float z, EnvironmentProperty properties,
                EnvironmentFieldSample& out) const;

    // Cache management (cache optimization only; never changes results).
    void clearCache() const;
    // Invalidates cached samples whose sample XZ lies inside the inclusive
    // rectangle. Callers that mutate a terrain region should include a
    // sampleStepMeters halo so cached finite-difference stencils that touch
    // the changed region are refreshed too.
    void invalidateRegion(float minX, float minZ, float maxX, float maxZ) const;
    std::size_t cacheEntryCount() const;
    std::size_t cacheCapacity() const;
    std::uint64_t cacheHits() const;
    std::uint64_t cacheMisses() const;
    // Approximate heap/object bytes owned by this field (cache entries + self).
    std::size_t memoryBytes() const;

private:
    struct CacheEntry {
        // 0 = empty, 1 = occupied, 2 = invalidated tombstone.
        std::uint8_t state = 0u;
        std::uint8_t reserved[3] = {0u, 0u, 0u};
        float x = 0.0f;
        float z = 0.0f;
        std::uint32_t mask = 0u;
        EnvironmentFieldSample sample;
    };

    bool sampleUncached(float x, float z, std::uint32_t mask,
                        EnvironmentFieldSample& out) const;
    bool findCached(float x, float z, std::uint32_t mask,
                    EnvironmentFieldSample& out) const;
    void storeCached(float x, float z, std::uint32_t mask,
                     const EnvironmentFieldSample& sample) const;

    std::shared_ptr<const HeightFunction> heightFunction_;
    std::shared_ptr<const GeologicalFormation> formation_;
    const GeologicalExposureProvider* exposureProvider_ = nullptr;
    const HydrologicalLandscapeProvider* landscapeProvider_ = nullptr;
    std::shared_ptr<const HydrologyField> hydrology_;
    std::shared_ptr<const ClimateField> climate_;
    BoundingBox bounds_;
    EnvironmentFieldConfig config_;
    float waterLevelMeters_ = 0.0f;
    glm::vec3 beddingNormal_{0.0f, 1.0f, 0.0f};
    bool valid_ = false;
    bool boundsValid_ = false;

    mutable std::mutex cacheMutex_;
    mutable std::vector<CacheEntry> cache_;
    mutable std::size_t cacheCount_ = 0;
    mutable std::uint64_t cacheHits_ = 0;
    mutable std::uint64_t cacheMisses_ = 0;
};
