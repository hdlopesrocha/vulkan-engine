# Procedural TestShape slowdown — RenderDoc investigation

Status: investigation report; the flat/procedural octree shader-variant split,
active procedural brush tracking, geometry-only procedural trace, and headless
TestShape benchmark/SPIR-V guard have been applied (see §6 and the resolution
note at the end). Evidence tags follow [`README.md`](README.md): `[M]` measured
GPU timestamp, `[C]` RenderDoc capture/XML export, `[S]` source/Git/SPIR-V
observation, `[E]` estimate.

## 1. Executive summary

The TestShape Cube (`base 57`, `Pavement_Brick_001`) became roughly **7x
slower per frame** after the live 3D procedural material evaluator was
included in the octree shader prelude — and it is slow for **loaded textures
too**, not only procedural ones.

| TestShape Cube, Minimal flat, 1280x720 | Current tree | Pre-procedural octree SPIR-V control | Regression |
|---|---:|---:|---:|
| Loaded texture, default camera, GPU `[M]` | 233.85 ms | 33.49 ms | **+200.36 ms (7.0x)** |
| Loaded texture, default camera, ray-march trace `[M]` | 215.65 ms | 17.30 ms | **+198.35 ms (12.5x)** |
| Procedural texture, default camera, GPU `[M]` | 229.10 ms | — (old shader has no live path) | same flat-path cost |
| Loaded texture, fullscreen Cube, GPU `[M]` | 201.84 ms | 59.15 ms | **+142.69 ms (3.4x)** |
| Loaded texture, fullscreen Cube, trace `[M]` | 154.23 ms | 19.34 ms | **+134.89 ms (8.0x)** |
| Procedural texture, fullscreen Cube, GPU `[M]` | 199.98 ms | — | same flat-path cost |

Root cause: `OctreeRaymarchTrace.frag` (and the solid/water/telemetry octree
shaders) includes the entire live 3D procedural evaluator through
`RaymarchPrelude.glsl -> DisplacementField.glsl -> ProceduralMaterialScene.glsl
-> ProceduralMaterial3D.glsl -> ProceduralSdf.glsl`. Adding that runtime branch
grew the trace SPIR-V module from **303,560 to 407,464 bytes (+34.2%)** and
produced a **~12x trace-pass slowdown** even when the material is a loaded
texture and `Settings::displacementEnabled == false` (Minimal flat). The trace
cost is invariant to `VULKAN_PRIMARY_STEPS` (64/256/1024) and to disabling the
visibility map, which points to per-invocation shader cost (driver register
pressure/spills/occupancy and instruction footprint), not extra march steps or
extra Vulkan work.

RenderDoc confirms the Vulkan workload is unchanged between loaded and
procedural TestShape: both captures have **6 draws, 1 dispatch, 7 graphics
pipelines, 11 shader modules, 36 pipeline barriers, 22 timestamps and 11 queue
submits**, with identical shader module sizes. There is no extra pass, draw,
pipeline bind or dispatch to explain the slowdown. The cost is entirely in the
per-pixel shaders.

When true displacement is explicitly enabled (`VULKAN_DISPLACEMENT=1` /
Maximum), procedural CSG adds a second, smaller regression on top of the
baseline: fullscreen loaded 464.91 ms trace vs procedural 655.48 ms trace
(+190.57 ms, +41.0%) `[M]`.

## 2. Scope and environment

- Application: current debug build (`-O0 -g -DDEBUG`), 1280x720, hidden UI,
  local scene, video/vegetation/trees off.
- Scene: `VULKAN_TEST_SCENE=1`, default shape **Cube**, material base **57**
  (`Pavement_Brick_001`), loaded (`VULKAN_TEST_MATERIAL_PROC=0`) vs procedural
  (`VULKAN_TEST_MATERIAL_PROC=1`, MSB brush).
- GPU: AMD Radeon 680M (RADV REMBRANDT), Mesa 25.2.8, Vulkan 1.4.318,
  Ryzen 9 6900HX, Ubuntu 24.04.5, RenderDoc v1.45.
