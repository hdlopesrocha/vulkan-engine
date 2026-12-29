# `src/world/hydrology/` API

All public types own their header; exact field lists are in those headers.

## Phase 5 static hydrology

- `HydrologyConfig`: enabled/seed/resolutionMeters/flowAlgorithm/depressionMode/
  flowExponent/minChannelContributingAreaMeters2/headwaterThreshold/
  riverWidthScale/riverWidthGrowth/headwaterWidthMeters/minRiverWidthMeters/
  maxRiverWidthMeters/confluenceWidening/lakeSensitivity/wetlandSensitivity/
  moistureInfluenceDistance/geologicalInfluenceStrength/erosionInfluenceStrength/
  coastalMarginMeters/paintRivers/stampLakes/maxRenderedLakes/
  maxPaintedRiverSegments; `sanitize()`, `toJson()`, `fromJson()`.
- `HydrologyFlowAlgorithm`, `HydrologyDepressionMode`, `HydrologyFlowDirection`
  (`East..NorthEast, Outlet`), `HydrologyChannelClass`
  (`HeadwaterStream, Stream, Tributary, River, MainRiver, Distributary, Count`),
  `HydrologyLakeClass`, `HydrologyWetnessClass`: names, keys/parsers and
  `hydrologyFlowDirectionOffset(dir)`.
- `HydrologySample`, `HydrologyRiverPoint`, `HydrologyRiverSegment`,
  `HydrologyLake`, `HydrologyRoadImpact`, `HydrologyRunoffInput`: POD/data
  records including river geometry/links/hydraulic fields and lake
  shapes/volumes/outlets.
- `HydrologyField`:
  - constructor `(shared_ptr<const HeightFunction>, const EnvironmentalField*,
    bounds, waterLevelMeters, HydrologyConfig, const HydrologyRunoffInput* = nullptr)`;
  - `valid()`, `config()`, `bounds()`, `cellStepMeters()`, `gridWidth/Height()`,
    `cellCount()`, `sample(x,z,out)`, `sampleCell(index,out)`,
    `traceDownstream()`, `traceUpstream()`, `rivers()`, `lakes()`,
    `riverSegmentById(id)`, `lakeById(id)`, `memoryBytes()`;
  - `analyzeLinearFeatures(...)`.
- `HydrologyWaterStamp.hpp`: free functions `paintHydrologyRivers(...)` and
  `stampHydrologyLakes(...)` returning stamped element counts, reusing
  `PaintSignedDistanceOperation`/`RiverPaintBrush`/transparent prism
  operations.

## Phase 13 dynamic evolution

- `HydrologyEvolutionConfig`: enabled/seed/resolutionMeters/
  channelSampleSpacingMeters/simulationYears/timeStepYears/maxSteps/
  seasonalFloodPhase/regionalUpdateEnabled/region bounds/riverMigration/
  migrationRate/migrationErosionIntensity/cutoffThresholdMeters/
  meanderCurvatureGain/erosionIntensity/rockResistanceScale/
  upliftRateMetersPerYear/waterfallSlopeThreshold/waterfallRetreatRate/
  useExistingErosionSolver/erosionIterationsPerStep/sedimentTransport/
  sedimentDeposition/grainSizeSorting/grainSortingStrength/floodFrequency/
  floodplainDeposition/leveeFormation/floodplainSoilFormation/
  seasonalFlooding/channelCapacityScale/floodDepthScale/lakeEvolution/
  lakeSedimentFilling/wetlandFormation/groundwaterStrength/
  groundwaterDepthScale/seasonalWaterTableAmplitude/deltaDevelopment/
  coastalRedistribution/preset; `sanitize()`, `effectiveStepCount()`,
  `effectiveTimeStepYears()`, `toJson()`, `fromJson()`.
- `HydrologyLandscapePreset` (`MeanderingPlain, MountainValley,
  SedimentaryBasin, RiverDelta, CoastalShelf, AridCanyon, Count`):
  `hydrologyLandscapePresetName/Key/FromKey`,
  `applyHydrologyLandscapePreset(config, preset)`, `kHydrologyLandscapePresetCount`.
- `HydrologySedimentGrain` (`Gravel, Sand, Silt, Clay, Count`),
  `kHydrologySedimentGrainCount`, `hydrologySedimentGrainName`.
- `HydrologySedimentSample`: valid/concentration/transportCapacity/
  suspendedLoad/depositionThicknessMeters/erosionDepthMeters/
  pointBarThicknessMeters/floodDepositThicknessMeters/
  deltaDepositThicknessMeters/lakeDepositThicknessMeters/grainFractions[4]/
  provenanceClass/provenanceLayerId/provenanceResistance.
- `HydrologySedimentBudget`: erodedVolumeMeters3/depositedVolumeMeters3/
  exportedVolumeMeters3/remainingSuspendedVolumeMeters3/
  importedSedimentVolumeMeters3/balanceErrorMeters3/channelDepositionMeters3/
  floodDepositionMeters3/pointBarDepositionMeters3/deltaDepositionMeters3/
  coastalRedistributionMeters3/lakeDepositionMeters3/bankErosionMeters3/
  channelIncisionMeters3/existingSolverErodedMeters3/
  existingSolverDepositedMeters3/existingSolverExportedMeters3.
