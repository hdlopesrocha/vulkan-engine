#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensitySample.hpp"
#include "src/world/vegetation/VegetationProfile.hpp"

class LinearFeatureNetwork;

// Deterministic continuous vegetation density evaluator driven by the shared
// scene-local EnvironmentalField. It owns no terrain sampler and never mutates
// the field. One evaluator supports all profiles/layers; individual placement
// consumers request the profile/layer they need.
class VegetationDensityField {
public:
    VegetationDensityField() = default;
    VegetationDensityField(
        std::shared_ptr<const EnvironmentalField> field,
        const VegetationDensityConfig& config,
        std::vector<VegetationProfile> profiles,
        std::shared_ptr<const LinearFeatureNetwork> linearFeatures = {});

    bool valid() const { return valid_; }
    const VegetationDensityConfig& config() const { return config_; }
    std::shared_ptr<const EnvironmentalField> environmentField() const {
        return field_;
    }
    const std::shared_ptr<const LinearFeatureNetwork>& linearFeatures() const {
        return linearFeatures_;
    }
    bool hasFeatureClearance() const;
    const std::vector<VegetationProfile>& profiles() const { return profiles_; }
    std::size_t profileCount() const { return profiles_.size(); }
    const VegetationProfile* profileAt(std::size_t index) const {
        return index < profiles_.size() ? &profiles_[index] : nullptr;
    }
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;

    // Evaluates one profile. Returns false for invalid evaluator, bad input or
    // invalid profile index; a disabled profile returns true with zero density.
    bool sampleProfile(float x, float z, std::size_t profileIndex,
                       VegetationDensitySample& out) const;

    // Deterministically selects an enabled profile in `layer` using a
    // caller-supplied [0,1) pick weighted by profile density. Returns false
    // when the layer has no enabled profile or all densities vanish.
    bool selectProfile(float x, float z, VegetationLayer layer, float pick,
                       VegetationDensitySample& out) const;

    // Highest-density enabled profile in `layer` (stable lowest-index tie
    // break). Returns false when no enabled profile belongs to the layer.
    bool sampleLayerMaximum(float x, float z, VegetationLayer layer,
                            VegetationDensitySample& out) const;

    // Highest-density enabled tree profile assigned to `treeFamily`.
    bool sampleTreeFamilyMaximum(float x, float z, int treeFamily,
                                 VegetationDensitySample& out) const;

    // Cheap coherent multi-scale patch/clearing field in [0,1] for one profile.
    // Does not query the terrain/environmental field; intended for per-instance
    // thinning/clustering after one environmental sample.
    float spatialVariationAt(float x, float z,
                             std::size_t profileIndex) const;

    // Approximate owned memory (profiles + strings + config).
    std::size_t memoryBytes() const;

private:
    std::uint32_t profileSeed(std::size_t profileIndex) const;
    bool sampleField(float x, float z, EnvironmentFieldSample& out) const;
    float spatialVariationBaseAt(float x, float z,
                                 std::size_t profileIndex) const;
    float featureClearanceAt(float x, float z) const;
    void computeProfile(const EnvironmentFieldSample& fieldSample, float x,
                        float z, std::size_t profileIndex, bool enabled,
                        VegetationDensitySample& out) const;

    std::shared_ptr<const EnvironmentalField> field_;
    std::shared_ptr<const LinearFeatureNetwork> linearFeatures_;
    VegetationDensityConfig config_;
    std::vector<VegetationProfile> profiles_;
    bool valid_ = false;
};