- Benchmarks use `VULKAN_BENCH_REPORT=1 VULKAN_HIDE_UI=1
  VULKAN_BENCH_EXIT_AFTER=8/12`; `[Bench]` values are GPU timestamp means
  (medians tracked separately in `timings.csv`). The default-camera Cube runs
  use `VULKAN_TEST_SCENE_CLEAN=1`; the fullscreen runs add
  `VULKAN_CAMERA="0,0,160,0,0,0"`.

Raw evidence: [`data/procedural_test/`](data/procedural_test/README.md)
(`timings.csv`, `capture_loaded.json`, `capture_proc.json`,
`shader_sizes.json`). Capture thumbnails:
[`figures/procedural_test/`](figures/procedural_test/).
The 2.1 GB `.rdc` files and XML exports stay outside the repository.

## 3. RenderDoc captures — loaded vs procedural

Capture method: the `rdtrigger` shim from
[`tools/run_capture.sh`](tools/run_capture.sh) waited for the
`[LocalScene] SDF raymarch table:` line, then triggered one capture. Both
captures were exported to XML with `renderdoccmd convert -f … -i rdc -c xml`.

| Capture | Loaded | Procedural |
|---|---:|---:|
| Frame | 11643 | 13395 |
| `.rdc` size | 2,200,270,647 B | 2,204,471,496 B |
| Chunks | 1,813 | 1,813 |
| `vkCmdDraw` | 6 | 6 |
| `vkCmdDispatch` | 1 | 1 |
| `vkCmdBeginRendering` / `vkCmdEndRendering` | 6 / 6 | 6 / 6 |
| `vkCmdPipelineBarrier2` | 36 | 36 |
| `vkCmdWriteTimestamp2` | 22 | 22 |
| `vkQueueSubmit2` submissions | 11 | 11 |
| `vkCreateGraphicsPipelines` | 7 | 7 |
| `vkCreateShaderModule` | 11 | 11 |
| `vkCreateImage` / `vkCreateImageView` | 86 / 1,045 | 86 / 1,045 |
| `vkCreateBuffer` | 41 | 41 |
| `vkUpdateDescriptorSets` | 1 | 1 |

[`[C]`] Both captures contain the same final-frame pass sequence:

1. Cull dispatch (`vkCmdDispatch`), then the primary trace render scope with
   **three RGBA32F attachments** and a fullscreen `vkCmdDraw` using the
   `OctreeRaymarchTrace` module (**407,464 B**).
2. A second fullscreen render scope with two sequential draws: solid shade
   (`OctreeRaymarchShade`, **898,140 B**) and water shade
   (`OctreeRaymarchWaterShade`, **805,056 B**).
3. Auxiliary/post-processing scopes and the ImGui draw.

The only capture difference is the material state: the procedural capture
uses the MSB brush (`0x80000000 | 57`) and the binding-45 profile table record
for base 57 (`componentB.w = 1`); the loaded capture uses brush 57 and the
baked source layer. The resulting images differ only inside the Cube
(thumbnail difference mean RGB ≈ (3.26, 2.72, 2.33), bounding box
`(320, 80)–(944, 688)`) `[C]`.

**Conclusion:** RenderDoc rules out an extra fullscreen pass, extra draw,
extra dispatch, descriptor/pipeline churn, memory traffic or CPU-side pass
overhead. The slowdown lives inside the per-pixel octree shaders themselves.

## 4. Shader evidence

The octree prelude walks this include chain on every octree entry point:

```
OctreeRaymarchTrace.frag
  -> includes/octree/RaymarchPrelude.glsl
    -> includes/octree/DisplacementField.glsl
      -> includes/procedural/ProceduralMaterialScene.glsl
        -> includes/procedural/ProceduralMaterial3D.glsl
          -> includes/procedural/ProceduralSdf.glsl
```

The procedural branch is guarded at runtime in `rmDisplacementParams()` /
`rmBaseFieldEx()` (`if (d.procedural) { … procMaterial3DSolidWorld(…) … }`),
so the driver cannot remove it from the loaded-texture or Minimal-flat path.
The same include chain also reaches the solid and water shading passes through
`MaterialMixSample.glsl` (`proc3BrushEnabled` / `procEvaluateMaterial3D`).

