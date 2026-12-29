# `src/world/ecosystem/` API

All types are Vulkan-free and live in `src/world/ecosystem/`. Headers follow the
one-public-type-per-header rule; enum helper functions and compile-time counts
live with their owning enum header.

## Enumerations and helpers

- `enum class EcosystemBiome : std::uint8_t`
  `{ MediterraneanWoodland, TemperateMixedForest, ConiferousForest, Alpine, Grassland, Shrubland, RiparianWoodland, Wetland, SemiArid, Count }`
  - `inline constexpr std::size_t kEcosystemBiomeCount`
  - `inline const char* ecosystemBiomeName(EcosystemBiome)`
- `enum class EcosystemStructuralLayer : std::uint8_t`
  `{ Emergent, Canopy, SubCanopy, Understory, Shrub, Ground, ForestFloor, Count }`
  - `inline constexpr std::size_t kEcosystemStructuralLayerCount`
  - `inline const char* ecosystemStructuralLayerName(EcosystemStructuralLayer)`
- `enum class EcosystemSuccessionStage : std::uint8_t`
  `{ BareGround, Pioneer, GrassShrub, YoungWoodland, DevelopingForest, MatureForest, Count }`
  - `inline constexpr std::size_t kEcosystemSuccessionStageCount`
  - `inline constexpr const char* kEcosystemSuccessionStageNames[]`
  - `inline EcosystemSuccessionStage ecosystemSuccessionStageFromProgress(float)`
  - `inline const char* ecosystemSuccessionStageName(EcosystemSuccessionStage)`
- `enum class EcosystemDisturbanceType : std::uint8_t`
  `{ None, Mortality, Windthrow, Drought, Fire, Count }`
  - `inline const char* ecosystemDisturbanceTypeName(EcosystemDisturbanceType)`
- `enum class EcosystemDebugChannel : std::uint8_t`
  `{ SpeciesSuitability, BiomeComposition, SpeciesDensity, CanopyCoverage, CompetitionPressure, SoilRootInfluence, SuccessionStage, DisturbanceHistory, ForestFloor, GroundCover, SeasonalResponse, SpeciesRichness, Count }`
  - `inline constexpr std::size_t kEcosystemDebugChannelCount`
  - `inline const char* ecosystemDebugChannelName(EcosystemDebugChannel)`

## `EcosystemPreset.hpp`

- `enum class EcosystemPreset : std::uint8_t`
  `{ MediterraneanWoodland, TemperateMixedForest, ConiferousForest, Alpine, Grassland, Shrubland, RiparianWoodland, Wetland, SemiArid, Count }`
- `inline constexpr int kEcosystemPresetCount`
- `inline constexpr const char* kEcosystemPresetNames[]`
- `EcosystemPreset ecosystemPresetFromName(const char* name)` — case-insensitive
  canonical/alias names, fallback `TemperateMixedForest`.
- `const char* ecosystemPresetName(EcosystemPreset preset)`
- `void applyEcosystemPreset(EcosystemPreset preset, EcosystemConfig& config)` —
  applies a coherent ecological parameter bundle and sanitizes.
- `int ecosystemPresetTreeSpeciesId(EcosystemPreset preset, int family)` —
  maps renderer tree family `0..2` to existing `tree::TreeSpeciesId` numeric
  values; `-1` when invalid.

## `EcosystemConfig.hpp`

```cpp
struct EcosystemConfig {
    bool enabled = false;
    std::uint32_t seed = 0xEC0523A1u;
    EcosystemPreset preset = EcosystemPreset::TemperateMixedForest;
    float resolutionMeters = 64.0f;
    float simulationYears = 80.0f;
    float regenerationSpeed = 1.0f;
    float speciesDiversity = 0.70f;
    float competitionIntensity = 0.65f;
    float competitionRadiusMeters = 128.0f;
    float forestDensity = 1.0f;
    float canopyCoverage = 0.85f;
    float disturbanceIntensity = 0.15f;
    float seasonalResponse = 1.0f;
    float rootSoilInfluence = 0.50f;
    int initialSuccessionStage = -1;
    EcosystemDisturbanceType disturbanceType = EcosystemDisturbanceType::Windthrow;
    bool fireEnabled = false;
    bool rootSoilFeedback = true;
    std::uint32_t enabledSpeciesMask = 0xFFFFFFFFu;

    void sanitize();
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
```

