#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/app/controllers/ClothesLabRenderPacker.hpp"
#include "src/core/clothing/ClothesLabAnimationPreset.hpp"
#include "src/core/clothing/ClothesLabProfile.hpp"
#include "src/core/clothing/GarmentDetailLod.hpp"
#include "src/core/clothing/ClothesLabCameraView.hpp"
#include "src/core/clothing/ClothesLabDisplayMode.hpp"
#include "src/core/clothing/ClothesLabGeometryControl.hpp"
#include "src/core/clothing/ClothesLabLayerMode.hpp"
#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/GarmentFitParameters.hpp"
#include "src/core/clothing/GarmentInstanceConfig.hpp"
#include "src/core/clothing/GarmentMaterialSet.hpp"
#include "src/core/clothing/OutfitDefinition.hpp"
#include "src/core/clothing/OutfitLibrary.hpp"
#include "src/core/clothing/OutfitValidationReport.hpp"
#include "src/core/clothing/OutfitCompatibilityStatus.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"

// Application-side Clothes Lab workspace controller. Owns the immutable
// catalogue/fabric profiles, editable outfit library and active/preview outfit
// runtimes, UI browse/filter/selection state, transient inspection modes,
// animation preview pose evaluation and packed dynamic-SDF render state.
// All garment operations delegate to the existing Phase 1-6 systems; no
// duplicate garment/material/outfit backend exists here.
class CharacterSdfModel;

class ClothesLabController {
public:
    ClothesLabController();

    bool configure(const std::string& defaultOutfitId = "outfit.casual",
                   const std::string& outfitDirectory = "",
                   std::string* error = nullptr);
    void reset();
    bool configured() const { return configured_; }

    const GarmentCatalogue& catalogue() const { return catalogue_; }
    const GarmentFabricLibrary& fabricLibrary() const { return fabricLibrary_; }
    const OutfitLibrary& outfitLibrary() const { return outfitLibrary_; }
    OutfitRuntime& runtime() { return runtime_; }
    const OutfitRuntime& runtime() const { return runtime_; }
    const OutfitRuntime& previewRuntime() const { return previewRuntime_; }

    // ── Catalogue browsing and filtering ────────────────────────────────
    void setSearchText(const std::string& text);
    const std::string& searchText() const { return searchText_; }
    void setCategoryFilter(int categoryOrMinusOne);
    int categoryFilter() const { return categoryFilter_; }
    void setSubcategoryFilter(int subcategoryOrMinusOne);
    int subcategoryFilter() const { return subcategoryFilter_; }
    void setFitFilter(int profileOrMinusOne);
    int fitFilter() const { return fitFilter_; }
    void setMaterialFilter(const std::string& profileId);
    const std::string& materialFilter() const { return materialFilter_; }
    void setFavoritesOnly(bool enabled);
    bool favoritesOnly() const { return favoritesOnly_; }
    void setRecentOnly(bool enabled);
    bool recentOnly() const { return recentOnly_; }
    void clearFilters();
    void toggleFavorite(const std::string& garmentId);
    bool isFavorite(const std::string& garmentId) const;
    const std::vector<std::string>& recentGarmentIds() const {
        return recentGarmentIds_;
    }
    std::vector<std::string> materialFilterOptions() const;
    const std::vector<const GarmentCatalogueEntry*>& visibleEntries() const;
    uint32_t catalogueRevision() const { return catalogueRevision_; }
    uint32_t filterRevision() const { return filterRevision_; }

    // ── Selection, preview and equip operations ─────────────────────────
    void selectCatalogueEntry(const std::string& garmentId);
    void selectEquippedInstance(const std::string& instanceId);
    const std::string& selectedGarmentId() const { return selectedGarmentId_; }
    const std::string& selectedInstanceId() const {
        return selectedInstanceId_;
    }
    const GarmentCatalogueEntry* selectedEntry() const;
    const GarmentDefinition* selectedDefinition() const;
    const GarmentInstanceConfig* selectedInstanceConfig() const;
    GarmentDefinition selectedEffectiveDefinition() const;

