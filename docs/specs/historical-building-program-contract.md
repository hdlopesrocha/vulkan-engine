# Historical building program, typology registry and material/shape contract (TASK A1)

This specification defines the shared, Vulkan-free contract added under
`src/world/civilizations/` in TASK A1 (baseline `d12720ba`). It wraps the
existing residential, religious and agricultural generators without adding a
second geometry pipeline, a city generator, new building families or renderer
changes. All programmes emit the existing `ArchitecturalPlan` and
`.vkmodel` (vulkan-model v1) representation; `ModelDocument::stamp()` remains
the only octree executor.

## Shared program API

- `BuildingRequest` (`BuildingRequest.hpp`): common historical context
  (`typologyId`, `styleId`, `regionId`, `periodId`, `cultureIds`, explicit
  `year`, deterministic `seed`, `detailLevel`, optional
  `includeInterior`/`includeOutbuilding`/`allowSpeculative`) plus optional
  existing generator-specific configs (`residential`, `religious`,
  `agriculture`). `toResidentialConfig()`, `toReligiousConfig()` and
  `toAgriculturalConfig()` merge the common fields over the optional config;
  `detailLevel = -1` keeps the generator config/default. JSON codec included.
- `BuildingGenerationStatus` (`Success`, `SuccessWithWarnings`,
  `UnsupportedTypology`, `UnsupportedStylePeriod`, `InvalidRequest`,
  `GeneratorValidationFailure`, `InternalError`) and
  `BuildingGenerationResult` (`status`, requested/resolved context, seed,
  `programId`/`generatorId`, `capabilityState`, `ArchitecturalPlan`, validation
  report, warnings, structured `BuildingDiagnostic` records). Unsupported
  requests never substitute a generic house or unrelated building.
- `BuildingProgramDescriptor`/`BuildingProgram`: stable programme identity
  (`programId`, `generatorId`) plus a generate callback. Built-ins:
  `residential` → `ResidentialBuildingGenerator`, `religious` →
  `ReligiousBuildingGenerator`, `agricultural-landscape` →
  `AgricultureGenerator`. `BuildingTypologyRegistry::registerProgram()`
  registers future generators (commerce/industrial/civic/education/health/
  cultural) without global mutable state.
- Adapters: `ResidentialBuildingProgram`, `ReligiousBuildingProgram`,
  `AgriculturalLandscapeProgram`. `sanctuary` maps to the existing
  `pilgrimage-church` core with an explicit partial warning. The agricultural
  adapter returns the complete landscape plan; it does not fabricate
  standalone extraction for farm buildings.
- `BuildingTypologyRegistry`: data-driven over `HistoricalDatabase::typologies`
  (identity, name, category, compatible style IDs and availability regions are
  copied from the database; the registry only stores the explicit capability
  classification). Sorted vectors and binary-search lookups are deterministic;
  no second manually maintained typology list. `validate(db)` enforces exactly
  one record per database typology, no duplicates, no dangling programme or
  generator references and no unclassified database additions. A new database
  typology becomes an explicit Unsupported record, appears in
  `unclassifiedTypologyIds()` and fails `validate()` until classified.
- `BuildingTypologyResolver`: validates request fields/IDs, looks up the
  capability record, rejects non-dispatchable/unsupported typologies, checks
  database historical style/period/region compatibility (`UnsupportedStylePeriod`
  on hard rejection) and period/year consistency, resolves the programme,
  invokes it, propagates generator failures and appends explicit partial
  capability warnings/limitations. A style not listed in the typology's
  documented compatible styles produces a warning (not a silent substitution).
- Deterministic seeds: `BuildingSeedSubstream::derive(rootSeed, name)` is a
  pure, order-independent derivation over `ArchitecturalVariation::mix` and a
  stable FNV-1a name hash; `variation()` and `contentHash()` helpers are
  provided. Existing generators receive the request seed unchanged, preserving
  direct-generator output and lab recipe hashes.

## Typology capability registry

All 72 `BuildingTypology` records have one explicit capability record:
**20 Supported, 19 Partial, 33 Unsupported**. States describe actual code:
Supported = real generator + valid programme; Partial = generator exists but
the typology programme is incomplete or landscape-embedded; Unsupported = no
appropriate generator. Detailed per-typology limitations and unsupported
diagnostics are in `BuildingTypologyRegistry.cpp` and the TASK A1 report.
Notable decisions:

- Residential style/regional generators support `house`, `farmhouse`,
  `casa-de-sobrado`, `casa-alentejana`, `casa-algarvia`, `palheiro`,
  `casa-acoriana`, `courtyard-house`, `domus`, `monte`; `townhouse`, `villa`,
  `villa-rustica`, `palace`, `manor-house`, `country-house`,
  `apartment-building` are Partial; `insula` is Unsupported.
- Religious generator supports `church`, `parish-church`, `rural-chapel`,
  `cathedral`, `monastery`, `convent`, `abbey`, `basilica`, `mosque`,
  `synagogue`; `sanctuary` is Partial (pilgrimage-church core); `temple` is
  Unsupported.
