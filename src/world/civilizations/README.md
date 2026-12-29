# `src/world/civilizations/`

Vulkan-free procedural architecture foundation for the European Civilizations
programme. Consumes the historical knowledge base in `src/world/history/` and
produces deterministic, validated, JSON-serializable building plans compiled
to the existing `.vkmodel` SDF operation vocabulary. Shared components are
reused by residential, religious, garden and agricultural generators.

**API reference:** [API.md](API.md)  
**Specification:** [docs/specs/procedural-european-residential-architecture.md](../../../docs/specs/procedural-european-residential-architecture.md)  
**Report:** [docs/procedural_european_architecture.tex](../../../docs/procedural_european_architecture.tex)

## Contents

- `ArchitecturalMaterialRole`: semantic material roles mapped to stable
  scene material base indices/HSV (stone, whitewash, plaster, adobe, tile,
  slate, thatch, timber, paving, trim, glass, metal, azulejo, dark stone,
  modern concrete).
- `ArchitecturalPrimitive`: one SDF primitive in `.vkmodel` operation schema
  (box, prism, pyramid, cylinder, rounded box, torus, capsule; add/cut).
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
  `sceneKind: "architecture-lab"`. Interactive widget controls and Maximum
  GPU captures require the shared build; see the report's validation status.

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