    bool previewGarment(const std::string& garmentId,
                        std::string* error = nullptr);
    bool previewSelected(std::string* error = nullptr);
    void clearPreview();
    bool previewActive() const { return previewActive_; }
    const std::string& previewGarmentId() const { return previewGarmentId_; }
    const GarmentInstanceConfig* previewInstanceConfig() const;

    bool equipSelected(bool confirmRisk = false, std::string* error = nullptr,
                       OutfitValidationReport* report = nullptr);
    bool replaceSelectedInstance(bool confirmRisk = false,
                                 std::string* error = nullptr,
                                 OutfitValidationReport* report = nullptr);
    bool removeSelectedInstance();
    bool clearOutfit();
    bool toggleInstanceVisible(const std::string& instanceId);
    bool isInstanceVisible(const std::string& instanceId) const;
    bool isInstanceEffectivelyVisible(const std::string& instanceId) const;
    std::vector<std::string> visibleActiveInstanceIds() const;
    OutfitValidationReport validateOutfit();
    OutfitCompatibilityStatus selectedCompatibility(std::string* reason = nullptr,
                                                    std::string* region = nullptr) const;

    // ── Fit, geometry and material editing (selected garment) ───────────
    std::vector<int> supportedFitProfilesSelected() const;
    GarmentFitProfile activeFitProfile() const;
    const GarmentFitParameters* selectedEffectiveFit() const;
    bool setSelectedFitProfile(GarmentFitProfile profile,
                               std::string* error = nullptr);
    bool setSelectedFitOverride(const std::string& key, float value,
                                std::string* error = nullptr);
    bool resetSelectedFit(std::string* error = nullptr);
    std::vector<ClothesLabGeometryControl> selectedGeometryControls() const;
    bool setSelectedGeometryOverride(const std::string& componentId,
                                     const std::string& parameter,
                                     float value,
                                     std::string* error = nullptr);
    bool clearSelectedGeometryOverride(const std::string& componentId,
                                       const std::string& parameter,
                                       std::string* error = nullptr);
    bool resetSelectedGeometry(std::string* error = nullptr);
    const GarmentMaterialSet* selectedMaterials() const;
    bool setSelectedMaterialProfile(const std::string& slot,
                                    const std::string& profileId,
                                    std::string* error = nullptr);
    bool setSelectedMaterialColor(const std::string& slot,
                                  const glm::vec3& color,
                                  std::string* error = nullptr);
    bool setSelectedMaterialRoughness(const std::string& slot, float value,
                                      std::string* error = nullptr);
    bool setSelectedMaterialSurfaceDetail(const std::string& slot, float value,
                                          std::string* error = nullptr);
    bool setSelectedMaterialTextileScale(const std::string& slot, float value,
                                         std::string* error = nullptr);
    bool setSelectedMaterialBumpStrength(const std::string& slot, float value,
                                         std::string* error = nullptr);
    bool setSelectedMaterialNormalStrength(const std::string& slot,
                                           float value,
                                           std::string* error = nullptr);
    bool setSelectedMaterialPattern(const std::string& slot,
                                    GarmentFabricPattern pattern,
                                    std::string* error = nullptr);
    bool setSelectedMaterialWearEnabled(const std::string& slot, bool enabled,
                                        std::string* error = nullptr);
    bool resetSelectedAppearance(std::string* error = nullptr);
    bool resetSelectedGarmentDefaults(std::string* error = nullptr);
    static const std::vector<glm::vec3>& colorSwatches();

    // ── Outfit library management ───────────────────────────────────────
    bool saveCurrentOutfit(const std::string& id, const std::string& name,
                           const std::string& description,
                           bool overwrite, std::string* error = nullptr);
    bool loadSavedOutfit(const std::string& id, bool confirmRisk = true,
                         std::string* error = nullptr,
                         OutfitValidationReport* report = nullptr);
    bool duplicateOutfit(const std::string& sourceId,
                         const std::string& newId,
                         const std::string& newName = {},
                         std::string* error = nullptr);
    bool renameOutfit(const std::string& id, const std::string& newName,
                      std::string* error = nullptr);
    bool deleteOutfit(const std::string& id);
    void resetOutfitLibraryDefaults();
    bool saveOutfitsToDirectory(const std::string& directory,
                                std::string* error = nullptr);
    bool loadOutfitsFromDirectory(const std::string& directory,
                                  std::string* error = nullptr);
    const std::string& outfitDirectory() const { return outfitDirectory_; }

