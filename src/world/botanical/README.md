# `src/world/botanical/`

Botanical species identity and layer foundation for the procedural vegetation
stack. This module is CPU-first and Vulkan-free; it reuses the existing
`tree::TreeSpeciesProfile` registry for morphology, seasonal behaviour and
variation data instead of duplicating it.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `BotanicalLayerType.hpp/.cpp` | Stable layer identifiers and string keys for roots, structural system, bark/surface, foliage, reproductive structures and secondary vegetation. |
| `BotanicalChange.hpp` | Coarse change classes used by the invalidation matrix. |
| `BotanicalInvalidation.hpp/.cpp` | Explicit dependency/invalidation matrix and typed masks; separate geometry and material invalidation. |
| `BotanicalSeed.hpp/.cpp` | Stable hierarchical seeds from species/instance identity and per-layer streams. |
| `BotanicalLayerConfig.hpp/.cpp` | Persistent layer configuration, version, material profile reference, geometry/material parameter separation and JSON codec. |
| `BotanicalSpeciesDefinition.hpp/.cpp` | Reusable data-driven species definition linked to the existing species profile, with versioned JSON serialization. |
| `BotanicalSpeciesCatalog.hpp/.cpp` | Immutable built-in definitions for *Quercus suber*, *Quercus ilex*, *Olea europaea*, *Pinus pinaster*, *Pinus pinea*, *Arbutus unedo* and *Erica arborea*. |
| `BotanicalPlant.hpp/.cpp` | Persistent individual plant configuration: stable id, species id, seed, growth stage, variation parameters and independent layer configs. |
| `BotanicalLayerRuntime.hpp` | Generated per-layer revision/dirty stamp (kept out of saved configuration). |
| `BotanicalPlantRuntime.hpp/.cpp` | Runtime invalidation API: applies layer edits, seed/stage changes and marks generated geometry/material. |
| `BotanicalPlantBridge.hpp/.cpp` | Narrow migration seam to `tree::TreeParameters` preserving existing generation when default layers are used. |

## Architecture

- **Species data reuse:** `BotanicalSpeciesDefinition::legacySpecies` links to
  `tree::TreeSpeciesId`; `profile()` returns the immutable
  `tree::TreeSpeciesProfile` containing family, habit, morphology, seasonal
  foliage/feature behaviour and variation ranges.
- **Identity and seeds:** `BotanicalPlant::create` derives a deterministic seed
  from species + instance identity when none is supplied; `BotanicalSeed`
  derives distinct per-layer streams. Editing one plant or layer never shifts
  another plant or layer stream.
- **Independent layers:** each supported layer has its own enable state, seed,
  version, parameters, material reference and dependency list. Species are not
  forced to support every layer (secondary vegetation is limited to resprouting
  shrub/cork-oak definitions in the initial catalogue).
- **Invalidation:** material-only edits (`materialProfile`, `materialIndex`,
  `materialTint`, `materialParameters`) invalidate only the changed layer's
  material revision. Geometry edits invalidate geometry and material on the
  layer and its dependents. Seasonal edits are material-only for foliage and
  reproductive layers; maturity changes invalidate the reproductive layer.
- **Serialization:** species format `vulkan-botanical-species` and plant format
  `vulkan-botanical-plant` are version 1 JSON documents with stable string
  keys, full 64-bit decimal-string seeds, future-version rejection and tolerant
  loading of minimal v1 documents. Existing `.vktree`/`.vkscene` formats are
  untouched.
- **Migration:** `BotanicalPlantBridge::toTreeParameters` produces the existing
  `TreeParameters` snapshot (byte-for-byte equal to
  `tree::treeSpecimenParameters` for default layers), so the existing
  generator, SDF tree geometry, foliage cards and impostor pipeline remain the
  active renderer while new layers become authoritative incrementally.

## Tests

`scripts/test_botanical_core.sh` builds and runs
`tests/botanical_core_test.cpp` on CPU only (no Vulkan device, no `bin/app`).
It covers the seven species definitions, validation, identity/seeds, layer
independence, invalidation matrix, 64-bit serialization round trips, version
handling, backward-compatible minimal document loading and exact preservation
of existing `treeSpecimenParameters` output.
