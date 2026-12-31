# `src/render/gpu/resources/procedural/`

GPU procedural material/texture table generator and upload helper.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ProceduralMaterialGenerator.cpp` | Why: publish compute image writes before the next compute stage reads |
| `ProceduralMaterialGenerator.hpp` | GPU-only procedural texture generator for every source material in the |
| `ProceduralMaterialGenerator` offline hooks | `update()` only generates bases currently assigned to a cache slot; `flushAssignedNow(app)` synchronously generates every dirty assigned base so deterministic offline frame 0 sees stable cache tables. |

- **Appended stadium profiles / brush-map fallback:** `baseCount_` is
  `StadiumMaterialProfiles::kSlotCount` (167). `publishMapping()` writes the
  generated cache layer to `brushMap[4096 + base]` and, for appended bases
  (`base >= sourceCount`, 113--166), also to the low `brushMap[base]` fallback
  slot so the flat compatibility shader resolves the generated layer even when
  its runtime `BrushMap` view is bounded by the legacy source range; source
  bases 0--112 keep their loaded layers. Generation log names resolve appended
  profiles through `StadiumMaterialProfiles::profileName()`.
