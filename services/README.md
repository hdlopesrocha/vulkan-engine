# `services/`

Engine services that own GPU pipelines or heavier CPU subsystems: texture
generation, precomputed mixing noise, video decode, vegetation impostors, audio
analysis, octree topology and water-droplet physics.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `Service.hpp` | Minimal service interface: `init(VulkanApp*)` and `cleanup()`. |
| `TextureMixer.hpp` / `.cpp`, `MixerParameters.hpp` | Perlin generation compute pipeline writing albedo/normal/bump/roughness/AO layers into the texture array, with queued requests, async fences and preview descriptors. |
| `NoiseTextureLibrary.hpp` / `.cpp` | Owns the precomputed, seamless R8 2D noise array sampled by both material-mixing levels at set 0 binding 14. Slices are generated once on the CPU (default 256×256, 8 slices, seed 1), uploaded once, and shared by Material Groups / Terrain Group Mixers by slice index. |
| `VideoTextureService.hpp` / `.cpp` | On-demand video decode (Vulkan Video, VAAPI or software), RGBA conversion into a three-layer upload ring per logical slot of the dedicated video texture array (each physical layer has an 8-level mip chain regenerated per upload), plus a derived R8 roughness map (read by the video layer and shape shaders; Albedo drives the bump path); timestamp-driven playback with upload coalescing, loop-frame prefetch, a visibility gate, stable-id deferred upload release, ring-layer publication with a persistent upload timeline and per-clip stage/latency instrumentation. |
| `ImpostorService.hpp` / `.cpp` | Captures vegetation billboards into impostor atlases through `ImpostorCapture`, rewires descriptors and exposes view selection for the vegetation renderer and UI. |
| `AudioAnalyzer.hpp` / `.cpp`, `AudioFeatures.hpp`, `AudioWindowType.hpp` | Real-time radix-2 FFT analyser (512–4096 samples) with windowing, smoothed spectrum/amplitude, bass/mid/high energy, beat detection, waveform history and an idle-aware decay that skips all work once settled. |
| `OctreeTopologyCompute.hpp` / `.cpp`, `OctreeGpuNode.hpp`, `OctreeTopologyInput.hpp`, `OctreeTopologyTarget.hpp`, `OctreeTopologyDemand.hpp`, `OctreeTopologyResidentResult.hpp`, `OctreeTopologyCapacity.hpp`, `OctreeTopologyTypes.hpp` | GPU chunk-topology service: optional virtual-refinement pass, then `OctreeTriangles.comp` writing directly into the renderer's packed vertex/index pools. Also holds the CPU capacity bounds and per-thread lane registry. |
| `ParticlePhysicsSim.hpp` / `.cpp` | GPU water droplets: spawn, integrate, spatial hash, contact solve and finalize passes, colliding against the octree's trilinear SDF region. |
| `CompositeBrushCompute.hpp` / `.cpp` | Synchronous compute evaluator for a compiled recursive brush program; reuses the brush descriptor set and the shared GLSL interpreter. |
| `ProceduralMaterialGenerator.hpp` / `.cpp` | GPU-only procedural material generator: 113 base profiles packed into a 224-byte parameter SSBO and a host-coherent 113-record scene table (binding 45) for live 3D SDF ray marching/shading, active brush-index tracking (`setActiveSceneBrushes()`/`setActiveProceduralBrushes()` + `hasActiveProceduralMaterials()`/`hasActiveSdfMaterials()`/`maxSdfReliefMeters()` scoped to the active scene/material mix including explicit Texture Mixer per-entry MSB, with a conservative all-profile fallback), surface -> normal compute passes plus a shared combined-preview pass baking the canonical 3D slice and a 64x64 lit thumbnail image2DArray (one layer per base, evaluated by `ProceduralTextureThumbnail.comp` through the shared preview lighting) for the Test Scene material-picker thumbnails, 41 cache layers (33 reused legacy mixer layers + 8 appended reserve layers) written into the existing five material arrays, Material Group/terrain/texture-mixer resolution, LRU eviction, throttled updates and timestamp profiling. |
| `ProceduralTextureFamily.hpp` / `.cpp` | `ProceduralTextureFamily` enum (13 families: Ground, Grass, Rock, Sand, Mud, Gravel, Masonry, Tile, Wood, Bark, Metal, Coating, Organic), subtype counts and display names. |
| `ProceduralTextureSettings.hpp` / `.cpp` | CPU profile for one source texture (subtype/seed, colours and colour controls, structure, imperfections, surface response, extras, 3D component percentages/organic blend/relief/enabled), catalogue-default reset with authored per-texture overrides, 224-byte packing into `ProceduralTextureParamsGpu` and full-field equality. |
| `ProceduralTextureCatalog.hpp` / `.cpp` | Vulkan-free 113-entry source catalogue mapping each `SceneMaterialTable` texture to a family and default subtype: `kProceduralTextureBaseCount`, `proceduralTextureInfo()`, `proceduralTextureMaterialName()`. |

