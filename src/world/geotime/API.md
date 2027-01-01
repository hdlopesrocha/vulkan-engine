# `src/world/geotime/` API

All public types live in their own headers; enum helpers/name tables live with
their owning enum. Exact field lists are in the headers.

## Time, events and timeline

- `enum class GeologicalTimeUnit : std::uint8_t { Years, ThousandYears, MillionYears, Count }`
  - `geologicalTimeUnitName`
- `GeologicalTime` (`GeologicalTime.hpp`): `double value`, `unit`,
  `years()`, `thousandYears()`, `millionYears()`, `inUnit(unit)`, `format()`,
  static `fromYears/fromThousandYears/fromMillionYears/toYears`.
- `enum class GeologicalInfluenceShape : std::uint8_t { WholeMap, Circle, Ellipse, Band, Count }`
  - `geologicalInfluenceShapeName/Key/FromKey`.
- `GeologicalSpatialInfluence`: `shape`, `centerX/Z`, `radiusX/Z`,
  `orientationDegrees`, `edgeSoftness`; `sanitize()`,
  `weightAt(x,z,bounds)`, `toJson()`, `fromJson()`.
- `enum class GeologicalEventType : std::uint8_t { TectonicUplift, TectonicSubsidence, MountainBuilding, Folding, Faulting, Sedimentation, Compaction, HydraulicErosion, ThermalErosion, Weathering, RiverIncision, Glacial, SeaLevelChange, Volcanic, Count }`
  - `kGeologicalEventTypeCount`, `geologicalEventTypeName/Key/FromKey`,
    `geologicalEventUsesErosionSolver`, `geologicalEventProducesLayer`.
- `enum class GeologicalDepositType : std::uint8_t { InitialSubstrate, Sedimentary, Alluvial, Sand, Gravel, Volcanic, GlacialTill, CoastalSediment, Weathered, Count }`
  - `kGeologicalDepositTypeCount`, `geologicalDepositTypeName/Key/FromKey`,
    `geologicalClassForDeposit`, `geologicalDepositMaterialKey`,
    `surfaceSubstrateForDeposit`, `geologicalDepositResistance`.
- `enum class GeologicalFoldStyle : std::uint8_t { Anticline, Syncline, Count }`
  - `geologicalFoldStyleName/Key/FromKey`.
- `enum class GeologicalFaultType : std::uint8_t { Normal, Reverse, StrikeSlip, Count }`
  - `geologicalFaultTypeName/Key/FromKey`.
- `GeologicalFold`: id/sourceEventId/style/center/wavelength/amplitude/
  orientation/phase/extent/sharpness; `sanitize()`, `displacementAt(x,z)`,
  `envelopeAt(x,z)`, `axisDirection()`.
- `GeologicalFault`: id/sourceEventId/type/origin/strike/length/throw/zoneWidth/
  strikeSlip/dip; `sanitize()`, `signedPerpendicularDistance(x,z)`,
  `alongFaultMeters(x,z)`, `zoneWeightAt(x,z)`,
  `verticalDisplacementAt(x,z)`, `horizontalShearAt(x,z)`,
  `fractureIntensityAt(x,z)`.
- `GeologicalEvent`: id/label/type/startTimeYears/durationYears/enabled/
  intensity/seed/dependencies/influence + typed parameters for tectonics,
  folding, faulting, sedimentation/compaction, volcanism, glaciation, sea
  level/coast and existing `ErosionField` controls (`erosionIterations`,
  strengths, caps, `rockResistanceScale`, `erosionRateScale`);
  `sanitize()`, `endTimeYears()`, `validate(error)`, `toJson()`,
  `fromJson(node)`.
- `enum class GeologicalPreset : std::uint8_t { AncientMountainRange, YoungUpliftedMountains, ErodedPlateau, GlacialAlpineLandscape, VolcanicRegion, SedimentaryBasin, RiverCarvedCanyon, CoastalLandscape, Count }`
  - `kGeologicalPresetCount`, `geologicalPresetName/Key/FromKey`,
    `applyGeologicalPreset(config, preset)`.
- `GeologicalTimelineConfig`: `enabled`, `seed`, `startAgeMa`, `endAgeMa`,
  `resolutionMeters`, `waterLevelMeters`, `initialSubstrateThicknessMeters`,
  `substrateResistance`, `checkpointIntervalYears`, `maxCheckpoints`,
  `simulationSpeed`, `fallbackTemperatureC`, `preset`, `events`;
  `sanitize()`, `durationYears()`, `ageMaAtElapsed(elapsed)`,
  `elapsedYearsAtAgeMa(ageMa)`, `validate(error)`, `toJson()`, `fromJson()`.

