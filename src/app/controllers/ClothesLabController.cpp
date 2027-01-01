#include "src/app/controllers/ClothesLabController.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <set>

#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/world/characters/CharacterGait.hpp"

namespace {
struct ControllerProfileScope {
    ClothesLabProfiler* profiler = nullptr;
    ClothesLabProfileStage stage = ClothesLabProfileStage::CatalogueFilter;
    std::chrono::steady_clock::time_point start;
    ControllerProfileScope(ClothesLabProfiler* p, ClothesLabProfileStage s)
        : profiler(p), stage(s), start(std::chrono::steady_clock::now()) {}
    ~ControllerProfileScope() {
        if (!profiler || !profiler->enabled()) return;
        profiler->record(stage, std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count());
    }
};
}  // namespace



ClothesLabController::ClothesLabController()
    : runtime_(catalogue_, fabricLibrary_),
      previewRuntime_(catalogue_, fabricLibrary_) {
    bodyMeasurements_ = runtime_.body();
    bodyHash_ = bodyMeasurements_.contentHash();
    bodyInitialized_ = false;
}

bool ClothesLabController::configure(const std::string& defaultOutfitId,
                                     const std::string& outfitDirectory,
                                     std::string* error) {
    catalogue_ = GarmentCatalogue::createBuiltin();
    fabricLibrary_ = GarmentFabricLibrary::createBuiltin();
    outfitLibrary_ = OutfitLibrary::createBuiltin();
    // Merge persisted user outfits when a wardrobe directory exists. Files
    // saved by saveDirectory include built-ins plus custom edits, so replacing
    // by key preserves the latest saved versions and adds new IDs.
    if (!outfitDirectory.empty()) {
        OutfitLibrary stored;
        std::string directoryError;
        if (stored.loadDirectory(outfitDirectory, &directoryError) &&
            stored.size() > 0u) {
            for (const OutfitDefinition* def : stored.outfits()) {
                if (def) outfitLibrary_.add(*def, true, nullptr);
            }
        }
    }
    runtime_.clear();
    previewRuntime_.clear();
    configured_ = false;
    outfitDirectory_ = outfitDirectory;
    searchText_.clear();
    categoryFilter_ = -1;
    subcategoryFilter_ = -1;
    fitFilter_ = -1;
    materialFilter_.clear();
    favoritesOnly_ = false;
    recentOnly_ = false;
    favorites_.clear();
    recentGarmentIds_.clear();
    visibleEntries_.clear();
    filterCacheDirty_ = true;
    ++catalogueRevision_;
    ++filterRevision_;
    selectedGarmentId_.clear();
    selectedInstanceId_.clear();
    inspectingEquipped_ = false;
    previewActive_ = false;
    previewGarmentId_.clear();
    layerMode_ = ClothesLabLayerMode::FullOutfit;
    displayMode_ = ClothesLabDisplayMode::Normal;
    cameraView_ = ClothesLabCameraView::ThreeQuarter;
    ++cameraRequestSerial_;
    characterRotationDeg_ = 0.0f;
    detailLod_ = GarmentDetailLod::Close;
    animationPreset_ = ClothesLabAnimationPreset::Idle;
    animationPlaying_ = false;
    animationTime_ = 0.0;
    bodyMeasurements_ = runtime_.body();
    bodyHash_ = bodyMeasurements_.contentHash();
    bodyRevision_ = 0u;
    bodyInitialized_ = true;
    renderBodies_.clear();
    renderWords_.clear();
    renderStats_ = ClothesLabRenderStats{};
    renderReady_ = false;
    statusMessage_.clear();
    lastError_.clear();
    operationCount_ = 0u;
    showcaseDuration_ = 4.0;
    showcasePlaying_ = false;
    showcaseTime_ = 0.0;
    showcaseAppliedPhase_.clear();
    showcaseCurrentOutfitId_.clear();
    showcaseMaterialEditsApplied_ = false;
    walkthroughActive_ = false;
    walkthroughStep_ = 0;
    walkthroughPaused_ = false;
    configured_ = true;
    OutfitValidationReport report;
    if (!loadSavedOutfit(defaultOutfitId, true, error, &report)) {
        const std::string requestedError = error ? *error : std::string();
        if (outfitLibrary_.find("outfit.casual") &&
            defaultOutfitId != "outfit.casual") {
            std::string fallbackError;
            if (!loadSavedOutfit("outfit.casual", true, &fallbackError, &report))
                return false;
            setStatus("Loaded default Casual outfit (requested '" +
                      defaultOutfitId + "' unavailable: " + requestedError + ")");
            return true;
        }
        if (error && error->empty()) *error = requestedError;
        return false;
    }
    return true;
}

void ClothesLabController::reset() {
    std::string ignored;
    (void)configure("outfit.casual", outfitDirectory_, &ignored);
}

void ClothesLabController::invalidateFilterCache() {
    filterCacheDirty_ = true;
    ++filterRevision_;
}

void ClothesLabController::setSearchText(const std::string& text) {
    if (searchText_ == text) return;
    searchText_ = text;
    invalidateFilterCache();
}

void ClothesLabController::setCategoryFilter(int categoryOrMinusOne) {
    if (categoryOrMinusOne < -1 ||
        categoryOrMinusOne >= static_cast<int>(GarmentCategory::Count))
        categoryOrMinusOne = -1;
    if (categoryFilter_ == categoryOrMinusOne) return;
    categoryFilter_ = categoryOrMinusOne;
    if (categoryFilter_ < 0) subcategoryFilter_ = -1;
    invalidateFilterCache();
}

void ClothesLabController::setSubcategoryFilter(int subcategoryOrMinusOne) {
    if (subcategoryOrMinusOne < -1 ||
        subcategoryOrMinusOne >= static_cast<int>(GarmentSubcategory::Count))
        subcategoryOrMinusOne = -1;
    if (subcategoryFilter_ == subcategoryOrMinusOne) return;
    subcategoryFilter_ = subcategoryOrMinusOne;
    if (categoryFilter_ >= 0 && subcategoryFilter_ >= 0) {
        const GarmentCategory cat = garmentCategoryForSubcategory(
            static_cast<GarmentSubcategory>(subcategoryFilter_));
        if (static_cast<int>(cat) != categoryFilter_) categoryFilter_ = -1;
    }
    invalidateFilterCache();
}

void ClothesLabController::setFitFilter(int profileOrMinusOne) {
    if (profileOrMinusOne < -1 ||
        profileOrMinusOne >= static_cast<int>(GarmentFitProfile::Count))
        profileOrMinusOne = -1;
    if (fitFilter_ == profileOrMinusOne) return;
    fitFilter_ = profileOrMinusOne;
    invalidateFilterCache();
}

void ClothesLabController::setMaterialFilter(const std::string& profileId) {
    if (materialFilter_ == profileId) return;
    materialFilter_ = profileId;
    invalidateFilterCache();
}

void ClothesLabController::setFavoritesOnly(bool enabled) {
    if (favoritesOnly_ == enabled) return;
    favoritesOnly_ = enabled;
    if (enabled) recentOnly_ = false;
    invalidateFilterCache();
}

void ClothesLabController::setRecentOnly(bool enabled) {
    if (recentOnly_ == enabled) return;
    recentOnly_ = enabled;
    if (enabled) favoritesOnly_ = false;
    invalidateFilterCache();
}

void ClothesLabController::clearFilters() {
    searchText_.clear();
    categoryFilter_ = -1;
    subcategoryFilter_ = -1;
    fitFilter_ = -1;
    materialFilter_.clear();
    favoritesOnly_ = false;
    recentOnly_ = false;
    invalidateFilterCache();
}

void ClothesLabController::toggleFavorite(const std::string& garmentId) {
    if (!catalogue_.find(garmentId)) return;
    if (favorites_.erase(garmentId) == 0u) favorites_.insert(garmentId);
    invalidateFilterCache();
}

bool ClothesLabController::isFavorite(const std::string& garmentId) const {
    return favorites_.find(garmentId) != favorites_.end();
}

std::vector<std::string> ClothesLabController::materialFilterOptions() const {
    return fabricLibrary_.ids();
}

const std::vector<const GarmentCatalogueEntry*>&
ClothesLabController::visibleEntries() const {
    if (!filterCacheDirty_) return visibleEntries_;
    ControllerProfileScope profile(
        const_cast<ClothesLabProfiler*>(&profiler_),
        ClothesLabProfileStage::CatalogueFilter);
    GarmentCatalogueFilter filter;
    filter.searchText = searchText_;
    if (categoryFilter_ >= 0) {
        filter.filterCategory = true;
        filter.category = static_cast<GarmentCategory>(categoryFilter_);
    }
    if (subcategoryFilter_ >= 0) {
        filter.filterSubcategory = true;
        filter.subcategory =
            static_cast<GarmentSubcategory>(subcategoryFilter_);
    }
    if (fitFilter_ >= 0) {
        filter.filterFit = true;
        filter.fitProfile = static_cast<GarmentFitProfile>(fitFilter_);
    }
    if (!materialFilter_.empty()) {
        filter.filterMaterial = true;
        filter.materialProfile = materialFilter_;
    }
    filter.favoriteIds = favorites_;
    filter.favoritesOnly = favoritesOnly_;
    visibleEntries_ = catalogue_.query(filter);
    if (recentOnly_) {
        std::vector<const GarmentCatalogueEntry*> filtered;
        for (const std::string& id : recentGarmentIds_) {
            for (const GarmentCatalogueEntry* entry : visibleEntries_) {
                if (entry && entry->definition.id == id) {
                    filtered.push_back(entry);
                    break;
                }
            }
        }
        visibleEntries_ = std::move(filtered);
    }
    filterCacheDirty_ = false;
    return visibleEntries_;
}

void ClothesLabController::recordRecent(const std::string& garmentId) {
    if (garmentId.empty()) return;
    recentGarmentIds_.erase(
        std::remove(recentGarmentIds_.begin(), recentGarmentIds_.end(),
                    garmentId),
        recentGarmentIds_.end());
    recentGarmentIds_.insert(recentGarmentIds_.begin(), garmentId);
    if (recentGarmentIds_.size() > 8u) recentGarmentIds_.resize(8u);
    if (recentOnly_) invalidateFilterCache();
}

