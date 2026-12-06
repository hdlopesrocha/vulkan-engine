# Iteration 4 performance plan: RenderDoc + callgrind

Companion to [`performance_iteration4.tex`](performance_iteration4.tex). This
file is the actionable plan: the measured snapshot, the issue register with
copy-paste prompts, and the phased execution order. The report owns the
evidence tables and figures; this file owns the work.

Measurements are `-O0 -g -DDEBUG`, 1280x720, hidden UI, local scene, AMD
Radeon 680M (RADV, Mesa 25.2.8), Ryzen 9 6900HX. `[Bench]` averages are GPU
timestamps; the A/B rows isolate one variable at a time.

## Snapshot

| Case | Load | GPU | Raymarch trace | Shading | CPU update+record |
|---|---:|---:|---:|---:|---:|
| Main default | 15.35 s | 45.25 ms | 40.02 ms | 4.58 ms | 7.45 ms |
| Main cork | 15.13 s | 168.17 ms | 107.36 ms | 57.70 ms | 13.30 ms |
| Main no trees | 7.05 s | 44.80 ms | 39.70 ms | 4.36 ms | 6.95 ms |
| Test | 0.02 s | 65.49 ms | 60.68 ms | 4.01 ms | 4.60 ms |
| Lisbon default | 64.59 s | 246.29 ms | 122.59 ms | 123.18 ms | 6.53 ms |
| Lisbon no trees | 41.94 s | 246.07 ms | 122.12 ms | 123.41 ms | 6.21 ms |
| Madeira default | 40.87 s | 195.41 ms | 66.25 ms | 128.58 ms | 6.09 ms |
| Madeira no trees | 17.39 s | 188.17 ms | 64.06 ms | 123.58 ms | 4.92 ms |

Isolation A/B (same camera, one switch):

| Variant | GPU delta | Where it lands |
|---|---:|---|
| Main, validation off | +0.17 ms | CPU record 3.91 -> 1.60 ms (-59%) |
| Main, shadows off | -2.59 ms | shading 4.58 -> 1.62 ms |
| Test, shadows off | -2.88 ms | shading 4.01 -> 1.42 ms |
| Lisbon, shadows off | -41.31 ms | shading 123.18 -> 84.60 ms |
| Lisbon, reflections off | -60.73 ms | shading 123.18 -> 66.72 ms |
| Madeira, reflections off | -53.31 ms | shading 128.58 -> 77.07 ms |

Two facts drive the plan:

1. **The raymarch trace is the frame floor, and it is not scene-bound.** Test
   (898 nodes) costs 60.68 ms of trace, Main (683,522 nodes) 40.02 ms. The
   pass is fullscreen 1280x720 with a 1024-step budget; cost scales with
   pixels and steps, not with node count.
2. **The shading pass is water-bound.** Main shades in 4.58 ms, Lisbon and
   Madeira in 123-129 ms. Shadows and reflections account for most of it.

## Issue register

