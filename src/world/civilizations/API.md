# `src/world/civilizations/` API

One public type per header; Vulkan-free (except `ArchitectureLabScene`, which
only uses the generic SceneContentBuilder/ModelDocument/Document APIs).

- `ArchitecturalMaterialRole`: `StoneWall`, `Whitewash`, `Plaster`,
  `AdobeEarth`, `RoofTile`, `RoofSlate`, `Thatch`, `Timber`, `TimberFloor`,
  `Paving`, `StoneTrim`, `Glass`, `Metal`, `Azulejo`, `DarkStone`,
  `ModernConcrete`, `Hedge`, `Lawn`, `Water`, `FlowerBed`; `architecturalMaterialRoleName/FromName`,
  `architecturalMaterialBase(role)`, `architecturalMaterialHsv(role, h,s,v)`,
  `architecturalMaterialRoleForHistorical(id, whitewashed, volcanic)`.
- `ArchitecturalPrimitive`: `ShapeKind { Box, RoundedBox, Cylinder, Prism,
  Pyramid, Torus, Capsule, Ellipsoid }`, `Operation { Add, Cut }`, material, center,
  size, cornerRadius, rotationDeg, tileSize, simplifier, group, label;
  `boundsMin()`, `boundsMax()`, `valid()`, `materialName()`,
  `toModelOperation(materialKey)`, JSON codec.
- `ArchitecturalPlan`: typology/style/region/period ids, title, seed,
  primitives, rooms, openings, materialIds, provenance, warnings;
  `boundsMin()`, `boundsMax()`, `floorArea()`, `primitiveCount()`,
  `contentHash()`, `toJson()/fromJson()`, `serialize()`,
  `toModelDocumentJson()`, `serializeModelDocument()`.
- `ResidentialRoom`: `Function { Living, Kitchen, Bedroom, Hall, Stable,
  Storage, Cellar, Workshop, Shop, Chapel, Courtyard, Byre, Attic, Bath,
  Service }`, id/name/bounds/floor/openToSky; `area()`, `valid()`, JSON.
- `ResidentialOpening`: `Kind { Door, Window, Archway, Shutter, ShopFront }`,
  `WallSide { North, South, East, West, Interior }`, center, width, height,
  wallThickness, shutters, lattice, arched, interiorAlongX, sillHeight; JSON.
- `ArchitecturalValidationIssue` / `ArchitecturalValidationReport`:
  issue severity/code/message/subject, `valid()`, `errorCount()`,
  `warningCount()`, `addError/Warning/Info()`, `append()`, JSON.
- `ArchitecturalComponents`: static `addBox/addPrism/addPyramid/addCylinder`,
  `openingCutSize`, `cutOpening`, `addOpeningCut(plan, opening, style)`,
  `addOpeningDetails`, `addOpeningDetailsEx(plan, opening, profile[, params])`,
  `addOpeningAssembly(plan, opening, profile[, params])`, `addRoof`,
  `addChimney`, `addExternalStoneStair`, `addBalcony`, `addVeranda`,
  `addHearth`, `addInteriorStair`, `addColumnRow` (legacy and
  order/capitalRole/id overload), `addEspigueiro`, `addOutbuildingWing`,
  `addEira`, `addCistern`, `addAzulejoBench`, `addFountainBasin`,
  `addHalfTimbering`.
- `ArchitecturalComponents` TASK A3 family API (nested POD parameter structs
  and `Emission { firstIndex, primitiveCount, warningCount, valid() }`):
  `FoundationParams`/`addFoundation`, `FloorParams`/`addFloorSlab`,
  `ThresholdParams`/`addThreshold`, `WallParams`/`addWall`,
  `WallCornerParams`/`addWallCorner`/`addWallIntersection`/`addWallEnd`,
  `OpeningParams`/`addOpeningCut`/`addOpeningDetailsEx`/`addOpeningAssembly`,
  `ArchParams`/`addArch`, `ArcadeParams`/`addArcade`, `PortalParams`/
  `addPortal`, `ColumnParams`/`addColumn`/`addPilaster`/`addPier`,
  `RoofParams`/`addRoofAssembly(plan, params, float* outRise = nullptr)`,
  `StairParams`/`addStair`, `FacadeParams`/`addFacadeComposition`,
  `OrnamentParams`/`addOrnament` plus `addCornice`/`addStringCourse`/
  `addMoulding`/`addFrieze`/`addStoneBand`/`addAzulejoPanel`/`addFinial`/
  `addRoofEdge`/`addPortalOrnament`, `archFits(kind, width, height)`, and
  `addComponentWarning(plan, component, message)`. Components append ordered
  primitives with stable hierarchical group/label metadata, return `Emission`
  and write invalid-parameter diagnostics to `plan.warnings`.
