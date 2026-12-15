# Rendering Performance Report: Techniques, Effects and Ray-Marcher Culling/Occlusion Plan

**Date:** 15 December 2026
**Current tree:** `d48a6233` (plus local working-tree content edits noted below)
**Scope:** the complete active rendering pipeline, every effect/debug/presentation path, the measured GPU/CPU budget, and a concrete plan to speed up the octree SDF ray marcher without reducing visual detail by culling and occluding more aggressively.

This report separates **measured evidence** from **source observations** and **proposals**. Evidence tags:

| Tag | Meaning |
|---|---|
| `[M]` | Measured on the reference host (engine timestamps / phase timers) |
| `[M*]` | Fresh spot-check measured for this report on 15 Dec 2026 |
| `[S]` | Static source/Git observation with `file:line` |
| `[C]` | Decoded from a RenderDoc capture (historical iteration-4 capture) |
| `[D]` | Decoded from a shipped debug view / CPU replay |
| `[E]` | Arithmetic estimate or proposal expectation; not yet measured |

---

## 1. Executive Summary

The engine is not draw-call bound. Its steady-state frame is dominated by the
**two fullscreen octree SDF passes** — traversal (`OctreeRaymarchTrace.frag`)
and shading (`OctreeRaymarchShade.frag`). On the historical eight-case debug
matrix (AMD Ryzen 9 6900HX / Radeon 680M, RADV/Mesa 25.2.8, `-O0 -g -DDEBUG`,
1280×720, hidden UI) those two passes were **98.1–99.8 %** of the GPU frame:

| Case | GPU frame | Trace | Solid (shade + cards) | Trace share |
|---|---:|---:|---:|---:|
| Main default | 45.25 ms | 40.02 ms | 4.58 ms | 88.4 % |
| Test | 65.49 ms | 60.68 ms | 4.01 ms | 92.7 % |
| Lisbon default | 246.29 ms | 122.59 ms | 123.18 ms | 49.8 % |
| Madeira default | 195.41 ms | 66.25 ms | 128.58 ms | 33.9 % |
| Main cork | 168.17 ms | 107.36 ms | 57.70 ms | 63.8 % |

`[M]` These numbers are from the pre-QEF-removal, pre-Minimal-preset iteration-4
baseline; they still prove the *structural* dominance of the ray marcher and
its trace pass, but are **not** a substitute for a fresh full matrix because
content, forest density, lighting and default graphics gates changed after
7 December 2026.

Fresh spot checks on the current tree with the **default `Minimal` preset**
(only the primary octree march is enabled; shadows, reflections, refractions,
GI, clouds, generic SDF, wind surface, droplets and grass are off) `[M*]`:

| Current-tree Test case (debug, 720p, 16 ready frames) | GPU mean / median | Trace mean | Solid mean | Notes |
|---|---:|---:|---:|---|
| `default` (`Minimal`) | 53.998 / 60.434 ms | 48.454 ms | 3.960 ms | post 0.729 ms, sky 0.197 ms |
| `VULKAN_NO_SHADOWS=1` | 54.362 / 60.571 ms | 48.957 ms | 3.973 ms | within noise; shadows already off |
| `VULKAN_PRIMARY_STEPS=512` | 54.153 / 60.497 ms | 48.803 ms | 3.930 ms | within noise; Test rays finish below 512 |
| `VULKAN_OCTREE_SINGLE_PASS=1` | 126.927 / 144.114 ms | — | — | split path is ~2.3× faster here; cold single-pass compile **426 s** |

The ray-marcher bottleneck is **not node count**. Test has 898 table nodes and
was slower than 683k-node Main in the historical matrix; the trace cost is set
by full-screen invocation count × per-pixel traversal work × step budget ×
roots tested, not by total table size. The opposing water-heavy cases show the
other half of the cost: when shadows/reflections/refractions are enabled, a
single water pixel can spawn up to **six octree marches** (primary, surface
shadow, refraction, reflection and one shadow per secondary hit), and the
historical water-view A/Bs attributed **56–61 ms** to reflections and **41 ms**
to shadows on Lisbon. `[M/S]`

### Key conclusion for optimization

Preserving the exact image means optimizing the **per-pixel wasted work**, not
cutting the image quality knobs. There are several high-confidence, exact
culling/occlusion opportunities in the current code that are not yet exploited:

1. **Tight root intervals are thrown away on the default path.** `rmRootTestBox()`
   computes a tight conservative surface AABB (expanded for displacement/snow),
   but `rmMarchRoot()` only reuses that interval when `rmRootBoxIsCube()` is true
   (displacement or tessellation enabled). In the default non-displaced path it
   re-tests the full root cube and marches through the larger root-cube interval.
   The same issue exists in `rmMarchSolidRoots()`. Fixing this is exact and
   applies to the primary, water-refraction and water-reflection marches. `[S]`
2. **The fast child-exit code is dead.** The renderer never sets `pc.flags` bit 1
   (`pc.flags = waterDistanceCaps ? 4 : 0`), so the bit-identical far-plane
   child-exit branch in `rmMarchRoot()` is never executed. Setting it by default
   (and adding it to the shadow march) removes a full slab test from every
   descent. `[S]`
3. **Miss pixels in the shade pass can be rejected by the existing depth buffer.**
   Pass 1 already writes `gl_FragDepth < 1` for hits and leaves cleared depth
   `1.0` for misses. Running the full-screen shade draw with depth test
   `GREATER`, depth write off, and a dynamic viewport depth range pinned to
   `1.0` rejects every miss before fragment shading and its three `texelFetch`
   calls, without changing any hit pixel (handle the degenerate
   `gl_FragDepth == 1.0` hit clamp as noted in §6). With that mask, the three
   hit-record attachments need `loadOp = DONT_CARE` (saves the 44 MB clear per
   frame at 720p). A stencil root-coverage/hit-mask path can additionally skip
   trace fragments outside conservative root boxes where the driver permits
   early stencil tests; otherwise an in-shader primary tile root mask provides
   the same conservative skip. `[S/E]`
4. **Hoist per-frame root-visibility work out of every pixel.** The upward
   sky/horizon early-out scans visible roots per upward pixel. A CPU-computed
   “camera above every visible root” flag makes that test O(1); a separate
   primary-only root visibility mask can skip off-frustum roots without touching
   `hiddenRootMask`, which must remain global for shadow/reflection rays. `[S]`
5. **Coarse-LOD traversal still visits child metadata only when descending.**
   When the LOD gate stops descent (cell ≤ 8 px solid / 2 px water), the march
   samples the parent trilinear field even through child cells whose stored
   metadata proves they are Empty or Solid. Skipping those cells at the LOD
   level is exact for non-displaced fields (and Solid children remain exact
   while snow is active because snow is a non-negative offset). `[S/E]`
6. **Collapse pure descent iterations and restore the split shading stack
   cache.** The traversal consumes one loop iteration per hierarchy level before
   it samples a field; batching descents keeps the same geometry decisions while
   reducing loop overhead and budget pressure. The trace pass copies the
   accepted hit’s ancestor stack into a local array that the split trace shader
   never consumes, while the separate shade invocation starts with
   `rmHitStackDepth = 0`, so every base-point/ring/AO lookup that misses the hit
   node falls back to a root descent. Guarding out the dead trace copy and
   rebuilding the ancestor chain once in the shade pass restores the intended
   ancestor-start cache. `[S/E]`
7. **The shadow march recomputes its own field sample every step.** Unlike the
   primary march, `rmShadowMarchRoot` evaluates `rmField` at `tNext` at the end
   of an iteration and then re-evaluates the same `(node, t)` at the top of the
   next iteration. Adding the same carry-forward cache as the primary march
   removes roughly half of the shadow field evaluations (exact; valuable when
   shadows are enabled). `[S/E]`
8. **Reduce hit-record traffic.** Three RGBA32F attachments are 48 B/px
   (44.24 MB per write/read direction at 720p; 132.7 MB/frame including the
   clear). The hit position can be reconstructed from the stored `t`, and
   metadata can be packed; with the depth/stencil hit mask the clears disappear
   too. `[S/E]`
9. **Secondary-ray and maintenance cleanups**: reuse the tight root interval in
   `rmMarchSolidRoots()`, pass the already-tested root interval into the shadow
   march, enable the cheap child-exit path there, skip child occupancy checks for
   snow in the shadow pass where snow is already excluded from the shadow field,
   fix the GI hidden-root test, and keep the reflection/refraction gates. Do
   **not** turn on the all-or-nothing water distance caps for the same-detail
   target: they save up to 124.6 ms on Lisbon but visibly flatten the water.
   `[M/S]`

A second track addresses effects outside the primary march: tree/plant
impostors and leaf cards currently have no frustum/Hi-Z instance culling, the
GPU cull dispatches over allocated slot capacity, the equirect sky probe
re-renders whenever clouds or aurora are active, and cloud shadows perform
per-pixel SDF projections. Those are lower priority for the default view but
matter for dense forests/grass, Maximum preset and 4K.

### Recommended order

1. **Correctness-preserving fixes first**: split-shade ancestor-stack restore
   plus guarded trace stack copy, shadow carry-forward cache, root interval
   reuse, enable cheap child-exit bit, shadow root-interval reuse, snow shadow
   child skip, GI hidden-root test. These are cheap, exact and make the next
   measurements cleaner.
2. **Shade-pass depth rejection + record clear removal** (no format change
   required) and optionally stencil root-coverage for trace where early tests
   are effective.
3. **Primary-only root frustum mask + CPU sky flag + per-tile conservative root
   coverage mask**, then **coarse-LOD child skipping and batched descent**.
4. **Hit-record traffic reduction**, **per-root displacement bounds**, derived
   node flags / finite-corner fast path / tightened snow bound, and primary
   horizon early-out.
5. **Broader effect culling** (foliage/impostors/vegetation Hi-Z/frustum, active
   cull dispatch count, cloud-shadow/probe caching).
6. **Shader specialization / register-pressure work** only after a fresh
   RenderDoc/ACO profile confirms the current split shaders still spill or sit
   at low occupancy; historical R5 specialization measured only ~1 % on the old
   monolith after the split. `[M]`

---

## 2. Method, Evidence and Current-Tree Caveats

### 2.1 Evidence sources

- **Current source read** at `d48a6233` with line-level citations throughout
  this report.
- **Historical measured matrix and A/Bs** from
  `docs/performance.tex`, `docs/renderdoc/performance_iteration4.tex`,
  `docs/renderdoc/iteration4_plan.md` and
  `docs/renderdoc/data/iteration4/*`: AMD Ryzen 9 6900HX (8C/16T), Radeon 680M
  (Rembrandt iGPU), RADV/Mesa 25.2.8/Vulkan 1.4.318, 1280×720, hidden UI,
  local scene, `make -j8 debug` (`-O0 -g -DDEBUG`). Absolute times are debug
  build times on one host; **counts, shares and ratios are the portable
  results**.
- **Historical ray-marcher analysis** in `docs/raymarch_pipeline.tex`,
  `docs/raymarch-octree.tex`, `docs/renderdoc/renderdoc_analysis.tex` and
  `docs/renderdoc/iteration4_callgrind.tex`.
- **Fresh current-tree spot checks** `[M*]` (15 Dec 2026): headless debug runs
  of `bin/app` from `bin/`, 1280×720, hidden UI, `VULKAN_CAMERA_PATH=static`,
  `VULKAN_BENCH_REPORT=1`, `VULKAN_BENCH_EXIT_AFTER=16`,
  `VULKAN_GENERATE_SCENE=test`. Test was chosen because its content is
  deterministic and unaffected by the local OpenWorld tile edits; a current
  Main run was dominated by those unrelated content edits (4,059,225 nodes and
  a 62.9 s debug load instead of the committed 683,522-node baseline) and is
  therefore excluded from comparison tables.
- **No engine source files were modified for this report.** It records what the
  code does today and what to change next.

### 2.2 Current default is `Minimal`

Boot explicitly applies `GraphicsQuality::Minimal`
(`MyApp.hpp:1937-1940`). In that preset (`types/Settings.hpp:25-61,183-210`,
`utils/GraphicsSettingsCommand.hpp:91-119`):

| Technique | Default (Minimal) |
|---|---|
| Octree SDF primary solid+water march | **ON** — the only terrain renderer |
| Sky gradient, stars/Milky Way, moon, sun disc/flare, equirect probe | **ON** |
| Analytic atmosphere (fog/scattering) | **ON** |
| Leaf cards, tree/plant SDF geometry, tree/plant impostors | **ON** |
| Water surface Gerstner waves | **ON** for layer 0 |
| SDF sun/point shadows (`enableShadows`) | OFF |
| Water reflection/refraction lobes (`enableReflections`/`enableRefractions`) | OFF |
| Diffuse GI | OFF |
| Volumetric clouds + cloud shadows/reflections | OFF |
| Generic SDF raymarch (fire/smoke), wind isosurface, droplets, grass | OFF |
| Atmospheric cloud-shadow quadrature (`raysEnabled`) | OFF |
| Weather effects: atmospheric SDF, ground dust, dynamic snow, aurora | OFF (season defaults; Winter enables aurora, Storm/Fog presets force dust) |
| Wind trails, debug SDF cubes, bounding boxes | OFF |
| Brush preview pass | Recorded every frame; radius 0 fast-discard when no brush |
| Video shape pass | Skipped when no active video shape |
| Scene-view panes | Only when panes are open; each pane owns a private raymarch renderer |

