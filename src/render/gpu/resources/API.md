# `src/render/gpu/resources/` API

Reusable GPU resource bundles and managers for buffers, texture arrays, materials, hierarchical material mixing, sky uniforms and one-shot staging uploads.

## Classes

### `TextureArrayManager` (`TextureArrayManager.hpp`)

Owns the five scene-wide `sampler2DArray` textures (albedo, normal, bump, roughness, AO), their samplers, per-layer views/ImGui ids, layout tracking and allocation listeners.

- `TextureArrayManager() = default`.
- `uint32_t getVersion() const` — returns `version`; incremented whenever GPU resources are (re)allocated or destroyed.
- `int addAllocationListener(std::function<void()> cb)` — registers a callback, returns a listener id `>= 0`.
- `void removeAllocationListener(int listenerId)`.
- `void releaseLayerViews(VulkanApp* app)` — releases per-layer 2D views and ImGui descriptors via `deferDestroyUntilAllPending`; does not notify listeners.
- `void recreate(VulkanApp* app, uint32_t layers, uint32_t w, uint32_t h)` — replaces the five arrays and notifies listeners once; content re-upload is the caller's job.
- `void logMemoryUtilization(const char* name) const` — logs committed vs. initialized layers/bytes.
- `size_t loadTriples(VulkanApp* app, const std::vector<TextureTriple>& triples, const std::atomic<bool>* cancel = nullptr)` — decodes and uploads triples into layers, returning the number of layers completed; `cancel` stops new batches.
- `void invalidateImGuiDescriptors()` — drops cached ImGui descriptors; the next `getImTexture()` recreates them.
- `ImTextureID getImTexture(size_t layer, int map)`; `ImTextureID getImTextureAlpha(size_t layer, int map)` — `map` is `0=albedo, 1=normal, 2=bump, 3=roughness, 4=ao`.
- `bool isLayerInitialized(uint32_t layer) const`; `void setLayerInitialized(uint32_t layer, bool v = true)`.
- `void allocate(uint32_t layers, uint32_t w, uint32_t h, VulkanApp* app)`.
- `VkImageLayout getLayerLayout(int map, uint32_t layer) const`; `void setLayerLayout(int map, uint32_t layer, VkImageLayout layout)`.

Public state: `uint32_t layerAmount`, `width`, `height`; `TextureImage albedoArray`, `normalArray`, `bumpArray`, `roughnessArray`, `aoArray`; `VkSampler albedoSampler`, `normalSampler`, `bumpSampler`, `roughnessSampler`, `aoSampler`; `uint currentLayer`; `VulkanApp* appPtr`; per-layer `std::vector<VkImageView>` and `std::vector<ImTextureID>` for each map; `std::vector<char> layerInitialized`; per-map `std::vector<VkImageLayout>`; `uint32_t version`.

### `MaterialManager` (`MaterialManager.hpp`)

Owns the material-palette storage buffer and the per-brush `{type, index}` image-source table; converts `MaterialProperties` into the shared `Material` GPU layout.