- `ArchitecturalComponentStyle` (`ArchitecturalComponentStyle.hpp`): enums
  `ArchKind { Flat, Semicircular, Pointed, Segmental, Horseshoe }`,
  `ColumnOrder { None, Tuscan, Doric, Ionic, Corinthian, Composite,
  Romanesque, Gothic, Manueline, Baroque, Islamic, TimberFrame }`,
  `CorniceStyle { Plain, Classical, Romanesque, Gothic, Manueline, Baroque,
  Islamic, Modern }`; fields `arch`, `column`, `cornice`, `deepReveals`,
  `pilasters`, `quoins`, `stringCourses`, `azulejoPanels`, `doubleDoors`,
  `framedWindows`, `revealDepth`, `ornamentDensity`; inline name helpers
  `architecturalArchKindName`/`architecturalColumnOrderName`/
  `architecturalCorniceStyleName`. Populated into both existing profiles by
  their existing style catalogs (single style source of truth).
- `ArchitecturalStyleProfile`: `RoofForm { Gable, Hip, CrossGable,
  FlatTerrace, SteepThatch, GableWithWing }`, `ChimneyForm { None,
  SimpleStone, Alentejo, Algarve, Madeira }`, `ShutterForm { None, Wooden,
  Lattice }`, `PlanForm { LinearSingleStorey, TwoStoreyNorthern, Courtyard,
  RomanDomus, AlentejoWing, AlgarveTerrace, MadeiraAframe, HalfTimberedHall,
  RenaissanceSymmetric }`, `StairForm { None, Interior, ExternalStone }`,
  material roles, feature flags, dimension/proportion ranges and
  `ArchitecturalComponentStyle componentStyle`.
- `ArchitecturalStyleCatalog`: `resolve(db, styleId, regionId, typologyId,
  periodId)`, `regionalVariants()`, `supportedStyles()`.
- `ResidentialBuildingConfig`: typology/style/period/region/culture/year/seed,
  floors/width/depth/wallThickness/roofPitch/roofType overrides, detailLevel,
  includeInterior/includeOutbuilding/allowSpeculative; JSON codec.
- `ResidentialBuilding`: config, profile, plan, validation, resolved
  style/period/region/year and evidence level; `valid()`.
- `ResidentialBuildingGenerator`: `generate(db, config, error)`,
  `resolveYear(db, config, style)`.
- `ArchitecturalValidator`: `validate(db, config, profile, plan, year)`;
  TASK A3 geometry validation adds stable metadata, opening record↔cut
  width/height/through-wall checks, column base/shaft/capital continuity and
  support, and stair step/landing elevation/continuity checks.
- `ReligiousArchitectureValidator`: same TASK A3 geometric relationship checks
  plus portal cut/jamb/head/door-leaf coherence.
- `tests/fixtures/historical_city_baseline_v2.json`: regenerated 68-case A3
  generator/lab baseline consumed by `test_building_program` (v1 archived).
- `ArchitecturalVariation`: deterministic SplitMix64 streams
  (`nextU64`, `unit`, `range`, `rangeInt`, `chance`, static `mix`).
- `ArchitectureLabRecipe`: `kSceneKind = "architecture-lab"`, entries,
  spacingMeters, includeGround; JSON codec.
- `ArchitectureLabScene`: `SceneContentBuilder::loadScene(...)`, `error()`,
  `combinedPlan()`; reads `sceneConfiguration.architectureLab`, generates
  buildings, combines with ground slab, exports `.vkmodel` and stamps via
  `ModelDocument::stamp`.

## Test

`scripts/test_residential_architecture.sh` compiles/runs
`tests/residential_architecture_test.cpp` (96 checks, 0 failures).
`ArchitectureLabScene.cpp` is excluded from the CPU test binary because it
links the scene/ModelDocument stack; it is syntax-checked with g++ and wired
into `SceneDocumentScene` for the normal build.

## Religious architecture