void ClothesLabController::setStatus(const std::string& message) {
    statusMessage_ = message;
    lastError_.clear();
}

void ClothesLabController::setError(const std::string& message) {
    lastError_ = message;
    statusMessage_ = message;
}

void ClothesLabController::clearMessage() {
    statusMessage_.clear();
    lastError_.clear();
}

void ClothesLabController::selectCatalogueEntry(const std::string& garmentId) {
    const GarmentCatalogueEntry* entry = catalogue_.find(garmentId);
    if (!entry) {
        selectedGarmentId_.clear();
        inspectingEquipped_ = false;
        setError("Unknown catalogue garment: " + garmentId);
        return;
    }
    // Selecting a catalogue entry changes the inspected/previewed garment but
    // keeps any previously selected equipped instance as the replacement/
    // inspection target. inspectingEquipped_ decides which object the
    // inspector edits.
    const bool changed = selectedGarmentId_ != garmentId || inspectingEquipped_;
    selectedGarmentId_ = garmentId;
    inspectingEquipped_ = false;
    if (previewActive_ && previewGarmentId_ != garmentId) clearPreview();
    if (changed) ++operationCount_;
}

void ClothesLabController::selectEquippedInstance(const std::string& instanceId) {
    const GarmentInstanceConfig* config = runtime_.instanceConfig(instanceId);
    if (!config) {
        setError("Garment instance not equipped: " + instanceId);
        return;
    }
    selectedInstanceId_ = instanceId;
    selectedGarmentId_ = config->garmentId;
    inspectingEquipped_ = true;
    recordRecent(config->garmentId);
    clearPreview();
    ++operationCount_;
}

const GarmentCatalogueEntry* ClothesLabController::selectedEntry() const {
    return selectedGarmentId_.empty()
        ? nullptr : catalogue_.find(selectedGarmentId_);
}

const GarmentDefinition* ClothesLabController::selectedDefinition() const {
    const GarmentCatalogueEntry* entry = selectedEntry();
    return entry ? &entry->definition : nullptr;
}

const GarmentInstanceConfig* ClothesLabController::selectedInstanceConfig()
    const {
    if (inspectingEquipped_ && !selectedInstanceId_.empty())
        return runtime_.instanceConfig(selectedInstanceId_);
    if (previewActive_ && previewGarmentId_ == selectedGarmentId_)
        return previewRuntime_.instanceConfig(kPreviewInstanceId);
    return nullptr;
}

GarmentDefinition ClothesLabController::selectedEffectiveDefinition() const {
    if (inspectingEquipped_ && !selectedInstanceId_.empty()) {
        std::string error;
        GarmentDefinition def = runtime_.effectiveDefinition(selectedInstanceId_,
                                                              &error);
        if (!error.empty()) def = {};
        if (!def.id.empty()) return def;
    }
    if (previewActive_ && previewRuntime_.instanceConfig(kPreviewInstanceId)) {
        std::string error;
        GarmentDefinition def =
            previewRuntime_.effectiveDefinition(kPreviewInstanceId, &error);
        if (!error.empty()) def = {};
        if (!def.id.empty()) return def;
    }
    const GarmentCatalogueEntry* entry = selectedEntry();
    return entry ? entry->definition : GarmentDefinition{};
}

bool ClothesLabController::ensurePreview(const std::string& garmentId,
                                         std::string* error) {
    ControllerProfileScope profile(&profiler_,
                                   ClothesLabProfileStage::PreviewGeneration);
    if (!configured_) {
        if (error) *error = "Clothes Lab is not configured";
        return false;
    }
    if (!catalogue_.find(garmentId)) {
        if (error) *error = "missing catalogue garment: " + garmentId;
        return false;
    }
    if (previewActive_ && previewGarmentId_ == garmentId &&
        previewRuntime_.instanceConfig(kPreviewInstanceId))
        return synchronizePreview(error);
    previewRuntime_.clear();
    previewRuntime_.setBody(bodyMeasurements_);
    if (!previewRuntime_.equip(garmentId, kPreviewInstanceId, nullptr, true,
                               error))
        return false;
    previewActive_ = true;
    previewGarmentId_ = garmentId;
    if (!previewRuntime_.fitAll(error)) {
        previewRuntime_.clear();
        previewActive_ = false;
        previewGarmentId_.clear();
        return false;
    }
    return true;
}

bool ClothesLabController::synchronizePreview(std::string* error) {
    if (!previewActive_) return true;
    previewRuntime_.setBody(bodyMeasurements_);
    if (!previewRuntime_.fitAll(error)) return false;
    return true;
}

bool ClothesLabController::previewGarment(const std::string& garmentId,
                                          std::string* error) {
    if (!ensurePreview(garmentId, error)) {
        setError(error ? *error : "preview failed");
        return false;
    }
    selectedGarmentId_ = garmentId;
    selectedInstanceId_.clear();
    recordRecent(garmentId);
    ++operationCount_;
    setStatus("Previewing " + garmentId + " (active outfit unchanged)");
    return true;
}

bool ClothesLabController::previewSelected(std::string* error) {
    if (selectedGarmentId_.empty()) {
        if (error) *error = "no garment selected";
        setError("Select a garment in the catalogue first");
        return false;
    }
    return previewGarment(selectedGarmentId_, error);
}

void ClothesLabController::clearPreview() {
    if (!previewActive_ && previewGarmentId_.empty()) return;
    previewRuntime_.clear();
    previewActive_ = false;
    previewGarmentId_.clear();
}

const GarmentInstanceConfig* ClothesLabController::previewInstanceConfig()
    const {
    if (!previewActive_) return nullptr;
    return previewRuntime_.instanceConfig(kPreviewInstanceId);
}

