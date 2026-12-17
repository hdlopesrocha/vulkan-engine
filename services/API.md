# `services/` API

Engine services that own GPU pipelines or heavier CPU subsystems: texture generation, precomputed mixing noise, video decode, impostors, audio analysis, GPU octree topology and water-droplet physics.

## Classes

### `Service` (`Service.hpp`)
Minimal service lifecycle interface.
- `virtual ~Service() = default`
- `virtual void init(VulkanApp* app) = 0`
- `virtual void cleanup() = 0`

### `TextureMixer` (`TextureMixer.hpp`)
Perlin generation compute pipeline writing stacked texture-array layers.
- `TextureMixer()`
- `void init(VulkanApp* app, class TextureArrayManager* textureArrayManager)`
- `void generateInitialTextures(std::vector<MixerParameters> &mixerParams)`
- `void enqueueGenerate(const MixerParameters &params, int map = -1)` — queues from the UI thread; `map`: -1 all, 0 albedo, 1 normal, 2 bump, 3 roughness, 4 AO.
- `void flushPendingRequests(VulkanApp* app)` — synchronously flushes queued requests.
- `void pollPendingGenerations(VulkanApp* app)` — polls async fences and fires callbacks.
- `size_t getPendingGenerationCount()`
- `uint32_t getLayerWidth() const`, `uint32_t getLayerHeight() const`
- `void generatePerlinNoise(VulkanApp* app, MixerParameters &params, int map = -1)`
- `VkDescriptorSet getPreviewDescriptor(int map, uint32_t layer)`
- `VkDescriptorSet getNoiseDescriptor(uint32_t layer)` — samples only the layer alpha.
- `uint32_t getArrayLayerCount() const`
- `void attachTextureArrayManager(TextureArrayManager* tam)`

### `NoiseTextureLibrary` (`NoiseTextureLibrary.hpp`)
Owns the precomputed, seamless noise texture array sampled by both material-mixing levels (`shaders/includes/noise/MixNoise.glsl`, set 0 binding 14). One R8 2D array keeps the bandwidth minimal; groups/mixers reference a slice by index.
- Constants: `static constexpr uint32_t kDefaultResolution = 256`, `kDefaultSliceCount = 8`.
- `NoiseTextureLibrary() = default`, `~NoiseTextureLibrary() = default`; copy construction/assignment deleted.
- `void init(VulkanApp* app, uint32_t resolution = kDefaultResolution, uint32_t sliceCount = kDefaultSliceCount, uint32_t seed = 1u)` — clamps `resolution` to `>= 2` and `sliceCount` to `>= 1`, generates the slices with `TileablePerlinNoise::generateSlices`, creates the `R8_UNORM` array (sampled + transfer-dst), uploads every slice through one staging buffer/submit and transitions to `SHADER_READ_ONLY_OPTIMAL`. Must run on the render thread; safe to call again to replace the image. Throws `std::runtime_error` for a null app or a failed image-view creation.
- `bool valid() const` — true once the image exists.
- `VkImageView view() const`, `VkSampler sampler() const`, `VkImage image() const`.
- `uint32_t resolution() const`, `uint32_t sliceCount() const`.
- `const std::vector<TileablePerlinNoiseSettings>& sliceSettings() const` — per-slice generation settings recorded for the debug UI; `TileablePerlinNoise::generateSlices` hashes the base seed internally, so `TileablePerlinNoiseSettings::seed` here is the exact per-slice seed returned by `sliceSettings()` (the helper is shared with the generator).
- Private `void release(VulkanApp* app)` — unregisters/removes sampler, views and image; used before regeneration and not part of the public API.

