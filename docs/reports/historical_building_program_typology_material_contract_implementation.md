# Shared Building Program, Typology Registry and Material/Shape Contract Implementation (TASK A1)

**Date:** 2 January 2027  
**Author:** Henrique Lopes Rocha  
**Repository:** `hdlopesrocha/vulkan-engine`  
**Baseline commit:** `d12720ba` (`cities: audit civilization and city generation architecture`)  
**Worktree used:** `/tmp/opencode/historical-cities-task02`  
**Scope:** TASK A1 implementation only. No new building families, city
generation, roads, infrastructure, placement, multi-root/chunked stamping or
global shader/material redesign. A2 was not started.

## 1. Repository state and baseline

Pre-existing task worktree state at `d12720ba` was clean (apart from
populated ignored `third_party/imgui` and `third_party/VulkanMemoryAllocator`
used by builds). The TASK 01 audit report was read completely and used as the
technical baseline.

### 1.1 Baseline CPU regression (before implementation)

Commands were run in the worktree as `bash scripts/<suite>.sh`, logs saved under
`logs/historical-city-task02/baseline/cpu-suites.log`:

| Suite | Exact result |
|---|---|
| `scripts/test_history_database.sh` | 150 checks, 0 failures |
| `scripts/test_residential_architecture.sh` | 96 checks, 0 failures |
| `scripts/test_religious_architecture.sh` | 118 checks, 0 failures |
| `scripts/test_historical_gardens.sh` | 162 checks, 0 failures |
| `scripts/test_historical_agriculture.sh` | 276 checks, 0 failures |
| `scripts/test_civilization_lab_controller.sh` | 252 checks, 0 failures |
| `scripts/test_model_documents.sh` | **Pre-existing link failure** at baseline: `src/core/memory/*.cpp` absent from script source list (`MemoryAccounting::recordUsedDelta`, `MemoryBudgetController::admit`, `MemoryReservation::*` undefined); compile warning `RasterHeightFunction.cpp:28 isGeoTiff defined but not used` (pre-existing). After repairing only the test-runner source list (not production source), the test runs but still has **1 pre-existing asset assertion failure** (`main stadium model leaves football markings to the SDF pitch...`: the `football-stadium.vkmodel` at `d12720ba` does not contain the expected literal `painted SDF turf`), i.e. **141/142 checks pass, 1 fails**. No source/asset was changed to make this green. |

Baseline fixtures for existing generator and built-in lab recipes were
created before implementation in `tests/fixtures/historical_city_baseline_v1.json`
(68 cases: 9 residential, 12 religious, 8 garden, 12 agriculture and 27
built-in lab recipe entries) with generator identity/typology, resolved
style/region/period/year, validation counts, primitive/room/opening counts,
material roles, primitive groups, bounds, config JSON and stable plan content
hashes. The probe is archived under
`logs/historical-city-task02/baseline/make_fixture.cpp`. All 68 plan hashes
were preserved unchanged after implementation (material base changes do not
alter `ArchitecturalPlan` role-based JSON/hashes).

## 2. Shared API architecture

All new code lives in `src/world/civilizations/` as Vulkan-free, one-public-
type-per-header components and reuses the existing `ArchitecturalPlan`/
`.vkmodel`/`ModelDocument` pipeline:

- `BuildingRequest` — common context fields plus optional existing generator
  configs and conversion helpers (`toResidentialConfig`,
  `toReligiousConfig`, `toAgriculturalConfig`) and JSON codec.
- `BuildingProgramDescriptor` / `BuildingProgram` — stable programme identity
  and callback; `builtinPrograms()` registers the adapters. Future families use
  `BuildingTypologyRegistry::registerProgram()` on a local registry; no global
  mutable state.
- `BuildingGenerationStatus` / `BuildingDiagnostic` /
  `BuildingGenerationResult` — distinguish Success, SuccessWithWarnings,
  UnsupportedTypology, UnsupportedStylePeriod, InvalidRequest,
  GeneratorValidationFailure and InternalError; carry requested/resolved
  context, seed, plan, validation report, warnings and structured diagnostics.
- `BuildingTypologyCapability` / `BuildingCapabilityState` /
  `BuildingTypologyRegistry` — data-driven over `HistoricalDatabase::typologies`,
  one explicit capability record per database typology, sorted deterministic
  binary-search lookup, `validate(db)` invariants, new-typology detection and
  program registration.