- `ReligiousTradition`: `Catholic`, `Orthodox`, `Protestant`, `Islamic`,
  `Jewish`, `Other`; `religiousTraditionName/FromName`.
- `ReligiousBuildingConfig`: typologyId, styleId, periodId, regionId,
  cultureIds, tradition, year, seed, towers, naveBays, aisles, transept,
  choir, dome, monastery, cloister, crypt, width, length, naveHeight,
  decorationDensity, detailLevel, includeInterior; JSON codec.
- `ReligiousArchitectureProfile`: planKind (Chapel, RomanesqueParish,
  GothicCathedral, ManuelineChurch, BaroqueChurch, OrthodoxCrossInSquare,
  MudejarChurch, ItalianRenaissanceChurch, MonasteryComplex,
  MosqueHypostyle, SynagogueHall), vaultKind (TimberRoof, Barrel, Groin,
  RibVault, StarVault, DomeOnPendentiive [sic], PendentiveDome, Artesonado),
  towerKind, apseKind, material roles, feature flags and
  `ArchitecturalComponentStyle componentStyle` populated by the catalog.
- `ReligiousStyleCatalog`: `resolve(db, config)`, `supportedConfigurations()`.
- `ReligiousComponents`: `addPortal`, `addRoseWindow`, `addStainedWindow`,
  `addButtress(plan, role, center, height, width, depth, id = "")`,
  `addFlyingButtress(plan, role, wallTop, pierTop, height, id = "")`,
  `addTower(..., bool belfryOpenings, id = "")`,
  `addBellGable(..., thickness, id = "tower/bell-gable")`,
  `addDome(..., domeHeight, id = "dome/main")`, `addVaultRibs`, `addAltar`,
  `addChoirStalls`, `addPulpit`, `addPews`, `addCloister`, `addMonasticRange`.
  Appends residential-style `ResidentialOpening` records for the main portal,
  stained windows and monastic doors/windows while emitting shared component
  geometry and stable labels.
- `ReligiousBuilding`: config, profile, plan, validation, resolved ids/year,
  evidence; `valid()`.
- `ReligiousBuildingGenerator`: `generate(db, config, error)`,
  `resolveYear(db, config, style)`.
- `ReligiousArchitectureValidator`: `validate(db, config, profile, plan,
  year)`.
- `ReligiousLabRecipe` (`kSceneKind = "religious-architecture-lab"`) and
  `ReligiousLabScene` (`SceneContentBuilder`, `error()`, `combinedPlan()`).

## Test

`scripts/test_religious_architecture.sh` builds/runs
`tests/religious_architecture_test.cpp` (CPU only, 118 checks): all nine
required scenarios plus chapel, mosque, synagogue smoke tests, determinism,
seed variation and `.vkmodel` export.

## Historical gardens

- `GardenConfig`: typologyId, traditionId, styleId, periodId, regionId,
  cultureIds, year, seed, width, depth, slopeDeg, waterEnabled,
  waterFeatureDensity, plantingDensity, preferredTrees/Shrubs/Flowers,
  season, detailLevel, includeArchitecture, layoutStyle; JSON codec.
- `GardenLayoutProfile`: typology/tradition/style/region ids, geometry,
  enclosure, axes, symmetry, terrainAdaptation, waterRelationship,
  elementTypes, plantingSystems, allowedPlantIds, provenance, warnings,
  dimension ranges, feature flags, defaultTerraces, targetPlantDensity.
- `GardenStyleCatalog`: `resolve(db, config)`, `traditionForTypology(id)`,
  `supportedTypologies()`.
- `GardenPlanting`: `Layer { Tree, Shrub, Hedge, Flower, Herb, Vine, Aquatic,
  Lawn, Bed }`, id/plantId/layer/position/radius/height/clipped/potted/
  pattern/rotationDeg/season; `valid()`, JSON codec.
- `GardenWaterFeature`: `Type { Fountain, Basin, Pool, Rill, Channel, Canal,
  Pond, Cascade, WaterStairs, IrrigationChannel, Well, Reservoir, Aqueduct }`,
  id/type/position/size/terraceLevel/central/ornamental/animated/label;
  `valid()`, JSON codec.
