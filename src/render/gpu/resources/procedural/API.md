# `src/render/gpu/resources/procedural/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `ProceduralMaterialGenerator.hpp` | `VulkanApp`, `TextureArrayManager`, `MaterialManager`, `MaterialMixLibrary`, `BrushMap`, `ProceduralMaterialGenerator`, `Stats`; `update(VulkanApp*, float)` generates only cache-slot-assigned bases, `flushAssignedNow(VulkanApp*)` synchronously flushes dirty assigned bases for deterministic offline start |


`ProceduralMaterialGenerator::publishMapping(uint32_t base, uint32_t layer)`
updates the generator's BrushMap pointer and host-visible GPU brush-map buffer.
For every valid base it updates `brushMap[kProceduralBrushMapOffset + base]`;
only for the dedicated stadium material bases 199--252
(`StadiumMaterialProfiles::validMaterialBase(base)`) does it also mirror the
layer into the low `brushMap[base]` fallback slot. Low entries 113--198 remain
owned by terrain mixers/paint/video/extra/texture-mixer brushes. `baseCount()`
is `StadiumMaterialProfiles::kMaterialSlotLimit` (253), and the scene profile
buffer contains 253 records so CPU material bases and GPU profile indices agree
exactly for source 0--112 and stadium 199--252.
