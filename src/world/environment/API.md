# `src/world/environment/` API

See headers for exact fields. Key public contracts:

## Existing environmental field

- `enum class EnvironmentProperty : std::uint32_t` — 32 occupied bits
  (`Elevation`, `Slope`, `Orientation`, `GeologicalClass`, `RockExposure`,
  `RockHardness`, `SoilClass`, `SoilDepth`, `Moisture`, `FormationClass`,
  `FormationStructure`, `ChannelPotential`, `WaterProximity`,
  `HydrologyMoisture`, `FloodWetland`, `ErosionPotential`, `Temperature`,
  `Precipitation`, `ClimateMoisture`, `Wind`, `SolarExposure`, `Snow`,
  `RainShadow`, `All`, etc.).
- `EnvironmentFieldConfig`: `enabled`, `seed`, `sampleStepMeters`, geological/
  soil thresholds and bands, `curvatureReferencePerMeter`, bedding fields,
  `cacheCapacity`, nested `GeologicalFormationConfig formation`; `sanitize()`,
  `fromJson()`, `toJson()`.
- `GeologicalFormationConfig`: `enabled`, `intensity`,
  `regionalStructureScaleMeters`, `mountainFormationStrength`,
  `ridgeDefinition`, `valleyFormationStrength`, `geologicalLayerInfluence`,
  `fineDetailIntensity`, `refinementLevel`, `lodDetailLimit`,
  `horizontalDisplacementMeters`; `sanitize()`, `effectiveRefinementLevel()`,
  `fromJson()`, `toJson()`.
- `EnvironmentalField`: constructor `(shared_ptr<const HeightFunction>,
  bounds, EnvironmentFieldConfig = {}, waterLevel = 0,
  shared_ptr<const GeologicalFormation> = {})`; `valid()`, `config()`,
  `bounds()`, `waterLevelMeters()`, `geologicalFormationEnabled()`,
  `geologicalFormation()`, `hydrologyField()`, `climateField()`,
  `attachHydrologyField()`, `attachClimateField()` (cache-clearing),
  `sample(x,z,EnvironmentFieldSample&)`,
  `sample(x,z,EnvironmentProperty,EnvironmentFieldSample&)`, `clearCache()`,
  `invalidateRegion(minX,minZ,maxX,maxZ)`, cache stats, `memoryBytes()`.
- `EnvironmentFieldSample`: sampled geometry/geology/soil/moisture, nested
  `GeologicalFormationSample geologicalFormation`, `HydrologySample hydrology`
  + `hydrologyAvailable`, `ClimateSample climate` + `climateAvailable`,
  `EnvironmentProperty properties`, defaulted equality.

## Phase 11 surface formation

- `enum class SurfaceSubstrate : std::uint8_t { Bedrock, Gravel, Sand, Alluvium, Loam, Organic, Count }`
  — `kSurfaceSubstrateCount`, `surfaceSubstrateName`.
- `SurfaceFormationConfig`:
```cpp
bool enabled = false;
float resolutionMeters = 128.0f;
float geologyInfluence = 0.70f;
float erosionInfluence = 0.65f;
float hydrologyInfluence = 0.65f;
float climateInfluence = 0.45f;
float organicMatterRate = 0.50f;
float alluvialDepositionStrength = 1.0f;
float rockExposureStrength = 1.0f;
float soilDepthScale = 1.0f;
std::array<float, 3> materialTint{{0.55f, 0.48f, 0.36f}};
void sanitize(); void fromJson(const geojson::Value&); geojson::Value toJson() const;
```
- `SurfaceFormationSample`:
```cpp
bool valid; float elevationMeters, slope, exposedRock, soilDepthMeters,
  soilFertility, moisture, wetness, organicMatter, alluvium, sand, gravel,
  clay, loam, forestSoilPotential, erosionDepthMeters, depositionHeightMeters;
SurfaceSubstrate substrate; std::array<float, kSurfaceSubstrateCount> materialWeights;
```
- `SurfaceFormationField`:
```cpp
SurfaceFormationField();
SurfaceFormationField(
    std::shared_ptr<const EnvironmentalField> environment,
    std::shared_ptr<const HydrologyField> hydrology,
    std::shared_ptr<const ErosionField> erosion,
    std::shared_ptr<const ClimateField> climate,
    const BoundingBox& bounds, float waterLevelMeters,
    const SurfaceFormationConfig& config);
bool valid() const;
const SurfaceFormationConfig& config() const;
const BoundingBox& bounds() const;
float waterLevelMeters() const; float cellStepMeters() const;
int gridWidth() const; int gridHeight() const; std::size_t cellCount() const;
bool sample(float x, float z, SurfaceFormationSample& out) const;
bool sampleCell(std::size_t cellIndex, SurfaceFormationSample& out) const;
bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);
float meanExposedRock() const; float meanOrganicMatter() const;
float meanAlluvium() const;
std::array<float, kSurfaceSubstrateCount> substrateCoverage() const;
std::size_t memoryBytes() const;
```
`sample()` clamps finite out-of-bounds XZ, rejects non-finite input, returns
normalized material weights summing to 1; `rebuildRegion()` recomputes cells
from source fields deterministically and preserves outside cells.

## Phase 12 providers

- `GeologicalExposureSample` (`GeologicalExposureSample.hpp`): valid,
  geologicalClass, soilClass, rockExposure, rockHardness, soilDepthMeters,
  geologicalLayerId.
- `GeologicalExposureProvider` (`GeologicalExposureProvider.hpp`):
  `sampleGeologicalExposure(x,z,elevationMeters,out)`.
- `EnvironmentalField` constructor adds optional final
  `const GeologicalExposureProvider* = nullptr`; also
  `attachGeologicalExposureProvider(provider)` clears cache. `geologicalExposureProvider()`
  accessor.
- `SurfaceFormationField` constructor adds optional final
  `const ErosionSampleProvider* erosionProvider = nullptr` (used instead of
  the concrete `ErosionField` when provided).


## Phase 13 hydrological landscape provider

- `HydrologicalLandscapeSample`: `valid`, `wetland`, `floodplain`, `delta`,
  `channel`, `surfaceMoisture`, `groundwaterDepthMeters`,
  `waterTableElevationMeters`, `saturatedSoil`,
  `seasonalWaterTableOffsetMeters`, `wetlandSuitability`, `floodExtent`,
  `floodDepthMeters`, `floodFrequency`, `floodplainSoil`,
  `alluvialThicknessMeters`, `sedimentDepositionMeters`,
  `pointBarDepositionMeters`, `deltaThicknessMeters`, `leveeHeightMeters`,
  `soilFertilityBoost`, `erosionSusceptibility`, `channelProximity`,
  `channelWidthMeters`, `bankErosion`, `waterRetention`, `drainage`,
  `lakeDepthMeters`, `deltaProgradationMeters`, `gravel/sand/silt/clayFraction`,
  `provenanceClass`, `provenanceLayerId`, `provenanceResistance`.
- `HydrologicalLandscapeProvider`:
  `bool sampleHydrologicalLandscape(float x, float z, float elevationMeters,
  HydrologicalLandscapeSample& out) const`.
- `EnvironmentalField` constructor adds optional final
  `const HydrologicalLandscapeProvider* = nullptr`; also
  `attachHydrologicalLandscapeProvider(provider)` clears cache.
- `SurfaceFormationField` constructor adds optional final
  `const HydrologicalLandscapeProvider* hydrologicalProvider = nullptr` after
  the optional `ErosionSampleProvider*`.
