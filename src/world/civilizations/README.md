# `src/world/civilizations/`

Vulkan-free procedural architecture foundation for the European Civilizations
programme. Consumes the historical knowledge base in `src/world/history/` and
produces deterministic, validated, JSON-serializable building plans compiled
to the existing `.vkmodel` SDF operation vocabulary. Shared components are
reused by residential, religious, garden and agricultural generators.

**API reference:** [API.md](API.md)  

## Shared building program, typology registry and material/shape contract (TASK A1)

- `ArchitecturalMaterialRecipe` + `ArchitecturalMaterialMapping`: explicit
  role-to-material recipe table (base `0..112`, procedural flag, HSV, family,
  limitations) and historical-material mapping for all 23 DB materials.
  Glass/Water/Thatch/FlowerBed no longer reuse stone/lush-grass bases; Brick,
  Marble, Cork and CorrugatedIron are explicit roles. `.vkmodel` material JSON
  schema is unchanged. See `docs/specs/historical-building-program-contract.md`.
- `BuildingRequest`, `BuildingGenerationStatus`, `BuildingDiagnostic`,
  `BuildingCapabilityState`, `BuildingTypologyCapability`,
  `BuildingGenerationResult`, `BuildingProgramDescriptor`, `BuildingProgram`,
  `ResidentialBuildingProgram`, `ReligiousBuildingProgram`,
  `AgriculturalLandscapeProgram`, `BuildingTypologyRegistry`,
  `BuildingTypologyResolver`, `BuildingSeedSubstream`: Vulkan-free shared
  contract wrapping existing residential/religious/agricultural generators
  through explicit capability records for all 72 database typologies (20
  Supported, 19 Partial, 33 Unsupported; new DB typologies become Unsupported
  and fail coverage validation). No silent fallback; agricultural farm
  buildings remain landscape-only Partial entries, garden/pavilion/loggia/
  fountain are not registered as buildings, and agricultural landscapes/quinta
  are explicit Partial output.
- `ArchitecturalPrimitive::RoundedBox` and `.vkmodel` `roundedBox`
  validation/build/execution agree (radius `0 < r <= 0.95 * min(half)`),
  using the existing `RoundedBoxDistanceFunction`; direct generator/lab APIs
  and recipes are unchanged.
- Dedicated CPU contract: `scripts/test_building_program.sh`
  (`tests/building_program_test.cpp`, 3,063 checks) with baseline fixtures in
  `tests/fixtures/historical_city_baseline_v1.json`.

**Specification:** [docs/specs/procedural-european-residential-architecture.md](../../../docs/specs/procedural-european-residential-architecture.md)  
**Report:** [docs/procedural_european_architecture.tex](../../../docs/procedural_european_architecture.tex)

## Contents

- `ArchitecturalMaterialRole`: semantic material roles mapped to stable
  scene material base indices/HSV (stone, whitewash, plaster, adobe, tile,
  slate, thatch, timber, paving, trim, glass, metal, azulejo, dark stone,
  modern concrete, hedge, lawn, water, flower bed).
- `ArchitecturalPrimitive`: one SDF primitive in `.vkmodel` operation schema
  (box, prism, pyramid, cylinder, rounded box, torus, capsule, ellipsoid;
  add/cut).
- `ArchitecturalPlan`: ordered primitives, rooms, openings, material ids,
  provenance and warnings; JSON codec, content hash, `.vkmodel` export.
- `ResidentialRoom`, `ResidentialOpening`, `ArchitecturalValidationIssue`,
  `ArchitecturalValidationReport`: programme/opening/validation records.
- `ArchitecturalComponents`: reusable builders for walls/roofs/chimneys/
  openings/frames/shutters/stairs/balconies/verandas/columns/hearth/
  half-timbering/espigueiro/outbuilding/eira/cistern/azulejo bench/fountain.
  TASK A3 extends this into the shared parameterized component/geometry system:
  `addFoundation`/`addFloorSlab`/`addThreshold`, `addWall`/`addWallCorner`/
  `addWallIntersection`/`addWallEnd`, `addOpeningCut`/`addOpeningDetailsEx`/
  `addOpeningAssembly`, `addArch`/`addArcade`/`addPortal`,
  `addColumn`/`addPilaster`/`addPier`, `addRoofAssembly`, `addStair`,
  `addFacadeComposition`, and `addOrnament` (cornice/string course/moulding/
  frieze/stone band/azulejo panel/finial/roof edge/portal ornament) plus
  `archFits` and component diagnostics in `plan.warnings`. `Emission`
  reports appended primitive count/warnings; invalid parameters emit no
  geometry and report `component-warning:<id>: ...`.
