# `src/world/erosion/` API

- `ErosionConfig`: enabled, seed, resolutionMeters, iterations,
  hydraulicErosion/thermalErosion/geologicalWeathering/multiScale/
  recalculateHydrology, regional bounds, erosion/hydraulic/thermal/weathering/
  sediment/deposition strengths, geologicalResistance, slopeStabilityThreshold,
  max erosion/deposition caps; `sanitize()`, `toJson()`, `fromJson()`.
- `ErosionSample`: valid, initial/final/delta height, erosion/deposition/net,
  hydraulic/thermal/thermalDeposition/weathering/riverIncision/alluvial/
  transport/deposited/resistance/rockExposure/soilDepth/slope/initialSlope/
  channel/hydrological influence, layer id, exposed bedrock, channelMember,
  depositionZone.
- `ErosionResistanceProvider`:
  `geologicalResistanceMultiplier(x,z) const`, `erosionRateScale(x,z) const`.
- `ErosionSampleProvider`: `sampleErosion(x,z,ErosionSample&) const`.
- `ErosionField : ErosionSampleProvider`:
  `ErosionField()`;
  `ErosionField(shared_ptr<const HeightFunction>, const EnvironmentalField*,
  const HydrologyField*, bounds, waterLevel, const ErosionConfig&,
  const ErosionResistanceProvider* = nullptr)`;
  `valid/config/bounds/waterLevel/cellStep/gridWidth/gridHeight/cellCount`;
  `sample(x,z,ErosionSample&)`, `sampleErosion(...)`, `sampleCell(index,out)`;
  `originalHeightAt/erodedHeightAt/heightDeltaAt/originalHeights/erodedHeights`;
  `iterationsCompleted/simulationMs/totalEroded/Deposited/Exported volumes/
  heightMassBalanceError/sedimentAccountingError/changedBounds/changedCellCount/memoryBytes`.
- `ErodedTerrainSurface : HeightFunction, SignedDistanceFunction`:
  constructor `(baseHeight, baseDistance, shared_ptr<const ErosionField>,
  mapBounds, columnStepMeters)`; `valid/hasBakedGrid/grid/field/
  baseHeightFunction/maxBakedSlope/gridNodeCount/memoryBytes`,
  `getHeightAt`, `distance`, `isInfinite`, `check`, `isContained`.