## State and samples

- `GeologicalLayer`: id/name/sourceEventId/depositType/material/
  depositionTimeYears/depositionAgeMa/dip/strike/compactionFactor/resistance/
  unconformityBelow/thickness/initialThickness grids.
- `GeologicalLayerSample`: exposedAtSurface/layerId/name/sourceEventId/
  depositType/material/depositionAgeMa/top/bottom/thickness/initial thickness/
  compaction/dip/strike/resistance/unconformityBelow/eroded.
- `GeologicalColumnSample`: valid/x/z/surface/initial/water/sea level/depth/
  substrate top/bottom/projected total deposit/current resistance/weathering/
  current deposit/material/layer id/layers.
- `GeologicalSample`: valid/elevations, uplift/subsidence/folding/fault/
  erosion/deposition/hydraulic/thermal/weathering/river incision/glacial
  erosion/deposition/moraine/glacier thickness/extent/coastal erosion/
  deposition/volcanic/fracture/resistance/rate scale/exposed rock/hardness/soil/
  sediment/total deposit/sea level/water depth/flooded/surface layer, deposit
  and material/layer count.
- `GeologicalSeaLevelRecord`: elapsedTimeYears/ageMa/seaLevelMeters/sourceEventId.
- `GeologicalEventRecord`: id/label/type/start/duration/appliedFraction/
  enabled/seed/impactedCells/height delta bounds/uplift, subsidence, eroded,
  deposited volumes/glacier extent area/final sea level/created layer or
  structure/message; `toJson()`.
- `GeologicalState : ErosionResistanceProvider, ErosionSampleProvider, GeologicalExposureProvider`:
  grid/bounds/step/water/sea-level/time/age getters; read-only field getters
  (`initialHeights`, `heights`, uplift/subsidence/folding/faultDisplacement,
  erosion/deposition/hydraulic/thermal/weathering/riverIncision/glacial/
  moraine/glacier extent+thickness/coastal/volcanic/resistance/rate/exposed/
  soil/sediment); layer/fold/fault/event/sea-level history getters;
  `heightAt(x,z)`, `sample(x,z,GeologicalSample&)`,
  `sampleColumn(x,z,GeologicalColumnSample&,bottomOffset=256)`,
  `sampleAtElevation(x,z,elevation,GeologicalLayerSample&)`,
  `resistanceAt(x,z)`, `fractureIntensityAt(x,z)`, `memoryBytes()`,
  `geologicalResistanceMultiplier/erosionRateScale/sampleErosion/
  sampleGeologicalExposure`, `maxHeightDifference`, `sameLayers`.
- `GeologicalStateComparison`: valid/ages/max/mean/signed mean height diff/
  max erosion/glacier/river-incision/soil-depth diff, mean resistance diff,
  sea-level diff/identical stratigraphy/layer counts; `compareGeologicalStates(a,b)`.

## Simulation and surface

- `GeologicalSimulationInputs`: borrowed `environment`, `climate`, `hydrology`
  pointers + `hydrologyConfig`, `environmentConfig`, `erosionConfig`.
- `GeologicalSimulationProgress`: valid/running/paused/cancelled/failed/
  completed/total events/current event id+type/progress/elapsed/age/message.
- `GeologicalTimeMachine`:
```cpp
bool initialize(const GeologicalTimelineConfig&, std::shared_ptr<const HeightFunction> initialTerrain,
                const BoundingBox&, const GeologicalSimulationInputs& = {});
bool simulate(const std::atomic<bool>* cancel = nullptr, progressCallback = {});
bool stepEvent();
bool simulateToAgeMa(double ageMa, cancel = nullptr, progress = {});
bool simulateToElapsedYears(double elapsedYears, cancel = nullptr, progress = {});
bool reset(); bool replay(cancel = nullptr, progress = {});
void pause(); void resume();
bool createCheckpoint(const std::string& name = "manual");
bool restoreCheckpoint(const std::string& name);
bool removeCheckpoint(const std::string& name);
bool setEventEnabled(const std::string& id, bool enabled);
bool setEventIntensity(const std::string& id, float intensity);
GeologicalEvolutionResult result() const;
std::vector<GeologicalEvent> scheduledEvents() const;
// initialized/config/inputs/bounds/initialState/state/eventCount/nextEventIndex/
// complete/paused/cancelled/lastError/checkpoints accessors.
```
- `GeologicalCheckpoint`: name/elapsedTimeYears/ageMa/nextEventIndex/
  automatic/state.