    // ── Layer inspection, display and camera ────────────────────────────
    void setLayerMode(ClothesLabLayerMode mode);
    ClothesLabLayerMode layerMode() const { return layerMode_; }
    void setDisplayMode(ClothesLabDisplayMode mode);
    ClothesLabDisplayMode displayMode() const { return displayMode_; }
    void requestCameraView(ClothesLabCameraView view);
    ClothesLabCameraView cameraView() const { return cameraView_; }
    uint32_t cameraRequestSerial() const { return cameraRequestSerial_; }
    void setCharacterRotationDeg(float degrees);
    float characterRotationDeg() const { return characterRotationDeg_; }
    bool setDetailLod(GarmentDetailLod lod, std::string* error = nullptr);
    GarmentDetailLod detailLod() const { return detailLod_; }
    static GarmentDetailLod suggestedDetailLodForCamera(
        float distanceMeters, float viewportHeightPixels = 1080.0f);

    // ── Animation preview ───────────────────────────────────────────────
    void setAnimationPreset(ClothesLabAnimationPreset preset);
    ClothesLabAnimationPreset animationPreset() const {
        return animationPreset_;
    }
    void setAnimationPlaying(bool playing);
    bool animationPlaying() const { return animationPlaying_; }
    void resetAnimation();
    void seekAnimation(double timeSeconds);
    void advanceAnimation(float deltaSeconds);
    double animationTime() const { return animationTime_; }
    void computePreviewPose(const CharacterSkeleton& skeleton,
                            const SkeletonPose& basePose, double timeSeconds,
                            SkeletonPose& outPose) const;

    // ── Character/body sync and packed render state ─────────────────────
    bool updateBody(const GarmentBodyMeasurements& measurements,
                    std::string* error = nullptr);
    bool updateBodyFromRestPose(const CharacterSkeleton& skeleton,
                                const BodyProportions& proportions,
                                std::string* error = nullptr);
    bool updatePose(const CharacterSkeleton& skeleton,
                    const SkeletonPose& pose,
                    std::string* error = nullptr,
                    const CharacterSdfModel* collisionBody = nullptr);
    bool composeRender(const std::vector<DynamicSdfBodyGpu>& baseBodies,
                       const std::vector<glm::vec4>& baseWords,
                       std::string* error = nullptr);
    const std::vector<DynamicSdfBodyGpu>& renderBodies() const {
        return renderBodies_;
    }
    const std::vector<glm::vec4>& renderWords() const { return renderWords_; }
    const ClothesLabRenderStats& renderStats() const { return renderStats_; }
    bool renderReady() const { return renderReady_; }
    const GarmentBodyMeasurements& bodyMeasurements() const {
        return bodyMeasurements_;
    }
    uint32_t bodyRevision() const { return bodyRevision_; }

    // ── Showcase cinematic and guided walkthrough ───────────────────────
    void setShowcaseDuration(double seconds);
    double showcaseDuration() const { return showcaseDuration_; }
    bool showcasePlaying() const { return showcasePlaying_; }
    double showcaseTime() const { return showcaseTime_; }
    void startShowcase();
    void pauseShowcase();
    void restartShowcase();
    void advanceShowcase(float deltaSeconds);
    bool applyShowcaseStateAtTime(double timeSeconds,
                                  std::string* error = nullptr);
    const std::string& showcaseCurrentOutfitId() const {
        return showcaseCurrentOutfitId_;
    }
    std::vector<std::string> showcaseOutfitIds() const;
    bool showcaseOutfit(const std::string& outfitId, std::string* error = nullptr);

