# `src/app/controllers/`

Application-level controllers and CPU helpers composed by `MyApp`.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `AgentContext.hpp` | Borrowed state for the agent controller. MyApp owns every referenced object |
| `AgentController.cpp` | The engine is driven from tools (LLM agents, scripts) over the same web |
| `AgentController.hpp` | Owns the agent command queues and the JSON command dispatch. Transport |
| `AnimationEngineSnapshot.cpp` | cpp source |
| `AnimationEngineSnapshot.hpp` | Consistent snapshot/restore of editable engine state including cloud/dust wind drift, camera pose/speeds, weather/lights/layers, SDF smoke/bullet effect config and procedural material profiles. |
| `AnimationStudioController.cpp` | cpp source |
| `AnimationAppSceneHost.hpp/.cpp` | `AnimationSceneHost` adapter for `MyApp`: reconstructs/clears recipe layers and applies command log operations (scene/layer/object/material/stable-id brush snapshots, environment/weather/light/sky/clouds/wind/water/snow/fog, camera, render overrides, seeded simulation state) into the live engine and existing octree brush helper; never reads the selected UI brush at replay time. |
| `AnimationStudioController.hpp` | Owns the Animation Studio project/clock/registry, `AnimationCommandRuntime` + confirmed `AnimationAppSceneHost`, preview snapshot lock, deterministic seek/rebuild/validate/portable export and offline render/encode state machine (recipe/command/simulation reconstruction per render, crossfade shot pairs, EXR sequences, two-stage encode, per-sequence local-timeline MP4 rendering + batch queue, effect-track/preset ownership of smoke/bullet/particles and wall destruction, deterministic fixed-step/time sync + `destruction.*` overrides, diagnostics). |
| `AgentJsonHelpers.cpp` | cpp source |
| `AgentJsonHelpers.hpp` | hpp source |
| `BenchCameraController.cpp` | The path is defined at the nominal 60 fps benchmark cadence: one step |
| `BenchCameraController.hpp` | Deterministic benchmark camera paths (VULKAN_CAMERA_PATH). Kept out of |
| `BlenderExportController.cpp` | cpp source |
| `BlenderExportController.hpp` | Owns the background Blender export worker and its progress/status snapshot. |
| `BrushHistoryEvent.hpp` | One brush stamp recorded for undo/replay. Stored by value so the history is |
| `BrushMaterialSync.cpp` | cpp source |
| `BrushMaterialSync.hpp` | Pushes the brush's GPU-only secondary-SDF fields into the authored material |
| `BrushPreviewController.cpp` | No brush or `BrushEntry::renderEnabled == false`: zero-radius bounds disable both the preview and the solid PAINT/REMOVE intersection (the sweep state still advances); otherwise streams the selected brush transform/bounds/composite program into the preview renderer. |
| `BrushPreviewController.hpp` | Streams the selected brush (single primitive or compiled composite) into the |
| `BrushSdfFactory.cpp` | Parsed-SVG cache for the SVG brush (sdfType 10). Keyed by the path as typed |
| `BrushSdfFactory.hpp` | Vulkan-free helpers shared by the brush preview, the CPU apply path and the |
| `BrushUndoHistory.cpp` | cpp source |
| `BrushUndoHistory.hpp` | Owns the per-layer undo snapshots and event lists. The CPU brush composition |
| `CommandLine.cpp` | cpp source |
| `CommandLine.hpp` | Parsed process arguments. `main()` stays a thin wrapper: it applies these to |
| `DropletController.cpp` | Region: a vertical column around the spawn XZ wide enough for the spawn |
| `DropletController.hpp` | Owns the GPU droplet simulation/renderer and the per-scene collision region. |
| `FoliageLayerRange.hpp` | Per-layer rendered-card count in the FoliageRenderer's ordered draw ranges, |
| `GpuProfiler.cpp` | Core vkCmdWriteTimestamp2 needs Vulkan 1.3; the engine enables the |
| `GpuProfiler` slots | 0/1 octree traversal, 2/3 combined octree shading, 4/5 solid shading, 6/7 water shading (split attribution; subsets of shading/solid), 8/9 sky, 10/11 solid, 12/13 vegetation, 14/15 retired raster water, 16/17 post, 18/19 ImGui, 20/21 video, 22/23 SDF, 24/25 cull, 26/27 brush preview, 28/29 leaf cards, 30/31 tree impostors. `[Bench]` appends `shade_solid` and `shade_water` means from slots 4/5 and 6/7. |
| `GpuProfiler.hpp` | GPU timestamp profiler: owns the per-frame query pools, the readback and the |
| `LayerBrushHistory.hpp` | Compressed base octree snapshot plus the ordered brush events that replay it. |
| `PendingRaymarchSamples.hpp` | An in-flight stage-2 sampling job: the table revision it samples, the |
| `ProceduralTextureLabGpu.cpp` | Keep hasUploaded_ false so the first upload publishes the header, |
| `ProceduralTextureLabGpu.hpp` | Owns the fixed-size host-coherent GPU composition table (set 0 binding 46) |
| `RaymarchBuildResult.hpp` | Stage-1 result of an asynchronous raymarch-table build: the built table plus |
| `RaymarchSamplesResult.hpp` | Stage-2 result: counts and the immutable bucket set produced from a published |
| `SceneMaterialOverrides.cpp` | cpp source |
| `SceneMaterialOverrides.hpp` | Applies the VULKAN_PATTERN_* / VULKAN_BLEND_TEST* A/B overrides to the |
| `SingleInstanceLock.cpp` | Per-user lock file in /tmp, so every build, checkout or copied folder of the |
| `SingleInstanceLock.hpp` | Cross-process guard that allows only one application instance at a time. |
| `VegetationSampler.cpp` | Same placement rule as grass::kDensity (area-weighted slots), scaled up |
| `VegetationSampler.hpp` | One immutable bucket payload, shared between the published snapshot and the |