- `GardenStructure`: `Type { Wall, Gate, Hedge, Parterre, Border, Path,
  Terrace, Steps, RetainingWall, Pergola, Trellis, Gazebo, Pavilion, Arch,
  Balustrade, Bench, Statue, Planter, Pot, Bridge, GardenStairs, Loggia,
  Glasshouse, Bandstand, Sculpture, HaHa, Compost, ToolShed, AzulejoWall,
  AzulejoBench, Parapet, Fence, Ruin, Allée, Bosquet, Bed, Label, Fountain,
  Well, Lawn }`; JSON codec and name/fromName.
- `GardenDesign`: config, profile, plan, plantings, waterFeatures, structures,
  validation, resolved tradition/period/region/year, evidence, terraceCount,
  terraceDrop; `contentHash()`, JSON codec/serialize,
  `serializeModelDocument()`, `valid()`.
- `GardenGenerator`: `generate(db, config, error)`, `resolveYear(db, config,
  profile)`.
- `GardenValidator`: `validate(db, config, profile, design, year)`.
- `GardenLabRecipe` (`kSceneKind = "garden-lab"`) and `GardenLabScene`
  (`SceneContentBuilder`, `error()`, `combinedPlan()`).

## Test

`scripts/test_historical_gardens.sh` builds/runs
`tests/historical_gardens_test.cpp` (CPU only, 162 checks): nine required
historical scenarios plus kitchen garden, Victorian park, botanical garden,
plant availability filtering (camellia before/after 1820), determinism/seed
variation, JSON/.vkmodel round-trips, dry/detail overrides, impossible-plant
validation and lab recipe parsing.

## Historical agriculture

- `AgriculturalLandscapeConfig`: systemId, tradition, regionId, periodId,
  cultureIds, year, seed, terrainType, slopeDeg, width, depth, cropIds,
  preferredTrees (prioritised orchard tree palette), fieldLayout,
  parcelSizeScale, cropDensity, irrigationEnabled, livestockEnabled,
  includeFarmBuildings, includeBoundaries, season, growthMonth, detailLevel,
  includeResidentialBuildings, orchardEnabled (default true),
  vineyardEnabled (default true); JSON codec. Disabling orchard/vineyard filters
  their crops from the resolved palette and suppresses orchard grids/vineyard
  rows without changing default output.
- `AgriculturalProfile`: system/region/period ids, terrainType/defaultSeason,
  houseStyleId/houseTypologyId, crop/practice/rotation/field-layout/irrigation/
  livestock/rural-typology lists, provenance/warnings, dimension/slope ranges,
  feature flags and rotation group count.
- `AgriculturalSystemCatalog`: `resolve(db, config)`, `systemForAlias(alias)`,
  `systemForRegion(regionId)`, `supportedSystems()`, `aliases()`.
- `FieldParcel`: id/cropId/layoutStyle/soilType/growthStage/seasonalState,
  center/size, terraceLevel, rotationGroup, rowCount/plantCount, fallow/
  pasture/irrigated/terraced; `valid()`, JSON codec.
- `AgriculturalPlanting`: `Layer { Tree, Vine, Shrub, Herbaceous, Pasture,
  GroundCover }`, id/cropId/layer/position/radius/height/ageYears/rotationDeg/
  growthStage/pattern/rowIndex/spacingMeters/season; `valid()`, JSON codec,
  layer name/fromName.
- `IrrigationFeature`: `Type { Well, WaterTank, Reservoir, IrrigationChannel,
  Ditch, Aqueduct, Levada, Acequia, WaterWheel, WaterMill, Trough, Cistern }`,
  id/type/position/size/terraceLevel/gravityFed/powered/connectedPlotIds/label;
  JSON codec and name/fromName.
- `AgriculturalStructure`: `Type { StoneWall, DryStoneTerrace, RetainingWall,
  Hedge, Fence, Ditch, Path, AccessTrack, FieldGate, WaterTrough, Eira,
  Espigueiro, BoundaryMarker, Windbreak, StorageMound, ToolShed, AnimalShelter,
  WellHead, CisternLid }`; JSON codec and name/fromName.
- `AgriculturalBuilding`: `Type { Farmhouse, EstateHouse, VillaRustica, Barn,
  Stable, AnimalShelter, Granary, Espigueiro, Shed, Workshop, WineCellar,
  OlivePress, Mill, WaterMill, WindMill, DryingFloor, Storage, Eira, Pombal,
  Palheiro }`; JSON codec and name/fromName.
- `LivestockHerd`: id/species/count/pastureArea/enclosureType/pastureCenter/
  pastureSize/shelterId/waterSourceId/seasonalNote; `valid()`, JSON codec.
