# `src/app/controllers/`

Application-level controllers and CPU helpers composed by `MyApp`.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `AgentContext.hpp` | Borrowed state for the agent controller plus callbacks (including `surfaceEffectStoreDocument` for V8 `scene.save` and `animationEditor` for the Animation Graph Editor transport bridge). MyApp owns every referenced object |
| `AgentController.cpp` | The engine is driven from tools (LLM agents, scripts) over the same web transport, including `animation.*` Graph Editor routing to `ctx_.animationEditor` (CPU project commands direct; render start queued; status/cancel thread-safe) and the animation video GET handler. |
| `AgentController.hpp` | Owns the agent command queues and the JSON command dispatch. Transport |
| `AnimationEngineSnapshot.cpp` | cpp source |
| `AnimationEngineSnapshot.hpp` | Consistent snapshot/restore of editable engine state including cloud/dust wind drift, camera pose/speeds, weather/lights/layers, SDF smoke/bullet effect config and procedural material profiles. |
| `AnimationStudioController.cpp` | cpp source |
| `BrickTextRuntime.cpp/.hpp` | Deterministic dynamic-SDF runtime for the "v0.5.1" brick-sign cinematic (default layout 64 cells / 128 bodies): authors 5x7 (2x7 period) block glyph cells, emits one mortar backing block per filled cell (rising bottom-to-top row by row) and one hand-jittered clay brick per cell (staggered drop/settle left-to-right within each row) as `kMortarBlock`/`kBrickBlock` 192-byte dynamic records; supports configurable cell/depth/joint/origin and placement timing, deterministic seek/update and visible counts/finish time. |
| `MatrixSphereRuntime.cpp/.hpp` | Deterministic Matrix Digital Rain Sphere runtime: configures logical settings from `sceneConfiguration.matrixSphere`, owns the CPU stream descriptor table/revision (rebuilt only when settings contentHash changes), updates absolute animation time with no per-glyph CPU state or wall-clock dependence. |
| `HumanCharacterStudioController.cpp/.hpp` | Human Character Studio application runtime: owns the `CharacterGeometryLibrary`, configures the default/`sceneConfiguration.character` `CharacterInstance`, applies stable `Character.*` Animation Studio properties, rebuilds the compact analytic capsule/ellipsoid `DynamicSdfBodyGpu` snapshot without octree rebuilds, tracks diagnostics and provides region visibility/current values for the editor widget. |
| `ProceduralBiomeTextRuntime.cpp/.hpp` | Time-evolving 8-biome Lab composition for the "procedural" word cinematic: initializes `ProceduralTextureLabState` with the natural catalogue biomes (Sand_007, Grass_001, Forest_Floor_004, Mud_001, Rock_Moss_001, Canyon_Rock_001, Rough_rock_001, Snow_001), deep saturated per-biome palettes (with graph `MaterialTint`/`EdgeWear` strengths trimmed so realism layers do not wash the palette), rotated Object mapping (`kLabObjectRotationDeg = (16, -12, 0)` why the flat letter front face slices diagonally through the 3D graph volume instead of one iso-surface), `mappingScale = kLabMappingScale (0.14)` with the scene's real-world `1.0` painter scale (inverse of the old 0.01/14 tuning), per-entry `scale = 0.30` (≈0.256 material q units/metre), `noiseScale = 0.0012`, `domainWarp = 0.05`, tight band softness (`0.02`), 8 active entries, shading-only zero SDF relief and flow-time packing (`flowTimeSeconds = t * 6`); `apply(time,state)` animates overlapping left-to-right biome bands (half-width ≈0.070 ±0.004 around the 8 centres, drift .015/.004), intensities/amounts and the shader flow phase on a smooth 4 s loop. |
| `SdfVegetationSceneBuilder.cpp/.hpp` | Vulkan-free CPU builder for the SDF-repetition vegetation scene uploaded via `SdfRenderer::setVegetationScene()`: `buildGrassScene()` groups biome `VegetationBucket` samples by `patchSize` grid, picks a 5-entry biome palette from the dominant source material indices, and emits one `SDF_PRIM_GRASS` instance per occupied patch (occupancy/density, height, flowers/small plants, lean gain, spatial containers, `maxPatches` deterministic sampling); `buildLeafScene()` emits one `SDF_PRIM_LEAF_CLUSTER` per `tree::FoliageCluster` of every `LayerFoliage` tree transform (aligned to cluster normal, shared definition/material per tree model, ~0.62 m constant world leaf cell, radius/height scaling) plus scene-authored `sceneConfiguration.leafCanopies` entries `{center, radii, shape: ellipsoid|cone, density, color}`; `buildScene()` merges grass+leaf scenes. |
| `AnimationAppSceneHost.hpp/.cpp` | `AnimationSceneHost` adapter for `MyApp`: reconstructs/clears recipe layers and applies command log operations (scene/layer/object/material/stable-id brush snapshots, environment/weather/light/sky/clouds/wind/water/snow/fog, camera, render overrides, seeded simulation state) into the live engine and existing octree brush helper; never reads the selected UI brush at replay time. |
| `AnimationStudioController.hpp` | Owns the Animation Studio project/clock/registry, `AnimationCommandRuntime` + confirmed `AnimationAppSceneHost`, preview snapshot lock, deterministic seek/rebuild/validate/portable export and offline render/encode state machine (recipe/command/simulation reconstruction per render, crossfade shot pairs, EXR sequences, two-stage encode, per-sequence local-timeline MP4 rendering + batch queue, effect-track/preset ownership of smoke/bullet/particles and wall/masonry destruction, deterministic fixed-step/time sync + `destruction.*`/`masonry.*` overrides, diagnostics). |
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
| `SurfaceWaterController.hpp/.cpp` | App coordinator for the sparse surface-water/GPU-rain sim: toroidal camera tile-window maintenance (chunk/LOD independent), flattened `OctreeGpuNode` region rebuilds on window/terrain edits, per-frame `SurfaceWaterParams`/tile headers, SkyUniform tail values, octree set-2 buffer binding and deterministic-offline reset/step hooks. |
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