    static constexpr int kWalkthroughStepCount = 13;
    bool walkthroughActive() const { return walkthroughActive_; }
    int walkthroughStep() const { return walkthroughStep_; }
    bool walkthroughPaused() const { return walkthroughPaused_; }
    void setWalkthroughPaused(bool paused) { walkthroughPaused_ = paused; }
    bool startWalkthrough(std::string* error = nullptr);
    void exitWalkthrough();
    bool restartWalkthrough(std::string* error = nullptr);
    void setWalkthroughStep(int step);
    bool runWalkthroughStep(int step, std::string* error = nullptr);
    bool walkthroughNext(std::string* error = nullptr);
    bool walkthroughPrevious();
    static const char* walkthroughStepTitle(int step);
    static const char* walkthroughStepDescription(int step);

    // ── Status and diagnostics ──────────────────────────────────────────
    const std::string& statusMessage() const { return statusMessage_; }
    const std::string& lastError() const { return lastError_; }
    void clearMessage();
    uint32_t operationCount() const { return operationCount_; }
    const ClothesLabProfiler& profiler() const { return profiler_; }
    void resetProfiler() { profiler_.reset(); }

private:
    void invalidateFilterCache();
    void recordRecent(const std::string& garmentId);
    void setStatus(const std::string& message);
    void setError(const std::string& message);
    bool ensurePreview(const std::string& garmentId, std::string* error);
    bool synchronizePreview(std::string* error);
    bool targetUsesPreview(std::string* error);
    bool finishEdit(std::string* error);
    std::vector<std::string> selectedConsumedSlots() const;
    bool saveActiveOutfitsToConfiguredDirectory();

    GarmentCatalogue catalogue_;
    GarmentFabricLibrary fabricLibrary_;
    OutfitLibrary outfitLibrary_;
    OutfitRuntime runtime_;
    OutfitRuntime previewRuntime_;

    bool configured_ = false;
    std::string outfitDirectory_;
    std::string searchText_;
    int categoryFilter_ = -1;
    int subcategoryFilter_ = -1;
    int fitFilter_ = -1;
    std::string materialFilter_;
    bool favoritesOnly_ = false;
    bool recentOnly_ = false;
    std::set<std::string> favorites_;
    std::vector<std::string> recentGarmentIds_;
    mutable std::vector<const GarmentCatalogueEntry*> visibleEntries_;
    mutable bool filterCacheDirty_ = true;
    uint32_t catalogueRevision_ = 1u;
    uint32_t filterRevision_ = 0u;

    std::string selectedGarmentId_;
    std::string selectedInstanceId_;
    bool inspectingEquipped_ = false;
    bool previewActive_ = false;
    std::string previewGarmentId_;
    static constexpr const char* kPreviewInstanceId = "clothes.lab.preview";

    ClothesLabLayerMode layerMode_ = ClothesLabLayerMode::FullOutfit;
    ClothesLabDisplayMode displayMode_ = ClothesLabDisplayMode::Normal;
    ClothesLabCameraView cameraView_ = ClothesLabCameraView::ThreeQuarter;
    uint32_t cameraRequestSerial_ = 0u;
    float characterRotationDeg_ = 0.0f;
    GarmentDetailLod detailLod_ = GarmentDetailLod::Close;

    ClothesLabAnimationPreset animationPreset_ =
        ClothesLabAnimationPreset::Idle;
    bool animationPlaying_ = false;
    double animationTime_ = 0.0;

    GarmentBodyMeasurements bodyMeasurements_;
    uint64_t bodyHash_ = 0u;
    uint32_t bodyRevision_ = 0u;
    bool bodyInitialized_ = false;
    std::vector<DynamicSdfBodyGpu> renderBodies_;
    std::vector<glm::vec4> renderWords_;
    ClothesLabRenderStats renderStats_;
    bool renderReady_ = false;

    std::string statusMessage_;
    std::string lastError_;
    uint32_t operationCount_ = 0u;
    ClothesLabProfiler profiler_;

    double showcaseDuration_ = 4.0;
    bool showcasePlaying_ = false;
    double showcaseTime_ = 0.0;
    std::string showcaseAppliedPhase_;
    std::string showcaseCurrentOutfitId_;
    bool showcaseMaterialEditsApplied_ = false;

    bool walkthroughActive_ = false;
    int walkthroughStep_ = 0;
    bool walkthroughPaused_ = false;
};
