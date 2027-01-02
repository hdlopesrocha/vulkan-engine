# Reusable Architectural Components and Geometry System Implementation (TASK A3)

**Date:** 2 January 2027  
**Author:** Henrique Lopes Rocha  
**Repository:** `hdlopesrocha/vulkan-engine`  
**Baseline commit:** `7f36830a` (`docs: record final placement benchmark rerun values`; TASK A1/A2 complete)  
**Worktree used:** `/tmp/opencode/historical-cities-task04`  
**Scope:** TASK A3 implementation only. No city/settlement/district/block/plot
layout, roads, infrastructure, new typology generators, streaming/paging,
second geometry evaluator/octree/memory accountant or renderer/shader redesign.
A4 was not started.

## 1. Initial repository and component audit

The current source at `7f36830a` was inspected before design (not assumed from
reports): `ArchitecturalComponents.{hpp,cpp}`, `ReligiousComponents.{hpp,cpp}`,
`ArchitecturalPrimitive`, `ArchitecturalPlan`, `ArchitecturalMaterialRole`,
`ArchitecturalStyleProfile`/`ArchitecturalStyleCatalog`,
`ReligiousArchitectureProfile`/`ReligiousStyleCatalog`,
`ResidentialBuildingGenerator`, `ReligiousBuildingGenerator`,
`ArchitecturalValidator`, `ReligiousArchitectureValidator`,
`ResidentialOpening`, `GardenGenerator`, `AgricultureGenerator`,
`ArchitectureLabScene`, `ReligiousLabScene`, component/generator tests,
`.vkmodel`/`ModelDocument` and A1/A2 contracts. Key findings:

| Area | Baseline state | A3 action |
|---|---|---|
| `ArchitecturalComponents` | Low-level `addBox/addPrism/addPyramid/addCylinder` (silently clamp invalid sizes) + generator-specific helpers; labels often generic (`stone-step`, `column`, `capital`, `stone-trim`); placements hardcoded in generator `.cpp`; no diagnostics/emission result. | Extended into the parameterized component contract with typed parameter structs, `Emission` result, diagnostics, stable hierarchical labels and shared family implementations. Legacy helpers retained and delegated where geometry is common. |
| `ReligiousComponents` | Local `box()` wrapper; portal/window/rose/buttress/tower/dome/altar/cloister/ranges mostly raw boxes with duplicated constant offsets; no stable bay identity; callers duplicated wall/roof/floor geometry in `ReligiousBuildingGenerator`. | Consolidated common geometry onto `ArchitecturalComponents`; retained religious-specific compositions as thin wrappers; added stable tower/bay/window/portal labels and shared opening/arcade/roof/wall/column/ornament emission. |
| Walls/foundations/floors | Duplicated in `ResidentialBuildingGenerator` (foundation slab/plinth/floor loop/manual wall boxes) and `ReligiousBuildingGenerator` (foundation/plinth/floor/nave/aisle/apse/transept/sacristy/crypt walls), `ReligiousComponents::addMonasticRange`, `addCloister`. | Single `addFoundation`/`addFloorSlab`/`addWall`/`addWallCorner`/`addWallIntersection`/`addWallEnd` implementation; generators and components consume them. |
| Openings | `openingCutSize`/`cutOpening`/`addOpeningDetails` handled only rectangular flats; duplicated door/window boxes; shuttered window label/details basic; no arched wall cut; no double-door/frame/reveal composition reuse; religious portal was independent raw boxes with no opening record. | Shared `addOpeningCut` (rectangular or arched head cut), `addOpeningDetailsEx` (deep reveals, jambs/lintels/sills, double/single timber leaves/battens, glazed frames/mullions/transoms, shutters/lattice, arched ring, threshold, optional balcony transition) and `addOpeningAssembly`; religious portal/window/monastic openings reuse it and add opening records where appropriate. |
| Arches/portals/arcades | Scattered boxes: pointed window heads in `ReligiousComponents`, horseshoe boxes in generator, portal as flat jamb/lintel boxes, arcade piers/arches as repeated boxes (no shared bay contract). | Shared `addArch` (semicircular/pointed/segmental/horseshoe/flat with cuts, voussoirs, imposts, keystone, archivolt), `addPortal` composite and `addArcade` repeated bays with stable bay labels; religious portal wrapper and nave/ambulatory/cloister/mosque grids consume them. |
| Columns/piers | `addColumnRow` emitted a bare cylinder plus two rectangular boxes; religious buttresses were plain boxes; no base/shaft/capital order geometry; no floor support validation. | `addColumn`/`addPilaster`/`addPier`/order-specific `addColumnRow` with base/plinth/moulding, shaft (round/square, rings/colonnette/bands) and order-specific capitals/abacus; buttresses/porches/ambulatory/mosque/retable columns reuse it. |
| Roofs | `addRoof` gable/hip/flat/thatch plus separate hand-built courtyard wing prisms, religious nave/transept/apse prisms, flat slabs; cross-gable only for width>8; no ridge/verge/transition details. | `addRoofAssembly` unified Gable/SteepThatch/Hip/FlatTerrace/CrossGable with exact wall-top support, eave fascia, ridge cap, gable verge boards, flat parapet/copings and cross-gable transition; residential/religious/outbuilding/courtyard/apartment/apse/transept/monastery roofs use it. |
| Stairs | `addInteriorStair`/`addExternalStoneStair` each accumulated step boxes with generic labels; exterior parapet separate; no shared landing/railing contract. | `addStair` with individual indexed steps, top landing, optional sloped handrails/posts; legacy functions delegate and external stair keeps stone parapet; validator checks step/landing continuity. |
| Facade/decor | No reusable facade composition; decoration scattered per generator; string courses/azulejo panels absent as facade system; ornament density mostly unused in residential. | `addFacadeComposition` (pilasters, opening-aware split string courses, frieze, layered cornice, azulejo panels, optional quoins/upper material skin) and `addOrnament` family (cornice/moulding/string course/frieze/stone band/azulejo panel/finial/roof edge/portal ornament) with density-scaled bounded motifs. |
| Style | Style/region geometry hardcoded in generator branches; profiles had no explicit shared arch/column/cornice component contract. | `ArchitecturalComponentStyle` single value populated by the existing `ArchitecturalStyleCatalog`/`ReligiousStyleCatalog` into existing profiles; no second style database; components consume only style fields needed. |
| Validation | Openings checked only that a cut label existed; roof/coverage existed; no cut-width/height/through-wall, column continuity/support, stair continuity or portal coherence checks. | Added geometric relationship checks to both validators (metadata, opening cut coverage/through-wall, column base/shaft/capital support, stair steps/landing, religious portal cut/jambs/head/door); existing historical/regional checks unchanged. |