| ID | Severity | Measured cost | Fix |
|---|---|---|---|
| T1 | Critical | Trace is 88% of Main, 93% of Test, 50% of Lisbon | Instrument primary steps, then distance-adaptive budget + sky/horizon early-out; verify with a 1024/512/256 A/B |
| T2 | Critical | Water shading: reflections -60.7 ms/24.7%, shadows -41.3 ms/16.8% (Lisbon) | Split water vs terrain shading; SSR/coarse reflection for far water; distance-scaled shadow steps |
| T3 | High | Forest adds 22.7 s to Lisbon, 23.5 s to Madeira, 8.3 s to Main load, for 0.2-7 ms of default-view cost | Build view-prioritized, publish layers progressively, defer far families |
| T4 | High | Stamp phase 7.2-8.1 s; impostor bake is the rest of the 19-23 s | Reuse the shared model cache, reduce far-family bake tier, move stamping onto more workers |
| T5 | High | Raymarch table build: Lisbon 4.08 s, Madeira 2.85-3.75 s, Main 0.67 s, single-threaded | Parallelize per layer/root with the existing per-thread contexts; keep the table hash |
| T6 | Medium | CPU record 3.91 ms with validation, 1.60 ms without; update 3.53 ms; 53.4% of frame CPU is the debug allocation backtrace | Gate the allocation backtrace, drop validation from benchmark builds; trim per-frame record allocations |
| T7 | Medium | 16/16 roots on Lisbon (RM_MAX_ROOTS), 2.40 M nodes (76% of NODE_CAP) | Log headroom, raise the shader root limit or page the root table |
| T8 | Low | Table upload 98-226 ms per revision | Upload only changed roots; use a persistent mapped ring |
| T9 | Low | `[Bench] frames=129` for a 128-frame request | Fix the off-by-one so reports match the request |
| T10 | Medium | A shader edit invalidates the RADV pipeline cache: one OctreeRaymarch pipeline compiled in 364 s | Snapshot/restore `bin/pipeline_cache.bin` for shader A/Bs; compile pipeline libraries ahead of time |
| T11 | High | Debug allocation backtrace: `backtrace_symbols` 44.0% inclusive, `allocatePrimaryCommandBuffer` 53.4% | Gate the backtrace behind `VULKAN_ALLOC_TRACE=1` or capture it only on the first N allocations |
| T12 | Low | Idle audio FFT 0.56% + per-frame diagnostics logging 3.7% of frame CPU | Skip the analyzer without a source; rate-limit per-frame diagnostics |
| T13 | Medium | Dense crown overdraw: 62 layers max, 35 at p99, 10.5% coverage (Main cork) | Card LOD / impostor fallback for the near crowns; the 512 m cull cannot remove them |

## T1 - primary raymarch trace

**Implementation status (landed).** `VULKAN_PRIMARY_STEPS` (64..1024, default
1024) feeds `pc.primarySteps`; the trace writes `rmDebugIterations` into the
hit record's `meta.w`, and debug mode 64 (`PrimaryMarchIterations`) renders the
split-path heat over a 1024 ramp. Measured A/B (trace ms, 1024/512/256):
Test 60.25 / 60.30 / **31.54**; Main 39.96 / 39.68 / **49.03**. Test is
step-bound and halves at 256; Main is not helped by 512 and the 256 run
regressed (re-check the table/content timing before trusting that number). The
knob is the A/B tool; the default is unchanged. A shader edit still costs
354 s (single-pass) + 249 s (split) of RADV pipeline compile (T10).

**Evidence.** `[Bench] traversal`: Main 40.02 ms, Test 60.68 ms, Lisbon
122.59 ms, Madeira 66.25 ms. Test has 898 nodes and is slower than Main's
683,522. The split trace pass (`OctreeRaymarchTrace.frag`) runs
`RM_MAX_STEPS = 1024` (`shaders/includes/octree/RaymarchPrelude.glsl:215`) per
pixel, fullscreen (`recordFullscreenDraw`, `OctreeRaymarchRenderer.cpp:632`),
and writes three RGBA32F hit records plus depth. The debug view 55 map
(`figures/iteration4/march_heat_cork.png`) shows the near ground at 8--40
steps and the distant ridge band saturated at the 128-step display clamp.

**Why it matters.** At 45.25 ms Main is GPU-bound by a pass that a mostly-sky
frame does not need. If the trace can skip or bound empty-space marching, the
whole scene family gets faster without touching shading.

**Prompt.**

```
Goal: cut the octree raymarch trace cost without changing the default/cork
captures by more than the existing screen-epsilon tolerance.

Context: Main default 45.25 ms GPU, trace 40.02 ms; Test 65.49 ms GPU, trace
60.68 ms with only 898 nodes. Trace is a fullscreen pass with RM_MAX_STEPS
1024 in shaders/includes/octree/RaymarchPrelude.glsl. The split path's hit
record is three RGBA32F attachments; the shading pass is cheap (4-5 ms).

Steps:
1. Add a primary-step counter to the trace output (a spare channel in the hit
   record or a debug mode) so the step distribution is visible; keep it
   behind a debug flag so the default path does not pay for it.
2. A/B RM_MAX_STEPS 1024/512/256/128 on Test and Main with
   VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER=64. Record [Bench]
   traversal and take exit screenshots.
3. Add an explicit sky/horizon early-out: if the ray leaves every root
   interval without a candidate, return the cleared record immediately.
4. Scale the primary step budget by distance/screen-space cell size, keeping
   the shadow pass's separate budget untouched.
5. Validate: make -j8 debug, normal validation clean, pixel-diff the
   default/cork/Test screenshots against the 1024-step baseline.

Acceptance: Test trace <= 45 ms and Main trace <= 30 ms with no visible
regression; if the 256-step A/B is within noise, keep 1024 and stop.
```

