# Historical City Generation Architecture Audit (TASK 01)

**Date:** 2 January 2027  
**Repository:** `hdlopesrocha/vulkan-engine`  
**Audited commit:** `79f4bf57435cd6187a676421f3e087c2875a8e5d` (`planetary: add multi-scale coordinate frames and camera trajectory foundation`)  
**Worktree:** isolated detached worktree `/tmp/opencode/historical-cities-task01` (clean before and after this audit)  
**Scope:** audit-only. No building generator, renderer, specification or procedural generation source was modified. The only repository change is this report (plus index entries in `docs/reports/README.md` and `docs/README.md`).

**Evidence convention.** `[S]` = static source, Git, asset or build observation. `[M]` = measured in this audit (CPU test/probe output, timestamped log). `[D]` = decoded archived diagnostic/runtime log or manifest produced earlier. `[E]` = estimate with stated arithmetic/assumptions; never presented as measured. `[C]` is not used because no RenderDoc capture was replayed for this audit.

---

## 1. Executive summary

**Verdict: the repository contains a historical single-building / single-landscape architecture foundation, not a civilization, settlement or city generator.** There is no class, function, scene kind, world-generation stage or data model that creates a settlement hierarchy, coherent urban blocks, streets connecting buildings, districts, growth/expansion, population/density data or city infrastructure networks. The entire "civilization" scope is the historical database (`src/world/history/`) and four independent laboratory generators under `src/world/civilizations/`:

1. `ResidentialBuildingGenerator` — detached residential buildings.
2. `ReligiousBuildingGenerator` — detached religious buildings.
3. `GardenGenerator` — detached designed gardens/landscapes.
4. `AgricultureGenerator` — detached agricultural/rural landscape parcels/farms.

All four are flat local plans in model-local X/Z, converted to `ArchitecturalPlan` SDF primitives and then to `vulkan-model` v1 JSON (`.vkmodel`), validated and stamped by `ModelDocument::stamp()` into the scene's opaque octree. They run inside lab scenes (`architecture-lab`, `religious-architecture-lab`, `garden-lab`, `agriculture-lab`), which line up entries side-by-side on a flat ground slab via `SceneDocumentScene` (`src/world/scenes/document/SceneDocumentScene.cpp:291-306`, `src/world/civilizations/*LabScene.cpp`). No lab generator samples terrain, roads, water or a city layout; there is no world-generation stage for civilization/settlements (Stage list A–I in `src/world/worldgen/WorldGenerationStage.hpp`).

Key verified findings:

| # | Finding | Evidence |
|---|---|---|
| 1 | **No civilization/settlement/city generator exists.** No `CityGenerator`, `Settlement`, `Village`, `District`, population or growth implementation was found in `src/`; the only "village" literal is a farm-scene well label. | `[S]` exhaustive search of `src/`, `tests/`, `assets/scenes/` |
| 2 | The historical database is substantial data: **34 regions, 29 periods, 24 cultures, 34 styles, 23 materials, 21 techniques, 72 typologies, 15 garden traditions, 22 garden plants, 37 crops, 23 agricultural practices, 13 agricultural systems, 129 examples, 14 sources**. It is knowledge data, not settlement data. | `[S]` `assets/history/european_civilizations.vkhistory`; `src/world/history/README.md`; counts verified with JSON parse |
| 3 | **Cultures/periods do not drive settlement form or growth.** `HistoricalDatabase` supplies compatibility/provenance and crop/garden/style filtering; culture IDs only add provenance in `ResidentialBuildingGenerator` (`ResidentialBuildingGenerator.cpp:768-772`) and filter database queries in garden/agriculture/validation. There is no civilization-level geometry. | `[S]` `src/world/history/HistoricalDatabase.*`, generator call sites |
| 4 | Regional presets **do** change building geometry for the ten Portuguese regions and several European regions, but only through one hard-coded `ArchitecturalStyleProfile` + eight plan-form emitters. | `[S]` `ArchitecturalStyleCatalog.cpp:237-561`, `ResidentialBuildingGenerator.cpp:830-853` |
| 5 | **All 34 styles have catalog entries, but residential geometry collapses them into shared presets.** Examples: `portuguese-romanesque`/`portuguese-gothic`/`portuguese-manueline`/`european-romanesque`/`cistercian-gothic` all emit the same 59-primitive generic flat house in a fixed non-vernacular context (`europe`, seed 42) and differ only in parameters/material metadata; seven modern styles share one 126–128-primitive flat-roof concrete box; `industrial` falls back to the generic house. | `[S]` `ArchitecturalStyleCatalog.cpp:35-235`; `[M]` `logs/historical-city-audit/style_matrix_probe.log` |
| 6 | The religious generator has **dedicated profile-driven geometry** (pointed/horseshoe arches, rose windows, stained windows, buttresses/flying buttresses, towers/minarets/bell gables, domes, vault ribs, portals, altars, cloisters, monastic ranges, mosque sahn, synagogue bimah/gallery) and is the richest architectural implementation. | `[S]` `ReligiousStyleCatalog.cpp:16-405`, `ReligiousComponents.cpp`, `ReligiousBuildingGenerator.cpp:190-831` |
| 7 | **Typology coverage is narrow.** Residential and religious generators cover subsets; agriculture covers farm buildings/mills/wine/olive buildings; commerce, industry, civic/administration, education/health, culture and most infrastructure typologies are catalog records only or absent. | `[S]` §6 matrix; `BuildingTypology` records in `.vkhistory` |
| 8 | **The agricultural visual pipeline drops its own records.** `AgriculturalLandscapeDesign::serializeModelDocument()` serializes only `plan`. `AgricultureLabScene` merges only `plan`. `AgriculturalPlanting`, `FieldParcel`, `LivestockHerd` etc. have no consumer anywhere outside `src/world/civilizations/` and tests. Only field slabs (`FlowerBed`/`Lawn`/`AdobeEarth`/`Hedge`) and a few capped crop-row strips are visible; tree crops have no SDF; animals have no geometry. | `[S]` `AgriculturalLandscapeDesign.cpp:107-109`, `AgricultureLabScene.cpp:40-85`, consumer grep; `[M]` `agriculture_probe.log` (150 plantings/livestock records; model contains neither) |
| 9 | The same record-only gap affects garden plantings (`GardenDesign::serializeModelDocument()` serializes only `plan`; `GardenLabScene` merges only `plan`; `GardenPlanting` is not rendered). | `[S]` `GardenDesign.cpp:95-97`, `GardenLabScene.cpp:40-85`; `[M]` garden probe: 55 plantings, model contains no plant records |
| 10 | **Road/path generation exists only for Open World terrain**: six linear feature types, constrained A* route planner, terrain cut/fill/grid wrapper, material paint, vegetation clearance. There is no road network/blocks/intersections/sidewalks/bridges/tunnels/retaining walls/building-access generation, and roads are not connected to any building generator. | `[S]` `src/world/linear/*`, `OpenWorldTerrain.hpp:1182-1310,1860-1940` |
| 11 | **Archived Maximum-quality renderer evidence exists** for the 35 lab scenarios (8 architecture, 9 religious, 9 gardens, 9 agriculture) plus 4 live-regeneration captures and one repeat: 40 PNGs under `/home/hdlrocha/vulkan-engine/logs/civilization-labs-validation/` (outside Git). Architecture/Religious are PASS; Gardens/Agriculture are PARTIAL (sparse plantings, ground clipping). No city/settlement renderer captures or videos exist. | `[D]` `logs/civilization-labs-validation/manifest*.json`; `docs/civilization_labs_runtime_validation_closure.tex` |
| 12 | **City-scale SDF budget risk is high.** A single modest residential building produced **276,613** raymarch nodes; a single French Gothic cathedral produced **1,116,785** nodes (15.2% of `NODE_CAP = 7,340,032`); a single agriculture landscape reached **1,273,413** nodes (17.3%). At ~0.2–1.1M nodes per building, a naive city of dozens of buildings would exceed the 7.34M-node / 32-root renderer table unless buildings are tiled into separate roots/chunks with stronger LOD, detail reduction, instancing/impostors or compressed representations. | `[D]` archived per-scenario logs; `[S]` `OctreeRaymarchRenderer.hpp:83-130`; `[E]` extrapolation from measured single-scene counts |

**Recommended first implementation task:** **A1 — Shared building program/typology contract and material/shape normalization** (§15). It is Vulkan-free, directly reuses the four existing generators, establishes the single API and capability registry that all later building, road, infrastructure and city tasks must call, fixes the `.vkmodel` shape/material gaps that would otherwise be duplicated, and is independently verifiable by CPU tests and existing lab-scene regression.

---

## 2. Repository state, build/test commands and verification performed

### 2.1 State

- Git HEAD: `79f4bf57435cd6187a676421f3e087c2875a8e5d` (detached `HEAD (no branch)`), commit date `2027-01-02T01:18:45+00:00`, subject `planetary: add multi-scale coordinate frames and camera trajectory foundation`.
- Working tree clean before audit (`git status --porcelain=v1` empty). Worktree directory: `/tmp/opencode/historical-cities-task01`.
- Existing build/test commands inspected: `Makefile` (`make -j8 debug`, `make docs`, `make commit`), `scripts/test_history_database.sh`, `scripts/test_residential_architecture.sh`, `scripts/test_religious_architecture.sh`, `scripts/test_historical_gardens.sh`, `scripts/test_historical_agriculture.sh`, `scripts/test_civilization_lab_controller.sh`, `scripts/test_linear_features.sh`, `scripts/test_model_documents.sh`, `scripts/capture_civilization_labs.py`.
- Existing civilization-related documentation/specifications inspected:
  - `docs/specs/european-historical-database.md`
  - `docs/specs/procedural-european-residential-architecture.md`
  - `docs/specs/procedural-religious-architecture.md`
  - `docs/specs/procedural-historical-gardens.md`
  - `docs/specs/procedural-historical-agriculture.md`
  - `docs/specs/terrain-aware-linear-features.md`
  - `docs/specs/architecture-connectivity.md`
  - `docs/specs/model-document.md`
  - `docs/specs/scene-document.md`
  - `docs/civilization_labs_runtime_validation_closure.tex`
  - `docs/european_civilizations_procedural_architecture.tex`, `docs/european_historical_database.tex`
  - `docs/procedural_european_architecture.tex`, `docs/procedural_religious_architecture.tex`, `docs/procedural_historical_gardens.tex`, `docs/procedural_historical_agriculture.tex`
  - `docs/README.md`, `docs/reports/README.md`
- Scene assets: `assets/scenes/architecture-lab.vkscene`, `religious-architecture-lab.vkscene`, `garden-lab.vkscene`, `agriculture-lab.vkscene`; historical data `assets/history/european_civilizations.vkhistory`; fixed landmark models `assets/models/landmarks/*.vkmodel`; stadium models `assets/models/stadium/*.vkmodel`; tree models `assets/models/trees/**`.
- No city/settlement demo scene, test, spec, report or asset exists.

### 2.2 Tests and probes run in this audit

All commands were run read-only under `/tmp/opencode/historical-cities-task01` with logs archived under `logs/historical-city-audit/` (Git-ignored). CPU suites were run under `flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock`.

| Run | Result | Log |
|---|---|---|
| `scripts/test_history_database.sh` | **150 checks, 0 failures** `[M]` | `logs/historical-city-audit/cpu-tests.log` |
| `scripts/test_residential_architecture.sh` | **96 checks, 0 failures** `[M]` | same |
| `scripts/test_religious_architecture.sh` | **118 checks, 0 failures** `[M]` | same |
| `scripts/test_historical_gardens.sh` | **162 checks, 0 failures** `[M]` | same |
| `scripts/test_historical_agriculture.sh` | **276 checks, 0 failures** `[M]` | same |
| `scripts/test_civilization_lab_controller.sh` | **252 checks, 0 failures** `[M]` | same |
| `scripts/test_linear_features.sh` | **Failed at link (pre-existing script source-list gap)**: undefined references to `MemoryAccounting::record*`, `MemoryReservation::*`, `MemoryBudgetController::admit` from `OctreeNodePayloadPool.cpp`/`TotalAllocator`; `src/core/memory/*.cpp` is absent from the script source list. No source was changed to make it pass. | `logs/historical-city-audit/linear_feature_test.log` |
| Read-only style probe (temporary probe in `logs/historical-city-audit/probe_style_matrix.cpp`) | All 34 styles generated a valid plan in fixed context (`region=europe`, `typology=house`, `year=1750`, `seed=42`); printed plan-form/roof/primitive counts/hashes. | `logs/historical-city-audit/style_matrix_probe.log` |
| Read-only agriculture/garden probe (temporary probe in `logs/historical-city-audit/probe_agriculture.cpp`) | Minho agriculture: 273 primitives, 7 parcels, **150 plantings**, 7 buildings, 6 irrigation, 23 structures, 1 herd, valid; serialized model 136,794 bytes and contains **no** planting/livestock records. Cloister garden: 138 primitives, **55 plantings**, 2 water features, 19 structures, valid; model has **no** `plantId` record. | `logs/historical-city-audit/agriculture_probe.log` |

**Not run in this audit:** `make -j8 debug` (audit-only change; no C++ was modified; the full debug build is expensive and the baseline build status belongs to prior closure evidence) and the GPU capture harness (no new visual claims are made; archived captures were read, not regenerated). This is documented here rather than claiming build/GPU verification. The archived closure report records a clean `make -j8 debug` and 35-scenario Maximum capture batch on 31 December 2026 (`docs/civilization_labs_runtime_validation_closure.tex`). The `test_linear_features.sh` link failure is a real current-HEAD finding: the existing road/linear test runner is not runnable as written.

---

## 3. Existing architecture map

### 3.1 Layers and ownership

| Layer / folder | Relevant files and responsibility | City relevance |
|---|---|---|
| `src/world/history/` | `HistoricalDatabase`, records (`HistoricalCulture`, `HistoricalPeriod`, `HistoricalStyle`, `HistoricalMaterial`, `BuildingTypology`, `Crop`, `AgriculturalSystem`, `GardenTradition`, …). Query filtering + provenance. | Knowledge base only; no settlement records. |
| `src/world/civilizations/` | `ArchitecturalMaterialRole`, `ArchitecturalPrimitive`, `ArchitecturalPlan`, `ArchitecturalComponents`, `ArchitecturalVariation`, `ArchitecturalStyleCatalog`, `ResidentialBuildingGenerator`, `ReligiousStyleCatalog`/`ReligiousComponents`/`ReligiousBuildingGenerator`, `GardenStyleCatalog`/`GardenGenerator`, `AgriculturalSystemCatalog`/`AgricultureGenerator`, `ArchitecturalValidator`/`ReligiousArchitectureValidator`/`GardenValidator`/`AgricultureValidator`, four `*LabRecipe`/`*LabScene`. | The entire procedural architecture/garden/agriculture implementation. |
| `src/world/landmarks/document/` | `ModelDocument` (`.vkmodel` parser/validator/executor/stamping), `ModelDocumentLibrary`. | Common geometry/stamping path used by civilization labs. |
| `src/world/scenes/document/` | `SceneDocument`/`SceneDocumentScene` (`.vkscene` dispatch and generic object interpreter). | Dispatches `architecture-lab`, `religious-architecture-lab`, `garden-lab`, `agriculture-lab`; no settlement scene kind. |
| `src/world/scenes/` | `Scene`, `LocalScene`, `SceneContentBuilder`, `OpenWorldTerrain`, `BiomeForestBuilder`, `LisbonTerrain`/`MadeiraTerrain`, `InlandWaterStamp`, `SceneTypeRegistry`/`SceneDocumentLibrary`. | Standard scene/octree integration, layers and optional terrain/forest/road fields. |
| `src/app/controllers/`, `src/app/scenes/`, `src/ui/widgets/` | `CivilizationLabController`, `ArchitectureLabWidget`, `ReligiousLabWidget`, `GardenLabWidget`, `AgricultureLabWidget`, `SceneManager::requestReplaceDocument`, `MyApp` lab sync/autotest. | Interactive lab regeneration and diagnostics only. |
| `src/world/linear/` | `LinearFeatureType/Style/Curve/VerticalProfile/Network`, `LinearRoutePlanner`, `RoadModifiedTerrainSurface`, `RoadPaintBrush`, `LinearFeatureMaterialResolver`, `LinearFeatureConfig`. | Terrain-aware roads/paths for Open World only. |
| `src/geometry/sdf/primitives/` | `RoadSpline`, `RoadDistanceFunction` plus generic primitives (`Box`, `Cylinder`, `Pyramid`, `ConvexPolyhedron`, `CrenellatedWall`, etc.). | Shared SDF primitive vocabulary. |
| `src/world/architecture/` | `ArchitectureModel`, `ArchitectureValidator`: scene-agnostic connectivity/accessibility/site JSON model and geometry-backed SDF validator (spaces, portals, corridors, stairs, ramps, lifts, signs, routes, site roads/parking/pedestrian paths/lighting zones). | Reusable **validator** reference; instantiated only for the football stadium (`assets/scenes/football-stadium-architecture.json`). Not a generator. |
| `src/geometry/octree/`, `src/render/passes/octree/`, `src/render/scene/` | `Octree`, SDF apply, payload pool, raymarch table (`OctreeRaymarchNode` 96 B, root 48 B), `OctreeRaymarchRenderer`, `SceneRenderer`, chunk residency, `LocalScene` layers. | Rendering/octree constraints that any city must fit. |
| `src/world/worldgen/` | Phase 11 coordinator and stages A–I (`WorldGenerationStage.hpp`), dependency graph, manifest/cache, `WorldGenerationCoordinator::buildLinearStage`. | World generation integration point; **no civilization/settlement stage exists**. |
| `src/world/vegetation/`, `src/world/trees/`, `src/world/plants/`, `src/world/wildlife/`, `src/world/ecology/` | Existing tree/grass/foliage/impostor and wildlife/ecology systems. | Reusable consumers for future crop/orchard/livestock integration; currently not connected to planting/herd records. |

### 3.2 Actual end-to-end geometry path

```
.vkscene sceneConfiguration.architectureLab / religiousLab / gardenLab / agricultureLab
        │  (SceneDocumentScene::ensureComponent / loadScene dispatch)
        ▼
*LabRecipe::fromJson ──► generator (Residential / Religious / Garden / Agriculture)
        │                          │
        │                          ├─ HistoricalDatabase queries + validation
        │                          ├─ ArchitecturalStyleProfile / system catalog
        │                          ▼
        │                  ArchitecturalPlan {primitives, rooms, openings, ...}
        │                  (+ record vectors: plantings/livestock/etc; NOT serialized for gardens/agriculture)
        ▼
*LabScene::loadScene: merge only plan primitives + flat ground slab
        ▼
ArchitecturalPlan::toModelDocumentJson() / serializeModelDocument()
        ▼
ModelDocument::deserialize() + validate()   (vulkan-model v1; procedural-only materials)
        ▼
ModelDocument::stamp(octrees[0], ...)       (octree.setMin/setLength/reset; per-operation Octree::apply)
        ▼
LocalScene Opaque octree layer              (3 default layers: Opaque Solid, Transparent Water, Video)
        ▼
Scene::buildRaymarchTable() ──► OctreeRaymarchRenderer (all layers; 96 B nodes, 32 roots, NODE_CAP 7.34M)
        ▼
Raymarch trace + shade + SDF shadows/GI/reflections (existing solid renderer)
```