- `MaterialManager() = default`; `~MaterialManager() = default`.
- `void allocate(size_t count, VulkanApp* app)` — allocates `count * sizeof(Material)` and zero-initializes it; throws `std::runtime_error` when `app` is null.
- `void update(size_t index, const MaterialProperties& mat, VulkanApp* app)` — packs one material and writes it at `index`; throws `std::out_of_range` past `materialCount`. `toGPU()` also precomputes the conservative secondary-SDF and scalar-pattern-displacement Lipschitz bounds (Voronoi cells/primitive `1`, solid `2·scale/repeat`, noise/scale pattern/gradient/smoothstep formulas, blend ramp `1 + 4·repeat·L_t`, with a 0.1% float margin) and stores them in the reserved `Material::patternTargetShapeParams.w` / `patternOptionsParams.w` slots (`MaterialPatternNamed::secondaryCsgLip` / `patternDisplacementLip`).
- `void allocateBrushMap(size_t count, VulkanApp* app)` — allocates one `glm::uvec2` per brush.
- `void updateBrushMap(size_t index, const BrushImage& image, VulkanApp* app)` — writes `{image.type, image.index}`; throws `std::out_of_range` past `brushMapCount`.
- `Buffer& getBrushMapBuffer()`; `size_t brushMapEntryCount() const`.
- `void allocateSurfaceEffects(size_t count, VulkanApp* app)` — plans initial capacities with `SurfaceEffectStoragePlan::initial(count, maxStorageBufferRange)` (256-stack pages with minimum 2 pages; 1024-layer pages with minimum 1 page), rejects counts over device storage range (`std::out_of_range`), allocates zero-filled host-visible/coherent stack directory and layer pool buffers (`SHADER_DEVICE_ADDRESS_BIT` when descriptor buffers are enabled), resets committed/rejected revision+hash state, marks buffers dirty and increments generation/revision.
- `bool syncSurfaceEffects(const SurfaceEffectStore& store, VulkanApp* app)` — skips when both `store.revision == lastCommittedRevision_` and `store.contentHash() == lastCommittedHash_`; re-skips a previously rejected revision+hash preserving the error. Otherwise packs deterministically through `SurfaceEffectGpuPack::packAll()` with device-range-derived `SurfaceEffectPackLimits` (113 definition / 8 entry graphs), plans growth with `SurfaceEffectStoragePlan::planGrowth()`, and on growth allocates any new buffers before publication (old buffers preserved on allocation failure), zeroes and fully populates the new generation, calls `deviceWaitIdle()`, swaps/destroys grown buffers, marks dirty and increments `surfaceEffectGeneration_`. Without growth it writes only changed stack records and changed layer ranges plus removed-tail zeros. Updates active-stack/layer/geometry counters, clears rejected state, increments `surfaceEffectRevision()`. Any failure caches rejected revision+hash, records `surfaceEffectError()`, returns false and preserves the last valid GPU state.
- `Buffer& getSurfaceEffectStackBuffer()`, `Buffer& getSurfaceEffectLayerBuffer()`; `size_t surfaceEffectStackBufferSize() const`, `surfaceEffectLayerBufferSize() const`; `size_t surfaceEffectMaterialStackCount() const`; `size_t surfaceEffectStackCapacity() const`, `surfaceEffectLayerCapacity() const`; `uint64_t surfaceEffectRevision() const`, `surfaceEffectGeneration() const`, `surfaceEffectCommittedRevision() const`, `surfaceEffectRejectedRevision() const`; `bool surfaceEffectHasRejectedState() const`, `surfaceEffectBuffersDirty() const`, `clearSurfaceEffectBuffersDirty()`; `uint32_t surfaceEffectActiveMaterialCount() const`, `surfaceEffectActiveLayerCount() const`, `surfaceEffectGeometryLayerCount() const`; `const std::string& surfaceEffectError() const`.
- Surface Effects limitations: incremental writes mutate the shared host-visible buffer across frames in flight with no explicit `HOST_WRITE -> SHADER_STORAGE_READ` barrier and no fence-based retirement/double generation; growth is a major `deviceWaitIdle()` rebuild. The dirty flag drives classic descriptor-set, descriptor-buffer mirror and scene-view refreshes in `MyApp::preRenderPass()`.
- `Buffer& getBuffer()`; `size_t bufferSize() const`.

`MaterialProperties` is defined in the repository-root `src/core/types/MaterialProperties.hpp`; `BrushImage` comes from `src/core/types/BrushImage.hpp` (included directly).

### `MaterialMixManager` (`MaterialMixManager.hpp`)

GPU owner of the hierarchical material-mixing data: Material Group records, Terrain Group Mixer records, shared explicit-weight Texture Mixer records, the per-brush `MaterialMixRef` table and the shared `NoiseTextureLibrary`. All SSBOs are host-visible and capacity-sized.

- `MaterialMixManager() = default`; `~MaterialMixManager() = default`.
- `void initialize(VulkanApp* app, const MaterialMixLibrary& library)` — creates the noise array (`256×256`, 8 slices by default), sizes the four SSBOs for the current library counts, then uploads once. Throws `std::runtime_error` when `app` is null.
- `void uploadIfDirty(VulkanApp* app, const MaterialMixLibrary& library)` — no-op unless `library.revision()` differs from the last uploaded revision; grows capacity when counts increased and rebuilds the mapped records.
- `bool ready() const` — set after `initialize`.
- `Buffer& groupBuffer()`, `Buffer& terrainMixerBuffer()`, `Buffer& mixRefBuffer()`, `Buffer& textureMixerBuffer()` — host-visible `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT` buffers (plus `SHADER_DEVICE_ADDRESS_BIT` when descriptor buffers are enabled).
- `size_t groupBufferSize() const`, `size_t terrainMixerBufferSize() const`, `size_t mixRefBufferSize() const`, `size_t textureMixerBufferSize() const` — byte sizes.
- `NoiseTextureLibrary& noise()`, `const NoiseTextureLibrary& noise() const`.
- `size_t groupCount() const`, `size_t terrainMixerCount() const`, `size_t textureMixerCount() const` — buffer capacities, not the live library counts.
- Private `void ensureCapacity(VulkanApp* app, size_t groups, size_t terrainMixers, size_t refs, size_t textureMixers)` and `void buildAndUpload(VulkanApp* app, const MaterialMixLibrary& library)`.