### Football stadium / offline environment notes
- Generic data-driven scene `graphicsPolicy` (`droplets`, `windParticles`, `windRaymarch`, `vegetation`, `grassMode`: `"sdf"|"bladed"|"none"`, `displacement`, `tessellation`) and the `VULKAN_TESSELLATION=0|1` override are applied by `MyApp` on scene activation after the headless preset; controllers only apply per-sequence render overrides. In graphicsPolicy, `vegetation=true` selects `GrassMode::Sdf` with `vegetationEnabled=false`, and `vegetation=false` selects `None` and disables `sdfVegetation`. `proceduralMaterialBases` warming and `VULKAN_SCENE_LOADED_MATERIALS` live in `MyApp::prepareLoadOptions()`/`SceneProgramScene`.
- `AnimationStudioController::applyRenderSettingsOverrides()` disables `windRaymarchEnabled` for all offline renders and honors scene-authored cloud raymarch/light step settings when no explicit override is set. `overrideVegetation` selects `GrassMode::Sdf`/`None` with `vegetationEnabled=false`.
- Live animation track application in `AnimationStudioController::applyValues()`: `environment.timeOfDay`/`environment.season`/`environment.weatherPreset` now call the smooth `WeatherSystem` setters without `applyImmediately()` (the default transition clock blends the change; explicit environment tracks pin the shot fields deterministically); `environment.clouds.densityScale` is applied to `CloudSettings::densityScale`; `settings.vegetation` toggles between `None` and `Sdf` (current value is true unless `None`, and the legacy `vegetationEnabled` mirror stays bladed-only).
- Every completed MP4 encode calls `writeMp4ExportStats()` and writes `<video basename>.json` (`format: "vulkan-mp4-stats"`, version 1) with render/encode timing, mean frame ms/fps, process resident memory, GPU heap usage/budget, total octree nodes/memory and per-layer octree/impostor/foliage stats.
- Autotest/cinematic projects are saved under `assets/animations/` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides), with `scene.path`/`sceneRecipe.sceneConfiguration.sourceScene` pointing at `assets/scenes/<scene>.vkscene`; MP4s/manifests remain under `VULKAN_ANIMATION_OUTPUT` (`output/animations`).
- `AnimationAppSceneHost::hostReset()` applies weather first and then explicit `initialEnvironment` blocks (including cloud `raymarchSteps`/`lightSteps`, dust and optional volumetric sunlight), and resolves dynamic layer ids given as numeric strings while adding by name idempotently. Every cinematic/autotest project, including the Football Stadium flyby, keeps the default single bottom-left 480 px tall green-keyed `branding-banner` overlay (authored sky/atmosphere/clouds remain) and exports new `*_banner.mp4` videos; legacy clean MP4s stay untouched.