The geometry path is genuine and validation-clean in the archived captures, but there is **no placement step against terrain, roads, water or other buildings**. `ArchitectureLabScene::loadScene`/`mergePlans` lays buildings along +X with `spacingMeters`; `ReligiousLabScene`/`GardenLabScene`/`AgricultureLabScene` do the same independently (`src/world/civilizations/*LabScene.cpp`). Each lab recipe caps entries (Architecture 16; Religious/Garden/Agriculture 12 — `*LabRecipe.cpp:valid()`), which is a comparison-line limit, not a city capacity.

---

## 4. Civilization and settlement capabilities

### 4.1 Capability audit

| Capability | Source location | Verified status | Gap / limitation |
|---|---|---|---|
| Civilization definitions | `assets/history/european_civilizations.vkhistory` (`cultures`: 24; `HistoricalCulture.hpp` fields `id/name/kind/regionIds/periodIds/styleIds/agriculturalSystemIds/gardenTraditionIds/cropIds/influences...`) | **Data catalog only.** Cultures are Roman, Lusitani, Suebi, Visigoths, Andalusí, Portuguese kingdom/north/south, Galician-Portuguese, Castilian, Catalan, French, Anglo-Saxon, Germanic, Flemish, Italian Renaissance, Greek, Byzantine, Cistercian/Benedictine/Order of Christ, Mudéjar, northern peasantry, Slavic. | No per-civilization generator, settlement form, language, law, urban typology, territory or population model. Culture IDs only affect database query scoring and provenance (`ResidentialBuildingGenerator.cpp:768-772`; garden provenance; agriculture/validator contexts). |
| Historical periods | DB `periods`: 29 (Palaeolithic–Contemporary; Portuguese/Roman/Byzantine/Al-Andalus etc.); `HistoricalPeriod` supports date range, regions, predecessors/successors, transitions | **Data + filtering.** `resolveYear()` chooses explicit year, period midpoint, style applicability or fallback (1500/1750). | No period-driven urban growth, building replacement, street layout evolution, historical phase layering or persistence. |
| Regional variants | DB `regions`: 34; `ArchitecturalStyleCatalog::regionalVariants()` returns 19 IDs (`ArchitecturalStyleCatalog.cpp:12-19`); `applyRegionPreset` handles Portuguese regions and selected European regions (`:237-561`) | **Geometry-affecting for residential.** Profiles and presets change plan form, roof, walls, materials, stairs, balconies, chimneys, cisterns, eira/espigueiro, etc. | Hand-coded branches, not fully data-driven; only residential uses the rich region presets. Religious region logic is lighter (`ReligiousStyleCatalog.cpp:350-395`); garden/agriculture use region-specific layouts but flat local context. |
| Settlement/city/village generation | — | **Not implemented.** No generator, no scene kind, no worldgen stage. | Must be created from scratch. |
| Density/population data | — | **Not implemented.** No settlement population, density, household count, parcel count, building count/coverage or occupancy model in `src/world/history/` or `src/world/civilizations/`. | DB has `HistoricalCulture` names/descriptions and examples, no numeric population/density fields. Only `width`/`depth`/floors/slope/planting density knobs exist per object. |
| Building placement | Lab line layout along X with spacing; agriculture internal yard/field placement (`AgBuilder::placeYard`, `placeInYard`, `canPlace`, `occupy` lines 380-720); garden internal layout grammars | **Implemented only inside a single flat local plan.** | No terrain height/slope sampling, water avoidance, road frontage, block/lot subdivision, setbacks, orientation to street, access validation or city-scale collision. |
| Ownership/functional classification | `AgriculturalBuilding::functionalRole` string + `ResidentialRoom::Function` room enum; `BuildingTypology` DB records | **Partial data.** Agriculture records function for farm buildings; residential rooms record functions; no parcel/plot ownership, tenancy, guild/administrative ownership or city function zoning. | Typology IDs are mostly metadata, not dispatch (`ResidentialBuildingGenerator` ignores most typology IDs except `casa-alentejana`/`monte`, `casa-algarvia`, `palheiro`, `casa-acoriana`, `casa-de-sobrado`, `domus`/`villa-rustica`, `courtyard-house`; `ArchitecturalStyleCatalog.cpp:536-560,622-645`). |
| Growth/expansion | — | **Not implemented.** No time stepping, construction phases, infill, migration, sprawl, densification, decline/abandonment. | Must be created. |
| Historical/regional generation parameters | Config structs (`ResidentialBuildingConfig`, `ReligiousBuildingConfig`, `GardenConfig`, `AgriculturalLandscapeConfig`) expose typology/style/period/region/culture/year/seed/width/depth/feature flags. | **Implemented per object** with deterministic validation. | No settlement-level historical parameters (city size, density, population, street pattern, fortification, waterfront, district mix, growth rate). |
| Procedural world integration | `OpenWorldTerrain` supports terrain/geology/climate/hydrology/erosion/ecosystem/linear features/World Genesis A–I; `SceneContentBuilder` forwards these fields. | **Not integrated with civilizations.** Labs never read an `OpenWorldTerrain` surface or field; `WorldGenerationData` contains no settlement data. | City generator must define and own a worldgen stage or scene builder integration, and use the final terrain surface/assembled environment rather than a flat plane. |
| Coherent urban structure vs independent placements | All four labs generate independent objects on a flat slab, side by side. | **Independent placements only.** | No blocks, plots, street walls, squares, easements, adjacency, district clustering or coherent urban morphology. |
| Village/town/large-city support | — | **None.** Only single-object lab comparisons and single landscape/farm layouts (max dimension ~260 m for agriculture, ~190 m garden, building 30 m). | Must add settlement-scale model, district/block layout, chunked generation and performance budgets. |
| Configurable size/density | Per object: building `width/depth/floors`; garden `width/depth/slopeDeg/plantingDensity/waterFeatureDensity`; agriculture `width/depth/slopeDeg/cropDensity/parcelSizeScale`; lab `spacingMeters` | **Implemented at object/lab scale only.** | No city radius/extent, building count/density, FAR, lot size, population, district count, etc. |
| Deterministic seeds | `ArchitecturalVariation` SplitMix64 streams seeded per generator (`ResidentialBuildingGenerator.cpp:791-792`; `ReligiousBuildingGenerator.cpp:234-236`; `GardenGenerator.cpp:27,1179`; `AgricultureGenerator.cpp:48,1988-1993`) | **Implemented and CPU-tested** (content hashes deterministic; different seeds vary). | Seed is per object/landscape; no settlement-level master seed + deterministic sub-streams per district/lot/road/building; tests do not cover cross-scale determinism yet. |
| Placement by terrain/roads/water/function | Agriculture uses synthetic `slopeDeg` terraces; garden uses synthetic slope/terrace count; building labs use flat ground; `OpenWorldTerrain` can paint roads, water, vegetation. | **Not implemented for cities.** Agriculture terrace layout is a flat local approximation (`AgBuilder::buildTerraces`, `AgricultureGenerator.cpp:255-290`) and has no connection to real terrain hydrology/water surfaces. | Must add terrain sampling/adaptation, water constraints, road/block-lot placement and function-aware siting. |
| Persistence | Configs/plans/designs serialize to JSON and `.vkmodel`; `.vkscene` stores recipes; labs reconstruct geometry deterministically on load. | **Recipe regeneration, not generated-world persistence.** No generated building/lot/city state save/load, revisioning or incremental persistence. | Need serializable city layout/building instances/road network/state and compatibility with `.vkscene`/scene export and chunk residency. |

### 4.2 Detail: how regional differences currently affect geometry

`ArchitecturalStyleCatalog::resolve()` (`ArchitecturalStyleCatalog.cpp:563-669`) selects either regional→style or style→regional order depending on whether the style is `portuguese-vernacular`. `applyRegionPreset()` sets geometry flags and ranges for:

- `portugal-minho` (two-storey covered stone house, external stone stair, balcony, veranda, espigueiro, eira, cistern, granite materials, tiled gable)
- `portugal-tras-os-montes` (granite/schist two-storey, slate roof, cellar/outbuilding, espigueiro/eira)
- `portugal-douro` (schist/granite two-storey, cellar/lagar wing, balcony, tile)
- `portugal-beira` (whitewashed lower wall + stone upper, external stair, cellar, espigueiro/eira)
- `portugal-estremadura` (single-storey whitewashed linear, hip roof, cellar, cistern)
- `portugal-ribatejo` (low whitewashed/earthen, Alentejo chimney, Alentejo wing/courtyard, eira)
- `portugal-alentejo` (single-storey whitewashed thick masonry, small high windows, low hip roof, Alentejo chimney, azulejo bench)
- `portugal-algarve` (single-storey whitewashed, flat açoteia roof/parapet, lattice shutters, Algarve openwork chimney, cistern)
- `portugal-madeira` (basalt/dark stone, steep thatched A-frame, timber loft)
- `portugal-azores` (whitewashed gabled, dark volcanic trim, veranda, cistern)
- `france`, `england`, `germany-central-europe`, `italy`, `greece`, `scandinavia`, `balkans`, `eastern-europe` (selected style/material/pitch changes; e.g., English medieval/northern-renaissance half-timbered upper floor; Italian/Greek courtyard/whitewash; Scandinavian pitch).

Geometry programme is then dispatched by `ArchitecturalStyleProfile::PlanForm` through six emitter functions (`emitStandardHouse`, `emitAlentejoWing`, `emitHalfTimbered`, `emitCourtyard`, `emitMadeira`, `emitRenaissanceOrModern`; `ResidentialBuildingGenerator.cpp:315-696,830-853`). `ornamentDensity`, `irregularity`, `earthWalls`, `volcanicStone`, `accentRole` and `gardenHint` are stored in the profile but most are **not read by the geometry generator** (only `smallWindows`, `symmetricFacade`, `azulejoAccent`, `courtyard`, `chimneyForm`, `roofForm`, feature booleans, dimensions, wall roles and `historicalMaterialIds` are used; verified with grep over generator/components).

---

## 5. Architectural style audit and style matrix

### 5.1 Catalog inventory and preset sharing

- Historical DB styles: 34 IDs. `ArchitecturalStyleCatalog::supportedStyles()` returns the same 34 IDs (verified set equality `[S]`/`[M]`). Every one has a `HistoricalStyle` record with structural/material/technique/roof/opening/vault/column/decorative/layout string lists, proportion ranges, applicability, evidence and examples.
- **Catalog entry ≠ implementation.** Residential `applyStylePreset()` (`ArchitecturalStyleCatalog.cpp:35-235`) only tests explicit branch IDs; all other style semantics fall through to generic parameters or are only applied through `characteristics.proportionRanges` and limited material-ID checks (azulejo/thatch/slate/basalt/adobe/timber).
- Style branches in the residential generator:
  - `roman-classical`: RomanDomus courtyard/columns/impluvium; rendered (`roman-iberian-courtyard-house`).
  - `medieval`, `gothic`, `northern-renaissance`: one shared HalfTimberedHall emitter (jettied two-storey, timber posts/beams, steep gable); rendered only medieval.
  - `italian-renaissance`, `french-renaissance`, `palladian`, `portuguese-mannerist`, `portuguese-neoclassical`, `neoclassical`: one shared RenaissanceSymmetric emitter (symmetric 2-storey, hip roof, central hall, two porch columns + entablature, balcony, courtyard flag); rendered only `french-renaissance` (`renaissance-residence`).
  - `baroque`, `rococo`, `portuguese-baroque`, `pombaline`: one shared symmetric 2-storey emitter (gable; `pombaline` switches to hip and disables courtyard; `rococo` only raises ornament density; azulejo accent); no residential capture.
  - `modernism`, `contemporary-european`, `postmodern`, `brutalism`, `art-deco`, `art-nouveau`, `portuguese-modernism`: one shared flat-terrace concrete emitter (horizontal floor bands, wide glazing, balcony; no style-specific curves/ornament/curtain wall); no residential capture.
  - `islamic-iberian`, `mudejar`: one shared courtyard emitter (hip/tile, whitewash, cistern, azulejo bench, fountain); religious Mudejar is rendered, residential not captured.
  - `romantic-historicism`, `gothic-revival`: one shared cross-gable generic house emitter; no turrets/tracery/revival detail in residential.
  - `portuguese-romanesque`, `portuguese-gothic`, `portuguese-manueline`, `european-romanesque`, `cistercian-gothic`: generic gabled linear house with thicker walls/small windows; Manueline only changes ornament density 0.75 vs 0.4; **not** a tower/nave/buttress/church generator (that is the separate religious generator).
  - `portuguese-vernacular`: styles semantics handled by regional preset + typology override, not a style preset branch.
  - `byzantine`: sets plaster walls/hip/courtyard flag only; no dome/cross-in-square/arches in residential.
  - `ancient-greek`: only becomes a courtyard/hip/whitewash house when `region == greece`; otherwise generic gable/flat house; no temple/columns/stoa/agora.
  - `industrial`: no branch at all; generic flat house (59 primitives in probe); no factory/warehouse/sawtooth/steel/brick-factory geometry.
- Religious `ReligiousStyleCatalog::resolve()` (`ReligiousStyleCatalog.cpp:16-405`) maps styles to `ReligiousArchitectureProfile` and `ReligiousBuildingGenerator` emits genuinely different components: Romanesque/Gothic/Cistercian, Manueline (star vault/ornament/cloister), Mannerist/Baroque/Rococo/Pombaline (whitewash or granite, gilded retable/azulejo, twin towers/dome), Byzantine (cross-in-square, pendentive dome, iconostasis), Islamic/Mudéjar (hypostyle columns/horseshoe arches/mihrab/minbar/sahn/minaret; synagogue bimah/gallery), Italian Renaissance (dome on drum, classical), French Gothic cathedral (flying buttresses/ambulatory/tracery). However Mannerist/Baroque/Rococo/Pombaline share one branch; Romanesque/European Romanesque/Cistercian share one branch (with monastery overrides); many details remain box/prism approximations.

### 5.2 Style matrix (all 34 catalog styles)

Legend: **Res** = residential generator (`ResidentialBuildingGenerator`), **Rel** = religious generator (`ReligiousBuildingGenerator`). "Dedicated" means a style-specific geometry branch/programme, not merely different material metadata. "Rendered" refers to the archived 35-scenario Maximum capture matrix plus CPU tests. Probe primitive counts in the fixed `europe/house/1750/seed=42` context are `[M]`.