- `AgriculturalLandscapeDesign`: config, profile, plan, parcels, plantings,
  irrigation, structures, buildings, livestock, validation, resolved
  system/period/region/year, evidence, season, growthMonth, terraceCount,
  terraceDrop; `contentHash()`, JSON codec/serialize,
  `serializeModelDocument()`, `valid()`.
- `AgricultureGenerator`: `generate(db, config, error)`, `resolveYear(db,
  config, profile)`.
- `AgricultureValidator`: `validate(db, config, profile, design, year)`.
- `AgricultureLabRecipe` (`kSceneKind = "agriculture-lab"`) and
  `AgricultureLabScene` (`SceneContentBuilder`, `error()`, `combinedPlan()`).
- Interactive lab controls live in `CivilizationLabController`
  (`src/app/controllers/`) and `ArchitectureLabWidget`,
  `ReligiousLabWidget`, `GardenLabWidget`, `AgricultureLabWidget`
  (`src/ui/widgets/`); they edit the active `.vkscene` recipe, resolve CPU
  diagnostics/deterministic bounds and request a live `SceneManager`
  document replacement with the camera preserved. Runtime validation evidence
  and scenarios are in `docs/civilization_labs_runtime_validation_closure.tex`
  and `scripts/capture_civilization_labs.py`.

## Test

`scripts/test_historical_agriculture.sh` builds/runs
`tests/historical_agriculture_test.cpp` (CPU only, 276 checks): nine required
regional scenarios plus Beira, Madeira, Azores, huerta, Mediterranean triad,
crop-introduction filtering, seasonal stages/states, determinism/seed
variation, JSON/.vkmodel round-trips, overrides, invalid-design validation and
lab recipe/asset parsing.


## Shared building program, typology registry and material/shape contract (TASK A1)

- `ArchitecturalMaterialRecipe` (`ArchitecturalMaterialRecipe.hpp`): role, name, base (`0..112`), baseMaterialName, family, category, procedural, isPlaceholderBase, hsv, rendererLimitation; `valid()`, `toJson()`. Free functions `architecturalMaterialRecipes()`, `architecturalMaterialRecipe(role)`, `architecturalMaterialValidateRecipe(recipe,error)`, `architecturalMaterialValidateAll(error)`.
- `ArchitecturalMaterialMapping` (`ArchitecturalMaterialMapping.hpp`): requestedId, role, known, fallback, reason, limitation; `architecturalMaterialMappingForHistorical(id, whitewashed, volcanic)`, `architecturalMaterialIsKnownHistorical(id)`. `ArchitecturalMaterialRole` adds `Brick`, `Marble`, `Cork`, `CorrugatedIron` (total 24; existing enum values/names unchanged).
- `BuildingRequest` (`BuildingRequest.hpp`): typologyId, styleId, regionId, periodId, cultureIds, year, seed, detailLevel (-1 = generator config/default), optional includeInterior/includeOutbuilding/allowSpeculative, optional ResidentialBuildingConfig/ReligiousBuildingConfig/AgriculturalLandscapeConfig; `toResidentialConfig()`, `toReligiousConfig()`, `toAgriculturalConfig()`, JSON codec.
- `BuildingGenerationStatus`: `Success`, `SuccessWithWarnings`, `UnsupportedTypology`, `UnsupportedStylePeriod`, `InvalidRequest`, `GeneratorValidationFailure`, `InternalError`; `buildingGenerationStatusName`, `buildingGenerationSucceeded`.
- `BuildingDiagnostic`: code/message/subject/error; `toJson()`.
- `BuildingCapabilityState`: `Supported`, `Partial`, `Unsupported`; `buildingCapabilityStateName`.
- `BuildingTypologyCapability`: typologyId/typologyName/databaseId/category/state/programId/generatorId/dispatchable/standaloneBuilding/compatibleStyleIds/availabilityRegionIds/limitations/diagnostic; `valid()`, `toJson()`.
- `BuildingGenerationResult`: status, requested/resolved typology/style/region/period/year, seed, programId/generatorId, capabilityState, `ArchitecturalPlan plan`, `ArchitecturalValidationReport validation`, warnings, diagnostics; `succeeded()`, `hasWarnings()`, `addWarning`, `addDiagnostic`, `toJson()`.
- `BuildingProgramDescriptor`: programId, generatorId, displayName, description; `valid()`, `toJson()`.
- `BuildingProgram`: descriptor + `GenerateFunction`; `valid()`, `generate(db, request)`, static `builtinPrograms()` (`residential`, `religious`, `agricultural-landscape`).
- `ResidentialBuildingProgram`, `ReligiousBuildingProgram`, `AgriculturalLandscapeProgram`: `descriptor()`, `program()`, `generate(db, request)`; wrappers over existing generators. `sanctuary` maps to pilgrimage-church core with explicit partial warning.
- `BuildingTypologyRegistry`: `fromDatabase(db[, programs])`, `registerProgram(program, replaceExisting=false)`, `findProgram`, `programs()`, `findTypology`, `capabilities()`, `size()`, `unclassifiedTypologyIds()`, `validate(db, error)`.
- `BuildingTypologyResolver`: constructor `(db, registry)`; `resolve(request)`, static `resolve(db, registry, request)`.
- `BuildingSeedSubstream`: static `nameHash(name)`, `derive(rootSeed, substream)`, `combine(rootSeed, substreamId)`, `variation(rootSeed, substream)`, `contentHash(data,size,seed)`.
- `ArchitecturalPrimitive::RoundedBox` (`ShapeKind::RoundedBox`) now validates `0 <= cornerRadius` (effective fallback 0.04) and effective radius `<= 0.95 * min(size)/2`; `toModelOperation` emits `roundedBox` with `center`, `half`, `radius`, matching `ModelDocument` validation/execution.