## 2. Components reused and preserved

- Existing public generator/direct APIs and legacy helpers remain source
  compatible: `ArchitecturalComponents::addBox/addPrism/addPyramid/addCylinder`,
  `openingCutSize`, `cutOpening`, `addOpeningDetails`, `addRoof`, `addChimney`,
  `addExternalStoneStair`, `addBalcony`, `addVeranda`, `addHearth`,
  `addInteriorStair`, `addColumnRow`, `addEspigueiro`, `addOutbuildingWing`,
  `addEira`, `addCistern`, `addAzulejoBench`, `addFountainBasin`,
  `addHalfTimbering`; all `ReligiousComponents` functions (new optional
  `id`/label parameters have defaults).
- Existing domain/regional components preserved (not flattened into generic
  boxes): distinct Alentejo/Algarve/Madeira/simple chimneys, half-timbering,
  espigueiro, eira, cistern, azulejo bench, fountain basin, outbuilding wing,
  religious rose window, stained/clerestory windows, buttresses/flying
  buttresses, towers/bell gable/minaret, dome, vault ribs, altar/retable,
  choir stalls, pulpit, pews, cloister/garth and monastic ranges, mosque
  sahn/mihrab/minbar/synagogue bimah/gallery/ark, plus unique residential
  Portuguese regional/plan-form identities.
- Existing materials, `ArchitecturalPrimitive` shapes (no new primitive type),
  `ArchitecturalPlan` JSON/fields, `.vkmodel` v1 schema, `ModelDocument`,
  A1 `BuildingRequest`/registry/resolver and A2 placement/batch/multi-root
  contracts are unchanged; no second geometry pipeline/interpreter exists.

## 3. Duplicated geometry consolidated

- Residential and religious foundation/plinth/floor slabs and wall loops now
  call `addFoundation`/`addFloorSlab`/`addWall`; religious aisle/apse/transept/
  sacristy/monastery/cloister walls and residential/courtyard/outbuilding walls
  share the same implementation.
- `ReligiousComponents` local `box()` wrapper removed; portal/arch/window/
  arcade/column/roof/ornament geometry routed through shared components.
- Duplicated opening detail boxes (doors/windows/portal/stained windows/
  monastic doors/windows) unified in `addOpeningCut`/`addOpeningDetailsEx`;
  religious portal now emits an actual opening record and shared cut/ring/
  jambs/leaves/steps/ornament.
- Courtyard wing roofs, religious nave/transept/apse roofs, outbuilding/
  sacristy/monastic roofs all use the shared `addRoofAssembly` (same wall-top
  support, eaves, ridge/verge/transition rules).
- Columns/arcades/buttresses/porch/ambulatory/cloister/mosque columns use the
  shared column/arcade/arch components; arcade bay/column metadata is stable
  instead of repeated generic labels (`arcade/east/bay-03/column/shaft` style).
- Heater/stair/bench/fountain helpers retained as domain-specific wrappers but
  now emit stable hierarchical labels and shared primitive sanitisation.

## 4. New components and exact files

