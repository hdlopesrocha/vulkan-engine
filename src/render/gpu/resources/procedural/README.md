# `src/render/gpu/resources/procedural/`

GPU procedural material/texture table generator and upload helper.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ProceduralMaterialGenerator.cpp` | Why: publish compute image writes before the next compute stage reads |
| `ProceduralMaterialGenerator.hpp` | GPU-only procedural texture generator for every source material in the |
| `ProceduralMaterialGenerator` offline hooks | `update()` only generates bases currently assigned to a cache slot; `flushAssignedNow(app)` synchronously generates every dirty assigned base so deterministic offline frame 0 sees stable cache tables. |