`sanitize()` is idempotent: resolution `[8, 512]` m, simulation years `[0,
1000]`, regeneration `[0.05, 4]`, species diversity / competition / canopy /
disturbance / seasonal / root-soil influence `[0, 1]`, competition radius `[0,
2048]` m, forest density `[0, 2]`, initial stage `[-1, 5]`; invalid enums
become `TemperateMixedForest` / `Windthrow`; fire requires `fireEnabled`.

## `EcosystemSpeciesProfile.hpp`

`struct EcosystemSpeciesProfile` stores `id`, `displayName`, `vegetationLayer`
(`VegetationLayer`), `structuralLayer`, `treeFamily` (`-1..2`), `primaryBiome`,
continuous niche ranges (temperature/precipitation/moisture/elevation/slope/
solar/understory light/wind/water proximity/soil fertility/rock exposure/rock
hardness, flooding tolerance, drought/snow tolerance, shade tolerance), colour
and structural attributes (`matureHeightMeters`, `crownRadiusMeters`,
`trunkHeightMeters`, `trunkRadiusMeters`, `rootRadiusMeters`,
`rootDepthMeters`, `typicalSpacingMeters`, `ageVariation`, `crownDensity`,
`branchDensity`, `growthRate`, `competitiveAbility`, `waterUse`, `deciduous`,
`springColor`/`summerColor`/`autumnColor`/`winterColor`/`barkColor`,
`colorVariation`, `leafSizeScale`, `windResponse`), reproduction parameters
(`seedProduction`, `seedDispersalDistanceMeters`, `germinationMinMoisture`,
`germinationMinTemperatureC`/`MaxTemperatureC`, `establishmentProbability`,
`regenerationRate`, `pioneerAffinity`, `climaxAffinity`), succession range
(`minSuccessionStage`, `preferredMinSuccessionStage`,
`preferredMaxSuccessionStage`, `maxSuccessionStage`), sensitivity/risk
(`fireSensitivity`, `windThrowRisk`, `droughtSensitivity`), densities/scales
(`baseDensity`, `maxDensity`, `clustering`, `preferredScaleMeters`,
`requiredGeneration`), and fixed-size compatibility arrays
`geologicalClassWeights[7]`, `soilClassWeights[6]`,
`formationClassWeights[8]`, `biomeAffinities[kEcosystemBiomeCount]`.
`void sanitize()` clamps/inverts ranges and fills empty names/ids.

## `EcosystemSpeciesCatalog.hpp`

- `const std::vector<EcosystemSpeciesProfile>& defaultEcosystemSpeciesProfiles()`
  — immutable 12-profile catalogue (cork oak, temperate oak, montane conifer,
  riparian willow, alpine juniper, holm oak, Mediterranean scrub, grassland
  meadow, wetland sedge, forest fern, forest moss, alpine heath).
- `std::size_t ecosystemSpeciesIndexById(const char* id)` — index or
  `profiles.size()` when absent/`nullptr`.

## Sample PODs

`EcosystemSpeciesSample` (`EcosystemSpeciesSample.hpp`): `valid`,
`speciesIndex`, `treeFamily`, `vegetationLayer`, `structuralLayer`,
`nicheSuitability`, `seasonalSuitability`, `successionFactor`,
`competitionFactor`, `disturbanceFactor`, `canopyFactor`, `seasonalFactor`,
`seasonalGroundFactor`, `leafLoss`, `droughtStress`, `density`,
`placementMultiplier`, `relativeSuitability`, `scaleMultiplier`,
`recommendedGeneration`, `foliageTint`.