### `SkySphere` (`SkySphere.hpp`)

Packs and uploads the 1280-byte `SkyUniform` buffer (sky gradient, clouds incl. `cloudTint`, atmosphere incl. Phase 9 model/lighting/quality/local-fog/fog-map/precipitation parameters, celestial/physical Moon, derived Moon appearance/illusion/refraction/halo/Moonlight, dynamic snow, selectable aurora, atmospheric SDF, ground flying-dust, spatial-climate and thunderstorm/surface-water blocks); owns no geometry.

- `explicit SkySphere()`; `~SkySphere()`. `void setMoonRuntime(const weather::MoonRuntime& runtime)` stores the current derived lunar state. `void setAtmosphereFogMap(const AtmosphereFogMap* map)` stores the optional borrowed climate terrain/fog map (null disables local fog and leaves `atmosphereFogMap.x = 0`). `fillSkyUniform` writes `volumetricShadowSteps = 0` when `AtmosphereSettings::raysEnabled` is false, which disables the post-pass ray quadrature without touching analytic fog; otherwise the tier budget from `AtmosphereQualityProfile` (Low 1, Medium 2, High 4, Ultra 6) is combined with a positive `AtmosphereSettings::volumetricSteps` override and clamped 1..8. It scales cloud `raymarchSteps` (clamped 4..24) by `cloudRaymarchScale`, clamps `lightSteps` to the tier cap, multiplies low/mid/high coverages by `PrecipitationSettings::cloudCoverage` (clamped 0..2.5) and darkens `cloudTint` by `1 - 0.45 * cloudDarkness` (clamped 0..1); it packs `atmosphereModel` (physical model flag, absorption, multiScattering, skyExposure), `atmosphereLighting` (sunAttenuation, ambientSkyLight), `atmosphereQualityParams` (quality tier, local-fog taps, precipitation density scale), `atmosphereFog` (local density scaled by `density / 4e-5` clamped 0..8, local height, local range, wind response), `atmosphereFogMap`/`atmosphereFogMapRect` when a valid fog map is attached (origin X/Z, inv sizes, climate coverage or −1, mean temperature or 12 °C), and `precipitationParams` from `PrecipitationSettings` (drop size 0.2..4, wind strength, visibility scale 0.05..1, wind direction radians). It sanitises and packs `SkySettings::aurora` into the aurora block (disabled when `!enabled || intensity <= 0`), clamping and packing `auroraType` from `AuroraSettings::type` (0..`kAuroraTypeCount - 1`; IFS texture path vs procedural types 1..4), the compute-driven IFS fields `auroraCoverage`/`auroraTwist`/`auroraIterations`/`auroraGlow` and `auroraTime` taken from `setCloudTime`. `init()` and `update()` then set `auroraFrame = static_cast<float>(app->getCurrentFrame() % 3)` (and `invScreenSize`) after `fillSkyUniform`, selecting the per-frame layer of the 3-layer 256×256 RGBA32F IFS aurora texture array sampled at binding 33 (4 coincident sample chains per bin; resolve normalises by `samples * AURORA_CHAINS`, applies 3×3 smoothing blended 0.4 raw + 0.6 smoothed before coverage/sqrt shaping and a 5×5 separable Gaussian glow). When `AtmosphereSettings` are attached it also packs `AtmosphereSettings::atmosphericSdf` into the twelve `atmSdf*` `vec4` fields even if `AtmosphereSettings::enabled` is false (the atmospheric SDF has its own master gate), clamping ranges (`positionMode` 0..2, `fbmFrequency` 0.01..8, `fbmOctaves` 1..8 in `atmSdfExtras` xyzw = seed/positionMode/fbmFrequency/fbmOctaves), packing `windDrivenPositions`/`organicRotation` as 0/1 in `atmSdfMotion.xy`, the surface mode/brush index in `atmSdfMotion.zw` (brush clamped 0..255), the mask mode/frequency/octaves/threshold in `atmSdfMask` and minimum scale in `atmSdfMaskParams.x` (clamped ranges: mask mode 0..2, frequency 0.001..4, octaves 1..8, threshold 0..1, min scale 0.05..1), computing the conservative `boundRadius()`, packing the yaw/pitch/roll quaternion via `Transformation::getRotation` and matching the brush `params0`/`params1` primitive conventions by `sdfType`; with no attached settings the block stays zero/disabled. The ground flying-dust fields default zero/disabled; when `DustSettings` are attached it sanitises and packs them into `dustMode` (enabled 0/1, clamp steps 8..64, max distance >= 1, baseHeight), `dustShape` (height >= 0.1, clamp coverage 0..1, noiseScale >= 1e-5, clamp octaves 1..6), `dustWarp` (clamp domainWarp 0..4, turbulence 0..1, windResponse 0..4, speed 0..5), `dustMaterial` (density >= 0, brightness >= 0, zw 0) and `dustColor` (rgb >= 0, w 0). `dustWind` is always set to `(dustWindDrift, 0, 0)` from the member regardless of the settings pointer. When a per-frame `weather::MoonRuntime` was supplied through `setMoonRuntime()`, the appended Moon block is packed from it (`moonApparentDirection`, `moonApparentMagnification`, illusion/atmosphere/halo params, Moonlight radiance/active, illuminated fraction/phase factor, shadow enable/softness, physical/apparent diameter, transmittance); without one a defensive fallback is derived from the Moon settings. `moonDirection`/`moonAngularRadius` remain the physical values; the apparent fields drive only the sky disc/halo. `SKY_SIG_SIZE` (192 floats) in `MyApp` includes all Moon inputs so the equirect probe refreshes when they change.
- `void init(VulkanApp* app, SkySettings& settings, VkDescriptorSet descriptorSet)` — creates the sky buffer and writes it at binding 6 when `descriptorSet` is valid; sets `invScreenSize` and `auroraFrame` from `app` (frame `% 3`).
- `void setCloudSettings(CloudSettings* clouds)`; `void setAtmosphereSettings(AtmosphereSettings* atmosphere)`; `void setSnowSettings(weather::SnowSettings* snow)`; `void setDustSettings(weather::DustSettings* dust)`.
- `void setWeatherEffects(const weather::PrecipitationSettings* precip, const weather::LightningRuntime* lightning)`; `void setSurfaceWaterParams(const glm::vec4& grid, const glm::vec4& layout, const glm::vec4& visual, const glm::vec4& weather)` — pack the SkyUniform tail (lightning color/direction/params, precipitationFx, precipitationParams from `PrecipitationSettings`, surface-water grid/layout/visual/weather).
- `void setStarMapAvailable(bool available)`; `void setMoonTexturesAvailable(bool available)` — fallback gates for the star photo and real lunar maps.
- `void setCloudTime(float t)`; `void setCloudWindDrift(const glm::vec2& d)`; `void setDustWindDrift(const glm::vec2& d)` (host-integrated shared-wind drift in world metres, packed into `dustWind`); `void setCloudsEnabled(bool e)`; `void setRaycastPixelSize(int px)` (clamped to `[1, 8]`); `void setStarMapAvailable(bool available)`.
- `void writeDescriptorSet(VulkanApp* app, VkDescriptorSet descriptorSet)` — writes the buffer at binding 6 of another set.
- `void update(VulkanApp* app)` — repacks the UBO from the attached settings and refreshes `invScreenSize`/`auroraFrame` (frame `% 3`); no-op before `init()`.
- `Buffer getBuffer() const` (current frame slot; the SkyUniform buffer is triple-buffered per frame slot with `getBufferForFrame(frame)` and `writeDescriptorSetForFrame(...)`); `void cleanup()`.