## Building placement, transform and batch multi-root stamping (TASK A2)

- `BuildingWorldBounds` (`BuildingWorldBounds.hpp`): double-precision world AABB `min`/`max` + `valid`; `isValid()`, `size()`, `center()`, `contains(point)`, `contains(bounds)`, `expand(point)`, `expand(bounds)`, static `fromMinMax(min,max,out,error)`. `valid == false` represents an empty set.
- `BuildingPlacementTransform` (`BuildingPlacementTransform.hpp`): `translation` (`glm::dvec3` metres), `yawRadians` (double, world +Y right-handed), explicit unsupported `pitchRadians`/`rollRadians`/`scale`/`affineSpecified`/`affine`; `validate(error)` rejects non-finite values, non-zero pitch/roll, non-unit scale and any affine with descriptive errors; `apply(localPoint)` matches ModelDocument float-yaw placement exactly; static `fromTranslationYaw(translation,yawRadians)`.
- `BuildingPlacement` (`BuildingPlacement.hpp`): `siteId`, `typologyId`, `std::shared_ptr<const ModelDocument> modelDocument`, `transform`, `seed`, `sourceSeed`, `sourceProgramId`, `sourceGeneratorId`, `styleId`, `regionId`, `periodId`, `provenance`, `targetRootId`, `targetLayerId`; `validate(error)`, `localRootBounds(outMin,outMax,error)`, `computeWorldBounds(out,error)` (8 transformed local root corners -> enclosing world AABB), static `modelDocumentFromPlan(plan,out,error)`, static `fromGenerationResult(result,siteId,transform,out,error)` (rejects failed results, program-bearing docs and `agricultural-landscape` plans).
- `BuildingRootBudget` (`BuildingRootBudget.hpp`): `maxRootLengthMeters` (default 512, 0 disables), `maxEstimatedNodes`, `maxEstimatedBytes`, non-owning `MemoryBudgetController* memoryBudgetController`; `validate(error)`.
- `BuildingRootCostEstimate` (`BuildingRootCostEstimate.hpp`): conservative preflight diagnostics (`rootLength`, `minTile`, `maxDepth`, `leafGridSide`, `leafGridCells`, `worstCaseNodesUpperBound`, `estimatedBytesUpperBound`, `bytesPerNode`, `memoryBudgetHeadroomBytes`/`hasMemoryBudgetHeadroom`/`memoryBudgetNodeAllowance`, `totalOperations`, `modelCount`).
- `BuildingStampItemResult` (`BuildingStampItemResult.hpp`): `itemIndex`, `siteId`, `rootId`, `layerId`, `preflightOk`, `attempted`, `stamped`, measured `stampMilliseconds`, `error`, `worldBounds`, item `diagnostics`.
- `BuildingStampBatchRequest` (`BuildingStampBatchRequest.hpp`): `rootId`, `layerId`, ordered `placements`, `budget`.
- `BuildingStampBatchResult` (`BuildingStampBatchResult.hpp`): `success`, `preflightSucceeded`, `targetMutated`, `preflightOnly`, `rootId`, `layerId`, `aggregateBounds`, `rootMin`, `rootLength`, `costEstimate`, `stampedItemCount`, ordered `items`, `diagnostics`; `succeeded()`.
- `BuildingBatchStamper` (`BuildingBatchStamper.hpp`): static `preflight(request) -> BuildingStampBatchResult`; static `stamp(Octree&, updateHandler, deleteHandler, request)` — preflight, configure/reset once, `ModelDocument::stampInto()` per item in order, no repeated reset; empty batch is a no-op success; preflight failures never mutate the target; post-preflight failures report honest partial mutation.
- `BuildingRootGroup` (`BuildingRootGroup.hpp`): `rootId`, `layerId`, ordered `placements`, `budget`.
- `BuildingRootTarget` (`BuildingRootTarget.hpp`): `rootId`, `layerId`, non-owning `Octree* octree`, update/delete handlers (caller owns octree; distinct octree per group).
- `BuildingRootStampResult` (`BuildingRootStampResult.hpp`): root id/layer, `success`, `preflightSucceeded`, `targetMutated`, aggregate bounds, root min/length, cost estimate, `stampedItemCount`, ordered item results, root diagnostics.
- `BuildingMultiRootStampResult` (`BuildingMultiRootStampResult.hpp`): `success`, `preflightSucceeded`, `anyTargetMutated`, `preflightOnly`, ordered `roots`, `diagnostics`; `succeeded()`.
- `BuildingMultiRootStamper` (`BuildingMultiRootStamper.hpp`): static `preflight(groups)`; static `stamp(groups, targets)` — validates all groups/targets before any mutation, independent per-root configure/reset/stamp, rejects shared/null/missing targets, failed group never reports overall success, no residency/streaming added.
- `BuildingPlacementScene` (`BuildingPlacementScene.hpp/.cpp`): minimal validation scene builder (`sceneKind: "building-placement"`) reading `sceneConfiguration.buildingPlacement.rootGroups`, resolving A1 requests, converting to placements, binding named scene layers and calling `BuildingMultiRootStamper::stamp()`; logs diagnostic manifest line. Not a city scene/orchestrator.


