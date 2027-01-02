# Procedural European residential architecture (phase 3)

Vulkan-free generator subsystem under `src/world/civilizations/` driven by
`src/world/history/` (`HistoricalDatabase`). It implements complete
residential buildings, not exterior-only boxes: foundations/plinth, storey
walls, floor slabs, partitions, roofs, openings (doors/windows with frames,
sills, lintels, glazing, shutters/lattice), stairs (interior/external stone),
chimneys (simple, Alentejo, Algarve openwork, Madeira), hearths, balconies,
verandas, half-timbering, columns/porches, beds/benches, espigueiro, eira,
cistern, outbuilding cellar/lagar wings and courtyards with arcades/fountains.
Rooms are recorded with functions and bounds for validation and future
furniture/interior generation.

## Pipeline

1. Resolve typology (database) and period/year (explicit, style period or
   applicability midpoint).
2. Resolve style compatibility for region/year and culture provenance.
3. Resolve `ArchitecturalStyleProfile` from the historical style + regional
   tradition + typology (Portuguese Minho, Trás-os-Montes, Douro, Beira,
   Estremadura, Ribatejo, Alentejo, Algarve, Madeira, Azores; Roman, medieval
   northern, Renaissance, modern and other European traditions).
4. Deterministic dimension sampling (`ArchitecturalVariation` streams) with
   user overrides for width, depth, wall thickness, floors, roof pitch/type,
   detail level and interior/outbuilding inclusion.
5. Plan-form programme (`LinearSingleStorey`, `TwoStoreyNorthern`,
   `AlentejoWing`, `AlgarveTerrace`, `MadeiraAframe`, `HalfTimberedHall`,
   `Courtyard`, `RomanDomus`, `RenaissanceSymmetric`): rooms, partitions,
   interior doors.
6. Shell, floors, roof, openings, details and regional features emitted as
   `ArchitecturalPrimitive` records in `.vkmodel` operation schema.
7. Validation: geometry (bounds, walls/roof support/coverage, openings within
   walls, overlap, room validity/overlap, multi-storey stair, profile roof
   pitch), historical (style compatibility, material windows, anachronism,
   typology-style link, regional features such as Alentejo chimney, Algarve
   parapet, Madeira thatch, Minho external stair, half-timber frame, courtyard
   room) and provenance/evidence.
8. Output `ResidentialBuilding`: config, profile, plan, validation, resolved
   identities/year/evidence. `ArchitecturalPlan::toModelDocumentJson()` emits
   a valid `vulkan-model` v1 document with procedural-only materials; the
   existing `ModelDocument::stamp()` compiles it into the octree. Material
   roles resolve through the explicit recipe table described in
   `docs/specs/historical-building-program-contract.md` (every role has a
   unique valid source base `0..112`; Glass/Water/Thatch no longer reuse the
   stone/lush-grass bases).

## Regional identity

- **Minho**: granite/stone two-storey sobrado, external stone stair, balcony/
  veranda, small shuttered windows, espigueiro, eira, cistern, tiled gable.
- **Trás-os-Montes**: granite/schist two-storey, external stair, slate roof,
  cellar/storage outbuilding option, espigueiro, eira, cistern.
- **Douro**: schist/granite two-storey, cellar outbuilding/lagar, balcony,
  tiled roof, cellar room.
- **Beira**: whitewashed lower walls with stone upper storey/external stair,
  balcony, cellar, espigueiro, eira.
- **Estremadura**: low whitewashed limestone/adobe casa saloia, stone trim,
  hipped tile roof, cellar, cistern, shutters.
- **Ribatejo**: low whitewashed earth/brick house, Alentejo chimney, courtyard
  wing/outbuilding, eira.
- **Alentejo**: single-storey whitewashed thick masonry, small high windows,
  low hipped tile roof, decorative Alentejo chimney, azulejo bench, cellar/
  lagar wing, eira.
- **Algarve**: single-storey whitewashed, flat açoteia roof with parapet and
  tile copings, openwork Algarve chimney, lattice shutters, cistern, azulejo
  bench, hipped/terrace roof.
- **Madeira**: basalt lower walls, steep thatched A-frame roof, timber loft
  with steep stair, Madeira chimney, small shuttered openings, whitewash
  lower band variants.
- **Azores**: whitewashed gabled house with dark volcanic stone trim/plinths,
  veranda, balcony, tiled roof, cistern.
- **Roman Iberian domus**: plaster walls, open peristyle courtyard with
  columns, impluvium/fountain basin, tiled wing roofs, atrium/south hall,
  triclinium/cubicula/culina rooms, no chimney/shutters.