The **Maximum** preset enables tessellation, shadows, reflections, refractions,
diffuse GI, clouds, generic SDF marching, wind isosurface, droplets and bladed
grass (`utils/GraphicsSettingsCommand.hpp:56-88`). Most of the expensive ray
marcher secondary work therefore lives behind explicit gates; the default frame
is a pure primary-march workload, making primary trace culling the highest-value
target.

### 2.3 Measurement gaps to close before/after optimization

1. No fresh eight-case matrix or RenderDoc capture after QEF removal,
   single-union/shared forest cards, material mixing, scene lighting, video
   R3/R2 and the weather features.
2. The march’s counter calls are compiled out (`#define rmCount(idx)` in
   `RaymarchPrelude.glsl:130-131`), so root-test, node-visit, field-eval and
   empty-skip counts cannot currently be read; the proposals below need those
   counters behind an opt-in benchmark path.
3. No current shader ACO/register statistics for the split trace/shade modules
   (the historical 256-VGPR/89 KB-scratch profile was the pre-split monolith).
4. No standalone timings for atmospheric SDF, ground dust, aurora compute,
   dynamic snow, tree light emission, or the desert plant biome; their cost is
   folded into post/sky/solid or has only single frame samples.
5. There is no headless environment switch to turn on reflections/refractions
   (only `VULKAN_SHADOWS=1` exists for shadows); a Maximum-style or water-lobe
   A/B requires exposing a headless flag, otherwise water-heavy optimization
   cannot be measured reproducibly.

---

## 3. Rendering Techniques and Effects Inventory

### 3.1 Frame graph, queues and pass order

The frame is a DAG of async command buffers synchronized by persistent timeline
semaphores (`tlAurora`, `tlCull`, `tlSky`, `tlSolid`, `tlBrush`, `tlVeg`,
`tlSdf`, `tlBbox`, `tlViews`) and up to three frames in flight
(`MyApp.hpp:3600-4625`; `vulkan/core/VulkanApp.cpp:4435-4452`). `SceneQueues`
maps roles to parallel graphics queues when the device exposes them and aliases
the main graphics queue otherwise (`vulkan/renderer/SceneQueues.hpp:29-38`).

| # | Pass / task | Queue | Target / output | Draw / dispatch | Key source |
|---|---|---|---|---|---|
| 1 | Aurora compute (conditional) | sky | 256×256×3 RGBA32F array, bins SSBO | 4096 + 256 compute groups | `MyApp.hpp:3653-3668`; `SkyRenderer.cpp:942-990` |
| 2 | GPU cull (solid/veg/SDF/bbox) | graphics | compact indirect + visible LODs | 1 dispatch, `ceil(dispatchCount/64)` | `IndirectRenderer.cpp:1433-1445`; `IndirectRenderer.comp:646-695` |
| 3 | Brush preview (conditional radius) | brush | brush colour + front depth | 1 fullscreen | `MyApp.hpp:3816-3843`; `BrushSdf.frag:157-180` |
| 4 | Sky equirect probe | sky | 2048×1024 colour ×3 slots | 1 fullscreen if dirty/cloudy/aurora | `MyApp.hpp:3865-3950`; `SkyRendererEquirect.frag` |
| 5 | Scene-view panes (conditional) | graphics | per pane colour/depth/final | fullscreen raymarch + composite per pane | `MyApp.hpp:4015-4041`; `SceneViewRenderer.cpp:371-468` |
| 6a | Octree derive (new revision) | solid | node payload fields | 1 compute dispatch `ceil(nodes/64)` | `OctreeRaymarchRenderer.cpp:1341-1372`; `OctreeDerive.comp` |
| 6b | **Octree trace** | solid | 3× RGBA32F hit record + D32 depth | 1 fullscreen | `MyApp.hpp:4163-4183`; `OctreeRaymarchTrace.frag:44-81` |
| 6c | **Octree shade + sky + cards/impostors/droplets** | solid | solid colour; depth loaded from trace | sky 1 fullscreen; shade 1 fullscreen; impostors/foliage/droplets instanced | `MyApp.hpp:4184-4265`; `OctreeRaymarchShade.frag:35-89` |
| 7 | Vegetation (conditional) | vegetation | veg colour + depth | blade depth/colour indirect; impostor draw | `MyApp.hpp:4405-4510`; `VegetationRenderer.cpp` |
| 8 | SDF debug cubes / bounding boxes (conditional) | sdf/bbox | debug colour + depth | indirect indexed draws | `MyApp.hpp:4529-4623`; `DebugSDFRenderer.cpp`; `DebugCubeRenderer.cpp` |
| 9 | Generic SDF volume (conditional) | sdf | SDF colour + depth | instanced proxy cubes, fullscreen fragment | `SdfRenderer.cpp:1825-1956`; `SdfRenderer.frag:388-1129` |
| 10 | Video layer (conditional) | main | video colour + depth | 1 fullscreen per active shape | `MyApp.hpp:4696-4742`; `VideoTestShape.frag`; `VideoTestCube.frag` |
| 11 | **Final composite** | main | swapchain colour | 1 fullscreen | `MyApp.hpp:5403-5459`; `PostProcessRenderer.frag:181-668` |
| 12 | Wind isosurface / trails (conditional) | main | swapchain overlay | 1 fullscreen / particles × segments quads | `MyApp.hpp:5474-5488`; `WindRaymarchRenderer.frag`; `WindTrail.vert` |
| 13 | ImGui (release only) | main | swapchain | draw data | `MyApp.hpp:5490-5510` |

The solid pass is split into two dynamic-rendering scopes because the hit-record
attachment layout transition needs a pipeline barrier, which is illegal inside
one rendering scope (`OctreeRaymarchRenderer.hpp:31-36`;
`OctreeRaymarchRenderer.cpp:1722-1827`). The trace pass is recorded first,
clears the three record attachments and depth, writes `gl_FragDepth` on hits
and discards misses; the shading scope loads depth with depth test/write off
(`OctreeRaymarchRenderer.cpp:415-497`).

### 3.2 Core octree raymarcher

- **Table**: flat storage buffers of 96 B surface nodes (8 corner SDFs, cube
  min/size, metadata, material/UV/HSV, inverse Lipschitz) and 48 B roots
  (node index, layer id, solid/water kind, conservative surface AABB)
  (`RaymarchTable.glsl:20-48`; `utils/OctreeRaymarchNode.hpp`;
  `utils/OctreeRaymarchRoot.hpp`). Caps: `NODE_CAP = 7,340,032`,
  `SHADER_MAX_ROOTS = 32`, `RM_MAX_ROOTS = 32`, `RM_MAX_STACK = 24`
  (`OctreeRaymarchRenderer.hpp:69-118`; `RaymarchPrelude.glsl:283-292`).
  Revisions are immutable and shared across frame slots; partial 64 KiB-page
  publish copies unchanged ranges from the previous revision
  (`OctreeRaymarchRenderer.cpp:25-35,954-1320`).
- **Primary trace**: one full-screen fragment per output pixel; no jitter,
  MSAA, TAA or reprojection. 1280×720 = 921,600 primary rays; 1080p =
  2,073,600; 4K = 8,294,400 (`docs/raymarch_pipeline.tex:260-310`). The pass:
  1. reconstructs the camera ray from `invViewProjection`;
  2. runs the upward sky/horizon early-out;
  3. builds root intervals from `rmRootTestBox`, skips hidden/missed roots,
     insertion-sorts by entry `t0`;
  4. marches roots front-to-back; a hit clamps later roots through `tMax = nearestT`;
  5. writes a 48 B/px hit record (hit position + `t`, normal + node, root +
     material + flag + iterations) and `gl_FragDepth`; discards misses.
  Primary budget defaults to 1024 (`VULKAN_PRIMARY_STEPS` clamps 64..1024);
  per-root distance ramp keeps full budget before 300 m, floor 512 after
  3000 m; displaced solid cap 512 (`RaymarchPrelude.glsl:232-275,2978-2997`).
- **Traversal (`rmMarchRoot`)**: explicit stack of 24 nodes/exits; distance LOD
  gate stops descent when cell ≤ `rmLodCellSize(t)` (8 px solid; water uses
  0.25× target = 2 px) (`RaymarchPrelude.glsl:356-390,1488-1490`); child slot
  chosen by local cube coordinate with a forward nudge; stored Surface child is
  descended; absent Empty/Solid child is skipped to its exit when no bump is
  active; pruned Surface falls back to parent field; carries forward the last
  sample; evaluates `rmFieldEx` (base trilinear + material displacement/CSG +
  snow) and steps by `|d| / L` from the derived 1/L payload; refinement uses
  safeguarded secant/bisection; hit acceptance applies solid back-face culling
  and water horizontal-face filtering.
- **Shading**: `OctreeRaymarchShade.frag` reads the hit record, reconstructs the
  ray and calls `rmShadeResolvedHit`. Solid hits reconstruct up to three-brush
  barycentric material payloads and run `shadeSolidSurface` (texture arrays,
  lighting loop, cloud shadow, optional SDF shadow, snow/material AO).
  Water hits reconstruct the interface normal and call
  `shadeRaymarchWaterSDF` (Gerstner waves + FBM ripples, Fresnel, refraction
  bed, reflection mirror, surface shadow).
- **Secondary rays (when enabled)**:
  - solid: one SDF shadow march per shadow-casting light, LOD locked to the
    primary hit cell size, `shadowMaxSteps` default 64/hard cap 256, per-ray
    distance bound `shadowMaxDistance` default 2048 m, `N·L <= 0.01` skip,
    front-to-back root sort, horizon early-out and first-occluder exit
    (`RaymarchPrelude.glsl:2441-2895`; `SolidSurface.glsl:318-389`);
  - water: surface SDF shadow, refraction bed march (512 steps), reflection
    march (512→256 by camera distance 400–2000 m), and each secondary hit
    shades as solid (its own shadow ray) — up to six marches per water pixel
    (`RaymarchShadeBody.glsl:70-118,184-347`); global/per-layer gates remove
    disabled lobes entirely (R4 skip weight + distance caps opt-in);
  - diffuse GI: optional 4 cosine-hemisphere rays × 48 steps in a compact
    traversal, default off (`RaymarchPrelude.glsl:2256-2407`;
    `Settings.hpp:34-43`).
- **Special states**: dynamic snow adds `-snowHeight(p, normal)` to the solid
  field and widens root test boxes (not water); displacement folds material
  height/CSG into the field; `hiddenRootMask` hides tree SDF roots when their
  impostors own the distance (per-frame bit recomputation; trailing hidden roots
  are trimmed from the loop) (`MyApp.cpp:594-724`).

### 3.3 Other techniques and effects