## T2 - water shading (reflections and shadows)

**Implementation status (landed opt-in).** The shading body bounds the
reflection lobe at 900 m and the surface shadow at 1400 m (fade from 1000 m),
behind `VULKAN_WATER_DISTANCE_CAPS=1` (`pc.flags` bit 2). Caps-on Lisbon:
121.73 ms GPU (trace 117.24, shading 3.67) vs 246.29 / 123.18 baseline; the
no-reflections control is 119.93 / 3.65, so the reflection lobe is fully gated.
The image cost is visible (the Tagus becomes flat cyan), so the default keeps
the pre-T2 water and the follow-up is a reflection LOD, not a distance cut.

**Evidence.** Lisbon shading 123.18 ms; `VULKAN_NO_REFLECTIONS` 66.72 ms
(-56.46 ms); `VULKAN_NO_SHADOWS` 84.60 ms (-38.58 ms). Madeira shading
128.58 -> 77.07 ms with reflections off. Main shading is only 4.58 ms, so the
cost follows the water pixels, not the pass.

**Prompt.**

```
Goal: make the octree shading pass proportional to visible water work.

Context: Lisbon default 246.29 ms GPU (trace 122.59, shading 123.18) and
Madeira 195.41 ms (trace 66.25, shading 128.58). A/B: no reflections saves
56.5 ms (Lisbon) and 51.5 ms (Madeira); no shadows saves 38.6 ms (Lisbon).
Main, which sees little water, shades in 4.58 ms.

Steps:
1. Add per-pixel water/terrain/shadow/reflection timers or a debug mode that
   classifies the shading cost; confirm the water share against the A/B.
2. Replace the per-pixel inline reflection march with a coarse reflection
   probe or SSR limited to a screen-space radius; fall back to the sky cube
   beyond it.
3. Scale SDF shadow steps by distance and surface type; skip shadow rays for
   water when the sun lobe is below the horizon/roughness gate.
4. Re-run lisbon/madeira with VULKAN_NO_REFLECTIONS / VULKAN_NO_SHADOWS to
   keep the A/B deltas in the report.
5. Validate: make -j8 debug, normal validation, compare the water screenshots
   at the default camera and a close camera.

Acceptance: Lisbon <= 190 ms and Madeira <= 160 ms at the default camera with
no visible reflection loss on the close view.
```

## T3 - forest build vs visibility

**Evidence.** Lisbon load 64.59 s with forest, 41.94 s without (+22.66 s);
forest build 21.42 s, stamp 7.23 s. Madeira 40.87 vs 17.39 s (+23.48 s);
forest 23.44 s, stamp 7.80 s. In the same default views the tree cost is
+0.22 ms (Lisbon) and +7.24 ms (Madeira) of GPU time, because the root/card
cull drops nearly all forest work.

**Prompt.**

```
Goal: stop paying a 20+ second forest build for content that the default
view culls anyway.

Context: Lisbon +22.7 s load, Madeira +23.5 s, Main global forest +8.3 s.
The same default frames measure 0.2-7 ms of tree cost. Stamping is 7.2-8.1 s
of the 19-23 s build; the rest is generation/bake. The shared tree-model cache
already deduplicates models across scenes.

Steps:
1. Build and publish the near family/root first, then let far families
   continue in the background; do not block LocalScene::loadScene on far
   stamps.
2. Derive the initial family order from the loader camera's view frustum and
   distance; rebuild order only when the camera leaves the cached set.
3. Lower the impostor bake tier for families that are beyond N metres at the
   loader camera (reuse the current 48-view atlas for near families only).
4. Keep VULKAN_NO_TREES as the exact no-forest path and log the per-family
   stamp time so the next A/B is attributable.
5. Validate: scripts/test_trees.sh, the forest close view, and a load-time
   comparison with VULKAN_NO_TREES.

Acceptance: Lisbon/Madeira load <= 40 s with the default camera and no
change to the close forest view; Main load <= 12 s.
```

