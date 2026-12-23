# `src/render/passes/sdf/` API

Generic GPU-driven SDF renderer: one proxy-cube instanced draw per container,
with per-frame slot buffers, offscreen targets, lava/smoke effect state and the
merged SDF-repetition vegetation scene.

## Classes

### `SdfRenderer` (`SdfRenderer.hpp`) — public `Renderer`

Owns the proxy-cube pipelines (generic + surface variant), per-frame slot
buffers/descriptor sets, profile counters, lava/smoke/text scene state, the
per-slot glyph atlas and the offscreen color/depth targets.

- `enum class RenderMode : uint32_t { Surface = 0, Volume = 1, Emissive = 2, Transparent = 3 }`
- `SdfRenderer()` / `~SdfRenderer() override`
- `void init(VulkanApp* app)`
- `void cleanup(VulkanApp* app) override`
- `static constexpr uint32_t SDF_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` / `void destroyRenderTargets(VulkanApp* app)`
- `VkImageView getSdfColorView(uint32_t frameIndex) const` / `VkImageView getSdfDepthView(uint32_t frameIndex) const`
- `VkImage getSdfColorImage(uint32_t frameIndex) const` / `VkImage getSdfDepthImage(uint32_t frameIndex) const`
- `VkImageLayout getSdfColorLayout(uint32_t frameIndex) const` / `VkImageLayout getSdfDepthLayout(uint32_t frameIndex) const`
- `void setSdfColorLayout(uint32_t frameIndex, VkImageLayout l)` / `void setSdfDepthLayout(uint32_t frameIndex, VkImageLayout l)`
- `const sdf_gpu::SdfScene& exportScene() const` — read-only CPU mirror of the merged effect scene for exporters; render-thread use.
- `static constexpr size_t kMaxLavaPerChunk = 12` / `kMaxLavaAnchors = 2048`
- `void ingestLavaAnchors(uintptr_t nid, std::span<const LavaAnchor> anchors)` — replace one chunk's flame anchors from its brush-4 surface SDFs; an empty span removes them. `LavaAnchor` is defined in `../../LavaAnchor.hpp`.
- `void removeLavaChunk(uintptr_t nid)` / `void clearLava()`
- `bool rebuildLavaIfDirty()` — rebuild the fire scene from collected anchors, coalescing per-chunk ingests into at most one flatten per frame; returns true when a rebuild was staged.
- `void setLavaDensity(float d)` — flames per m² at ingest (default 1 per 10000 m²); applies to newly streamed chunks.
- `void setLavaScale(float s)`
- `void setLavaSpikiness(float s)` / `void setLavaTipRadius(float r)` / `void setLavaBaseRadius(float r)` / `void setLavaHeight(float h)` / `void setLavaSpikeFreq(float f)` / `void setLavaFlameDensity(float d)` — flame shape/taper/density; applied at the next scene rebuild.
- `void setRaycastPixelSize(int px)` — one SDF ray per N×N screen-pixel block (1 = full resolution); streams through the params UBO.
- `void setRayMarchingEnabled(bool on)` — master gate; when off the pass clears its targets without drawing. Atomic, safe across frame and async tasks.
- `void setOcclusionViewProj(const glm::mat4& vp)` — latest view-projection for the CPU screen-overlap gate on the solid-depth preload copy.
- `void ensureSmokeScene()` — (re)build the static smoke scene; the caller holds the scene lock and then refreshes the merged scene.
- `void setSmokeEnabled(bool e)`
- `void setSmokePosition(const glm::vec3& p)` / `void setSmokeScale(float r)`
- `void setSmokeGrowthDuration(float s)` / `void setSmokeLoopDuration(float s)` / `void setSmokeDissipation(float d)`
- `void setSmokeNoiseScale(float s)` / `void setSmokeNoiseStrength(float s)` / `void setSmokeNoiseWarp(float s)`
- `void setSmokeWind(float speed, float angleDeg)`
- `void setSmokeDensityScale(float s)` / `void setSmokeDensity(float d)` / `void setSmokeAbsorption(float a)` / `void setSmokeScattering(float s)`
- `void setSmokeTunnel(float strength, float falloff)`
- `void setSmokeWake(float strength, float radius, float expansion, float length, float dissipation)`
- `void setSmokeShock(float radius, float strength, float rippleAmp, float rippleFreq)`
- `void setSmokeTurbulence(float scale, float strength, float speed)`
- `void setSmokeShadow(int samples, float strength)` / `void setSmokeHeatStrength(float strength)`
- `void setSmokeColor(const glm::vec3& rgb)` — smoke tint; streams through the smoke SSBO, no scene rebuild.
- `void setSmokeShape(int shape)` — 0 = cloud, 1 = sphere, 2 = cube; streams through the smoke SSBO.
- `void setSmokeRotation(float yawDeg, float pitchDeg, float rollDeg)`
- `void applySmokeEffectConfig(const SdfSmokeConfig& smoke, const SdfBulletConfig& bullet)` — apply a complete smoke+bullet configuration through the clamped setters (scene rebuilds + smoke SSBO refresh); used by Animation Studio effect tracks and `AnimationEngineSnapshot::restore()` so Main defaults stay smoke-free.
- `void setBulletDefaults(float radiusStart, float radiusEnd, float speed, float length, float angleDeg, float loopDuration)`
- `void setAutoFire(bool on)`
- `void setBulletGold(const glm::vec3& deep, const glm::vec3& bright, float specPower, float specStrength, float fresnelBoost, float warmFloor, float patternScale, float normalDistort)`
- `void fireBullet(float angleDeg)` / `void clearBullets()` / `uint32_t bulletSlotsUsed() const`
- `void setSmokeDebug(uint32_t v)` — smoke debug view (upper nibble of debug flags); fire views are preserved.
- `void updateParams(float timeSec, uint32_t frameIndex)` — fill and stream this frame's `SdfParamsUBO`.
- `void setFrame(uint32_t frame)` — set the unmodded frame index and the slot as `frame % SDF_FRAMES`.
- `void refreshFrameBindings(uint32_t frameIdx)` — rewrite the per-slot depth bindings (bindings 7/9) before any command buffer binds the SDF set for that frame.
- `void setRenderMode(RenderMode mode)` / `void setDebugFlags(uint32_t flags)`
- `void setVegetationScene(sdf_gpu::SdfScene scene)` — main-thread replacement of the dedicated SDF vegetation/turf scene (`SDF_PRIM_GRASS`, `SDF_PRIM_LEAF_CLUSTER` and/or `SDF_PRIM_PITCH_GRASS` instances); takes the scene mutex, stores `vegetationScene_`, refreshes the merged scene (`lava + smoke + vegetation + text`), and marks every frame slot dirty so the next `prepareCull()` uploads it.
- `void clearVegetationScene()` — clears `vegetationScene_` and refreshes the merged scene; early-out when already empty.
- `size_t vegetationInstanceCount() const` — instance count in `vegetationScene_` (scene-mutex guarded).
- `bool hasVegetationContent() const` — atomic `vegetationMarching_` gate, true when the vegetation scene has containers. Vegetation containers enable the generic SDF march even when `rayMarchingEnabled_` is off (like text), while `render()` still requires `enabled`, valid pipeline/buffers and `instanceCount > 0`.
- `void setMaxSteps(int steps)` / `void setSmokeSamples(int n)` — march-tier setters; dedupe unchanged values and mark all param slots dirty.
- `void setSceneDepth(VkImageView view, VkImageLayout layout, VkImage image = VK_NULL_HANDLE, uint32_t width = 0, uint32_t height = 0)` — external solid depth for occlusion and for the depth preload copy; descriptors refresh only when the view changes.
- `void setWaterDepth(VkImageView view, VkImageLayout layout, bool enabled)` — rasterized water-surface depth for the march exit clamp; `enabled` must be false when no valid water geometry depth exists this frame.
- `void prepareCull(VkCommandBuffer cmd)` — upload pending slot data and record the Sync2 host/transfer→shader barriers; outside a render pass, before `render()`.
- `void render(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet mainDescriptorSet, uint32_t frameIdx, bool enabled = true)` — proxy-cube instanced draw to this frame's offscreen targets; leaves them `SHADER_READ_ONLY_OPTIMAL` for the composite.
- `const SdfStats& getStats() const` / `uint32_t getContainerCount() const`
- `void readProfile(uint32_t frameIdx)` — copy the slot's last completed GPU counters into the snapshot returned by `getStats()`; frame-thread call.
- `void setProfileCounters(bool on)` / `bool profileCountersSupported() const` — shader counter gate; unsupported when the device lacks fragment stores/atomics.
- `SdfEffectConfig& config()` / `const SdfEffectConfig& config() const` — shared effect tuning used by the renderer and widgets.
- `text::TextObject& textObject()` / `const text::TextObject& textObject() const` — live font-to-SDF text object (config, cache, scene, atlas).
- `void applyText()` — marks the text object dirty, rebuilds its glyph SDFs/layout and re-merges the text scene with lava/smoke. Main thread.
- Private: `void rebuildTextLocked()`, `void ensureGlyphAtlasSlot(uint32_t slot, uint32_t width, uint32_t height)`, `void createGlyphAtlasPlaceholder(uint32_t slot)`.
- `std::atomic<bool> textMarching_` forces the SDF pass to march when text is enabled even if `setRayMarchingEnabled(false)` is set.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `SdfRenderer::RenderMode` | `SdfRenderer.hpp` | `Surface = 0`, `Volume = 1`, `Emissive = 2`, `Transparent = 3` | All modes share traversal; only shading changes. Surface/Transparent prefer the surface pipeline variant. |
| `SdfFrameSlot` | `SdfFrameSlot.hpp` | Staging `instance`, `definition`, `material`, `container`, `gridCell`, `gridIndex`, `glyph`; device-local `gpuInstance`, `gpuDefinition`, `gpuMaterial`, `gpuContainer`, `gpuGridCell`, `gpuGridIndex`, `gpuGlyph`; `params`, `smoke`; glyph atlas `glyphAtlasStaging`, `glyphAtlasStagingSize`, `glyphAtlasImage`, `glyphAtlasAllocation`, `glyphAtlasView`, `glyphAtlasLayout`, `glyphAtlasWidth`, `glyphAtlasHeight`, `glyphAtlasRevision`, `glyphAtlasCopyPending`; capacities `instanceCap`, `definitionCap`, `materialCap`, `containerCap`, `gridCellCap`, `gridIndexCap`, `glyphCap` | One slot per frame in flight; every buffer/image a draw reads is slot-local. Staging buffers are `TRANSFER_SRC`, `gpu*` twins are `TRANSFER_DST | STORAGE`, `params`/`smoke` stay host-visible. The atlas image is `R16_UNORM`, sampled from `SHADER_READ_ONLY_OPTIMAL`. |

