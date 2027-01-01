# `src/geometry/clothing/` API

All types are in the global namespace (project convention). Header owners are
listed per member block; every method lives in the matching `.cpp`.

## `GarmentGeometryBuilder` (`GarmentGeometryBuilder.hpp`)

- `static bool supportsParameter(const std::string& key)`
- `static GarmentGeometryTemplate build(const GarmentDefinition&, const CharacterSkeleton&, const BodyProportions&, const GarmentFitParameters&, std::string* error = nullptr)`
- `static GarmentGeometryTemplate build(const GarmentDefinition&, const GarmentBodyMeasurements&, const GarmentFitParameters&, std::string* error = nullptr)`
- `static GarmentGeometryTemplate buildAtDetailLod(const GarmentDefinition&, const GarmentBodyMeasurements&, const GarmentFitParameters&, GarmentDetailLod, std::string* error = nullptr)`
- `static GarmentGeometryTemplate buildDefault(const GarmentDefinition&, const CharacterSkeleton&, const BodyProportions&, std::string* error = nullptr)`
- `static bool validateDefinition(const GarmentDefinition&, std::string* error = nullptr)`

## `GarmentGeometryTemplate` (`GarmentGeometryTemplate.hpp`)

Data: `garmentId`, `primitives` (`std::vector<CharacterPrimitive>`),
`componentIds`, `componentMaterialSlots`, `componentBindings`,
`materialSlotNames`, `boundsMin`, `boundsMax`, `valid_`.

- `void buildModel()` — assigns per-template material slot indices to
  `surfaceSubId` and builds the grouped `CharacterSdfModel`.
- `bool valid() const`
- `float evaluate(const glm::vec3& point, CharacterSdfQueryStats* stats = nullptr) const`
- `bool evaluateNormal(const glm::vec3& point, glm::vec3& outNormal, float epsilon = 0.0005f) const`
- `float conservativeStep(float approximateDistance) const`
- `void packGpuWords(std::vector<glm::vec4>& outWords, CharacterSdfPackedField& outField) const`
- `std::vector<CharacterPrimitive> primitivesWithGroupBase(uint32_t groupBase) const`
- `uint32_t componentCount() const`
- `uint32_t groupForComponent(const std::string& componentId) const`
- `const std::string& componentIdForGroup(uint32_t group) const`
- `const std::string& materialSlotForGroup(uint32_t group) const`
- `uint32_t materialSlotIndexForSlot(const std::string& slot) const`
- `uint32_t materialSlotIndexForGroup(uint32_t group) const`
- `const std::vector<GarmentBoneBinding>* bindingsForGroup(uint32_t group) const`
- `uint64_t computeContentHash() const`

## `GarmentGeometryLibrary` (`GarmentGeometryLibrary.hpp`)

- `void clear()`
- `GeometryTemplateKey createTemplate(const std::string& nameSpace, const std::string& id, const GarmentGeometryTemplate& geometry)`
- `bool registerTemplate(GarmentGeometryTemplate geometry, GeometryTemplateKey* outKey = nullptr, std::string* error = nullptr)`
- `const GarmentGeometryTemplate* find(const GeometryTemplateKey& key) const`
- `bool resolveKey(const GeometryTemplateKey& requested, GeometryTemplateKey& resolved) const`
- `bool acquire(const GeometryTemplateKey& key)`
- `bool release(const GeometryTemplateKey& key)`
- `uint32_t referenceCount(const GeometryTemplateKey& key) const`
- `size_t uniqueTemplateCount() const`
- `size_t totalReferences() const`
- `double reuseRatio(size_t garmentInstances) const`
- `std::vector<GeometryTemplateKey> keys() const`

## `GarmentBodyFitter` (`GarmentBodyFitter.hpp`)

- `static GarmentBodyMeasurements measure(const CharacterSkeleton&, const BodyProportions&, const std::array<float,2>& footLengthScale = {1.0f,1.0f}, const std::array<float,2>& footWidthScale = {1.0f,1.0f})`
- `static GarmentFitParameters resolveFit(const GarmentDefinition&, GarmentFitProfile)`
- `static bool applyOverrides(GarmentFitParameters&, const std::map<std::string,float>& overrides, std::string* error = nullptr)`
- `static bool resolveFit(const GarmentDefinition&, GarmentFitProfile, const std::map<std::string,float>& overrides, GarmentFitParameters& outFit, std::string* error = nullptr)`
- `static GarmentGeometryTemplate fit(const GarmentDefinition&, const GarmentBodyMeasurements&, const GarmentFitParameters&, std::string* error = nullptr)`
- `static GarmentGeometryTemplate fitAtDetailLod(const GarmentDefinition&, const GarmentBodyMeasurements&, const GarmentFitParameters&, GarmentDetailLod, std::string* error = nullptr)`
- `static GarmentClearanceReport analyzeClearance(const GarmentGeometryTemplate&, const CharacterSdfModel&, const GarmentBodyMeasurements&)`
- `static bool correctPenetration(const GarmentDefinition&, const GarmentBodyMeasurements&, GarmentFitParameters&, const CharacterSdfModel&, int maxIterations = 4, GarmentClearanceReport* finalReport = nullptr, std::string* error = nullptr)`
- `static void accountInnerLayer(GarmentFitParameters& outerFit, const GarmentFitParameters& innerFit, float interGarmentClearance, uint32_t regionMask)`
- `static uint32_t allBodyRegionMask()`
- `static uint32_t regionBit(GarmentBodyRegion region)`

## `GarmentClearanceReport` (`GarmentClearanceReport.hpp`)

Fields: `valid`, `sampleCount`, `penetrationCount`, `minClearance`,
`maxClearance`, `maxPenetration`, `meanClearance`, `minFabricThickness`,
`regionSamples`, `regionMinClearance`.

- `bool hasPenetration() const`
- `float regionClearance(GarmentBodyRegion) const`
- `void finalize()`

## `GarmentDeformer` (`GarmentDeformer.hpp`) and `GarmentDeformationStats` (`GarmentDeformationStats.hpp`)

- `bool configure(const GarmentGeometryTemplate& restTemplate, const CharacterSkeleton&, std::string* error = nullptr)`
- `bool configured() const`
- `static bool validateAttachments(const GarmentGeometryTemplate&, const CharacterSkeleton&, std::string* error = nullptr)`
- `bool update(const SkeletonPose&, GarmentGeometryTemplate& outTemplate, const CharacterSdfModel* posedBody = nullptr, float clearanceMargin = 0.002f, std::string* error = nullptr)`
- `bool updateFromBoneTransforms(const std::array<glm::mat4,kCharacterBoneCount>& posedBoneWorld, GarmentGeometryTemplate& outTemplate, const CharacterSdfModel* posedBody = nullptr, float clearanceMargin = 0.002f, std::string* error = nullptr)`
- `static bool applyLocalClearanceCorrections(GarmentGeometryTemplate&, const CharacterSdfModel&, float margin, uint32_t* correctedSamples = nullptr, std::string* error = nullptr)`
- `void resetPoseCache()`
- `const GarmentGeometryTemplate& deformedTemplate() const`
- `const GarmentDeformationStats& stats() const`
- `GarmentDeformationStats`: `valid`, `updateCount`, `skippedUnchangedUpdates`, `changedComponentCount`, `deformedPrimitiveCount`, `correctedSampleCount`, `lastUpdateMs`, `accumulatedUpdateMs`.