- `BuildingTypologyResolver` — request validation → registry lookup →
  historical style/region/period checks → programme dispatch → validation →
  diagnostics; no silent generic substitution.
- `ResidentialBuildingProgram` / `ReligiousBuildingProgram` /
  `AgriculturalLandscapeProgram` — compatibility adapters wrapping existing
  generators without changing their APIs or geometry.
- `BuildingSeedSubstream` — pure named substream derivation over
  `ArchitecturalVariation` / FNV-1a name hash.
- `ArchitecturalMaterialRecipe` / `ArchitecturalMaterialMapping` — explicit
  role recipe table and historical material mapping.
- `ArchitecturalPrimitive::RoundedBox` / `ModelDocument` — fixed `.vkmodel`
  shape contract.

## 3. Registry design and exact 72-typology coverage

`BuildingTypologyRegistry::fromDatabase(db)` copies typology identity, name,
category, compatible style IDs and availability regions from the database; the
static classification table stores only capability state, programme/generator
identity, dispatchability/standalone flags, explicit limitation text and
unsupported diagnostic. Every database typology receives exactly one record.
If a database adds a typology not present in the classification table, the
registry adds an explicit Unsupported record, reports it through
`unclassifiedTypologyIds()` and `validate()` fails; the resolver returns
UnsupportedTypology.

Final counts: **72 total = 20 Supported, 19 Partial, 33 Unsupported**.

### 3.1 Classification table (all 72)

Key: **S** = Supported, **P** = Partial, **U** = Unsupported; `res` =
`residential`, `rel` = `religious`, `agri` = `agricultural-landscape`.
Partial `agri` records marked `landscape-only` are non-dispatchable standalone
because the geometry only exists inside a complete agricultural landscape.