`EcosystemSample` (`EcosystemSample.hpp`): `valid`, environment inputs
(`elevationMeters`, `heightAboveWaterMeters`, `slope`, `temperatureC`,
`precipitationMmPerYear`, `moisture`, `windExposure`, `solarExposure`,
`waterProximity`, `wetlandInfluence`, `soilMoisture`, `soilFertility`),
vertical/community structure (`canopyCoverage`, `canopyHeightMeters`,
`understoryLight`, `structuralCoverage[kEcosystemStructuralLayerCount]`,
`shrubCoverage`, `grassCoverage`, `groundCoverage`), competition/succession/
disturbance (`competitionPressure`, `successionProgress`, `successionStage`,
`disturbanceHistory`, `disturbanceAgeYears`, `recoveryFactor`,
`speciesDiversity`, `effectiveSpeciesCount`, `dominantSpecies`,
`dominantSpeciesSuitability`), continuous biomes (`dominantBiome`,
`biomeWeights[kEcosystemBiomeCount]`), forest floor/clearings
(`leafLitterCoverage`, `deadwoodCoverage`, `mossCoverage`, `fernCoverage`,
`exposedSoilCoverage`, `rockCoverage`, `clearingFraction`), root/soil outputs
(`rootCohesion`, `runoffReduction`, `organicSoil`, `canopyShade`,
`soilMoistureRetention`, `erosionResistanceModifier`) and seasonal outputs
(`seasonalFactor`, `seasonalGroundFactor`, `droughtStress`, `snowCoverage`,
`deciduousLeafLoss`, `seasonalFoliageTint`).

## `EcosystemField.hpp`

```cpp
class EcosystemField {
public:
    EcosystemField();
    EcosystemField(std::shared_ptr<const EnvironmentalField> field,
                   const EcosystemConfig& config,
                   std::vector<EcosystemSpeciesProfile> profiles =
                       defaultEcosystemSpeciesProfiles(),
                   const SurfaceFormationField* surfaceFormation = nullptr);

    bool valid() const;
    const EcosystemConfig& config() const;
    const BoundingBox& bounds() const;
    float waterLevelMeters() const;
    float cellStepMeters() const;
    int gridWidth() const;
    int gridHeight() const;
    std::size_t cellCount() const;
    std::size_t simulationSteps() const;
    std::size_t disturbedCellCount() const;
    const std::vector<EcosystemSpeciesProfile>& profiles() const;
    const EcosystemSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;
    const ClimateQueryState& baseQuery() const;

    bool sample(float x, float z, EcosystemSample& out) const;
    bool sample(float x, float z, const ClimateQueryState& query,
                EcosystemSample& out) const;

    bool sampleSpecies(float x, float z, std::size_t speciesIndex,
                       EcosystemSpeciesSample& out) const;
    bool sampleSpecies(float x, float z, std::size_t speciesIndex,
                       const ClimateQueryState& query,
                       EcosystemSpeciesSample& out) const;
    bool sampleTreeFamily(float x, float z, int treeFamily,
                          EcosystemSpeciesSample& out) const;
    bool sampleTreeFamily(float x, float z, int treeFamily,
                          const ClimateQueryState& query,
                          EcosystemSpeciesSample& out) const;
    bool sampleGroundCover(float x, float z, EcosystemSpeciesSample& out) const;
    bool sampleGroundCover(float x, float z, const ClimateQueryState& query,
                           EcosystemSpeciesSample& out) const;

    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);
    float meanCanopyCoverage() const;
    float meanSpeciesDiversity() const;
    float meanCompetitionPressure() const;
    float meanSuccessionProgress() const;
    std::array<float, kEcosystemBiomeCount> biomeCoverage() const;
    std::size_t memoryBytes() const;
};
```

- Optional `surfaceFormation` (Phase 11 Stage F) is read during construction
  only to adjust cell fertility/moisture within bounds; null preserves prior
  behavior exactly. Disabled/invalid construction leaves `valid() == false`; sampling returns
  `false` and clears `out.valid`.
- Sampling is O(1) bilinear interpolation of the baked grid; non-finite inputs
  fail, out-of-bounds inputs clamp to finite boundary values. Seasonal query
  overloads evaluate analytic modifiers without modifying or reallocating the
  field. `sampleTreeFamily` combines enabled `Tree`/`SmallTree` profiles with
  `treeFamily == family`; `sampleGroundCover` returns the strongest enabled
  grass/ground-cover/shrub profile.
- `rebuildRegion` recomputes final derived per-cell state in an inclusive XZ
  rectangle from existing final species densities; rejects empty/non-finite/
  out-of-bounds rectangles and matches a full build in that region.
- `memoryBytes()` reports field-owned grid storage plus the object; summaries
  are spatial means of final per-cell values.

## Integration signatures (affected files)