### `VideoTextureService` (`VideoTextureService.hpp`)
On-demand video decoding into the dedicated video texture array plus a derived R8 roughness array (the video layer reads roughness; the Albedo bump path generates the relief). Every logical clip slot owns `kLayerRing = 3` physical array layers: uploads rotate through the ring and a frame samples the layer published by the newest completed upload (R8 in `docs/video_performance_analysis.tex`). The albedo ring layers carry a mip chain capped at 8 levels regenerated with every uploaded frame; `videoArraySampler()` exposes linear mip filtering for minified colour and explicit-LOD height sampling.
- `static constexpr uint32_t kDefaultSlotCount = 8`
- `static constexpr uint32_t kLayerRing = 3` — physical array layers per logical slot
- `VideoTextureService()`, `~VideoTextureService()`
- Copy construction/assignment deleted.
- `static bool isVideoFile(const std::string& path)`
- `static std::vector<std::string> listVideoFiles(const std::string& directory)`
- `static std::vector<AvailableVideo> listAvailableVideos()`
- `bool initialize(VulkanApp* app, TextureArrayManager* arrays, uint32_t slotCount = kDefaultSlotCount)` — returns false when video textures are unavailable (no FFmpeg or no device).
- `void shutdown()` — idempotent; also called by the destructor.
- `int loadVideo(const std::string& path, const std::string& name = std::string())` — returns the logical slot or `-1`.
- `void unloadVideo(uint32_t slot)`
- `uint32_t slotCapacity() const`
- `VkImageView videoArrayView() const`, `VkSampler videoArraySampler() const`, `uint32_t videoArrayWidth() const`
- `uint32_t sampleLayer(uint32_t logicalSlot) const` — physical array layer to sample: `logicalSlot * kLayerRing + published ring` (the base layer before the first upload, layer 0 for an out-of-range slot). The cross-submission dependency for that layer is registered with the frame submission by `publishCompleted()`, so the returned layer is always safe to sample.
- `VkImageView videoDerivedArrayView() const`, `VkSampler videoDerivedArraySampler() const` — derived `R8_UNORM` roughness, same logical slots and physical layers, no mips; the view remaps `(R,R,R,R)` so `.a` reads roughness.
- `ImTextureID previewTexture(uint32_t slot)`, `ImTextureID derivedPreviewTexture(uint32_t slot, uint32_t map)` — map the logical slot to the currently published physical layer and cache the ImGui descriptor per physical layer, so a ring wrap shows the new frame; `derivedPreviewTexture` ignores `map` and previews the single roughness channel.
- `void invalidatePreviews()`
- `size_t count() const`, `bool empty() const`
- `VideoState state(size_t index) const`, `std::vector<VideoState> states() const` — `VideoState::slot` is the logical slot, `VideoState::layer` the physical array layer currently sampled.
- `void update(float dt)` — per-frame clock/request pump; never blocks on the decoder. Coalesces queued frames to the newest, skips all work while `setVisible(false)`, decodes/uploads only while visible, and publishes completed ring layers after registering their upload-timeline wait.
- `void setVisible(bool visible)` — main-thread visibility gate driven by `MyApp::preRenderPass` (a video shape is active). While invisible the clocks keep advancing but no clip requests, decodes or uploads; queued frames are dropped and staging slots released. Becoming visible issues one fresh request per clip for its current clock.
- `void onArraysRecreated()`
- `void setPlaying(size_t index, bool playing)`, `void setPlayingAll(bool playing)`
- `void setLooping(size_t index, bool looping)`, `void setRate(size_t index, float rate)`
- `void seek(size_t index, double seconds)`, `void seekAll(double seconds)`
- `void logDiagnostics() const`
- `void runBenchmark(size_t videos = 2, size_t seeksPerVideo = 6)`

### `ImpostorService` (`ImpostorService.hpp`)
Captures vegetation billboards into impostor atlases; inherits `Service`.
- `ImpostorService()`
- `void init(VulkanApp* app) override`, `void cleanup() override`
- `void setSource(VkImageView albedo, VkImageView normal, VkImageView opacity, VkSampler sampler)`
- `void setVegetationRenderer(VegetationRenderer* renderer)`
- `void captureAll(float scale)`, `void rewire()`
- `void invalidateImGuiDescriptors()`, `void recreateImGuiDescriptors()`
- `bool isReady() const`
- `VkDescriptorSet getImGuiDescSet(uint32_t billboardType, uint32_t viewIdx) const`
- `VkDescriptorSet getImGuiNormalDescSet(uint32_t billboardType, uint32_t viewIdx) const`
- `VkDescriptorSet getImGuiDepthDescSet(uint32_t billboardType, uint32_t viewIdx) const`
- `const glm::vec3& getViewDir(uint32_t viewIdx) const`
- `uint32_t closestView(const glm::vec3& dir) const`

### `AudioAnalyzer` (`AudioAnalyzer.hpp`)
Radix-2 real-time FFT analyser with smoothing, band energies, beat detection and waveform history.
- Constants: `kDefaultFftSize = 2048`, `kWaveformCapacity = 4096`, `kDefaultBassUpperHz = 250.0f`, `kDefaultMidUpperHz = 4000.0f`, `kBassLowerHz = 20.0f`, `kHighUpperHz = 20000.0f`.
- `AudioAnalyzer()`, `~AudioAnalyzer() = default`; copy deleted.
- `void setFftSize(int size)` — snaps to `{512, 1024, 2048, 4096}` and rebuilds buffers; call only on user action/track load.
- `int fftSize() const`
- `void setWindowType(AudioWindowType type)`
- `void setSpectrumSmoothing(float s)`, `void setAmplitudeSmoothing(float s)` — both clamped to `[0, 1]`; 0 fully responsive, ~0.95 very smooth.
- `void setBeatSensitivity(float threshold)` — multiple of the slow energy follower.
- `void analyzeWindow(const float* mono, uint32_t sampleRate)` — exactly `fftSize()` samples; allocation-free; marks the analyser active.
- `void updateIdle(float dt)` — decays features toward silence; once every decayed quantity settles below `1e-4` the tails are snapped to zero and the analyser goes inactive, so subsequent calls return immediately until `analyzeWindow()` runs again.
- `bool isActive() const` — true while a window has been analysed and the idle decay has not fully settled; cheap enough to poll per frame.
- `void resetHistory()` — clears spectra, followers and waveform; keeps settings.
- `const AudioFeatures& features() const`
- `const std::vector<float>& displayBars(int count, bool logScale, uint32_t sampleRate)`
- `const float* waveformData() const`, `int waveformSize() const`, `int waveformOffset() const`