## T4 - impostor bake / stamp throughput

**Evidence.** `[GlobalTrees] placed and stamped in 19.19 s` (stamp 7.82 s),
Lisbon 21.42 s (stamp 7.23 s), Madeira 23.44 s (stamp 7.80 s). `[TreeImpostor]
bake quality: row1/3 full, row0/2 half, view workers=4`.

**Prompt.**

```
Goal: shorten the stamp phase and keep the bake tier A/B honest.

Steps:
1. Measure stamp scaling with the worker count already used by the forest
   builder (1/2/4/8); log the per-instance and per-node rates.
2. Split the stamp into independent per-root units sized to the thread pool;
   remove any shared counter/lock that serialises node emission.
3. Keep the bake-tier table (near full, far half) but make the tier a
   per-family parameter derived from the loader camera distance.
4. Validate: same instance/node counts as the current logs, scripts/test_trees.sh.
```

## T5 - raymarch table build is single-threaded

**Evidence.** Lisbon 4.08 s (2.40 M nodes), Madeira 2.85 s (2.20 M nodes),
Main 0.67 s (683 k nodes), publisher 90-226 ms. The build runs on the content
worker while the render thread waits for the revision.

**Prompt.**

```
Goal: parallelise Scene::buildRaymarchTable across layers/roots without
changing the node order or the published hash.

Steps:
1. Use the existing per-thread Octree contexts; one task per layer, merge in
   layer order so the node record order stays identical.
2. Keep the failure path: if any layer task throws, publish nothing.
3. Verify with VULKAN_RAYMARCH_VERIFY=1 (or the existing VERIFY MATCH log) and
   compare the full table hash with the serial build.
4. Validate: Main/Lisbon/Madeira table nodes, roots and hash unchanged.
```

## T6 - per-frame CPU

**Evidence.** Main cpu_update 3.53 ms + cpu_record 3.91 ms; with validation off
record drops to 1.60 ms (-59%), update is unchanged. Test record 4.18 ms with
only 898 nodes. Callgrind shows 53.4% of the frame-path instructions are the
debug allocation backtrace (T11), so the engine's own record work is a small
share. The GPU is the current limiter, but the record path is the next
ceiling for light scenes and high-refresh displays.

**Prompt.**

```
Goal: keep the per-frame CPU under 4 ms without validation, and make the
validation and backtrace costs visible instead of silent.

Steps:
1. Land T11 (gate the allocation backtrace) first; then re-run the callgrind
   Test profile with VULKAN_NO_VALIDATION=1 to see the real engine cost.
2. Remove per-frame heap allocation and descriptor-set rewrites from the
   record path (reuse the frame ring and cached sets).
3. Add explicit cpu_record sub-timers for culling, UBO build, descriptor
   update and barrier recording.
4. Validate: make -j8 debug and a normal validation run.
```

## T7 - root and node budget headroom

**Evidence.** Lisbon: 2,403,722 nodes / 16 roots, exactly `RM_MAX_ROOTS`;
Main: 683,522 / 11; Madeira: 2,195,168 / 11. `NODE_CAP` is 3,145,728, so
Lisbon has 23.6% headroom and exactly zero root headroom.

**Prompt.**

```
Goal: make the root/node budget observable and remove the 16-root cliff.

Steps:
1. Log `roots/16` and `nodes/NODE_CAP` with a warning at >=80%.
2. Add a second root page or raise RM_MAX_ROOTS to 32 behind a specialization
   constant; keep the shader root loop unrolled as today.
3. Add a scene-loader assertion that a new landmark cannot silently exceed
   the root budget.
4. Validate: Lisbon (16 roots) renders identically, then add a 17th test root.
```

## T8 - table upload

**Evidence.** Publish 90-226 ms per revision (Main cork 226 ms), dominated by
the device-local upload of 65-230 MB.

**Prompt.**

```
Goal: cut the revision publish below 50 ms.

Steps:
1. Track changed roots and upload only their node ranges (the buffer is
   persistently mapped on the host side).
2. Keep the full-upload path for the first revision and for a hash mismatch.
3. Validate: table hash and rendered frame unchanged.
```