- `HydrologyEvolutionSample`: valid/elevation/initial elevation/channel flag/
  width/depth/migration/accumulation/flowDirection/discharge/slope/stream
  power/sediment concentration+load/erosion/deposition/point-bar/flood/delta/
  lake thicknesst/alluvial thickness/flood extent+depth+frequency/floodplain
  extent+soil/levee/groundwater depth/water table/saturation/seasonal table
  offset/wetland suitability/soil moisture/retention/drainage/lake depth+level/
  delta thickness+progradation/lake/wetland/delta/floodplain/waterfall flags/
  channel/lake/delta ids/grainFractions/provenance class/layer/resistance.
- `HydrologyEvolutionHistoryEntry`: step/time/flood area+mean depth/wetland+
  lake+delta area/mean groundwater depth/max migration/max progradation/
  active channels/oxbows/active waterfalls/max retreat/eroded/deposited/
  exported/balance error.
- `HydrologyLakeStatus` (`Lake, Oxbow, Filling, Wetland, Drained, Filled,
  Count`) + `hydrologyLakeStatusName`; `HydrologyLakeState`: id/source lake id/
  watershed/outlet/status/center/waterLevel/spillElevation/bedElevation/
  maxDepth/area/volume/sedimentThickness/inflow/outflow/initial values/
  shorelineMigration/closedBasin/oxbow/sourceLabel/shoreline/cells.
- `HydrologyWaterfall`: id/channelId/pointIndex/position/crest/base/drop/
  initialDrop/retreatMeters/retreatAccumulatorMeters/sourceResistance/
  geologicalLayerId/active/formationStep.
- `HydrologyDeltaLobe`: id/channelId/mouthCell/mouth/direction/radius/thickness/
  volume/progradation/active/formationStep/initialWaterLevel/sourceLakeId/
  provenanceClass/distributaryIds.
- `HydrologyEvolutionInput`: borrowed `climate`, `environment`,
  `initialHydrology`, `geologicalState` pointers + `hydrologyConfig`,
  `environmentConfig`, `erosionConfig`, `climateConfig`, `waterLevelMeters`.
- `HydrologyEvolutionProgress`: valid/running/paused/cancelled/failed/step/
  totalSteps/timeYears/season/progress/process/message.
- `HydrologyEvolutionResult`: valid/`shared_ptr<const HydrologyEvolutionField>`
  field/completedSteps/simulationMs/error.
- `HydrologyEvolutionField : HydrologicalLandscapeProvider,
  ErosionSampleProvider`:
  - accessors `valid`, `config`, `bounds`, `cellStepMeters`, `gridWidth/Height`,
    `cellCount`, `waterLevelMeters`, `simulationYears`, `stepsCompleted`,
    `totalSteps`, `effectiveTimeStepYears`, `initialHeights`, `heights`,
    `channels`, `lakes`, `waterfalls`, `deltas`, `history`, `sedimentBudget`;
  - `heightAt(x,z)`, `sample(x,z,HydrologyEvolutionSample&)`,
    `sampleSediment(x,z,HydrologySedimentSample&)`,
    `sampleHydrologicalLandscape(x,z,elevation,HydrologicalLandscapeSample&)`,
    `sampleErosion(x,z,ErosionSample&)`, `memoryBytes()`.
- `HydrologyEvolutionSimulator`:
```cpp
bool initialize(const HydrologyEvolutionConfig&, shared_ptr<const HeightFunction> initialTerrain,
                const BoundingBox&, const HydrologyEvolutionInput& = {});
bool initialized() const;
bool simulate(const std::atomic<bool>* cancel = nullptr,
              const std::function<void(const HydrologyEvolutionProgress&)>& progress = {});
bool step();
bool simulateToStep(int stepIndex, cancel = nullptr, progress = {});
void pause(); void resume();
bool paused() const; bool complete() const; bool cancelled() const;
int currentStep() const; int totalSteps() const;
double effectiveTimeStepYears() const;
const std::string& lastError() const;
bool reset(); bool replay(cancel = nullptr, progress = {});
bool createCheckpoint(const std::string& name = "manual");
bool restoreCheckpoint(const std::string& name);
bool removeCheckpoint(const std::string& name);
std::vector<std::string> checkpointNames() const;
HydrologyEvolutionResult result() const;
```
- `HydrologyEvolvedTerrainSurface : HeightFunction, SignedDistanceFunction`:
  constructor `(baseHeight, baseDistance, shared_ptr<const
  HydrologyEvolutionField>, mapBounds, columnStepMeters)`; `valid()`, `field()`,
  `baseHeightFunction()`, `grid()`, `maxBakedSlope()`, `getHeightAt(x,z)`,
  `distance(p)`, `isInfinite()`, `check(cube)`, `isContained(cube)`,
  `rebuildRegion(minX,minZ,maxX,maxZ)`, `memoryBytes()`.
- `HydrologyEvolutionDebugChannel` (`RiverDischarge, ChannelMigration,
  FloodExtent, SedimentConcentration, Deposition, Erosion, Groundwater,
  LakeDepth, DeltaEvolution, Wetlands, Waterfalls, AlluvialProvenance, Count`),
  `kHydrologyEvolutionDebugChannelCount`, `hydrologyEvolutionDebugChannelName`,
  `HydrologyEvolutionDebugMap::render(field, channel, resolution, rgbaPixels)`.

## Provider interfaces (`src/world/environment/`)

- `HydrologicalLandscapeSample`: valid/flags/moisture/groundwater/water table/
  saturation/seasonal offset/wetland/flood/alluvial/point bar/delta/levee/
  fertility boost/erosion susceptibility/channel proximity+width/bank erosion/
  retention/drainage/lake depth/delta progradation/grain fractions/provenance.
- `HydrologicalLandscapeProvider::sampleHydrologicalLandscape(x,z,elevation,out)`.