| Style ID | Catalog entry | Res geometry / dedicated? | Rel geometry / dedicated? | Distinct material roles / materials | Rendered evidence | Status |
|---|---|---|---|---|---|---|
| `portuguese-vernacular` | DB + `supportedStyles` | Region-preset driven (Minho/Trás/Douro/Beira/Estremadura/Ribatejo/Alentejo/Algarve/Madeira/Azores); **yes** regional geometry; typology overrides | Generic Romanesque fallback; not dedicated | Granite/schist/limestone/adobe/tile/slate/thatch→ roles; 20 roles collapse to shared bases | **PASS** 5 residential captures (Minho, Trás, Alentejo, Algarve, Madeira); CPU tests cover others; agriculture houses use it | Implemented regional subset; not city-integrated |
| `portuguese-romanesque` | DB + supportedStyles | Generic gabled house (59 prims `[M]`); no dedicated residential geometry | **Yes** Romanesque profile (parish/chapel/monastery; tower/bell gable/rose/portal; barrel/timber roof) | Stone/tile/glass/timber; style list metadata | **PASS** `portuguese-romanesque-church` (Rel); no Res capture | Religious implemented; residential generic |
| `portuguese-gothic` | DB + supportedStyles | Generic gabled house (59 prims); no dedicated | **Yes** Portuguese Gothic (rib vault, pointed arches, buttresses, rose/stained glass, tower) | Stone/tile/glass/timber | **PASS** `portuguese-gothic-church` (Rel) | Religious implemented; residential generic |
| `portuguese-manueline` | DB + supportedStyles | Generic gabled house (59 prims; only ornamentDensity 0.75) | **Yes** Manueline (star vault, ornamented portal/finials, cloister, twin/single tower, falconry etc. via profile) | Limestone/granite/azulejo/glass/timber | **PASS** `manueline-monastery` (Rel, PARTIAL visual stone striping noted in closure) | Religious implemented; residential generic |
| `portuguese-mannerist` | DB + supportedStyles | Shared RenaissanceSymmetric branch (160 prims) | Shares Baroque branch | Plaster/stone/tile/azulejo; limited DB mapping | No capture | Shared presets; catalog-rich, geometry generic/shared |
| `portuguese-baroque` | DB + supportedStyles | Shared symmetric branch (137 prims) | **Yes** Baroque profile (whitewash/stone, twin towers, retable/azulejo, dome when configured) | Whitewash/stone/tile/azulejo/glass | **PASS** `portuguese-baroque-church` (Rel) | Religious implemented; residential shared |
| `pombaline` | DB + supportedStyles | Shared Baroque branch; Hip roof, no courtyard (137 prims) | Shares Baroque branch (whitewash/stone) | Plaster/azulejo/tile; typology catalog `warehouse`/`townhouse` not generated | No capture | Mostly data/boilerplate; no gaiola/arcade/Pombaline block |
| `portuguese-neoclassical` | DB + supportedStyles | Shared RenaissanceSymmetric branch (154 prims) | Falls to generic Romanesque fallback | Stone/plaster/tile/glass | No capture | Shared; no theatre/station/portico typologies |
| `portuguese-modernism` | DB + supportedStyles | Shared modern flat-concrete branch (127 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass/paving | No capture | Shared; no modernist school/museum/station |
| `roman-classical` | DB + supportedStyles | **Yes** RomanDomus courtyard/peristyle/impluvium/triclinium (87 prims `[M]`; 85 in capture recipe) | Generic Romanesque fallback | Plaster/tile/stone trim/azulejo accent | **PASS** `roman-iberian-courtyard-house` (Res); **PASS** `roman-iberian-estate` agri residential house (partial visual) | Implemented residential subset; no temple/theatre/amphitheatre/forum/thermae |
| `gothic` | DB + supportedStyles | Shared medieval half-timbered branch (153 prims) — historically incongruous generic residential | **Yes** Gothic profile (French/other; pointed arch, rib vault, flying buttress, cathedral) | Stone/slate/tile/glass/timber | **PASS** `french-gothic-cathedral` (Rel); Res not captured | Split: Rel rich; Res shared/generic |
| `medieval` | DB + supportedStyles | Shared medieval half-timbered branch (153 prims) — **dedicated plan form** | Generic Romanesque fallback unless style/region mapping | Plaster/timber/slate/tile | **PASS** `medieval-half-timbered-house` (Res); agri open-field house CPU | Implemented residential vernacular; other medieval typologies not |
| `european-romanesque` | DB + supportedStyles | Generic gabled house (59 prims) | **Yes** shares Romanesque branch | Stone/tile/slate/timber | No direct capture | Shared |
| `cistercian-gothic` | DB + supportedStyles | Generic gabled house (59 prims) | **Yes** Romanesque/Cistercian profile; monastery overrides (cloister/ranges) | Stone/tile/slate/timber | **PASS** `european-medieval-monastery` (Rel) | Religious implemented for monastery/church |
| `northern-renaissance` | DB + supportedStyles | Shared medieval half-timbered branch (159 prims) | Falls to generic Romanesque fallback | Plaster/timber/slate/tile | No capture | Shared; stepped gables/dormers/brick not distinct |
| `french-renaissance` | DB + supportedStyles | Shared RenaissanceSymmetric branch (159 prims) | Falls to generic Romanesque fallback | Plaster/tile/stone trim | **PASS** `renaissance-residence` (Res, typology `manor-house`) | Implemented generic symmetric; no château/dormer/turret |
| `italian-renaissance` | DB + supportedStyles | Shared RenaissanceSymmetric branch (160 prims) | **Yes** Italian Renaissance profile (dome on drum, classical, basilica) | Plaster/tile/marble/stone | **PASS** `italian-renaissance-church` (Rel) | Religious implemented; residential shared |
| `baroque` | DB + supportedStyles | Shared Baroque branch (137 prims) | Shares Baroque branch | Plaster/azulejo/tile/glass | No capture | Shared residential; Rel generic Baroque |
| `rococo` | DB + supportedStyles | Shared Baroque branch (137 prims; ornamentDensity only) | Shares Baroque branch with density 0.85 | Plaster/azulejo/tile | No capture | Shared; no rocaille geometry |
| `palladian` | DB + supportedStyles | Shared RenaissanceSymmetric branch (159 prims) | Falls to generic Romanesque fallback | Plaster/tile/stone/glass | No capture | Shared; no portico/pediment/villa wings |
| `neoclassical` | DB + supportedStyles | Shared RenaissanceSymmetric branch (160 prims) | Falls to generic Romanesque fallback | Plaster/tile/stone | No capture | Shared; no pediment/rotunda |
| `romantic-historicism` | DB + supportedStyles | CrossGable roof flag only (135 prims) | Falls to generic Romanesque fallback | Stone/plaster/tile/slate | No capture | Shared/generic; no turrets/romantic palace |
| `art-nouveau` | DB + supportedStyles | Shared modern flat-concrete branch (128 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass (style iron/tile hints ignored) | No capture | Shared/generic; no curved ornament/ironwork |
| `art-deco` | DB + supportedStyles | Shared modern flat-concrete branch (128 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass | No capture | Shared/generic; no stepped parapets/cinema |
| `modernism` | DB + supportedStyles | Shared modern branch (126 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass/paving | No capture | Shared/generic; no pilotis/ribbon/curtain wall |
| `brutalism` | DB + supportedStyles | Shared modern branch (126 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass | No capture | Shared/generic |
| `postmodern` | DB + supportedStyles | Shared modern branch (126 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass | No capture | Shared/generic |
| `contemporary-european` | DB + supportedStyles | Shared modern branch (126 prims) | Falls to generic Romanesque fallback | ModernConcrete/glass | No capture | Shared/generic |
| `byzantine` | DB + supportedStyles | Only plaster/hip/courtyard flags; generic gabled house (59 prims) | **Yes** Byzantine cross-in-square dome/iconostasis | Plaster/tile/stone/timber | **PASS** `byzantine-church` (Rel) | Religious implemented; residential generic |
| `islamic-iberian` | DB + supportedStyles | **Yes** courtyard-plan branch (95 prims; whitewash/cistern/azulejo/fountain) | **Yes** Mosque hypostyle/minaret/sahn/horseshoe profile; also Mudéjar branch by config | Whitewash/tile/azulejo/brick→roles | No direct Res capture; Islamic garden/agri huerta CPU/lab partial | Residential courtyard generic; Rel mosque implemented |
| `mudejar` | DB + supportedStyles | Same courtyard branch (95 prims) | **Yes** Mudéjar church profile (horseshoe arches/artesonado/tower) | Whitewash/tile/azulejo/brick | **PASS** `spanish-mudejar-church` (Rel) | Implemented religious subset |
| `ancient-greek` | DB + supportedStyles | Only when `region=greece`: courtyard/hip/whitewash house (59 prims in `europe`); no temple/columns/stoa/agora | Falls to generic Romanesque fallback | Plaster/tile/stone | No capture | Catalog-only/very incomplete |
| `gothic-revival` | DB + supportedStyles | Shared CrossGable branch (135 prims) | Falls to generic Romanesque fallback | Stone/slate/plaster | No capture | Shared/generic |
| `industrial` | DB + supportedStyles | **No style branch**; generic gabled house (59 prims); no factory/warehouse | Falls to generic Romanesque fallback | Generic plaster/tile/stone (brick/steel/glass/corrugated ignored in roles) | No capture | **Catalog-only / not implemented as industrial architecture** |

### 5.3 Material role spine (verified)

`ArchitecturalMaterialRole` has 20 roles mapped to `SceneMaterialTable` procedural bases (`ArchitecturalMaterialRole.cpp:37-63`):

- `StoneWall` 0, `Whitewash` 90, `Plaster` 93, `AdobeEarth` 91, `RoofTile` 36, `RoofSlate` 103, `Thatch` 3, `Timber` 32, `TimberFloor` 53, `Paving` 58, `StoneTrim` 89, **`Glass` 0**, `Metal` 97, `Azulejo` 107, `DarkStone` 101, `ModernConcrete` 12, **`Hedge` 3**, `Lawn` 22, **`Water` 0**, **`FlowerBed` 3**.
- Collisions are real: Glass and Water reuse base 0 (stone wall texture) with HSV tint; Thatch/Hedge/FlowerBed reuse base 3 (grass texture) with HSV tint. All are procedural-only and accepted by `ModelDocument` (bases 0..112 or stadium 199..252, `ModelDocument.cpp:664-698`). Distinctness relies only on HSV tinting and geometry; there are no dedicated glass/water/thatch material recipes in the architectural path.
- `architecturalMaterialRoleForHistorical()` maps DB material IDs to roles (granite/limestone/sandstone/schist→StoneWall or Whitewash; basalt-volcanic→DarkStone; brick→Plaster/StoneWall; adobe/rammed-earth→AdobeEarth/Whitewash; lime-plaster→Whitewash; terracotta-tile→RoofTile; slate→RoofSlate; thatch→Thatch; timber→Timber; azulejo→Azulejo; glass→Glass; reinforced-concrete→ModernConcrete; wrought-iron/steel→Metal; fallback→StoneWall/DarkStone) (`ArchitecturalMaterialRole.cpp:92-114`). Several DB material IDs (`marble`, `cork`, `corrugated-iron`, `glass-curtain-wall`) have no distinct role mapping result.

### 5.4 Existing architectural components and minimum reusable kit

Implemented reusable components:

- `ArchitecturalComponents` (`ArchitecturalComponents.cpp`): primitive boxes/prisms/pyramids/cylinders; rectangular opening cuts; door leaf/stone jambs/lintel/step; window glass/sill/lintel/mullion/shutters/lattice; roof forms (flat terrace + parapets + tile copings, hip pyramid + cornice, gable/steep-thatch/cross-gable prism + eave fascia); chimney (simple, Alentejo, Algarve openwork, Madeira); external stone stair + landing + parapet; balcony slab/rails/balusters; veranda floor/roof/posts/rail; hearth/firebox/mantel/azulejo back; interior stair; column row (cylinder + capital + base, no orders); espigueiro (mushroom stones/slatted chamber/gable roof); outbuilding wing; eira; cistern; azulejo bench; fountain basin/spout; half-timbering (sill/head beams/posts). **No true arches/vaults, no stair handrail detail beyond parapet, no doors with arched heads in residential (the `arched` opening field is unused in geometry), no columns orders/entablature systems, no pediments, no cornice modillions, no balustrade stone railings, no galleries/arcades as multi-bay connected structures (except row loops), no domes in residential, no windows with tracery/mullions beyond one vertical bar.**
- `ReligiousComponents` (`ReligiousComponents.cpp`): portal with jambs/lintel/tympanum/finials/door/steps; rose window cut/glass/spokes/hub; stained window with optional two angled pointed-arch head blocks; buttress/pinnacle; flying buttress pier/flyer; square tower with walls/string courses/belfry cuts/louvers/pyramid spire/cross/room; bell gable with arch cut/bell/cross; dome drum/windows/cornice/ellipsoid shell/lantern/cross; vault ribs transverse/diagonal/lierne boxes; altar/dais/table/mensa/retable; choir stalls; pulpit; pews; cloister; monastic range. **Still box/prism approximations for arches, vault curvature, tracery, sculpture, tile panels and furnishing.**
- Garden and agriculture own helpers (`GardenBuilder::pavilion/statue/glasshouse/parterre...`, `AgBuilder::addChannel/addReservoir/addWell/addWaterWheel`, building special cases).
- `ArchitectureModel`/`ArchitectureValidator` reusable site/connectivity schema and geometry-probe validator.

**Minimum reusable architectural component expansion needed for distinctive historical styles without a duplicate pipeline:** a data-driven `ArchitecturalComponentKit` built on the existing `ArchitecturalPrimitive`/`.vkmodel` path should add: (1) true arch/opening primitives (round/pointed/horseshoe/lobed/segmental) usable as wall cut + trim, with jamb/profile parameters; (2) column/order grammar (base/shaft/capital/entablature, Doric/Ionic/Corinthian/Tuscan/Composite, pilasters, engaged columns) and connected arcades/colonnades/stoa/riwaq; (3) wall assembly grammar (plinth/ashlar/rubble/rustication/half-timber panels/buttress bays, string courses/cornices/corbels/crenellations/merlons) rather than bare boxes; (4) roof/ceiling grammar (gable/hip/cross-gable/mansard/stepped-gable/shed/sawtooth/dome/vault/coffered/artesonado/dormers/skylights) with roof eaves/ridge/tiles; (5) window/door grammar (lancet/tracery/rose/mullioned/transomed/shopfront/arcade/awning/oriel/bay/lattice/mashrabiya/grille/portal) with frames/reveals; (6) courtyard/gallery/balcony/loggia/veranda/parapet/balustrade/terrace/stair/exterior stone stair components; (7) tower/minaret/bell-gable/spire/dome/lantern/finial; (8) decoration/surface detail components (azulejo panel, painted frieze, corbels, modillions, quoins, stone relief band, plaques, signage, chimney pots); (9) material role expansion/recipes (glass, transparent/water, thatch, marble, brick, tile/azulejo, corten/iron/steel, wood species, plaster/render, concrete) with distinct materials and physical parameters. Every component should emit into `ArchitecturalPlan`/`.vkmodel` so the existing octree/raymarch/material path remains the only geometry pipeline.

---

## 6. Building typology audit

`BuildingTypology` catalog has 72 records (17 residential, 12 rural, 12 religious, 18 civic, 4 defensive, 4 infrastructure, 3 garden, 1 industrial, 1 settlement: `bridge-quarter`). The table below covers every typology family/type requested in the task; "catalog" = DB record/style links/provenance/validation only; "implemented" = actual geometry emitter exists. **None is integrated into a city generator because none exists.**

Classification key: **F+R** = fully implemented geometry + renderer-validated (lab capture PASS); **F+NR** = implemented + rendered but not integrated into city; **I-NI** = implemented but not integrated (and/or only partial renderer evidence); **INCOMPL** = geometry incomplete/generic approximation; **CAT** = only data/catalog entry; **NI** = not implemented (not even a DB typology).

| Family | Type / catalog ID | Generator path & evidence | Classification |
|---|---|---|---|
| **Residential** | Ordinary house (`house`), rural house (`farmhouse`) | `ResidentialBuildingGenerator`: region/style plan forms (standard house) | **F+NR** for Portuguese regions / style captures; generic fallback elsewhere; not city-integrated |
| | Urban townhouse (`townhouse`) | Same generator; typology not dispatched (generic house unless style/region says otherwise); no row/party-wall/street-facing handling | **INCOMPL** (generic) |
| | Apartments / multi-storey residential (`apartment-building`) | `floors` 1–4, stair; no apartments/multiple units/shopfronts/balconies by bay; style modern flat box only | **INCOMPL** |
| | Courtyard house (`courtyard-house`) | `emitCourtyard` with four wings/arcade/fountain | **I-NI** (implemented; not in 8-scene capture, CPU tested indirectly) |
| | Mansions / palaces / manor houses (`palace`, `manor-house`, `country-house`) | `manor-house` rendered via `french-renaissance` (RenaissanceSymmetric); `palace`/`country-house` generic symmetric unless style/region; no palace wings/enfilade/portico/garden integration | **INCOMPL** generic residential |
| | Worker housing / row housing | No typology or emitter | **NI** |
| | Regional types (`casa-de-sobrado`, `casa-alentejana`, `casa-algarvia`, `palheiro`, `casa-acoriana`, `monte`, `quinta`, `villa-rustica`, `villa`, `insula`) | Region/typology overrides; some captured/tested (`casa-de-sobrado`, `monte`, `casa-algarvia`, `palheiro`, `domus`, `villa-rustica`); `insula`/`villa` generic; `quinta` used as agriculture house typology but generic plan form | **F+NR/I-NI** depending on type; `insula`/`villa` **INCOMPL** |
| **Commerce** | Shops (`shop`), shopfronts | `ResidentialOpening::Kind::ShopFront` exists in schema and detail code, but `ResidentialGenerator` never emits it; no shop building emitter; DB `shop` catalog only | **CAT / NI** |
| | Bakeries, butchers, taverns, inns, restaurants, cafes, markets, market halls, trading houses | No DB records for most; no generators | **NI** |
| | Warehouses (`warehouse`) | DB typology only; no warehouse emitter (agriculture `Storage`/`Shed` are simple farm halls) | **CAT** |
| **Industry / production** | Blacksmiths, foundries, carpentry, pottery, textile workshops, tanneries, sawmills, breweries, factories (`factory`), mines, quarries | No emitters; `factory` catalog only; `workshop` only a simple `AgriculturalBuilding::Workshop` farm hall | **NI / CAT** |
| | Mills (`mill`, `lagar`, `adega`; `Mill`/`WaterMill`/`WindMill`/`WineCellar`/`OlivePress` agri records) | `AgricultureGenerator.cpp:429-530`: simple hall + water wheel / windmill sails+hub / wine vat / press basin; `addWaterWheel`; rendered only in partial agriculture captures | **I-NI** (simple geometry; agriculture-lab only) |
| **Agriculture** | Barns (`barn`), stables (`stable`), animal shelters (`AnimalShelter`), granaries (`granary`), espigueiro (`Espigueiro`), pombal/dovecote (`pombal`, `dovecote`), eira (`eira`), drying floor, storage, sheds, farmhouse/estate house/villa rustica/palheiro | `AgriculturalBuilding` types 20; `AgricultureGenerator` `simpleHall`, `addAuxBuilding`, `addEspigueiro`, `addEira`, residential main house via `ResidentialBuildingGenerator`; agricultural captures PARTIAL | **I-NI** (implemented lab-only; not city; simple forms) |
| | Silos, dairy buildings, food processing (beyond mills/press/wine), irrigation facilities | No dedicated silo/dairy/food-processing buildings. Irrigation features implemented in agriculture generator (`IrrigationFeature` + channel/reservoir/well/trough/waterwheel/cistern/levada/acequia geometry) | **NI / I-NI** |
| **Civic / administration** | Town halls (`town-hall`), courts, prisons, police/guard stations, barracks, customs buildings | `town-hall` DB/catalog only; no generator; rest absent | **CAT / NI** |
| | Castles (`castle`), fortifications (`fortification`), alcazaba (`alcazaba`), towers (`tower`), city gates | DB/typology catalog only; fixed Lisbon `castelo-sao-jorge.vkmodel` is a landmark asset, not procedural generator | **CAT / NI** (landmark asset separate) |
| **Education / science / health** | Schools (`school`), universities, libraries (`library`), archives, laboratories, observatories, hospitals (`hospital`), infirmaries, pharmacies, public baths (`bath-house`) | `school`, `library`, `hospital`, `bath-house` DB/catalog only; no generators; remaining absent | **CAT / NI** |
| **Culture / entertainment** | Theatres (`theatre`), concert halls, museums (`museum`), galleries, stadiums, arenas, sports facilities | `theatre`/`museum`/`amphitheatre` catalog only; football stadium complex is a bespoke `SceneProgram`/`.vkmodel` scene (`assets/scenes/football-stadium.vkscene`, `assets/models/stadium/*.vkmodel`), not a generic typology generator; no arenas/concert halls/galleries/sports generator | **CAT** (+ bespoke stadium demo) |
| **Religious** | Churches (`church`, `parish-church`), cathedrals, chapels (`rural-chapel`), monasteries/abbeys/convents (`monastery`, `abbey`, `convent`), basilica/pilgrimage/collegiate (`basilica`), mosques (`mosque`), synagogues (`synagogue`), temples (`temple`) | `ReligiousBuildingGenerator` supports 12 typologies; 9 rendered PASS (Romanesque, Gothic, Manueline, Portuguese Baroque, French Gothic, Byzantine, Mudéjar, Italian Renaissance, Cistercian monastery); chapel/mosque/synagogue CPU smoke only; `temple` falls back to Romanesque parish (not dedicated); `Protestant`/`Other` traditions lack distinct profiles | **F+R/F+NR** for 9 captured; **I-NI** others; **INCOMPL** `temple`/Protestant |

**Reusable functionality:** `ArchitecturalPlan`/`ArchitecturalPrimitive`/`.vkmodel` emission + validators; `ArchitecturalComponents`/`ReligiousComponents`; `ResidentialBuildingGenerator` shareable main-house call; `AgricultureGenerator` farm building helpers; `HistoricalDatabase` query/provenance; `GardenGenerator` pavilion/glasshouse/statue/parterre helpers; `ArchitectureValidator` geometry-probe accessibility checker; `ArchitecturalVariation` deterministic streams; lab/controller/widget schema and `SceneDocumentScene` dispatch. **Missing reusable functionality:** a common typology dispatch/registry, urban building archetype parameter schema, mixed-use/floor-stack programme, shopfront/material signage, interior/furniture generation, construction-phase variants, and any urban-scale placement/road/utility interfaces.

---

## 7. Road and mobility audit

### 7.1 Implemented source

- Types/styles: `src/world/linear/LinearFeatureType.*` defines `MainRoad`, `SecondaryRoad`, `RuralRoad`, `WalkingPath`, `HikingTrail`, `DirtTrack` (6 types); `LinearFeatureStyle` holds width/shoulder/max grade/cut/fill/camber/banking/terrain adaptation/vegetation clearance/surface/paint margin; `defaultLinearFeatureStyle` presets (spec table: Main 10 m asphalt, Secondary 7 m, Rural 4.5 m gravel, Walking 1.8 m stone, Hiking 1.2 m natural trail, Dirt 3.2 m). `LinearFeatureSurface` has `Asphalt`, `Gravel`, `CompactedEarth`, `Dirt`, `Stone`, `NaturalTrail`.
- Curve/network: `LinearFeatureCurve` (variable-width cubic Hermite curve, arc-length frames, closest point, curvature); `LinearFeatureVerticalProfile` (original/desired/adapted/cut-fill layers, grade-limit projection, cut/fill bounds); `LinearFeatureNetwork` (immutable curves/profiles/spatial bins/nearest hit/height delta/clearance/influence bounds/memory/`withUpdatedFeature`).
- Route generation: `LinearRoutePlanner` bounded deterministic A* over `EnvironmentalField` (mask now includes elevation, slope, orientation, curvature, ridge/valley, geology, rock, formation, moisture, hydrology flow/channel/proximity/moisture/wetland/flood, erosion; hard water/slope/grade constraints; soft costs; 8-neighbour, max 256×256 cells; RDP/simplify/smooth; `resolveRequests`).
- Terrain adaptation: `RoadModifiedTerrainSurface` bakes a conservative `TerrainColumnGrid` over the base Classic/Fibonacci/Geological/Eroded surface with per-node `base + heightDelta`; incremental `updateNetwork`; provides `HeightFunction`/`SignedDistanceFunction`.
- Material paint: `LinearFeatureMaterialResolver` returns **existing** `SceneMaterialTable` indices by surface/geology (asphalt 13, stone 75..77, gravel 15/49/50, compacted earth 1/66/7/17/24/25, dirt 1/49/66/21/8, natural trail 21/66/10/49/1); `RoadPaintBrush` feeds existing `PaintSignedDistanceOperation`; `OpenWorldTerrain::paintLinearFeatures()` (`OpenWorldTerrain.hpp:1860-1940`) samples each feature into a `RoadSpline`/`RoadDistanceFunction` ribbon and paints opaque terrain at `paintTile` (min config/terrain tile, default 4 m). No new material/mixer/shader.
- Integration: `OpenWorldTerrain::loadScene` stages (`OpenWorldTerrain.hpp:1182-1310`): optional pre-road field → route resolve → network build → optional `RoadModifiedTerrainSurface` → final environment/vegetation density field → stamp terrain → paint road materials (lines 1756-1770) → stamp water → forest with `linearFeatures` clearance. World Genesis Stage H (`WorldGenerationCoordinator.cpp:796-835`) resolves requests, builds network and wraps terrain; disabled by default (`LinearFeatureConfig::enabled=false`). `VegetationDensityField`, `TreeImpostor`, `VegetationSampler`, `MyApp` consume clearance.

### 7.2 Capability determination

| Capability | Status | Evidence / limits |
|---|---|---|
| Main/secondary/rural/industrial/urban/residential/pedestrian/market road classes | **Partial** via data-driven width/style on 6 feature types. No semantic class map for residential/industrial/market; a narrow historical street is possible by editing style width/surface, not a distinct class/network generator. | `LinearFeatureType.hpp:7-16`, `LinearFeatureStyle.*` |
| Generated connected networks / coherent blocks | **Not implemented.** Only individual authored features and independent route requests. No block/parcel/face generation, no junction node/edge graph, no topology or street-facing blocks, no loop/intersection creation. | `LinearFeatureNetwork` holds independent curves; no intersection resolver; `LinearRoutePlanner` plans point-to-point routes |
| Generation algorithm | Authored control points or bounded A* `routeRequests` over environmental field; not a settlement/road-network generator. | `LinearRoutePlanner::plan/resolveRequests` |
| Geometry | **Terrain-adapted heightfield only**, no road slab/mesh/curb/gutter geometry. Surface is painted onto existing terrain octree; no raised road SDF or bridge deck. | `RoadModifiedTerrainSurface`, `paintLinearFeatures` |
| Terrain adaptation | **Implemented** grade/cut-fill envelope, camber, banking, conservative grid, incremental region update; default disabled; cannot represent narrower features than grid/paint resolution. | `LinearFeatureVerticalProfile`, `RoadModifiedTerrainSurface`, spec limitations |
| Surface materials | **Implemented** existing material indices + geology/shoulder logic; no lane markings, cobble pattern layout, wear tracks, curbs, sidewalks, drainage channels, or snow/wet material specifics beyond existing material system. | `LinearFeatureMaterialResolver.cpp`, `RoadPaintBrush.cpp` |
| Intersections | **Not implemented.** Overlapping routes average deltas; no junction geometry, turning radii, crossing priorities, lane connections, signals/signs, crosswalk or corner curbs. | `LinearFeatureNetwork::heightDeltaAt` overlap weighted average; no junction code |
| Sidewalks / pedestrian paths | WalkingPath/HikingTrail types exist as separate narrow features; no sidewalk attached to road, curb separation, crosswalk or pedestrian zone; garden/agriculture path segments are separate local SDF boxes. | `LinearFeatureType.hpp`; `GardenGenerator::pathSegment`, `AgBuilder::pathSegment` |
| Bridges / tunnels / retaining walls | **Not implemented as transport structures.** Hard water constraint rejects water crossings; no bridge/tunnel/embankment/retaining-wall generator. Retaining walls exist only as agriculture terrace/garden retaining structures; a fixed bridge and aqueduct landmark `.vkmodel` exist for Lisbon. | `LinearRoutePlanner::evaluateCell` waterBlocked; `assets/models/landmarks/ponte-25-abril.vkmodel`, `aqueduto-aguas-livres.vkmodel` |
| Connectivity / building access | **Not implemented.** `LinearFeatureNetwork` has no access graph or building association; buildings are not placed along roads; agriculture farms use their own local yard paths (`placeYard`/`connectFields`) unrelated to `LinearFeatureNetwork`. `ArchitectureValidator` can validate declared site roads/pedestrian paths against an SDF probe, but no generator creates those documents except the stadium. | `OpenWorldTerrain` paint/forest only; `ArchitectureValidator.cpp:676-994` |
| Navigation/pathfinding | A* **route planning** for linear features over static environmental field exists; no agent/navigation mesh, street graph search, building-to-building routing or traffic simulation. | `LinearRoutePlanner`; `ArchitectureValidator` journey graph validation only |
| Connected blocks vs isolated segments | **Isolated segments only** for linear features; road paint can overlap but is not a connected street network; garden/agriculture layouts have internal paths/partial enclosures but no blocks/frontage system. | `[S]` |

**Verification limitation:** `scripts/test_linear_features.sh` (claimed 136 checks in spec) failed at link on current HEAD because the script omits `src/core/memory/*.cpp` (undefined `MemoryAccounting`/`MemoryBudgetController`/`MemoryReservation` symbols from `OctreeNodePayloadPool.cpp`). This audit did not edit the script. The road code is therefore source-audited and its CPU suite is currently not runnable via its documented runner; an integration fix belongs in the first road workstream (D1) and should be treated as a pre-existing verification gap.

---

## 8. Urban infrastructure audit

| Domain | Implemented geometry | Functional system | Data-only | Missing | Integration status |
|---|---|---|---|---|---|
| **Water supply** (wells, fountains, cisterns, water towers, aqueducts, channels, reservoirs, distribution) | `ArchitecturalComponents::addCistern/addFountainBasin` (residential courtyards/bench); `GardenGenerator` fountains, basins, pools, rills, canals, channels, cascades, water stairs, wells, reservoirs, aqueducts (`GardenWaterFeature` + plan boxes/cylinders; note `Role::Water` uses stone base 0 with blue HSV); `AgricultureGenerator` wells, reservoirs/tanks, channels, ditches, levadas, acequias, water wheels, troughs, cisterns (`IrrigationFeature` records + plan geometry, `AgricultureGenerator.cpp:297-378`); `HydrologyWaterStamp` river paint/lake prisms for Open World; fixed Lisbon aqueduct `.vkmodel`; `OpenWorldTerrain::stampWater` sea slab. | **None** for city distribution: no pipe/aqueduct network graph, pressure/gravity solver, source-to-house connections, potability/consumption, maintenance. Hydrology is static terrain analysis/visual water, not city supply. | `GardenWaterFeature`/`IrrigationFeature` records; `HydrologyField`/`HydrologyEvolution*` analysis fields | Water towers; street hydrants/public standpipes; urban bath supply; connected distribution; cistern/well service radii; maintenance/flow simulation; drainage separation | Local-plan only (garden/agriculture labs); no `CityInfrastructure` or utility graph; role `Water` is not a real water-surface material path |
| **Drainage / sanitation** | No dedicated geometry. Irrigation ditches/channels are supply, not storm/sewage; garden rills/canals are ornamental. | None. Weather `SurfaceWaterSettings.drainageRate` is a material/wetness parameter, not urban drainage. `HydrologyField` computes runoff/wetlands/flood susceptibility for terrain, not street gutters/sewers. | Hydrology fields; `AgriculturalStructure::Ditch` record | Gutters, curbs, storm drains, culverts, sewers, cesspits, waste collection, sanitation facilities, latrines, drainage network | **Missing** |
| **Energy** (historical mills/mechanical power, electrical, substations, distribution, street lighting) | Historical mills: `AgriculturalBuilding::Mill/WaterMill/WindMill` simple SDF forms + water wheel/windmill sails (`AgricultureGenerator.cpp:456-495`); water wheels as irrigation features. Street lighting: `ArchitectureModel::LightingZone` fixtures are data + geometry probe validation only; stadium `.vkmodel` has floodlights/floodlight spots; no city street lamps generator. | No mechanical power network, electrical grid, substation or distribution system; lighting zone validator only. | `ArchitectureModel` site/lighting schema (stadium JSON); mill-type records | Power generation/distribution, street lighting generation, fuel/energy storage, public lighting schedule | Mills local/agriculture only; lighting validation reusable but no generator |
| **Transport / logistics** (ports, docks, railway stations, depots, stables, terminals, warehouses, loading) | Agriculture `Stable`/`Barn`/`Storage` simple halls; `AgriculturalStructure::AccessTrack`/`Path`/`FieldGate`; `ArchitectureModel` site roads/parking/pedestrian paths (stadium JSON only); fixed Lisbon bridge `.vkmodel`; no station/dock/warehouse geometry; `BuildingTypology` has `station`, `warehouse`, `bridge`, `road`, `aqueduct`. | No logistics, warehousing capacity, transport network, port/rail system or vehicles link (Vehicle Lab is separate). | Typology catalog; `ArchitectureModel::Site`; `LinearFeatureNetwork` | Ports/docks/harbor basins, quays, railway stations/tracks/depots, terminals, warehouses, loading bays, ferries | **Mostly missing** |
| **Public spaces** (squares, gardens, parks, plazas, monuments, cemeteries, public courtyards) | `GardenGenerator` designed gardens/parks (`GardenGeometry`, layouts: courtyards, cloister, formal terraces/parterres, English/romantic landscape, Victorian public park, botanical, Mediterranean terraced, kitchen garden); pavilions, statues/obelisks, glasshouses, bandstands, benches, pergolas, loggias, walls, gates, hedges, paths, terraces, bridges (garden), lakes/ponds, parterres; `AgriculturalStructure::Eira`/yard; residential courtyard; `ArchitectureModel` exterior spaces/paths/plazas probe validation. | Garden layouts are local rectangular plans; no public-space network, street-square integration, plaza generation linked to blocks, maintenance/capacity/activity model. | `GardenDesign` records (`GardenPlanting`, `GardenWaterFeature`, `GardenStructure`); `GardenTradition` typologies (`forum`, `agora`, `market`, etc.); `ArchitectureModel` site schema | Town squares/plazas/market squares, public monuments/memorials, cemeteries, public courtyards/galleries, civic gardens linked to city; park/plaza typology generation | Garden lab only; no city public-realm composition |

**Common city workflow integration:** none of these domains shares a common city infrastructure graph, placement/siting contract, terrain/road connection or service-coverage model. Garden and agriculture water features are local SDF objects in separate flat plans; Open World hydrology/roads are a separate terrain pipeline; `ArchitectureModel` is a manual JSON validator for a bespoke stadium. A city task must introduce a shared infrastructure contract (nodes/edges/corridors/fields/service areas) and reuse `LinearFeatureNetwork`/terrain/fields where applicable rather than burying infrastructure inside individual building plans.

---

## 9. Agricultural and rural integration analysis

### 9.1 Full lifecycle trace (actual source)

1. **Configuration/data resolution.** `AgriculturalLandscapeConfig` (`tradition/systemId/regionId/periodId/cultureIds/year/seed/terrainType/slopeDeg/width/depth/cropIds/preferredTrees/fieldLayout/parcelSizeScale/cropDensity/irrigation/livestock/buildings/boundaries/season/growthMonth/detailLevel/client flags orchardEnabled/vineyardEnabled`) → `AgriculturalSystemCatalog::resolve()` (`AgriculturalSystemCatalog.cpp:83-257`) resolves `AgriculturalSystem` from DB (`13` systems, aliases `douro`, `minho`, `beira`, `tras-os-montes`, `alentejo`, `algarve`, `ribatejo`, `madeira`, `azores`, `open-field`, `roman-estate`, `huerta`, `mediterranean-triad`, farm aliases) and derives a profile (dimensions, slope, terrain, crops, practices, layouts, irrigation, livestock, rural typology IDs, flags).
2. **Crop filtering.** `AgBuilder` constructor (`AgricultureGenerator.cpp:42-133`) calls `db.cropsFor(ctx)`, rejects hard-rejected/anachronistic crops, filters `grapevine`/orchard crops when disabled, drops high-water crops if irrigation disabled, applies `preferredTrees`/`config.cropIds`, records warnings. `Crop` carries `notBeforeYear` (1492 American crops), availability, growth stages, row/plant spacing, planting density, rotation and techniques.
3. **Layout grammar.** `AgricultureGenerator::generate` (`:1962-2084`) dispatches 13 grammars: Douro, Minho/Beira, Trás-os-Montes, Alentejo, Algarve, Ribatejo, Madeira, Azores, open-field, Roman estate, huerta, Portuguese farm, Mediterranean fallback (`:2034-2060`). `AgBuilder::placeYard`/`placeInYard` place main residential building (via `addResidentialBuilding()` → `ResidentialBuildingGenerator::generate`, `:532-571`) and up to 5 auxiliary buildings (`:615-720`), fields (`addField`, `:724-767`), plantings (`plantField`, `:782-900`), herds (`addHerd`, `:988-1026`), irrigation, walls/tracks/terraces, and a base lawn slab (`:2062-2064`).
4. **Primitive generation.** `addField` emits one SDF box field slab (`:728-745`) with material chosen by `fieldRole()` (`:170-179`: fallow→`AdobeEarth`, pasture→`Lawn`, pasture-category→`Lawn`, agroforestry/vine/tree/fruit→`Hedge`, otherwise→`FlowerBed`). For detailLevel ≥ 1 and non-fallow/non-pasture row crops (`Herbaceous`/`Shrub`/`Vine` only), it adds 2–7 thin SDF boxes as crop rows with `Lawn` or `Hedge` material (`:734-744`). **Tree crops (`Tree` layer) get no field rows and no per-plant SDF primitives.** `plantField` only calls `addPlantRecord` (`:768-780`), which pushes `AgriculturalPlanting` to `d.plantings`; no SDF primitive. `addTreeRow`/`addWindbreak`/`plantBoundaryVines` likewise only add records. `addHerd` adds pasture field + walls/fence + trough and a `LivestockHerd` record, no animal geometry. `addAuxBuilding`/`simpleHall` emit SDF for farm buildings; `addIrrigation`/`addChannel`/`addReservoir`/`addWell`/`addTrough`/`addWaterWheel`/`addLevada` emit SDF + `IrrigationFeature` records.
5. **Serialization.** `AgriculturalLandscapeDesign::toJson()` includes parcels/plantings/irrigation/structures/buildings/livestock and validation/config; `AgriculturalLandscapeDesign::serializeModelDocument()` returns **`plan.serializeModelDocument()` only** (`AgriculturalLandscapeDesign.cpp:107-109`). `ArchitecturalPlan::toModelDocumentJson()` (`ArchitecturalPlan.cpp:83-148`) writes only `primitives` as `.vkmodel` operations, materials derived from primitive roles, dimensions/bounds/root offset/root length and a single box impostor.
6. **Lab scene / stamping.** `AgricultureLabScene::loadScene` (`AgricultureLabScene.cpp:20-86`) generates each design, logs invalid entries, takes only `a.plan`, translates/merges primitives/rooms/openings/materialIds into `combined_`, adds a lawn ground slab, serializes combined plan, validates via `ModelDocument::deserialize`, and calls `ModelDocument::stamp(*octrees[0], ...)` into opaque layer 0. `plantings`, `parcels`, `irrigation`, `structures`, `buildings`, `livestock` are **discarded** after generation (except whatever geometry already exists in `plan`). `SceneDocumentScene` simply forwards `agriculture-lab` to this builder (`SceneDocumentScene.cpp:303-306,1095-1104`).
7. **World/renderer.** Only the combined `ArchitecturalPlan` reaches `Octree` and the SDF raymarcher. No vegetation/tree/foliage renderer, impostor system, wildlife system, terrain, hydrology or material mixer consumes `AgriculturalPlanting`/`LivestockHerd`/`FieldParcel` (verified exhaustive grep: only definitions/generator/validator/lab controller/tests reference them). `TreeHandler`/`FoliageSystem`/`BiomeForestBuilder`/`LayerFoliage` exist but are used only by forest/biome/tree scenes; labs do not implement `SceneContentBuilder::layerFoliage()`/`layerImpostors()`, and `ModelDocument` stamp does not produce foliage cards or tree impostors for crop records.

### 9.2 Why fields look like generic clumps/slabs

- Visible field geometry is dominated by large single-box slabs with role-only color (lawn/adobe/flowerbed/hedge) and few thin row strips. The source has no crop-specific leaf/stalk/row density geometry; row strips are fixed 0.16–0.18 m high boxes at 1.25–1.6 m spacing, capped to 7 rows, only for detail≥1 and only non-tree layers.
- Tree/orchard/olive/vineyard/montado plantings (the signatures of many historical landscapes) have **zero geometry** because `AgriculturalPlanting` is never converted to SDF/tree/foliage instances. Only records carry radius/height/age/spacing/pattern.
- Smaller fields with fewer rows, combined with the huge ground slab, make the composition read as slabs; wide agriculture captures also show clipped/fragmented ground planes noted as PARTIAL in closure evidence (`docs/civilization_labs_runtime_validation_closure.tex`, §6).
- `Role::Water` uses base 0 stone material with dark-blue HSV, so channels/wells/troughs do not use water rendering, reinforcing the generic look.
- `detailLevel 0` raises tile sizes and removes row strips; `detailLevel ≥2` narrows tile sizes but still no plant geometry.
- Crop-specific visual differentiation is limited to: field/slab role (pasture→Lawn, fallow→AdobeEarth, tree/vine/agri-forestry→Hedge, other→FlowerBed) and row strip role (Vine→Hedge, else→Lawn), plus record data. There are **no dedicated meshes/materials/SDF models** for wheat, barley, vines, olive, cork oak, maize, vegetables, etc. Existing tree species assets include olive/fig/almond/carob/cork-oak/holm-oak etc. under `assets/models/trees/library/` and `assets/trees/`, and `TreeSpeciesRegistry`/`TreeImpostor` could render them, but no adapter exists to map `cropId` → tree species/asset or `AgriculturalPlanting` → instance/layer.

### 9.3 Livestock and animals

`LivestockHerd` records species/count/area/enclosure/pasture/shelter/water/season. `addHerd` renders only pasture slab, walls/open fence, trough and records; no animal instances. Existing wildlife/ecology (`src/world/wildlife/`, `src/world/ecology/`, `src/world/insects/`) is a separate simulation/render path not fed by `LivestockHerd`; no dairy/poultry/beef field integration. `LivestockHerd` should later map to existing or new animal instances/spawn markers, but must not duplicate the existing wildlife pipeline blindly.

### 9.4 Agricultural integration verdict

The agriculture generator is a **rich structured design-time data generator with a thin SDF proxy output**. It is useful for layouts, historical filtering, validation and lab visuals (materials/buildings/terraces/water features), but it is not yet a real visual pipeline for crops, trees, vineyards or livestock, and it is disconnected from terrain/water/world/vegetation consumers. The specification text claiming "planting instances ... for existing tree/vegetation path" and "existing vegetation path" is not backed by any source consumer at this commit; this is a documentation/source mismatch that must be resolved by the explicit adapter task (see roadmap B3/D/H; ideally an early vegetation-adapter task).

---

## 10. World and rendering integration analysis

### 10.1 `.vkmodel` and `ModelDocument` integration

- `ArchitecturalPlan::toModelDocumentJson()` (`ArchitecturalPlan.cpp:83-148`) writes `vulkan-model` v1: metadata, comments (unique primitive groups), `modelType=procedural-<typologyId>`, dimensions, bounds (`rootOffset = boundsMin - 1`, `rootLength = max(width,height,depth)+4`, `simplifier=0.05`, `defaultPainterScale=1.0`, `defaultTile=0.25`), materials (used roles → base/HSV/procedural=true), a single-box `impostor`, and ordered operations from every primitive.
- `ModelDocument::validate()` (`ModelDocument.cpp:626-784`) requires: format version 1; non-empty metadata name/modelType/comments; material bases 0..112 or 199..252 with `procedural: true`; non-empty operations or program; op `add`/`cut`, known material, positive tile/painterScale, valid shape per `validateShape()` (`:126-262`). Supported shapes: box, sphere/ellipsoid, capsule, taperedCapsule, cylinder, torus, pyramid, prism, robe, crenellatedWall, convexHull, intersection. **`ArchitecturalPrimitive` also declares `RoundedBox` and emits shape `"roundedBox"` (`ArchitecturalPrimitive.cpp:11-28,125-130`), which `validateShape`/`buildShape` do not support**; generators currently never create RoundedBox, so this is a latent pipeline gap to fix before richer components use it.
- `ModelDocument::stamp()` (`ModelDocument.cpp:1041-1106`): sets `octree.setMin(base + rootOffset)`, `octree.setLength(rootLength)`, **`octree.reset()`**, then for every operation builds one `SignedDistanceFunction` (`buildShape`, `:325-536`), resolves material/brush, creates `SimpleBrush(procedural ? makeProceduralBrush(base) : base, hsv)`, `TriplanarMappingPainter(painterScale)`, `Simplifier(localSimplifier)`, and calls `octree.apply(Add/DeleteSignedDistanceOperation, ...)` at `tile` minSize. It does **not** append to existing geometry; it resets the target octree and overwrites its bounds.
- Consequence: each lab merges all entries into one combined plan before stamping (single root spanning all entries). Multiple independent `.vkmodel` assets must use different octree layers/roots or `SceneProgram`; `SceneDocumentScene` lab loading does not expose per-building roots or preserve existing octree content. For a city, building/detail layers need an explicit chunk/root partition contract and a batch stamp API that does not reset or re-traverse an untenable single tree.

### 10.2 Octree and raymarch constraints

- `Octree` (`src/geometry/octree/Octree.hpp`): root `BoundingCube`, shared/exclusive `treeMutex`, node/payload slab allocators with memory budget controller; `apply()` traverses/expands the tree and refines to `minSize` (tile) with `Simplifier`; each primitive applies separately. All geometry becomes one SDF field/node tree.
- Renderer table (`src/geometry/octree/raymarch/OctreeRaymarch*`, `src/render/passes/octree/OctreeRaymarchRenderer.*`):
  - `OctreeRaymarchNode` is exactly **96 B** (`OctreeRaymarchNode.hpp:24-36`); `OctreeRaymarchRoot` **48 B**.
  - `NODE_CAP = 7'340'032` and `SHADER_MAX_ROOTS = 32` (`OctreeRaymarchRenderer.hpp:105,122`); header comment: "NODE_CAP nodes * 96 B ≈ 672 MiB per frame slot" (`:83`); `maxNodes` also clamped by device `maxStorageBufferRange / 96` (`OctreeRaymarchRenderer.cpp:582-583`); publish refuses tables over `maxNodes` or 32 roots (`OctreeRaymarchRenderer.cpp:2958-2959`); budget warning at ≥80% (`:2892-2913`).
  - One raymarch table covers every Solid/Water layer root; one BFS table stores all surface nodes and prunes deepest children if cap exceeded. Shaders march one unified field with primary/secondary/shadow/GI/reflection/refraction rays (README `src/render/passes/octree/README.md`).
  - No per-building GPU instancing/LOD/impostor for stamped buildings; far-distance behavior is octree parent/trilinear fallback and the lab plans' `impostor` block is not used by labs. `ModelDocument::impostorSolids` is consumed by `LisbonTerrain` fixed landmark models and `SceneProgram` impostor definitions, not by `ArchitectureLabScene`/other civilization labs.
- LocalScene default layers: `Opaque` (Solid), `Transparent` (Water), `Video` (`LocalScene.cpp:747-749`). Labs use only `octrees[0]` (opaque). No roots beyond those layers are created for labs; archived logs show `2` roots per lab scene (world table includes one additional root from the graphic/scene default layers).
- Chunk residency: `LocalScene::enableChunkResidency()` is explicitly opt-in with a store/config (default no manager, `LocalScene.hpp:168-183`, `LocalScene.cpp:783-834`); `ChunkResidencyManager` can page exact octree chunks to disk with bounded pager and GPU quiescence gate, but no automatic camera-driven paging is enabled by default. World/labs do not use it. A city must decide chunk granularity, stable chunk keys, page policy and table/publish integration; this infrastructure exists and is reusable, but the renderer table still has the 32-root/7.34M-node cap and requires res/chunk table strategy.

### 10.3 Duplicated or bypassing integration

- Four independent `*LabScene` builders duplicate translate/merge/ground/serialize/stamp orchestration with slight differences (ground slab heights/thicknesses: Architecture −0.7/0.6 m; Religious −0.9/1.0; Garden −1.75/1.3; Agriculture −2.05/1.5; spacing clamps differ).
- `ArchitecturalComponents` vs `ReligiousComponents` vs `GardenGenerator`/`AgricultureGenerator` all emit primitives with their own local helpers; some push raw `ArchitecturalPrimitive` directly (`ReligiousComponents` rose/dome; garden ellipsoid pond; half-timbering loops), bypassing central material/role/label conventions. No duplicate *renderer*, but duplicated geometry-authoring pipelines and conventions.
- `ModelDocument::stamp()` itself is the sole generic `.vkmodel` interpreter for civilizations, while `SceneProgramScene` has a separate program interpreter and `LisbonTerrain` has separate landmark model/impostor handling. City must not add a fifth geometry pipeline; it should emit `.vkmodel`-compatible `ArchitecturalPlan` primitives or extend the existing generic model program path.
- Roads bypass `ArchitecturalPlan`: Open World uses heightfield wrapper + material paint; city roads will need a bridge between generated road geometry/block edges and either terrain modification/paint, road surface SDF, or both (avoid creating unpainted isolated road ribbons).
- Infrastructure/plantings/livestock currently bypass renderer entirely because records are serialized outside the stamped plan; future tasks must explicitly route them to existing consumers and expose `layerFoliage`/impostor/instance bindings through `SceneContentBuilder`.

### 10.4 Large generated city efficiency and risks

- **CPU generation/stamping:** all lab plans build on a background content thread per scene; `ModelDocument::stamp` executes each `.vkmodel` operation serially with `Octree::apply` under exclusive lock; no parallel primitive apply, no building instancing, no incremental append. A city with thousands of buildings/primitives would serialize thousands of apply traversals on one octree (plus JSON parse/validate).
- **Octree/node memory:** nodes + child blocks + interned payloads in CPU slabs (task 27 budgets exist); raymarch table duplicates surface nodes at 96 B each; `NODE_CAP` 7.34M ≈ 672 MiB/slot; revision buffers shared across frames; GPU memory on an integrated AMD GPU comes from shared system RAM (target 32 GB host is finite once OS/assets/CPU octrees/GPU buffers are all counted). Full-city roof/ground/detail surface area scales node count strongly; tile minSize (0.1–0.25 m in generators) must be tuned by district/detail/LOD.
- **Renderer LOD/culling/shadows:** one raymarch pass for all roots; primary step budget 1024 default, shadow rays and GI secondary rays march the same SDF; no per-building frustum/distance mesh LOD, only node-level SDF traversal/trilinear parent fallback and root AABB visibility masks (32-bit hiddenRootMask). Dense distant city geometry still exists in the SDF field unless data is pruned/partitioned; shadow/GI rays can traverse dense geometry. `OctreeTopologyCompute`/resident chunk rendering and progressive GPU streaming exist but are for mesh/topology/streaming paths and opt-in (`VULKAN_PROGRESSIVE_GPU_STREAMING=1`), not a ready-made city LOD system.
- **Material/shading cost:** procedural material path for architectural roles + raymarch shading/reflections/GI; archived GPU capture used compatibility `VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0` after a RADV device loss in the heavy Roman courtyard scene; city-scale live-procedural stability is unproven on that driver.
- **Measured evidence to calibrate:** archived single-scene raymarch table counts `[D]` from `logs/civilization-labs-validation/logs/*.log`:

| Scene (single building/landscape) | SDF operations | Raymarch nodes (2 roots) | % of `NODE_CAP` | Archived load s |
|---|---:|---:|---:|---:|
| Architecture Minho rural house | 186 | 276,613 | 3.8% | 19.9 |
| Architecture Madeira palheiro | 67 | 59,767 | 0.8% | 8.9 |
| Architecture Renaissance residence | 166 | 397,746 | 5.4% | 32.2 |
| Religious French Gothic cathedral | 493 | 1,116,785 | 15.2% | 109.7 |
| Religious Manueline monastery | 472 | 556,780 | 7.6% | 52.5 |
| Garden French formal | 142 | 892,178 | 12.2% | 63.8 |
| Garden English landscape | 40 | 613,717 | 8.4% | 41.1 |
| Agriculture Minho mixed | 274 | 349,772 | 4.8% | 44.6 |
| Agriculture Alentejo montado | 130 | 1,087,214 | 14.8% | 75.3 |
| Agriculture Roman Iberian estate | 180 | 1,093,974 | 14.9% | 88.6 |

- **Explicit estimate `[E]`, not a measurement:** if a modest historical house costs ~60k–400k nodes and a large church ~0.5–1.1M nodes in this compatibility-mode scene, 20 modest houses or 7 cathedrals would consume the entire 7.34M-node table before any shared terrain/ground/vegetation. This demonstrates that city-scale architecture cannot be "just merge all plans into one octree"; it requires chunked/rooted scenes with visibility/streaming, lower per-building detail by distance, impostor/instanced representation for repeated buildings, and likely table/compressed representation work. Exact city node counts must be measured per target city.
- **What can be measured without guessing:** generated op counts, `.vkmodel` bytes, CPU generation/validation time, `Octree::memoryStats()`/node counts, table node/root percentage from renderer budget logs, stamp/load time per building/district, GPU frame time via existing GpuProfiler, host RSS/GPU memory. **What requires profiling on the target iGPU:** primary+shadow raymarch cost in dense city views, live-procedural shader compile/stability/driver memory, GI/reflection cost, texture/material sampling cost, streaming/paging hitches, shadow ray cost with many occluders.

---

## 11. Existing visual evidence

### 11.1 What exists

- **Archived Vulkan renderer captures (real production renderer, not editor/debug previews):** `/home/hdlrocha/vulkan-engine/logs/civilization-labs-validation/captures/{architecture,religious,gardens,agriculture}/*.png` — 35 scenario PNGs + 4 live-regeneration PNGs + 1 repeat PNG = **40 PNGs**, 1280×720, Maximum quality (`VULKAN_GRAPHICS_QUALITY=maximum`), headless `bin/app --serve --headless --local` with WebSocket `scene.load`, `GET /render?format=png&ui=0`, nested Xwayland/RADV, compatibility env `VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`. They are archived logs, **not committed to Git** (`logs/` ignored).
- **Structured manifests:** `logs/civilization-labs-validation/manifest.json` (35 scenarios, app SHA-256 `5adc5a34...`, git head `d5413bdf...`, build 31 Dec 2026 15:39 UTC, host AMD Ryzen 9 6900HX/27 GiB/RADV Rembrandt 680M), split manifests per lab, scenario preflight, per-scenario engine/validation logs, generated `.vkscene` copies and scenes. Verdicts: **8 Architecture PASS, 9 Religious PASS, 9 Gardens PARTIAL, 9 Agriculture PARTIAL**; repeat same-seed capture not bit-identical (`identical=false`) but validation-clean; all 4 live-regeneration checks passed (two scene builds each in one process).
- **Documented in Git:** `docs/civilization_labs_runtime_validation_closure.tex` records the full audit, capture inventory, per-scenario table/verdicts, GPU environment, corrections and limitations; older `docs/procedural_*.tex` reports predate captures and explicitly state GPU captures were not done; `docs/european_civilizations_procedural_architecture.tex` is a design/research report.
- **No city/settlement/building visual evidence committed:** no civilization PNG/MP4/WebM in `git ls-files`; committed renderer figures belong to football stadium material reports and unrelated systems. No city/settlement demo scene exists.
- **Earlier/other visuals:** football stadium architectural figures (`docs/reports/figures/football_stadium_*`) are real stadium renderer captures, not historical city/building evidence. No editor screenshots, procedural preview maps or external reference images for civilizations are present in the repository.
- **Archived scene node/budget evidence:** per-scenario logs contain `[OctreeRaymarchRenderer] budget revision=... roots=2/32 ... nodes=.../7340032` and `shared: ... nodes ... node gather ... MB`, used in §10.

### 11.2 Supported capture workflow for later tasks

Documented and implemented by `scripts/capture_civilization_labs.py` (keep unchanged unless a later task needs a city variant):

1. Build debug binary with `make -j8 debug` (output auto-logged to `logs/build.log`; copy if archiving); run GPU work under `flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock`.
2. Run `python3 scripts/capture_civilization_labs.py --frames 2 --live` (optional `--lab architecture|religious|gardens|agriculture`, `--only slug1,slug2`, `--view 0|1|2|3`, `--fresh-cwd`, `--flat-shading-compat`, `--display`, `--xvfb` only non-hardware). Default output root `logs/civilization-labs-validation/`; isolated run CWD `/tmp/opencode/civ-labs-cwd`; requires `bin/app`, staged `bin/assets` (including history DB), and an existing Wayland/X11 session or nested Xwayland; llvmpipe is rejected for hardware validation.
3. The harness starts `bin/app --serve=8131 --headless --local` with `VULKAN_GRAPHICS_QUALITY=maximum`, `VULKAN_HIDE_UI=1`, `VULKAN_NO_TREES=1`, `VULKAN_NO_VEG=1`, `VULKAN_NO_VIDEO=1`, `VULKAN_SIM_PAUSED=1`, `VULKAN_CIVILIZATION_LAB_VIEW=0`, waits for content/raymarch readiness and lab generation log, loads generated single-entry `.vkscene` via WebSocket `scene.load`, captures `GET /render?format=png&ui=0`, writes PNG/recipe/logs/manifests/SHA-256s, records validation errors/lab errors, and runs live-regen checks using `VULKAN_CIVILIZATION_LAB_AUTOTEST_SEED=777`, `..._COMPARE=1`, `..._VIEW=1`.
4. For new city scenes, a city capture task should either add a city lab/scene mode and extend the harness to record city metrics (`Octree::memoryStats`, budget log percent, generation/stamp/load times, camera views) or automate the same headless server/WebSocket flow. Capture checks must distinguish real renderer frames from debug/CPU previews and report native-resolution inspection and validation-clean logs; do not fabricate evidence if GPU is unavailable.

**This audit did not generate new GPU captures or evidence.** All visual findings above are archived evidence from 31 Dec 2026 plus current source trace.

---

## 12. Technical gaps (ranked)

1. **No settlement/city model or generator** (no settlement hierarchy, size/density/population, districts/blocks/lots, growth/expansion, ownership/function assignment, terrain/road/water-aware placement, world integration, persistence).
2. **No unified building/typology API:** four independent lab generators with different configs/outputs; no dispatch by `BuildingTypology`; most typologies are metadata only; no commerce/industry/civic/education/health/culture generators; incomplete generic geometry for many residential types.
3. **Style duplication and shallow residential style emitters:** many style IDs share generic presets; material role collisions (glass/water/stone, thatch/hedge/grass); DB structural/ornamental characteristics mostly unused; no true arches/orders/vaults/tracery/pediments/galleries etc.
4. **Agricultural/garden records are dead ends for rendering:** plantings/livestock/field records not serialized or consumed; tree crops orchards/vineyards/olive/montado invisible except slabs; no crop-specific geometry/materials; agriculture has no terrain/water/world integration; livestock has no instance/render path.
5. **Road system is isolated and vertical-slice only:** no network/blocks/intersections/sidewalks/bridges/tunnels/retaining walls/access/frontage/connectivity, no material markings/curbs/drainage, no link to building placement; existing road CPU test runner broken at HEAD.
6. **Infrastructure mostly absent:** no drainage/sanitation/energy/transport/public-realm generation; local garden/agriculture water features use stone-tinted water role, not water renderer; `ArchitectureModel` site validator is stadium-only, not a generator; no shared utility/service graph.
7. **Rendering/performance scalability for cities unproven:** single-root `ModelDocument::stamp` reset/merge pattern, serial `Octree::apply` per op, 96 B-node table cap 7.34M / 32 roots, archived single-building 0.06–1.1M nodes, no building instancing/LOD/impostor for labs, live-procedural RADV device-loss risk, chunk residency opt-in and unconnected to labs.
8. **Terrain/world integration absent for architecture:** labs use flat slabs; no terrain height/slope/water/road sampling; no `WorldGenerationStage` for settlements; no scene/export/persistence for generated city state or district chunking.
9. **Documentation/spec claims exceed source reality:** agriculture/garden specs say existing vegetation/impostor path consumes records; it does not. Tests/README claims counts sometimes stale; linear features test runner cannot link at HEAD. Future work must add golden/contract tests that assert actual consumers, not just plan JSON.
10. **Material/pipeline technical debt:** `.vkmodel` validator lacks RoundedBox while `ArchitecturalPrimitive` can emit it; `ArchitecturalPlan` emits one box impostor for all buildings; no material parameter schema (roughness/transparency/PBR) per architectural role; no weather/age/construction-phase variation; duplicate lab merge code; hard-coded style/region branches.

---

## 13. Performance risks and measurement plan

| Risk | Source/evidence | Impact / mitigation direction |
|---|---|---|
| Node-table cap saturation | `NODE_CAP=7,340,032`, 32 roots; archived single scenes 0.06–1.27M nodes `[D]`; 96 B/node ~672 MiB per slot `[S]` | Naive whole-city merge will hit cap/prune deepest nodes or be refused; partition city into districts/chunks/roots, lower tile detail by distance, use impostors/instancing, possibly compressed SDF/mesh/LOD path; measure per city. |
| Single-root huge octree | `ModelDocument::stamp` sets one root to combined bounds and resets tree (`ModelDocument.cpp:1048-1050`); lab merge one plan | Root length grows with city extent while tile stays 0.1–0.25 m → deep tree/node explosion; split per building/block/chunk with stable roots or terrain-like scene layers. |
| CPU stamping/build time | Serial per-operation `Octree::apply`; archived single-scene load 8.9–109.7 s under compatibility path `[D]`; no parallel building stamp/instancing | City build could be minutes; need batch/parallel per-root stamping, cached building templates/instances, incremental chunk rebuild, background progress/cancel, stable seeds. |
| CPU/GPU memory | CPU octree node/child/payload slabs + raymarch node buffers per frame slot (96 B) + revision staging + textures/procedural cache; integrated AMD shares 32 GB RAM | Budget budgets per district/layer; avoid one giant table; monitor `Octree::memoryStats`, job memory, renderer budget log, GPU allocation; profile actual peak RSS/VRAM. |
| Shadow/GI/raymarch cost | One unified SDF field; primary 1024-step default; shadow/GI/reflection secondary rays; no per-building LOD | Distant dense buildings still traversed unless pruned/occluded/partitioned; use root visibility/frustum masks, hierarchical culling, lower far detail/impostors, profile on Rembrandt iGPU; measure frame time by view. |
| Live procedural material/shader risk | Archived closure report: ROMAN courtyard caused RADV device loss with live procedural shading; captures required `VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0` | City with many procedural architectural materials may hit driver compile/memory/stability limits; keep compatibility fallback, budget material variants, validate driver on target hardware, don't claim live-procedural city readiness without capture. |
| Material/descriptor churn | 20 roles → ~16 bases + procedural brush/HSV per material; 113-base procedural catalogue; no per-building instancing | Material table/descriptor pressure and texture cache misses; reuse material palette, possibly texture arrays/pages, avoid unique procedural brush per primitive. |
| Chunk residency unconnected | `LocalScene::enableChunkResidency` opt-in with store/pager and GPU quiescence gate; labs/OpenWorld default no manager | Streaming city could reuse it, but root/table publication and renderer consumer protection are hard integration points; measure page hitches and table rebuild time. |
| Generation CPU cost (layout/validation) | Generator validation loops over all primitives/rooms/plantings; `ArchitectureGenerator`/garden/agriculture validate whole design; JSON serialize/deserialize plan | City-scale generation needs incremental/district generation, skip full revalidation per frame, cache histories/asset templates, profile generation vs stamping separately. |

**Measurement vs profiling boundary:** measure operation counts, JSON size, plan validation time, `Octree::memoryStats`/node count, `buildRaymarchTable` node/root percentages, stamp/load/render wall time, host RSS and GPU memory allocation counters; profile GPU frame time by pass (`[Bench]`/GpuProfiler), shader compilation, ray step counts and shadow/GI lobes on the actual integrated AMD device. No city-scale numbers exist yet and none are invented here.

---

## 14. Dependency and integration map

### 14.1 Reuse / extend / missing

| Category | Components |
|---|---|
| **Reuse unchanged** | `HistoricalDatabase`/records/validator/JSON; `ArchitecturalVariation`; `ArchitecturalPrimitive`/`ArchitecturalPlan` JSON/`ModelDocument` v1 (base); `ModelDocumentLibrary`; `SceneDocument`/`SceneContentBuilder`/`SceneDocumentScene` dispatch skeleton; `LocalScene` layers; `Octree`/payload pool/memory controller; `OctreeRaymarchRenderer`/table/shaders; `LinearFeatureCurve/Style/Network` query+route core; `RoadModifiedTerrainSurface`/`RoadPaintBrush`; `ArchitectureModel`/`ArchitectureValidator`; `ArchitecturalComponents`/`ReligiousComponents`/`GardenGenerator`/`AgricultureGenerator` building blocks; `CivilizationLabController`/widgets/capture harness patterns; `OpenWorldTerrain` field/forest/road/water integration pattern; `WorldGeneration` DAG/cache/manifest; `TreeHandler`/`FoliageSystem`/`LayerFoliage`/`LayerImpostor`/`BiomeForestBuilder` tree/foliage consumer. |
| **Extend** | `ArchitecturalPlan`/`ArchitecturalPrimitive`: batch multi-root stamping, instancing/placements, shape vocabulary (arch/roundedBox etc.), material parameter schema, impostor/LOD metadata, explicit record channels (plantings/livestock/utility nodes). `ArchitecturalStyleProfile`/StyleCatalog: data-driven geometry/ornament feature schema instead of style branches/duplicate presets; region/period/typology rules. `ArchitecturalComponents`/`ReligiousComponents`: reusable arches/orders/facades/roofs/galleries/detail kit. `ResidentialBuildingGenerator`/`ReligiousBuildingGenerator`: typology dispatch/composition, mixed-use/urban variants, shared building interface. `GardenGenerator`/`AgricultureGenerator`: renderer-facing adapters (foliage/tree/impostor/instance channels, terrain/water coupling, crop-specific visuals). `LinearFeatureNetwork`/`LinearRoutePlanner`/`LinearFeatureStyle`: road classes, junctions/blocks, connectivity graph, physical road geometry/material/markings, sidewalks/bridges/tunnels; fix test runner. `OpenWorldTerrain`/`WorldGenerationStage`: optional settlement/city stage and final terrain/road/water field input. `SceneContentBuilder`: expose city layout/buildings/roads/infrastructure/record channels and layer bindings; `SceneManager` live rebuild for city lab; `ModelDocument::stamp`/SceneProgram for multi-root/chunked/model-instance stamping. |
| **Missing (new)** | Settlement/city data model + deterministic master seed/substreams; settlement hierarchy/size/density/population/growth; terrain/road/water-aware placement and district/block/lot generator; typology-generic building program registry + commerce/industry/civic/education/health/culture/fortification generators; road network/junction/block generator + physical road/transport structures; urban infrastructure graph/generators (water supply/drainage/energy/transport/public spaces); crop/orchard/vineyard/olive/pasture visual adapters (tree species mapping, row/vine geometry, field appearance, animal instances); city scene builder/lab/demo assets; city-scale capture/performance/validation harness; city persistence/export/serialization. |

### 14.2 Required ordering and anti-disconnection invariants

1. **Foundations first:** shared building program/typology/material/component contract → placement/terrain/batch-stamp contract → style/period/region data-driven rules. No city layout before its building/road generators have a common interface.
2. **Building geometry/typologies** (residential completeness, commerce, agriculture, civic/defensive, education/health/culture, religious, industrial) each independently testable and emitting the same `ArchitecturalPlan`/`.vkmodel` contract; never create a second geometry evaluator/rendering path.
3. **Road/network** after the road core test is repair-verified and building placement can consume road frontage/edges; roads must produce block/lot geometry, not just isolated curves.
4. **Infrastructure** after road graph + water/terrain fields: infrastructure nodes/edges must snap to road/terrain/water; water features must render through water/material system or explicit geometric SDF path, not dead records.
5. **District/city layout** after building+road+infrastructure APIs: district generator must call actual building/road/infrastructure generators and the shared placement/batch stamp; city generator only orchestrates DAG/seed/streaming, never duplicates geometry logic.
6. **Complete city demo** last (or after a minimal vertical slice gate): small town/port/fortified city scenes proving all channels render, persist and validate. Performance/visual validation gates run throughout, not only at end.

### 14.3 High-risk integration points / conflicts

- **Geometry ownership conflict:** `ArchitecturalPlan`/`ModelDocument::stamp` is single-root/reset; integrating city with `SceneDocumentScene`/`SceneProgramScene`/octree layers/chunk residency needs an explicit ownership and root/chunk strategy. Do not have multiple adapters each resetting the same octree.
- **Two road representations:** `LinearFeatureNetwork` (terrain wrapper/clearance) vs `RoadSpline`/`RoadDistanceFunction` (paint ribbon) vs `ArchitectureModel::Site::Road` (validator data). Must define one authoritative road graph/surface contract and derive paint/geometry/validation from it.
- **Two vegetation paths:** existing tree/foliage/impostor system (`TreeHandler`/`FoliageSystem`/`LayerFoliage`/`BiomeForestBuilder`) vs agriculture/garden planting records. Must add explicit adapters and layer bindings; avoid a parallel mesh/renderer.
- **Material identity:** architectural roles reuse stone/grass bases for glass/water/plants; expanding roles must keep `ModelDocument` material validation (0..112/199..252), material mixing tables, and procedural texture catalogue consistent; do not introduce unvalidated base indices or break stadium/dedicated slots.
- **World/terrain integration:** lab flat ground vs `OpenWorldTerrain` final height/SDF/field pipeline; city must sample final surface and either consume/modify terrain (like roads) or place buildings via terrain-conforming footprints/foundations; avoid floating/slab-only cities.
- **Live rebuild/threading:** scene content build is async and `applyCivilizationLabRecipe` replaces document with camera preserved; city generation must support cancellation/progress/cache/chunk rebuild, avoid blocking UI or leaking octree mutex/payloads.
- **Verification debt:** `test_linear_features.sh` link failure and stale spec claims must be repaired as part of early road/garden/agriculture tasks; add integration tests that assert rendered/consumed records, not only JSON presence.

---

## 15. Detailed sequential implementation roadmap

Each task is intentionally small and independently verifiable; tasks are sequential within a group unless stated. All tasks must keep Vulkan-free domain logic testable with CPU g++ suites, use `MSG="scope: subject" ALERT_MODE=off make commit`, update folder README/API/spec/handbook/report docs, build with `make -j8 debug` warning-free, and capture Maximum-quality renderer evidence where visual acceptance is listed. Task numbers are proposed IDs; no Task 02 implementation has been started by this audit.

### Group A — Architectural foundations

**A1 — Shared building program/typology contract and material/shape normalization**
- Objective: one Vulkan-free API and capability registry wrapping all existing building generators, normalizing `.vkmodel` shapes/materials and giving every future typology a single entry point.
- Existing files: `ArchitecturalPlan.*`, `ArchitecturalPrimitive.*`, `ArchitecturalMaterialRole.*`, `ResidentialBuildingGenerator.*`, `ReligiousBuildingGenerator.*`, `GardenGenerator.*`, `AgricultureGenerator.*`, `ModelDocument.*`, `HistoricalDatabase.*`, `BuildingTypology`.
- New components: `BuildingRequest`/`BuildingProgram` (or equivalent one-type-per-header types), `BuildingTypologyRegistry`/resolver, `ArchitecturalMaterialRole` expansion/compatibility map, `.vkmodel` shape support/normalization (fix `RoundedBox` contract, add arch primitive if needed here or A3), common deterministic seed sub-stream helper.
- Dependencies: none (foundation). Must first add golden regression tests for current six CPU suites.
- Scope: no new building types yet; wrap existing residential/religious/farm-building generation behind shared API; no renderer change.
- Integration: `ResidentialBuildingGenerator` etc remain compatible wrappers; lab scenes/controller use registry for diagnostics; every future generator emits `ArchitecturalPlan`.
- Automated tests: new CPU suite for API determinism, compatibility with existing plan content hashes/scene recipes, material validation, typology registry coverage of all 72 DB typologies (supported/unsupported explicit), shape vocabulary round-trip; rerun six existing suites.
- Visual acceptance: existing 35 lab scenes still load and match archived baseline semantics (before/after capture subset at Minimum/Maximum regression, no new visual claims); no geometry regression in captured architecture/religious scenes.
- Main risks: preserving existing behavior/hashes; over-abstracting before style data model; material base collisions; `ModelDocument` validation compatibility.

**A2 — World-compatible placement, transform, and batch multi-root stamping contract**
- Objective: add deterministic placement (`SitePlacement`/`BuildingPlacement`: position, yaw, elevation, footprint, foundation mode) and chunk/root-aware stamping so buildings can be placed on terrain and never reset an unrelated octree; support one building per root or chunked block roots.
- Existing files: `ArchitecturalPlan.cpp`, `ModelDocument::stamp`, `Octree`, `LocalScene` layers/chunk residency, `SceneContentBuilder`.
- New components: placement/batch-stamp API, root/chunk assignment helper, optional `.vkmodel` model-instance data; memory metrics hooks; tests for multi-root apply without reset.
- Dependencies: A1.
- Scope: no city layout; test against a terrain height function stub and multi-root octree; add explicit `Octree`/table budget diagnostics.
- Integration: lab scenes use shared merge/stamp helper; future city uses same; chunk/paging path documented.
- Automated tests: multi-root stamp/transform determinism, terrain-conforming footing placement, octree/table budget assertions, reset-vs-append semantics; no regression in `.vkmodel` tests.
- Visual acceptance: Maximum capture of one building placed on sloping test terrain and two buildings in separate roots; validation-clean, compare to flat-lab baseline.
- Main risks: octree root bounds/tile resolution; thread-safety/chunk residency gates; multi-root table cap.

**A3 — Reusable architectural component kit expansion (data-driven arches/orders/facades/roofs/galleries/detail)**
- Objective: add reusable primitive/component builders for true arches (round/pointed/horseshoe/lobed), columns/orders/arcades/entablatures, wall assemblies/cornices/rustication/string courses, roof forms/dormers/skylights/dome/vault approximations, windows/doors/tracery/balconies/loggias/galleries/stair rails, and decoration/azulejo/tile bands.
- Existing files: `ArchitecturalPrimitive.*`, `ArchitecturalComponents.*`, `ReligiousComponents.*`, `.vkmodel` shape vocabulary, `ArchitectureModel`/validator reference.
- New components: component descriptors/spec structs (one per header), shared builders, primitive operations for arch shape/CSG intersection where needed; all emit `.vkmodel`-compatible ops.
- Dependencies: A1 (primitive/shape contract); can parallel with A2.
- Scope: library + unit geometry/bounds/validation tests; no style rewrite yet.
- Integration: Residential/Religious/Garden/Agriculture builders migrate to shared kit incrementally without changing lab recipes.
- Automated tests: primitive equivalence/round-trip, bounds/normals/SDF validity for each component, material-role checks, performance sanity on `.vkmodel` op counts.
- Visual acceptance: Renderer test scene showing one reference building per component group (arches/orders/roofs/balconies/galleries) in Maximum mode, validation-clean.
- Main risks: operation count/node growth; avoiding non-convex/unsupported primitives; preserving low-cost SDF.

**A4 — Architectural material roles and procedural recipe mapping**
- Objective: replace shared-base collisions with explicit material roles/recipes for glass, water, thatch, brick, marble, wood species, plaster/render, roof tile/slate/copper, metal, concrete, azulejo, soil/hedge/lawn/crops, preserving existing scene material table/base contract.
- Existing files: `ArchitecturalMaterialRole.*`, `ArchitecturalPlan::toModelDocumentJson`, `SceneMaterialTable`, `Materials`/procedural catalogues, stadium base rules.
- New components: role→material mapping schema/validation, optional PBR/HSV/procedural parameters in plan document, water material path selection, test fixtures.
- Dependencies: A1; coordinate with material catalog owners.
- Scope: data/validation/emission only; no shader rewrite unless a validated material base is missing.
- Integration: all generators use role mapping; `ModelDocument` validates base range/procedural flags; renderer receives existing material indices.
- Automated tests: role matrix unique/valid bases, unknown fallback, `.vkmodel` material round-trip, existing test models unaffected.
- Visual acceptance: Maximum material swatch/building comparison capture; water/glass/thatch visibly distinct from stone/grass tints.
- Main risks: base-slot collisions (stadium/terrain reserved slots), procedural texture compatibility, shader cost.

**A5 — Village/town vertical slice model (data-only settlement seed/schema)**
- Objective: define versioned settlement data model + deterministic seed/substream contract (settlement type/size/density/historical context/terrain context results, district/block/lot/building/road placeholders) without generation.
- Existing files: `HistoricalDatabase`, `WorldGeneration*` manifest/identity, `SceneDocument*`, JSON codecs (`DocumentJson`/`GeoJsonValue`).
- New components: `SettlementConfig`, `SettlementLayout`/district/block/lot records, seed stream mapping, JSON codec + validation, invariant tests.
- Dependencies: A1/A2 interfaces (can begin after A1); no generator body.
- Scope: serialization/validation/identity only; used by all later city tasks.
- Integration: future `WorldGeneration` stage and `.vkscene` city configuration; manifest-ready.
- Automated tests: schema round-trip, deterministic substreams, invalid config rejection, world identity hashing, size/density/population invariant validation.
- Visual acceptance: none required beyond schema tests (no visual change); document.
- Main risks: freezing too-rigid schema before placement/road needs known; versioning.

### Group B — Building geometry and typologies

**B1 — Residential typology completeness**
- Objective: implement distinct programmes for rural houses, urban townhouses, apartments/multi-storey blocks, courtyard houses, mansions/palaces, worker/row housing; separate unit/floor/party-wall/street-front logic; correct generic typology dispatch.
- Existing: `ResidentialBuildingGenerator.*`, `ResidentialRoom/Opening`, `ArchitecturalStyleCatalog`, `ArchitecturalComponents`.
- New: residential archetype builders (row/townhouse, apartment block, palace/manor, courtyard/casa), facade bay repetition, stair cores/balconies/shop-capable ground floors, mixed-use room stacks; style-agnostic hooks.
- Dependencies: A1–A4; A5 for placement config later.
- Scope: residential family only; no roads/city layout.
- Integration: via A1 registry; existing 8 scenarios remain passing.
- Tests: per-archetype geometry/validators, multi-storey/stair/room bounds, deterministic seeds, no wall overlaps, style/typology compatibility; golden captures for new archetypes.
- Visual acceptance: Maximum captures of each new residential type with clear distinctions (row, apartment, palace, courtyard, worker housing) and validation-clean logs.
- Risks: op-count/node cost for multi-unit buildings; style coupling; validator assumptions on plan form.

**B2 — Commerce and market typologies**
- Objective: generate shops/shop-houses, bakeries, butchers, taverns/inns, cafes/restaurants, markets/market halls, warehouses, trading houses.
- Existing: A1 registry, A3 components, `ResidentialOpening::Kind::ShopFront`, agriculture simple halls (reuse but not rely on farm layout).
- New: commerce parameter/program builders (shopfront/awnings/signage/counters/storage/back-of-house; market hall bays/roof; warehouse bays/loading doors), style-material hooks.
- Dependencies: A1–A4; B1 for shop-houses if desired.
- Scope: commerce family only; no city placement.
- Integration: registry; shared component kit; produce `.vkmodel` and room/opening records for access validation.
- Tests: geometry/bounds/openings/access affordances per type, determinism, material roles, `.vkmodel` round-trip.
- Visual acceptance: Maximum lab/capture comparison of commerce set, readable shopfronts/market/warehouse.
- Risks: material/signage/glass cost; façade complexity; avoiding generic box-only look.

**B3 — Agriculture building and crop/vegetation visual pipeline**
- Objective: consolidate farm building generator and build the real renderer-facing pipeline for crops/orchards/vineyards/olive/montado/pasture/farm buildings/livestock.
- Existing: `AgriculturalBuilding.*`, `AgriculturalGenerator.*`, `AgriculturalPlanting`, `LivestockHerd`, `FieldParcel`, `TreeHandler`/`FoliageSystem`/`LayerFoliage`/`TreeSpeciesRegistry`/`TreeImpostor`, tree assets, `SceneContentBuilder::layerFoliage`/`layerImpostors`.
- New: crop-to-geometry adapter (row/vine/tree/shrub/herb/pasture), crop→species/asset mapping with LOD/impostor cards, field material/tillage/row visuals, orchard/vineyard/olive/montado patterns, barns/granaries/silos/stables/dairy/processing buildings, livestock placement records→existing/new instance renderer adapter; lab scene serialization of record channels; terrain/slope coupling stub.
- Dependencies: A1–A4, A5; can run parallel with B1/B2/B4/B5/B6/B7 after foundations.
- Scope: agriculture family + consumer adapters; no city layout.
- Integration: `SceneContentBuilder` foliage/impostor/instance bindings; `.vkmodel`/plan geometry; terrain/water surface hooks; no duplicate renderer.
- Tests: record→instance count/determinism, species mapping coverage for all 37 crops/categories, SDF/foliage parity, validator end-to-end, scene builder binding tests; update stale agriculture spec claims.
- Visual acceptance: Maximum captures of Douro vineyard, Minho mixed, Alentejo montado, Algarve orchard, pasture/dairy and farm building set with visible rows/trees/animals/farm buildings (not bare slabs), validation-clean.
- Risks: node/foliage memory, instance budgets, GLTF/tree species mapping, performance; fixing current false spec claims.

**B4 — Civic, administration and defensive typologies**
- Objective: generate town halls, courts, prisons/guard stations, barracks, castles/fortifications, city gates, customs buildings.
- Existing: A1–A4, `ArchitecturalStyleProfile`, historic fortification/castle typology records, `ArchitectureValidator`.
- New: civic/administrative builders (hall/council chamber/archive/arcade/bell/clock tower), defensive builders (wall segments/towers/gates/crenellations/arrow loops/bastions), customs/barracks blocks; gate/city-wall connection hooks for later road layout.
- Dependencies: A1–A4, A5; B1/B2 optionally for reuse.
- Scope: civic/defensive subset; no city wall layout yet.
- Integration: registry; output gate/wall connection points for city stage.
- Tests: geometry/room/opening/access validation, wall/gate connection metadata, deterministic seeds, style compatibility.
- Visual acceptance: Maximum captures of town hall, gatehouse/wall, barracks/fortification element set.
- Risks: large wall SDF node cost; style/period accuracy; gate placement API needs future city layout.

**B5 — Education, health, culture and public-bath typologies**
- Objective: generate schools/universities, libraries/archives, laboratories/observatories, hospitals/infirmaries/pharmacies, public baths, theatres/concert halls/museums/galleries/sports/arena facilities.
- Existing: A1–A4, `ReligiousComponents` dome/column/arcade reuse, garden pavilion/gallery structures, stadium scene as non-generic reference.
- New: institutional builders (classroom/lecture/library stacks/lab/observatory dome, ward/clinic/pharmacy, bath complex caldarium/tepidarium/frigidarium, theatre cavea/stage, museum gallery wings, arena/sports stand).
- Dependencies: A1–A4, A5; A3 components essential.
- Scope: education/health/culture typologies only; no city layout; stadium complex remains existing bespoke asset unless generic arena variant specified.
- Integration: registry; reuse component kit/room records/access validator.
- Tests: per-typology geometry/room bounds/determinism/material/period filters (anachronism), `.vkmodel` round-trip.
- Visual acceptance: Maximum captures of representative theatre, museum/library, hospital/bath, school/observatory set.
- Risks: high op counts and style diversity; scoping each typology to first-class historical subset to avoid overreach.

**B6 — Religious architecture completion and reuse**
- Objective: complete temple/Protestant/other tradition profiles, enrich existing styles with component kit, reusable chapel/mosque/synagogue/monastery variations, ensure spot/access/liturgy consistency.
- Existing: `ReligiousStyleCatalog.*`, `ReligiousComponents.*`, `ReligiousBuildingGenerator.*`, historical DB styles/typologies/examples.
- New: tradition/profile mappings for missing styles/traditions, temple plans, additional decoration/interior/altar/minaret/cloister variants, period/material validation refinements.
- Dependencies: A1–A4, A5.
- Scope: religious family only; preserve nine PASS scenarios or regenerate evidence for improved output.
- Integration: registry; shared components; `.vkmodel`; validator; lab capture regression.
- Tests: expand CPU suite for all style/tradition/typology combinations, openings/roof/flat evidence; golden plan/validator checks.
- Visual acceptance: Maximum captures for new religious types + regression nine existing; no visual regressions.
- Risks: op-count increase for large cathedrals/monasteries already near 1.1M nodes; LOD/detail controls.

**B7 — Industrial, production and infrastructure buildings**
- Objective: generate blacksmiths/workshops, foundries, carpentry, pottery, textile workshops, tanneries, sawmills, mills/watermills/windmills, breweries, wineries/olive presses, factories, mines/quarries and warehouses.
- Existing: A1–A4, agriculture mills/wine/olive simple halls, `ArchitecturalComponents`, `ArchitecturalStyleProfile` industrial/brick/steel/glass, DB typologies.
- New: production building builders with process equipment (forge/hearth, kiln, loom/shed, vats, saw frames, mill race/wheel, brewhouse, press, sawtooth/industrial roof, mine headframe/quarry cut), hazard/open-side/yard attachments.
- Dependencies: A1–A4, A5; B3 for farm-scale mills; A4 industrial materials.
- Scope: production/industry family; no factory district/city layout.
- Integration: registry; shared components; `.vkmodel`; cart/road/loading point metadata for later roads.
- Tests: per-process geometry/room/opening/material/period tests, determinism, `.vkmodel` validation, access metadata.
- Visual acceptance: Maximum capture set for representative industrial buildings/mills/kilns/presses/factory.
- Risks: equipment geometry op cost; anachronism/per-period rules; smoke/emission not part of scope unless explicitly reused.

### Group C — Historical and regional differentiation

**C1 — Data-driven style differentiation (eliminate duplicate presets)**
- Objective: replace hard-coded style branches/duplicate residential presets with data-driven profile + component recipes for all 34 styles (true Gothic/Romanesque/palace/tenement/industrial/neoclassical/art nouveau/art deco/modernists etc.).
- Existing: `ArchitecturalStyleProfile`, `ArchitecturalStyleCatalog`, `HistoricalStyle` characteristics, A3 kit, B generators.
- New: style profile feature schema + style recipe table/data validation, regional overrides, provenance to historical evidence, explicit unsupported-style failure/warning rather than silent generic fallback.
- Dependencies: A1–A4, B1–B7 at least representative builders.
- Scope: geometry style mapping; no city layout.
- Integration: all building generators consume profile; `.vkmodel` output/materials; validator checks style-required features.
- Tests: every one of 34 styles generates distinct validated feature set; no accidental identical geometry across distinct styles (excluding intentional aliases); style/period/region applicability checks.
- Visual acceptance: Maximum side-by-side gallery capture of all 34 style representatives (at least one per style) with visible structural differences; validation-clean.
- Risks: huge visual/geometry scope; must avoid inventing unsupported architecture; material/op budget; keep scope to documented characteristics.

**C2 — Period/material/construction-technology constraints**
- Objective: enforce historical construction/material availability and anachronism per period/region, map DB materials/techniques to geometry/material choices and structural logic (stone/asher, brick, adobe, timber, concrete, steel/glass, roof types, vaults).
- Existing: `HistoricalDatabase` materials/techniques/style characteristics, `ArchitecturalValidator`, materials role map.
- New: structured material/technique catalog validation, period-specific component eligibility, construction-system templates, evidence/warnings.
- Dependencies: A1–A4, C1.
- Integration: all generators query shared rules; validators report actionable issues; `ArchitecturalMaterialRole` uses A4 recipes.
- Tests: anachronism matrix for all styles/periods, material availability, negative tests, no false errors for captured scenarios.
- Visual acceptance: regression captures for selected period pairs (e.g., Roman vs Renaissance vs Industrial) demonstrating material/structural change.
- Risks: incomplete historical data; balancing strictness vs generation.

**C3 — Regional/urban morphology and typology-style rules**
- Objective: expand region presets into coherent regional building/urban character rules (Portuguese/European regional forms, typology-style compatibility, plot/tenement/street-wall tendencies as metadata for city stage).
- Existing: region presets, `HistoricalDatabase` regions/cultures/styles/typologies, C1/C2 profiles.
- New: regional rule profiles, typology↔style compatibility tables, urban-form hints (row/semi-detached/detached/courtyard/tenement, heights/roof orientation), provenance.
- Dependencies: C1/C2, B1–B7.
- Integration: city layout/plot generation consumes hints; buildings consume styles/typologies.
- Tests: compatibility matrix validation, deterministic resolution per region/period/typology, tests for all 34 regions.
- Visual acceptance: Maximum comparison of same typology across 5+ regions showing regional differences.
- Risks: over-constraining; data curation effort.

**C4 — Historical/regional golden validation suite**
- Objective: lock all style/typology/region/period behaviors with golden CPU tests and allow controlled regeneration of expected hashes/features.
- Existing: CPU test scripts, lab controller tests, plan JSON/hash, capture snapshots.
- New: golden feature/geometry manifests, coverage assertions, regression diff reports; updated specs from source truth.
- Dependencies: C1–C3, B1–B7.
- Integration: CI/agent gate before city work.
- Tests: full matrix determinism, no catalog-only style/typology silent fallbacks, required rendered feature flags; update stale docs.
- Visual acceptance: none new; gate existing captures.
- Risks: brittle hashes; keep semantic/feature assertions alongside hashes.

### Group D — Road generation

**D1 — Repair road test runner + authoritative road/network model**
- Objective: fix `scripts/test_linear_features.sh` source list (pre-existing link failure), define an explicit road graph/edge/intersection/node/sidewalk/lane/class schema compatible with `LinearFeatureNetwork` and building frontage.
- Existing: `src/world/linear/*`, `src/geometry/sdf/primitives/Road*`, `OpenWorldTerrain::paintLinearFeatures`, `tests/linear_feature_test.cpp`, `scripts/test_linear_features.sh`.
- New: road graph types (nodes/edges/lanes/crossings/access connections), sanitize/JSON codec, deterministic subdivision/junction detection, test runner fix.
- Dependencies: A2 placement contract; can start after A1.
- Scope: graph/data + existing linear tests re-enabled; no new rendering.
- Integration: derive existing `LinearFeature` authored curves/route requests from graph; renderer paint path consumes graph-derived splines.
- Tests: re-enabled 136 linear tests + graph topology/intersection/connectivity/determinism/JSON tests.
- Visual acceptance: existing road paint debug maps/lab capture regression; no visual regression.
- Risks: reconciling two representations; preserving existing linear feature results.

**D2 — Road class, block/street-network generation**
- Objective: procedurally generate connected street networks/blocks from settlement parameters/terrain: main/secondary/residential/narrow historical/pedestrian/market/industrial/rural roads, irregular organic vs planned grid/axial patterns, blocks/parcels boundaries, intersections.
- Existing: D1 graph, `LinearRoutePlanner`, `OpenWorldTerrain`/environmental fields, `ArchitecturalVariation`.
- New: street layout generators (grid/organic/radial/waterfront/fortified), intersection/junction builder, block polygon/subdivision, road class style presets, road–terrain constraint integration, deterministic seed substreams.
- Dependencies: D1, A5, terrain/field APIs.
- Scope: network + blocks; no building placement yet (but emits parcels/frontage edges).
- Integration: output authoritative road graph/blocks consumed by city/building/utility tasks; Open World road wrapper optionally generated from it.
- Tests: connectivity (all blocks reachable), no crossing water except bridge policy, slope/grade compliance, deterministic seeds, block areas/counts, road class widths, JSON roundtrip.
- Visual acceptance: Maximum top-down/overview capture of a generated small-town street network with connected blocks and intersections painted/materialized.
- Risks: network generation complexity; terrain obstacles; performance of A* for many edges; connectivity convergence.

**D3 — Physical road geometry, surfaces, sidewalks, bridges/tunnels/retaining walls**
- Objective: represent roads as visible geometry beyond paint: curbs/sidewalks/verges, cobbles/flagstones/dirt/gravel/asphalt materials, intersection corners, crossings, markings, retaining walls, embankments, bridges over water, tunnels through steep terrain, stairs/ramps for pedestrian streets.
- Existing: D2 graph, `LinearFeatureVerticalProfile`, `RoadModifiedTerrainSurface`, `RoadPaintBrush`, `RoadSpline`/`RoadDistanceFunction`, `ArchitecturalComponents`, terrain/water stamping.
- New: road surface SDF/slab generation per edge, sidewalk/curb profile components, bridge/tunnel/retaining wall component/builders, road material resolver expansion (markings/cobble/asphalt/dirt/wood bridge), junction geometry.
- Dependencies: D2, A3/A4.
- Scope: physical road infrastructure geometry/materials; no building placement logic.
- Integration: emits `.vkmodel`-compatible primitives/terrain paint in same root/chunk strategy; bridges span water from hydrology/terrain level; retains road table node budget.
- Tests: geometry bounds/clearance/continuity, bridge spans water with abutments, tunnel clears terrain, sidewalk width/step-free ramps, terrain intersection snapshots, material index validation; performance budget tests.
- Visual acceptance: Maximum streetscape capture showing continuous roads, curbs/sidewalks, intersection, bridge and retaining wall with distinct materials, validation-clean, shadows/reflections checked.
- Risks: node budget/op explosion; terrain boolean/bridge geometry; visual quality/material uniqueness; water/terrain sync.

**D4 — Building frontage, access, pathfinding and network validation**
- Objective: connect buildings/plots to roads, orient doors/frontage, generate access paths/driveways/courtyard entrances, validate reachability/emergency/accessible routes and traffic/pedestrian hierarchy using `ArchitectureValidator` concepts.
- Existing: D1–D3, A2 placement, `ArchitectureModel`/`ArchitectureValidator`, `ResidentialOpening` doors, `B` building outputs.
- New: frontage assignment data, access-path builder, road/building graph, geometry-probe validation adapter for city SDF, curb cuts/driveways, pedestrian/vehicle route checks, service/loading connections.
- Dependencies: D2/D3, B building outputs, A2.
- Integration: city block/lot stage uses frontage/access; validator consumes actual octree probe; roads connect all buildings.
- Tests: every building has road/path access, door faces street/access, no blocked doorway, accessible route checks, determinism, negative tests (disconnected block fails).
- Visual acceptance: Maximum overhead + street-level captures showing buildings accessed from streets/sidewalks, gates/driveways; validation report clean.
- Risks: geometry probe performance; complex courtyards/alleys; accessibility semantics.

### Group E — Urban infrastructure

**E1 — Water supply and sanitation infrastructure**
- Objective: generate city water supply and sanitation concepts: wells/fountains/cisterns/aqueducts/channels/public standpipes and drainage gutters/culverts/sewers/ditches/cesspits/waste collection points tied to roads/terrain/water; render real geometry/materials (water and drainage).
- Existing: irrigation/garden water features, `HydrologyField`, water rendering/material system, `ArchitecturalComponents::addFountainBasin/addCistern`, A4 material roles.
- New: infrastructure graph nodes/edges, water source/distribution/coverage rules, drainage network flow/gravity rules, geometry builders (aqueduct arcade/channel/well/cistern/fountain/gutter/culvert), material routing to water system; sanitation typology/facility data.
- Dependencies: A3/A4, D2/D3 (roads/terrain), A5.
- Scope: water + sanitation only; no city layout.
- Integration: nodes snap to roads/terrain/water; geometry emitted via plan/terrain paint; no dead record-only features; data exposed for coverage validation.
- Tests: supply/demand graph connectivity, gravity/flow fallback, no water feature inside solid/outside terrain, material base/water path checks, JSON/determinism, `ArchitectureValidator` / probe clearance.
- Visual acceptance: Maximum captures of fountain/well/cistern, aqueduct/channel, street gutter/drainage feature with visible water and stonework, validation-clean.
- Risks: water material/shader integration; node budget; historical sanitation realism; coupling to hydrology.

**E2 — Energy, mills and lighting infrastructure**
- Objective: generate historical/proto-industrial energy features (watermills/windmills/mechanical transmission/kilns) and optional street lighting fixtures/zones with real geometry and functional metadata; avoid modern electrical systems unless period-appropriate.
- Existing: agriculture mills/water wheel, `ArchitectureModel::LightingZone` validator, `DirectionalLight`/scene lights, B7 industrial.
- New: energy/lighting infrastructure records/builders, fixture geometry (lantern/brazier/lamp post), mill placement near water/roads, coverage/night-readability validation; period gating (no electric grid before availability).
- Dependencies: E1/roads D2/D3, B7, A3/A4.
- Scope: energy/lighting only.
- Integration: street-light fixtures mounted along road graph; mill siting via hydrology/wind fields; lighting zones optional validator input.
- Tests: period anachronism (electric before industrial rejected), fixture geometry/clearance, mill water proximity/road access, coverage checks.
- Visual acceptance: Maximum day + night capture showing lit street fixture/lantern and mill, validation-clean.
- Risks: night lighting/performance; simulation claims; keeping historical scope honest.

**E3 — Transport, logistics and public buildings infrastructure**
- Objective: generate ports/docks/quays, railway stations/depots (period-gated), warehouses, terminals, stables/vehicle depots, loading bays, bridges/aqueduct reuse as infrastructure; connect logistics nodes to road/water networks.
- Existing: B2/B4/B7 outputs, D3 bridges, E1 water, `ArchitectureValidator` site/parking/pedestrian model, `HistoricalDatabase` typologies `station`/`warehouse`/`bridge`.
- New: transport node/terminal data + generators, quays/harbor basins/loading docks, rail track/traincase/depot (industrial period), parking/stable yards, loading-bay connection rules, logistics metadata.
- Dependencies: D2–D4, E1, B2/B7.
- Scope: transport/logistics infrastructure.
- Integration: terminal buildings placed/connected via city layout; water/rail/road graph links; no vehicles required unless explicitly reused from Vehicle Lab.
- Tests: node connection/access, period gating, geometry/clearance, docks at water edge, deterministic layout, validation.
- Visual acceptance: Maximum captures of harbor quay/warehouse, station/loading depot, bridge/road connection, validation-clean.
- Risks: out-of-scope complexity; period-appropriate transport subsetting; node/material cost.

**E4 — Public spaces, squares, parks and monuments**
- Objective: generate connected public realm: plazas/market squares, tree-lined promenades, town parks/gardens, public courtyards/galleries, monuments/memorials/fountains/statues, cemeteries; reuse GardenGenerator components and real planting rendering (B3 adapter).
- Existing: `GardenGenerator`/`GardenStyleCatalog`/`GardenStructure`/`GardenWaterFeature`, B3 planting adapter, D2/D4 road/block geometry, `ArchitectureModel` exterior spaces.
- New: public-space typology/layout generators, plaza/paving/bench/lighting/tree-grid builders, monument/statue/memorial/cemetery builders, block-edge integration, public-space coverage rules.
- Dependencies: D2–D4, E1 water, B3 planting visuals, A3/A4.
- Scope: public spaces only; no district layout.
- Integration: district/city layout reserves public-space parcels; outputs use actual planting/water/material/build geometry channels.
- Tests: public-space geometry/bounds/access/coverage, deterministic seeds, no overlaps with buildings/roads, cemetery/monument period rules, validation.
- Visual acceptance: Maximum captures of town square/market plaza, park/promenade, monument/cemetery with visible paving/trees/water, validation-clean.
- Risks: foliage/water cost; composition with city layout; scope size (split cemetery/monument if needed).

### Group F — District and city layout

**F1 — Settlement model, size/density/population and deterministic growth config**
- Objective: implement settlement configuration/state: type (hamlet/village/town/city), extent, population/households, density targets, historical period/region/culture, terrain/water/road constraints, growth stages/expansion rules; deterministic master seed/substreams; serialization.
- Existing: A5 schema, `HistoricalDatabase`, `ArchitecturalVariation`, `WorldGeneration` identity/cache/manifest patterns.
- New: settlement config/resolver, density/population allocation formulas (documented historical heuristics, not fake precision), district demand mix (residential/commerce/industry/civic/religious/agri/public), growth phases/timeline state, JSON codec/validation, deterministic substream registry.
- Dependencies: A5, B/C/D/E interfaces at least registry/schema; can start early after A5.
- Scope: data/config/allocation logic; no geometry.
- Integration: city generator orchestrator and scene config; future worldgen stage.
- Tests: config roundtrip, deterministic seeds/distribution, population/density consistency, growth phase timelines, invalid input handling.
- Visual acceptance: none (data); optional debug map of allocation.
- Risks: historical plausibility vs arbitrary numbers; mutable growth state complexity; testability.

**F2 — District, block and lot allocator with terrain/water/road awareness**
- Objective: partition city into districts/blocks/lots using road network, terrain slope/height/water/flood/fields, public-space and defensive constraints; allocate lot land uses/sizes/coverage; produce buildable placement slots.
- Existing: D2 road/blocks, F1 config, `OpenWorldTerrain`/EnvironmentalField/Hydrology field APIs, `ArchitecturalPlan` bounds.
- New: district generator, block subdivision/lot polygon/layout, land-use zoning, buildable envelope/slope/terrain height sampling, water/road setbacks, defensive/waterfront/agrarian fringe districts, deterministic RNG streams.
- Dependencies: D2, F1, A2 placement, B/E generators' footprints.
- Scope: district/block/lot spatial layout; no final city scene build.
- Integration: emits `SettlementLayout` with roads/blocks/lots/build requests; buildings/utilities/public spaces consume; uses real terrain/fields, not flat plane.
- Tests: block/lot geometry valid/non-overlapping, road frontage, terrain slope/water rejection, land-use targets/density, deterministic seeds, JSON roundtrip.
- Visual acceptance: Maximum overhead debug/real capture of city blocks/plots on terrain with roads and reserved public/agri/industrial districts.
- Risks: geometry robustness/self-intersection; terrain constraints; multi-objective layout quality; performance.

**F3 — Building assignment, placement, function/ownership and growth execution**
- Objective: turn lots into building requests using typology/style/period/region rules, assign ownership/function/occupancy metadata, place/orient buildings on terrain with foundations/courtyards/frontage, apply growth/expansion phases; invoke actual building generators and batch stamp.
- Existing: A1/A2 registry/placement/batch stamp, B1–B7 generators, C rules, D4 frontage/access, F2 lots, E infrastructure hooks.
- New: building assignment/placement orchestrator, ownership/function model, lot-fitting/height/style variation, foundation/terrace/retaining adapters, expansion/infill/replacement phase driver, deterministic seeds per lot, scene builder integration.
- Dependencies: F2, A1/A2, B1–B7, C1–C3, D4, E1–E4.
- Scope: builds a district/settlement layout with real building/road/infrastructure plans; no new geometry pipeline.
- Integration: outputs `ArchitecturalPlan`/batch stamp into chunked roots; road/infrastructure records from D/E; scene `.vkscene`/city lab consumes.
- Tests: lot fills/occupancy/coverage, every placed building valid & accessible, consistent function/ownership assignment, growth-phase invariants/determinism, multi-root budget checks, no overlaps with roads/water/other buildings.
- Visual acceptance: Maximum overview + street-level captures of a generated small settlement showing buildings (mixed residential/commerce/civic/religious/farm), roads, public space, infrastructure; validation-clean.
- Risks: integration complexity across all systems; op/node budget; placement collisions; style/typology mismatch; cancellation/time budgets.

**F4 — City orchestration, persistence, worldgen stage and streaming integration**
- Objective: make final city orchestration reusable from `.vkscene`/World Genesis: city scene builder/lab kind, stage DAG/order, manifest/hash/cache/cancel/rebuild, serialization/persistence of generated layout and building instances, chunk/root streaming policy, export.
- Existing: F1–F3, `SceneDocumentScene`, `SceneContentBuilder`, `WorldGeneration*`, `LocalScene` chunk residency, `SceneManager` replace, `ModelDocument`/SceneProgram.
- New: `CityScene`/`CityContentBuilder` (or lab kind), `WorldGenerationStage` integration (explicit new stage or post-I) with dependencies/manifest fields; city JSON/save/restore; chunk/root partition + optional residency hook; progress/cancel; `.vkscene` config; export hooks.
- Dependencies: F3, A2, worldgen/scene infrastructure.
- Scope: orchestration/persistence/streaming only; no new building/road algorithms.
- Integration: `.vkscene` city scene, menus/controller/widget minimal (or read-only city config first), reload/live rebuild, manifest/hash, scene export; reuse existing world stage identity/cache.
- Tests: full city build determinism/manifest hash, selective/partial rebuild, cancel/failure recovery, save/load roundtrip, multi-root budget/table counts, chunk residency smoke, scene document/export regression.
- Visual acceptance: Maximum capture of a saved/reloaded generated settlement; no visual change vs direct build; validation-clean.
- Risks: worldgen DAG ordering, scene state size, chunk/residency GPU gate, cache invalidation.

### Group G — Complete city demonstration

**G1 — Complete historical city demonstration scenes**
- Objective: ship complete, historically scoped demonstration settlements using the real pipeline: e.g., small medieval Portuguese village/farm cluster, Roman/Islamic or Renaissance town/port, fortified hill town/city district; all building/road/infrastructure/public-space/agriculture channels exercised.
- Existing: A–F complete; `assets/scenes/*.vkscene`; `HistoricalDatabase`; city scene/lab.
- New: `.vkscene` city demo configurations, historical recipes (region/period/type/density), optional city lab/web UI controls, demo camera poses, capture manifests.
- Dependencies: F4, complete enough B/D/E subset.
- Scope: demo data/scenes and polish only; no new systems unless gaps found (open follow-ups).
- Integration: built-in scene library, `SceneTypeRegistry`, capture harness, scene export.
- Tests: scene document validation, deterministic build/hashes, validator clean, budget caps under limit, save/load.
- Visual acceptance: Maximum-quality day/night overhead + street-level + interior/public-space captures for each demo with validation-clean logs, human-visible materials/lighting/shadows, no slabs/dead records.
- Risks: performance/cap limits; breadth; asset/scene size; RADV compatibility path.

**G2 — City separation-of-systems proof and parity audit**
- Objective: verify no disconnected/duplicated systems remain: building generators produce world-compatible geometry, roads connect buildings/blocks, infrastructure connects to roads/terrain, districts use actual generators, city orchestrates only; publish source-grounded audit.
- Existing: all A–G1.
- New: contract tests/invariants, integration matrix, architecture audit report (Markdown/LaTeX per policy), updated README/API/handbook/spec indexes.
- Dependencies: G1.
- Scope: verification/documentation; fixes only defects found (no scope creep).
- Integration: test scripts, capture manifest, docs/handbook update; `make docs`.
- Tests: end-to-end city contract suite, consumer assertions (plantings/livestock/records actually reach renderer channels), all CPU suites, linear runner fixed, no catalog-only false claims.
- Visual acceptance: capture matrix sign-off against G1 criteria; no stale artifacts.
- Risks: finding late systemic gaps; schedule; docs drift.

### Group H — Visual validation and performance

**H1 — City-scale performance, memory and streaming benchmark**
- Objective: reproducible CPU/GPU benchmark for generated city configurations: generation/layout/stamping timings, op counts, JSON/scene size, octree node/payload stats, raymarch table nodes/roots/percent, GPU frame timings by view/pass, RSS/VRAM; thresholds and LOD/detail/chunk sweep.
- Existing: G1 cities, `GpuProfiler`, renderer budget logs, `Octree::memoryStats`, `scripts/bench_*` patterns, task 27 memory controller.
- New: `tests/city_generation_benchmark.cpp`/`.py` runner, benchmark JSON/logs under `logs/city-generation/`, budget gates.
- Dependencies: G1/F4; can start earlier with synthetic city.
- Scope: measurement/analysis tooling; no new behavior unless perf fixes identified (separate task).
- Integration: CI/agent benchmark script; report data committed as permitted by repo rules (logs raw maybe ignored; archive metric summary).
- Tests: benchmark runs deterministically/repeatably, fails on budget/regression thresholds; JSON schema.
- Visual acceptance: none directly; captures optional evidence of benchmark views.
- Risks: host variance; GPU shared memory measurement tooling; large runtimes -> keep small/default repeatable.

**H2 — City visual validation matrix and capture harness**
- Objective: extend capture harness for city scenes: selectable camera presets (overview, street, square, interior, waterfront/fortification, day/night/weather), validation/log checks, material/shadow/reflection/GI checks, image inventory/manifest, no fabricated evidence.
- Existing: `scripts/capture_civilization_labs.py`, server `/render`, city demos.
- New: `scripts/capture_city_validation.py` (or generalized harness), camera preset/views, metrics manifest, baseline comparison helpers/diff.
- Dependencies: G1, H1 optional; can parallel after G1.
- Scope: capture/validation tooling + evidence report; no geometry changes.
- Integration: logs under `logs/city-validation/`; reports/docs archive policy; validation-clean requirement.
- Tests: harness self-checks (PNG dimensions/SHA, manifest completeness, fails on validation errors or missing generation logs), deterministic recipe/seed records.
- Visual acceptance: complete Maximum renderer matrix for each G1 city; native-resolution inspection notes per view; document limitations honestly (including RADV compatibility fallback if needed).
- Risks: driver instability/compile cost; capture runtime; storage.

**H3 — Performance/LOD/streaming optimization iteration and final audit closure**
- Objective: using H1/H2 data, implement targeted LOD/impostor/detail/tile/chunk/streaming/instancing optimizations needed for smooth city interaction; re-benchmark and re-capture; close docs.
- Existing: H1/H2 evidence, renderer/octree/chunk residency/camera priority/progressive systems, A2/F4.
- New: measured optimizations (e.g., per-distance building detail/impostor, chunk paging/LOD, batched stamping, table budget management), budget tests.
- Dependencies: H1/H2, A2/F4.
- Scope: performance work strictly driven by measurements; no speculative data invention.
- Integration: renderer/octree/city scene; preserve validation cleanliness and visuals.
- Tests: regression suite + benchmark gates + memory/node budget checks; existing CPU/GPU suites.
- Visual acceptance: before/after Maximum captures for representative city views with visual equivalence bounds; validation-clean; archive report/PDF/timeline per repo rules if report updated.
- Risks: RADV driver limitations, visual regression, complexity of streaming/GPU residency; avoid modifying unrelated rendering.

---

## 16. Recommended first implementation task

**Recommended next task: A1 — Shared building program/typology contract and material/shape normalization** (Group A, §15).

**Why this first:** the audit shows four independent but real generators and no common building interface or typology dispatch; every later task (style completion, new typology families, road frontage, infrastructure, district/city layout) would otherwise duplicate generator/catalog/material/stamping glue or produce disconnected systems. A1 is Vulkan-free, low-risk to rendering, produces meaningful independently verifiable results immediately, and fixes two latent pipeline defects discovered here (`.vkmodel` `RoundedBox` mismatch and material-role base collisions) while preserving existing 35-scenario behavior.

**Exact A1 scope:**
1. Add one-public-type-per-header Vulkan-free API under `src/world/civilizations/` (names to be finalized in its spec, e.g., `BuildingRequest`/`BuildingProgram`/`BuildingTypologyRegistry`/`BuildingResult`) that:
   - wraps/configures existing `ResidentialBuildingGenerator`, `ReligiousBuildingGenerator`, `GardenGenerator` building parts, and `AgricultureGenerator` farm-building/house generation without changing their existing public outputs (compatibility wrappers);
   - resolves `Style/Period/Region/Culture/Typology` through `HistoricalDatabase` and explicitly reports supported/unsupported typologies/styles rather than silently falling back;
   - contains a deterministic seed/substream contract reusable by later city tasks.
2. Add a capability/feature registry for all 72 DB typologies and 34 styles, recording which generator/components implement each type and which are catalog-only; expose validation diagnostics.
3. Normalize `ArchitecturalPrimitive`/`.vkmodel` shape support: resolve `RoundedBox` validation/build support (either implement in `ModelDocument` or map to a supported shape with explicit policy) and establish the format for future arch/component primitives without breaking existing `.vkmodel`.
4. Add explicit `ArchitecturalMaterialRole` mapping/validation for distinct glass/water/thatch/flowerbed/hedge roles (or document/mark transitional base reuse until A4) so material bases are centralized and checked before new styles use them.
5. Do not add new building families, city layout, roads, infrastructure, renderer changes, or new labs in A1; keep existing lab scenes and tests green.

**A1 acceptance criteria:**
- CPU test suite (new) covering API determinism, compatibility with existing generator outputs/fixtures, typology registry completeness for all 72 typologies and 34 styles, material validation, shape round-trip, and explicit unsupported-case diagnostics.
- Existing six CPU suites remain green with exact counts/failures = 0; archived/lab regression captures unchanged semantically (no geometry change to existing captured scenes).
- `make -j8 debug` succeeds with zero new warnings; folder `README.md`/`API.md`, specs, handbook references and this audit's follow-up docs updated as required.
- Delivered in small logical commits through `MSG="... " ALERT_MODE=off make commit`; no Task 02+ implementation is started by the A1 owner until separately planned/approved.

---

## Appendix A — Inspected files (exact paths)

**Historical database / specs / reports:** `assets/history/european_civilizations.vkhistory`; `src/world/history/{README.md,API.md,HistoricalDatabase.hpp/.cpp,HistoricalCulture.hpp,HistoricalPeriod.hpp,HistoricalDateRange.hpp,HistoricalStyle.hpp,HistoricalMaterial.hpp,BuildingTypology.hpp,AgriculturalSystem.hpp,Crop.hpp,HistoricalCompatibility.hpp,HistoricalJson.hpp, and record codecs}`; `docs/specs/{european-historical-database.md,procedural-european-residential-architecture.md,procedural-religious-architecture.md,procedural-historical-gardens.md,procedural-historical-agriculture.md,terrain-aware-linear-features.md,architecture-connectivity.md,model-document.md,scene-document.md}`; `docs/{README.md,reports/README.md,civilization_labs_runtime_validation_closure.tex,european_civilizations_procedural_architecture.tex,procedural_european_architecture.tex,procedural_religious_architecture.tex,procedural_historical_gardens.tex,procedural_historical_agriculture.tex}`.

**Civilizations:** `src/world/civilizations/README.md`, `API.md`, all `*.hpp/*.cpp`: `ArchitecturalComponents.*`, `ArchitecturalMaterialRole.*`, `ArchitecturalPlan.*`, `ArchitecturalPrimitive.*`, `ArchitecturalStyleCatalog.*`, `ArchitecturalStyleProfile.hpp`, `ArchitecturalValidationIssue.*`, `ArchitecturalValidationReport.*`, `ArchitecturalValidator.*`, `ArchitecturalVariation.*`, `ArchitectureLabRecipe.*`, `ArchitectureLabScene.*`, `FieldParcel.*`, `GardenConfig.*`, `GardenDesign.*`, `GardenGenerator.*`, `GardenLabRecipe.*`, `GardenLabScene.*`, `GardenLayoutProfile.hpp`, `GardenPlanting.*`, `GardenStructure.*`, `GardenStyleCatalog.*`, `GardenValidator.*`, `GardenWaterFeature.*`, `AgriculturalBuilding.*`, `AgriculturalLandscapeConfig.*`, `AgriculturalLandscapeDesign.*`, `AgriculturalPlanting.*`, `AgriculturalProfile.hpp`, `AgriculturalStructure.*`, `AgriculturalSystemCatalog.*`, `AgricultureGenerator.*`, `AgricultureLabRecipe.*`, `AgricultureLabScene.*`, `AgricultureValidator.*`, `IrrigationFeature.*`, `LivestockHerd.*`, `ReligiousArchitectureProfile.hpp`, `ReligiousArchitectureValidator.*`, `ReligiousBuildingConfig.*`, `ReligiousBuildingGenerator.*`, `ReligiousBuilding.hpp`, `ReligiousComponents.*`, `ReligiousLabRecipe.*`, `ReligiousLabScene.*`, `ReligiousStyleCatalog.*`, `ReligiousTradition.*`, `ResidentialBuildingConfig.*`, `ResidentialBuildingGenerator.*`, `ResidentialBuilding.hpp`, `ResidentialOpening.*`, `ResidentialRoom.*`, `detail/PlanJson.hpp`.

**Scenes / assets / UI / controllers:** `assets/scenes/{architecture-lab,religious-architecture-lab,garden-lab,agriculture-lab}.vkscene`; `src/world/scenes/Scene.hpp`, `LocalScene.hpp/.cpp`, `SceneContentBuilder.hpp`, `document/{SceneDocumentScene.hpp/.cpp,SceneDocument*.hpp/.cpp,SceneDocumentLibrary.*}`, `components/OpenWorldTerrain.hpp`, `BiomeForestBuilder.*`, `LisbonTerrain.hpp`, `MadeiraTerrain.hpp`, `InlandWaterStamp.*`, `src/world/worldgen/{README.md,WorldGenerationStage.hpp,WorldGenerationDependencyGraph.cpp,WorldGenerationCoordinator.cpp,WorldGenerationData.hpp,WorldGenerationConfig.hpp,...}`; `src/app/controllers/CivilizationLabController.*`, `src/app/MyApp.{hpp,cpp}` (lab sync/apply/tests sections), `src/app/scenes/SceneManager.{hpp,cpp}`, `src/ui/widgets/{ArchitectureLabWidget,ReligiousLabWidget,GardenLabWidget,AgricultureLabWidget}.{hpp,cpp}`, `src/world/architecture/{README.md,API.md,ArchitectureModel.*,ArchitectureValidator.*}`, `src/world/landmarks/{README.md,API.md,buildings/README.md,infrastructure/README.md,document/README.md,document/API.md,document/ModelDocument.*,document/ModelDocumentLibrary.*}`, `assets/models/README.md`, `docs/specs/architecture-connectivity.md`.

**Linear / hydrology / terrain / vegetation / octree / render:** `src/world/linear/{LinearFeatureType.*,LinearFeatureStyle.*,LinearFeatureSurface.*,LinearFeatureConfig.*,LinearFeature.*,LinearFeatureCurve.*,LinearFeatureVerticalProfile.*,LinearFeatureNetwork.*,LinearRoutePlanner.*,LinearRoutePlanner.hpp,LinearRouteRequest.*,LinearRouteResult.hpp,LinearRouteCellSample.hpp,LinearFeatureMaterialResolver.*,RoadPaintBrush.*,RoadModifiedTerrainSurface.*,LinearFeatureControlPoint.hpp,LinearFeatureFrame.hpp,LinearFeatureHit.hpp,LinearFeatureProfilePoint.hpp,LinearFeatureSample.hpp}`; `src/geometry/sdf/primitives/{RoadSpline.hpp,RoadDistanceFunction.hpp}`; `src/world/hydrology/README.md`, `HydrologyField.hpp`, etc.; `src/world/vegetation/VegetationDensityField.*`, `src/world/trees/{TreeImpostor.*,TreeHandler.*,foliage/FoliageSystem.*}`, `src/world/scenes/BiomeForestBuilder.*`, `src/world/wildlife/*` (consumer check); `src/geometry/octree/{Octree.hpp,API.md,Octree.cpp,OctreeNode.hpp,OctreeRaymarchNode.hpp,raymarch/OctreeRaymarch*.hpp,residency/README.md,residency/ChunkResidencyConfig.hpp}`; `src/render/passes/octree/{README.md,OctreeRaymarchRenderer.hpp/.cpp}`; `src/render/scene/{README.md,SceneRenderer.hpp/.cpp,LoDMesh.hpp}`; `src/world/scenes/Scene.cpp`.

**Tests / scripts / tools:** `tests/{history_database_test.cpp,residential_architecture_test.cpp,religious_architecture_test.cpp,historical_gardens_test.cpp,historical_agriculture_test.cpp,civilization_lab_controller_test.cpp,linear_feature_test.cpp,README.md}`; `scripts/{test_history_database.sh,test_residential_architecture.sh,test_religious_architecture.sh,test_historical_gardens.sh,test_historical_agriculture.sh,test_civilization_lab_controller.sh,test_linear_features.sh,capture_civilization_labs.py,test_model_documents.sh}`; temporary read-only probes in `logs/historical-city-audit/probe_style_matrix.cpp`, `probe_agriculture.cpp` and logs in `logs/historical-city-audit/` (Git-ignored); archived runtime logs/manifests in `/home/hdlrocha/vulkan-engine/logs/civilization-labs-validation/` (outside worktree/Git, read-only inspection).

## Appendix B — Audit artifacts location

- CPU suites log: `logs/historical-city-audit/cpu-tests.log` (Git-ignored)
- Linear feature runner failure log: `logs/historical-city-audit/linear_feature_test.log` (Git-ignored)
- Style matrix probe output: `logs/historical-city-audit/style_matrix_probe.log` (Git-ignored)
- Agriculture/garden probe output: `logs/historical-city-audit/agriculture_probe.log` (Git-ignored)
- Archived runtime manifests/captures referenced (not authored by this audit): `/home/hdlrocha/vulkan-engine/logs/civilization-labs-validation/`

**Audit conclusion:** Audit complete. No Task 02 implementation has been started. The recommended first implementation task is **A1 — Shared building program/typology contract and material/shape normalization**.