### `StagingRingBuffer` (`StagingRingBuffer.hpp`)

VMA-backed host-visible ring with a free list, used by one-shot buffer uploads.

- `StagingRingBuffer() = default`; `~StagingRingBuffer() = default`.
- `void init(VmaAllocator vmaAllocator, VkDeviceSize size = 4 * 1024 * 1024)` — creates the mapped `TRANSFER_SRC` ring; throws `std::runtime_error` on VMA failure.
- `void cleanup()`.
- `Allocation allocate(VkDeviceSize size)` — 16-byte-aligned block; returns a default `Allocation` when the ring cannot satisfy the request.
- `void release(Allocation& alloc)` — returns the block to the free list and merges neighbours; sets `alloc.released`.
- `VkBuffer buffer() const`.

### `VertexBufferObjectBuilder` (`VertexBufferObjectBuilder.hpp`)

- `static VertexBufferObject create(VulkanApp* app, const Geometry& model)` — uploads `model.vertices`/`model.indices` and sets `indexCount`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `Buffer` | `Buffer.hpp` | `VkBuffer buffer`; `VkDeviceMemory memory`; `VmaAllocation allocation`; `void* mappedData` | Common handle bundle. `void* map(VkDeviceSize offset = 0) const` returns `mappedData + offset` or null; `void unmap() const` is a no-op for VMA persistent mapping. |
| `TextureImage` | `TextureImage.hpp` | `VkImage image`; `VkDeviceMemory memory`; `VkImageView view`; `VmaAllocation allocation`; `uint32_t mipLevels = 1` | One texture object. |
| `TextureTriple` | `TextureTriple.hpp` | `const char* albedo`; `const char* normal`; `const char* bump`; `const char* roughness = nullptr`; `const char* ao = nullptr` | Source paths for one material's texture set. |
| `VertexBufferObject` | `VertexBufferObject.hpp` | `Buffer vertexBuffer`; `Buffer indexBuffer`; `uint32_t indexCount = 0` | Vertex + index buffer + draw count. |
| `StagingRingBuffer::Allocation` | `StagingRingBuffer.hpp` | `VkDeviceSize offset = 0`, `size = 0`; `void* mappedPtr = nullptr`; `bool released = false` | One acquired ring block. |
| `MaterialGroupGpu` | `../ssbo/MaterialGroupGpu.hpp` | `GroupMixerGpu mixer`; `MaterialVariationGpu variations[4]`; `glm::uvec4 counts`; `glm::vec4 params`; `glm::vec4 vegetation`; `glm::vec4 vegetationTint` | 192 B, set 0 binding 15; `counts.x` = variation count, `params.x` = variationInfluence, `params.y` = textureScale, `vegetation` = `{grass, bush, ground, tree}`. |
| `TerrainMixerGpu` | `../ssbo/TerrainMixerGpu.hpp` | `GroupMixerGpu mixer`; `TerrainGroupEntryGpu groups[4]`; `glm::uvec4 counts` | 144 B, set 0 binding 16; `counts.x` = participating group count. |
| `MaterialMixRefGpu` | `../ssbo/MaterialMixRefGpu.hpp` | `uint32_t mode`, `index`, `primary`, `flags` | 16 B per brush, set 0 binding 17; mirrors `MaterialMixMode` (0 direct, 1 group, 2 terrain mix). |