### `OctreeTopologyCompute` (`OctreeTopologyCompute.hpp`)
GPU chunk-topology service: optional virtual refinement, then `OctreeTriangles.comp` writing into the renderer's packed pools; no CPU fallback.
- Public constants/fields: `static constexpr uint32_t kMaxLanes = 8`, `static OctreeTopologyCompute* globalInstance`, `static OctreeTopologyCompute* globalLanes[kMaxLanes]`, `static std::atomic<uint32_t> globalLaneCount`, `static std::atomic<uint32_t> globalLaneNext`, `VulkanApp* app`, `std::mutex mutex`.
- `static void registerLane(OctreeTopologyCompute* lane)`, `static OctreeTopologyCompute* getGlobal()` — `getGlobal()` binds the calling worker to a lane on first use.
- `OctreeTopologyCompute()`, `~OctreeTopologyCompute()`
- `void init(VulkanApp* app)`
- `OctreeTopologyResidentResult computeResident(const OctreeTopologyInput& input, const OctreeTopologyTargetProvider& provider, const OctreeTopologyReleaseCallback& release = {})` — synchronous and worker-thread safe; on span overflow releases and re-reserves the affected chunk, retrying; `result.ok == false` means drop the chunk.

### `ParticlePhysicsSim` (`ParticlePhysicsSim.hpp`)
GPU water-droplet simulation (spawn/integrate/spatial hash/contact solve/finalize) against the octree SDF table.
- Constants: `kMaxParticles = 8192`, `kGridBuckets = 8192`, `kGridMaxPerBucket = 64`, `kMaxRegionNodes = 262144`.
- `void init(VulkanApp* app)`, `void destroy(VulkanApp* app)`
- `void uploadRegion(const std::vector<OctreeGpuNode>& nodes)` — same node layout as the topology pass; also defines the simulation region.
- `void setParticleShape(float radius, float mass)`
- `void requestReset()`
- `void dispatch(VkCommandBuffer cmd, float substepSeconds, const Config& cfg)` — records all `cfg.substeps` integration/contacts/finalize passes into a graphics-queue command buffer.
- `float terrainHeightAt(float x, float z) const` — vertical SDF march through the uploaded region (top surface first); returns the region floor when no surface is found.
- `Stats readStats()` — blocking readback, diagnostics only.
- `Probe probeParticles()` — blocking readback; never in the normal frame path.
- `bool ready() const`
- `VkBuffer stateBuffer() const`

### Procedural SDF graph and studio definitions

- `ProceduralSdfNodeOp` (`ProceduralSdfNodeOp.hpp`) — `enum class : uint32_t` with 57 operators (Transform, Repeat, Instance, ResetDomain; Sphere..FracturedSolid; NoisePerlin..NoiseWave; CsgUnion..CsgMaterialUnion; Displace, Strata, Terrace, Fracture, Erosion; RealismWeathering..RealismMineral; MaterialTint), `kProceduralSdfNodeOpCount`. Helpers: `proceduralSdfNodeOpName/Category/Description()`, `proceduralSdfNodeOpFromName()`, required/optional input queries, role predicates (`IsDomain/Primitive/Noise/Csg/Displacement/Realism/Material`) and `proceduralSdfNodeParamName(op, bank, component)`.
- `ProceduralSdfGraphNode` (`ProceduralSdfGraphNode.hpp`) — `op`, `inputA`, `inputB`, `material`, `scaleLevel`, `seed`, `enabled`, `paramsA[4]`, `paramsB[4]`; `kProceduralSdfNoInput`, `kProceduralSdfGraphMaxNodes = 24`, `kProceduralSdfGraphMaxMaterials = 6`.
- `ProceduralSdfGraphMaterial` (`ProceduralSdfGraphMaterial.hpp`) — independent slot: `albedo`, `roughness`, `metallic`, `wetness`, `reliefScale`, `aoStrength`, `role`.
- `ProceduralSdfGraph` (`ProceduralSdfGraph.hpp`) — `version`, `flags`, `outputNode`, `macroScale`, `mediumScale`, `microScale`, `materials[6]`, `nodes`; `makeProceduralSdfGraphNode()`, `addProceduralSdfGraphNode()`, `removeProceduralSdfGraphNode()`, `moveProceduralSdfGraphNode()`, `resetProceduralSdfGraph()`, `proceduralSdfGraphHash()`.
- `ProceduralSdfGraphValidation` (`ProceduralSdfGraphValidation.hpp`) — `bool valid/complete`, node-role/scale/material counts, `qualityScore`, `errors`, `warnings`; `bool validateProceduralSdfGraph(const ProceduralSdfGraph&, ProceduralSdfGraphValidation* = nullptr)`.
- `packProceduralSdfGraphGpu(const ProceduralSdfGraph&, uint32_t baseMaterial, ProceduralSdfGraphGpu& out)` (`ProceduralSdfGraphGpuPack.hpp`) — deterministic std430 graph packing.
- `ProceduralTextureSourceFlag` (`ProceduralTextureSourceFlag.hpp`) — bitmask anomaly/wetness flags plus bitwise helpers and `proceduralTextureAnomalyName()`.
- `ProceduralTextureSourceMetrics` (`ProceduralTextureSourceMetrics.hpp`) — per-pack measured albedo/palette/luminance/height/normal/occlusion/roughness metrics, recommended technique, wetness target, anomaly flags, category/rationale/notes; `const ProceduralTextureSourceMetrics& proceduralTextureSourceMetrics(uint32_t baseIndex)`.
- `ProceduralTextureStudioDefinition` (`ProceduralTextureStudioDefinition.hpp`) — `id`, `name`, `category`, `subtype`, `description`, `source`, `graph`, `referenceMaps[5]`, `parameters`, `quality`, `graphHash`, `validationSummary`. Supporting records: `ProceduralTextureReferenceMap`, `ProceduralTextureStudioParameter`, `ProceduralTextureQualityInfo`, `ProceduralTextureQualityTier` (`proceduralTextureQualityTierName()`).
- `proceduralTextureStudioDefinitions()` / `proceduralTextureStudioDefinition(uint32_t baseIndex)` / `copyProceduralTextureStudioGraph(uint32_t baseIndex, ProceduralSdfGraph& out)` (`ProceduralTextureStudioCatalog.hpp`) — cached all-113 catalogue and graph copy.

