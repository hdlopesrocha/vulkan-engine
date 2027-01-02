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
- `ArchitecturalStyleProfile` + `ArchitecturalStyleCatalog`: data-driven
  geometric interpretation of historical styles and Portuguese/European
  regional traditions.
- `ResidentialBuildingConfig`, `ResidentialBuilding`,
  `ResidentialBuildingGenerator`: 12-step deterministic generator (typology,
  period/year, culture/region, style resolution, dimensions, structural
  layout, walls/floors, roof, openings, materials/details, validation, plan).
- `ArchitecturalValidator`: geometric, historical, typology/style,
  material-availability, anachronism and regional-identity checks.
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