| Effect / subsystem | Entry point / source | Default | Cost driver and existing culling/early-outs |
|---|---|---|---|
| Sky gradient, stars, Milky Way, moon, sun | `SkyRenderer.frag`; `SkyRendererFullscreen.vert`; `SkyRenderer.cpp:92-105` | ON | Fullscreen depth-tested background; analytic + texture samples; no per-pixel sky culling needed beyond depth test. |
| Equirect sky probe | `SkyRendererEquirect.frag`; `MyApp.hpp:3865-3950` | ON | 2048×1024 probe rendered when sky signature changes or clouds/aurora active; cached otherwise while sky parameter signature is unchanged. Clouds/aurora force every frame; half cloud steps; aurora compute lacks CPU day gate. Feeds composite/droplets, not solid/water reflection (those use procedural gradient). |
| Volumetric clouds | `Clouds.glsl:326-421`; `SkyRenderer.frag:109-115` | OFF | 3 altitude slabs, 4–24 steps/tier (default 8), 1–6 light steps (default 3), SDF empty-space skip, density threshold, transmittance <0.02 break; `raycastPixelSize` quantizes ray direction only (fragments still run full-screen); each sample computes `cloudPuffSDF` twice (`:379-389,248`); cloud shadow projects into 3 slabs per lit surface and per post quadrant tap; reflection approximation one sample/tier. |
| Analytic atmosphere / fog / scattering | `Atmosphere.glsl`; `PostProcessRenderer.frag:634-666` | ON | Closed-form height/distance fog + Rayleigh/Mie; applied once to finite-depth pixels; optional cloud-shadow quadrature (`raysEnabled`, steps 0..8) and noise; Minimal turns rays off. |
| Atmospheric SDF | `AtmosphericSdf.glsl:317-440`; `PostProcessRenderer.frag:559-583` | OFF | Lattice repetitions of brush SDF, 16–128 steps (default 64), 2×2×2 candidates, conservative bound pruning, distance fade priority hash, obstacle-depth clip, 4-tap gradient on hit; optional FBM positions 3 scalar fBm/cell/step and wind/organic toggles. |
| Ground dust | `Dust.glsl:70-235`; `PostProcessRenderer.frag:612-632` | OFF (Storm/Fog presets force on) | Ground slab march 8–64 steps (default 20), domain warp (3 noise) + octave loop 1–6 (default 3), shared wind probe once per ray, height-profile skip, transmittance <0.02 early-out, obstacle-depth clip. |
| Aurora | `AuroraAccumulate.comp`; `AuroraResolve.comp`; `Aurora.glsl` | OFF (Winter palette enables) | 262,144 accumulate threads (4096 groups ×64), 4 chains, 8–48 chaos-game iterations + 256 resolve groups every enabled frame; forces sky probe refresh; no timestamps. |
| Dynamic snow | `Snow.glsl`; `SolidSurface.glsl`; `RaymarchPrelude.glsl:550-590` | OFF | Field offset affects every solid sample/shadow/root AABB; shading samples snow material when coverage >0.001; slope/temperature early rejects; no separate pass. |
| Tree light emission / halo | `TreeLightEmitter`; `SolidSurface`; `PostProcessRenderer.frag:585-610` | OFF | One extra point light in the light array when enabled (adds diffuse/specular and optional shadow march); post additive halo with depth occlusion; Test tree shapes only. |
| Trees / plants SDF geometry | `LocalScene.cpp:359-540`; `GlobalTrees.cpp`; `PlantCache`; raymarch table roots | ON (tree families; plants in Desert) | Stamped into octree roots; participates in primary/shadow/water marches; impostor hand-off hides roots via `hiddenRootMask`; impacts table size and load. |
| Tree/plant impostors | `TreeImpostorRenderer.cpp:585-658`; `TreeImpostor.vert:46-168` | ON | One instanced 6-index quad per asset layer; vertex stage culls inside hand-off distance, >20 km or height≤0; fragment 4 atlas samples + lighting. No CPU/GPU frustum or occlusion cull. |
| Leaf-card foliage | `FoliageRenderer.cpp:681-753`; `Foliage.vert:120-170` | ON | Instanced shared card template `cardCount × treeCount`; vertex stage culls distance ≥2500 m and rank LOD 16/8/4 by projected height; fragment 3 texture-array samples + lighting + alpha cutout; no per-tree frustum/Hi-Z cull. |
| Bladed grass + impostors | `VegetationRenderer.*`; `VegetationRenderer.vert`; `ImpostorCapture` | OFF (Minimal) | Terrain-chunk AABB frustum cull in GPU cull; per-instance hand-off/density thinning in vertex shader; depth prepass + colour pass; impostor 60-layer atlas with 20-view search; GPU placement/bake shaders exist but live path is CPU placement. |
| Water surface shading | `RaymarchShadeBody.glsl:138-347`; `Gerstner.glsl` | ON for primary water; lobes OFF Minimal | Gerstner + FBM ripple normal; reflection/refraction/shadow lobes as above; R4 skip weight and optional distance caps; dependency on `WaterParams` layer 0; water surface shadow has no default distance LOD; refraction always 512 steps regardless of `maxThickness`. |
| Droplets | `ParticlePhysicsSim`; `DropletRenderer.*` | OFF | Six compute passes (spawn/integrate/grid/contacts/finalize) + billboard draws; fragment 32-step sphere trace + refraction/reflection; depth test against solid, no write. Not timed by profiler. |
| Generic SDF / fire / smoke | `SdfRenderer.*`; `SdfRenderer.frag:388-1129` | OFF (text can force) | Instanced proxy cubes over full-res target; `raycastPixelSize` (4 Minimal/2 Max) quantizes ray direction but fragments still run full-res; container AABB/depth clip, uniform-grid DDA empty skip, surface/volume/smoke modes; all containers drawn instanced; no per-container frustum draw cull; full-res depth copy when marching. |
| Text SDF | `text/` + `SdfRenderer` | Only when text exists | Glyph SDF atlas; polygonization not into octree; rendered through generic SDF/text path; no standalone perf timing. |
| Brush preview / composite brush | `BrushSdfRenderer.*`; `BrushSdf.frag`; `BrushSdf.glsl` | Every frame when renderer exists | Fullscreen raymarch into brush targets, radius/ray-sphere early discard; composite brush flattened instruction program; no brush still records full-res clears/transitions/barriers/fullscreen draw (radius 0 discard inside shader). |
| Video layer | `VideoRenderer.*`; `VideoTestShape/Cube.frag` | Skipped without active shape | Analytic displaced SDF fullscreen, 32/256 samples + bisection; own colour/depth; pass entirely skipped when no shape; upload ring and decode on worker. |
| Wind trails / isosurface | `WindRenderer.*`; `WindRaymarchRenderer.*`; `WindParticles.comp` | OFF | Particle RK2 advection + trail draw; fullscreen isosurface 48/128 steps with depth clip + bracket/bisection; inline legacy wind debug overlay in post (`PostProcessRenderer.frag:429-557`). |
| Debug overlays | `DebugCubeRenderer`, `DebugSDFRenderer` | OFF | Indirect-indexed draws from GPU cull; frustum-only; bbox task elided after warmup when disabled, but DebugSDF still clears its full-res colour/depth whenever the SDF task runs. |
| Post-process composite | `PostProcessRenderer.frag:181-668` | ON | One fullscreen pass; layers gated; inactive layers still sample bound dummy/full-res depth/color at fixed bindings; depth-tested overlays; atmosphere last; fixed cost ~0.26–0.40 ms historical. |
| Scene-view panes | `SceneViewRenderer.cpp:371-468`; `SceneViewComposite.frag:33-49` | OFF unless panes | Per-pane private raymarch renderer/table mirror, single-pass terrain + sky composite; composite fetches sky/ray for every pixel; main graph still runs cull/brush/veg/video tasks while panes are active; no vegetation/video/SDF/brush overlays. |
| ImGui / overlays | `MyApp.hpp:5490-5510` | Release only | Dynamic UI draw. |

---

## 4. Measured Performance Baseline

### 4.1 Historical steady-state budgets (committed iteration-4 baseline)

All numbers are `ms` on the debug host described in §2.1; `Solid` contains the
octree shade pass and its sub-intervals (cards/impostors) but not the trace.

| Case | GPU | Trace | Solid | Veg | Sky | Post | Cards / impostors |
|---|---:|---:|---:|---:|---:|---:|---:|
| Main default | 45.25 | **40.02** | 4.58 | 0.21 | 0.10 | 0.26 | 0 / 0 |
| Main cork | 168.17 | **107.36** | 57.70 | 2.53 | 0.11 | 0.40 | 0.421 / 0.348 |
| Test | 65.49 | **60.68** | 4.01 | 0.003 | 0.11 | 0.29 | 0 / 0 |
| Lisbon default | 246.29 | **122.59** | **123.18** | 0.006 | 0.11 | 0.34 | 0 / 0 |
| Madeira default | 195.41 | 66.25 | **128.58** | 0.006 | 0.12 | 0.35 | 0 / 0 |

Secondary passes were tiny: cull 0.007–0.010 ms, brush 0.05–0.08 ms (0.375 ms
Test), video 0.008–0.009 ms when a shape was active, SDF debug 0.004 ms, ImGui
0.00004 ms; forest default-view GPU delta +0.46/+0.22/+7.24 ms on
Main/Lisbon/Madeira (`[M]` `docs/performance.tex:796-856`).

### 4.2 Trace cost is not node-count bound

| Case | Nodes / roots | Trace | ns/pixel (720p) | Trace share |
|---|---:|---:|---:|---:|
| Main default | 683,522 / 11 | 40.02 ms | 43.4 | 88.4 % |
| Main cork | 683,522 / 11 | 107.36 ms | 116.5 | 63.8 % |
| Test | **898 / 2** | **60.68 ms** | 65.8 | 92.7 % |
| Lisbon | 2,403,722 / 16 | 122.59 ms | 133.0 | 49.8 % |
| Madeira | 2,195,168 / 11 | 66.25 ms | 71.9 | 33.9 % |

Test’s 898 nodes making the trace **slower than Main’s 683k nodes** was the
clearest sign that the pass cost is per-pixel loop work, root intervals,
descents and over-marching, not table indexing (`docs/performance.tex:862-940`).
The old over-march map showed near ground at 8–40 steps while the distant ridge
and horizon band saturated the 128-step display clamp; sky pixels are misses.

### 4.3 Isolation A/Bs and effect costs

| Measurement | Result | Type / source |
|---|---:|---|
| Main no shadows | GPU 45.25 → 42.66 (−2.59), solid 4.58 → 1.62 | `[M]` |
| Test no shadows | GPU 65.49 → 62.61 (−2.88), solid 4.01 → 1.42 | `[M]` |
| Lisbon no shadows | GPU 246.29 → 204.99 (−41.31), solid 123.18 → 84.60 | `[M]` |
| Lisbon no reflections | GPU 246.29 → 185.56 (−60.73), solid 123.18 → 66.72 | `[M]` |
| Madeira no reflections | GPU 195.41 → 142.10 (−53.31), solid 128.58 → 77.07 | `[M]` |
| Lisbon opt-in water distance caps | GPU 121.73, solid 3.67 (−124.6 ms) but flat cyan water; default off | `[M]` |
| Primary steps 1024/512/256 (Test trace) | 60.25 / 60.30 / 31.54 ms | `[M]` |
| Primary steps 1024/512/256 (Main trace) | 39.96 / 39.68 / 49.03 ms (256 regressed) | `[M]` |
| Historical RenderDoc octree pass | 244.5 ms vs 2.2 ms all other passes; shadows off 167.5 (−77.0); march-only 110.1; shadow steps 32 205.26 (−39.3); shadow dist 256 m 225.21 (−19.3) | `[M/C/D]` |
| Historical ACO shader | 256 VGPRs, 4,896 B VGPR spills, 89,088 B scratch, 334,269 instructions, one wave/SIMD | `[C]` |
| R1 split traversal/shading outcome | 262.7 → 216.3 ms combined R1–R5 (−17.7 %); R1 −15.0 %, R2 −10.0 %, R3 −4.2 %, R5 ~1 % | `[M]` historical `docs/renderdoc/renderdoc_analysis.tex:1578-1696` |
| Main/Lisbon/Madeira load | 15.35 / 64.59 / 40.87 s debug; forest +8.30/+22.66/+23.48 s; table 683k/2.40M/2.20M nodes | `[M]` old content |
| Atmosphere post cost (Scene D dense fog High) | post 0.376 baseline → 0.426 (+0.050) with scatter, 0.738 (+0.362) with clouds+shadow; cloud sky dominates GPU 17.1 → 43.5 ms | `[M]` old docs/atmosphere.tex |
| Lighting Test scale | GPU 232.6 / 404.7 / 1238.6 ms at 1/8/32 point lights with shadows; solid 47.1 / 222.9 / 1026.1 ms; traversal 179–211 ms | `[M]` docs/scene-lighting.md |
| Material mixing (grass camera) | solid 8.8 → 17.0 ms; frame 104.4 → 112.3 ms (+7.6 %) | `[M]` old docs/material_mixing.md |
| Video current implementation | empty pass 0.000 ms; active displaced SDF shape pass 0.40–1.27 ms (old table 10–16 ms superseded) | `[M]` docs/video_performance_analysis.tex |
| Video array memory | 8 slots × 3 ring layers @1024², 8 mips: 127 MiB albedo + 24 MiB R8 roughness | `[S]` logs/docs/videos.md |
| Desert plants | load 4.19–4.67 s with plants vs 0.301 s without; table 96–101k nodes / 10 roots vs 30.9k / 2; 80 instances, 10,880 cards; one 169 ms frame sample | `[M]` logs/desert |
| Weather additions (aurora/dust/atmospheric SDF/tree light) | default off; no GPU timing; cost formulas in §3.3 | `[S]` |

### 4.4 Historical ray-march decomposition (context, not current absolute times)

The pre-split RenderDoc/Vega6 analysis decomposed a 244.5 ms octree pass into
~110.1 ms primary march + hit resolution, ~57 ms surface/water shading without
shadows, and ~77.0 ms LOD-locked sun-shadow marching; measured loop iterations
were 53.4 per hit pixel (median 50, p99 111, display-clamped at 128), i.e.
~18.96M march iterations in that frame. `[M/D]`
`docs/renderdoc/renderdoc_analysis.tex:730-850`. The current split pair moves
shading into a smaller second fragment pipeline and shows 48.45 ms trace +
3.96 ms solid on current Test, but the structural lesson is unchanged: **the
trace pass is a per-pixel latency/step chain and is the dominant share** on
default views.

### 4.5 Ray counts and memory traffic

- Primary rays: **921,600** at 720p; **2,073,600** at 1080p; **8,294,400** at
  4K. With all water lobes enabled, a fully water-covered frame is upper-bounded
  by **6 marches/pixel**: 5,529,600 / 12,441,600 / 49,766,400 rays; the
  historical 11.6 % water capture corresponds to ~2.27M octree rays at 720p.
  `[S/E]` `docs/raymarch_pipeline.tex:260-310`.
- Hit record: 3 × RGBA32F = **48 B/px** = 44.24 MB per write/read direction at
  720p (42.19 MiB per frame slot across 3 slots); clear + write + read is
  **~132.7 MB/frame** at 720p, ~298.6 MB/frame at 1080p, ~1.19 GB/frame at 4K.
  `[S/E]`