### `ProceduralSdfBounds` (`ProceduralSdfBounds.hpp`)

Analytical conservative Lipschitz and cell-lattice metadata for the universal procedural material evaluator. Cell counts and wave frequencies are derived with float32 arithmetic matching the shader (`floor(x + 0.5f)`) so packed `cellParams` and bounds agree with `proc3Cell`/`proc3Wave1` exactly on borderline cases; `lipschitzBoundQ()` uses the same lattice counts for `2*C` recipe bounds (including the masonry/tile imperfect-block chip helper).
- `static float lipschitzBoundQ(const ProceduralTextureParamsGpu& params)` — proven upper bound `L_q >= ||grad_q sd||` (tile units) for the full structural + accent field, derived from the recipe formulas (warp Jacobian `1+4*pi*amount`, wave partials `(4,3,4)*(0.8/3)*2*pi*f_i`, cell scaling, smoothstep weak slopes `1.5/|e1-e0|`, primitive bounds and smooth-CSG max-preservation), rounded outward by `kConservativeMargin`; packed into `lipParams.x` with `lipParams.y = 1/L_q`.
- `static bool cellLattice(const ProceduralTextureParamsGpu& params, glm::vec3& counts, int& bond, glm::vec3& offset, bool& useWarp)` — precomputed geometry `proc3Cell` lattice (counts, bond mode, gravel offset, warped/unwarped coordinate flag); packed into `cellParams=(counts.xyz, flags)` (bit0-1 bond, bit2 useWarp, bit3 valid) and `cellOffset`. Returns false for purely continuous recipes.
- `static constexpr float kConservativeMargin = 1.001f` — outward rounding margin applied when converting the double-precision derivation to the packed float record.