- `ArchitecturalComponentStyle`: compact style value (`arch`, `column`,
  `cornice`, reveal/frame/panel/density flags) populated by the existing
  `ArchitecturalStyleCatalog`/`ReligiousStyleCatalog` into the profiles; no
  second style database.
- `ArchitecturalStyleProfile` + `ArchitecturalStyleCatalog`: data-driven
  geometric interpretation of historical styles and Portuguese/European
  regional traditions.
- `ResidentialBuildingConfig`, `ResidentialBuilding`,
  `ResidentialBuildingGenerator`: 12-step deterministic generator (typology,
  period/year, culture/region, style resolution, dimensions, structural
  layout, walls/floors, roof, openings, materials/details, validation, plan).
- `ArchitecturalValidator`: geometric, historical, typology/style,
  material-availability, anachronism and regional-identity checks plus TASK
  A3 relationship validation (opening record↔cut coverage/through-wall,
  column base/shaft/capital continuity and floor support, stair step/landing
  continuity, stable metadata). `ReligiousArchitectureValidator` gains the
  same geometric relationship checks plus portal cut/jamb/head/leaf coherence.
- `ArchitecturalVariation`: deterministic SplitMix64 streams.
- `ArchitectureLabRecipe`, `ArchitectureLabScene`: `.vkscene`
  `architecture-lab` recipe and generic SceneContentBuilder that generates
  side-by-side buildings and stamps the combined plan through
  `ModelDocument::stamp()` into the opaque layer.
- `assets/scenes/architecture-lab.vkscene`: built-in Architecture Lab scene
  with Minho, Trás-os-Montes, Alentejo, Algarve and Madeira examples.

## Notes

- `ArchitecturalPlan::toModelDocumentJson()` emits a `vulkan-model` v1
  document with procedural-only materials and ordered operations; the
  existing generic `ModelDocument` interpreter/octree stamper executes it
  unchanged (no new renderer or primitive family).
- The generator is deterministic for identical database/config/seed.
  Material/tool availability, style/period/region compatibility and crop-style
  introduction windows come from `HistoricalDatabase`; regional presets only
  map historical descriptions to reusable dimensions/components.
- `ArchitectureLabScene.cpp` is wired into `SceneDocumentScene` under
  `sceneKind: "architecture-lab"`. Interactive controls for all four labs are
  provided by `CivilizationLabController` (`src/app/controllers/`) and the four
  `*LabWidget` panels (`src/ui/widgets/`), registered in `MyApp` under
  `File > New Scene Tab / Generate Scene > Civilization Labs`; edits sync back
  into the active `.vkscene` configuration and rebuild the active tab live
  without restarting. Maximum runtime capture/validation is scripted by
  `scripts/capture_civilization_labs.py`; see
  [docs/civilization_labs_runtime_validation_closure.tex](../../../docs/civilization_labs_runtime_validation_closure.tex).

## Tests

`scripts/test_residential_architecture.sh` builds/runs
`tests/residential_architecture_test.cpp` (CPU only, 96 checks): eight
required scenarios (Minho, Trás-os-Montes, Alentejo, Algarve, Madeira, Roman
Iberian domus, medieval half-timbered house, Renaissance residence), extra
Portuguese regions, deterministic seeds, overrides, JSON/.vkmodel export and
historical constraints.

## Religious architecture (Prompt 4)

- `ReligiousTradition`, `ReligiousBuildingConfig`, `ReligiousArchitectureProfile`,
  `ReligiousStyleCatalog`, `ReligiousComponents`, `ReligiousBuilding`,
  `ReligiousBuildingGenerator`, `ReligiousArchitectureValidator`:
  procedural chapels, Romanesque/Gothic/Manueline/Baroque churches,
  cathedrals, Orthodox cross-in-square churches with dome/iconostasis,
  Mudéjar/Islamic hypostyle mosques with minaret/sahn, synagogues with
  bimah/gallery, Italian Renaissance dome churches and monastic complexes
  (cloister, chapter house, refectory, dormitory, kitchen, library, cellar,
  herb garth, well/fountain). Reuses `ArchitecturalComponents` and the same
  `.vkmodel`/`ModelDocument` stamping path.
- `ReligiousLabRecipe`, `ReligiousLabScene`: `religious-architecture-lab`
  scene kind and built-in `assets/scenes/religious-architecture-lab.vkscene`.
