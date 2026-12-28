#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureCurve.hpp"
#include "src/world/linear/LinearFeatureHit.hpp"
#include "src/world/linear/LinearFeatureSample.hpp"
#include "src/world/linear/LinearFeatureVerticalProfile.hpp"

// Deterministic, immutable world-space linear-feature network. It owns the
// evaluated curves, vertical profiles, spatial bin index and terrain/clearance
// queries. Every query depends only on world XZ coordinates and the network
// configuration, so terrain chunks, LOD levels and debug maps observe the same
// result. Terrain modification is applied by RoadModifiedTerrainSurface, never
// by querying/evaluating the network.
class LinearFeatureNetwork {
public:
    static std::shared_ptr<const LinearFeatureNetwork> build(
        const LinearFeatureConfig& config,
        std::shared_ptr<const HeightFunction> baseTerrain,
        const BoundingBox& mapBounds, float waterLevelMeters);

    bool valid() const { return valid_; }
    const LinearFeatureConfig& config() const { return config_; }
    const BoundingBox& mapBounds() const { return mapBounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    std::size_t featureCount() const { return features_.size(); }
    const LinearFeature* featureAt(std::size_t index) const;
    const LinearFeatureCurve* curveAt(std::size_t index) const;
    const LinearFeatureVerticalProfile* profileAt(std::size_t index) const;
    std::shared_ptr<const HeightFunction> baseTerrain() const {
        return baseTerrain_;
    }

    // Evaluates the final 3D centreline/profile sample at arc length s.
    bool sampleFeature(std::size_t featureIndex, float s,
                       LinearFeatureSample& out) const;
    bool sampleFeatureNormalized(std::size_t featureIndex, float t,
                                 LinearFeatureSample& out) const;

    // Closest feature query over the whole network (deterministic nearest
    // lateral distance). Returns false only when no feature is nearby/valid.
    bool closestPoint(float x, float z, LinearFeatureHit& out) const;
    bool closestPointOnFeature(std::size_t featureIndex, float x, float z,
                               LinearFeatureHit& out) const;

    // Original terrain elevation (from the shared height function).
    float terrainHeightAt(float x, float z) const;
    // Terrain modification delta for the given original base height at (x,z).
    // Zero when modification is disabled or outside every road influence.
    float heightDeltaAt(float x, float z, float baseHeight) const;
    // Adapted terrain elevation (base + modification delta).
    float modifiedHeightAt(float x, float z) const;
    // Smooth curved vegetation clearance factor in [0,1] (0 on road/shoulder,
    // 1 outside clearance+falloff).
    float vegetationClearanceAt(float x, float z) const;
    // 1 when no feature clearance applies; useful for debug/validation.
    float featureClearanceAt(float x, float z) const {
        return vegetationClearanceAt(x, z);
    }

    // Conservative XZ influence bounds of one feature and of the whole network
    // (including road/shoulder/cut-fill/clearance/paint margins).
    bool featureInfluenceBounds(std::size_t featureIndex, glm::vec2& minOut,
                                glm::vec2& maxOut) const;
    bool networkInfluenceBounds(glm::vec2& minOut, glm::vec2& maxOut) const;

    // Total world-space segment/bin entries (diagnostics/performance).
    std::size_t spatialEntryCount() const { return spatialEntryCount_; }
    std::size_t memoryBytes() const;

    // Incremental feature update: unchanged feature curves/profiles are reused
    // (shared curve pointers; profile copied), only the updated feature is
    // re-evaluated. The spatial index is rebuilt from the immutable entries so
    // the result is identical to a fresh build.
    std::shared_ptr<const LinearFeatureNetwork> withUpdatedFeature(
        const LinearFeature& updated) const;

private:
    struct BinEntry {
        std::uint32_t featureIndex = 0;
        std::uint32_t segmentIndex = 0;
    };
    static constexpr float kSpatialBinSize = 64.0f;

    bool buildFeature(std::size_t index);
    void buildSpatialIndex();
    void insertFeatureSegments(std::size_t index,
                               std::unordered_map<std::uint64_t,
                                                  std::vector<BinEntry>>& bins,
                               std::size_t& entryCount) const;
    float featureInfluenceRadius(std::size_t index) const;
    void candidateFeatures(float x, float z,
                           std::array<std::uint32_t, 128>& candidates,
                           std::size_t& count) const;
    bool evaluateHit(std::size_t index, float x, float z,
                     LinearFeatureHit& out) const;

    LinearFeatureConfig config_;
    std::shared_ptr<const HeightFunction> baseTerrain_;
    BoundingBox mapBounds_;
    float waterLevel_ = 0.0f;
    std::vector<LinearFeature> features_;
    std::vector<std::shared_ptr<const LinearFeatureCurve>> curves_;
    std::vector<LinearFeatureVerticalProfile> profiles_;
    std::vector<float> influenceRadii_;
    std::unordered_map<std::uint64_t, std::vector<BinEntry>> bins_;
    std::size_t spatialEntryCount_ = 0;
    bool valid_ = false;
};