### `ProceduralMaterialGenerator` (`ProceduralMaterialGenerator.hpp`)
GPU-only procedural material generator for the 113 source materials; packs 288-byte profiles, updates the scene-wide 113-record 3D SDF profile table (set 0 binding 45), writes generated albedo/normal/height/roughness/AO slice maps into cache layers of the existing material arrays plus a shared combined preview, and builds a 64x64 RGBA8 lit thumbnail image2DArray (one layer per procedural base) for the Test Scene material-picker thumbnails.
- Constants: `static constexpr uint32_t kBaseMaterialCount = 113`, `kStageCount = 2`, `kThumbnailSize = 64`.
- `bool initialize(VulkanApp* app, TextureArrayManager* textures, MaterialManager* materialManager, const MaterialMixLibrary* mixLibrary, BrushMap* brushMap, uint32_t sourceCount, const std::vector<uint32_t>& poolLayers)` — creates the 8-binding compute descriptor layout (binding 0 288-byte params SSBO; 1 RGBA32F surface intermediate; 2–6 RGBA8 albedo/normal/height/roughness/AO slot views; 7 shared RGBA8 preview output), four pipelines (surface, normal, preview, and the two-binding thumbnail pass), the 64x64x113 RGBA8 thumbnail image2DArray with per-layer views, descriptors and timestamp queries; validates pool layers, publishes loaded fallback mappings and generates base 0. Thumbnail generation itself is deferred until `requestThumbnails()`. Returns false on invalid input.
- `void shutdown(VulkanApp* app)` — releases generator-owned intermediates, preview and thumbnail images/views, cached ImGui descriptors, output views, parameter buffer and query pool while the device is valid.
- `bool ready() const`, `uint32_t baseCount() const`, `uint32_t poolSlotCount() const`, `uint32_t poolLayer(uint32_t slot) const`, `uint32_t resolution() const`.
- `ProceduralTextureSettings& settings(uint32_t base)`, `const ProceduralTextureSettings& settings(uint32_t base) const` — editable profiles for base 0..112.
- `int slotForBase(uint32_t base) const`, `uint32_t layerForBase(uint32_t base) const`, `bool isBaseGenerated(uint32_t base) const`, `bool isBaseDirty(uint32_t base) const`, `uint32_t generatedBaseCount() const`.
- `void resetBase(uint32_t base)` — restores authored catalogue defaults and queues regeneration; `void notifyEdited(uint32_t base)` — coalesces/throttles the next GPU update; `void selectPreview(uint32_t base)` — chooses the combined-preview target and assigns a cache slot.
- `void ensureBase(uint32_t base, bool generateNow = false)`, `void ensureBrush(int brush, bool generateNow = false)`, `void ensureAllGroupMaterials(bool generateNow = false)` — assign cache slots for every base needed by a brush (Material Group, terrain-mixer and explicit texture-mixer members are resolved through `MaterialMixLibrary`), evicting LRU slots when full; `generateNow` generates them synchronously.
- `void update(VulkanApp* app, float deltaSeconds)` — per-frame pump; coalesces/throttles edits (defaults 80 ms interval / 30 ms settle), refreshes the selected preview and runs at most one pending profile generation per call.
- `bool generateBaseNow(VulkanApp* app, uint32_t base)` — synchronous surface -> normal dispatch (plus preview when the base is selected); `bool generatePreviewNow(VulkanApp* app, uint32_t base)`; `void regenerateAssignedNow(VulkanApp* app)`.
- `void onTextureArraysRecreated(VulkanApp* app)` — rebuilds intermediate, output views and shared preview after a texture-array resolution change, rewrites descriptors and marks assigned slots dirty.
- `VkDescriptorSet previewDescriptorSet()` — lazily registers (via `ImGui_ImplVulkan_AddTexture`) and returns a sampled-image descriptor set reading the shared preview image (new ImGui backend image/sampler split).
- `void requestThumbnails()` — ask the next eligible `update()` to generate/refresh the material-picker thumbnails; idempotent, called automatically when a Test scene loads or while the picker is visible.
- `bool thumbnailsReady() const` — true once the thumbnail image array has been generated at least once.
- `VkDescriptorSet thumbnailDescriptorSet(uint32_t base)` — lazily registers and returns a sampled-image descriptor set for thumbnail layer `base` (VK_NULL_HANDLE when not yet generated/out of range).
- `bool generateThumbnailsNow(VulkanApp* app)` — synchronous one-dispatch thumbnail generation for all bases (`groups x groups x baseCount`), evaluating the shared 3D material adapter and preview lighting into 64x64 RGBA8 layers and transitioning the image back to `SHADER_READ_ONLY_OPTIMAL`.
- `void invalidateImGuiDescriptors()` — drops cached preview/thumbnail ImGui-pool descriptor handles before an ImGui backend/pool recreation; getters re-register against the new pool.
- Profile edits (`notifyEdited()`) mark the thumbnails pending; `update()` refreshes them with the same edit debounce once `requestThumbnails()` was called.
- `const Stats& stats() const`, `void setDebounceSeconds(float minIntervalSeconds, float settleSeconds)`, `void logState(const char* tag, uint32_t base) const`.
- `static ProceduralTextureParamsGpu packParameters(uint32_t base, const ProceduralTextureSettings& settings, uint32_t resolution, const ProceduralSdfSettings* quality = nullptr)`, `static bool settingsEqual(const ProceduralTextureSettings& a, const ProceduralTextureSettings& b)`.
- `void setQuality(const ProceduralSdfSettings& quality)` / `const ProceduralSdfSettings& quality() const` — apply a universal SDF quality preset (detail/shading multipliers, fBm octaves, pebble candidate radius, LOD filter, evaluation budget). Repacks the live scene table immediately and queues assigned baked slices/thumbnails; never moves repetition positions/seeds or disables SDF geometry.
- `bool saveProfiles(const std::string& path) const` / `bool loadProfiles(const std::string& path)` — versioned (`PROCPRO1` v2) persistence of all 113 profiles plus quality preset; missing/older files fall back to defaults, enum values are sanitized.
- `const Buffer& sceneParamsBuffer() const`, `VkDeviceSize sceneParamsBufferSize() const` — host-coherent 113 × 288-byte scene profile table for set 0 binding 45 (updated by `syncSceneParam()`/`syncAllSceneParams()` on init/edit/regeneration).
- `void setActiveLabComposition(bool active, float maxReliefMeters)` — includes the reserved Procedural Texture Lab brush in active procedural/SDF flags and the max SDF relief bound without touching base profiles or cache slots; `refreshActiveProceduralBases()` skips lab brushes instead of treating them as unresolved catalogue bases.
- `void setActiveSceneBrushes(const std::vector<int32_t>& rawBrushes)` — set the active raw signed brush indices (MSB preserved) referenced by the active raymarch table/material mix; expands procedural brushes and explicit Texture Mixer entries carrying per-entry MSB into procedural base profile indices, cached until the brush list or mix-library revision changes. Unconfigured generators and unresolvable non-empty procedural brush sets keep the conservative all-profile fallback.
- `void setActiveProceduralBrushes(const std::vector<uint32_t>& bases)` — convenience overload marking the supplied (MSB-stripped) base indices as procedural. `activeProceduralBrushConfigured()` reports whether either setter has run.
- `bool hasActiveProceduralMaterials() const` — true when an active procedural profile has `sdfEnabled` (live 3D material shading); drives `MyApp` variant selection.
- `float maxSdfReliefMeters() const` — largest active procedural profile's conservative 3D SDF displacement bound in metres; drives root rejection box expansion.
- `bool hasActiveSdfMaterials() const` — true when an active procedural profile has `sdfEnabled`, positive `sdfRelief`, `relief` and `bumpAmplitude` (live 3D CSG relief); drives `ubo.displacementEnabled`/`displacementMaxBound` and the procedural trace variant. Used by `MyApp::preRenderPass()`.
- Nested `Stats`: `generations`, `dispatches`, `totalDispatches`, `previewDispatches`, `cacheEvictions`, `lastCpuMs`, `lastGpuTotalMs`, `lastStageMs[2]`, `lastPreviewMs`, `avgCpuMs`, `lastUpdateLatencyMs`, `intermediateBytes`, `previewBytes`, `poolSlots`, `assignedSlots`, `generatedBases`, `width`, `height`, `timestampsSupported`, `lastBase`, `lastFamily`, `lastSubtype`.