- Report: [docs/procedural_religious_architecture.tex](../../../docs/procedural_religious_architecture.tex);
  test: `scripts/test_religious_architecture.sh`.
- TASK A3: religious components consume the shared kit for foundations,
  walls/quoins, opening cuts/details, arches/pointed/horseshoe heads, columns/
  arcades, roof assemblies, stairs, ornament and facade composition while
  retaining religious-specific portal, rose window, buttress/flying buttress,
  tower/bell gable/minaret, dome, vault rib, altar, choir/pulpit/pew and
  cloister/monastic compositions. See
  [docs/specs/historical-architectural-component-system.md](../../../docs/specs/historical-architectural-component-system.md)
  and
  [docs/reports/historical_architectural_component_system_implementation.md](../../../docs/reports/historical_architectural_component_system_implementation.md).

## Historical gardens (Prompt 5)

- `GardenConfig`, `GardenLayoutProfile`, `GardenStyleCatalog`: typology,
  tradition, style/region/period/year independent inputs resolved through
  `HistoricalDatabase::gardenTraditionsFor()`, with traditions Greek courtyard,
  Roman peristyle, medieval monastic, Islamic Iberian, Mudéjar, Italian and
  Portuguese Renaissance, Portuguese Baroque, French formal, English
  landscape, Portuguese romantic, Victorian public park, botanical,
  Mediterranean terraced and kitchen garden.
- `GardenPlanting`, `GardenWaterFeature`, `GardenStructure`: planting,
  water-architecture and garden-object records with JSON codecs. Structures
  cover walls, gates, hedges, parterres, borders, paths, terraces, steps,
  retaining walls, balustrades, pergolas, trellises, loggias, pavilions,
  gazebos, arches, glasshouses, bandstands, benches, statues, pots, bridges,
  garden stairs, azulejo walls/benches, ha-has, compost/tool sheds, beds,
  labels and ruins.
- `GardenDesign`, `GardenGenerator`, `GardenValidator`: deterministic
  layout-grammar generator (courtyard, cloister, formal/axial terraced,
  organic landscape, public/botanical, Mediterranean terraced, kitchen
  garden), historical plant filtering through
  `HistoricalDatabase::gardenPlantsFor()` (season, region, year, climate,
  tradition), SDF plan export, `.vkmodel` serialization and validation of
  boundaries, enclosure, paths, water, terraces, planting layers, plant
  availability and provenance.
- `GardenLabRecipe`, `GardenLabScene`: `garden-lab` scene kind,
  `sceneConfiguration.gardenLab` entries, side-by-side generation and
  `ModelDocument` stamping; built-in `assets/scenes/garden-lab.vkscene`
  compares nine historical configurations.
- Portuguese configurations: monastery cloister garth/herb/kitchen garden;
  Renaissance/Baroque terraced parterres, stone canals, azulejo fountains/
  walls/benches, clipped hedges, orange-tree pots, loggias/casa de chá and
  estate orchards; romantic phase (after 1820) switches to organic
  picturesque layouts with azulejo benches, follies and camellia groves where
  historically available.
- Report: [docs/procedural_historical_gardens.tex](../../../docs/procedural_historical_gardens.tex);
  test: `scripts/test_historical_gardens.sh`.

## Historical agriculture (Prompt 6)

- `AgriculturalLandscapeConfig`, `AgriculturalProfile`, `AgriculturalSystemCatalog`:
  system/tradition/region/period/year independent inputs resolved through
  `HistoricalDatabase::agriculturalSystemsFor()` and `cropsFor()`, with
  regional systems Douro vineyards, Minho mixed, Beira mixed, Trás-os-Montes
  olive/cereal, Alentejo montado/cereal, Algarve orchard, Ribatejo alluvial
  estate, Madeira levadas, Azores dairy pasture, medieval northern open-field,
  Roman villa estate, Islamic huerta, Portuguese farm complex and
  Mediterranean triad fallback.
- `FieldParcel`, `AgriculturalPlanting`, `IrrigationFeature`,
  `AgriculturalStructure`, `AgriculturalBuilding`, `LivestockHerd`: crop
  parcels/rotation/fallow/terraces, vineyard/orchard/olive/montado plantings
  for the existing vegetation path, water-management features, boundaries/
  tracks/terrace structures, farm buildings (residential generator main
  house + shared-component barns/stables/granaries/espigueiros/eiras/cellars/
  presses/mills/pombais/palheiros) and livestock pasture records.