| Family / DB category | Typology | State | Programme / handling | Explicit limitation / diagnostic |
|---|---|---|---:|---|
| Residential | `house` | S | res | Generic detached house; style presets shared |
| Residential | `farmhouse` | S | res | Farm outbuildings/fields separate |
| Residential | `casa-de-sobrado` | S | res | Regional preset, simplified interior |
| Residential | `casa-alentejana` | S | res | Shares Alentejo wing with monte |
| Residential | `casa-algarvia` | S | res | Algarve açoteia preset, no urban plot |
| Residential | `palheiro` | S | res | A-frame thatch; agriculture also has palheiro building |
| Residential | `casa-acoriana` | S | res | Azores preset, simplified socas |
| Residential | `townhouse` | P | res | No row/party-wall/shopfront/street plot |
| Residential | `courtyard-house` | S | res | Dedicated courtyard plan; not in archived captures |
| Residential | `domus` | S | res | Atrium/peristyle approximation; no baths |
| Residential | `insula` | U | — | No multi-storey insula/tenement/shop programme |
| Residential | `villa` | P | res | House presets; no baths/library/peristyle complex |
| Residential | `villa-rustica` | P | res | Domus core; no pars rustica/torcularium/baths |
| Residential | `monte` | S | res | Alentejo house core; no full estate layout |
| Residential | `quinta` | P | agri | Complete agricultural landscape plan, not standalone quinta building |
| Residential | `palace` | P | res | Generic symmetric plan; no palace programme |
| Residential | `manor-house` | P | res | Generic house; no chapel/courtyard/estate |
| Residential | `country-house` | P | res | Generic house; no state rooms/park |
| Residential | `apartment-building` | P | res | Floors/stair only; no flats/lifts/shopfronts |
| Religious | `church` | S | rel | Style-driven approximation |
| Religious | `parish-church` | S | rel | Profile-driven parish church |
| Religious | `rural-chapel` | S | rel | Chapel plan, simplified interior |
| Religious | `cathedral` | S | rel | High node cost; no constructional detail |
| Religious | `monastery` | S | rel | Cloister/ranges; no estate/grange complex |
| Religious | `convent` | S | rel | Shares monastery plan; no distinct urban convent |
| Religious | `abbey` | S | rel | Shares monastery plan; no grange/mill/dovecote |
| Religious | `basilica` | S | rel | Large church profile; no atrium/narthex/martyrium |
| Religious | `mosque` | S | rel | Hypostyle/minaret/sahn; simplified ablution |
| Religious | `synagogue` | S | rel | Bimah/ark/gallery; limited decoration |
| Religious | `temple` | U | — | No classical temple programme |
| Religious | `sanctuary` | P | rel | Maps to pilgrimage-church core; no stair/terraces/hostel |
| Religious | `garden` | U | — | Landscape generator, not a building programme |
| Religious / garden | `fountain` | U | — | Landscape component only; no standalone programme |
| Other | `theatre` | U | — | Catalog-only |
| Other | `amphitheatre` | U | — | Catalog-only |
| Other | `forum` | U | — | Catalog-only |
| Other | `market` | U | — | Catalog-only |
| Other | `town-hall` | U | — | Catalog-only |
| Other | `castle` | U | — | Fixed Lisbon landmark asset only |
| Other | `fortification` | U | — | No procedural generator |
| Other | `alcazaba` | U | — | No procedural generator |
| Other | `tower` | U | — | Standalone tower unsupported; church towers inside religious plans |
| Other | `bridge` | U | — | Fixed landmark asset/linear paint only |
| Other | `aqueduct` | U | — | Fixed landmark asset only |
| Other | `road` | U | — | Separate linear-features terrain system |
| Other | `bath-house` | U | — | Catalog-only |
| Other | `hospital` | U | — | Catalog-only |
| Other | `school` | U | — | Catalog-only |
| Other | `library` | U | — | Catalog-only |
| Other | `museum` | U | — | Catalog-only |
| Other | `parliament` | U | — | Catalog-only |
| Other | `station` | U | — | Catalog-only |
| Other | `factory` | U | — | No factory generator; industrial house/style fallback not factory |
| Agriculture | `barn` | P | agri landscape-only | Simple farm hall inside landscape only |
| Agriculture | `stable` | P | agri landscape-only | Open-sided hall inside landscape only |
| Agriculture | `granary` | P | agri landscape-only | Raised granary inside landscape only |
| Agriculture | `espigueiro` | P | agri landscape-only | Dedicated component inside landscape only |
| Agriculture | `pombal` | P | agri landscape-only | Dedicated pombal tower inside landscape only |
| Agriculture | `dovecote` | P | agri landscape-only | Only pombal-type tower inside some landscapes |
| Agriculture | `lagar` | P | agri landscape-only | WineCellar/OlivePress simple hall inside landscape only |
| Agriculture | `adega` | P | agri landscape-only | WineCellar simple hall inside landscape only |
| Agriculture | `eira` | P | agri landscape-only | Dedicated eira floor inside landscape only |
| Agriculture | `mill` | P | agri landscape-only | Mill/WaterMill/WindMill simple forms inside landscape only |
| Other | `loggia` | U | — | Garden component only; no standalone programme |
| Other | `warehouse` | U | — | Agriculture Storage/Shed not warehouse |
| Other | `bridge-quarter` | U | — | Settlement/quarter scope, no generator |
| Other | `shop` | U | — | Only ShopFront enum; no emitter |
| Other | `triumphal-arch` | U | — | Fixed landmark asset only |
| Other | `pavilion` | U | — | Garden component only; not fake standalone |
| Other | `monument` | U | — | No procedural generator |
| Other | `stoa` | U | — | Catalog-only |
| Other | `agora` | U | — | Catalog-only |

## 4. Existing generator adapters and compatibility

- **Residential adapter** (`ResidentialBuildingProgram`) calls
  `ResidentialBuildingGenerator::generate` with
  `BuildingRequest::toResidentialConfig()`. Same seed/request yields identical
  plan hash to direct generator calls; existing Architecture Lab recipe hashes
  are unchanged.
- **Religious adapter** (`ReligiousBuildingProgram`) calls
  `ReligiousBuildingGenerator::generate`. `sanctuary` explicitly maps to the
  existing `pilgrimage-church` core with a Partial warning; generator-local
  aliases not in the 72-record database (e.g. `orthodox-church`) remain direct
  generator features and are not silently registered. Existing Religious Lab
  recipes are untouched.
- **Agricultural adapter** (`AgriculturalLandscapeProgram`) calls
  `AgricultureGenerator::generate` and returns the complete landscape
  `ArchitecturalPlan`/validation. `quinta` is the dispatchable Partial entry
  (returns landscape plan, with explicit non-standalone warning); the 10
  individual farm typologies are Partial but non-dispatchable with diagnostics
  explaining they only exist inside a complete landscape. No synthetic
  standalone extraction was created.
