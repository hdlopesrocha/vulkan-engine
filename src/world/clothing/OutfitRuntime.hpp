#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/core/clothing/GarmentBodyRegion.hpp"
#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentDetailLod.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/GarmentInstanceConfig.hpp"
#include "src/core/clothing/OutfitCompatibilityStatus.hpp"
#include "src/core/clothing/OutfitDefinition.hpp"
#include "src/core/clothing/OutfitValidationReport.hpp"
#include "src/core/clothing/ClothesLabProfile.hpp"
#include "src/geometry/clothing/GarmentDeformer.hpp"
#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"
#include "src/core/clothing/GarmentMaterialSet.hpp"

// Active outfit instance/manager for one character: equips/removes/replaces
// garments, validates compatibility/layering, fits successive layers around
// accumulated inner thickness/clearance, caches fitted templates/materials
// incrementally, validates inter-garment clearance and deforms equipped
// garments with the character skeleton. No geometry is duplicated per outfit;
// saved outfits store only stable IDs and instance configuration.
class CharacterSdfModel;

class OutfitRuntime {
public:
    OutfitRuntime(const GarmentCatalogue& catalogue,
                  const GarmentFabricLibrary& fabricLibrary);

    void setBody(const GarmentBodyMeasurements& measurements);
    bool setDetailLod(GarmentDetailLod lod, std::string* error = nullptr);
    GarmentDetailLod detailLod() const { return detailLod_; }
    const GarmentBodyMeasurements& body() const { return body_; }

    bool equip(const std::string& garmentId,
               const std::string& instanceId = "",
               const GarmentInstanceConfig* initialConfig = nullptr,
               bool confirmRisk = false, std::string* error = nullptr,
               OutfitValidationReport* report = nullptr);
    bool equipConfig(const GarmentInstanceConfig& config, bool confirmRisk,
                     std::string* error = nullptr,
                     OutfitValidationReport* report = nullptr);
    bool replace(const std::string& instanceId, const std::string& newGarmentId,
                 bool confirmRisk = false, std::string* error = nullptr,
                 OutfitValidationReport* report = nullptr);
    bool remove(const std::string& instanceId);
    void clear();

    bool setFitProfile(const std::string& instanceId, GarmentFitProfile profile,
                       std::string* error = nullptr);
    bool setFitOverride(const std::string& instanceId, const std::string& key,
                        float value, std::string* error = nullptr);
    bool setGeometryOverride(const std::string& instanceId,
                             const std::string& componentId,
                             const std::string& parameter, float value,
                             std::string* error = nullptr);
    bool clearGeometryOverride(const std::string& instanceId,
                               const std::string& componentId,
                               const std::string& parameter,
                               std::string* error = nullptr);
    bool clearGeometryOverrides(const std::string& instanceId,
                                std::string* error = nullptr);
    GarmentDefinition effectiveDefinition(const std::string& instanceId,
                                          std::string* error = nullptr) const;
    bool setLayerPriorityOffset(const std::string& instanceId, int offset,
                                std::string* error = nullptr);
    bool setInterGarmentClearance(const std::string& instanceId, float value,
                                  std::string* error = nullptr);
    bool setInstanceEnabled(const std::string& instanceId, bool enabled);
    bool setInstanceVisible(const std::string& instanceId, bool visible);
    bool resetGarmentDefaults(const std::string& instanceId,
                              std::string* error = nullptr);
    bool resetFit(const std::string& instanceId,
                  std::string* error = nullptr);
    bool resetAppearance(const std::string& instanceId,
                         std::string* error = nullptr);

    bool setMaterialProfile(const std::string& instanceId,
                            const std::string& slot,
                            const std::string& profileId,
                            std::string* error = nullptr);
    bool setMaterialColor(const std::string& instanceId,
                          const std::string& slot, const glm::vec3& color,
                          std::string* error = nullptr);
    bool setMaterialRoughness(const std::string& instanceId,
                              const std::string& slot, float roughness,
                              std::string* error = nullptr);
    bool setMaterialSurfaceDetail(const std::string& instanceId,
                                  const std::string& slot, float intensity,
                                  std::string* error = nullptr);
    bool setMaterialTextileScale(const std::string& instanceId,
                                 const std::string& slot, float scale,
                                 std::string* error = nullptr);
    bool setMaterialPattern(const std::string& instanceId,
                            const std::string& slot,
                            GarmentFabricPattern pattern,
                            std::string* error = nullptr);
    bool setMaterialBumpStrength(const std::string& instanceId,
                                 const std::string& slot, float strength,
                                 std::string* error = nullptr);
    bool setMaterialNormalStrength(const std::string& instanceId,
                                   const std::string& slot, float strength,
                                   std::string* error = nullptr);
    bool setMaterialWearEnabled(const std::string& instanceId,
                                const std::string& slot, bool enabled,
                                std::string* error = nullptr);