- `AgriculturalLandscapeDesign`, `AgricultureGenerator`, `AgricultureValidator`:
  deterministic layout grammars, historically filtered crop selection
  (including 1492 American-crop introduction boundaries), seasonal growth
  stages/states, SDF plan and `.vkmodel` export, plus validation of crop
  availability/anachronism, terrain/terraces, irrigation/levada/acequia
  consistency, open-field rotation/fallow strips, building placement/
  connectivity/function, livestock infrastructure, dominant plantings and
  provenance.
- `AgricultureLabRecipe`, `AgricultureLabScene`: `agriculture-lab` scene kind
  and `assets/scenes/agriculture-lab.vkscene` comparing the nine required
  regional landscapes; wired through `SceneDocumentScene`.
- Report: [docs/procedural_historical_agriculture.tex](../../../docs/procedural_historical_agriculture.tex);
  test: `scripts/test_historical_agriculture.sh`.

## Building placement, transform and batch multi-root stamping (TASK A2)

- `BuildingPlacementTransform`, `BuildingWorldBounds`, `BuildingPlacement`:
  Vulkan-free translation + world-Y yaw placement contract (radians; metres),
  explicit rejection/diagnostics for pitch/roll/scale/affine, double-precision
  8-corner transformed world bounds from actual model root bounds, library
  placement seed/provenance and A1 `BuildingGenerationResult -> ArchitecturalPlan
  -> .vkmodel -> BuildingPlacement` conversion (rejecting unsupported and
  agricultural-landscape outputs). See
  [docs/specs/historical-building-placement-and-stamping.md](../../../docs/specs/historical-building-placement-and-stamping.md).
- `ModelDocument::stampInto()` (non-resetting, validates first, preserves root
  bounds, never resets) alongside legacy `ModelDocument::stamp()`; shared
  operation execution with existing shape/material/painter/simplifier/transform
  path, no second evaluator.
- `BuildingRootBudget`, `BuildingRootCostEstimate`, `BuildingStampBatchRequest`,
  `BuildingStampItemResult`, `BuildingStampBatchResult`, `BuildingBatchStamper`:
  single-root preflight (all documents/transforms/bounds/budget before target
  mutation) + deterministic aggregate bounds/root cube sizing + one root
  configure/reset + ordered non-resetting stamping; empty batch no-op; honest
  partial-mutation semantics after preflight; conservative cost upper bound
  reusing `Octree::estimatedBytesPerNode()`/`MemoryBudgetController` headroom.
- `BuildingRootGroup`, `BuildingRootTarget`, `BuildingRootStampResult`,
  `BuildingMultiRootStampResult`, `BuildingMultiRootStamper`: caller-owned
  octrees, ordered spatially grouped root contract, independent per-root
  preflight/configure/reset/stamp, target validation/isolation, deterministic
  root ids/assignments and root+building failure diagnostics; no chunk residency
  manager/streaming/city layout.
- `BuildingPlacementScene`: minimal `building-placement` scene builder used for
  Maximum runtime validation (two residential in one root, two religious in one
  root, declared scene layers) and diagnostic manifest logging.
- Dedicated CPU contract: `scripts/test_building_placement.sh`
  (`tests/building_placement_test.cpp`) covering placement/transforms, world
  bounds, non-resetting stamping, batch, multi-root, A1 integration and legacy
  regressions. Report:
  [docs/reports/historical_building_placement_transform_batch_stamping.md](../../../docs/reports/historical_building_placement_transform_batch_stamping.md).

## Reusable architectural components and geometry system (TASK A3)

- `ArchitecturalComponentSystem.cpp` + `ArchitecturalComponentStyle.hpp`
  extend/consolidate `ArchitecturalComponents`/`ReligiousComponents` into a
  shared parameterized kit (foundations/floors/thresholds; walls/corners/
  intersections/ends/pilasters; openings/doors/windows with deep reveals,
  shuttered/glazed frames, timber double leaves and arched heads; arches/
  portals/arcades with semicircular/pointed/segmental/horseshoe geometry,
  imposts/keystones/archivolts; columns/piers with base/shaft/capital/order
  transitions; gable/hip/flat-parapet/thatch/cross-gable roofs with eaves,
  ridge caps, verge boards and transitions; individual-step stairs/landings/
  railings; opening-aware facade composition; density-driven cornices,
  mouldings, friezes, stone bands, azulejo panels, finials and portal ornament).