## Free functions

- `void convertSRGB8ToLinearInPlace(unsigned char* data, size_t pixelCount)` (`TextureArrayManager.hpp`) — converts in-place 8-bit RGBA sRGB values to linear 8-bit values.

## Contracts

- `TextureArrayManager::version` increments on allocate/destroy; `renderer/StaticTextureSignature.hpp` uses it to force descriptor refreshes when handles are recycled.
- The five texture arrays and the material buffer are bound once per frame through `renderer/SceneDescriptorLayout`; renderers must not rewrite those descriptors per frame.
- `StagingRingBuffer` serves one-shot async uploads and returns an empty allocation when the ring is full; mesh streaming uses the per-slot staging pool in `../streaming/`.
- `MaterialMixManager` is the only GPU-side owner of the material-mixing tables and noise array. Counts are buffer capacities, not live library counts; buffers grow only, and `uploadIfDirty()` performs no writes while the library revision is unchanged. The octree stays untouched: `Vertex::brushIndex` is still one `int` resolved through `MaterialMixRefGpu` (binding 17). The six mirror records are documented in [`../ssbo/API.md`](../ssbo/API.md).
- Buffers created through `VulkanApp::createBuffer()` are registered with `VulkanResourceManager`; managers here clear local handles and let the resource manager destroy GPU memory.
- `MaterialManager` Surface Effects storage spans 256/1024-entry pages (`SurfaceEffectStoragePlan`) and defaults to a 65,536-stack/65,536-layer packer ceiling that is further clamped to `maxStorageBufferRange`; rejected packs never alter the active generation. See [`../../../geometry/materials/API.md`](../../../geometry/materials/API.md) for `SurfaceEffectStoragePlan` and packer contracts.
- Related APIs: [`../core/API.md`](../core/API.md), [`../streaming/API.md`](../streaming/API.md), [`../ubo/API.md`](../ubo/API.md), [`../ssbo/API.md`](../ssbo/API.md), [`../renderer/README.md`](../renderer/README.md).