- Node table: 96 B/node; `NODE_CAP=7.34M` ⇒ 672 MiB per revision at the cap
  (2.4M-node Lisbon ≈ 230 MiB; 683k-node Main ≈ 65.6 MiB); roots 32 × 48 B =
  1,536 B. Revisions are shared across frame slots; staging mirrors add one
  host copy; traversal reads random nodes, so large tables add cache/memory
  pressure. `[S/E]`

---

## 5. Ray-Marcher Cost Model and Current Culling/Occlusion Gaps

### 5.1 Per-pixel cost chain (trace pass)

For every output pixel (`OctreeRaymarchTrace.frag:44-81`):

1. **Ray reconstruction** (~1 matrix-vector + normalize) and sky/horizon check.
   `rmPrimaryRayEscapesUpward()` loops `pc.rootCount` roots and calls
   `rmRootTestBox()` for each until a root reaches camera height
   (`RaymarchPrelude.glsl:3016-3026`).
2. **Root interval construction**: for every visible root, compute expanded
   surface AABB, full slab test, stable insertion-sort into
   `RmRootInterval iv[32]` (32 × 12 B = **384 B local array**). Even off-screen
   roots are tested here; only trailing hidden roots are trimmed
   (`RaymarchPrelude.glsl:3072-3100`; `MyApp.cpp:713-724`).
3. **Per-root march (`rmMarchRoot`)**:
   - root interval handling: in the default path it **re-tests the larger root
     cube** because `rmRootBoxIsCube()` is false unless displacement/tessellation
     is active (`RaymarchPrelude.glsl:1401-1418,2143-2167,3138-3141`);
   - explicit stack `stackNode[24]` + `stackExit[24]` (**192 B local**);
   - each iteration: check `t>=tMax`/`t>=nodeExit`; compute `p`, `nodeSize`,
     LOD gate; if descending, select child, compute child exit (the fast
     bit-identical far-plane path at `:1512-1544` is **never enabled** because
     `pc.flags` bit 1 is never set), push child or skip Empty/Solid child;
   - field evaluation: 8 corner SDF loads + finite-corner trilinear
     interpolation + material/CSG/displacement/snow logic; per-node material
     classification cached via derive payload; carry-forward skips duplicate
     `(node,t)` evaluation;
   - hit test/refinement: epsilon, hit acceptance gradient/back-face test,
     secant/bisection up to 16 steps; on acceptance copies ancestor stack into
     `rmHitStackNode[24]` (**96 B local**, dead in split trace pass);
   - loop is bounded by `rootBudget` (default 1024; distance ramp 512 far floor).
4. **Record write + depth**: 3 RGBA32F stores (16 B each) and `gl_FragDepth`,
   or `discard` on miss. Pass clear precedes all pixels.

### 5.2 Shading pass cost chain

`OctreeRaymarchShade.frag:35-89` runs full-screen even for misses:

1. 3 `texelFetch` loads of the hit record for every pixel, then `discard` if
   `meta.z < 0.5`;
2. ray reconstruction (same as trace) to recover `ro/rd`;
3. `rmShadeResolvedHit`: material/ring reconstruction, up to 3-brush blend,
   texture-array samples, lighting loop, optional SDF shadow per shadow-casting
   light and optional water lobes (each marching + shading solid hits).

On default Minimal, shading is small (~3.96 ms current Test, ~4.0–4.6 ms old
Main/Test) compared with trace (48–60 ms), because shadows/reflections are off.
On Maximum/water views it becomes the dominant pass (historical 123–129 ms on
Lisbon/Madeira) due to six-march water work. On both paths, misses still pay the
full-screen invocation and 3 texture fetches, and hit-record attachments are
cleared unconditionally (`OctreeRaymarchRenderer.cpp:1740-1760`). Also, because
the trace pass's invocation-local ancestor stack is not carried in the hit
record, the split shade pass starts with `rmHitStackDepth = 0` and its base/ring
/AO lookups that miss the hit node fall back to root descents (G8; fixed by
P0.4).

### 5.3 Confirmed gaps and defects in the current culling/occlusion logic

| ID | Observation | Evidence | Consequence |
|---|---|---|---|
| G1 | **Tight root interval not reused** on default path | `RaymarchPrelude.glsl:2141-2167` returns expanded surface AABB; `:1407-1418` only reuses `rootT0/rootT1` when `rmRootBoxIsCube()` (`:2143-2145`, true only displacement/tessellation); callers pass it at `:3139`, `:2243`. | `rmMarchRoot` re-slab-tests the root cube and marches from root-cube entry/exit instead of the tight surface-AABB interval; wasted empty-space steps on tree/plant/landmark/water layers where surface AABB is tighter than root cube. |
| G2 | **Cheap child-exit fast path is dead** | `RaymarchPrelude.glsl:1512` requires `pc.flags & 2u`; all three `pc.flags` assignments in `OctreeRaymarchRenderer.cpp:1491,1780,1855` set only `0` or `kFlagsWaterDistanceCaps = 4u`; no code sets bit 1. | Every descent executes the full `rmRayBoxInv` instead of the bit-identical far-plane exit test; also not used by `rmShadowMarchRoot` (which has its own full slab test at `:2508-2514`). |
| G3 | **Sky early-out scans roots per pixel** | `RaymarchPrelude.glsl:3016-3026` loops all roots on upward rays; `rmRootTestBox` also checks displacement/snow each time. | Upward sky pixels pay a root scan before returning false/true; CPU can compute the camera-above-all-roots predicate once per frame from the same expanded boxes. |
| G4 | **No primary-only frustum mask** | `hiddenRootMask` is global for camera/shadow/water (`RaymarchPrelude.glsl:134-136`, all root loops); `visibleRootCount` only trims hidden trailing roots (`MyApp.cpp:713-724`). | Off-screen roots still enter the per-pixel root interval loop/sort; using `hiddenRootMask` naively for frustum culling would break shadows/reflections from visible surfaces onto off-frustum geometry. |
| G5 | **No per-tile root coverage / no hardware visibility mask** | Fullscreen trace/shade draws cover all pixels (`OctreeRaymarchRenderer.cpp:1783-1793`, `1858-1859`); shade depth test off (`:487-490`); no tile/root prepass. | Sky/void pixels outside every root box and miss pixels in the shade pass still launch fragment shaders; record attachments are cleared every frame. |
| G6 | **Coarse LOD ignores child occupancy** | `descend` requires `nodeSize > lodCell` (`:1488-1500`); Empty/Solid child skip is inside `if (descend)` (`:1572-1608`); when LOD stops descent the parent field is sampled across all child cells. | Distant/horizon band with LOD-coarsened cells spends field samples/iterations traversing empty/solid child cells whose type is already stored in parent metadata. |
| G7 | **Snow disables all solid child skipping in primary/shadow** | `bumpActive = ... snowActive() ...` (`:1589-1601`); shadow `displaced = snowActive() || ...` (`:2543-2560`). Snow is a non-negative field offset (`F=base-snow`; `base<0 ⇒ F<0`), and the shadow field pass explicitly skips snow (`rmShadowFieldPass`). | With snow active, every Empty/Solid child on solids falls back to parent sampling; Solid-child skip remains exact under snow, and shadow child skip is unaffected by snow at all. |
| G8 | **Trace copies dead ancestor stack; split shade loses the stack cache** | `rmMarchRoot` copies `stackNode` into `rmHitStackNode` on every accepted hit (`:1668-1671,1708-1710,1876-1877`); split trace calls no shading/ring helper (`OctreeRaymarchTrace.frag:44-81`); the split shade invocation starts with `rmHitStackDepth = 0`, and the hit record carries no stack (`OctreeRaymarchTrace.frag:38-40,78-81`). | Trace pays dead local stores/register/scratch pressure; shade's `rmFindNodeFromStack` falls back to root descents for base-point/ring/AO lookups not contained in the hit node (up to ~5 descents per solid hit, ~15 per curved water hit). Rebuild the ancestor chain once in the shade pass instead. |
| G9 | **Shadow march has no carry-forward cache** | Shadow loop evaluates `dNext = rmField(...)` at `tNext` (`:2740-2742`) then recomputes `rmFieldEx(node, p)` at the same `t`/node on the next iteration (`:2597-2601`); primary march reuses cached sample (`:1437-1442,1615-1625`). | Roughly doubles shadow field evaluations per step (when shadows are enabled). |
| G10 | **Shadow root duplicate test and snow-confused box/gate** | `rmShadowMarchRoot` re-tests its root box (`:2446-2452`) after `solidShadowTraceRange` already computed an interval (`:2828-2841`); caller `rmRootTestBox` adds snow bound while shadow box excludes it; `displaced = snowActive() || ...` (`:2543-2545`) disables Empty/Solid child skip even though `rmShadowFieldPass` excludes snow (`:583-586`). | Duplicate slab tests, wider-than-necessary roots and lost exact child skips on snowy shadow rays. |
| G11 | **GI ray ignores `rmRootVisible()`** | `rmMarchIndirectRay` loops solid roots without checking root visibility (`:2285-2291`) despite the visibility contract (`:134-136`); GI default off. | Hidden impostor-handoff roots can still contribute bounce hits when GI is enabled. |
| G12 | **Water secondary-ray limitations** | Water surface shadow uses full `solidShadowTrace` whenever shadows are enabled and caps are off (`RaymarchShadeBody.glsl:218-228`); refraction runs its full 512-step budget regardless of `maxThickness` (`:247,289-295`); water hard-codes `waterParams[0]` (`:609`). | Water-heavy Maximum views spend most time in these lobes; distance/contribution bounds are quality-gated, not exact. |
| G13 | **Scene-view panes bypass split path and root visibility** | `SceneViewRenderer` calls single-pass `draw()` (`SceneViewRenderer.cpp:419-440`) and does not propagate `hiddenRootMask`/visible root count; each pane owns its own table mirror. | Panes pay single-pass cost/compile and cannot use impostor root hiding; multi-pane cost multiplies. |
| G14 | **Counters are compiled out; silent budget misses** | `#define rmCount(idx)` (`RaymarchPrelude.glsl:130-131`); `rmMarchRoot` returns false after budget exhaustion with no telemetry (`:1898-1899`). | Root tests / node visits / field evals / skips and budget-overflow holes cannot be attributed without an opt-in counter build. |
| G15 | **Absent child slots decode as `RM_TYPE_EMPTY`** | `rmNodeChildType` returns 0 (`RM_TYPE_EMPTY`) for absent slots (`RaymarchTable.glsl:66-70`); `LocalScene::buildRaymarchLayerSlice` does not write a type for a `nullptr` child (`LocalScene.cpp:453-469`). | Normally materialized non-surface nodes make this safe, but a malformed non-leaf Solid slot would be skipped as Empty in primary/shadow. Keep build diagnostics/validation and consider explicit Solid/unknown encoding if table format changes. |

---

## 6. Exact Culling and Occlusion Optimization Plan (Same Visual Detail)

The following proposals preserve the output **exactly** (or under an explicit
pixel-equality/pixel-diff gate where reconstruction changes). Each lists the
mechanism, exactness argument, expected impact, risk and validation. Estimates
are marked `[E]`; they are not measured until the phase is benchmarked.

### 6.1 P0 — Low-risk exact fixes (land first)

#### P0.1 Reuse the tight conservative root interval in `rmMarchRoot`

**Problem (G1):** `rmRootTestBox` returns the expanded surface AABB; default
`rmRootBoxIsCube()` is false, so `rmMarchRoot` re-tests `rmNodeMin(root)` /
`rmNodeSize(root)` and starts/ends at the root cube. For layers whose surface
AABB is much tighter (tree/plant/landmark roots in the Main logs), this is
empty-space traversal; for Test layer 1, the root cube is 30 m and surface AABB
matches, for many tree layers the cube is 7.7–30 km while AABB is smaller in
several axes. `[S]` (see `logs`/`LocalScene` root logs quoted in §2; exact
boxes depend on scene content).

**Fix:** Make `rmMarchRoot` always use the caller’s already-computed
conservative interval when `rootT0/rootT1` came from `rmRootTestBox`:
- remove/replace the stale `rmRootBoxIsCube()` gate (or rename it to reflect
  that `rmRootTestBox` always now returns the tight conservative box), and pass
  `haveRootInterval = true` from `rmTraversePrimary` and `rmMarchSolidRoots`;
- keep `t1 = min(rootT1, tMax)`; if a future path still has only the root cube
  interval, keep explicit `haveRootInterval` false behavior for that caller;
- apply the same rule to `rmMarchSolidRoots` for water refraction/reflection.
- optionally pass `rootT0/rootT1` into `rmShadowMarchRoot` after computing the
  loader-side interval with the shadow-pass box definition (excluding snow).

**Exactness:** expanded surface AABB is constructed to bound every sampled
surface point (displacement max bound + snow bound for solids; exact surface
AABB for water); clipping the root march to it cannot skip a crossing. Surface
AABB is inside the root cube; starting at `max(t0,0)` and ending at `min(t1,
tMax)` is a subset of root-cube sampling with no crossing outside the bound.