## Settlement site, plot and street-front orchestration (TASK A4)

- `SettlementLayoutStrategy` (`SettlementLayoutStrategy.hpp`): `LinearVillage`, `CompactBlock`, `IrregularRural`, `Count`; `settlementLayoutStrategyName`/`FromName`.
- `SettlementBuildabilityStatus` (`SettlementBuildabilityStatus.hpp`): `Buildable`, `BuildableWithWarnings`, `Rejected`, `Count`; `settlementBuildabilityStatusName`/`FromName`.
- `SettlementLayoutDiagnostic` (`SettlementLayoutDiagnostic.hpp/.cpp`): `Severity { Info, Warning, Error }`, `severity`, `code`, `subject`, `message`; `isError()`, `isWarning()`, static `error/warning/info`, `toJson()`.
- `SettlementArea` (`SettlementArea.hpp/.cpp`): `id`, `name`, `boundary` (`std::vector<glm::dvec2>` world XZ), `seed`, `historicalContext`, `character`, `targetDensityBuildingsPerHectare`; `validate(error)` (finite/simple/non-degenerate, no repair), `signedArea()`, `area()`, `bounds(min,max)`, `contains(point,includeBoundary,tolerance)`, static `polygonSignedArea`, `distancePointToSegment`, `pointInPolygon`, `polygonIsSimple`, JSON codec.
- `SettlementTypologyChoice` (`SettlementTypologyChoice.hpp/.cpp`): `typologyId`, `styleId`, `regionId`, `periodId`, `cultureIds`, `year`, `detailLevel` (`-1` keeps default), `weight` (`>0`); `toJson/fromJson`.
- `SettlementLayoutConfig` (`SettlementLayoutConfig.hpp/.cpp`): strategy; frontage/plot sampling steps; boundary tolerance; road/shoulder clearance + footprint influence flag; front/side/rear setbacks; building separation; min/target/max plot frontage/depth, irregularity fractions, min plot/buildable area, block depth; plot/building slope, elevation-range, normal-variation, rock/soil/bedrock/water-distance/flood/wetland/water-level thresholds; default detail level; root cell size/prefix/layer ids; explicit typology distribution; `validate(error)`, JSON codec.
- `SettlementStreetFront` (`SettlementStreetFront.hpp/.cpp`): stable `id`, `roadFeatureIndex/Id/Type`, `side` (+1 right/-1 left), `startArcMeters/endArcMeters/availableFrontageLengthMeters`, `startPoint/endPoint/tangent/outward`, `roadWidthMeters/shoulderWidthMeters/roadClearanceMeters`, sample arrays (`sampleArcMeters/FrontPoints/Tangents/Outwards/Widths/Shoulders/Clearances`), diagnostics; `toJson()`.
- `SettlementBlock` (`SettlementBlock.hpp/.cpp`): `id`, `areaId`, `boundary`, `openEnded`, `seed`, `plotIds`, `streetFrontRefs`, `boundsMin/Max`, `areaSquareMeters`, `unallocatedFrontageMeters`, `unallocatedAreaSquareMeters`, diagnostics; `toJson()`.
- `SettlementTerrainSuitability` (`SettlementTerrainSuitability.hpp/.cpp`): `status`, `sampleCount`, elevation min/max/range, max/mean slope, max normal variation, max curvature/ridge/valley, mean moisture, max rock exposure, min soil depth, bedrock count, `hydrologyAvailable`, `waterCheckFallback`, water/flood/wetland flags and values, min elevation above water, `failingConstraint`, diagnostics; `usable()`, `toJson()`.
- `SettlementPlot` (`SettlementPlot.hpp/.cpp`): `id`, `blockId`, `areaId`, `seed`, `boundary`, `frontageId`, `roadFeatureId/roadSide`, `frontArcStart/EndMeters`, `frontageLengthMeters`, `depthMeters`, `areaSquareMeters`, `frontTangent/frontOutward`, setback fields, `buildableRegion`, `buildableAreaSquareMeters`, `terrainSuitability`, `assignedSiteId`, diagnostics; `toJson()`.
- `BuildingSite` (`BuildingSite.hpp/.cpp`): `id`, `plotId/blockId/areaId`, `request` (`BuildingRequest`), `transform`, `footprintCenter/Polygon/Bounds`, frontage fields, `terrainSuitability`, setback/clearance/separation fields, requested footprint dimensions, full `generation` (`BuildingGenerationResult`), `placement` (`BuildingPlacement`), `hasPlacement`, diagnostics; `toJson()`.
- `SettlementLayoutRequest` (`SettlementLayoutRequest.hpp`): `area`, `config`, borrowed `const EnvironmentalField* environmentField`, borrowed `const LinearFeatureNetwork* roadNetwork`, optional `suppliedBlocks`, `BuildingRootBudget rootBudget` (default A2 512 m cap).
- `SettlementLayoutResult` (`SettlementLayoutResult.hpp/.cpp`): `success`, `rootPreflightSucceeded`, `areaId`, `area`, `config`, `streetFronts`, `blocks`, `plots`, `sites`, `rootGroups`, `rootPreflight` (`BuildingMultiRootStampResult`), diagnostics, plot/site/accepted/rejected/building counts, unallocated totals; `toJson()`, `contentHash()`.
- `SettlementRootPartitioner` (`SettlementRootPartitioner.hpp/.cpp`): static `partition(placements, areaId, config, rootBudget, outGroups, diagnostics, outPreflight)` — deterministic placement world-bounds centre grid cells, ordered root ids `root/<area>/<cx>_<cz>`, layer ids from `rootLayerIds`/prefix, placements sorted by `siteId`, A2 preflight.
- `SettlementLayoutPlanner` (`SettlementLayoutPlanner.hpp/.cpp`): static `plan(request, db, registry, resolver) -> SettlementLayoutResult` — actual network frontage extraction, blocks, deterministic plots/setbacks/terrain, A1 site generation/preservation/rejection, A2 placement conversion/fit/orientation and root partitioning/preflight without owning any Octree.
- `SceneDocumentScene` (`src/world/scenes/document/SceneDocumentScene.cpp`): optional `sceneConfiguration.settlementLayout` hook borrows the active component's environmental field and linear-feature network, runs the planner and stamps preflighted root layers via `BuildingMultiRootStamper`, logging `[SettlementLayout]` manifests.