Compiled with the project's `glslc --target-env=vulkan1.3 -Ishaders/includes`
flags, comparing pre-procedural `c71fe61a` with the current tree `[S]`:

| Module | Old bytes | New bytes | Growth | Old functions → new | Old calls → new | Old branches → new |
|---|---:|---:|---:|---:|---:|---:|
| `OctreeRaymarchTrace` | 303,560 | 407,464 | **+34.2%** | 162 → 190 | 429 → 551 | 469 → 580 |
| `OctreeRaymarchShade` | 770,708 | 898,140 | +16.5% | 326 → 363 | 1,050 → 1,203 | 1,217 → 1,337 |
| `OctreeRaymarchWaterShade` | 677,068 | 805,056 | +18.9% | 282 → 319 | 917 → 1,072 | 1,041 → 1,163 |
| `OctreeRaymarchTelemetry` | 307,228 | 411,308 | +33.9% | 163 → 191 | 438 → 561 | 478 → 590 |

Trace disassembly grows from 18,295 to 24,475 lines (+34.3%), `OpLoad` from
3,058 to 4,157 (+35.9%), and `OpAccessChain` from 1,031 to 1,471 (+42.7%).
That is a large amount of cold procedural code embedded in the hottest
fullscreen shader; on RADV the added address/register footprint and cold
function graph is the plausible source of the per-pixel issue-rate/occupancy
collapse (the runtime A/B below measures the effect; no GPU duration counter
is available on this RADV host, matching the earlier RenderDoc report).

## 5. Timing A/B evidence

All rows are 1280x720, hidden UI, local TestShape Cube, material base 57.

| Case | Variant | Frames | GPU mean `[M]` | Trace `[M]` | Solid shade `[M]` | Trace share |
|---|---|---:|---:|---:|---:|---:|
| Default camera, Minimal flat | loaded | 8 | 233.85 ms | 215.65 ms | 17.17 ms | 92% |
| Default camera, Minimal flat | procedural | 8 | 229.10 ms | 209.94 ms | 17.97 ms | 92% |
| Default camera, Minimal flat, `VULKAN_PRIMARY_STEPS=256` | loaded | 8 | 237.80 ms | 219.14 ms | 17.55 ms | 92% |
| Default camera, Minimal flat, `VULKAN_PRIMARY_STEPS=64` | loaded | 8 | 234.41 ms | 216.19 ms | 17.21 ms | 92% |
| Default camera, Minimal flat, `VULKAN_VISIBILITY=0` | loaded | 8 | 243.31 ms | 222.67 ms | 17.72 ms | 92% |
| Fullscreen camera, Minimal flat | loaded | 12 | 201.84 ms | 154.23 ms | 46.60 ms | 76% |
| Fullscreen camera, Minimal flat | procedural | 12 | 199.98 ms | 151.73 ms | 47.23 ms | 76% |
| Default camera, **old octree SPIR-V control** | loaded | 12 | **33.49 ms** | **17.30 ms** | 15.07 ms | 52% |
| Fullscreen camera, **old octree SPIR-V control** | loaded | 12 | **59.15 ms** | **19.34 ms** | 38.80 ms | 33% |
| Fullscreen camera, `VULKAN_DISPLACEMENT=1` | loaded | 8 | 507.29 ms | 464.91 ms | 41.33 ms | 92% |
| Fullscreen camera, `VULKAN_DISPLACEMENT=1` | procedural | 8 | 695.92 ms | 655.48 ms | 39.52 ms | 94% |

Notes:

- **Old SPIR-V control `[S/M]`:** the exact same current `bin/app`, scene,
  settings and C++ were run with only the four octree `.spv` files replaced
  by their `c71fe61a` pre-procedural builds (built with the same `glslc`
  command) and the corresponding warm pipeline cache. The loaded default
  camera drops from **233.85 to 33.49 ms GPU** and the trace from **215.65 to
  17.30 ms**; the fullscreen Cube drops from **201.84 to 59.15 ms GPU** and
  trace from **154.23 to 19.34 ms**. This isolates the regression to the
  octree shader change, not to C++ recording, scene content or GPU clock.
