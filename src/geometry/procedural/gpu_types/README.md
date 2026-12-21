# `src/geometry/procedural/gpu_types/`

Packed std430 GPU layout mirrors owned by the procedural material/studio modules.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ProceduralLabEntryGpu.hpp` | GPU mirror of one active composition entry in the Procedural Texture Lab (336 B, including its biome region record) |
| `ProceduralLabGpuTable.hpp` | Fixed-size 215776-byte scene table for the Procedural SDF Texture Studio composition (biome record: plane half span, organic warp, flow time seconds, reserved) |
| `ProceduralSdfGraphGpu.hpp` | std430 GPU mirror of the reusable SDF graph program. Mirrors |
| `ProceduralTextureParamsGpu.hpp` | GPU mirror of one procedural material profile (std430, 288 bytes). Mirrors |