    bool loadOutfit(const OutfitDefinition& outfit, bool confirmRisk = true,
                    std::string* error = nullptr,
                    OutfitValidationReport* report = nullptr);
    OutfitDefinition toOutfitDefinition(const std::string& id,
                                        const std::string& name = {},
                                        const std::string& description = {}) const;

    bool fitAll(std::string* error = nullptr);
    OutfitValidationReport validate();
    OutfitValidationReport checkCompatibility() const;
    OutfitCompatibilityStatus pairCompatibility(
        const std::string& instanceIdA, const std::string& instanceIdB,
        std::string* reason = nullptr, std::string* region = nullptr) const;

    std::vector<std::string> layerOrder() const;
    std::vector<std::string> layerOrderForRegion(
        GarmentBodyRegion region) const;
    static uint32_t bodyRegionMask(const GarmentDefinition& definition);

    std::vector<GarmentInstanceConfig> instances() const;
    const GarmentInstanceConfig* instanceConfig(
        const std::string& instanceId) const;
    const GarmentGeometryTemplate* fittedTemplate(
        const std::string& instanceId) const;
    const GarmentGeometryTemplate* posedTemplate(
        const std::string& instanceId) const;
    const GarmentFitParameters* effectiveFit(
        const std::string& instanceId) const;
    const GarmentMaterialSet* materials(const std::string& instanceId) const;

    bool deformOutfit(const CharacterSkeleton& skeleton,
                      const SkeletonPose& pose, std::string* error = nullptr,
                      const CharacterSdfModel* collisionBody = nullptr);

    uint32_t fitBuildCount() const { return fitBuildCount_; }
    uint32_t fitReuseCount() const { return fitReuseCount_; }
    uint32_t materialBuildCount() const { return materialBuildCount_; }
    uint32_t materialUpdateCount() const { return materialUpdateCount_; }
    uint32_t deformationUpdateCount() const { return deformationUpdateCount_; }
    uint32_t lastCorrectedSampleCount() const;
    ClothesLabProfiler& profiler() { return profiler_; }
    const ClothesLabProfiler& profiler() const { return profiler_; }
    uint32_t compatibilityCheckCount() const {
        return compatibilityCheckCount_;
    }
    const std::map<std::string, std::map<int, float>>& layerAdjustments() const {
        return layerAdjustments_;
    }

private:
    struct Entry {
        GarmentInstanceConfig config;
        GarmentGeometryTemplate fitted;
        bool fittedValid = false;
        uint64_t fittedKey = 0;
        GarmentFitParameters effectiveFit;
        GarmentMaterialSet materials;
        bool materialsValid = false;
        uint64_t materialsKey = 0;
        GarmentDeformer deformer;
        bool deformerReady = false;
        uint64_t deformerFittedKey = 0;
        GarmentGeometryTemplate posed;
        bool posedValid = false;
    };

    const GarmentDefinition* definitionFor(const std::string& garmentId) const;
    GarmentInstanceConfig* mutableConfig(const std::string& instanceId);
    const GarmentInstanceConfig* configFor(const std::string& instanceId) const;
    int effectivePriority(const GarmentInstanceConfig& config,
                          const GarmentDefinition& definition) const;
    bool validateInstanceConfig(const GarmentInstanceConfig& config,
                                std::string* error) const;
    bool validateMaterialOverride(const GarmentDefinition& definition,
                                  const GarmentMaterialOverride& override,
                                  std::string* error) const;
    bool ensureMaterials(Entry& entry, const GarmentDefinition& definition,
                         std::string* error);
    bool fitAllWithAdjustments(std::string* error);
    OutfitValidationReport analyzeInterGarmentClearance() const;
    void invalidatePoseCaches();
    std::string uniqueInstanceId(const std::string& base) const;

    const GarmentCatalogue* catalogue_ = nullptr;
    const GarmentFabricLibrary* fabricLibrary_ = nullptr;
    GarmentBodyMeasurements body_;
    GarmentDetailLod detailLod_ = GarmentDetailLod::Close;
    std::map<std::string, Entry> entries_;
    std::map<std::string, std::map<int, float>> layerAdjustments_;
    uint32_t fitBuildCount_ = 0;
    uint32_t fitReuseCount_ = 0;
    uint32_t materialBuildCount_ = 0;
    uint32_t materialUpdateCount_ = 0;
    uint32_t deformationUpdateCount_ = 0;
    mutable uint32_t compatibilityCheckCount_ = 0;
    bool fitDirty_ = true;
    mutable ClothesLabProfiler profiler_;
};