- **Step budget and visibility are not the bottleneck `[M]`:** changing
  `VULKAN_PRIMARY_STEPS` from 1024 to 64 leaves the trace at 216–219 ms, and
  `VULKAN_VISIBILITY=0` gives 222.67 ms. A normal march-budget or
  visibility-map problem would change those; this cost is paid per invocation
  even on the flat path.
- **Procedural flat vs loaded is essentially equal `[M]`:** in Minimal flat,
  the procedural material's geometry path is disabled by `displacementEnabled
  = false`, so both only shade differently; the measured difference is within
  noise (`+0.6–0.9 ms` solid shade on the fullscreen Cube). The slowdown the
  user sees when selecting a procedural TestShape is therefore mostly the
  global shader-linking regression that already affects the loaded texture.
- **When displacement is active `[M]`:** `VULKAN_DISPLACEMENT=1` also stamps
  the configured height displacement onto every mapping-enabled material in
  `setupTexturesFinish()`, so the loaded row is not a "no displacement" row;
  the differential between procedural and loaded in that mode
  (**+190.57 ms trace, +41%**) is the live `procMaterial3DSolidWorld` /
  `proc3FamilyFields` cost over the same in-band march path. Default-camera
  rows for the same flag were ~1055–1082 ms trace for both and are dominated
  by the global displacement band plus the shader regression.
- **Shading path `[S/M]`:** `evaluateCornerMix()` evaluates
  `procEvaluateMaterial3D()` for every procedural contribution:
  `proc3FamilyFields()` (13-family branch tree) plus two 2-octave
  `proc3Fbm()` calls (`procTileFbm3` → `procTilePerlin3` with 8 corner hashes
  per octave). In this Minimal flat test its extra solid-shade cost is small
  (+0.6 ms fullscreen) compared with the trace regression, but it bloats the
  solid/water shade modules by 16.5%/18.9% and will scale with procedural
  coverage, multi-material blends and Maximum secondary-ray shading.
- **Global activation hazard `[S]`:** `MyApp::preRenderPass()` calls
  `ProceduralMaterialGenerator::hasActiveSdfMaterials()` over all 113
  catalogue profiles. Every profile defaults to `sdfEnabled = true`
  (`resetProceduralTextureSettings`), so the check returns true even when the
  scene uses only loaded-texture brushes; with `displacementEnabled = true`
  this sets `ubo.displacementEnabled = 1`, expands root rejection boxes by
  `maxSdfReliefMeters()` and selects the displaced budget globally. The
  Minimal-flat default added in the previous change masks that for the
  default preset, but Maximum/loaded scenes still pay it.

## 6. Suggested improvements (prioritized)

| ID | Severity | Change | Expected effect |
|---|---|---|---|
| P0 | Critical | **Split flat/base octree pipelines from the procedural-CSG pipeline.** Compile trace/solid-shade/water-shade/telemetry with a `OCTREE_NO_PROCEDURAL_SDF`-style define (or a SPIR-V specialization constant and two pipeline variants) that excludes `ProceduralMaterialScene`/`ProceduralMaterial3D` and the procedural branches. Select the flat variant when `ubo.displacementEnabled == 0` (Minimal flat, loaded-only scenes) and lazily create/use the procedural variant when a procedural brush or true procedural CSG is active. | Removes the entire cold evaluator from the hot flat shader; the old-SPIR-V control already demonstrates **17.3 ms trace / 33.5 ms GPU** for default Cube and **19.3 ms trace / 59.2 ms GPU** fullscreen, vs the current **215 ms / 234 ms** and **154 ms / 202 ms**. |
| P1 | High | **Track active procedural materials instead of all 113 defaults.** Expose the set/count/max relief of procedural base brushes actually referenced by the active scene/material mix; use it for `hasActiveSdfMaterials()`, `maxSdfReliefMeters()`, the `ubo.displacementEnabled` gate and the Renderer's pipeline-variant selection. Keep a conservative fallback only when a procedural brush is present. | Loaded-only scenes stay on the flat pipeline even under Maximum; avoids root-box expansion and in-band displacement budget for unrelated materials. |
| P2 | High | **Separate geometry-only procedural SDF from shading.** Give the raymarcher a lean `proc3SolidFields`/family evaluator that omits shading-only outputs and fBm; keep `procEvaluateMaterial3D()` for shading. If possible specialize one family branch per pipeline/compute dispatch or hoist family selection outside the per-sample branch tree. | Shrinks trace/shade module sizes and register pressure; cuts per-sample CSG work for `VULKAN_DISPLACEMENT=1`/Maximum procedural surfaces (~190 ms differential on the fullscreen Cube) and makes future family additions cheaper. |
| P3 | Medium | **Reduce procedural shading detail cost.** `procEvaluateMaterial3D()` currently runs two independent 2-octave 3D fBm fields (four `procTilePerlin3` octaves = 32 corner-gradient evaluations per shaded contribution). Reuse `detail` for grain, use the cheaper analytic `proc3Wave` for one channel, or sample the already-generated slice/cache for the micro-detail modulation while keeping the 3D composition for albedo/component weights. A/B the look on all 13 family representatives. | Cuts procedural shade cost and code size; especially relevant under Maximum shadows/GI/reflections and mixed materials. |
| P4 | Medium | **Add a flat-path and shader-size guard.** Add a fast headless TestShape Cube benchmark (loaded + procedural, Minimal flat and displacement-on) to `scripts/test_procedural_materials.sh` or a new `scripts/bench_procedural_testshape.sh`, and fail if trace GPU exceeds a budget or if the trace/shade SPIR-V sizes exceed a threshold. Keep a RenderDoc event-count check (`6 draws / 1 dispatch`) for regressions. | Prevents another "suddenly slow" shader-link regression from landing unnoticed; documents the cold-compile/cache cost. |
| P5 | Low | **Guard pipeline-cache cost for the new variants.** Use `scripts/pipeline_cache_snapshot.sh` per variant; create the heavy procedural pipeline lazily only on first procedural use, and log which variant is active. | Preserves warm startup for loaded/Minimal users while keeping the procedural path available. |

### Recommended implementation prompt (copy-paste)

```text
Goal: fix the TestShape Cube slowdown (233 ms -> ~33 ms GPU target on loaded
Minimal flat) without removing live 3D procedural materials from procedural
brushes or Maximum.