| File | Content |
|---|---|
| `src/world/civilizations/ArchitecturalComponentStyle.hpp` | New single style contract (`ArchKind`, `ColumnOrder`, `CorniceStyle`, flags/density, inline name helpers). |
| `src/world/civilizations/ArchitecturalComponentSystem.cpp` | New ~components implementation: `addComponentWarning`, `archFits`, `addFoundation`, `addFloorSlab`, `addThreshold`, `addWall`, `addWallCorner`, `addWallIntersection`, `addWallEnd`, `addOpeningCut`, `addOpeningDetailsEx`, `addOpeningAssembly`, `addArch`, `addArcade`, `addPortal`, `addColumn`, `addPilaster`, `addPier`, `addRoofAssembly`, `addStair`, `addFacadeComposition`, `addOrnament` and named ornament wrappers. |
| `src/world/civilizations/ArchitecturalComponents.hpp` | Extended public API with nested parameter structs (`FoundationParams`, `FloorParams`, `ThresholdParams`, `WallParams`, `WallCornerParams`, `OpeningParams`, `ArchParams`, `ArcadeParams`, `PortalParams`, `ColumnParams`, `RoofParams`, `StairParams`, `FacadeParams`, `OrnamentParams`), `Emission`, `archFits`, all new methods; legacy signatures preserved. |
| `src/world/civilizations/ArchitecturalComponents.cpp` | Legacy helpers now delegate for openings/roof/stairs/columns/outbuilding; domain helpers kept with stable labels; `addBox` etc. unchanged primitive append sanitisation. |
| `src/world/civilizations/ArchitecturalStyleProfile.hpp` | Added `ArchitecturalComponentStyle componentStyle` field. |
| `src/world/civilizations/ReligiousArchitectureProfile.hpp` | Added `ArchitecturalComponentStyle componentStyle` field. |
| `src/world/civilizations/ArchitecturalStyleCatalog.cpp` | Populates the single component style from existing style/region/typology/features (Roman/Romanesque/Gothic/Manueline/Renaissance/Baroque/Islamic/medieval/modern/Portuguese regional). |
| `src/world/civilizations/ReligiousStyleCatalog.cpp` | Populates component style from existing religious style/profile flags (Romanesque/Gothic/Manueline/Baroque/Renaissance/Byzantine/Mudéjar/Islamic/synagogue). |
| `src/world/civilizations/ResidentialBuildingGenerator.cpp` | Foundation/walls/quoins/floors/openings/roof/stairs/columns/facade/ornament integrated; courtyard wing roofs/columns/floors updated; porch floor and column labels; external stair door alignment updated; typology/seed/room/opening/validation/API behavior preserved. |
| `src/world/civilizations/ReligiousBuildingGenerator.cpp` | Foundation/walls/roofs/openings/arcades/arcade bays/ambulatory/mosque hypostyle/sahn/synagogue gallery/sacristy/crypt integrated with shared kit; religious-specific structure preserved. |
| `src/world/civilizations/ReligiousComponents.cpp` | Refactored to shared components; omitted local duplicate `box()` helper; stable ids/labels and opening records for portal/windows/monastic ranges; cloister uses shared floor/wall/arcade/roof/fountain. |
| `src/world/civilizations/ArchitecturalValidator.cpp` | Added metadata, opening cut coverage + through-wall host-wall check, column continuity/support, stair elevation/landing checks. |
| `src/world/civilizations/ReligiousArchitectureValidator.cpp` | Added metadata, opening cut coverage/through-wall, column continuity/support, portal coherence checks. |
| `tests/architectural_components_test.cpp` | New 711-check contract/integration/measurement suite (all families, invalid params, determinism, 20 representative scenarios, style identities, geometry mutation validation, A1/A2 compatibility, garden/agriculture compatibility, measured stamps). |
| `scripts/test_architectural_components.sh` | New CPU suite runner (reuses full A1/A2/ModelDocument/Octree sources; logs under `logs/historical-city-task04/tests/`). |
| `scripts/capture_architectural_components.py` | New Maximum-quality runtime capture harness (complete buildings + detail camera views + baseline comparisons + manifest). |
| `tests/fixtures/historical_city_baseline_v2.json` | Regenerated 68-case A3 generator/lab baseline (v1 preserved for A1 history). |
| `tests/building_program_test.cpp` | Baseline fixture path switched to v2 (fixture contract/test logic otherwise unchanged). |
| `tests/fixtures/historical_city_baseline_v1.json` | Unmodified A1 historical fixture. |
| `docs/specs/historical-architectural-component-system.md` | New specification (contract, conventions, families, metadata, style, validation, serialization/determinism, performance, future consumption). |
| `docs/reports/historical_architectural_component_system_implementation.md` | This report. |
| `src/world/civilizations/README.md`, `API.md`, `tests/README.md`, `docs/README.md`, `docs/reports/README.md`, `docs/specs/procedural-european-residential-architecture.md`, `docs/specs/procedural-religious-architecture.md`, handbook chapters 18/24 | Updated docs/indexes/signatures/tests. |

## 5. Component families implemented

- **4.1 Foundations/floors/thresholds:** stepped/single footing, plinth courses,
  inner floor slab respecting wall thickness, floor slab helper, threshold with
  nosing.
- **4.2 Walls/structural:** straight wall with base/cap courses, two-sided
  pilasters (order metadata), interlocking corner quoins, junction pier, end
  pier; along X/Z support.
- **4.3 Openings/doors/windows:** rectangular and arched cut generation; deep
  reveal linings; stone jambs/lintels/sills; single/double timber doors with
  battens/astragal; glazed frames, mullions/transoms; shutters and lattice;
  threshold; optional balcony-door transition; opening record ↔ cut label
  invariant preserved; refused/invalid openings emit diagnostics.
