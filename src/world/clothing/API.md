# `src/world/clothing/` API

## `OutfitRuntime` (`OutfitRuntime.hpp`)

Constructed with `OutfitRuntime(const GarmentCatalogue&, const GarmentFabricLibrary&)`.

Body/fit and configuration:
- `void setBody(const GarmentBodyMeasurements&)`, `const GarmentBodyMeasurements& body() const`
- `bool setDetailLod(GarmentDetailLod, std::string* error = nullptr)`, `GarmentDetailLod detailLod() const`
- `bool equip(const std::string& garmentId, const std::string& instanceId = "", const GarmentInstanceConfig* initialConfig = nullptr, bool confirmRisk = false, std::string* error = nullptr, OutfitValidationReport* report = nullptr)`
- `bool equipConfig(const GarmentInstanceConfig&, bool confirmRisk, std::string* error = nullptr, OutfitValidationReport* report = nullptr)`
- `bool replace(const std::string& instanceId, const std::string& newGarmentId, bool confirmRisk = false, std::string* error = nullptr, OutfitValidationReport* report = nullptr)`
- `bool remove(const std::string& instanceId)`, `void clear()`
- `bool setFitProfile(const std::string& instanceId, GarmentFitProfile, std::string* error = nullptr)`
- `bool setFitOverride(const std::string& instanceId, const std::string& key, float value, std::string* error = nullptr)`
- `bool setGeometryOverride(const std::string& instanceId, const std::string& componentId, const std::string& parameter, float value, std::string* error = nullptr)`
- `bool clearGeometryOverride(...)`, `bool clearGeometryOverrides(const std::string& instanceId, std::string* error = nullptr)`
- `GarmentDefinition effectiveDefinition(const std::string& instanceId, std::string* error = nullptr) const`
- `bool setLayerPriorityOffset(...)`, `bool setInterGarmentClearance(...)`, `bool setInstanceEnabled(...)`, `bool setInstanceVisible(...)`
- `bool resetGarmentDefaults(...)`, `bool resetFit(...)`, `bool resetAppearance(...)`

Material edits:
- `bool setMaterialProfile(const std::string& instanceId, const std::string& slot, const std::string& profileId, std::string* error = nullptr)`
- `bool setMaterialColor(...)`, `setMaterialRoughness(...)`, `setMaterialSurfaceDetail(...)`, `setMaterialTextileScale(...)`, `setMaterialPattern(...)`, `setMaterialBumpStrength(...)`, `setMaterialNormalStrength(...)`, `setMaterialWearEnabled(...)` (instanceId + slot + value + optional error).

Outfits/validation/deformation:
- `bool loadOutfit(const OutfitDefinition&, bool confirmRisk = true, std::string* error = nullptr, OutfitValidationReport* report = nullptr)`
- `OutfitDefinition toOutfitDefinition(const std::string& id, const std::string& name = {}, const std::string& description = {}) const`
- `bool fitAll(std::string* error = nullptr)`
- `OutfitValidationReport validate()`, `OutfitValidationReport checkCompatibility() const`
- `OutfitCompatibilityStatus pairCompatibility(const std::string& instanceIdA, const std::string& instanceIdB, std::string* reason = nullptr, std::string* region = nullptr) const`
- `std::vector<std::string> layerOrder() const`, `layerOrderForRegion(GarmentBodyRegion) const`
- `static uint32_t bodyRegionMask(const GarmentDefinition&)`
- `std::vector<GarmentInstanceConfig> instances() const`, `const GarmentInstanceConfig* instanceConfig(const std::string& instanceId) const`
- `const GarmentGeometryTemplate* fittedTemplate(const std::string& instanceId) const`, `posedTemplate(...) const`
- `const GarmentFitParameters* effectiveFit(const std::string& instanceId) const`, `const GarmentMaterialSet* materials(const std::string& instanceId) const`
- `bool deformOutfit(const CharacterSkeleton&, const SkeletonPose&, std::string* error = nullptr, const CharacterSdfModel* collisionBody = nullptr)` — optional published character field runs local body-clearance correction in `GarmentDeformer`; unchanged poses reuse cached corrected geometry.
- Counters: `fitBuildCount`, `fitReuseCount`, `materialBuildCount`, `materialUpdateCount`, `deformationUpdateCount`, `compatibilityCheckCount`, `profiler()`, `layerAdjustments()`.
