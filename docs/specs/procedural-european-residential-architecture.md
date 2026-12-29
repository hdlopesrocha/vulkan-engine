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
   existing `ModelDocument::stamp()` compiles it into the octree.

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

## Limitations

No interactive ImGui widget/controller wiring or GPU captures were added yet
because the shared worktree's app/MyHost files are under active concurrent
edit and `make`/app runs are locked by the parent render; lab recipe/scene
builder and document are implemented and syntax-checked. Interiors have room
metadata, partitions, floors, stairs, hearths and doors but not full
furniture sets. Roof/arch details are simplified SDF approximations.