Context:
- Current `OctreeRaymarchTrace.frag` -> `RaymarchPrelude.glsl` ->
  `DisplacementField.glsl` -> `ProceduralMaterialScene.glsl` ->
  `ProceduralMaterial3D.glsl` -> `ProceduralSdf.glsl` links the full 3D
  procedural evaluator into every octree shader. Trace SPIR-V is 407,464 B
  vs 303,560 B at c71fe61a (+34.2%); runtime is 215 ms trace / 234 ms GPU
  on the default TestShape Cube and 154 ms / 202 ms on a fullscreen Cube even
  with a loaded texture and Minimal flat (`displacementEnabled == false`).
- Swapping only the four octree SPIR-V files to c71fe61a recovers 17.3 ms
  trace / 33.5 ms GPU (default) and 19.3 ms / 59.2 ms (fullscreen).
- RenderDoc shows identical 6 draws / 1 dispatch / 7 pipelines / 11 shader
  modules between loaded and procedural captures; no extra Vulkan work.
- `hasActiveSdfMaterials()` currently scans all 113 default profiles (all
  `sdfEnabled = true`), activating `ubo.displacementEnabled` globally when
  the master switch is on, even for loaded-only scenes.

Steps:
1. Add a compile-time variant for the octree shaders (e.g.
   `OCTREE_NO_PROCEDURAL_SDF`) or a specialization-constant pipeline variant
   that completely excludes `ProceduralMaterialScene.glsl` /
   `ProceduralMaterial3D.glsl` and all `d.procedural`/`proc3*` branches from
   `DisplacementField.glsl`, `RaymarchPrelude.glsl`, `MaterialMixSample.glsl`
   and the octree entry points. Keep the existing full variant for live
   procedural geometry/material shading.