### `CompositeBrushCompute` (`CompositeBrushCompute.hpp`)
Synchronous compute evaluator for the cached compiled recursive brush program.
- `static constexpr uint32_t kMaxSamples = 4096`
- `void init(VulkanApp* app, VkDescriptorSetLayout brushSetLayout, VkDescriptorSet brushSet)` — creates the pipeline (set 0 = positions/distances, set 1 = the shared brush set) and host-visible buffers. Typically passed `BrushSdfRenderer::getParamsDescriptorSet(frameIndex)` and the brush layout.
- `void destroy(VulkanApp* app)`
- `bool ready() const`
- `std::vector<float> evaluate(std::span<const glm::vec4> positions)` — one signed distance per sample; empty on error/too many samples. Blocks on a one-shot command buffer.

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `ProceduralTextureFamily` | `ProceduralTextureFamily.hpp` | `Ground=0`, `Grass`, `Rock`, `Sand`, `Mud`, `Gravel`, `Masonry`, `Tile`, `Wood`, `Bark`, `Metal`, `Coating`, `Organic`, `Count` | 13 material families; `kProceduralTextureFamilyCount`, `proceduralTextureFamilyName()`, `proceduralTextureSubtypeCount()`, `proceduralTextureSubtypeName()`. |
| `ProceduralCompositionTechnique` | `ProceduralCompositionTechnique.hpp` | `Union=0`, `Intersection=1`, `SurfaceShift=2`, `Count` | Per-material SDF composition technique packed into `componentB.z`; `kProceduralCompositionTechniqueCount`, `proceduralCompositionTechniqueName()`. |
| `ProceduralTextureSettings` | `ProceduralTextureSettings.hpp` | `subtype`, `seed`; colours `primaryColor`, `secondaryColor`, `jointColor`, `accentColor`; colour controls `colorVariation`, `secondaryMix`, `jointTint`, `accentAmount`; structure `patternScale`, `patternAspect`, `jointWidth`, `jointDepth`, `detailScale`, `warp`, `erosion`, `bumpAmplitude`; imperfections `grainScale`, `porosity`, `crackAmount`, `mossAmount`, `strataScale`, `bevel`, `edgeWear`, `relief`; surface `roughness`, `shininess`, `metallic`, `wetness`, `aoStrength`, `microDetail`, `roughnessVariation`, `glaze`; extras `macroScale`, `fiberScale`, `cellJitter`, `hueJitter`; 3D composition `primaryFraction`, `secondaryFraction`, `jointFraction`, `accentFraction`, `organicBlend`, `sdfRelief`, `sdfEnabled`, `technique` | Complete CPU profile packed into the 288-byte `ProceduralTextureParamsGpu` (technique in `componentB.z`; wetness in `surfaceA.w` drives procedural water); `resetProceduralTextureSettings()`, `packProceduralTextureParameters()`, `proceduralTextureSettingsEqual()`. |
| `ProceduralTextureInfo` | `ProceduralTextureCatalog.hpp` | `const char* name`, `ProceduralTextureFamily family`, `uint32_t defaultSubtype` | 113-entry source catalogue (`kProceduralTextureBaseCount = 113`) indexed by source material layer; `proceduralTextureInfo()`, `proceduralTextureMaterialName()`. |
| `ProceduralSdfGraphNode` | `ProceduralSdfGraphNode.hpp` | `op`, `inputA`, `inputB`, `material`, `scaleLevel`, `seed`, `enabled`, `paramsA[4]`, `paramsB[4]` | Bounded graph node; 24-node/six-material limits in same headers. |
| `ProceduralTextureStudioDefinition` | `ProceduralTextureStudioDefinition.hpp` | identity/description, `source` metrics, `graph`, `referenceMaps[5]`, `parameters`, `quality`, `graphHash`, `validationSummary` | One individual definition per source pack (113 total); per-map `ProceduralTextureReferenceMap` records resolution/SPEC/generated/anomaly flags. |
| `MixerParameters` | `MixerParameters.hpp` | `targetLayer`, `primaryTextureIdx`, `secondaryTextureIdx`, `perlinScale=8`, `perlinOctaves=4`, `perlinPersistence=0.5`, `perlinLacunarity=2`, `perlinBrightness=0`, `perlinContrast=5`, `perlinSeed=12345`, `perlinTime=0` | Per-generation compute parameters. |
| `AudioFeatures` | `AudioFeatures.hpp` | `instantAmplitude`, `amplitude`, `bassEnergy`, `midEnergy`, `highEnergy`, `beatIntensity`, `sampleRate`, `valid` | Normalized `0..1` except `sampleRate`; consumed by the music UI and reactive water. |
| `AudioWindowType` | `AudioWindowType.hpp` | `Hann=0`, `Hamming`, `Blackman`, `Rectangular` | Pre-FFT window. |
| `VideoTextureService::VideoState` | `VideoTextureService.hpp` | `name`, `path`, `backend`, `codec`, `width`, `height`, `duration`, `fps`, `frameCount`, `keyframeCount`, `compressedBytes`, `slot`, `layer`, `playing`, `looping`, `rate`, `clock`, `frameTime`, `decodePending`, `visible`, `framesDecoded`, `framesSubmitted`, `framesUploaded`, `uploadsCoalesced`, `uploadsSkippedInvisible`, `uploadsSkippedPaused`, `seeks`, `requestsServed`, `requestsSuperseded`, `cacheHits`, `loopCacheHits`, `loopCacheBytes`, `avgDecodeMs`, `avgSeekMs`, `avgConvertMs`, `avgMipMs`, `avgSubmitMs`, `avgUploadLatencyMs`, `lastUploadMs`, `uploadsPerSecond`, `gpuYuvBytes`, `stagingBytes` | Thread-safe snapshot of one clip. `slot` is logical, `layer` is the physical array layer currently sampled. `framesSubmitted` counts uploads handed to the queue, `framesUploaded` counts those retired by their fence; the stage timings are CPU record/submit times plus fence-callback latency, not GPU timestamps. |
| `VideoTextureService::AvailableVideo` | `VideoTextureService.hpp` | `path`, `name`, `category` | `category` is `"base"` or `"extra"`. |
| `OctreeGpuNode` | `OctreeGpuNode.hpp` | `sdf[8]`, `cubeMin`, `cubeSize`, `lod`, `type`, `brushIndex`, `flags`, `textureType`, `data`, `hsv`, `children[8]` | Flattened node mirroring the topology shader's storage buffers; `flags` bit0 = leaf, bits1+ = vertex slot + 1. |
| `OctreeTopologyInput` | `OctreeTopologyInput.hpp` | `nodes`, `cells`, `targetLod`, `fromId`, `fromBrush`, `rootMin`, `rootSize`, `activeVertexCount`, `crossEdgeCount`, `maxSegmentsPerCrossEdge`, `indexCapacityHint` | Flattened neighborhood plus compacted scan list for one chunk. |
| `OctreeTopologyTarget` | `OctreeTopologyTarget.hpp` | `vertexBuffer`, `baseVertex`, `vertexCapacity`, `indexBuffer`, `firstIndex`, `indexCapacity`, `slotIndex` | Destination span in the renderer's packed pools; `slotIndex` is opaque and echoed back. |
| `OctreeTopologyDemand` | `OctreeTopologyDemand.hpp` | `suggestedVertexCapacity`, `suggestedIndexCapacity` | CPU derived upper bounds handed to the target provider. |
| `OctreeTopologyResidentResult` | `OctreeTopologyResidentResult.hpp` | `writtenVertexCount`, `indexCount`, `slotIndex`, `baseVertex`, `firstIndex`, `crossEdgeCount`, `maxSegmentsPerCrossEdge`, `vertexCapacity`, `indexCapacity`, `vertexExtent`, `indexOverflow`, `vertexOverflow`, `invalidSlots`, `attempts`, `grew`, `ok` | Only counts return to the host; `ok` means the span is fully written and safe to draw. |
| `ParticlePhysicsSim::Config` | `ParticlePhysicsSim.hpp` | `particleCount`, `spawnRadius`, `spawnCenter`, `gravity`, `restitution`, `friction`, `damping`, `waterLevel`, `particleRadius`, `spawnSpeed`, `solverIterations`, `substeps`, `regionMin`, `regionMax` | Per-frame simulation parameters; `particleCount` clamps to `kMaxParticles`. |
| `ParticlePhysicsSim::Stats` | `ParticlePhysicsSim.hpp` | `gridOverflow`, `pairContacts`, `terrainAndEscaped`, `maxContactsPerParticle` | One `uvec4` readback block. |
| `ParticlePhysicsSim::Probe` | `ParticlePhysicsSim.hpp` | `minY`, `maxY`, `meanY`, `activeCount`, `probed`, `positions[8]`, `velocities[8]` | Blocking diagnostic/probe readback. |
| `OctreeTopologyTargetProvider` | `OctreeTopologyCompute.hpp` | `std::function<OctreeTopologyTarget(const OctreeTopologyDemand&)>` | Reserves a span from CPU cross-edge bounds. |
| `OctreeTopologyReleaseCallback` | `OctreeTopologyCompute.hpp` | `std::function<void(uint32_t slotIndex)>` | Releases a reservation between overflow retries. |

