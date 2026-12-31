# `src/render/gpu/resources/procedural/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `ProceduralMaterialGenerator.hpp` | `VulkanApp`, `TextureArrayManager`, `MaterialManager`, `MaterialMixLibrary`, `BrushMap`, `ProceduralMaterialGenerator`, `Stats`; `update(VulkanApp*, float)` generates only cache-slot-assigned bases, `flushAssignedNow(VulkanApp*)` synchronously flushes dirty assigned bases for deterministic offline start |


`ProceduralMaterialGenerator::publishMapping(uint32_t base, uint32_t layer)`
updates the generator's BrushMap pointer and host-visible GPU brush-map buffer.
For `base < sourceCount_` it updates `brushMap[kProceduralBrushMapOffset + base]`
only; for appended stadium bases (`base >= sourceCount_`) it also mirrors the
layer into `brushMap[base]` as the compatibility-shader fallback. `baseCount()`
is `StadiumMaterialProfiles::kSlotCount` (167).
