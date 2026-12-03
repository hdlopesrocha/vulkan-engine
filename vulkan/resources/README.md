# `vulkan/resources/`

Reusable GPU resource helpers built on `VulkanApp` and VMA. `Buffer` is the common handle bundle (buffer, memory, allocation and persistent map pointer); the managers here own the scene-wide texture arrays, the material palette, the sky uniform buffer and the one-shot staging ring. Mesh uploads for streaming use `../streaming/`; this folder covers the resources a renderer holds directly.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Buffer.hpp` | `VkBuffer` + `VkDeviceMemory` + `VmaAllocation` + mapped pointer, with offset-based `map()`. |
| `TextureImage.hpp` | Image, memory, view, allocation and mip count for one texture object. |
| `TextureTriple.hpp` | Source paths for one material's albedo/normal/bump (plus optional roughness/AO) textures. |
| `TextureArrayManager.hpp`, `.cpp` | Five `sampler2DArray` textures (albedo, normal, bump, roughness, AO), samplers, per-layer views/ImGui ids, layout tracking, versioning and allocation listeners. |
| `MaterialManager.hpp`, `.cpp` | Material palette SSBO plus the per-brush `{type,index}` image-source table; converts `MaterialProperties` to the shared `Material` layout. |
| `SkySphere.hpp`, `.cpp` | Packs and uploads the `SkyUniform` buffer (sky gradient, clouds incl. `cloudTint`, atmosphere, celestial and dynamic snow blocks); the moon's angular radius is derived from its distance. No geometry is owned here. |
| `StagingRingBuffer.hpp`, `.cpp` | VMA-backed host-visible ring with a free list, used by one-shot buffer uploads. |
| `VertexBufferObject.hpp`, `.cpp` | Vertex buffer + index buffer + index count bundle; the `.cpp` is a translation-unit stub. |
| `VertexBufferObjectBuilder.hpp`, `.cpp` | Creates a `VertexBufferObject` from a `Geometry` through `createVertexBuffer()` / `createIndexBuffer()`. |

## Notes

- `TextureArrayManager::version` increments on allocate/destroy; `renderer/StaticTextureSignature.hpp` uses it to force descriptor refreshes when handles are recycled.
- The five texture arrays and the material buffer are bound once per frame through `renderer/SceneDescriptorLayout`; renderers must not write those descriptors per frame.
- `StagingRingBuffer` serves one-shot async uploads and falls back to a dedicated staging buffer when the ring cannot satisfy a request; mesh streaming uses the per-slot staging pool in `../streaming/`.