## Free functions

- `const char* proceduralTextureFamilyName(ProceduralTextureFamily family)` / `uint32_t proceduralTextureSubtypeCount(ProceduralTextureFamily family)` / `const char* proceduralTextureSubtypeName(ProceduralTextureFamily family, uint32_t subtype)` — family names, subtype counts and subtype display names.
- `const char* proceduralCompositionTechniqueName(ProceduralCompositionTechnique technique)` — display names `"Union of SDFs"`, `"Intersection of SDFs"`, `"Surface Shift"`.
- `void resetProceduralTextureSettings(uint32_t baseIndex, ProceduralTextureSettings& settings)` / `ProceduralTextureParamsGpu packProceduralTextureParameters(uint32_t baseIndex, const ProceduralTextureSettings& settings, uint32_t resolution)` / `bool proceduralTextureSettingsEqual(const ProceduralTextureSettings& a, const ProceduralTextureSettings& b)` — catalogue defaults (family/subtype template plus authored per-texture palette/pattern/surface overrides), 288-byte GPU packing (quality payload from the optional `ProceduralSdfSettings*`, conservative Lipschitz and cell-lattice metadata computed by `ProceduralSdfBounds`) and full-field equality.
- `const ProceduralTextureInfo* proceduralTextureInfo(uint32_t baseIndex)` / `const char* proceduralTextureMaterialName(uint32_t baseIndex)` — 113-entry catalogue lookup (`nullptr` out of range).
- `const std::vector<ProceduralTextureStudioDefinition>& proceduralTextureStudioDefinitions()` / `const ProceduralTextureStudioDefinition* proceduralTextureStudioDefinition(uint32_t)` / `bool copyProceduralTextureStudioGraph(uint32_t, ProceduralSdfGraph&)` — cached all-113 individual GPU SDF graph definitions; every graph hash/topology is unique and complete (geometry, CSG, three multi-scale noise nodes, realism, ≥2 material slots).
- `uint32_t octree_topology::segmentBound(uint32_t levelSpan)` — `2^levelSpan`, capped at 64.
- `uint32_t octree_topology::segmentsForCellSize(float cellSize, float smallestCellSize)` — dyadic interval bound for one scan-cell edge.
- `uint32_t octree_topology::indexCapacityFromSegments(uint64_t segmentCount)` — safe index-stream size (`2 triangles * 3 indices` per segment), saturated to `uint32_t`.
- Constants: `octree_topology::kTrianglesPerSegment = 2`, `kIndicesPerTriangle = 3`, `kMaxSegmentsPerCrossEdge = 64`.