2. Select the flat variant when the frame has no active procedural material
   CSG path (`ubo.displacementEnabled == 0` or no active procedural brush).
   Create the procedural variant lazily and log the selected variant once.
3. Replace the all-defaults scan in `ProceduralMaterialGenerator::
   hasActiveSdfMaterials()/maxSdfReliefMeters()` with a check over procedural
   base brushes actually referenced by the active scene/material mix (keep a
   safe fallback when a procedural brush is loaded). Use the result to drive
   `ubo.displacementEnabled`, `ubo.displacementMaxBound` and variant choice.
4. In the procedural producer, split the geometry-only solid/gap SDF path used
   by `rmBaseFieldEx` from the shading-only output/fBm path; make sure the
   trace (no shading) never computes shading fBm and the shading pass does not
   recompute geometry-only work twice. For the shading evaluator, reduce the
   two independent 2-octave `proc3Fbm` calls (reuse detail for grain or use the
   analytic periodic wave for one channel) if the visual A/B on the 13 family
   representatives stays acceptable.
5. Add a headless TestShape Cube benchmark/check for loaded and procedural
   (Minimal flat + `VULKAN_DISPLACEMENT=1`, default and close camera) and a
   SPIR-V size guard around the trace module.

Acceptance:
- `make -j8 debug` passes.
- Default-camera loaded TestShape Cube Minimal flat: trace <= 25 ms and GPU
  <= 45 ms on the reference host (old-shader control: 17.3 / 33.5 ms).
- Fullscreen loaded/procedural Minimal flat: trace <= 30 ms, GPU <= 70 ms.
- Procedural TestShape still renders the live 3D composition when the
  procedural/CSG variant is active; Maximum + `VULKAN_DISPLACEMENT=1` remains
  validation-clean and produces the expected displaced/procedural screenshot.
- RenderDoc capture remains 6 draws / 1 dispatch / 7 graphics pipelines;
  loaded-only scenes never bind the procedural shader variant.
- Run `scripts/test_procedural_materials.sh` and `scripts/test_surface_mapping.sh`;
  keep logs/run.log free of validation errors.
```

### Optional follow-up prompt (procedural-only path)

```text
Goal: make live 3D procedural CSG and shading cheaper once the flat/procedural
pipeline split is in place.

Evidence: fullscreen TestShape Cube with `VULKAN_DISPLACEMENT=1`: loaded
464.91 ms trace vs procedural 655.48 ms trace (+190.57 ms, +41%); procedural
flat shading is only +0.6 ms over loaded in Minimal, while the solid shade
module is 898,140 B (+16.5%) and contains two 2-octave 3D fBm calls per
procedural contribution.

Do:
1. Profile `proc3FamilyFields` / `procMaterial3DSolidWorld` per family with a
   representative base and count the per-march-sample work; specialize the
   family branch (or hoist the family/subtype selection) so the trace only
   compiles/executes the active family's structural recipe.
2. Split `Proc3Fields` into geometry-only and shading-only outputs; remove
   hash/fBm work from the geometry path and remove unused geometry work from
   `procEvaluateMaterial3D`.
3. Replace one of the two `proc3Fbm` calls in `procEvaluateMaterial3D` with
   the analytic periodic wave or reuse the detail field; keep the four-role
   colour/component mix and organic blends intact. A/B all 13 family
   representatives at 1024 textures and compare screenshots/benchmarks.
4. Re-run `scripts/test_procedural_materials.sh`, add `VULKAN_BENCH_REPORT=1`
   for all 113 bases' generation timing, and record the new trace/shade SPIR-V
   sizes and GPU timings.