**Expected effect:** `[E]` removes redundant root slab tests and empty-space
root-cube traversal per root march; largest on multi-layer/tree/water scenes
and any layer whose root cube is much larger than its stored surface AABB.
Likely modest (<1–5 % trace per typical terrain-heavy view; higher on sparse
layers/cork/forest), but nearly free to implement. **Validation:** pixel-diff
identical on fixed cameras; debug views 50/64/77 (layer/hit LOD/shadow LOD)
unchanged; compare table hash; measure `octreeT`/`solid` and a counter for root
march iterations.

#### P0.2 Enable the bit-identical fast child-exit path

**Problem (G2):** `rmMarchRoot` already contains the Phase-4 F5 child exit
optimization (`RaymarchPrelude.glsl:1512-1544`) that computes only the far-plane
exit because the nudged point is already inside the child cell; code comment
states the arithmetic matches the slab’s `a/b` values and is bit-identical. But
the renderer only ever sets bit 2 for water caps
(`OctreeRaymarchRenderer.cpp:1491,1780,1855`), so bit 1 is dead.

**Fix:** Set `pc.flags` bit 1 unconditionally (e.g. `2u |
(waterDistanceCaps_ ? 4u : 0u)`) in all raymarch push constants; add the same
fast path (or a shared helper) to `rmShadowMarchRoot`’s child exit at
`:2508-2514` (same pn-inside-cell precondition, with its own `lodCell`/nudge
logic). Update docs/push-constant comment if bit semantics change.

**Exactness:** stated bit-identical; verify by pixel diff on Test/Main/Desert
and shadow debug views. Note `rmRayBoxInv` does the same computations including
entry; when pn is inside, `c1` exit is mathematically identical. Watch for
degenerate ray-plane `valid/haveAxis` fallback behavior (already handled).

**Expected effect:** `[E]` removes a full 3-axis slab test from every descent;
the old static analysis estimated F5 at 1–3 % of the march (`docs/raymarch-
octree.tex:1849`); this is free because the code already exists and adds no
risk beyond enabling it.

#### P0.3 CPU-precomputed sky/horizon predicate and primary-only frustum mask

**Mechanism:**
- Extend push constants (there are spare bytes in the 128 B limit; current
  push block is 40 B) or use unused flag bits:
  - `primarySkyClear`: true when `pc.rootCount <= RM_MAX_ROOTS` and the camera
    origin `ro.y` is strictly above the max Y of every **visible** expanded
    root test box for this frame. Because `ro` is camera position and root boxes
    change only with revision/snow/displacement settings, compute on CPU each
    frame (or on revision/hand-off change) and update `rmPrimaryRayEscapesUpward`
    to a single O(1) check (`rd.y > 0` && flag). Keep the per-pixel scan as a
    fallback when flag false.
  - `primaryRootMask`: a separate 32-bit mask of roots whose expanded surface
    AABB intersects the view frustum (conservative 6-plane AABB test; include
    any root crossing near plane or with unknown bounds). Use this **only** in
    `rmTraversePrimary`’s root loop (and sky predicate), not in `hiddenRootMask`
    because `hiddenRootMask` hides roots from shadow/water-bed marches too
    (`RaymarchPrelude.glsl:134-136`). Keep `hiddenRootMask` for impostor/trailing
    root trimming.
- Optionally build a **per-tile root bitmask** in CPU/compute: 16×16 pixel tiles,
  conservative tile frustum (four side planes + near/far) vs each root expanded
  box; store a 32-bit mask per tile in a small storage buffer (or compute on
  the fly per tile in compute). In the shader, fetch the tile mask and iterate
  only set bits instead of all roots; if mask == 0 return cleared record before
  root slab tests. For roots behind/around near plane, mark all tiles
  conservatively (safe). This is a root-coverage mask, not the previously
  rejected octree-node closed-cut tile cache (`docs/raymarch-octree.tex:156,
  1830-1865`); its conservative test is much simpler and cost is only one
  mask lookup.

**Exactness:** off-frustum root cannot contribute a primary hit; conservative
AABB/frustum/tile tests must include near-plane crossing as “potential hit”.
The separate primary mask cannot hide roots needed by secondary shadows/water
rays. Sky flag uses the same expanded boxes as `rmRootTestBox` with current
snow/displacement bounds; conservative fallback when counts >32.

**Expected effect:** `[E]` O(1) sky early-out removes per-sky-pixel root scans
(historical T1 early-out itself measured −1.6 % Main / −6.0 % Test trace with
the scan; the flag makes the predicate cheaper); primary-only frustum mask
removes off-screen root slab tests and interval sort entries (largest for
multi-layer Lisbon/Desert/landmark/scene roots); tile mask additionally reduces
the per-pixel root loop/sort to the roots covering that tile (11–16 roots
historically). All are exact; measure root-test counter and `octreeT`.

#### P0.4 Trace/shade ancestor-stack handling, snow/shadow child skip and GI visibility

- **Dead trace stack copy:** Define a trace-only macro in
  `OctreeRaymarchTrace.frag` (for example `OCTREE_TRACE_ONLY 1`) and guard the
  three `rmHitStackNode` copies in `rmMarchRoot`
  (`RaymarchPrelude.glsl:1670-1671,1708-1710,1876-1877`) plus the global array
  declaration when tracing. The split trace never calls shading/ring/AO
  helpers; single-pass keeps the copy for debug fallback views. Verify via ACO
  stats whether the compiler already dead-code eliminates; if so no change, if
  not it removes local stores and scratch.
- **Restore the ancestor-stack cache in the split shade pass:** The split shade
  invocation starts with `rmHitStackDepth = 0` and the hit record carries no
  stack, so `rmFindNodeFromStack()` falls back to a full root descent whenever
  the hit node does not contain the queried base point / ring quadrant / AO
  probe (`RaymarchPrelude.glsl:876-887,972-1220,1924-2074`). Before
  `rmShadeResolvedHit`, reconstruct the ancestor chain once from
  `rmRoots[nearestRoot].node` down to `nearestNode` with the same child-slot
  descent, filling `rmHitStackNode[]`/`rmHitStackDepth`. (Do not try to carry
  invocation-local trace globals into the shade pass; the record has no stack
  channel.) Exact: same descent/containment semantics; validate split output
  against single-pass/debug views and pixel diff.
- **Snow solid-child skip:** In `rmMarchRoot`, when `snowActive()` is true and
  material displacement is not active, keep the `RM_TYPE_SOLID` child skip
  (`base < 0` everywhere in child ⇒ `base - snowHeight < 0` since
  `snowHeight >= 0`); only Empty children need conservative sampling because
  snow can move the surface into an outside child. In `rmShadowMarchRoot`,
  `rmFieldEx` runs with `rmShadowFieldPass = true` and skips snow altogether, so
  remove `snowActive()` from the `displaced` gate at `:2544-2545` (keep material
  displacement gating). This restores both Empty and Solid child skips for
  snowy shadow rays. Snow AO (`rmSdfAO`) is also enabled by `snowActive()` via
  `rmFieldDisplacementActive` (`:510-512`); see P1.5 for its cost.
- **GI hidden-root fix:** `rmMarchIndirectRay()` does not call `rmRootVisible()`
  (`:2285-2291`); add the same check as every other root loop so an impostor
  hand-off cannot make hidden SDF roots contribute GI hits. Exact; default GI
  is off but the contract at `:134-136` requires it.

**Exactness:** all conditions derive from the same field expressions; snow
non-negativity is structural (`Snow.glsl` returns non-negative height factors);
shadow pass already excludes snow from the field, so its `snowActive()` gate
was conservative-only. Pixel-diff gates and snow-on debug captures validate.

#### P0.5 Shade-pass depth rejection + no hit-record clear (no format change)

**Mechanism:** pass 1 writes `gl_FragDepth < 1` for accepted hits and leaves
the cleared depth attachment at `1.0` for misses. Configure the shade pass with:

- depth test enabled, depth write disabled, compare `VK_COMPARE_OP_GREATER`;
- dynamic viewport `minDepth = maxDepth = 1.0` in `drawShading()` (the fullscreen
  triangle rasterizes at depth 1.0);
- no `gl_FragDepth` write in `OctreeRaymarchShade.frag` (currently it never
  writes depth), and ideally `layout(early_fragment_tests) in;` / remove the
  early `meta.z` discard so the depth test can reject misses before the shader
  runs;
- hit-record colour attachments `loadOp = DONT_CARE` (and stencil-free), since
  shade never reads miss pixels; depth still clears in pass 1.

For hit pixels, depth `< 1.0` so `1.0 > depth` passes; miss pixels have
`depth = 1.0`, so `1.0 > 1.0` fails early. This removes the three `texelFetch`
loads and full-screen shade setup for sky/miss pixels and removes the 44 MB
clear of hit-record targets at 720p.

**Edge case / exactness:** a hit clamped to exactly `gl_FragDepth == 1.0`
(far-plane degenerate) would be rejected by `GREATER`; either clamp hit depth
to `1.0 - epsilon` in the trace pass (matching far-plane policy) or exclude
those pixels in a fallback path. Also keep `meta.z` discard as a defensive
fallback for debug/single-pass compatibility. Verify with pixel diff,
especially horizon/far pixels, sky-only frames, and derivative-dependent
shading around silhouette edges. If an early depth test is blocked by some
shader discard/derivative, measure and adjust (`early_fragment_tests`).

#### P0.6 Optional hardware stencil root-coverage culling for trace

**Mechanism:** extend P0.5's early-depth idea to skip trace fragments outside
all root boxes. Rasterize conservative expanded root rejection boxes (or CPU
screen-space conservative quads; full-screen for near-plane crossings) into a
stencil bit before trace, require that bit in the trace stencil test, and mark
accepted hits in a second stencil bit for a stencil-based shade mask. This
requires a depth+stencil format and feature detection/fallback, and must
preserve the sampled depth aspect contract for composite/droplets/SDF.

**Important caveat:** `OctreeRaymarchTrace.frag` writes `gl_FragDepth`, so a
later depth test is forced; whether the stencil test also stays early on a
given GPU/driver must be verified (`early_fragment_tests`, shader stats). If
hardware still executes the trace fragment for rejected pixels, the stencil
proxy buys little; in that case rely on P0.3's per-tile primary root mask and
P0.5's shade depth rejection, and keep the proxy pass as a no-risk fallback
experiment. A simpler alternative that avoids format changes is the per-tile
root bitmask in P0.3 plus in-shader early return when the tile mask is zero.

**Exactness:** conservative root boxes cannot hide a valid hit; stencil hit bit
is exact for accepted hits. Pixel-diff must be identical.

**Expected effect:** `[E]` on a mostly-sky view (historical capture ~49.9 % sky)
skipping trace fragments outside root boxes can remove fragment invocations and
per-pixel root scans outside geometry; on terrain-filling views (cork/water)
the union of root boxes often covers most of the screen, so the shade miss
rejection in P0.5 is the larger reliable win. Need measure covered-pixel
fraction and A/B GPU timestamps; plumbing/format risk moderate.

### 6.2 P1 — Exact traversal and traffic optimizations

#### P1.1 Coarse-LOD child occupancy skipping

**Mechanism:** In `rmMarchRoot`, when `descend == false` because
`nodeSize <= lodCell` (LOD gate) but the node is not a leaf, still compute the
child cube containing `t+nudge` and its exit. If the child slot has no stored
index and is not pruned and its `rmNodeChildType` is Empty (or Solid with the
same safe-bump rule as the descend branch), skip `t` to `max(cellExit, t+nudge)`
and `continue` without evaluating `rmFieldEx` on the parent field. If the child
is a stored Surface or pruned Surface, sample the parent field as now (with
`cellExit` clamped to that child so the ray visits children in order). Apply
the same logic to `rmShadowMarchRoot` when `!descend` due `coarser == false`
(the inherited LOD cell size is reached), using the shadow-safe rules.

**Exactness:** Empty/Solid child classification is the same invariant already
used when descending: the unbumped isosurface cannot cross an all-outside or
all-inside child. The LOD gate previously skipped *descending* into children
but did not change field values; adding child skip only removes field samples
that are provably on the non-crossing side of the surface. For bump-active
fields, keep the existing conservative fallback (sample parent unless
confined-CSG empty skip applies); for snow primary keep Solid skip as in P0.4.
Clamp `cellExit` so skipping does not jump over a Surface child.

**Expected effect:** `[E]` targets the distant/horizon band that the old
over-march map showed saturating the step clamp; at LOD-coarsened nodes the
parent field may otherwise be sphere-traced through many empty/solid child
cells. Exact; measure field-eval and iteration counters plus pixel diff.

#### P1.2 Batched hierarchy descent

**Mechanism:** Inside `rmMarchRoot` (and `rmShadowMarchRoot`), collapse the
consecutive descent iterations into an inner loop: while the node is non-leaf,
coarser than LOD/shadow cell, and the child slot is a stored Surface child,
push/update node and cellExit and recompute `p`/nudge for the next level without
returning to the outer field-sample loop. Empty/Solid skips can also update `t`
and restart descent from the parent as needed. Preserve the same nudge, child
slot, slab arithmetic and iteration-budget accounting (or explicitly count
each inner descent against the budget to keep the step-limit semantics
identical for edge cases).