## Free functions

None. GPU-layout structs (`SdfScene`, `SdfDefinition`, `SdfInstance`,
`SdfMaterial`, `SdfContainer`, `SdfGridCell`, `SdfParamsUBO`,
`SmokeFragBullet`, `SdfStats`, `SdfEffectConfig`) live under `src/geometry/sdf/types/` and
`src/render/gpu/ubo/`; their GLSL twins live under `shaders/types/`.

## Contracts

- **Effect defaults and ownership** — `SdfSmokeConfig::enabled` and `SdfBulletConfig::autoFire` default to false, so the Main scene renders without smoke/bullet effects. Animation Studio sequences opt in through `effects.smoke.*`/`effects.bullet.*` tracks (or the Bullet Animation preset); `applySmokeEffectConfig()` applies/restores the full effect state.
- **Frame-slot isolation** — scene vectors exist twice per slot (staging source plus device-local march twin), so rewriting frame N cannot race a draw still reading N-1/N-2. Large arrays are staged and copied; only the tiny params/smoke blocks are written directly.
- **Descriptor discipline** — each slot's set is rewritten only when one of its buffers is (re)allocated or the scene-depth view changes, never blindly per frame. `refreshFrameBindings()` must run before any command buffer binds the set for that frame (`vkUpdateDescriptorSets` is illegal while a pending CB references it).
- **Recording order** — `prepareCull()` outside a render pass, before `render()`; `render()` ends the targets `SHADER_READ_ONLY_OPTIMAL` for `PostProcessRenderer`.
- **Target initialization** — `createRenderTargets()` synchronously clears every slot color/depth image to transparent black/depth 1.0 and leaves both in `SHADER_READ_ONLY_OPTIMAL` (layouts tracked), so an elided SDF task cannot expose stale GPU memory to the composite.
- **Pipeline variants** — the generic `SdfRenderer.frag` and the surface variant (`SdfRendererSurface.frag`, `-DSDF_VARIANT=1`) share the vertex module, descriptor layout and pipeline layout. Surface/Transparent use the variant when its SPIR-V exists and fall back to the generic pipeline otherwise.
- **Lava collection** — anchors are collected per chunk from published brush-4 geometry/SDFs on the main thread and coalesced into one rebuild per frame; replace/remove semantics keep edits and deletions consistent.
- **Text** — `TextObject` produces one container + instance per glyph and one record per unique glyph. `refreshMergedLocked()` merges lava + smoke + vegetation + text (glyph indices remapped). The atlas is uploaded per slot when `SdfGlyphAtlas::revision` changes; text containers skip the smoke march dither (`SDF_CONTAINER_TEXT`) and shade opaquely in every render mode.
- **SDF vegetation** — `setVegetationScene()`/`clearVegetationScene()` own `vegetationScene_`; `refreshMergedLocked()` updates the `vegetationMarching_` atomic from its container list. In `SdfRenderer.frag`, `Perlin.glsl`, `WindField.glsl`, `SdfVegetation.glsl` and `SdfPitchGrass.glsl` are included after the glyph declarations; `sdfResolveVegetationWind()` samples `windSVF(inst.position, time)` once per candidate instance, converts to local XZ direction (`transpose(R)`) and clamps `speed * gain` to the per-primitive lean (Grass/Leaf `params1.x/y`; PitchGrass packed `params1.w`), cached in a 4-slot per-ray cache for march samples and resolved once for normal taps. `SDF_PRIM_GRASS` evaluates `sdGrassPatch()`, `SDF_PRIM_LEAF_CLUSTER` evaluates `sdLeafCluster()` and `SDF_PRIM_PITCH_GRASS` evaluates `sdPitchGrassPatch()`; all are opaque (`vegSolid`) surfaces in every render mode even when the generic pass runs in Volume mode, and shade with `sdfVegGrassColor()`/`sdfVegLeafColor()`/`sdfVegPitchGrassColor()` (grass dark-root to sunlit-tip gradient, leaf colours, pitch stripes/markings/wear with roughness-aware specular). Pitch slices use a blade-radius-tied hit epsilon, matching normal epsilon and 1 mm step floor so 3-5 mm blades are not skipped by the global fire/smoke settings; pitch containers reuse `SDF_CONTAINER_TEXT` to skip the smoke dither. The CPU scene builders are `app::SdfVegetationSceneBuilder` (grass patch grid from biome samples, leaf clusters from `LayerFoliage` clusters and `sceneConfiguration.leafCanopies`, football pitch via `buildFootballPitchScene()` from `sceneConfiguration.pitchGrass`) and `SdfPitchGrass` (packing, analytic markings, deterministic scene build).
- **Related API** — [`../API.md`](../API.md), [`../post/API.md`](../post/API.md), [`../brush/API.md`](../brush/API.md); GLSL interface mirrored in [`../../../shaders/types/`](../../../shaders/types/) and [`../../../shaders/includes/sdf/`](../../../shaders/includes/sdf/); overview in [`README.md`](README.md).