- **Medieval northern Europe**: jettied two-storey half-timbered hall, timber
  frame posts/beams on upper storey, steep slate gable, small shuttered
  windows, interior stair, hearth, balcony.
- **Renaissance**: symmetric two-storey façade, central entrance hall,
  side rooms/sala/quartos, hipped roof, columned porch, balcony, interior
  stair, hearth; **modern**: flat roof, concrete frame bands, large glazing,
  no chimney/hearth, balcony.

## Architecture Lab

`assets/scenes/architecture-lab.vkscene` (`sceneKind: "architecture-lab"`,
`sceneConfiguration.architectureLab` with `entries` array of
`ResidentialBuildingConfig`, `spacingMeters`, `includeGround`) is built by
`ArchitectureLabScene`, dispatched from `SceneDocumentScene`. It generates
multiple buildings side-by-side, merges primitives/rooms/openings with
offsets plus a ground slab, exports a combined `.vkmodel` and stamps it
through `ModelDocument::stamp()` into the opaque layer. Changing entries/seed
in the recipe and reloading regenerates the scene without code changes.

## Tests and verification

`scripts/test_residential_architecture.sh` / `tests/residential_architecture_test.cpp`
(CPU only, 96 checks, 0 failures): all required scenarios (Minho,
Trás-os-Montes, Alentejo, Algarve, Madeira, Roman Iberian domus, medieval
half-timbered, Renaissance) plus Beira, Douro, Ribatejo, Estremadura, Azores,
modern smoke test; determinism and seed variation; dimension overrides;
JSON round-trip; `.vkmodel` export with procedural-only materials;
regional feature checks and validation.

## Reusable component system (TASK A3)

TASK A3 refactored the residential generator onto the shared
`ArchitecturalComponents`/`ArchitecturalComponentStyle` kit documented in
[`historical-architectural-component-system.md`](historical-architectural-component-system.md):
`addFoundation`/`addFloorSlab`, `addWall` (base/cap courses), `addWallCorner`
(stone quoins), `addOpeningCut`/`addOpeningDetailsEx` (deep reveals, stone
surrounds, timber single/double doors, glazed frames/mullions, shutters,
arched heads, balcony-door transition), `addRoofAssembly` (gable/hip/flat
parapet/thatch/cross-gable with eaves, ridge, verges and transitions),
`addStair` (individual steps, landing, railings), `addColumnRow`/`addColumn`
(order-specific bases/shafts/capitals), `addFacadeComposition` (pilasters,
opening-aware string courses, cornices/friezes, azulejo panels) and
`addOrnament`/finial/roof-edge details. `ArchitecturalStyleCatalog` remains the
single style source and fills the shared component style from style/region
profiles. `ArchitecturalValidator` additionally checks opening cut geometry and
through-wall penetration, column base/shaft/capital continuity/support, stair
continuity/landing and stable metadata. The 68-case generator/lab fixture
baseline was regenerated as `tests/fixtures/historical_city_baseline_v2.json`
(v1 preserved); `scripts/test_architectural_components.sh` covers all component
families and representative scenarios.

## Limitations

The architecture lab recipe/scene builder, document, interactive
controller/widget and Maximum GPU validation are implemented and documented in
the closure report. Interiors have room metadata, partitions, floors, stairs, hearths and doors but not full
furniture sets. Roof/arch details are simplified/composed SDF approximations;
curved arch profiles are discrete voussoir/cut approximations as documented in
the component-system specification.

## Interactive Architecture Lab and runtime closure

`ArchitectureLabWidget` (`src/ui/widgets/`) + `CivilizationLabController`
(`src/app/controllers/`) now expose the Architecture Lab controls: period,
region, style, typology, width/depth/wall thickness, floors, roof type/pitch,
material/structure flags (interior/outbuilding/speculative), detail level and
seed, plus side-by-side comparison entries (duplicate with seed+1), resolved
material palette/validation diagnostics, manual or auto-apply regeneration and
selected/all framing. Edits write back into a copy of the active `.vkscene`
`sceneConfiguration.architectureLab` recipe through
`SceneManager::requestReplaceDocument()`, rebuilding the tab live without
restarting and preserving the camera. Scene entries are under
`File > New Scene Tab / Generate Scene > Civilization Labs`. Maximum runtime
captures and per-scenario verdicts are recorded in
`docs/civilization_labs_runtime_validation_closure.tex` and generated by
`scripts/capture_civilization_labs.py`. CPU regression coverage includes
`scripts/test_civilization_lab_controller.sh` (252 checks, scene recipe sync,
comparison add/remove/reset, deterministic diagnostics).