- **4.4 Arches/portals/arcades:** flat/semicircular/pointed/segmental/horseshoe
  arch cuts (rectangular + cylinder/ellipsoid head), voussoir rings,
  imposts/keystones/archivolts, portal composite (cut, ring, jambs, lintel/
  tympanum, double leaves, descending steps, portal ornament row, opening
  record), repeated arcade bays with columns/arches/entablature.
- **4.5 Columns/piers/supports:** round/square columns in 12 orders with
  distinct base/shaft/capital/abacus details, engaged pilasters, masonry
  piers, column rows; continuous vertical stack.
- **4.6 Roof assemblies:** gable/steep thatch/hip/flat terrace+parapet/cross
  gable with eave fascia, ridge cap, gable verge boards, terrace paving/copings
  and cross-gable transition overlapping; exact wall-top support; roof material
  roles retained.
- **4.7 Stairs/landings/railings:** individual steps from max riser or explicit
  step count; horizontal run/tread; top landing matching top elevation;
  optional sloped handrails + posts; external stone stair parapet preserved.
- **4.8 Facade composition:** optional wall, upper material transition,
  pilasters, opening-aware string course segments, frieze, cornice, azulejo
  panels skipped over openings, quoin strips.
- **4.9 Ornament:** cornice/moulding profile layers, dentils, string courses,
  frieze relief motifs, stone bands, azulejo panel field/border/tiles, finials,
  roof-edge crockets, portal pinnacle rows; motif counts scale with density
  and are bounded.

## 6. Generator integration

### 6.1 Residential (`ResidentialBuildingGenerator`)

- `Emitter::shell` now emits `addFoundation` (footing/plinth/floor), upper
  floor slabs, per-storey `addWall` with base course and shared roles, and
  ground-storey `addWallCorner` quoins when the style/region calls for them.
- Opening creation marks arched openings only when `archFits` verifies a valid
  arch head; `cutAndDetailOpenings` emits shared cuts/details and then
  `addFacadeComposition` for the four elevations (skipped for half-timbered and
  Madeira thatch; opening-aware string courses/azulejo panels; pilasters for
  classical/Roman/Islamic/Renaissance forms; cornice/frieze by style).
- Roofs (including courtyard wings) use `addRoofAssembly`; stairs delegate to
  `addStair`; courtyard columns use `addColumnRow` with the profile column
  order; Renaissance porch uses order columns and a porch floor slab; outbuilding
  wing uses shared foundation/walls/roof/door.
- Preserved: typology/style/region/period resolution, deterministic
  `ArchitecturalVariation` dimension streams, room/opening records/IDs,
  validation, `ArchitecturalPlan` JSON/`.vkmodel`, A1/A2 APIs, lab recipe
  compatibility.

### 6.2 Religious (`ReligiousBuildingGenerator`/`ReligiousComponents`)

- Main foundation/floor, west facade, nave/aisle/chancel/transept/apse/
  sacristy/crypt walls use shared wall/foundation components; main nave/
  transept/apse/sacristy roofs use `addRoofAssembly`.
- Portal, stained/clerestory/transept windows, monastic doors/windows, belfry
  arches and bell-gable arch use shared opening/arch/portal components with
  stable labels/opening records; buttresses/towers/arcades/columns/altar
  pilasters/azulejo panels/organ ornament/choir/pulpit/pews/cloister/monastic
  ranges consume shared components.
- Nave arcade bays use `addArcade` (column order/arch kind from profile); mosque
  hypostyle columns/arcade rows use shared columns + horseshoe arches; sahn
  floor/walls use shared components; synagogue bimah/gallery use shared floor
  slabs; cloister arcades/roofs/fountain use shared components.
- Preserved: nave/aisles/transept/apse/ambulatory/choir/crypt/towers/bell gable/
  minaret/dome/vaults/ribs/buttresses/altars/retables/choir stalls/pulpit/pews/
  cloister/monastic range/mosque/synagogue features, rooms and openings,
  validation, lab/direct APIs.

### 6.3 Garden / agriculture

- `GardenGenerator` and `AgricultureGenerator` continue to use the preserved
  legacy component APIs (`addBox`, `addColumnRow`/fountain/espigueiro/eira/etc.)
  and all existing tests pass. `quinta` remains an agricultural landscape in
  the A1 registry/adapter, not a standalone building or new generator.

## 7. Test results

### 7.1 Dedicated A3 suite

`scripts/test_architectural_components.sh` compiles/runs
`tests/architectural_components_test.cpp` (Vulkan-free; logs under
`logs/historical-city-task04/tests/`):

- **711 checks, 0 failures** (compilation emits only the pre-existing
  `RasterHeightFunction.cpp:28 isGeoTiff defined but not used` warning; no
  warning in task files).