**Exactness:** The pure descent iterations currently perform no field sample
and no hit acceptance; they only update `(node,nodeExit,stack)`. Batching
produces the same state before the first sampled field, provided the child
selection/slab math and budget count are preserved bit-for-bit. Water depths up
to 17 and terrain depths 13–16 mean many loops are pure descent. `[E]` Expected
2–8 % trace reduction; pixel-diff identical.

#### P1.3 Shadow-march carry-forward cache, root interval and cheap child exit

**Mechanism:** `rmShadowMarchRoot` currently evaluates `rmField` at `tNext` at
the end of an iteration (`RaymarchPrelude.glsl:2740-2742`) and re-evaluates
`rmFieldEx` at the same `(node, t)` at the top of the next iteration
(`:2597-2601`). Mirror the primary march's carry-forward cache
(`cachedNode/cachedT/cachedD/cachedBase/cachedMaxDisp/cachedCsg`,
`RaymarchPrelude.glsl:1437-1442,1615-1625,1886-1891`) in the shadow march;
invalidate on every `continue`/skip/pop path exactly as the primary march does.
Also pass the already-tested shadow root interval into `rmShadowMarchRoot` with
a `haveRootInterval` flag (remove the duplicate `rmRayBoxInv` at `:2446-2452`),
with the shadow box definition excluding snow bound (since shadow field skips
snow via `rmShadowFieldPass`), and add the cheap far-plane child-exit path to
its descent at `:2508-2514`.

**Exactness:** same `(node,t)` field expression and same NaN/skip policy;
carry-forward caching is bit-exact by construction. Shadow rejection boxes with
displacement-only expansion are exact for the shadow field that explicitly
skips snow (`:583-586`); ensure the caller's sorted interval uses the same
shadow box definition and keep `rmRootTestBox` snow-expanded for camera/water
primary. Validate hard/soft shadow debug views and pixel diff, including snow
and displacement materials.

**Expected effect:** `[E]` roughly halves shadow field evaluations per step
(one of the largest exact wins when shadows are enabled; historical Lisbon
shadow-off delta was 38.58 ms solid), plus one slab test per shadow root and
faster descents. Zero effect when shadows are off (default Minimal).

#### P1.4 Reduce hit-record bandwidth and remove clears

**Mechanism:** After P0.5 (depth rejection of miss pixels; also true for the
P0.6 stencil hit mask), no miss pixels are shaded, so hit-record clears can be
removed (`loadOp = DONT_CARE`). Optionally compress the record from 48 B/px to
32 B/px (two RGBA32F attachments) or a packed layout:

- reconstruct `hitPos = ro + rd * t` in the shading pass from the exact stored
  `t`, the camera ray, and the same `ro/rd` formula; verify bit/pixel equality;
- pack `root`/`brush`/`flags`/`marchIterations` into one RGBA32F or integer
  32-bit field (node index is <2^24; root/brush small; iterations ≤1023) while
  keeping `t` and normal in full float precision;
- or keep three attachments for ease and only remove clears; compare risk vs
  bandwidth savings.

**Exactness:** if `hitPos` reconstruction is identical (same FMA formula), two
attachment compaction preserves all values used by shading; packing integer
metadata is exact; validate pixel diff on all scenes and debug view 64 (step
heat uses `meta.w`). Expected traffic reduction: 132.7 MB/frame → ~59 MB/frame
at 720p with 32 B write+read and no clear (≈56 %), `[E]` likely 1–3 ms on the
iGPU bandwidth; larger relative at 1080p/4K.

#### P1.5 Derived node flags, finite-corner fast path, snow bound and AO

**Mechanism:** Use the free `meta.w` bits 2..7 (`RaymarchNodeRecord.glsl:36-37`;
bits 0/1 are leaf/payload, bits 8..15 pruned mask, bits 16..31 child types) in
`OctreeDerive.comp` to cache per-node classes:

- `all-finite corners` flag: fast `rmTrilinearSdf()` path without the per-corner
  finite sentinel checks/renormalization loop (`RaymarchTable.glsl:93-117`); keep
  identical weighted-sum order/parity for exactness and verify pixel diff plus
  table hash/revision handling.
- resolved material-displacement/CSG class and confinement flags so skip gates
  avoid recomputing `rmDisplacementParams()` and branchy material classification
  per sample (`DisplacementField.glsl:112-273`); cache material displacement
  parameters and wavelength per node/material like `rmCachedBrush` (`:460-471`).
- Tighten `snowHeightBound()` from `1.35` to its actual structural upper bound
  `1.15 × maxHeight` (`Snow.glsl` factors `0.85 + 0.30*noise01` and flatness),
  or prove the exact maximum, reducing root test box and snow band slack
  (`RaymarchPrelude.glsl:580-598,2160-2165`).

For snow AO (`rmSdfAO`, `:1924-1975`): all 4 probes currently run whenever snow
is active because `rmFieldDisplacementActive()` includes snow (`:510-512`); the
exact parts are restored ancestor-stack reuse (P0.4) and cached material
parameters. A probe-count reduction at far/coarse LOD must be pixel-diff-gated
(see §6.3), not treated as exact.

**Expected effect:** `[E]` fewer branches/loads per field sample; moderate on
all scenes, larger on displacement/snow scenes. Table record/flag changes need
full vs incremental hash verification and partial-publish tests.

#### P1.6 Conservative primary horizon/near-exit early-out

**Mechanism:** The shadow march has a conservative horizon early-out
(`RaymarchPrelude.glsl:2698-2731`: if the field's conservative span covers the
rest of the root interval, no crossing is possible and the root returns).
`rmMarchRoot` lacks the equivalent. Add it only where the proof is valid:

- only for the pure trilinear / payload `1/L` path with no active displacement,
  CSG in-band floor or other non-Lipschitz step branch;
- only when the node is the effective LOD cell (no child descent pending), or
  when the bound is valid over the entire node/root interval;
- use `min(stepLen, abs(d)*invLip)` and check `t + safeSpan >= nodeExit/rootEnd`;
  otherwise keep normal sphere stepping. Do not apply to displaced/CSG in-band
  regions where feature floors shorten steps.

**Exactness:** same conservative-distance argument as the shipped shadow proof;
gate strictly on preconditions and validate primary-step heat (debug mode 64),
horizon/grazing rays and displaced scenes by pixel diff.

**Expected effect:** `[E]` skip remaining field samples/iterations on distant
empty/horizon rays without changing accepted hits; targets the over-march band
shown by the historical heat map. Keep the default budget unchanged.

#### P1.7 Root ordering, compact masks and root-field reuse

- **Root ordering for shadow/water:** Primary sorts root intervals front-to-back
  per pixel. Shadow and water-bed loops do the same but sort arrays repeatedly.
  Precompute per-frame root order/masks on CPU (visible/solid/water root masks,
  distance-ordered root index list) and use compact bitmasks in the loop,
  avoiding per-pixel `kind`/`rmRootVisible` branches (`:2194-2208,2828-2841`).
  Exact: all candidate roots still tested; only iteration order/membership of
  provably hidden roots changes. For overlapping root ties, keep stable order
  if nearest-hit equality behavior matters.
- **Root spare fields:** `RaymarchRoot.pad` and `surfaceMin.w/surfaceMax.w` are
  unused (`RaymarchTable.glsl:26-33`); use them for per-root displacement-bound
  expansion (P1.5) or pre-expanded bounds/quantized root metadata to avoid
  per-pixel expansion arithmetic.
- **Scene-view pane parity:** `SceneViewRenderer` uses single-pass `draw()` and
  does not propagate hidden roots/visible count (`SceneViewRenderer.cpp:419-440`);
  either route panes through the split/shade depth trick (P0.5) and root masks,
  or accept the single-pass cost explicitly. Panes also own separate table
  mirrors; sharing immutable revision buffers across panes would cut memory.

#### P1.8 Hot/cold node record layout (larger cache/latency investment)

The 96 B node record spans two cache lines; traversal needs corner SDFs,
cube min/size, metadata and `1/L`, while HSV/UV/material payload is only needed
on shading/displacement (`RaymarchNodeRecord.glsl:20-28`). Consider splitting a
64 B hot traversal record from cold shading payload or a SoA cold buffer indexed
by node id; keep sibling contiguity and optionally test DFS/Morton ordering for
subtree locality. This changes the table layout, derive pass, partial upload,
hash/verify scripts and scene-view mirrors; validate byte/hash equivalence and
pixel-identical output. Effort high; measure cache/latency benefit before
committing.

#### P1.9 Secondary-ray and water cleanups (quality considerations)

- Apply P0.1/P0.2/P0.4/P1.3/P1.4 to `rmMarchSolidRoots` and `rmShadowMarchRoot`;
  add exact carry-forward to shadow; keep existing R4 reflection skip weight and
  distance-ramp reflection step LOD (`RaymarchShadeBody.glsl:70-118,184-208`).
- Do not enable `VULKAN_WATER_DISTANCE_CAPS` by default for same-detail; it is a
  measured 124.6 ms Lisbon saving but visibly removes far water reflection/shadow.
  If a larger water win is needed, evaluate bounded-contribution pruning with
  explicit error bounds (below §6.3): e.g. skip/limit the refraction march when
  worst-case Beer–Lambert+tint contribution is below a pixel threshold, skip
  secondary-hit shadow rays when weighted contribution is below threshold, or
  add a faded far-shadow budget for water; all require pixel-diff gates and must
  preserve near-water images.
- `rmMarchIndirectRay` (GI) should reuse tighter root boxes/cheap child exit and
  root visibility; GI default off.

#### P1.10 Per-root displacement bounds using unused root padding

**Mechanism:** `RaymarchRoot.pad` is an unused 32-bit word (`OctreeRaymarchRoot.hpp:
15-23`; `RaymarchTable.glsl:26-35`). During table build, store a conservative
maximum displacement extent for each root’s materials (zero for water and
non-displaced layers; max over solid cells/materials, or global bound fallback
if unknown). In `rmRootTestBox`, expand a solid root by its per-root bound
instead of the global `ubo.displacementMaxBound` (still add snow bound when
snow active). In shadow march use the same per-root bound (shadow skips snow).

**Exactness:** per-root bound must be a true upper bound over every material
present in the root; conservative fallback to global bound if unavailable.
Smaller boxes only reject rays that cannot hit reachable surface points.
Expected: tighter root intervals/less empty root cube on scenes where some
layers are non-displaced while global displacement is enabled; exact, low
effort.

### 6.3 P2 — Conditional / measured-before-shipping

- **Water bounded-contribution pruning (quality-gated):** extend the R4
  reflection skip-weight pattern to refraction/secondary-hit shadows with an
  explicit error bound: precompute an upper bound on the transmitted bed
  contribution from `absorption`, `maxThickness`, `transparency`, `waterTint`
  and `depthFalloff`, skip or distance-limit the 512-step refraction march when
  the worst-case contribution is below a pixel threshold; skip secondary-hit
  shadow rays when `reflMix`/transmittance weights their contribution below the
  threshold; add a faded far-shadow LOD for the water surface shadow (the
  optional caps already have a fade; reflection does not). Define numeric
  pixel-diff gates and validate near-water screenshots; do not classify this
  as exact culling. Also consider a screen-footprint/shadow-LOD budget for the
  refraction lobe only after pixel-diff validation (it currently always uses
  512 steps while reflection scales 512→256).
- **Conservative coarse depth/HZB or previous-frame depth for primary root
  occlusion (high risk, experimental):** render a low-resolution coarse trace
  or use dilated previous-frame solid depth (already bound as `ssrDepthTex` at
  set 0 bindings 19/20 but unused by the octree shader) as a conservative
  maximum-depth bound to skip roots starting behind a nearer surface. Must use
  farthest/dilated depth with motion/disocclusion guards; validate camera-motion
  sweeps and pixel diff. Could be negative net benefit; measure only after the
  exact P0/P1 work.
- **Shader variant specialization:** separate trace/shade variants or
  specialization constants for snow off/on, displacement/CSG off/on, debug off,
  secondary lobes off/on. This preserves exact math when the flags match the
  uniform values. The old monolith was 256 VGPR/89 KB scratch and R5 measured
  ~1 % after split; the current split shaders likely have lower pressure, so
  obtain fresh ACO/RenderDoc stats first. If still near the 256-VGPR cap, this
  is a high-payoff low-visual-risk lever. Coordinate with T10 pipeline-cache
  work because cold compilation of the raymarch monolith is **426 s** on the
  current Test single-pass fallback (and 354+249 s reported earlier).
- **Compile out fallback classifiers** (`OCTREE_NO_FALLBACK`) when the derive
  pass is guaranteed to have run; verify table revision/derive contract first.
- **Root interval array optimization:** `RmRootInterval iv[32]` is 384 B of
  local state; if ACO stats show it spills, consider a compact fixed array or
  splitting the fast path for root counts ≤16/≤8 via specialization. Do not
  sacrifice root-sort correctness.