```

## 7. What not to do

- Do not remove the live 3D evaluator from the default procedural path; the
  regression is from linking it into the **flat** path and from its size/cost,
  not from the feature existing.
- Do not mask the issue by only lowering `VULKAN_PRIMARY_STEPS` or disabling
  visibility: both measured A/Bs leave the trace at ~215–223 ms.
- Do not use the RenderDoc capture size (2.1 GB) as a metric; the captures
  contain the full 156-layer texture arrays and are mostly resource dumps.

## 8. Resolution (applied)

- `OCTREE_NO_PROCEDURAL_SDF` flat variants are compiled for
  `OctreeRaymarch{Trace,Shade,WaterShade,Telemetry}.frag` (`*Flat.frag.spv`),
  completely excluding `ProceduralMaterialScene.glsl`/`ProceduralMaterial3D.glsl`
  and all `d.procedural`/`proc3*` branches from `DisplacementField.glsl`,
  `RaymarchPrelude.glsl`, `solid/Displacement.glsl` and `MaterialMixSample.glsl`.
  `OctreeRaymarchRenderer` builds flat pipelines eagerly and creates procedural
  trace/shading pipelines lazily, logging the selected `trace=/shade=` variant
  once. Loaded-only frames use `trace=flat shade=flat`; procedural Minimal flat
  uses `trace=flat shade=procedural` (official flat trace speed + live 3D
  material shading); active procedural CSG uses both procedural variants.
- Procedural trace/telemetry compile with `OCTREE_PROCEDURAL_GEOMETRY_ONLY`:
  only the geometry solid/gap SDF path is kept; shading fBm/albedo evaluator,
  `Proc3Sample`, scalar helpers and styling-only bump/accent-mask work are
  compiled out. `procEvaluateMaterial3D` builds `Proc3Fields` once and uses
  analytic `proc3Wave1` for grain instead of a second 2-octave fBm.
- `LocalScene` records each layer's referenced procedural brush bases and raw
  brush indices in `OctreeRaymarchTable` (`layerProceduralBrushes`,
  `layerBrushIndices` and their sorted `activeProceduralBrushes`/
  `activeBrushIndices` unions). `MyApp::preRenderPass()` passes the raw active
  brush indices to `ProceduralMaterialGenerator::setActiveSceneBrushes()`, which
  expands procedural brushes and explicit Texture Mixer entries carrying
  per-entry MSB through `MaterialMixLibrary`; `hasActiveProceduralMaterials()`,
  `hasActiveSdfMaterials()` and `maxSdfReliefMeters()` check only that active
  set (conservative all-profile fallback only when unconfigured or an active
  procedural brush is unresolvable). `MyApp::preRenderPass()` uses these for
  `ubo.displacementEnabled`, `ubo.displacementMaxBound` and variant choice.
- `scripts/bench_procedural_testshape.sh` runs the headless TestShape Cube
  loaded/procedural × Minimal flat/`VULKAN_DISPLACEMENT=1` × default/fullscreen
  matrix with trace/GPU budgets (default loaded flat trace <=25 ms/GPU <=45 ms,
  default procedural flat trace <=30 ms/GPU <=55 ms, fullscreen
  loaded/procedural flat trace <=30 ms/GPU <=70 ms), validation and
  variant-binding assertions, plus the trace SPIR-V size guard
  (`OctreeRaymarchTraceFlat` <= 330,000 B, procedural <= 420,000 B, flat
  smaller). Warm-up runs select the procedural Minimal-flat and procedural CSG
  variants before measurement so a cold RADV cache compile is kept out of the
  timed frames; the persistent warm cache is reused across cases and runs. The
  guard is also in `scripts/test_procedural_materials.sh`.
- Measured on the reference host (debug build, `scripts/bench_procedural_testshape.sh`,
  all validation-clean): default loaded Minimal flat **15.8 ms trace / 30.3 ms GPU**
  (old-shader control 17.3 / 33.5 ms), default procedural flat **15.7 / 34.4 ms**,
  fullscreen loaded flat **16.5 / 51.4 ms** and fullscreen procedural flat
  **16.4 / 61.0 ms**, all inside their budgets. Procedural CSG displacement
  takes **1148.6 ms trace / 1164.9 ms GPU** (default) and **670.8 / 710.0 ms**
  (fullscreen), using the geometry-only procedural trace and full procedural
  shading; it is correctness-gated rather than time-budgeted.
