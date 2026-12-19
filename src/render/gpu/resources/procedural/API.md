# `src/render/gpu/resources/procedural/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `ProceduralMaterialGenerator.hpp` | `VulkanApp`, `TextureArrayManager`, `MaterialManager`, `MaterialMixLibrary`, `BrushMap`, `ProceduralMaterialGenerator`, `Stats`; `update(VulkanApp*, float)` generates only cache-slot-assigned bases, `flushAssignedNow(VulkanApp*)` synchronously flushes dirty assigned bases for deterministic offline start |