- **Shadow-bundle tile pruning / soft-penumbra early-out:** per-tile conservative
  AABB of hit positions + light direction could skip roots outside a tile's
  shadow-ray bundle; soft-shadow visibility could stop once the composed
  visibility error is below a quantisation threshold. Both need conservative
  proofs and pixel-diff gates; hard shadows already return on first occluder.
- **AO probe reduction at coarse/far LOD:** `rmSdfAO` runs four hemisphere
  probes whenever displacement or snow is active (`RaymarchPrelude.glsl:1924-
  1975`). Keep exact stack/material reuse; only reduce far/coarse probe counts
  behind an explicit debug-view/pixel-diff gate. First deduplicate snow samples
  (below §7).
- **Scene-view pane split/unified path:** move panes off the single-pass shader
  to the split trace/shade pipeline (or at least propagate root masks); this is
  an architecture change with compile/cache impact, not a one-line fix.

### 6.4 Rejected / not-recommended for the same-detail goal

| Approach | Why not for this goal |
|---|---|
| Lowering default step budget globally (e.g. 512/256) | Test improved at 256, but Main regressed +9.07 ms at 256 and can leave holes on grazing rays; adaptive per-root/distance budgets are already in place and exact culling should remove wasted steps first. |
| Hard water distance caps (`VULKAN_WATER_DISTANCE_CAPS`) | Saves 124.6 ms on old Lisbon water view but flattens far water; needs visual gate/fade and is a quality tier, not same-detail. |
| Half-resolution primary trace / shade | Changes silhouettes, thin rivers/leaves and sub-pixel hit records; would not preserve visual detail. (SDF block raycast/cloud block ray are already opt-in quality knobs for their own effects.) |
| Temporal reprojection / previous-frame node caches | Unproven prefix condition; can miss geometry/disocclusion; old report rejected temporal/tile closed-cut caches for primary traversal (`docs/raymarch-octree.tex:1156-1235,1830-1865`). |
| Per-pixel/neighbor traversal sharing as a first step | Old analysis measured small expected gains (<1–6 %) and high complexity; root/tile visibility and exact occupancy skips are simpler and directly target known waste. |
| Using `hiddenRootMask` for primary frustum culling | Would also hide off-frustum roots from shadow/water secondary marches, losing shadows/reflections; use separate primary-only mask. |
| Screen-space hit epsilon / LOD pixel reductions | These are explicit sub-pixel approximations (`Settings.hpp:191-206`); keep as optional quality controls with pixel-diff thresholds, not exact culling. |

---

## 7. Broader Culling/Occlusion Opportunities Across Effects

These do not change the primary ray marcher but matter for the “all rendering
techniques and effects” budget, especially at Maximum/4K/dense forest. Exact
items are marked exact; low-res/probe changes are quality-gated.

1. **Sky/equirect probe**: 2048×1024 probe is cached while cloudless/aurora-off
   but re-rendered every frame while clouds or aurora are active
   (`MyApp.hpp:3878-3941`; `SkyRenderer.cpp:1014-1175`). **Exact:** gate aurora
   compute/probe refresh by day when the shader's night mask is zero (the
   shader already returns zero by day, `Aurora.glsl:31-35`); avoid the empty CB
   submit on cached probe frames. **Quality-gated:** refresh the probe at
   half-resolution or reduced cadence while clouds/aurora animate; on-screen sky
   stays full res. On-screen sky is depth-tested against traversal depth and
   only shades background pixels (`SkyRenderer.cpp:96-103`).
2. **Volumetric clouds**: each sample calls `cloudPuffSDF` twice (once for the
   skip test, once inside `cloudSlabDensity`, `Clouds.glsl:379-389,248`) —
   pass the computed `sdfW` through for a bit-identical saving. `raycastPixelSize`
   currently only quantizes the ray direction to a block center while every
   fragment still runs `raymarchClouds` (`SkyRenderer.frag:96-115`); render the
   cloud layer to a true lower-resolution target and upsample (the pixelated
   look is already documented). Share a low-res cloud-shadow transmittance
   field among solid shading, grass, water reflection fallback and fog quadrature
   instead of each lighting/shadow query evaluating 3 cloud slabs
   (`Clouds.glsl:479-517`; `PostProcessRenderer.frag:155-167`). Skip light-march
   samples once `lightTrans`/density is negligible and avoid evaluating all 3
   tiers per cheap light tap. Cloud shadows are penumbra-soft; validate with
   `scripts/test_cloud_shadow_consistency.sh`.
3. **Atmosphere**: closed-form and cheap (historical post 0.26–0.40 ms;
   cloud-shadow quadrature adds ~0.36 ms on dense High scene). Add a uniform
   fast path when extinction/scatter terms are zero, skip chromaticity when
   `sunScatterIntensity <= 0` or cloud transmittance <= 0 (`Atmosphere.glsl:153-
   203`), and reuse the shared cloud shadow field for the quadrature; exact for
   the zero terms, quality-gated for the shared shadow field.
4. **Atmospheric SDF**: **exact** optimization: cell offsets (Fibonacci/blue
   noise/Perlin FBM), wind-driven positions and organic rotation depend only on
   the integer cell (plus seed/time); cache them when `floor(p/spacing)` is
   unchanged across march steps instead of recomputing all 8 candidate cells
   every step (`AtmosphericSdf.glsl:219-261`). Move the 10-vec4 finiteness check
   to CPU packing (`SkySphere.cpp` already sanitizes) so disabled/normal cost is
   one compare. Quality-gated: render the effect into a half-resolution
   offscreen layer with depth-aware composite, or scale step budget over the
   fade interval. Default off.
5. **Ground dust**: default off; `Storm`/`Fog` presets force it on. **Exact:**
   skip domain-warp samples when `warpAmount == 0` (already), early-out height
   profile before noise (already), and avoid steps wasted over thin slabs by
   stepping by a world-space or min-step count scaled by `(t1-t0)` (current
   `dt=(t1-t0)/steps`, `Dust.glsl:176-188`). **Quality-gated:** half/quarter-res
   offscreen dust composite (soft volume) and a coarse-grid shared wind probe
   (wind frequency is ~0.002 1/m, far larger than a pixel). Keep depth clip and
   transmittance early-out.
6. **Aurora**: default off (Winter only). **Exact:** CPU day gate as above.
   Quality-gated: compute at 30 Hz/every N frames and reuse last layer (pattern
   animates slowly via twist time); reduce probe refresh cadence tied to aurora.
   Accumulate dominates resolve (262k threads × 8–48 iterations with atomics);
   optimise cadence/gating before glow convolution.
7. **Dynamic snow**: **exact** deduplication: `rmHitAllowed` computes
   `snowAdjustNormal` (5-tap gradient) and `rmResolveHitShading` recomputes
   `snowHeight`; `SolidSurface` re-evaluates `snowPresence` and
   `snowAdjustNormal` when coverage is deferred. Reuse one `snowSample` result
   and gradient across hit acceptance, displacement reconstruction and shading;
   skip the gradient when slope/temperature coverage is zero. Tighten
   `snowHeightBound` from 1.35× to the actual 1.15× structural bound (P1.5).
   Snow shadow rays already skip the snow field; fix the shadow child-skip gate
   (P0.4). Quality-gated: far-LOD gradient simplification / AO probe reduction.
8. **Vegetation grass/impostors**: GPU cull emits both blade and impostor
   command streams at full chunk `instanceCount` (`IndirectRenderer.comp:616-
   643`); split per-instance instance ranges by camera distance in cull so each
   stream only processes its range, exact same hand-off. Vertex shader runs
   `windSVF` + 3 Perlin2 per vertex ×36 vertices × depth+colour passes
   (`VegetationRenderer.vert:84-142`): hoist wind terms per tuft/instance into
   a compute cache or constant across vertices (wind features are hundreds of
   metres; tuft variation is small, so per-tuft is low risk). Precompute the
   20-view impostor layer per instance in compute instead of per vertex in both
   passes (`ImpostorViews.glsl:11-36`); keep exact view selection. Add
   solid-depth Hi-Z occlusion culling in a later frame (passes are decoupled;
   conservative depth/margin) and share cloud-shadow cache. Grass default off;
   vegetation render-scale 0.5 is existing quality knob (billboard coverage was
   an issue before composite closest-depth fix).
9. **Leaf-card foliage**: `FoliageRenderer` draws `cardCount × treeCount`
   instances per shared model; vertex LOD/distance culls each card but every
   instance is submitted (`FoliageRenderer.cpp:681-753`; `Foliage.vert:120-165`;
   dense current forests produce millions of cards). **Exact:** GPU/CPU frustum
   + distance cull of tree instances/card clusters via indirect draw/compact
   tree index buffer; per-layer draw ranges instead of only trimming a trailing
   hidden tail; move rank-LOD decision into cull/compaction (keep exact
   16/8/4 thresholds) and front-to-back card ordering for depth-test overdraw.
   This is likely the largest non-raymarcher win on forest views.
10. **Tree/plant impostors**: one instanced quad draw per asset layer over all
    instances with only vertex-stage distance/height cull
    (`TreeImpostorRenderer.cpp:585-658`; `TreeImpostor.vert:48-67`). **Exact:**
    GPU frustum/distance compaction + indirect-count draw (near hand-off and
    >far-plane rejection unchanged); use scene far plane/per-layer visibility
    distance instead of fixed 20 km. Optional near-cell fast path in fragment
    when one atlas weight is ~1 (pixel-diff gate).
11. **Cull dispatch capacity**: `getCullDispatchCountLocked()` returns allocated
 
    slot capacity (`IndirectRenderer.cpp:71-72`) and dispatch includes full
    `numCmds` (`:1433-1445`); empty slots still execute an invocation. Maintain
    an active list/count or dispatch active ranges only; exact, low effort.
12. **Generic SDF renderer**: default off. Instanced proxy cubes draw every
    container (`SdfRenderer.cpp:1944-1956`); `raycastPixelSize` only quantizes
    ray direction, fragments still execute full-res (`SdfRenderer.frag:399-
    412`). Add container frustum/GPU indirect cull, make raycast pixel size a
    true lower-resolution target + upsample, copy/preload solid depth at the
    coarse resolution (TODO `SdfRenderer.cpp:1843-1846`), skip full-res clears
    and transitions when marching/debug are disabled, and use active bullet
    counts to skip fixed 8-bullet smoke loops (`SdfSmoke.glsl:281-330,430-508`).
13. **Post-process composite**: feature-flag texture fetches with push/UBO bits
    (inactive video/SDF/debug/bbox/brush/fire/vegetation still sample full-res
    dummy/full targets; `PostProcessRenderer.frag:185-427`), defer sky-probe
    fetch until needed when solid alpha is opaque, and move expensive inline
    volumes (wind debug, atmospheric SDF, dust) to independent offscreen passes
    when resolution scaling is enabled. Keep atmosphere applied once last.
14. **Video layers**: active shape pass is already 0.40–1.27 ms; skipped without
    a shape. Add conservative screen-space scissor from outer bounds, solid-depth
    reject before the march/shading (currently full march runs behind terrain and
    is discarded in composite, `PostProcessRenderer.frag:367-383`), bounded
    clears of only the shape screen area, and move the pass to an async queue.
15. **Droplets**: default off. Replace 32-step SDF sphere trace with analytic
    sphere root (drop is a known sphere; keep fallback only for camera-inside),
    GPU frustum/visibility compaction for billboards, depth reject before 3 sky
    taps, and simulation cost controls (skip terrain SDF query for airborne
    particles with conservative bound; generation-stamp grid clear instead of
    clearing all 8192 buckets every substep; lower default substeps/iterations
    under Minimal).
16. **Wind trails / isosurface / debug overlay**: default off. Skip wind
    isosurface fullscreen pass when wind master is disabled; early-out when
    visible depth/fade makes alpha zero before gradient/flow taps; reduce
    bisection 8→5 with validation; compact valid trail segments into indirect
    draw and use 4-vertex indexed quads (current 6 vertices × 48 segments ×
    2,000 particles = 576k vertices). Extend post wind debug mode 2 to use scene
    depth and lower diagnostic overlay resolution; half/quarter-res diagnostic.
17. **Brush preview**: pass is recorded every frame while renderer exists, with
    full-res colour/depth clear, transitions, barriers and full-screen draw even
    when no brush is selected (radius 0 discard;
    `MyApp.hpp:3794-3844`; `BrushSdfRenderer.cpp:375-460`). Skip the clear/draw
    when radius/bounds are absent (or offscreen) and emit the timeline signal via
    minimal CB; scissor draw/clear to projected brush bounds; keep exact output.
18. **Debug overlay scans**: bounding-box task already idles after warmup, but
    `DebugSDFRenderer::render` still clears full-res colour+depth every frame
    when SDF content exists though debug is disabled
    (`DebugSDFRenderer.cpp:230-261`). Bind dummy 1×1 views and skip clears/fetches
    with a uniform gate; exact.
19. **Point-light shadows**: `shadeSolidSurface` loops all enabled lights and
    runs a finite-range SDF shadow march per shadow-casting light
    (`SolidSurface.glsl:318-389`); Lighting Test scales strongly with point count
    (solid 47→1026 ms from 1→32 points with shadows). A per-tile light cluster /
    range-and-NDL cull that skips lights with no contribution is exact and is the
    main scaling lever for multi-light scenes.