## Contracts

- `TextureMixer`, `ProceduralMaterialGenerator`, `VideoTextureService`, `ImpostorService`, `OctreeTopologyCompute` and `ParticlePhysicsSim` own Vulkan resources and require an initialized device; `TextureMixer` and `ProceduralMaterialGenerator` take `VulkanApp*` per call while the others store/init with it.
- `ProceduralMaterialGenerator` writes cache layers in the existing material arrays mapped through `BrushMap[kProceduralBrushMapOffset + base]` (33 reused legacy mixer layers + 8 appended reserve layers = 41 cache slots) and owns the host-coherent 113-record `sceneParamsBuffer()` published at scene set 0 binding 45 for live 3D SDF geometry/shading. Its 288-byte parameter SSBO mirrors `ProceduralTextureParamsGpu`; the shared preview and 64x64 thumbnail compute passes reuse the same `ProceduralTextureFields.glsl` evaluator and `ProceduralPreview.glsl` lighting helper, with thumbnail array scratch 1.8 MiB and no CPU readback. `setActiveSceneBrushes()` receives the active raymarch table's raw referenced brush indices and expands procedural brushes plus explicit Texture Mixer entries with per-entry MSB through `MaterialMixLibrary`, scoping `hasActiveProceduralMaterials()`, `hasActiveSdfMaterials()` and `maxSdfReliefMeters()` to procedural bases actually referenced by the active scene/material mix (conservative all-profile fallback only when unconfigured or an active procedural brush cannot be resolved), feeding the raymarch rejection bound and octree shader-variant choice. Updates coalesce/throttle and never read back in the normal path. See [`../docs/procedural_materials.md`](../docs/procedural_materials.md).
- `NoiseTextureLibrary` owns one `R8_UNORM` `sampler2DArray` and its sampler. Slices are generated once at bring-up and never regenerated per frame or per chunk; `math/NoiseFieldCpu` mirrors the same base generation settings for CPU evaluation. The array is bound at set 0 binding 14 and its slice count bounds `GroupMixerSettings::noiseLayer` (validated by `MaterialMixLibrary::validate`).
- The topology pass has no CPU fallback: on span overflow the chunk's reservation is released, grown and retried; a chunk the provider still cannot fit is dropped.
- `OctreeTopologyCompute` supports up to eight lanes (input buffers, descriptor set, submission slot per lane); worker threads bind to a lane on first use. Runtime virtual refinement is switched by `VULKAN_VIRTUAL_REFINE` (default on).
- Video decoding falls back per clip (Vulkan Video → VAAPI → software) and reports the negotiated backend in `VideoState::backend`. A clip's logical slot owns `kLayerRing` physical array layers; `sampleLayer()` maps it to the layer published by the newest completed upload, and the frame that first samples that layer waits on the service's upload timeline before the layer is published to it. The runtime switches are documented in the header; see [../docs/videos.md](../docs/videos.md).
- Droplet collision uses the same `OctreeGpuNode` table as topology, so the collision surface is independent of the render mode; see [../docs/water_droplets.md](../docs/water_droplets.md) and [../docs/gpu_octree_meshing.tex](../docs/gpu_octree_meshing.tex).
- `AudioAnalyzer` allocates only on FFT-size/reset changes; `analyzeWindow()` and `updateIdle()` are allocation-free, and `updateIdle()` is O(1) while `isActive()` is false.
- Related: [../vulkan/renderer/vegetation/API.md](../vulkan/renderer/vegetation/API.md), [../space/API.md](../space/API.md), [../sdf/types/API.md](../sdf/types/API.md). Folder overview: [README.md](README.md).
