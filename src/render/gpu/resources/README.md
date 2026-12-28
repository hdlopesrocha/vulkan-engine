# `src/render/gpu/resources/`

Reusable GPU resource helpers built on `VulkanApp` and VMA. `Buffer` is the common handle bundle (buffer, memory, allocation and persistent map pointer); the managers here own the scene-wide texture arrays, the material palette, the hierarchical material-mixing tables and noise array, the sky uniform buffer and the one-shot staging ring. Mesh uploads for streaming use `../streaming/`; this folder covers the resources a renderer holds directly.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Buffer.hpp` | `VkBuffer` + `VkDeviceMemory` + `VmaAllocation` + mapped pointer, with offset-based `map()`. |
| `TextureImage.hpp` | Image, memory, view, allocation and mip count for one texture object. |
| `TextureTriple.hpp` | Source paths for one material's albedo/normal/bump (plus optional roughness/AO) textures. |
| `TextureArrayManager.hpp`, `.cpp` | Five `sampler2DArray` textures (albedo, normal, bump, roughness, AO), samplers, per-layer views/ImGui ids, layout tracking, versioning and allocation listeners. |
| `MaterialManager.hpp`, `.cpp` | Material palette SSBO plus the per-brush `{type,index}` image-source table; converts `MaterialProperties` to the shared `Material` layout and precomputes conservative secondary-SDF/pattern-offset Lipschitz bounds packed into its reserved `w` slots. Also owns the host-visible Surface Effects sidecar buffers (set 0 bindings 47/48: per-material `SurfaceEffectStackGpu` directory and flat `SurfaceEffectLayerGpu` pool). `SurfaceEffectStoragePlan` grows them in 256-stack / 1024-layer pages bounded by `maxStorageBufferRange`; `syncSurfaceEffects()` gates on revision+content hash, caches rejected revision+hash, preserves the last valid GPU state, allocates every required new buffer before publication on growth with `deviceWaitIdle()` before destroying the old generation, and otherwise writes only changed stack/layer runs plus removed-tail zeros. Dirty/generation/capacity/active counters drive descriptor refresh. Known limitation: incremental writes into the shared host-visible buffer have no explicit `HOST_WRITE -> SHADER_STORAGE_READ` barrier and no fence-based double-generation retirement. |
| `MaterialMixManager.hpp`, `.cpp` | GPU owner of the hierarchical material-mixing data: host-visible Material Group, Terrain Group Mixer, shared explicit-weight Texture Mixer and per-brush `MaterialMixRef` SSBOs plus the `NoiseTextureLibrary` array. Re-uploads only when `MaterialMixLibrary::revision()` changes. |
| `SkySphere.hpp`, `.cpp` | Packs and uploads the 1280-byte `SkyUniform` buffer (sky gradient, clouds incl. `cloudTint`, atmosphere incl. Phase 9 model/lighting/quality/local-fog/fog-map/precipitation parameters, celestial/physical Moon plus derived Moon appearance/illusion/refraction/halo/Moonlight fields from `setMoonRuntime`, dynamic snow, selectable aurora with sanitised `auroraType` (IFS compute texture or procedural patterns), atmospheric SDF blocks with configurable positioning and wind-position/organic-rotation toggles, and procedural ground flying-dust block with shared-wind drift); physical Moon angular radius stays derived from distance, `setMoonRuntime` stores the per-frame CPU `weather::MoonRuntime` used by every consumer, and `init()`/`update()` set `auroraFrame` from the app frame `% 3` for the 3-layer 256×256 IFS aurora texture. No geometry is owned here. |
| `StagingRingBuffer.hpp`, `.cpp` | VMA-backed host-visible ring with a free list, used by one-shot buffer uploads. |
| `VertexBufferObject.hpp`, `.cpp` | Vertex buffer + index buffer + index count bundle; the `.cpp` is a translation-unit stub. |
| `VertexBufferObjectBuilder.hpp`, `.cpp` | Creates a `VertexBufferObject` from a `Geometry` through `createVertexBuffer()` / `createIndexBuffer()`. |

## Notes

- `Buffer.hpp`, `TextureImage.hpp` and `StagingRingBuffer.hpp` store VMA handles through `src/render/gpu/core/VmaTypes.hpp`; only translation units that call the VMA API include `src/render/gpu/core/VmaConfig.hpp`.
- `TextureArrayManager::version` increments on allocate/destroy; `renderer/StaticTextureSignature.hpp` uses it to force descriptor refreshes when handles are recycled.
- The five texture arrays and the material buffer are bound once per frame through `renderer/SceneDescriptorLayout`; renderers must not write those descriptors per frame.
- `StagingRingBuffer` serves one-shot async uploads and falls back to a dedicated staging buffer when the ring cannot satisfy a request; mesh streaming uses the per-slot staging pool in `../streaming/`.

## Material-mixing data

`MaterialMixManager` is the only GPU-side owner of the data described in
[`../../materials/README.md`](../../materials/README.md). It packs three
host-visible SSBOs and the shared noise array:

| GPU data | SSBO record | Record size | Binding | Capacity |
|---|---|---|---|---|
| Material Groups (level 1) | `MaterialGroupGpu` | 192 B | set 0, binding 15 | `groupCount()` capacity, grow-only |
| Terrain Group Mixers (level 2) | `TerrainMixerGpu` | 144 B | set 0, binding 16 | `terrainMixerCount()` capacity, grow-only |
| Brush resolution table | `MaterialMixRefGpu` | 16 B | set 0, binding 17 | brush-table capacity, grow-only |
| Seamless noise slices | `NoiseTextureLibrary` | R8 `sampler2DArray` | set 0, binding 14 | 256×256 × 8 slices by default |

Nested records: `GroupMixerGpu` (64 B), `MaterialVariationGpu` (16 B) and
`TerrainGroupEntryGpu` (16 B); their owning headers and layouts are listed in
[`../ssbo/README.md`](../ssbo/README.md).

Invariants:

- The octree is never touched. `Vertex::brushIndex` stays one `int`; the
  `MaterialMixRefGpu` table resolves it to `Direct`, `Group` or `TerrainMix`.
- Buffers are sized by capacity and only grown. A mixer edit writes into the
  existing mapped buffers; adding groups/mixers/brushes can reallocate.
- `uploadIfDirty()` is a zero-write no-op while
  `MaterialMixLibrary::revision()` is unchanged.
- Capacity entries beyond the library count are zero-padded (groups/mixers) or
  filled with `Direct` self-references (brush table), so the shader can index
  the array without a range check.
- The manager holds the `NoiseTextureLibrary`; `SceneRenderer` binds the three
  buffers and the noise view through `renderer/SceneDescriptorLayout`, and
  `VegetationRenderer` reuses the same buffers for GPU placement.
- `initialize()` requires a live device and a `MaterialMixLibrary` that outlives
  the manager (`MyApp` owns both); `noise()` exposes the array for debug views.

`SkySphere::fillSkyUniform` also packs the thunderstorm/lightning and surface-water tail (`lightningColorFlash`, `lightningDirectionDistance`, `lightningParams`, `precipitationFx`, `surfaceWaterGrid/Layout/Visual/Weather`), fed from live `WeatherSystem` blocks and the `SurfaceWaterController` uniforms, the Phase 8 spatial-climate tail and the Phase 9 atmosphere/fog/precipitation tail (scale cloud raymarch/light steps by `AtmosphereQualityProfile`, multiply cloud-tier coverages by `PrecipitationSettings::cloudCoverage` and darken `cloudTint` by `cloudDarkness`, pack model/lighting/quality/local-fog/fog-map/precipitation parameters; `setAtmosphereFogMap()` supplies the optional valid `AtmosphereFogMap` used for map origin/inv-size and climate coverage/mean temperature).