- Covers all component families, valid and invalid parameters (zero/negative/
  non-finite dims, bad wall thickness, invalid arch height, diagonal/zero-bay
  arcade, invalid roof pitch/overhang/parapet, vertical/zero stair direction,
  facade interior side/transition/bays, ornament length/density/finial,
  opening dimension errors), deterministic component-composed JSON/.vkmodel
  round-trip, 20 representative scenarios with recorded request/resolved ids/
  family groups/primitive counts/bounds/content hash/validation/.vkmodel
  validation, style distinctness, mutated-plan relationship failures
  (`opening-without-cut`, `opening-cut-mismatch`,
  `opening-cut-not-through-wall`, missing roof, `column-base-gap`,
  `stair-nonmonotonic`/`stair-discontinuity`, `missing-primitive-metadata`,
  `portal-jambs-missing`), A1 resolver/A2 placement compatibility and
  garden/agriculture compatibility.

### 7.2 Representative scenario snapshot (measured `[M]`)

Generated through the real generators and validated; all 20 scenarios valid
with zero validation errors and ModelDocument validation clean. Full JSON
with exact request/resolved context, family list, primitive group counts and
content hashes:
`logs/historical-city-task04/measurements/architectural_components_measurements.json`
(also copied to `logs/historical-city-task04/tests/architectural_component_scenarios.json`).
Plan warnings in some scenarios are pre-existing historical material-availability
warnings (`marble`/`azulejo` outside selected historical period); there are
zero `component-warning:` entries.

| Scenario | Primitives | Add | Cut | Openings | Rooms | Model bytes | Plan content hash | Gen ms |
|---|---:|---:|---:|---:|---:|---:|---|---:|
| res-minho-granite-sobrado | 343 | 326 | 17 | 14 | 4 | 171,657 | `4c0bbfb76ac7fb19` | 0.42 |
| res-beira-whitewashed-house | 331 | 314 | 17 | 14 | 4 | 165,716 | `12d576d54444b88c` | 0.46 |
| res-tras-os-montes-granite-slate | 346 | 328 | 18 | 14 | 5 | 173,320 | `33bb130cb843ea29` | 0.42 |
| res-medieval-half-timbered | 268 | 252 | 16 | 13 | 4 | 134,853 | `dc2cce6f15368fd4` | 0.39 |
| res-alentejo-monte | 197 | 187 | 10 | 7 | 3 | 100,797 | `b27daa81ac2c7987` | 0.41 |
| res-algarve-casa | 197 | 188 | 9 | 7 | 2 | 99,821 | `74d195fda88a6916` | 0.32 |
| res-roman-domus | 302 | 292 | 10 | 4 | 5 | 153,838 | `1020dcce03341786` | 1.03 |
| res-renaissance-manor | 564 | 533 | 31 | 15 | 6 | 288,399 | `326816daa838383c` | 1.56 |
| res-islamic-courtyard | 370 | 360 | 10 | 4 | 5 | 191,013 | `9f53867c3777be66` | 1.26 |
| res-madeira-palheiro | 118 | 110 | 8 | 6 | 3 | 61,272 | `dc6a5dcb20c95ea8` | 0.36 |
| rel-romanesque-chapel | 184 | 175 | 9 | 3 | 2 | 99,279 | `0658bef19372bcc6` | 0.46 |
| rel-romanesque-parish | 647 | 615 | 32 | 12 | 9 | 344,522 | `15276768949ff6f8` | 1.66 |
| rel-portuguese-gothic-church | 1134 | 1078 | 56 | 24 | 9 | 616,279 | `286af1faa831d8a8` | 3.14 |
| rel-gothic-cathedral | 1742 | 1654 | 88 | 36 | 11 | 946,454 | `f1954d915231eaa9` | 4.75 |
| rel-manueline-monastery | 2119 | 2040 | 79 | 37 | 16 | 1,144,046 | `74a375b1f147d0f2` | 11.36 |
| rel-baroque-church | 932 | 881 | 51 | 18 | 8 | 492,914 | `94174423b4d99eed` | 2.27 |
| rel-italian-renaissance-basilica | 1093 | 1038 | 55 | 28 | 8 | 580,101 | `876549b0119ab727` | 2.17 |
| rel-mudejar-church | 750 | 707 | 43 | 18 | 7 | 406,815 | `a85e165394069e42` | 1.41 |
| rel-islamic-mosque | 1299 | 1240 | 59 | 25 | 6 | 715,517 | `fa7854ff16bd6159` | 4.32 |
| rel-mudejar-synagogue | 329 | 315 | 14 | 7 | 5 | 180,372 | `9e4c0129520620d0` | 0.60 |

Measurements were taken after the final primitive-budget trim (automatic arch
voussoir cap 13, single ring on non-door windows, region-restricted
vernacular azulejo panels, bounded dentil/frieze motifs); the scenario JSON is
the authoritative fresh record. Zero `component-warning:` entries; historical
material-availability warnings remain in some plans as pre-existing DB
behaviour.

### 7.3 Existing regression suites (`[M]`)

Final command results are recorded here after the final locked rerun; logs are
under `logs/historical-city-task04/tests/`:

| Command | Result |
|---|---|
| `scripts/test_building_program.sh` | 3,063 checks, 0 failures (v2 baseline fixture) |
| `scripts/test_residential_architecture.sh` | 96 checks, 0 failures |
| `scripts/test_religious_architecture.sh` | 118 checks, 0 failures |
| `scripts/test_historical_gardens.sh` | 162 checks, 0 failures |
| `scripts/test_historical_agriculture.sh` | 276 checks, 0 failures |
| `scripts/test_model_documents.sh` | 141/142 pass; **1 pre-existing** football-stadium "painted SDF turf" asset assertion failure preserved honestly (runner source list unchanged) |
| `scripts/test_civilization_lab_controller.sh` | 252 checks, 0 failures |
| `scripts/test_scene_documents.sh` | 436 checks, 0 failures |
| `scripts/test_building_placement.sh` | 578 checks, 0 failures |
| `scripts/test_octree_paint.sh` | 18 checks, 0 failures |
| `scripts/test_octree_payload_pool.sh` | 12 checks, 0 failures |
| `scripts/test_history_database.sh` | 150 checks, 0 failures |
| `scripts/test_virtual_sdf_octree.sh` | exit 1 at pre-existing SPIR-V size guard (`flat=612580` vs 600000, `proc=740088` vs 740000); shaders/source untouched by A3 and `git diff shaders` empty; not caused by A3 but recorded honestly |
| `make -j8 debug` | exit 0, zero warning lines in final `logs/build.log` (`logs/historical-city-task04/tests/build-final.log`) |
| `make docs` | exit 0, handbook built to `logs/handbook/main.pdf` (`logs/historical-city-task04/tests/docs-build.log`) |

All CPU commands above were run under
`flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock` in one final batch
(`logs/historical-city-task04/tests/all-suites.log` plus per-suite logs).
`test_building_program` passes against the regenerated 68-case v2 baseline;
`test_virtual_sdf_octree` stops at its pre-existing shader-size guard (no
shader files changed and no A3 shader spec changes were needed).

## 8. Before/after geometry and primitive comparison

Same-request fixture comparison (`historical_city_baseline_v1.json` A1 baseline
vs regenerated `historical_city_baseline_v2.json` A3; identical configs/seeds;
rooms/openings mostly preserved while geometry gains shared component detail):

| Fixture case | Primitive count v1 → v2 | Rooms | Openings |
|---|---:|---:|---:|
| `res-minho-casa-de-sobrado` | 185 → 344 | 4 → 4 | 14 → 14 |
| `res-tras-casa-de-sobrado` | 192 → 342 | 5 → 5 | 14 → 14 |
| `res-alentejo-monte` | 73 → 180 | 3 → 3 | 7 → 7 |
| `res-algarve-casa-algarvia` | 92 → 210 | 2 → 2 | 7 → 7 |
| `res-madeira-palheiro` | 66 → 119 | 3 → 3 | 6 → 6 |
| `res-roman-domus` | 84 → 302 | 5 → 5 | 4 → 4 |
| `res-medieval-house` | 154 → 271 | 4 → 4 | 13 → 13 |
| `res-renaissance-manor` | 165 → 568 | 6 → 6 | 15 → 15 |
| `rel-romanesque-parish` | 178 → 643 | 9 → 9 | 10 → 12 |
| `rel-gothic-parish` | 315 → 1142 | 9 → 9 | 22 → 24 |
| `rel-manueline-monastery` | 471 → 2119 | 16 → 16 | 26 → 37 |
| `rel-baroque-parish` | 217 → 928 | 8 → 8 | 16 → 18 |
| `rel-french-gothic-cathedral` | 492 → 1742 | 11 → 11 | 34 → 36 |
| `rel-mudejar-parish` | 186 → 752 | 7 → 7 | 16 → 18 |
| `rel-romanesque-chapel` | 66 → 183 | 2 → 2 | 2 → 3 |
| `rel-mosque` | 256 → 1299 | 6 → 6 | 24 → 25 |
| `rel-synagogue` | 106 → 465 | 5 → 5 | 12 → 13 |

Openings count increases only where new opening records were made explicit for
coherent portal/monastic/sacred openings; existing rooms/openings/IDs are
otherwise preserved. Bounds remain comparable (extra eaves/verges/quoins/
stairs expand bounds by modest eave/projection amounts; Roman domus bounds
expand ~0.1 m due new column/roof details). The large primitive increase is
the expected cost of replacing plain boxes with real reveals, frames, arch
rings, columns and ornament; arch/frieze/dentil budgets were trimmed to keep
the kit practical (see §9). All 68 fixture cases are regenerated in v2 and
pass the exact-count/bounds/groups/materials/hash fixture contract.

## 9. Performance and memory measurements

Reusing existing estimators and the real octree (no second accounting):

- **A2 preflight root cost** (conservative full-octree upper bound from
  `BuildingBatchStamper::preflight`, `Octree::estimatedBytesPerNode`, min
  document tile): recorded for all 20 scenarios in the measurement JSON. Minho
  house: root length 15.50 m, 343 operations, min tile 0.22 m (detailLevel 1
  clamps), conservative upper bound 19,173,961 nodes; Romanesque chapel root
  14.80 m, 184 ops, same conservative 19,173,961 nodes; large buildings
  (Gothic cathedral root 63.90 m / 1,742 ops, Manueline monastery root 54.15 m
  / 2,119 ops) show the expected conservative upper bound of 1,227,133,513
  nodes — demonstrating why actual adaptive octree counts are measured after
  stamping rather than treated as predictions.