- **Existing labs/controller**: `ArchitectureLabScene`,
  `ReligiousLabScene`, `GardenLabScene`, `AgricultureLabScene`,
  `CivilizationLabController`, `.vkscene` recipes and widgets were not
  rewritten; direct generator APIs and lab geometry/placement are preserved.
  The controller diagnostic path was intentionally retained because the
  Religious Lab recipe includes the non-DB `orthodox-church` alias and the
  garden/agriculture labs are landscape recipes outside the building registry;
  migrating that diagnostic path would require pretending those recipes are
  building requests. The new registry/resolver is the required path for all
  future building requests and is covered by CPU/runtime evidence in this task.

## 5. Deterministic seed contract

`BuildingSeedSubstream` provides `nameHash`, `derive(rootSeed, name)`,
`combine(rootSeed, id)`, `variation(rootSeed, name)` and `contentHash`.
Derivation is pure (FNV-1a name hash + existing SplitMix64
`ArchitecturalVariation::mix`), order-independent and has no global state.
Adapters pass the request seed unchanged into existing configs so direct
generator output and all baseline lab recipe hashes stay identical. Tests
verify same request/seed equality, different seed variation and seed stability
across residential (`house`), religious (`parish-church`) and agricultural
landscape (`quinta`) resolver dispatch.

## 6. Material role normalization

`ArchitecturalMaterialRecipe` is the single role→base/HSV/category/limitation
contract; `architecturalMaterialBase`/`Hsv` delegate to it. All 24 roles use
unique valid source bases `0..112`; no reserved stadium/terrain/lab slots
(`199..252`, `253+`) are used. Previously colliding Glass/Water (stone base 0)
and Thatch/Hedge/FlowerBed (lush grass base 3) now use:

| Role | Old base | New base | Source material | Explicit limitation |
|---|---:|---:|---|---|
| Glass | 0 (stone) | 16 | `Sapphire_001` | crystalline approximation; source bases have no glass `surfaceOpacity`; opaque octree layer |
| Water | 0 (stone) | 71 | `Ground_Wet_002` | standing-water wet-ground approximation, not the transparent water renderer/layer |
| Thatch | 3 (lush grass) | 64 | `Grass_004` (Dry grass) | dry-grass approximation; no straw/reed source base |
| Hedge | 3 | 3 | `Grass_001` | intentional clipped dense-grass mapping; no foliage shader |
| FlowerBed | 3 | 82 | `Abstract_Organic_004` | warm organic cellular approximation; no source flower/petal base |
| Brick | — | 57 | `Pavement_Brick_001` | basket-weave base, no bond parameter |
| Marble | — | 17 | `Rough_rock_006` | no source base binds Marble rock subtype; pale rock approximation |
| Cork | — | 29 | `Bark_006` | fissured bark approximation |
| CorrugatedIron | — | 5 | `Metal_Pattern_008` | patterned-metal approximation |

`ArchitecturalMaterialMapping` resolves all 23 DB materials explicitly:
Marble→Marble, Cork→Cork, Corrugated iron→CorrugatedIron, Glass curtain
wall→Glass (explicit limitation: no curtain-wall assembly), Brick→Brick
unless whitewashed, Roman concrete→ModernConcrete (shared concrete base
documented), etc. Unknown historical material IDs return controlled fallback
with `known=false`, `fallback=true`, reason; no silent claim of a verified
mapping. `.vkmodel` material serialization remains the existing
`{base, hsv, procedural:true}` schema and all recipe bases pass
`ModelDocument` validation.

## 7. Shape contract and RoundedBox result

`ModelDocument::validateShape()`/`buildShape()` now accept `roundedBox`
(required `center`, positive finite `half`, `radius` with
`0 < radius <= 0.95 * min(half)`, optional `rotationDeg`) using the existing
`RoundedBoxDistanceFunction` with half extents as scale. Validation and
execution use the same 0.95 limit; `ArchitecturalPrimitive::valid()` enforces
the same constraints for `RoundedBox` (effective fallback radius 0.04 for
zero/default). Existing shapes are untouched; no second SDF evaluator exists.
Tests cover primitive JSON/operation round-trip, `.vkmodel` parsing,
validation/execution agreement, invalid missing/zero/negative/oversized radius
and zero/missing half/center rejection, deterministic stamp node counts and
existing box compatibility. Runtime renderer `.vkmodel` evidence is recorded
in §9.