## Notes

- `TextureMixer`, `ProceduralMaterialGenerator`, `VideoTextureService`, `ImpostorService`, `OctreeTopologyCompute` and `ParticlePhysicsSim` own Vulkan resources and require an initialized device; `TextureMixer` and `ProceduralMaterialGenerator` take a `VulkanApp*` per call.
- `NoiseTextureLibrary` owns one R8 `sampler2DArray` plus its sampler and is the noise source for `materials/` mixing (bound at set 0 binding 14). Its slices are generated once at bring-up, not per frame or per chunk; `math/NoiseFieldCpu` mirrors the same generation parameters for CPU evaluation.
- The topology pass has no CPU fallback: on a span overflow the chunk's reservation is grown and the dispatch retried, and a chunk the provider still cannot fit is dropped.
- `OctreeTopologyCompute` has up to eight lanes, each with its own input buffers, descriptor set and submission slot; worker threads bind to a lane on first use.
- Video decoding falls back per clip and reports the negotiated backend; see `docs/videos.md`.
- Droplet collision uses the same `OctreeGpuNode` table as topology, so the collision surface is independent of the render mode; see `docs/water_droplets.md` and `docs/gpu_octree_meshing.tex`.
- `AudioAnalyzer` allocates only on FFT-size/reset changes; per-window analysis is allocation-free.
- `AudioAnalyzer::updateIdle()` is O(1) once its decay has settled (`isActive()` is false): the spectrum/follower tails are snapped to zero and later idle calls return after one branch, so the widget can tick it every frame with no source playing. A new `analyzeWindow()` re-activates it.
- `ProceduralMaterialGenerator` is independent of `VideoTextureService`. Every source texture has a procedural counterpart addressed by the brushIndex MSB (`types/BrushIndex.hpp`), with its cache layer mapped at `BrushMap[kProceduralBrushMapOffset + base]`; the cache reuses the 33 legacy mixer layers plus 8 appended reserve layers (41 slots; 156 array layers at the default 1024² size), evicting LRU entries when full. It writes the existing five material arrays through single-layer views, uses one RGBA32F surface intermediate, one shared RGBA8 preview image and a 64x64x113 RGBA8 lit thumbnail array whose ImGui sampled-image descriptors are registered lazily via `ImGui_ImplVulkan_AddTexture()`, dispatches surface then normal (plus preview when needed, 2–3 dispatches) under throttling (80 ms interval / 30 ms settle) and `runSingleTimeCommands()` Synchronization2 barriers, and generates/refreshes all 113 picker thumbnails in one dispatch when a Test scene requests them or after a settled profile edit; no CPU texture generation or readback happens in the normal path. `setActiveSceneBrushes()` receives the active raymarch table's raw referenced brush indices (including explicit Texture Mixer per-entry MSB; expanded through `MaterialMixLibrary`), scoping `hasActiveProceduralMaterials()`, `hasActiveSdfMaterials()` and `maxSdfReliefMeters()` to active scene/material-mix profiles with a conservative all-profile fallback; `MyApp` uses these for the SDF gate/bound and flat-vs-procedural octree shader variant. `VULKAN_PROCEDURAL_TEST_EDIT` exercises live edits in headless tests.

## TextureMixer layout

`TextureMixer` dispatches one 16x16 compute pass per generation. Every binding is
a single-layer view: the destination albedo/normal/bump/roughness/AO storage
images are written in `GENERAL`, the primary and secondary source layers stay in
`SHADER_READ_ONLY_OPTIMAL`, and the layers are returned to
`SHADER_READ_ONLY_OPTIMAL` after the pass. Per-generation parameters travel in a
push-constant block; the service rewrites one descriptor set for the target,
primary and secondary layers instead of maintaining persistent array-view sets.