- Agriculture: `quinta` dispatches the complete agricultural landscape
  programme (Partial, non-standalone-building output); `barn`, `stable`,
  `granary`, `espigueiro`, `pombal`, `dovecote`, `lagar`, `adega`, `eira` and
  `mill` are Partial but not dispatchable standalone (generated only inside
  landscapes, with explicit diagnostics).
- `garden`, `pavilion`, `loggia`, `fountain` are not registered as building
  programmes even though `GardenGenerator` emits landscape components:
  Unsupported with documented reason. Fixed landmark assets (castle, bridge,
  aqueduct, etc.), bespoke stadium scenes, catalog-only civic/commercial/
  industrial/education/health/culture typologies and road/linear features are
  Unsupported.

## Material role recipes

`ArchitecturalMaterialRecipe` is the single role-to-material contract
(`base`, source material name/family/category, procedural flag, HSV,
documented renderer limitation). `architecturalMaterialBase()` and
`architecturalMaterialHsv()` delegate to the recipe table; every base is a
valid source base `0..112`, all 24 role bases are unique and no reserved
stadium/source-mix/lab slot (199..252, 253..) is used.

| Role | Base | Source | Limitations |
|---|---:|---|---|
| stone-wall | 0 | `Wall_Stone_010` | — |
| whitewash | 90 | `Wall_Plaster_001` | — |
| plaster | 93 | `Plaster_001` | — |
| adobe-earth | 91 | `Plaster_Rough_001` | — |
| roof-tile | 36 | `Roof_Tiles_Terracotta_003` | — |
| roof-slate | 103 | `Stone_Tiles_004` | — |
| thatch | 64 | `Grass_004` (Dry grass) | no straw/reed source base; dry-grass approximation |
| timber | 32 | `Wood_015` | — |
| timber-floor | 53 | `Wood_Planks_009` | — |
| paving | 58 | `Portuguese_Floor_001` | — |
| stone-trim | 89 | `Wall_Stone_027` | — |
| glass | 16 | `Sapphire_001` | crystalline approximation; source bases lack glass `surfaceOpacity`; opaque octree layer |
| metal | 97 | `Metal_Plate_011` | — |
| azulejo | 107 | `Tiles_Azulejos_004` | — |
| dark-stone | 101 | `Wall_Stone_031` | — |
| modern-concrete | 12 | `Concrete_Blocks_013` | shared by Roman and modern concrete |
| hedge | 3 | `Grass_001` | dense grass approximation, no foliage shader |
| lawn | 22 | `Ground_Grass_001` | — |
| water | 71 | `Ground_Wet_002` | standing-water wet-ground approximation, not the transparent water layer/material kind |
| flower-bed | 82 | `Abstract_Organic_004` | no source flower/petal material outside reserved stadium profiles |
| brick | 57 | `Pavement_Brick_001` | basket-weave base, no bond parameter |
| marble | 17 | `Rough_rock_006` | no source base binds Marble rock subtype; pale rock approximation |
| cork | 29 | `Bark_006` | fissured bark approximation; no cork-sheet source base |
| corrugated-iron | 5 | `Metal_Pattern_008` | patterned-metal approximation, no corrugation parameter |

`ArchitecturalMaterialMapping`/`architecturalMaterialMappingForHistorical()`
resolves all 23 database materials explicitly (Marble→Marble, Cork→Cork,
Corrugated iron→CorrugatedIron, Glass curtain wall→Glass with explicit
limitation, Brick→Brick unless whitewashed, Roman concrete→ModernConcrete).
Unknown material IDs return a controlled, documented fallback (`stone-wall`,
or `dark-stone` for volcanic) with `known=false`, `fallback=true` and reason.
`.vkmodel` material serialization remains the existing `{base, hsv,
procedural:true}` schema.

## Shape contract and RoundedBox

`ModelDocument::validateShape()`/`buildShape()` now support `roundedBox` with
required `center`, positive finite `half`, optional `rotationDeg` and
`radius > 0 && radius <= 0.95 * min(half)`. `RoundedBoxDistanceFunction`
executes the exact rounded-box SDF using half extents; validation and
execution share the same 0.95 limit. `ArchitecturalPrimitive::valid()` applies
the same radius/bounds rules for `RoundedBox`. Existing shapes are unchanged;
no second SDF evaluator is added. Round-trip, invalid-parameter and
validation/execution agreement tests live in `tests/building_program_test.cpp`.

## Tests and non-goals

`scripts/test_building_program.sh` runs `tests/building_program_test.cpp`
(3,063 checks: program API/validation/statuses/registration, 72-typology
registry coverage/invariants/addition detection, material recipes/mapping/
`.vkmodel` validation, RoundedBox shape contract, seed substream stability and
68-case baseline fixtures for generators and built-in lab recipes). Existing
six CPU suites remain the regression gate. Non-goals (out of scope for A1):
new building families, city/settlement generation, roads, infrastructure,
placement/multi-root stamping, crop/livestock renderers and global shader/
material redesign.