bool ClothesLabController::equipSelected(bool confirmRisk,
                                         std::string* error,
                                         OutfitValidationReport* report) {
    if (!configured_) {
        if (error) *error = "Clothes Lab is not configured";
        return false;
    }
    if (selectedGarmentId_.empty()) {
        if (error) *error = "no catalogue garment selected";
        setError("Select a garment to equip");
        return false;
    }
    GarmentInstanceConfig init;
    bool useInit = false;
    if (const GarmentInstanceConfig* preview =
            previewActive_ && previewGarmentId_ == selectedGarmentId_
                ? previewRuntime_.instanceConfig(kPreviewInstanceId)
                : nullptr) {
        init = *preview;
        init.instanceId.clear();
        useInit = true;
    }
    std::set<std::string> before;
    for (const GarmentInstanceConfig& config : runtime_.instances())
        before.insert(config.instanceId);
    std::string localError;
    OutfitValidationReport localReport;
    if (!runtime_.equip(selectedGarmentId_, "", useInit ? &init : nullptr,
                        confirmRisk, &localError, &localReport)) {
        if (error) *error = localError;
        if (report) *report = localReport;
        setError(localError);
        return false;
    }
    std::string newInstance;
    for (const GarmentInstanceConfig& config : runtime_.instances()) {
        if (before.find(config.instanceId) == before.end()) {
            newInstance = config.instanceId;
            break;
        }
    }
    if (!newInstance.empty()) selectedInstanceId_ = newInstance;
    inspectingEquipped_ = true;
    selectedGarmentId_ = useInit ? init.garmentId : selectedGarmentId_;
    if (!runtime_.fitAll(&localError)) {
        if (!newInstance.empty()) runtime_.remove(newInstance);
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    clearPreview();
    recordRecent(selectedGarmentId_);
    ++operationCount_;
    if (report) *report = localReport;
    setStatus("Equipped " + selectedGarmentId_ +
              (report && !report->issues.empty()
                   ? " with layering notes" : ""));
    return true;
}

bool ClothesLabController::replaceSelectedInstance(
    bool confirmRisk, std::string* error, OutfitValidationReport* report) {
    if (selectedInstanceId_.empty()) {
        if (error) *error = "no equipped garment selected";
        setError("Select an equipped garment to replace");
        return false;
    }
    if (selectedGarmentId_.empty()) {
        if (error) *error = "no replacement garment selected";
        return false;
    }
    std::string localError;
    OutfitValidationReport localReport;
    if (!runtime_.replace(selectedInstanceId_, selectedGarmentId_, confirmRisk,
                          &localError, &localReport)) {
        if (error) *error = localError;
        if (report) *report = localReport;
        setError(localError);
        return false;
    }
    if (!runtime_.fitAll(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    clearPreview();
    recordRecent(selectedGarmentId_);
    ++operationCount_;
    if (report) *report = localReport;
    setStatus("Replaced " + selectedInstanceId_ + " with " +
              selectedGarmentId_);
    return true;
}

bool ClothesLabController::removeSelectedInstance() {
    if (selectedInstanceId_.empty() || !runtime_.remove(selectedInstanceId_)) {
        setError("No equipped garment selected to remove");
        return false;
    }
    setStatus("Removed " + selectedInstanceId_);
    selectedInstanceId_.clear();
    inspectingEquipped_ = false;
    ++operationCount_;
    return true;
}

bool ClothesLabController::clearOutfit() {
    runtime_.clear();
    selectedInstanceId_.clear();
    inspectingEquipped_ = false;
    clearPreview();
    ++operationCount_;
    setStatus("Outfit cleared; character body revealed");
    return true;
}

bool ClothesLabController::toggleInstanceVisible(const std::string& instanceId) {
    const GarmentInstanceConfig* config = runtime_.instanceConfig(instanceId);
    if (!config) return false;
    if (!runtime_.setInstanceVisible(instanceId, !config->visible)) return false;
    ++operationCount_;
    setStatus((config->visible ? "Shown " : "Hidden ") + instanceId);
    return true;
}

bool ClothesLabController::isInstanceVisible(const std::string& instanceId)
    const {
    const GarmentInstanceConfig* config = runtime_.instanceConfig(instanceId);
    return config && config->enabled && config->visible;
}

bool ClothesLabController::isInstanceEffectivelyVisible(
    const std::string& instanceId) const {
    const GarmentInstanceConfig* config = runtime_.instanceConfig(instanceId);
    if (!config || !config->enabled || !config->visible) return false;
    const GarmentCatalogueEntry* entry = catalogue_.find(config->garmentId);
    if (!entry) return false;
    const GarmentLayerClass layer = entry->definition.layerClass;
    switch (layerMode_) {
        case ClothesLabLayerMode::FullOutfit:
            return true;
        case ClothesLabLayerMode::ShowOnlySelected:
            return instanceId == selectedInstanceId_;
        case ClothesLabLayerMode::HideInnerLayers:
            return layer != GarmentLayerClass::BaseInner &&
                   layer != GarmentLayerClass::InnerUpper &&
                   layer != GarmentLayerClass::Mid;
        case ClothesLabLayerMode::HideOuterLayers:
            return layer != GarmentLayerClass::Outer;
        case ClothesLabLayerMode::RevealBody:
            return false;
        case ClothesLabLayerMode::Count:
            break;
    }
    return true;
}

std::vector<std::string> ClothesLabController::visibleActiveInstanceIds() const {
    std::vector<std::string> out;
    for (const std::string& id : runtime_.layerOrder())
        if (isInstanceEffectivelyVisible(id)) out.push_back(id);
    return out;
}

OutfitValidationReport ClothesLabController::validateOutfit() {
    return runtime_.validate();
}

OutfitCompatibilityStatus ClothesLabController::selectedCompatibility(
    std::string* reason, std::string* region) const {
    if (selectedInstanceId_.empty() || !runtime_.instanceConfig(selectedInstanceId_)) {
        if (reason) *reason = "select an equipped garment";
        return OutfitCompatibilityStatus::Allowed;
    }
    OutfitValidationReport report = runtime_.checkCompatibility();
    OutfitCompatibilityStatus worst = OutfitCompatibilityStatus::Allowed;
    for (const OutfitValidationIssue& issue : report.issues) {
        if (issue.garmentA != selectedInstanceId_ &&
            issue.garmentB != selectedInstanceId_)
            continue;
        if (issue.error) {
            if (reason) *reason = issue.message;
            if (region) *region = issue.region;
            return OutfitCompatibilityStatus::Incompatible;
        }
        if (issue.status == OutfitCompatibilityStatus::RequiresConfirmation &&
            worst == OutfitCompatibilityStatus::Allowed) {
            worst = issue.status;
            if (reason) *reason = issue.message;
            if (region) *region = issue.region;
        } else if (issue.status ==
                       OutfitCompatibilityStatus::AllowedWithAdjustment &&
                   worst == OutfitCompatibilityStatus::Allowed) {
            worst = issue.status;
            if (reason) *reason = issue.message;
            if (region) *region = issue.region;
        }
    }
    return worst;
}

std::vector<int> ClothesLabController::supportedFitProfilesSelected() const {
    std::vector<int> out;
    const GarmentDefinition def = selectedEffectiveDefinition();
    for (GarmentFitProfile profile : def.supportedFitProfiles)
        out.push_back(static_cast<int>(profile));
    return out;
}

GarmentFitProfile ClothesLabController::activeFitProfile() const {
    const GarmentDefinition def = selectedEffectiveDefinition();
    if (const GarmentInstanceConfig* config = selectedInstanceConfig()) {
        if (config->fitProfileExplicit) return config->fitProfile;
    }
    return def.defaultFitProfile;
}

const GarmentFitParameters* ClothesLabController::selectedEffectiveFit() const {
    if (inspectingEquipped_ && !selectedInstanceId_.empty())
        return runtime_.effectiveFit(selectedInstanceId_);
    if (previewActive_)
        return previewRuntime_.effectiveFit(kPreviewInstanceId);
    return nullptr;
}

bool ClothesLabController::targetUsesPreview(std::string* error) {
    if (inspectingEquipped_ && !selectedInstanceId_.empty() &&
        runtime_.instanceConfig(selectedInstanceId_))
        return false;
    if (selectedGarmentId_.empty()) {
        if (error) *error = "no garment selected";
        return false;
    }
    if (!ensurePreview(selectedGarmentId_, error)) return false;
    return true;
}

bool ClothesLabController::finishEdit(std::string* error) {
    std::string localError;
    if (!previewActive_ || inspectingEquipped_) {
        if (!runtime_.fitAll(&localError)) {
            if (error) *error = localError;
            setError(localError);
            return false;
        }
    }
    if (previewActive_) {
        if (!previewRuntime_.fitAll(&localError)) {
            if (error) *error = localError;
            setError(localError);
            return false;
        }
    }
    renderReady_ = false;
    ++operationCount_;
    return true;
}

bool ClothesLabController::setSelectedFitProfile(GarmentFitProfile profile,
                                                 std::string* error) {
    if (!configured_) {
        if (error) *error = "Clothes Lab is not configured";
        return false;
    }
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        bool ok = preview
            ? previewRuntime_.setFitProfile(kPreviewInstanceId, profile,
                                            &localError)
            : runtime_.setFitProfile(selectedInstanceId_, profile, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus(std::string("Fit set to ") +
                      garmentFitProfileDisplayName(profile));
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedFitOverride(const std::string& key,
                                                  float value,
                                                  std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setFitOverride(kPreviewInstanceId, key, value,
                                             &localError)
            : runtime_.setFitOverride(selectedInstanceId_, key, value,
                                      &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Updated " + key);
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::resetSelectedFit(std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.resetFit(kPreviewInstanceId, &localError)
            : runtime_.resetFit(selectedInstanceId_, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Reset fit");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

namespace {

struct ParameterSpec {
    const char* parameter;
    const char* label;
    const char* unit;
    float defaultValue;
    float minValue;
    float maxValue;
};

void appendGeometrySpecs(const GarmentComponent& component,
                         std::vector<ClothesLabGeometryControl>& out,
                         const GarmentInstanceConfig* config) {
    auto add = [&](const char* parameter, const char* label, const char* unit,
                   float defValue, float minValue, float maxValue) {
        ClothesLabGeometryControl control;
        control.componentId = component.id;
        control.parameter = parameter;
        control.label = label;
        control.unit = unit;
        control.defaultValue = defValue;
        control.minValue = minValue;
        control.maxValue = maxValue;
        control.value = component.parameter(parameter, defValue);
        if (config) {
            const auto it = config->geometryOverrides.find(
                component.id + "/" + parameter);
            if (it != config->geometryOverrides.end()) {
                control.value = it->second;
                control.overridden = true;
            }
        }
        out.push_back(std::move(control));
    };
    switch (component.type) {
        case GarmentComponentType::TorsoShell:
            add("length", "Garment Length", "m", 0.58f, 0.15f, 0.95f);
            if (component.parameter("lowerBody", 0.0f) > 0.5f) {
                add("widthScale", "Pelvis Width", "x", 1.0f, 0.7f, 1.4f);
                add("depthScale", "Pelvis Depth", "x", 1.0f, 0.7f, 1.4f);
            } else {
                add("widthScale", "Torso Width", "x", 1.0f, 0.7f, 1.4f);
                add("depthScale", "Torso Depth", "x", 1.0f, 0.7f, 1.4f);
            }
            break;
        case GarmentComponentType::Sleeve:
            add("length", "Sleeve Length", "m", 0.5f, 0.05f, 0.68f);
            add("widthScale", "Sleeve Width", "x", 1.0f, 0.7f, 1.6f);
            break;
        case GarmentComponentType::Leg:
            add("length", "Leg Length", "m", 0.84f, 0.18f, 1.0f);
            add("widthScale", "Leg Width", "x", 1.0f, 0.7f, 1.5f);
            add("hemScale", "Leg Opening", "x", 1.0f, 0.5f, 1.5f);
            break;
        case GarmentComponentType::NeckOpening:
            add("width", "Neckline Width", "m", 0.112f, 0.06f, 0.24f);
            add("depth", "Neckline Depth", "m", 0.104f, 0.06f, 0.22f);
            add("frontDrop", "Front Neckline Drop", "m", 0.0f, 0.0f, 0.16f);
            add("backDrop", "Back Neckline Drop", "m", 0.0f, 0.0f, 0.16f);
            break;
        case GarmentComponentType::Collar:
            add("height", "Collar Height", "m", 0.04f, 0.01f, 0.12f);
            add("radialThickness", "Collar Thickness", "m", 0.009f, 0.003f,
                0.03f);
            add("style", "Collar Style", "n", 0.0f, 0.0f, 7.0f);
            add("openingWidth", "Collar Opening", "m", 0.0f, 0.0f, 0.12f);
            add("lapelWidth", "Lapel Width", "m", 0.05f, 0.03f, 0.12f);
            add("lapelLength", "Lapel Length", "m", 0.14f, 0.05f, 0.26f);
            break;
        case GarmentComponentType::Cuff:
            add("height", "Cuff Height", "m", 0.03f, 0.01f, 0.10f);
            add("radialThickness", "Cuff Thickness", "m", 0.008f, 0.003f,
                0.03f);
            add("style", "Cuff Style", "n", 0.0f, 0.0f, 4.0f);
            add("foldDepth", "Fold Depth", "m", 0.008f, 0.002f, 0.03f);
            add("buttonCount", "Cuff Buttons", "n", 1.0f, 0.0f, 2.0f);
            break;
        case GarmentComponentType::Waistband:
        case GarmentComponentType::Hem:
        case GarmentComponentType::BeltBand:
            add("height", "Band Height", "m", 0.04f, 0.01f, 0.12f);
            add("radialThickness", "Band Thickness", "m", 0.007f, 0.003f,
                0.03f);
            add("style", "Band Style", "n", 0.0f, 0.0f, 4.0f);
            add("foldDepth", "Fold Depth", "m", 0.008f, 0.002f, 0.03f);
            add("ribbingScale", "Ribbing Scale", "x", 1.0f, 0.6f, 2.0f);
            break;
        case GarmentComponentType::Hood:
            add("volumeScale", "Hood Volume", "x", 1.0f, 0.6f, 1.6f);
            break;
        case GarmentComponentType::ShoeSole:
            add("soleHeight", "Sole Height", "m", 0.03f, 0.012f, 0.08f);
            add("heelHeight", "Heel Lift", "m", 0.0f, 0.0f, 0.08f);
            break;
        case GarmentComponentType::ShoeUpper:
            add("heightScale", "Upper Height", "x", 1.0f, 0.6f, 1.8f);
            add("toeScale", "Toe Box Scale", "x", 1.0f, 0.7f, 1.4f);
            break;
        case GarmentComponentType::ShoeShaft:
            add("height", "Boot Shaft Height", "m", 0.18f, 0.05f, 0.36f);
            break;
        case GarmentComponentType::BeltBuckle:
            add("width", "Buckle Width", "m", 0.052f, 0.02f, 0.10f);
            add("height", "Buckle Height", "m", 0.04f, 0.02f, 0.08f);
            break;
        case GarmentComponentType::HatCrown:
            add("height", "Crown Height", "m", 0.105f, 0.05f, 0.22f);
            add("width", "Crown Width", "m", 0.205f, 0.16f, 0.26f);
            break;
        case GarmentComponentType::HatBrim:
            add("width", "Brim Width", "m", 0.40f, 0.12f, 0.55f);
            add("depth", "Brim Depth", "m", 0.40f, 0.12f, 0.55f);
            break;
        case GarmentComponentType::GloveHand:
            add("length", "Glove Length", "m", 0.185f, 0.12f, 0.26f);
            add("width", "Glove Width", "m", 0.086f, 0.06f, 0.13f);
            break;
        case GarmentComponentType::ScarfLoop:
            add("loopWidth", "Scarf Loop Width", "m", 0.07f, 0.04f, 0.14f);
            add("tailLength", "Scarf Tail Length", "m", 0.22f, 0.0f, 0.55f);
            add("thickness", "Scarf Thickness", "m", 0.014f, 0.006f, 0.04f);
            add("fringe", "Fringe Hem", "n", 0.0f, 0.0f, 1.0f);
            add("fringeCount", "Fringe Tassels", "n", 3.0f, 1.0f, 4.0f);
            add("fringeLength", "Fringe Length", "m", 0.035f, 0.01f, 0.08f);
            break;
        case GarmentComponentType::ButtonRow:
            add("spacing", "Button Spacing", "m", 0.085f, 0.025f, 0.16f);
            add("radius", "Button Radius", "m", 0.0085f, 0.003f, 0.02f);
            add("rows", "Button Rows", "n", 1.0f, 1.0f, 2.0f);
            add("style", "Button Style", "n", 0.0f, 0.0f, 2.0f);
            add("buttonholes", "Buttonholes", "n", 0.0f, 0.0f, 1.0f);
            add("count", "Button Count", "n", 0.0f, 0.0f, 10.0f);
            break;
        case GarmentComponentType::PocketPatch:
            add("width", "Pocket Width", "m", 0.125f, 0.04f, 0.36f);
            add("height", "Pocket Height", "m", 0.13f, 0.04f, 0.34f);
            add("depth", "Pocket Depth", "m", 0.016f, 0.006f, 0.06f);
            add("offsetX", "Pocket X Offset", "m", 0.0f, -0.16f, 0.16f);
            add("offsetY", "Pocket Y Offset", "m", 0.12f, 0.0f, 0.45f);
            add("style", "Pocket Type", "n", 0.0f, 0.0f, 5.0f);
            add("cornerRadius", "Corner Radius", "x", 0.12f, 0.02f, 0.4f);
            add("flapHeight", "Flap Height", "m", 0.0f, 0.0f, 0.07f);
            add("flapButton", "Flap Button", "n", 0.0f, 0.0f, 1.0f);
            add("openingWidth", "Opening Width", "m", 0.10f, 0.04f, 0.26f);
            add("angleDeg", "Welt Angle", "deg", 0.0f, -30.0f, 30.0f);
            break;
        case GarmentComponentType::Zipper:
            add("width", "Zipper Width", "m", 0.014f, 0.006f, 0.035f);
            add("length", "Zipper Length", "m", 0.30f, 0.05f, 0.55f);
            add("style", "Zipper Style", "n", 0.0f, 0.0f, 2.0f);
            add("teeth", "Tooth Detail", "n", 0.0f, 0.0f, 1.0f);
            add("openness", "Openness", "x", 0.0f, 0.0f, 1.0f);
            add("offsetX", "Zipper X Offset", "m", 0.0f, -0.16f, 0.16f);
            add("startOffset", "Top Offset", "m", 0.025f, 0.0f, 0.20f);
            break;
        case GarmentComponentType::Seam:
            add("path", "Seam Path", "n", 0.0f, 0.0f, 8.0f);
            add("style", "Seam / Stitch", "n", 0.0f, 0.0f, 1.0f);
            add("width", "Seam Width", "m", 0.004f, 0.0015f, 0.02f);
            add("depth", "Seam Depth", "m", 0.0025f, 0.001f, 0.012f);
            add("stitchLength", "Stitch Length", "m", 0.008f, 0.002f, 0.035f);
            add("dashes", "Stitch Count", "n", 6.0f, 2.0f, 12.0f);
            add("startOffset", "Path Start Offset", "m", 0.0f, -0.12f, 0.12f);
            add("endOffset", "Path End Offset", "m", 0.0f, -0.12f, 0.12f);
            break;
        case GarmentComponentType::Panel:
            add("style", "Panel Type", "n", 0.0f, 0.0f, 8.0f);
            add("width", "Panel Width", "m", 0.16f, 0.025f, 0.38f);
            add("height", "Panel Height", "m", 0.14f, 0.025f, 0.42f);
            add("thickness", "Panel Thickness", "m", 0.006f, 0.002f, 0.025f);
            add("offsetX", "Panel X Offset", "m", 0.0f, -0.18f, 0.18f);
            add("offsetY", "Panel Y Offset", "m", 0.06f, 0.0f, 0.42f);
            add("cornerRadius", "Corner Radius", "x", 0.14f, 0.02f, 0.5f);
            add("curve", "Curvature", "x", 0.08f, 0.0f, 0.25f);
            break;
        case GarmentComponentType::Fold:
        case GarmentComponentType::Pleat: {
            const bool pleat = component.type == GarmentComponentType::Pleat;
            add("count", pleat ? "Pleat Count" : "Fold Count", "n", 2.0f,
                1.0f, pleat ? 6.0f : 5.0f);
            add("depth", "Fold Depth", "m", 0.010f, 0.002f, 0.030f);
            add("width", "Fold Width", "m", 0.018f, 0.006f, 0.062f);
            add("length", "Fold Length", "m", 0.24f, 0.04f, 0.55f);
            add("spacing", "Fold Spacing", "m", 0.055f, 0.015f, 0.14f);
            add("offsetY", "Fold Y Offset", "m", 0.0f, 0.0f, 0.40f);
            add("orientationDeg", "Orientation", "deg", 0.0f, -90.0f, 90.0f);
            break;
        }
        case GarmentComponentType::Drawstring:
            add("length", "Drawstring Length", "m", 0.20f, 0.05f, 0.36f);
            add("thickness", "Drawstring Thickness", "m", 0.004f, 0.0015f, 0.010f);
            add("separation", "Cord Separation", "m", 0.070f, 0.02f, 0.14f);
            add("agletLength", "Aglet Length", "m", 0.024f, 0.006f, 0.05f);
            add("eyelets", "Eyelets", "n", 0.0f, 0.0f, 1.0f);
            break;
        case GarmentComponentType::BeltLoop:
            add("count", "Belt Loop Count", "n", 5.0f, 3.0f, 7.0f);
            add("width", "Belt Loop Width", "m", 0.013f, 0.006f, 0.026f);
            add("height", "Belt Loop Height", "m", 0.046f, 0.025f, 0.080f);
            add("thickness", "Belt Loop Thickness", "m", 0.004f, 0.0015f, 0.009f);
            break;
        case GarmentComponentType::Lapel:
            add("style", "Lapel Style", "n", 0.0f, 0.0f, 2.0f);
            add("height", "Lapel Height", "m", 0.16f, 0.06f, 0.30f);
            add("width", "Lapel Width", "m", 0.060f, 0.03f, 0.14f);
            add("spread", "Lapel Spread", "deg", 18.0f, 0.0f, 45.0f);
            add("thickness", "Lapel Thickness", "m", 0.006f, 0.002f, 0.02f);
            add("buttons", "Lapel Buttonhole", "n", 0.0f, 0.0f, 1.0f);
            break;
        case GarmentComponentType::ShoeTongue:
            add("width", "Tongue Width", "m", 0.06f, 0.03f, 0.11f);
            add("length", "Tongue Length", "m", 0.09f, 0.04f, 0.17f);
            add("thickness", "Tongue Thickness", "m", 0.006f, 0.002f, 0.02f);
            add("offsetY", "Tongue Offset", "m", 0.0f, -0.03f, 0.05f);
            break;
        case GarmentComponentType::ShoeLace:
            add("laceCount", "Lace Rows", "n", 4.0f, 2.0f, 6.0f);
            add("width", "Lace Span", "m", 0.06f, 0.03f, 0.11f);
            add("thickness", "Lace Thickness", "m", 0.0026f, 0.0012f, 0.008f);
            add("spacing", "Lace Spacing", "m", 0.014f, 0.006f, 0.03f);
            add("offsetY", "Lace Offset", "m", 0.0f, -0.03f, 0.05f);
            break;
        case GarmentComponentType::ShoeToeCap:
            add("widthScale", "Toe Cap Width", "x", 0.92f, 0.5f, 1.2f);
            add("heightScale", "Toe Cap Height", "x", 0.62f, 0.25f, 1.2f);
            add("lengthScale", "Toe Cap Length", "x", 0.27f, 0.10f, 0.5f);
            break;
        case GarmentComponentType::ShoeHeel:
            add("height", "Heel Height", "m", 0.018f, 0.005f, 0.06f);
            add("widthScale", "Heel Width", "x", 0.68f, 0.4f, 1.0f);
            add("lengthScale", "Heel Length", "x", 0.24f, 0.12f, 0.45f);
            break;
        case GarmentComponentType::ShoePanel:
            add("width", "Panel Width", "m", 0.032f, 0.02f, 0.065f);
            add("height", "Panel Height", "m", 0.056f, 0.02f, 0.12f);
            add("thickness", "Panel Thickness", "m", 0.004f, 0.0015f, 0.015f);
            add("offsetY", "Panel Y Offset", "m", 0.0f, -0.05f, 0.08f);
            add("offsetZ", "Panel Z Offset", "m", 0.02f, -0.08f, 0.10f);
            add("face", "Panel Side", "n", 0.0f, 0.0f, 1.0f);
            break;
        case GarmentComponentType::FrontOpening:
        case GarmentComponentType::Count:
            break;
    }
}

}  // namespace

std::vector<ClothesLabGeometryControl>
ClothesLabController::selectedGeometryControls() const {
    std::vector<ClothesLabGeometryControl> out;
    const GarmentDefinition def = selectedEffectiveDefinition();
    if (def.id.empty()) return out;
    const GarmentInstanceConfig* config = selectedInstanceConfig();
    for (const GarmentComponent& component : def.components) {
        if (!component.enabled) continue;
        appendGeometrySpecs(component, out, config);
    }
    return out;
}

bool ClothesLabController::setSelectedGeometryOverride(
    const std::string& componentId, const std::string& parameter, float value,
    std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setGeometryOverride(kPreviewInstanceId,
                                                  componentId, parameter,
                                                  value, &localError)
            : runtime_.setGeometryOverride(selectedInstanceId_, componentId,
                                           parameter, value, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Updated " + componentId + " " + parameter);
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::clearSelectedGeometryOverride(
    const std::string& componentId, const std::string& parameter,
    std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.clearGeometryOverride(kPreviewInstanceId,
                                                    componentId, parameter,
                                                    &localError)
            : runtime_.clearGeometryOverride(selectedInstanceId_, componentId,
                                             parameter, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Restored " + parameter + " default");
            return true;
        }
        if (!ok && localError.empty()) return false;
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::resetSelectedGeometry(std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.clearGeometryOverrides(kPreviewInstanceId,
                                                     &localError)
            : runtime_.clearGeometryOverrides(selectedInstanceId_, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Reset garment geometry");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

const GarmentMaterialSet* ClothesLabController::selectedMaterials() const {
    if (inspectingEquipped_ && !selectedInstanceId_.empty())
        return runtime_.materials(selectedInstanceId_);
    if (previewActive_)
        return previewRuntime_.materials(kPreviewInstanceId);
    return nullptr;
}

bool ClothesLabController::setSelectedMaterialProfile(
    const std::string& slot, const std::string& profileId, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialProfile(kPreviewInstanceId, slot,
                                                 profileId, &localError)
            : runtime_.setMaterialProfile(selectedInstanceId_, slot, profileId,
                                          &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Fabric set to " + profileId);
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialColor(const std::string& slot,
                                                    const glm::vec3& color,
                                                    std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialColor(kPreviewInstanceId, slot, color,
                                               &localError)
            : runtime_.setMaterialColor(selectedInstanceId_, slot, color,
                                        &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Colour updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialRoughness(
    const std::string& slot, float value, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialRoughness(kPreviewInstanceId, slot,
                                                   value, &localError)
            : runtime_.setMaterialRoughness(selectedInstanceId_, slot, value,
                                            &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Roughness updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialSurfaceDetail(
    const std::string& slot, float value, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialSurfaceDetail(kPreviewInstanceId, slot,
                                                       value, &localError)
            : runtime_.setMaterialSurfaceDetail(selectedInstanceId_, slot,
                                                value, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Surface detail updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialTextileScale(
    const std::string& slot, float value, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialTextileScale(kPreviewInstanceId, slot,
                                                      value, &localError)
            : runtime_.setMaterialTextileScale(selectedInstanceId_, slot, value,
                                               &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Textile scale updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialBumpStrength(
    const std::string& slot, float value, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialBumpStrength(kPreviewInstanceId, slot,
                                                      value, &localError)
            : runtime_.setMaterialBumpStrength(selectedInstanceId_, slot, value,
                                               &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Bump strength updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialNormalStrength(
    const std::string& slot, float value, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialNormalStrength(kPreviewInstanceId,
                                                        slot, value,
                                                        &localError)
            : runtime_.setMaterialNormalStrength(selectedInstanceId_, slot,
                                                 value, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Normal detail updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialPattern(
    const std::string& slot, GarmentFabricPattern pattern,
    std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialPattern(kPreviewInstanceId, slot,
                                                 pattern, &localError)
            : runtime_.setMaterialPattern(selectedInstanceId_, slot, pattern,
                                          &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Pattern updated");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::setSelectedMaterialWearEnabled(
    const std::string& slot, bool enabled, std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.setMaterialWearEnabled(kPreviewInstanceId, slot,
                                                     enabled, &localError)
            : runtime_.setMaterialWearEnabled(selectedInstanceId_, slot, enabled,
                                              &localError);
        if (ok && finishEdit(&localError)) {
            setStatus(enabled ? "Wear enabled" : "Wear disabled");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::resetSelectedAppearance(std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.resetAppearance(kPreviewInstanceId, &localError)
            : runtime_.resetAppearance(selectedInstanceId_, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Reset garment appearance");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

bool ClothesLabController::resetSelectedGarmentDefaults(std::string* error) {
    std::string localError;
    const bool preview = targetUsesPreview(&localError);
    if (localError.empty()) {
        const bool ok = preview
            ? previewRuntime_.resetGarmentDefaults(kPreviewInstanceId,
                                                   &localError)
            : runtime_.resetGarmentDefaults(selectedInstanceId_, &localError);
        if (ok && finishEdit(&localError)) {
            setStatus("Reset selected garment to defaults");
            return true;
        }
    }
    if (error) *error = localError;
    setError(localError);
    return false;
}

const std::vector<glm::vec3>& ClothesLabController::colorSwatches() {
    static const std::vector<glm::vec3> kSwatches = {
        {0.82f, 0.79f, 0.72f}, {0.10f, 0.12f, 0.17f}, {0.18f, 0.28f, 0.46f},
        {0.56f, 0.16f, 0.15f}, {0.22f, 0.38f, 0.25f}, {0.52f, 0.38f, 0.22f},
        {0.58f, 0.56f, 0.53f}, {0.78f, 0.62f, 0.20f}};
    return kSwatches;
}

bool ClothesLabController::saveActiveOutfitsToConfiguredDirectory() {
    if (outfitDirectory_.empty()) return true;
    std::string error;
    if (!outfitLibrary_.saveDirectory(outfitDirectory_, &error)) {
        lastError_ = error;
        statusMessage_ = error;
        return false;
    }
    return true;
}

bool ClothesLabController::saveCurrentOutfit(const std::string& id,
                                             const std::string& name,
                                             const std::string& description,
                                             bool overwrite,
                                             std::string* error) {
    ControllerProfileScope profile(
        &profiler_, ClothesLabProfileStage::OutfitSerialization);
    if (id.empty()) {
        if (error) *error = "outfit id must not be empty";
        return false;
    }
    OutfitDefinition outfit = runtime_.toOutfitDefinition(id, name, description);
    outfit.sanitize();
    std::string localError;
    if (!outfit.validate(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (!outfitLibrary_.add(outfit, overwrite, &localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (!outfitDirectory_.empty()) {
        if (!saveActiveOutfitsToConfiguredDirectory()) {
            if (error) *error = lastError_;
            return false;
        }
    }
    ++operationCount_;
    setStatus("Saved outfit '" + name + "' (" + id + ")");
    return true;
}

bool ClothesLabController::loadSavedOutfit(const std::string& id,
                                           bool confirmRisk,
                                           std::string* error,
                                           OutfitValidationReport* report) {
    ControllerProfileScope profile(
        &profiler_, ClothesLabProfileStage::OutfitSerialization);
    const OutfitDefinition* outfit = outfitLibrary_.find(id);
    if (!outfit) {
        if (error) *error = "outfit not found: " + id;
        setError("Outfit not found: " + id);
        return false;
    }
    std::string localError;
    OutfitValidationReport localReport;
    // Preserve the active outfit if load fails: loadOutfit stages internally.
    if (!runtime_.loadOutfit(*outfit, confirmRisk, &localError, &localReport)) {
        if (error) *error = localError;
        if (report) *report = localReport;
        setError(localError);
        return false;
    }
    clearPreview();
    selectedInstanceId_.clear();
    inspectingEquipped_ = false;
    if (!outfit->instances.empty())
        selectedGarmentId_ = outfit->instances.front().garmentId;
    if (!runtime_.fitAll(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    ++operationCount_;
    if (report) *report = localReport;
    setStatus("Loaded outfit '" + outfit->name + "'");
    return true;
}

bool ClothesLabController::duplicateOutfit(const std::string& sourceId,
                                           const std::string& newId,
                                           const std::string& newName,
                                           std::string* error) {
    std::string localError;
    if (!outfitLibrary_.duplicate(sourceId, newId, newName, &localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (!saveActiveOutfitsToConfiguredDirectory()) {
        if (error) *error = lastError_;
        return false;
    }
    ++operationCount_;
    setStatus("Duplicated outfit to " + newId);
    return true;
}

bool ClothesLabController::renameOutfit(const std::string& id,
                                        const std::string& newName,
                                        std::string* error) {
    std::string localError;
    if (!outfitLibrary_.rename(id, newName, &localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (!saveActiveOutfitsToConfiguredDirectory()) {
        if (error) *error = lastError_;
        return false;
    }
    ++operationCount_;
    setStatus("Renamed outfit to '" + newName + "'");
    return true;
}

bool ClothesLabController::deleteOutfit(const std::string& id) {
    if (!outfitLibrary_.remove(id)) {
        setError("Outfit not found: " + id);
        return false;
    }
    if (!saveActiveOutfitsToConfiguredDirectory()) return false;
    ++operationCount_;
    setStatus("Deleted outfit " + id);
    return true;
}

void ClothesLabController::resetOutfitLibraryDefaults() {
    outfitLibrary_.resetDefaults();
    ++operationCount_;
    setStatus("Restored built-in outfits");
}

bool ClothesLabController::saveOutfitsToDirectory(const std::string& directory,
                                                  std::string* error) {
    std::string localError;
    if (!outfitLibrary_.saveDirectory(directory, &localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    ++operationCount_;
    setStatus("Saved outfits to " + directory);
    return true;
}

bool ClothesLabController::loadOutfitsFromDirectory(
    const std::string& directory, std::string* error) {
    OutfitLibrary loaded;
    std::string localError;
    if (!loaded.loadDirectory(directory, &localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    outfitLibrary_ = std::move(loaded);
    if (outfitDirectory_.empty()) outfitDirectory_ = directory;
    ++operationCount_;
    setStatus("Loaded outfits from " + directory);
    return true;
}

void ClothesLabController::setLayerMode(ClothesLabLayerMode mode) {
    if (layerMode_ == mode) return;
    layerMode_ = mode;
    renderReady_ = false;
    ++operationCount_;
    setStatus(std::string("Layer mode: ") +
              clothesLabLayerModeDisplayName(mode));
}

void ClothesLabController::setDisplayMode(ClothesLabDisplayMode mode) {
    if (displayMode_ == mode) return;
    displayMode_ = mode;
    renderReady_ = false;
    ++operationCount_;
    setStatus(std::string("View: ") +
              clothesLabDisplayModeDisplayName(mode));
}

void ClothesLabController::requestCameraView(ClothesLabCameraView view) {
    cameraView_ = view;
    ++cameraRequestSerial_;
    ++operationCount_;
    setStatus(std::string("Camera: ") +
              clothesLabCameraViewDisplayName(view));
}

bool ClothesLabController::setDetailLod(GarmentDetailLod lod,
                                        std::string* error) {
    std::string localError;
    if (!runtime_.setDetailLod(lod, &localError) ||
        !previewRuntime_.setDetailLod(lod, &localError)) {
        if (error) *error = localError.empty()
            ? "invalid garment detail LOD" : localError;
        setError(error ? *error : "invalid garment detail LOD");
        return false;
    }
    detailLod_ = lod;
    if (!runtime_.fitAll(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (previewActive_ && !previewRuntime_.fitAll(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    renderReady_ = false;
    ++operationCount_;
    setStatus(std::string("Detail LOD: ") +
              garmentDetailLodDisplayName(lod));
    return true;
}

GarmentDetailLod ClothesLabController::suggestedDetailLodForCamera(
    float distanceMeters, float viewportHeightPixels) {
    return garmentDetailLodForDistance(distanceMeters, 1.75f,
                                       viewportHeightPixels, 42.0f);
}

void ClothesLabController::setCharacterRotationDeg(float degrees) {
    if (!std::isfinite(degrees)) return;
    while (degrees <= -180.0f) degrees += 360.0f;
    while (degrees > 180.0f) degrees -= 360.0f;
    characterRotationDeg_ = degrees;
    renderReady_ = false;
}

void ClothesLabController::setAnimationPreset(
    ClothesLabAnimationPreset preset) {
    if (preset == ClothesLabAnimationPreset::Count) return;
    animationPreset_ = preset;
    animationTime_ = 0.0;
    ++operationCount_;
    setStatus(std::string("Pose: ") +
              clothesLabAnimationPresetDisplayName(preset));
}

void ClothesLabController::setAnimationPlaying(bool playing) {
    animationPlaying_ = playing;
    if (playing && animationPreset_ == ClothesLabAnimationPreset::Idle)
        animationPreset_ = ClothesLabAnimationPreset::Walking;
    ++operationCount_;
}

void ClothesLabController::resetAnimation() {
    animationTime_ = 0.0;
    animationPlaying_ = false;
    ++operationCount_;
}

void ClothesLabController::seekAnimation(double timeSeconds) {
    if (!std::isfinite(timeSeconds)) return;
    animationTime_ = std::max(0.0, timeSeconds);
}

void ClothesLabController::advanceAnimation(float deltaSeconds) {
    if (!animationPlaying_ || !std::isfinite(deltaSeconds) ||
        deltaSeconds <= 0.0f)
        return;
    animationTime_ += static_cast<double>(deltaSeconds);
    if (animationTime_ > 3600.0) animationTime_ = std::fmod(animationTime_, 4.0);
}

void ClothesLabController::computePreviewPose(const CharacterSkeleton& skeleton,
                                              const SkeletonPose& basePose,
                                              double timeSeconds,
                                              SkeletonPose& outPose) const {
    (void)basePose;
    SkeletonPose pose;
    switch (animationPreset_) {
        case ClothesLabAnimationPreset::Idle:
            PosePresetCatalogue::apply(PosePreset::Neutral, pose, nullptr,
                                       nullptr, nullptr);
            break;
        case ClothesLabAnimationPreset::Walking: {
            CharacterGaitParameters gait;
            gait.startZ = 0.0f;
            if (!CharacterGait::evaluate(skeleton, gait,
                                         static_cast<float>(timeSeconds), pose))
                PosePresetCatalogue::apply(PosePreset::Neutral, pose, nullptr,
                                           nullptr, nullptr);
            pose.rootPosition.z = 0.0f;
            break;
        }
        case ClothesLabAnimationPreset::ArmsRaised:
            PosePresetCatalogue::apply(PosePreset::ArmsRaised, pose, nullptr,
                                       nullptr, nullptr);
            break;
        case ClothesLabAnimationPreset::ArmsExtended:
            PosePresetCatalogue::apply(PosePreset::ArmsExtended, pose, nullptr,
                                       nullptr, nullptr);
            break;
        case ClothesLabAnimationPreset::ElbowBend:
            PosePresetCatalogue::apply(PosePreset::ElbowFlexion, pose, nullptr,
                                       nullptr, nullptr);
            break;
        case ClothesLabAnimationPreset::TorsoRotation:
            PosePresetCatalogue::apply(PosePreset::TorsoRotation, pose, nullptr,
                                       nullptr, nullptr);
            break;
        case ClothesLabAnimationPreset::Squatting:
            PosePresetCatalogue::apply(PosePreset::Squatting, pose, nullptr,
                                       nullptr, nullptr);
            break;
        case ClothesLabAnimationPreset::KneeBend: {
            PosePresetCatalogue::apply(PosePreset::Neutral, pose, nullptr,
                                       nullptr, nullptr);
            pose.localOffsets[static_cast<size_t>(CharacterBoneId::Pelvis)] =
                glm::vec3(0.0f, -0.09f, -0.01f);
            const glm::quat hip = glm::angleAxis(
                glm::radians(-36.0f), glm::vec3(1, 0, 0));
            const glm::quat knee = glm::angleAxis(
                glm::radians(58.0f), glm::vec3(1, 0, 0));
            const glm::quat ankle = glm::angleAxis(
                glm::radians(10.0f), glm::vec3(1, 0, 0));
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftHip)] = hip;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::RightHip)] = hip;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] = knee;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::RightKnee)] = knee;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftAnkle)] = ankle;
            pose.localRotations[static_cast<size_t>(CharacterBoneId::RightAnkle)] = ankle;
            break;
        }
        case ClothesLabAnimationPreset::Count:
            break;
    }
    if (std::abs(characterRotationDeg_) > 1.0e-4f) {
        const glm::quat yaw = glm::angleAxis(
            glm::radians(characterRotationDeg_), glm::vec3(0, 1, 0));
        pose.rootRotation = glm::normalize(yaw * pose.rootRotation);
    }
    outPose = pose;
}

bool ClothesLabController::updateBodyFromRestPose(
    const CharacterSkeleton& skeleton, const BodyProportions& proportions,
    std::string* error) {
    ControllerProfileScope profile(
        &profiler_, ClothesLabProfileStage::MeasurementExtraction);
    GarmentBodyMeasurements measurements =
        GarmentBodyMeasurements::fromRestPose(skeleton, proportions);
    return updateBody(measurements, error);
}

bool ClothesLabController::updateBody(
    const GarmentBodyMeasurements& measurements, std::string* error) {
    GarmentBodyMeasurements sanitized = measurements;
    sanitized.sanitize();
    const uint64_t hash = sanitized.contentHash();
    if (bodyInitialized_ && hash == bodyHash_) return true;
    bodyMeasurements_ = sanitized;
    bodyHash_ = hash;
    bodyInitialized_ = true;
    ++bodyRevision_;
    runtime_.setBody(bodyMeasurements_);
    previewRuntime_.setBody(bodyMeasurements_);
    std::string localError;
    if (!runtime_.fitAll(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (previewActive_ && !previewRuntime_.fitAll(&localError)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    renderReady_ = false;
    return true;
}

bool ClothesLabController::updatePose(const CharacterSkeleton& skeleton,
                                      const SkeletonPose& pose,
                                      std::string* error,
                                      const CharacterSdfModel* collisionBody) {
    std::string localError;
    if (!runtime_.deformOutfit(skeleton, pose, &localError, collisionBody)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    if (previewActive_ &&
        !previewRuntime_.deformOutfit(skeleton, pose, &localError, collisionBody)) {
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    return true;
}

bool ClothesLabController::composeRender(
    const std::vector<DynamicSdfBodyGpu>& baseBodies,
    const std::vector<glm::vec4>& baseWords, std::string* error) {
    ControllerProfileScope profile(&profiler_,
                                   ClothesLabProfileStage::RenderPacking);
    std::vector<GarmentRenderLayer> layers;
    if (displayMode_ != ClothesLabDisplayMode::BodyOnly) {
        GarmentRenderLayer active;
        active.runtime = &runtime_;
        active.instanceIds = visibleActiveInstanceIds();
        if (!active.instanceIds.empty()) layers.push_back(active);
        if (previewActive_ && layerMode_ != ClothesLabLayerMode::RevealBody) {
            GarmentRenderLayer preview;
            preview.runtime = &previewRuntime_;
            preview.instanceIds = {kPreviewInstanceId};
            preview.preview = true;
            layers.push_back(preview);
        }
    }
    const bool includeBody = displayMode_ != ClothesLabDisplayMode::GarmentOnly;
    const std::vector<DynamicSdfBodyGpu> noBodies;
    const std::vector<glm::vec4> noWords;
    std::string localError;
    if (!ClothesLabRenderPacker::pack(
            layers, includeBody ? baseBodies : noBodies,
            includeBody ? baseWords : noWords, renderBodies_, renderWords_,
            &renderStats_, &localError)) {
        if (error) *error = localError;
        setError(localError);
        renderReady_ = false;
        return false;
    }
    renderReady_ = true;
    return true;
}

// ── Showcase cinematic timeline ─────────────────────────────────────────────

namespace {

struct ShowcaseBeat {
    const char* phase;
    const char* outfitId;
    ClothesLabCameraView camera;
    ClothesLabAnimationPreset animation;
    bool applyUrbanMaterial;
    bool applyWinterMaterial;
    double start;
    double end;
};

const ShowcaseBeat& showcaseBeatAt(double timeSeconds, double duration,
                                   double& clampedTime) {
    static const ShowcaseBeat kBleats4[] = {
        {"s0_intro_casual", "outfit.casual", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 0.0, 0.5},
        {"s1_winter_layers", "outfit.winter", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 0.5, 1.4},
        {"s2_urban", "outfit.urban", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 1.4, 2.0},
        {"s3_urban_material_a", "outfit.urban", ClothesLabCameraView::CloseUpTorso,
         ClothesLabAnimationPreset::Idle, true, false, 2.0, 2.5},
        {"s3_urban_material_b", "outfit.urban", ClothesLabCameraView::CloseUpWaist,
         ClothesLabAnimationPreset::Idle, true, false, 2.5, 3.0},
        {"s4_walking_winter", "outfit.winter", ClothesLabCameraView::Front,
         ClothesLabAnimationPreset::Walking, false, false, 3.0, 3.5},
        {"s5_final_winter", "outfit.winter", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 3.5, 4.0}};
    static const ShowcaseBeat kBleats8[] = {
        {"e0_intro_casual", "outfit.casual", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 0.0, 0.9},
        {"e1_sport", "outfit.sport", ClothesLabCameraView::Front,
         ClothesLabAnimationPreset::Idle, false, false, 0.9, 1.6},
        {"e2_formal", "outfit.formal", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 1.6, 2.3},
        {"e3_urban", "outfit.urban", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 2.3, 3.2},
        {"e4_urban_material_a", "outfit.urban", ClothesLabCameraView::CloseUpTorso,
         ClothesLabAnimationPreset::Idle, true, false, 3.2, 3.8},
        {"e4_urban_material_b", "outfit.urban", ClothesLabCameraView::CloseUpWaist,
         ClothesLabAnimationPreset::Idle, true, false, 3.8, 4.4},
        {"e5_winter", "outfit.winter", ClothesLabCameraView::Side,
         ClothesLabAnimationPreset::Idle, false, false, 4.4, 5.3},
        {"e6_winter_detail", "outfit.winter", ClothesLabCameraView::CloseUpWaist,
         ClothesLabAnimationPreset::Idle, false, true, 5.3, 6.4},
        {"e7_winter_walk", "outfit.winter", ClothesLabCameraView::Front,
         ClothesLabAnimationPreset::Walking, false, false, 6.4, 7.2},
        {"e8_final_winter", "outfit.winter", ClothesLabCameraView::ThreeQuarter,
         ClothesLabAnimationPreset::Idle, false, false, 7.2, 8.0}};
    const bool extended = duration > 6.0;
    const ShowcaseBeat* beats = extended ? kBleats8 : kBleats4;
    const size_t count = extended
        ? sizeof(kBleats8) / sizeof(kBleats8[0])
        : sizeof(kBleats4) / sizeof(kBleats4[0]);
    double t = std::isfinite(timeSeconds) ? timeSeconds : 0.0;
    t = std::clamp(t, 0.0, duration);
    clampedTime = t;
    // If a custom duration is used, scale the beat boundaries proportionally.
    const double nativeDuration = extended ? 8.0 : 4.0;
    const double scale = duration / nativeDuration;
    for (size_t i = 0; i < count; ++i) {
        if (t < beats[i].end * scale - 1.0e-9 ||
            i + 1u == count) return beats[i];
    }
    return beats[count - 1u];
}

}  // namespace

void ClothesLabController::setShowcaseDuration(double seconds) {
    if (!std::isfinite(seconds)) return;
    showcaseDuration_ = std::clamp(seconds, 2.0, 12.0);
    showcaseTime_ = std::min(showcaseTime_, showcaseDuration_);
    showcaseAppliedPhase_.clear();
    showcaseMaterialEditsApplied_ = false;
}

bool ClothesLabController::showcaseOutfit(const std::string& outfitId,
                                          std::string* error) {
    pauseShowcase();
    if (!loadSavedOutfit(outfitId, true, error)) return false;
    showcaseCurrentOutfitId_ = outfitId;
    showcaseMaterialEditsApplied_ = false;
    ++operationCount_;
    return true;
}

std::vector<std::string> ClothesLabController::showcaseOutfitIds() const {
    return {"outfit.casual", "outfit.winter", "outfit.sport", "outfit.urban",
            "outfit.formal"};
}

void ClothesLabController::startShowcase() {
    if (!configured_) return;
    if (showcaseTime_ >= showcaseDuration_ - 1.0e-6) {
        showcaseTime_ = 0.0;
        showcaseAppliedPhase_.clear();
        showcaseCurrentOutfitId_.clear();
        showcaseMaterialEditsApplied_ = false;
    }
    showcasePlaying_ = true;
    applyShowcaseStateAtTime(showcaseTime_);
    ++operationCount_;
}

void ClothesLabController::pauseShowcase() {
    if (showcasePlaying_) ++operationCount_;
    showcasePlaying_ = false;
}

void ClothesLabController::restartShowcase() {
    showcaseTime_ = 0.0;
    showcaseAppliedPhase_.clear();
    showcaseCurrentOutfitId_.clear();
    showcaseMaterialEditsApplied_ = false;
    showcasePlaying_ = true;
    applyShowcaseStateAtTime(0.0);
    ++operationCount_;
}

void ClothesLabController::advanceShowcase(float deltaSeconds) {
    if (!showcasePlaying_ || !std::isfinite(deltaSeconds) ||
        deltaSeconds <= 0.0f)
        return;
    showcaseTime_ += static_cast<double>(deltaSeconds);
    if (showcaseTime_ >= showcaseDuration_) {
        // Deterministic loop; clear applied state so the next playback starts
        // from fresh outfit/material definitions with no accumulated edits.
        showcaseTime_ = std::fmod(showcaseTime_, showcaseDuration_);
        showcaseAppliedPhase_.clear();
        showcaseCurrentOutfitId_.clear();
        showcaseMaterialEditsApplied_ = false;
    }
    applyShowcaseStateAtTime(showcaseTime_);
}

bool ClothesLabController::applyShowcaseStateAtTime(double timeSeconds,
                                                    std::string* error) {
    if (!configured_) {
        if (error) *error = "Clothes Lab is not configured";
        return false;
    }
    double t = 0.0;
    const ShowcaseBeat& beat = showcaseBeatAt(timeSeconds, showcaseDuration_, t);
    showcaseTime_ = t;
    const bool phaseChanged = showcaseAppliedPhase_ != beat.phase;
    const bool outfitChanged = showcaseCurrentOutfitId_ != beat.outfitId;
    std::string localError;
    if (outfitChanged) {
        if (!loadSavedOutfit(beat.outfitId, true, &localError)) {
            if (error) *error = localError;
            return false;
        }
        showcaseCurrentOutfitId_ = beat.outfitId;
        showcaseMaterialEditsApplied_ = false;
    }
    if (phaseChanged) {
        if (beat.applyUrbanMaterial && !showcaseMaterialEditsApplied_) {
            auto findInstance = [&](const std::string& garmentId) {
                for (const GarmentInstanceConfig& cfg : runtime_.instances())
                    if (cfg.garmentId == garmentId) return cfg.instanceId;
                return std::string();
            };
            const std::string hoodie =
                findInstance("garment.top.hoodie.pullover");
            const std::string cargo =
                findInstance("garment.bottom.trousers.cargo");
            if (!hoodie.empty()) {
                (void)runtime_.setMaterialProfile(hoodie, "body", "knitted",
                                                  &localError);
                (void)runtime_.setMaterialColor(hoodie, "body",
                    glm::vec3(0.10f, 0.34f, 0.42f), &localError);
                (void)runtime_.setMaterialRoughness(hoodie, "body", 0.68f,
                                                    &localError);
                (void)runtime_.setMaterialTextileScale(hoodie, "body", 175.0f,
                                                       &localError);
                (void)runtime_.setMaterialPattern(
                    hoodie, "body", GarmentFabricPattern::KnitStitch,
                    &localError);
                (void)runtime_.setMaterialWearEnabled(hoodie, "body", true,
                                                      &localError);
            }
            if (!cargo.empty()) {
                (void)runtime_.setMaterialColor(cargo, "body",
                    glm::vec3(0.36f, 0.34f, 0.22f), &localError);
                (void)runtime_.setMaterialRoughness(cargo, "body", 0.86f,
                                                    &localError);
                (void)runtime_.setMaterialSurfaceDetail(cargo, "body", 1.35f,
                                                        &localError);
                (void)runtime_.setGeometryOverride(
                    cargo, "pocket.cargo", "flapHeight", 0.058f, &localError);
            }
            if (!runtime_.fitAll(&localError)) {
                if (error) *error = localError;
                return false;
            }
            showcaseMaterialEditsApplied_ = true;
        }
        if (beat.applyWinterMaterial && !showcaseMaterialEditsApplied_) {
            auto findInstance = [&](const std::string& garmentId) {
                for (const GarmentInstanceConfig& cfg : runtime_.instances())
                    if (cfg.garmentId == garmentId) return cfg.instanceId;
                return std::string();
            };
            const std::string coat =
                findInstance("garment.top.coat.winter");
            const std::string scarf = findInstance("garment.acc.scarf.wrap");
            if (!coat.empty()) {
                (void)runtime_.setMaterialColor(coat, "body",
                    glm::vec3(0.14f, 0.17f, 0.14f), &localError);
                (void)runtime_.setMaterialRoughness(coat, "body", 0.88f,
                                                    &localError);
                (void)runtime_.setMaterialPattern(
                    coat, "body", GarmentFabricPattern::TwillWeave,
                    &localError);
                (void)runtime_.setGeometryOverride(
                    coat, "collar", "lapelWidth", 0.084f, &localError);
            }
            if (!scarf.empty()) {
                (void)runtime_.setMaterialColor(scarf, "body",
                    glm::vec3(0.62f, 0.22f, 0.16f), &localError);
                (void)runtime_.setMaterialSurfaceDetail(scarf, "body", 1.25f,
                                                        &localError);
            }
            if (!runtime_.fitAll(&localError)) {
                if (error) *error = localError;
                return false;
            }
            showcaseMaterialEditsApplied_ = true;
        }
        if (cameraView_ != beat.camera)
            requestCameraView(beat.camera);
        if (animationPreset_ != beat.animation ||
            animationPlaying_ !=
                (beat.animation == ClothesLabAnimationPreset::Walking)) {
            setAnimationPreset(beat.animation);
            setAnimationPlaying(beat.animation ==
                                ClothesLabAnimationPreset::Walking);
        }
        showcaseAppliedPhase_ = beat.phase;
        setStatus(std::string("Showcase: ") + beat.phase);
    }
    return true;
}

// ── Guided walkthrough ──────────────────────────────────────────────────────

namespace {
const char* const kWalkthroughTitles[] = {
    "Open Clothes Lab",
    "Browse categories",
    "Search a garment",
    "Preview garment",
    "Equip garment",
    "Change fit profile",
    "Adjust clearance",
    "Change fabric and colour",
    "Add another layer",
    "Inspect layers",
    "Preview animation",
    "Save complete outfit",
    "Reload saved outfit"};
const char* const kWalkthroughDescriptions[] = {
    "Reset the workspace filters and start from the Everyday Casual outfit.",
    "Switch the catalogue to Upper Body to browse garment categories.",
    "Search the catalogue for jacket garments.",
    "Select and preview the Denim Jacket without modifying the active outfit.",
    "Equip the previewed Denim Jacket into the active outfit.",
    "Select the equipped Denim Jacket and change its fit to Loose.",
    "Increase the jacket chest clearance using a physical fit override.",
    "Switch the jacket to denim fabric and apply a blue colour and roughness.",
    "Add the Crew-Neck Sweater as a mid layer under the jacket.",
    "Isolate the jacket layer to inspect layering and clearance.",
    "Restore the complete outfit and show the Torso Rotation pose preview.",
    "Save the complete edited outfit into the saved outfit library.",
    "Reload the saved outfit through the real .vkoutfit load path."};
}

const char* ClothesLabController::walkthroughStepTitle(int step) {
    const int count = static_cast<int>(
        sizeof(kWalkthroughTitles) / sizeof(kWalkthroughTitles[0]));
    if (step < 0 || step >= count) return "Walkthrough";
    return kWalkthroughTitles[step];
}

const char* ClothesLabController::walkthroughStepDescription(int step) {
    const int count = static_cast<int>(
        sizeof(kWalkthroughDescriptions) / sizeof(kWalkthroughDescriptions[0]));
    if (step < 0 || step >= count) return "";
    return kWalkthroughDescriptions[step];
}

bool ClothesLabController::startWalkthrough(std::string* error) {
    clearFilters();
    clearPreview();
    std::string localError;
    if (!loadSavedOutfit("outfit.casual", true, &localError)) {
        if (error) *error = localError;
        return false;
    }
    walkthroughActive_ = true;
    walkthroughStep_ = 0;
    walkthroughPaused_ = false;
    ++operationCount_;
    setStatus("Walkthrough: 1/13 - Open Clothes Lab");
    return true;
}

void ClothesLabController::exitWalkthrough() {
    walkthroughActive_ = false;
    walkthroughPaused_ = false;
    ++operationCount_;
    setStatus("Walkthrough closed; workspace remains interactive");
}

bool ClothesLabController::restartWalkthrough(std::string* error) {
    return startWalkthrough(error);
}

void ClothesLabController::setWalkthroughStep(int step) {
    walkthroughStep_ = std::clamp(step, 0, kWalkthroughStepCount - 1);
}

bool ClothesLabController::runWalkthroughStep(int step, std::string* error) {
    if (!configured_) {
        if (error) *error = "Clothes Lab is not configured";
        return false;
    }
    if (step < 0 || step >= kWalkthroughStepCount) {
        if (error) *error = "invalid walkthrough step";
        return false;
    }
    std::string localError;
    bool ok = true;
    switch (step) {
        case 0:
            clearFilters();
            loadSavedOutfit("outfit.casual", true, &localError);
            break;
        case 1:
            clearFilters();
            setCategoryFilter(static_cast<int>(GarmentCategory::UpperBody));
            break;
        case 2:
            clearFilters();
            setSearchText("jacket");
            (void)visibleEntries();
            break;
        case 3:
            clearFilters();
            selectCatalogueEntry("garment.top.jacket.denim");
            ok = previewSelected(&localError);
            break;
        case 4:
            if (runtime_.instanceConfig("garment.top.jacket.denim")) {
                selectEquippedInstance("garment.top.jacket.denim");
                ok = true;
            } else {
                if (selectedGarmentId_ != "garment.top.jacket.denim" ||
                    inspectingEquipped_) {
                    selectCatalogueEntry("garment.top.jacket.denim");
                }
                ok = equipSelected(true, &localError);
            }
            break;
        case 5:
            if (selectedInstanceConfig() == nullptr ||
                selectedInstanceConfig()->garmentId !=
                    "garment.top.jacket.denim") {
                if (runtime_.instanceConfig("garment.top.jacket.denim"))
                    selectEquippedInstance("garment.top.jacket.denim");
                else ok = false;
            }
            if (ok)
                ok = setSelectedFitProfile(GarmentFitProfile::Loose,
                                           &localError);
            break;
        case 6:
            if (selectedInstanceConfig() == nullptr ||
                selectedInstanceConfig()->garmentId !=
                    "garment.top.jacket.denim") {
                if (runtime_.instanceConfig("garment.top.jacket.denim"))
                    selectEquippedInstance("garment.top.jacket.denim");
            }
            if (ok)
                ok = setSelectedFitOverride("chestClearance", 0.042f,
                                            &localError);
            break;
        case 7: {
            const bool preview0 = targetUsesPreview(&localError);
            std::string slotInstance = preview0
                ? std::string(kPreviewInstanceId) : selectedInstanceId_;
            if (!preview0 && (slotInstance.empty() ||
                              runtime_.instanceConfig(slotInstance) == nullptr ||
                              runtime_.instanceConfig(slotInstance)->garmentId !=
                                  "garment.top.jacket.denim")) {
                if (runtime_.instanceConfig("garment.top.jacket.denim")) {
                    selectEquippedInstance("garment.top.jacket.denim");
                    slotInstance = "garment.top.jacket.denim";
                }
            }
            if (!slotInstance.empty()) {
                if (preview0) {
                    ok = previewRuntime_.setMaterialProfile(
                             kPreviewInstanceId, "body", "denim", &localError) &&
                         previewRuntime_.setMaterialColor(
                             kPreviewInstanceId, "body",
                             glm::vec3(0.12f, 0.22f, 0.38f), &localError) &&
                         previewRuntime_.setMaterialRoughness(
                             kPreviewInstanceId, "body", 0.74f, &localError) &&
                         previewRuntime_.fitAll(&localError);
                } else {
                    ok = setSelectedMaterialProfile("body", "denim",
                                                    &localError);
                    if (ok && selectedInstanceConfig() &&
                        selectedInstanceConfig()->garmentId ==
                            "garment.top.jacket.denim") {
                        ok = setSelectedMaterialColor(
                                 "body", glm::vec3(0.12f, 0.22f, 0.38f),
                                 &localError) &&
                             setSelectedMaterialRoughness("body", 0.74f,
                                                          &localError);
                    }
                }
            }
            break;
        }
        case 8:
            clearFilters();
            if (runtime_.instanceConfig("garment.top.sweater.crew")) {
                ok = true;
            } else {
                selectCatalogueEntry("garment.top.sweater.crew");
                ok = equipSelected(true, &localError);
            }
            break;
        case 9:
            if (!runtime_.instanceConfig("garment.top.jacket.denim")) {
                ok = false;
            } else {
                selectEquippedInstance("garment.top.jacket.denim");
                setLayerMode(ClothesLabLayerMode::ShowOnlySelected);
            }
            break;
        case 10:
            setLayerMode(ClothesLabLayerMode::FullOutfit);
            setDisplayMode(ClothesLabDisplayMode::Normal);
            setAnimationPreset(ClothesLabAnimationPreset::TorsoRotation);
            setAnimationPlaying(false);
            break;
        case 11:
            setLayerMode(ClothesLabLayerMode::FullOutfit);
            ok = saveCurrentOutfit("outfit.walkthrough.completed",
                                   "Walkthrough Completed Outfit",
                                   "Assembled by the Clothes Lab guided walkthrough.",
                                   true, &localError);
            break;
        case 12:
            ok = loadSavedOutfit("outfit.walkthrough.completed", true,
                                 &localError);
            break;
        default:
            ok = false;
            break;
    }
    if (!ok) {
        if (localError.empty()) localError = "walkthrough step failed";
        if (error) *error = localError;
        setError(localError);
        return false;
    }
    walkthroughStep_ = step;
    setStatus(std::string("Walkthrough step ") + std::to_string(step + 1) +
              "/13: " + walkthroughStepTitle(step));
    ++operationCount_;
    return true;
}

bool ClothesLabController::walkthroughNext(std::string* error) {
    if (!walkthroughActive_) {
        if (error) *error = "walkthrough is not active";
        return false;
    }
    const int step = walkthroughStep_;
    if (!runWalkthroughStep(step, error)) return false;
    if (step + 1 < kWalkthroughStepCount) ++walkthroughStep_;
    return true;
}

bool ClothesLabController::walkthroughPrevious() {
    if (!walkthroughActive_ || walkthroughStep_ <= 0) return false;
    --walkthroughStep_;
    setStatus(std::string("Walkthrough step ") +
              std::to_string(walkthroughStep_ + 1) + "/13: " +
              walkthroughStepTitle(walkthroughStep_));
    return true;
}