## T9 - measurement hygiene

```
Goal: make reports reproducible.

1. Fix the `[Bench] frames=N+1` off-by-one (the counter includes the frame that
   requests exit).
2. Log median/p95 GPU and CPU times next to the mean.
3. Keep VULKAN_NO_VALIDATION=1 as a documented A/B case; never mix validation
   on/off within one table.
```

## T10 - shader iteration cost

**Evidence.** Changing `RM_MAX_STEPS` 1024 -> 256 and running `make shaders`
invalidated the pipeline cache. The next Test run logged
`[OctreeRaymarchRenderer] pipeline=... (compiled in 364347 ms)` (6.07 min)
and had not reached the scene after 9 minutes, so the step-budget A/B was
aborted and the shader/cache restored.

**Prompt.**

```
Goal: make shader-sensitive performance experiments take seconds, not
minutes.

Steps:
1. Add a make target / script that snapshots bin/pipeline_cache.bin before a
   shader A/B and restores it afterwards, so the control run stays warm.
2. Build the OctreeRaymarch trace and shading pipelines from pipeline
   libraries at startup, or keep a per-shader-variant cache file keyed by the
   shader hash.
3. Log the per-pipeline compile time at default verbosity so a regression in
   shader compile cost is visible without reading the RADV debug log.
4. When compiling the trace pipeline, split the giant fragment into the two
   already-separate trace/shade entry points so RADV can cache them
   independently.
```

## T11 - debug allocation backtrace

**Evidence.** callgrind Test frame path (64 ready frames, 207.3M
instructions): `backtrace_symbols` inclusive 44.02%, `_dl_addr` self 38.66%,
`allocatePrimaryCommandBuffer()` inclusive 53.40%, `beginAsyncTask()` 46.16%.
The code is the `#ifndef NDEBUG` block at
`vulkan/core/VulkanApp.cpp:2316`; its own comment warns it is on a hot path.

**Prompt.**

```
Goal: keep the submit-failure correlation but stop paying for it on every
frame.

Steps:
1. Gate the backtrace capture behind VULKAN_ALLOC_TRACE=1 (or a debug UI
   toggle), default off, so a normal debug run has no backtrace cost.
2. When enabled, capture only the first N command buffers per session, or
   only buffers allocated from the main thread.
3. Keep the map lookup and the failure-path print, so a vkQueueSubmit2 error
   still reports the backtrace when tracing was on.
4. Re-run the callgrind Test profile with and without the gate; the
   difference is the T11 saving.
```

## T12 - idle audio and diagnostics logging

**Evidence.** `AudioAnalyzer::updateIdle` self 0.56%; the `__printf_buffer`
family 3.7%; `ImGui::UpdateKeyboardInputs` 0.35% even with hidden UI.

**Prompt.**

```
Goal: remove constant background CPU from the benchmark/headless path.

Steps:
1. Skip the audio analyzer's FFT when no source is playing.
2. Rate-limit or compile out the per-frame [frame]/[gpu]/diag prints unless
   VULKAN_BENCH_REPORT is set (the benchmark needs them once per N frames,
   not every frame).
3. Skip ImGui input updates when VULKAN_HIDE_UI=1.
4. Re-measure cpu_update/cpu_record with VULKAN_NO_VALIDATION=1.
```

## T13 - crown overdraw

**Evidence.** Main cork view, maximal leaf-card replay of the
`VULKAN_DUMP_FOLIAGE` dump (161,664 cards): max 62 layers, p90 21, p99 35,
coverage 10.47%. The rendered frame draws 13,080 cards (60 max, 7.27%
coverage); the 512 m cull only removes far cards, not the hot near-crown
layers. The measured card interval is 0.42 ms inside the 57.70 ms shading
interval, so early-z absorbs most of the layers today.

**Prompt.**