## 8. Test results (exact)

All final CPU commands were actually executed from the task worktree; logs are
under `logs/historical-city-task02/tests/` and the scripts' usual `logs/`
directories (`logs/history/`, `logs/civilization-architecture/`,
`logs/vkmodel/`, `logs/historical-city-task02/building-program/`).

| Command | Exact final result | Log |
|---|---|---|
| `scripts/test_history_database.sh` | 150 checks, 0 failures | `logs/historical-city-task02/tests/all-cpu-suites.log`, `logs/history/history_database_test.log` |
| `scripts/test_residential_architecture.sh` | 96 checks, 0 failures | same + `logs/civilization-architecture/residential_architecture_test.log` |
| `scripts/test_religious_architecture.sh` | 118 checks, 0 failures | same + `logs/civilization-architecture/religious_architecture_test.log` |
| `scripts/test_historical_gardens.sh` | 162 checks, 0 failures | same + `logs/civilization-architecture/historical_gardens_test.log` |
| `scripts/test_historical_agriculture.sh` | 276 checks, 0 failures | same + `logs/civilization-architecture/historical_agriculture_test.log` |
| `scripts/test_civilization_lab_controller.sh` | 252 checks, 0 failures (one earlier attempt hit host `No space left on device` while compiling; rerun passed) | `logs/historical-city-task02/tests/controller-rerun.log`, `logs/civilization-architecture/civilization_lab_controller_test.log` |
| `scripts/test_model_documents.sh` | 141/142 checks pass; **1 pre-existing asset failure** (football-stadium "painted SDF turf" assertion; source-list repair only); compile warning `RasterHeightFunction.cpp:28 isGeoTiff defined but not used` (pre-existing) | `logs/historical-city-task02/tests/all-cpu-suites.log`, `logs/vkmodel/model_document_test.log` |
| `scripts/test_building_program.sh` | **3,063 checks, 0 failures** | `logs/historical-city-task02/building-program/building_program_test.log` |
| `make -j8 debug` | final command exit 0 (`logs/build.log`), zero warnings in final incremental log; full first build compiled all sources and exposed only pre-existing warnings in unrelated files (`AnimationCommand.cpp`, `GarmentDefinition.cpp`, `GarmentFabricProfile.cpp`, `SdfFourierCompressor.cpp`, `ArchitectureValidator.cpp`, `BotanicalSpeciesDefinition.cpp`) plus a shadow warning in touched `ArchitecturalPrimitive.cpp` which was fixed; first link attempt failed only because the host filesystem was 100% full, then succeeded after space freed | `logs/historical-city-task02/tests/build-final.log`, `logs/build.log` |
| `make docs` | exit 0; handbook built to `logs/handbook/main.pdf` (5.7 MB) | `logs/historical-city-task02/tests/docs-build.log` |

Notes: `scripts/test_model_documents.sh` was modified only to add
`src/core/memory/*.cpp` to its source list (pre-existing missing runner
sources); its tests were not weakened. `scripts/test_linear_features.sh` was
not part of A1 scope and retains its pre-existing source-list link issue.
The dedicated suite covers request validation/conversion/JSON, explicit status
distinctions, injected generator failure propagation, 72-typology coverage and
invariants, new-database-typology detection, future-program registration,
deterministic seed substreams, material recipe/base/reserved-range/historical
mapping/`.vkmodel` material validation, RoundedBox primitive + `.vkmodel`
round-trip/validation/execution/invalid-parameter checks and all 68 baseline
generator/lab fixture cases (primitive/room/opening counts, material roles,
groups, bounds, resolved context and content hashes all preserved).

## 9. Renderer captures and comparison

Runtime validation was executed with the production debug `bin/app` under
`flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock`, Maximum graphics quality
(`VULKAN_GRAPHICS_QUALITY=maximum`), 1280x720, real RADV hardware through the
existing `scripts/capture_civilization_labs.py` server/capture infrastructure
via `scripts/capture_building_contract.py`
(`VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`, matching the
Task 01 archived baseline compatibility path; Maximum shadows/reflections/
refractions/GI/clouds/baked procedural layers remain enabled). Command:

```sh
flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock   python3 scripts/capture_building_contract.py     --out logs/historical-city-task02/runtime --timeout 300
```

Final manifest: `logs/historical-city-task02/runtime/manifest.json`; command log:
`logs/historical-city-task02/runtime/capture-rerun.log`. All eight selected
lab scenarios and the `roundedBox` `.vkmodel` runtime scene pass with
`validationClean=true`, `loadOk=true`, actual 1280x720 PNGs, zero validation
errors/warnings and no device loss. The selected scenarios cover all four lab
kinds and the corrected material roles:

| Lab / scenario | Result | Duration | New capture | Baseline/new comparison PNG | Mean abs RGB diff / changed pixels (>2/255) |
|---|---|---:|---|---|---:|
| Architecture `minho-rural-house` | PASS | 22.1 s | `logs/historical-city-task02/runtime/captures/architecture/minho-rural-house.png` | `.../comparisons/architecture__minho-rural-house-baseline-vs-new.png` | 1.277 / 14.34% |
| Architecture `madeira-traditional-house` (Thatch/Timber/DarkStone; Thatch base 64) | PASS | 11.5 s | `.../architecture/madeira-traditional-house.png` | `.../comparisons/architecture__madeira-traditional-house-baseline-vs-new.png` | 1.435 / 15.83% |
| Religious `portuguese-romanesque-church` | PASS | 25.3 s | `.../religious/portuguese-romanesque-church.png` | `.../comparisons/religious__portuguese-romanesque-church-baseline-vs-new.png` | 0.755 / 15.87% |
| Religious `portuguese-gothic-church` (Glass base 16) | PASS | 39.5 s | `.../religious/portuguese-gothic-church.png` | `.../comparisons/religious__portuguese-gothic-church-baseline-vs-new.png` | 0.454 / 9.79% |
| Gardens `islamic-courtyard` (Water 71 / Hedge 3 / FlowerBed 82) | PASS | 12.5 s | `.../gardens/islamic-courtyard.png` | `.../comparisons/gardens__islamic-courtyard-baseline-vs-new.png` | 17.714 / 45.40% |
| Gardens `portuguese-baroque` | PASS | 23.3 s | `.../gardens/portuguese-baroque.png` | `.../comparisons/gardens__portuguese-baroque-baseline-vs-new.png` | 10.345 / 17.10% |
| Agriculture `minho-mixed-farming` | PASS | 35.4 s | `.../agriculture/minho-mixed-farming.png` | `.../comparisons/agriculture__minho-mixed-farming-baseline-vs-new.png` | 10.023 / 12.82% |
| Agriculture `douro-vineyard` | PASS | 45.6 s | `.../agriculture/douro-vineyard.png` | `.../comparisons/agriculture__douro-vineyard-baseline-vs-new.png` | 7.026 / 8.50% |

Baseline comparisons use the archived Task 01 captures under
`/home/hdlrocha/vulkan-engine/logs/civilization-labs-validation/captures/`
(same slugs, 1280x720). The archived same-seed Architecture repeat capture has
mean abs diff 9.62 / 92.7% changed pixels, so pixel diffs are not treated as
bit-exact reproducibility proof; the large Garden/Agriculture diffs are
consistent with the Water/Hedge/FlowerBed/Thatch/Glass base changes, while
the Architecture/Religious diffs are small and Material/Lighting noise
dominates. Material distinction is therefore limited to what the existing
shader/material path supports: Water is a wet-ground procedural approximation
(not transparent water rendering), Glass is crystalline Sapphire rather than
transparent glazing, and all recipe limitations in §6 remain explicit.

### 9.1 `roundedBox` `.vkmodel` runtime execution