- `OpenWorldTerrainSettings.hpp`: `EcosystemConfig ecosystem;` member;
  `OpenWorldTerrainSettings::sanitize()` calls `ecosystem.sanitize()`;
  `readConfiguration()`/`writeConfiguration()` read/write `ecosystem`.
- `SceneContentBuilder.hpp`:
  `virtual std::shared_ptr<const EcosystemField> ecosystemField() const { return {}; }`
- `SceneDocumentScene.hpp/.cpp`:
  `std::shared_ptr<const EcosystemField> ecosystemField() const override;`
- `OpenWorldTerrain.hpp`:
  `std::shared_ptr<const EcosystemField> ecosystemField() const override;`
  `static std::shared_ptr<const EcosystemField> createEcosystemField(const EcosystemConfig&, const std::shared_ptr<const EnvironmentalField>&);`
  plus load-order/logging/forest species-profile configuration.
- `BiomeForestBuildSettings.hpp`: `std::shared_ptr<const EcosystemField> ecosystem;`
- `TreeImpostor.hpp`:
  `ForestLayout findBiomeForests(const HeightMap&, const BoundingBox&, size_t, const ForestMask*, const MaterialVegetationContext*, bool, const VegetationDensityField*, const LinearFeatureNetwork*, const EcosystemField* ecosystemField = nullptr);`
- `VegetationSampler.hpp`:
  `bool buildVegetationSamples(..., const VegetationDensityField* densityField = nullptr, const LinearFeatureNetwork* linearFeatures = nullptr, const EcosystemField* ecosystemField = nullptr);`
- `PendingRaymarchSamples.hpp`: `std::shared_ptr<const EcosystemField> ecosystemField;`
- `OpenWorldTerrainWidget.hpp`:
  `void setEcosystemField(std::shared_ptr<const EcosystemField> field);`
  `const std::shared_ptr<const EcosystemField>& ecosystemField() const;`
  private `drawEcosystemControls(bool&)` / `refreshEcosystemDebugMap()` plus
  cached debug channel/resolution/profile state.

## Phase 14 profile additions

`EcosystemSpeciesProfile` adds default-preserving fields:
`float maxAgeYears = 120.0f; float maturityAgeYears = 8.0f;
float heightGrowthExponent = 0.65f; float waterRequirement = 0.50f;
float nutrientRequirement = 0.50f; float litterFraction = 0.30f;
float woodFraction = 0.45f; float decompositionRate = 0.08f;
float baseMortalityRate = 0.02f; float stressMortalityThreshold = 0.78f;
float resproutProbability = 0.0f;
EcologicalDispersalMode dispersalMode = EcologicalDispersalMode::Wind;
float seasonalGrowthAmplitude = 0.35f;`. `sanitize()` clamps finite ranges
(age `[0.5,5000]` years, maturity `[0.05,maxAge]`, exponent `[0.15,2]`,
water/nutrient `[0,2]`, fractions `[0,1]`, decomposition `[0.001,4]`,
mortality `[0,1]`, threshold `[0.05,1]`, seasonal `[0,1]`) and repairs invalid
dispersal modes. Catalogue values differentiate long-lived high-wood trees from
short-lived high-litter grasses/ground cover.


## Phase 16 flowering/pollination profile additions

`EcosystemSpeciesProfile` adds:
`EcosystemPollinationStrategy pollinationStrategy = SelfPollinated;
float floweringSeasonStart = 0.0f, floweringSeasonEnd = 0.0f,
      flowerNectarProduction = 0.0f, flowerPollenProduction = 0.0f,
      flowerAttractiveness = 0.0f, flowerSizeMeters = 0.0f,
      fruitProduction = 1.0f, pollinationDependence = 0.0f;
glm::vec3 flowerColor{0.86f, 0.82f, 0.42f};
bool hasFlowers() const;`
plus `EcosystemPollinationStrategy.hpp`:
`enum class EcosystemPollinationStrategy : uint8_t { SelfPollinated, WindPollinated, InsectPollinated, Mixed, Count }`,
`ecosystemPollinationStrategyName()`, `ecosystemPollinationStrategyKey()`,
`ecosystemPollinationStrategyFromKey()`, `kEcosystemPollinationStrategyCount`.
`sanitize()` clamps attractiveness/dependence to `[0,1]`, production/size/
fruit to non-negative bounded ranges, repairs invalid enum values and orders
flowering season bounds.