```
Goal: keep the measured card pass cheap while removing the dense near-crown
layers that would become visible when the trace/water costs drop.

Steps:
1. Re-run docs/renderdoc/tools/overdraw_heatmap.py --maximal after any card
   change; keep the CSV (overdraw_cork.csv) as the gate.
2. Add a second card LOD ring: below N metres keep the current cards, beyond
   it swap to the impostor atlas or a reduced card set. Target p99 <= 20.
3. Prefer an early depth footprint for the near crowns (card depth prepass or
   front-to-back sort) before adding more geometry.
4. Validate: compare the cork screenshot and the overdraw CSV; no visible
   crown thinning at the default camera.
```

## Over-march evidence

The debug view 55 (`DisplacementIterations`) maps `rmDebugIterations` for hit
pixels. In the cork view the near ground is 8--40 steps (blue/green), the
distant ridge band saturates at the 128-step clamp (red), and the sky is
discarded. This is the spatial evidence behind T1: the expensive pixels are
distant/horizon rays, not the dense near geometry. Reproduce with:

```sh
cd bin
VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_CAMERA="-1102,300,850,0,-15,0" \
VULKAN_DEBUG_MODE=55 VULKAN_BENCH_EXIT_AFTER=16 \
VULKAN_GENERATE_SCENE=main ./app --local
# screenshot lands in bin/screenshot.png
```

## Execution order

| Phase | Items | Why first | Exit criterion |
|---|---|---|---|
| 0. Attribution | T1 instrumentation, T2 classification, T6 callgrind, T10 cache snapshot | Makes the big numbers explainable and shader A/Bs runnable | step/water/CPU attribution; warm-cache control run |
| 1. Trace | T1 | Largest single pass; no content change | Test trace <= 45 ms, Main <= 30 ms |
| 2. Water | T2 | Largest shading cost; scene-specific | Lisbon <= 190 ms, Madeira <= 160 ms |
| 3. Load | T3, T4, T5 | 20+ s user-visible stalls | Lisbon/Madeira <= 40 s, Main <= 12 s |
| 4. Hygiene | T7, T8, T9, T11, T12 | Guards the next regression and removes debug CPU noise | budget logs, publish <= 50 ms, backtrace gated, off-by-one fixed |
| 5. Re-audit | all | Keep the report honest | new capture + callgrind, report updated |

## Verification checklist (every phase)

- `make -j8 debug` clean; `logs/build.log` has no warnings introduced.
- Normal validation clean (`logs/run.log`, no `Validation Error`/`VUID-`).
- GPU-assisted validation attempted; note the known host abort if it persists.
- Fixed-camera screenshots compared at 1280x720 for the affected scenes.
- Table hash / card counts / instance counts unchanged unless the change is
  explicitly about them.
- The report's measured table, issue state and figures are updated in the same
  change.

## Reproduction

```sh
# build
make -j8 debug

# matrix (one case shown)
cd bin
VULKAN_HIDE_UI=1 VULKAN_REMOTE=off VULKAN_CAMERA_PATH=static \
VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER=128 \
VULKAN_GENERATE_SCENE=main ./app --local

# isolation A/B
VULKAN_NO_VALIDATION=1 ... VULKAN_GENERATE_SCENE=main ./app --local
VULKAN_NO_SHADOWS=1    ... VULKAN_GENERATE_SCENE=main ./app --local
VULKAN_NO_REFLECTIONS=1 ... VULKAN_GENERATE_SCENE=lisbon ./app --local

# RenderDoc capture (the shim waits for the scene-ready line)
RDT_MARKER=... LD_PRELOAD=/tmp/opencode/prof/librdtrigger.so \
  renderdoccmd capture -c capture -w ./app --local
renderdoccmd thumb --out=capture_thumb.png capture_frameNNNN.rdc
renderdoccmd convert -f capture_frameNNNN.rdc -i rdc -c xml -o capture.xml
python3 docs/renderdoc/tools/parse_capture_iteration4.py capture.xml capture_frameNNNN.rdc main

# callgrind (bounded, validation off)
VULKAN_NO_VALIDATION=1 VULKAN_BENCH_EXIT_AFTER=64 \
  valgrind --tool=callgrind --callgrind-out-file=../logs/perf/iteration4/callgrind_test.out ./app --local
python3 docs/renderdoc/tools/parse_callgrind_iteration4.py \
  logs/perf/iteration4/callgrind_test.out test
python3 docs/renderdoc/tools/make_callgrind_charts.py
```