- `GeologicalEvolutionResult`: valid/initialState/finalState/checkpoints/
  total+completed events/simulationMs/initialStateMemoryBytes/error;
  `findCheckpoint(name)`.
- `GeologicalEvolvedTerrainSurface : HeightFunction, SignedDistanceFunction`:
  constructor `(baseHeight, baseDistance, shared_ptr<const GeologicalState>,
  mapBounds, columnStepMeters)`; `valid()`, `state()`, `baseHeightFunction()`,
  `grid()`, `maxBakedSlope()`, `getHeightAt`, `distance`, `isInfinite`,
  `check`, `isContained`, `rebuildRegion(minX,minZ,maxX,maxZ)`,
  `memoryBytes()`.

## Visualization

- `GeologicalCrossSectionSettings`: start/end XZ, min/max elevation, pixel
  width/height, showWater/showSurfaceLine/showStructures; `sanitize()`.
- `GeologicalCrossSection`: static `render(state, settings, rgbaPixels)`,
  `sampleColumn(state,x,z,out)`.
- `enum class GeologicalDebugChannel : std::uint8_t { Elevation, TectonicUplift, TectonicSubsidence, Folding, Faulting, ErosionDepth, DepositionThickness, SedimentThickness, Weathering, StrataAge, SurfaceMaterial, GlacierExtent, GlacierThickness, CoastalErosion, CoastalDeposition, VolcanicDeposit, SeaLevelShoreline, Resistance, BedrockRockType, Porosity, Permeability, WeatheringSusceptibility, RiverIncision, SoilDepth, Drainage, Count }`
  - `kGeologicalDebugChannelCount`, `geologicalDebugChannelName`.
- `GeologicalDebugMap`: static `render(state, channel, resolution, rgbaPixels)`.


## Phase 13 additions

- `GeologicalState::applySurfaceDeltaField(const BoundingBox& deltaBounds,
  int deltaCols, int deltaRows, const std::vector<float>& deltaMeters,
  const std::string& sourceId, GeologicalDepositType depositType)` — applies
  external dynamic hydrological height deltas (bilinearly sampled) to strata,
  heights, erosion/deposition fields, exposure and event records; returns
  false on invalid state/grids/bounds.


## Task 28 additions

- `enum class GeologicalRockType : uint8_t { Granite, Limestone, Sandstone, Shale, Basalt, Metamorphic, UnconsolidatedSediment, Count }`; `kGeologicalRockTypeCount`, `geologicalRockTypeName/Key/FromKey`.
- `GeologicalRockProperties`: `rockType`, `relativeAgeRank`, `rockStrength`, `porosity`, `permeability`, `weatheringSusceptibility`, `fractureDensity`, `sedimentCharacter`, `erosionResistance`, `waterRetention`, `drainage`, `materialClass`.
- `GeologicalRockCatalog`: `properties(type)`, `presetByKey(key)`, `materialKey(type)`, `rockTypeForDeposit(deposit)`, `propertiesForDeposit(deposit, overrideType, hasOverride)`.
- `GeologicalRockSample`: `valid`, `properties`, `geologicalLayerId`, `elevationMeters`, `thicknessMeters`, `soilDepthMeters`, `weatheringPotential`, `drainage`, `waterRetention`.
- `GeologicalRockPropertiesProvider`: `sampleRockProperties(x,z,elevation,out)`.
- `GeologicalWeatheringModel`: static `weatheringPotential(rock, fracture, precipitation, temperatureVariation, wetDryCycles, slope, exposure)`, `sedimentReleaseFraction(rock, weathering)`, `soilFormationFraction(rock, weathering, waterRetention)`.
- `GeologicalSedimentBudget`: `valid`, `cellAreaMeters2`, `erodedVolumeMeters3`, `weatheredVolumeMeters3`, `transportedVolumeMeters3`, `depositedVolumeMeters3`, `retainedTemporaryStorageMeters3`, `exportedVolumeMeters3`, `approxMassBalanceErrorMeters3`, `eventErodedVolumeMeters3`, `eventDepositedVolumeMeters3`, `eventCount`.
- `GeologicalRegionProfile`: nested `LayerSummary`; fields `valid`, `bounds`, `cells`, `dominantRockType`, elevation/uplift/subsidence/folding/fault/resistance/porosity/permeability/weathering means, `foldCount`, `faultCount`, `eventCount`, `layers`; `memoryBytes()`.
- `GeologicalState` additions: `sampleRockProperties(...)`, `sedimentBudget()`, `regionProfile(region)`; sample structs add `rockProperties`/`currentSurfaceRockProperties`/`surfaceRockProperties`.
- `GeologicalTimelineConfig`: `substrateRockType`.
- `GeologicalDebugChannel` adds `BedrockRockType`, `Porosity`, `Permeability`, `WeatheringSusceptibility`, and Task 29 validation channels `RiverIncision`, `SoilDepth`, `Drainage` (all backed by actual `GeologicalState` samples).
- `GeologicalTimeMachine`: `setMemoryBudgetController`, `memoryBudgetController`, `memoryUsageBytes`, `lastBudgetDiagnostic`.

