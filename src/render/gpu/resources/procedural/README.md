# `src/render/gpu/resources/procedural/`

GPU procedural material/texture table generator and upload helper.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ProceduralMaterialGenerator.cpp` | Why: publish compute image writes before the next compute stage reads |
| `ProceduralMaterialGenerator.hpp` | GPU-only procedural texture generator for every source material in the |
| `ProceduralMaterialGenerator` offline hooks | `update()` only generates bases currently assigned to a cache slot; `flushAssignedNow(app)` synchronously generates every dirty assigned base so deterministic offline frame 0 sees stable cache tables. |

- **Dedicated stadium material bases / brush-map fallback:** `baseCount_` is
  `StadiumMaterialProfiles::kMaterialSlotLimit` (253). `publishMapping()` writes
  the generated cache layer to `brushMap[4096 + base]` and, only for the
  dedicated stadium material bases 199--252, also to the low `brushMap[base]`
  fallback slot. Low entries 113--198 are never overwritten because they belong
  to terrain mixers, paint/video/extra materials and texture-mixer brushes.
  Source bases 0--112 keep their loaded layers; the reserved 113--198 profile
  slots are skipped during initialization and cache eviction falls back to
  layer 0 for non-source bases. Generation/preview/state logs resolve stadium
  names and families through `StadiumMaterialProfiles::profileNameForMaterialBase()`
  / `entryForMaterialBase()` instead of the 113-entry source catalogue.