`logs/historical-city-task02/runtime/scenes/roundedbox-contract.vkmodel`
(model SHA-256 `3d59337e89d642b9ae122941eb74476f1e0c84a5dce024f0a22a6191a8ab9193`)
contains a procedural stone rounded box (`center [0,1,0]`, `half [1,1,1]`,
`radius 0.25`) and paving plinth; `roundedbox-contract.vkscene` loads it
through the real generic `SceneDocumentScene` flat-model path
(`modelPrograms: true`, layer `Opaque`). Final result: PASS in 6.4 s,
validation-clean, `loadOk=true`, `raymarchPublished=true`;
`logs/historical-city-task02/runtime/logs/contract-model__roundedbox-contract.log`
records `LocalScene::loadScene Ok!`, 3,329 SDF raymarch nodes (3,328 surface
seen, max depth 6), and PNG
`logs/historical-city-task02/runtime/captures/contract-model/roundedbox-contract.png`
(1280x720, non-uniform rendered frame, mean RGB [195.65, 208.24, 202.63]).
An initial capture attempt used `sceneType: "empty"`, which the engine
intentionally bypasses `SceneDocumentScene` for; the capture script was
corrected to use the generic `test` scene type (production engine code
unchanged), and the full rerun above is the final evidence
(`manifest-first-run.json` preserves the failed first harness attempt).

## 10. Memory and performance considerations

- New registry uses sorted contiguous `std::vector` records and binary-search
  lookups (no per-lookup allocation, no global mutable state); the
  classification table is compile-time static data; capability records are
  constructed once per registry from the 72 database records.
- Program adapters reuse existing generators and `ArchitecturalPlan`/
  `ModelDocument` without a second geometry pipeline, extra octree or new
  renderer root/chunk; no primitive counts changed in benchmark fixtures
  (all 68 baseline plan primitive counts identical).
- Material changes only alter the `.vkmodel` base/HSV per role; geometry and
  octree operation count are unchanged. Shape support adds only validation and
  reuses `RoundedBoxDistanceFunction` (no new primitive evaluator).
- No city-scale multi-root/stamping, placement, residency or streaming changes
  were made; `ModelDocument::stamp()` reset semantics remain unchanged.

## 11. Known limitations

- Glass/Water/Thatch/FlowerBed/Hedge/Marble/Cork/Corrugated iron limitations
  are explicit in recipes and mapping: no source-basis dedicated shaders or
  transparent water/glass path in the opaque architectural layer; these are
  documented approximations, not physically distinct new materials.
- `ModelDocument::stamp()` still resets its target octree; A2 owns
  placement/multi-root batch stamping. No city generation/placement/roads/
  infrastructure existed or was added.
- Most catalog typologies remain Unsupported; Partial farm buildings are not
  standalone; `garden`/`pavilion`/`loggia`/`fountain` are not building
  programmes. Existing residential style coverage remains shallow for many
  style IDs (out of scope A1).
- Existing `test_model_documents.sh` has a pre-existing asset assertion
  failure (1/142) unrelated to A1; `scripts/test_linear_features.sh` was not
  in A1 scope and retains its known link issue unless separately repaired.
- Runtime captures use the documented RADV compatibility environment
  (`VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`) matching the
  Task 01 archived baseline; Maximum quality is preserved for shadows,
  reflections, refractions, GI, clouds and material layers.
- Lab controller/scene generation paths retain direct generator calls as
  documented in §4; only new and future building requests must go through the
  shared resolver.

## 12. Integration instructions for A2 and future families

1. Construct `BuildingTypologyRegistry::fromDatabase(db)` once per database
   generation context and hold it without mutation; use
   `BuildingTypologyResolver(db, registry).resolve(request)` for all building
   generation.
2. Future family generators implement a `BuildingProgram` callback returning
   `BuildingGenerationResult` + existing `ArchitecturalPlan`/.vkmodel, register
   via `BuildingTypologyRegistry::registerProgram()`, and add explicit
   capability classification entries/limits (plus DB typology additions)
   rather than silently turning unsupported records dispatchable.
3. For placement/batch stamping (A2), consume `BuildingGenerationResult::plan`
   (or `.vkmodel`) and `BuildingRequest::seed`; derive per-site/lot streams
   with `BuildingSeedSubstream::derive()` only at orchestrator level, leaving
   adapter/generator seeds unchanged for determinism. Do not call
   `ModelDocument::stamp()` repeatedly into one octree without an explicit
   root/chunk contract.
4. Do not add a second geometry/material/shape evaluator; extend
   `ArchitecturalPrimitive`/`ModelDocument` shape vocabulary and
   `ArchitecturalMaterialRecipe` explicitly when a new primitive/role is
   introduced, keeping reserved material slot ranges disjoint and updating
   recipe/validation tests.
5. Migrate future UI/lab diagnostics to the registry only when non-building
   lab recipe kinds are modelled explicitly; never force `garden`/landscape
   recipes through the building request contract.