## Task 29 additions

- `GeologicalTimePoint` (`GeologicalTimeTicks`, `kGeologicalTimeTicksPerYear = 1000`): `fromTicks/fromYears/fromMillionYears`, `ticks/years/millionYears/valid/format`, arithmetic/comparison operators, `interpolate(a,b,t)`.
- `GeologicalEpochMarker`: `id/name/time/description`.
- `GeologicalHistoryDelta`: `eventId/label/type/startTime/endTime/recordedAt/region/hasRegion/impactedCells/min/maxHeightDelta/uplift,subsidence,eroded,deposited volumes/createdLayerId/createdStructureId`; `memoryBytes()`.
- `GeologicalHistoryCheckpoint`: `name/time/ageMa/nextEventIndex/automatic/resumable/initial/state/generation`; `stateBytes()`.
- `GeologicalHistoryRegion`: `id/bounds/branchId/time/reconstructible/generation/profile`; `memoryBytes()`.
- `GeologicalHistoryTimeline`:
  - nested `BranchInfo`, `EvaluationResult`.
  - `setMemoryBudgetController`, `memoryBudgetController`, `initialize(config, terrain, bounds, inputs={}, error=nullptr)`, `initialized`, `rootConfig`, `bounds`, `lastError`, `lastBudgetDiagnostic`.
  - time: `duration`, `timeFromAgeMa`, `ageMaFromTime`, `currentTime(branch)`, `currentState(branch)`.
  - epochs: `addEpochMarker`, `epochMarkers`, `findEpochMarker`, `epochNameAt`.
  - events: `events(branch)`, `setEventEnabled(branch,id,enabled)`, `setEventIntensity(branch,id,intensity)`, `addEvent(branch,event,error)`, `removeEvent(branch,id)`, `deltas(branch)`.
  - branches: `createBranch(id,parent,forkTime,error)`, `deleteBranch(id,error)`, `hasBranch`, `branches`, `rootBranchId`.
  - checkpoints: `createCheckpoint(branch,name,automatic=false,error)`, `removeCheckpoint(branch,name)`, `checkpoints(branch)`.
  - evaluation: `evaluateAt(branch,time,cancel=nullptr,progress={})`, `evaluateAtAgeMa(branch,ageMa,cancel,progress)`.
  - regions: `eventsAffectingRegion(branch,region)`, `regionProfileAt(branch,time,region,cancel=nullptr)`, `regionHistoryCount`.
  - diagnostics/memory: `memoryUsageBytes`, `checkpointMemoryBytes(branch)`, `regionCacheMemoryBytes`, `historyStorageBytes`, `evaluationCount`, `replayEventsTotal`, `checkpointsUsedTotal`.
  - serialization: `serializeHistory()`, `restoreHistory(document,terrain,bounds,inputs={},error=nullptr)`.
- `GeologicalTimeMachine::simulateFromStateToElapsedYears(baseState, startEventIndex, elapsedYears, cancel=nullptr, progress={})`.
- `GeologicalHistoryDiagnostics` (`GeologicalHistoryDiagnostics.hpp/.cpp`): `valid`, `budgetDenied`, `error`, `lines`, `text()`; free function `buildGeologicalHistoryDiagnostics(config, initialTerrain, bounds, inputs, MemoryBudgetController* budget)` runs the real `GeologicalHistoryTimeline` API (epochs, forward/backward random access, repeated-timestamp determinism, checkpoint-assisted vs scratch reconstruction, branching/isolation/deletion, region cache/chunk boundary continuity, initial-vs-final terrain/river/soil/resistance comparison, rock/soil/exposure response, cancellation, serialization round-trip and memory accounting) and returns a compact runtime diagnostic summary. Used by the env-gated Open World validation overlay; all temporary states are released before return.