- **Actual A2 stamping** (`BuildingBatchStamper::stamp` into a real
  `Octree`, `Octree::memoryStats()`; measured `[M]`):

| Model | Stamp ms (single item) | Configured root m | Actual octree root m | Live nodes | Reserved bytes | Used bytes | Payload shared saved | Peak RSS KiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `res-minho-granite-sobrado` (343 ops) | 1,029.9 | 15.50 | 62.00 | 184,673 | 8,224,768 | 8,177,376 | 93,662,784 | 48,404 |
| `rel-romanesque-chapel` (184 ops) | 304.7 | 14.80 | 59.21 | 57,489 | 3,440,640 | 3,371,488 | 26,498,752 | 47,332 |

- Actual adaptive node counts are ~184.7k/57.5k for small residential/chapel
  models, well below the conservative preflight upper bounds; note the existing
  `Octree::apply` conservative shape-containment root expansion observed in A2
  also applies here (configured ~15 m root auto-expands to ~60 m), so actual
  nodes remain modest for these models. Large cathedral/monastery/mosque
  models were not manually allocated/stamped in this CPU suite to avoid
  multi-million-node test allocations; their exact requires are pathologically
  disclosed by the preflight upper bounds above, and runtime capture logs
  record the actual renderer/octree stats where loaded.
- **Component primitive counts** (measured via `Emission` in the dedicated
  suite): foundation 5 (stepped + 2 plinth courses + slab), wall with base/cap
  and 2 pilasters 15, wall corner 6 (3 courses), arch semicircular 24 with
  archivolt / pointed 16 / segmental 19 / horseshoe 26 / along-z 15, arcade
  2 bays 49, portal 32, column base/shaft/capital 3–13 depending on order
  (TimberFrame 3, Doric 5, Ionic 7, Corinthian/Composite 10, Baroque 12,
  Manueline 13), roof gable 7, hip 3, flat terrace 10, cross-gable 9, stair
  23 with landing + railings, facade composition 81, opening door 22/window
  36, ornament mixed set 10. Exact component counts are in the JSON
  `componentPrimitiveCounts`.
- Generation wall times on the task host are 0.3–10.9 ms per building (CPU
  only; host-dependent); model JSON sizes 61 KB–1.16 MB across representative
  scenarios. Existing tile/simplifier/detail-level clamps are unchanged; no
  hidden tile-size/simplifier changes were introduced.

## 10. Maximum runtime captures and validation

Captures use the production debug `bin/app` (or archived pre-A3 baseline app
for before captures) under
`flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock`, Maximum graphics quality
(`VULKAN_GRAPHICS_QUALITY=maximum`), 1280x720, real RADV hardware, through the
existing Civilization Lab scene builder and the documented RADV Maximum
compatibility environment (`VULKAN_DISABLE_PROCEDURAL_SHADING=1
VULKAN_DISPLACEMENT=0`; Maximum shadows/reflections/refractions/GI/clouds/baked
procedural layers remain enabled). Harness:
`scripts/capture_architectural_components.py`; output under
`logs/historical-city-task04/runtime/` (baseline under
`logs/historical-city-task04/runtime/baseline/`).

Commands (both under the shared lock):
`python3 scripts/capture_architectural_components.py --app
logs/historical-city-task04/runtime/baseline/app-baseline --out
logs/historical-city-task04/runtime/baseline --views all --timeout 600`
(pre-A3 archived app; SHA-256 prefix `22ea32b70340`) and
`python3 scripts/capture_architectural_components.py --app bin/app --out
logs/historical-city-task04/runtime --views all --baseline-dir
logs/historical-city-task04/runtime/baseline --timeout 900` (post-A3 debug app;
SHA-256 prefix `f0db42717da6`). Host GPU: AMD Radeon Graphics (RADV
REMBRANDT), Mesa 25.2.8-0ubuntu0.24.04.5, Vulkan 1.4.318.

Final results `[M]`: **baseline 8/8 scenarios PASS, after 8/8 PASS**, all with
`validationClean=true`, `loadOk=true`, `labGenerationLines` present, 1280x720
PNG output, zero Vulkan validation errors and zero validation warnings in all
40 baseline and 40 after scenario logs. `runtime/manifest.json` records the
after run (`comparisons`: 40 baseline-vs-after side-by-side PNGs with mean
absolute RGB diff range 0.733–43.488); `runtime/baseline/manifest.json` records
the before run. Captures (all genuine `/render` frames from the production
agent server; no artificial screenshots/separate renderer):