20. **Scene-view panes**: each pane owns a private raymarch renderer/table mirror
    and uses single-pass draw (`SceneViewRenderer.cpp:419-440`); main graph still
    submits cull/brush/veg/SDF/video when panes are active.
    **Exact:** branch composite on `sceneColor.a` before reconstructing sky/ray
    fetch (`SceneViewComposite.frag:33-49`), remove `final` target clear (full
    triangle overwrites), skip main-only tasks when panes are active, cache
    per-pane composite descriptors, and share immutable revision buffers across
    panes; use split trace/shade for panes or propagate root masks. Resolution
    scaling during pane drag is a quality-gated interaction improvement.

---

## 8. Implementation Roadmap, Expected Deltas and Validation

### 8.1 Phased roadmap

| Phase | Items | Why this order | Exit criteria |
|---|---|---|---|
| 0. Instrument | Re-enable `rmCount` counters behind opt-in SSBO/debug mode (root tests, early roots, root marches, node visits, field evals, carry hits, descents, skip counts, shadow steps, water lobes); refresh RenderDoc/ACO stats; add a headless reflections/refractions switch for water A/B | Need attribution before changing traversal; current counters are no-ops, old RenderDoc predates split/current content, and only shadows have a headless enable switch | Counters reproducible on Test/Main/Desert; ACO stats recorded; water A/B configurable |
| 1. Exact bug/dead-path fixes | P0.1 root interval reuse; P0.2 cheap child-exit bit; P0.4 split-shade stack restore + dead trace stack guard + snow solid-child/shadow skip + GI root visibility; P1.3 shadow carry-forward/root interval/cheap exit | Cheap exact changes remove known wasted work and make later A/B trustworthy; shadow cache is a large win when Maximum is enabled | Pixel-diff identical; `octreeT/octreeS` improve or unchanged; validation clean; shadow debug views match |
| 2. Shade/visibility culling | P0.5 shade-pass depth rejection + no hit-record clear; P0.6 optional stencil root coverage (feature-detect, early-test check) | Exact full-screen miss rejection without changing any format; trace root coverage only if early stencil is effective | Pixel-diff identical; trace/shade/record traffic A/B; GPU-assisted + sync validation clean; fallback path tested |
| 3. Root/tile visibility | P0.3 CPU sky flag + primary-only frustum mask + per-tile root mask | Largest exact per-pixel root-loop reduction; scales with root count/open-sky/multi-root scenes | Pixel-diff identical; root-test counter and `octreeT` A/B |
| 4. Traversal | P1.1 coarse-LOD child skip; P1.2 batched descent; P1.5 derived flags/finite-corner/snow bound; P1.6 primary horizon early-out; P1.10 per-root displacement bound; P1.7 root masks/order | Targets distant/horizon over-march, per-sample field cost and sparse layers | Pixel-diff identical; step/field counters reduced; benchmark all fixed cameras |
| 5. Record/shader | P1.4 record compaction/reconstruct hitPos; P1.8 hot/cold node layout if measured; P2 specialization if ACO justifies | Reduces bandwidth and register/scratch pressure; requires pixel/ACO/hash gates | Pixel-diff within 0 (or documented) threshold; debug view 64 unchanged; cold compile measured |
| 6. Broader effects | Tree/plant impostor and foliage frustum/Hi-Z culling; cull active count; vegetation instance-range split/wind cache; light tiling; cloud/aurora/probe gating; SDF/video/brush/debug/post/scene-view cleanup | Improves dense forest/grass/Maximum/4K scenes without changing primary look | A/B on forest/grass/Desert; visual captures unchanged where exact |

### 8.2 Expected impact ledger (all estimates, to be replaced by measurements)

| Change | Scope | Expected effect `[E]` | Confidence | Visual risk |
|---|---|---|---|---|
| P0.1 root interval reuse | Primary, water lobes, shadows | 1–5 % trace on multi-layer scenes; more on sparse tree/plant roots | High | Zero (exact conservative interval) |
| P0.2 cheap child exit bit | All marches | 1–3 % trace (already coded; dead flag) | High | Zero (bit-identical stated) |
| P0.3 CPU sky flag + primary root mask/tile mask | Primary trace | 2–10 % trace on open-sky/multi-root views; more root-loop save on Lisbon/landmark scenes | Medium-high | Zero (conservative frustum/tile box) |
| P0.4 split-shade stack restore + trace dead-copy guard | Shade hit path (5 solid / 15 curved-water descents); trace pressure | Hit-path/shade reduction on near/ring dense terrain/water; exact | Medium-high | Zero (same descent semantics) |
| P0.4 snow/shadow skip + GI visibility | Snow shadow/primary; GI | Restores exact Empty/Solid skips under snow; fixes hidden-root GI; modest on snow/Maximum | High | Zero |
| P0.5 shade depth rejection + no record clear | Shade + traffic | Skips all miss fragments and 3 texel fetches; clear traffic −44 MB/frame at 720p | High | Zero except `gl_FragDepth==1` clamp gate |
| P0.6 stencil root coverage | Trace outside root boxes | Open-sky fragment skip; limited on terrain-filling views and driver-dependent early stencil | Medium | Zero if conservative; format/plumbing risk |
| P1.1 coarse-LOD child occupancy skip | Distant/horizon band, all marches | 3–10 % trace on LOD-coarsened views; larger on water/shadow | Medium | Zero for non-bump; conservative fallback for bump |
| P1.2 batched descent | All marches | 2–8 % trace; depth-17 water benefits most | Medium | Zero with preserved budget counting |
| P1.3 shadow carry-forward + root interval/cheap exit | Maximum shadowed views | Roughly halves shadow field evals per step; large when shadows enabled | High | Zero (same field/skip policy) |
| P1.4 record compaction/no clears | Split pass bandwidth | 35–56 % record traffic reduction; ~1–3 ms at 720p iGPU | Medium | Low-medium (pixel-diff reconstruct) |
| P1.5 derived flags/finite fast path/snow bound | All samples, snow/displacement | Fewer branches/loads per sample; tighter snow bounds | Medium | Low (bit/pixel diff/table hash) |
| P1.6 primary horizon early-out | Distant/horizon trace | Removes remaining over-march steps without changing accepted hits | Medium | Zero under strict preconditions |
| P1.7/P1.10 root masks/order + per-root bounds | Multi-root / sparse layers | Smaller root loops/boxes; exact | Medium | Zero |
| P1.8 hot/cold node layout | Trace/shade cache locality | Unknown until measured; larger engineering effort | Medium | Zero (layout change/hash gate) |
| P1.9/P2 water bounded pruning | Water-heavy Maximum views | Largest quality-gated saving (refraction/shadow lobes); needs pixel gate | Medium | Explicit error/pixel gate |
| P2 specialization | Trace/shade shader | Unknown until current ACO stats; historical R5 ~1 % after split, potentially higher if spills remain | Low-medium | Zero if uniform flags match |
| Non-terrain culling (cards/impostors/grass/SDF/lighting/post/video/brush/debug) | Dense forest/grass/Maximum/4K | Large on dense scenes; brush/debug-empty and probe/cull-count items are cheap exact wins | Medium-high | Zero for conservative culling; probe/low-res items quality-gated |

**Combined conservative target for exact P0+P1 primary-culling work:** a
**10–30 % reduction in trace cost on trace-bound Main/Test-type views**, plus
direct shade/bandwidth savings (miss rejection, no record clear), i.e. roughly
**1.05–1.25× frame** on the default Minimal path, with larger wins on sparse
multi-root or water-heavy views; actual numbers must come from the fresh
matrix. When shadows/reflections are enabled, P1.3 and P1.9/P0 cleanups target
the secondary lobe cost separately; large water reductions still need a
quality-gated contribution bound or visual LOD. This is deliberately
conservative because historical T1 early-out alone delivered only 1.6 %/6.0 %
on Main/Test, and the major historical gains came from removing secondary lobes
(which changes image/quality gates) or from reducing step budgets (which risks
holes). The exact culling plan targets only work that provably cannot affect
the visible first hit.

### 8.3 Validation gates for every phase

- `make -j8 debug` clean; `make shaders` clean; normal validation + GPU-assisted
  validation (`VULKAN_GPU_ASSISTED=1`) + synchronization validation clean.
- Pixel-diff fixed-camera captures on Main default/cork, Test, Desert (plants),
  Lisbon/Madeira water views (with lobes enabled via a new headless flag if
  needed), snow-on/off and displacement/CSG scenes, and debug views 50/64/77
  (layer/hit LOD/shadow LOD), plus shadow/visibility debug views; exact phases
  require zero pixel change, record/compression/quality-gated phases gate on a
  documented max/mean threshold.
- For table-layout/derived-flag changes compare full vs incremental table hash
  (`VULKAN_RAYMARCH_VERIFY=1`, `VULKAN_OCTREE_PUBLISH_HASH=1`) and run
  `scripts/verify_octree_partial_publish.py` before claiming equivalence.
- Hash/table checks (`VULKAN_OCTREE_PUBLISH_HASH=1`) unchanged for pure shader
  changes; node/root counts unchanged.
- Benchmarks: `VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER=N` with
  `VULKAN_HIDE_UI=1`, static camera, at least 3 repeats; report mean/median/p95
  from the `[Bench]` line and A/B one change at a time; use existing
  `scripts/check_bench_log.py` for frame-count hygiene.
- Add counter-only build flag for `rmCount`; compare root tests, root marches,
  node visits, field evals, skip counts, shadow steps and water-lobe counts
  before/after each phase.

---

## Appendix A — Key Source Map

| Concern | Files |
|---|---|
| Frame orchestration/queues | `MyApp.hpp`, `MyApp.cpp`, `vulkan/core/VulkanApp.cpp`, `vulkan/renderer/SceneQueues.hpp` |
| Octree raymarcher | `vulkan/renderer/octree/OctreeRaymarchRenderer.{hpp,cpp}`, `shaders/renderer/octree/OctreeRaymarch{Trace,Shade,}.frag`, `shaders/includes/octree/*.glsl` |
| Table build/data | `scenes/LocalScene.cpp`, `utils/OctreeRaymarch{Table,Node,Root}.hpp/.cpp`, `shaders/computation/octree/OctreeDerive.comp` |
| Shared shading/lighting | `shaders/includes/octree/RaymarchShadeBody.glsl`, `shaders/includes/solid/SolidSurface.glsl`, `vulkan/ubo/UniformObject.hpp` |
| Sky/clouds/atmosphere | `vulkan/renderer/sky/SkyRenderer.cpp`, `shaders/renderer/sky/*`, `shaders/includes/weather/{Clouds,Atmosphere,SkyView,CelestialSphere,Stars,Aurora}.glsl`, `shaders/includes/weather/WindField.glsl` |
| Post effects | `vulkan/renderer/post/PostProcessRenderer.cpp`, `shaders/renderer/post/PostProcessRenderer.frag`, `shaders/includes/weather/{AtmosphericSdf,Dust,Snow}.glsl` |
| Geometry/effects | `vulkan/renderer/{foliage,tree,vegetation,indirect,water,sdf,brush,video,wind,debug,sceneview}/*`, matching shaders |
| Measured evidence | `docs/performance.tex`, `docs/performance.md`, `docs/renderdoc/*`, `docs/raymarch_pipeline.tex`, `docs/raymarch-octree.tex`, `docs/renderdoc/data/iteration4/*` |
| Current defaults | `types/Settings.hpp`, `utils/GraphicsSettingsCommand.hpp`, `weather/*Settings.hpp` |

## Appendix B — Reproducible Measurement Commands

Historical iteration-4 baseline (debug build, from repo root and `bin/`):

```sh
make -j8 debug
cd bin
VULKAN_GENERATE_SCENE=main VULKAN_HIDE_UI=1 VULKAN_REMOTE=off \
  VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
  VULKAN_BENCH_EXIT_AFTER=128 ./app --local
```

Fresh current-tree Test spot check used in this report:

```sh
cd bin
VULKAN_GENERATE_SCENE=test VULKAN_HIDE_UI=1 VULKAN_CAMERA_PATH=static \
  VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER=16 ./app
# A/B variants:
#   VULKAN_NO_SHADOWS=1
#   VULKAN_PRIMARY_STEPS=512
#   VULKAN_OCTREE_SINGLE_PASS=1   (cold compile was 426 s; avoid for routine A/B)
```

Useful existing controls: `VULKAN_PRIMARY_STEPS` (64..1024),
`VULKAN_WATER_DISTANCE_CAPS=1` (opt-in quality trade-off),
`VULKAN_SHADOWS=1` (headless shadow enable; reflections/refractions need a
preset/headless switch), `VULKAN_NO_TREES=1`, `VULKAN_NO_PLANTS=1`,
`VULKAN_NO_FOLIAGE=1`, `VULKAN_GRASS=1`, `VULKAN_CLOUDS=1`,
`VULKAN_DUST=0|1`, `VULKAN_AURORA=0|1`, `VULKAN_OCTREE_PUBLISH_HASH=1`,
`scripts/check_bench_log.py`, `scripts/pipeline_cache_snapshot.sh`.