- Contract: Vulkan-free destination plan, local metre dims/anchors, material
  roles, optional style params, ordered deterministic primitives with stable
  hierarchical group/label metadata, invalid-parameter diagnostics. Existing
  pipeline unchanged (`BuildingRequest → resolver → ArchitecturalPlan →
  .vkmodel → ModelDocument → A2 stamping → Octree`), no schema/second style
  database/second geometry evaluator.
- `ResidentialBuildingGenerator` and `ReligiousBuildingGenerator` consume the
  shared components (foundations/walls/quoins/openings/roof/stairs/columns/
  facade/ornament/arcade/portal/tower/cloister/ranges) while preserving
  typology/style/region/seed/rooms/openings/lab/direct APIs and distinct
  Portuguese rural whitewash, Northern granite/timber, Alentejo chimney,
  Algarve terrace, Roman, Romanesque, Gothic, Manueline, Renaissance, Baroque
  and Islamic/Mudéjar/Synagogue identities. Garden/agriculture consumers remain
  compatible; `quinta` remains a landscape.
- `tests/fixtures/historical_city_baseline_v2.json` records the regenerated
  68-case A1 generator/lab baseline (v1 preserved); `test_building_program`
  validates v2. Specification:
  [docs/specs/historical-architectural-component-system.md](../../../docs/specs/historical-architectural-component-system.md);
  report:
  [docs/reports/historical_architectural_component_system_implementation.md](../../../docs/reports/historical_architectural_component_system_implementation.md);
  dedicated suite `scripts/test_architectural_components.sh`
  (`tests/architectural_components_test.cpp`, 711 checks) and Maximum capture
  harness `scripts/capture_architectural_components.py`.


## Settlement site, plot and street-front orchestration (TASK A4)

- `SettlementArea`, `SettlementLayoutConfig`, `SettlementTypologyChoice`,
  `SettlementLayoutDiagnostic`, `SettlementBuildabilityStatus`,
  `SettlementStreetFront`, `SettlementBlock`, `SettlementPlot`,
  `SettlementTerrainSuitability`, `BuildingSite`, `SettlementLayoutRequest`,
  `SettlementLayoutResult`, `SettlementRootPartitioner`,
  `SettlementLayoutPlanner`: Vulkan-free bounded settlement orchestration.
  Areas validate finite/simple/non-degenerate polygons and terrain/road bounds
  without repair; blocks come from explicit supplied boundaries or open-ended
  automatic roadside strips (no fake roads/grids); street fronts are extracted
  from the actual `LinearFeatureNetwork` by deterministic arc-length sampling
  using `sampleFeature`/width/shoulder/lateral/`closestPoint`; plots are
  deterministically subdivided along the actual curved front with bounded
  irregularity, setbacks, conservative buildable insets, unallocated remainder
  reporting and overlap/containment rejection; `EnvironmentalField` samples
  frontage/centre/footprint corners/edges for plot and site suitability with
  explicit `Buildable`/`BuildableWithWarnings`/`Rejected` diagnostics (missing
  hydrology recorded as fallback warning, never zero-risk); explicit typology
  distributions dispatch complete A1 `BuildingRequest`s through the existing
  registry/resolver, preserve Supported/Partial/Unsupported, reject
  unsupported/landscape-only requests, convert successes via
  `BuildingPlacement::fromGenerationResult` with provenance/seeds, face the
  street using actual road tangent/outward under A2 translation+Y-yaw rules
  (no pitch/roll/terrain normal), and partition placements into deterministic
  spatial A2 `BuildingRootGroup`s preflighted through
  `BuildingMultiRootStamper::preflight` (default 512 m root cap, no per-building
  or city-wide root). A4 creates no second geometry/road/terrain/octree
  implementation and owns no Octree.
- `SceneDocumentScene` optional opt-in `sceneConfiguration.settlementLayout`
  hook borrows the active builder's real `environmentField()` and
  `linearFeatureNetwork()` after its load, logs the layout/stamp manifests and
  stamps declared root layers through `BuildingMultiRootStamper`; not part of
  the normal Open World pipeline.
- Specification:
  [docs/specs/historical-settlement-site-plot-orchestration.md](../../../docs/specs/historical-settlement-site-plot-orchestration.md);
  report:
  [docs/reports/historical_settlement_site_plot_orchestration_implementation.md](../../../docs/reports/historical_settlement_site_plot_orchestration_implementation.md);
  CPU suite `scripts/test_settlement_layout.sh`
  (`tests/settlement_layout_test.cpp`) and Maximum runtime capture harness
  `scripts/capture_settlement_layout.py`.