| Scenario (4 residential, 4 religious) | Views captured | After load s | Baseline load s | After raymarch nodes | Baseline raymarch nodes |
|---|---|---:|---:|---:|---:|
| `architecture/minho-granite-sobrado` (residential) | complete, facade-close, doors-windows, roof-eaves, stair-external | 25.4 | 21.0 | 296,422 | 292,326 |
| `architecture/beira-whitewashed-house` (residential) | complete, facade-close, doors-windows, roof-eaves, shutters-window | 28.5 | 27.0 | 284,365 | 281,614 |
| `architecture/alentejo-monte` (residential) | complete, facade-close, doors-windows, roof-eaves, chimney-roof | 22.3 | 19.2 | 185,711 | 187,733 |
| `architecture/roman-domus` (residential) | complete, facade-close, doors-windows, roof-eaves, courtyard-columns | 33.0 | 24.6 | 279,365 | 330,465 |
| `religious/romanesque-parish` (religious) | complete, facade-close, doors-windows, roof-eaves, portal-arch | 32.8 | 22.8 | 211,694 | 212,586 |
| `religious/gothic-cathedral` (religious) | complete, facade-close, doors-windows, roof-eaves, side-buttresses | 152.7 | 106.1 | 1,232,359 | 1,185,882 |
| `religious/manueline-monastery` (religious) | complete, facade-close, doors-windows, roof-eaves, cloister-arcade | 110.4 | 55.5 | 625,512 | 557,648 |
| `religious/islamic-mosque` (religious) | complete, facade-close, doors-windows, roof-eaves, horseshoe-arcade | 54.0 | 31.5 | 323,422 | 318,170 |

Captured PNG paths are under
`logs/historical-city-task04/runtime/captures/{architecture,religious}/`
(40 after + 40 baseline); logs under `runtime/logs/` and
`runtime/baseline/logs/`; before/after side-by-sides under
`runtime/comparisons/`; scenes under `runtime/scenes/` and
`runtime/baseline/scenes/`. Every image was checked non-uniform with
`stdRgb` mean > 2 and 1280x720 size. Per-view render times (post-load,
camera-query frames) were 2.1–5.9 s on the shared GPU; complete-lab scene load
times increased most for high-operation models (Gothic 106.1→152.7 s,
Manueline 55.5→110.4 s, Mosque 31.5→54.0 s) while adaptive raymarch node
counts increased only 0–12% (Gothic 1,185,882→1,232,359; mosque
318,170→323,422; Minho 292,326→296,422) because the existing tile/detail
budget absorbs the richer component geometry; all remain well under the
7,340,032-node / 32-root renderer table. Style differences are visible across
the complete captures and detail crops/comparisons (whitewash vs granite,
Alentejo chimney/azulejo/outbuilding, Algarve terrace not captured separately
but validated in CPU scenarios, Roman courtyard/columns, Romanesque portal vs
Gothic pointed arches/flying buttresses, Manueline ornament/azulejo/cloister,
Islamic horseshoe arcades/sahn).

## 11. Limitations

- Curved arches are SDF-composed approximations: walls are cut with cylinder/
  ellipsoid heads and arch rings are discrete radial voussoir boxes (no new
  continuous arc/torus profile primitive was added; that would require a
  renderer/SDF vocabulary change out of A3 scope). Pointed arches use
  two-centred voussoir arcs with an elliptical head cut; segmental uses a
  shallow circular arc + elliptical head; horseshoe uses a >180° circular arc
  and circle head. These are recognizable and geometrically valid, not exact
  radial-extrusion masonry.
- Ornament is SDF relief/motif geometry (layered boxes, dentils, rosettes,
  panels), not sculpted stone; azulejo panels use the existing Azulejo material
  role and pattern tiles rather than painted iconography.
- Component geometry raises primitive counts substantially versus the thin A1
  baseline (e.g. 185→344 Minho fixture case; 492→1,742 Gothic cathedral);
  automatic voussoir density was capped and windows limited to one ring, but
  very large religious/monastic models remain high-operation models requiring
  existing LOD/lab budgets and future building-specific LOD/impostor work. No
  tile-size/simplifier cheat was used to hide cost.
- The existing `Octree::apply` conservative shape-containment root expansion
  remains unchanged; configured model root lengths (~15 m) expand to ~60 m
  actual octree roots in stamped CPU measurements.
- Existing A1 material approximations remain (Glass opaque crystalline,
  Water wet-ground, Thatch dry grass, Marble/Cork/CorrugatedIron
  approximations); A3 did not change the material renderer.
- Historical validation warnings from the existing material availability
  database (e.g. marble/azulejo not available in some periods/regions) remain
  and are not component failures.
- Pre-existing `test_model_documents.sh` 1/142 football-stadium asset
  assertion failure remains untouched.
- `logs/historical-city-task04/` artifacts (measurements, logs, captures,
  manifests) are task evidence and remain outside Git as required; committed
  report/spec/docs plus tests/fixture v2 carry the reproducible contract.

## 12. Recommended next task

Complete the A-series with a bounded **A4 site/plot/street-front orchestration
contract** that consumes A1 building requests, A2 placement/multi-root stamping
and A3 components (terrain/slope/road frontage, plot subdivision, block/district
grouping, root budgets/LOD) — not another geometry kit. Before or alongside
city scale, consider an A3.1 building LOD/impostor/detail-tier pass for the
high-operation cathedral/monastery/mosque models so larger scenes stay inside
the renderer node/memory table. Do not start A4 in this task.
