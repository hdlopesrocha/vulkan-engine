# `src/render/passes/octree/`

Octree SDF raymarch terrain path and the only solid/water terrain renderer. `OctreeRaymarchRenderer` owns the set-2 node-table descriptors, the revision-shared node/root buffers and the fullscreen raymarch pipelines. The CPU builds an `OctreeRaymarchTable`; `upload()` publishes it into immutable device-local node/root buffers for a frame slot only when its revision differs, gathering only changed node ranges from a persistent host mirror and device-copying the rest, and the fragment pass marches every terrain layer, keeping the nearest solid or water hit. Set-2 binding 2 also carries the packed compressed SDF scene table (`SdfCompressionTable`), uploaded separately by `uploadCompressed()`.

The shaded surface consumes the active scene's light collection from the shared
`UniformObject`: every enabled directional and point light is accumulated in
`shadeSolidSurface()` (`shaders/includes/solid/SolidSurface.glsl`) with the
material diffuse/specular response. Directional lights use the SDF sun shadow;
point lights use the finite-length `solidShadowTraceRange()` and their
position/distance attenuation, so a light moved near or into geometry behaves
correctly. There is no global sun fallback.

Normal frames always use the split trace/shade pair. The 13 march-telemetry
debug views selected by `needsMarchTelemetry()` use a specialized,
telemetry-only `OctreeRaymarchTelemetry.frag` pipeline built lazily on first
use; it runs the primary march and emits only those views (no full solid
or water shading). There is no monolithic full-shading single-pass fallback:
`OctreeRaymarch.frag` is dormant, excluded from `make shaders`, and never
loaded. If the split pair is unavailable, normal frames log once and skip
terrain instead of compiling or drawing a fallback shader or a telemetry
image.

**API reference:** [API.md](API.md)

## Dynamic SDF scene layer

Set-2 binding 6 carries the persistent sparse surface-water SSBO (fragment stage; dummy zeroed buffer bound until `setSurfaceWaterBuffers(main)` is called; shader reads are gated by `SkyUniform.surfaceWaterLayout.w`). Binding 7 carries the combined character SDF word buffer (`RaymarchCharacterWords`, `layout(std430,set=2,binding=7) readonly buffer { vec4 rmCharWords[]; }`, capacity `kCharacterSdfMaxWords = 262144` vec4 = 4 MiB per slot, host-visible coherent and uploaded alongside the dynamic bodies when `setDynamicSdfCharacterWordsOverride()` is set). The buffer ends with the compact 286-word (4,576 B) v3 `CharacterSkinGpuSidecar` block: legacy-compatible 212-word prefix (8 header + 36x4 region parameter vec4 + 20x3 nail-frame vec4 at offset 152, carrying global/regional procedural controls, compact inspection mode id 0..11 in header word 3.w and nail roughness/lunula in header words 6–7) plus 2 global pigmentation words at word 212 and 36x2 regional effective chromophore words at word 214; the `kCharacterField` body's `cutMax.z` stores its starting word offset and shader reads accept legacy versions 1.5..3.5 (prefix only) or v3. Dynamic character trace material codes are packed as `style | 0x100000 | (region << 8) | (surfaceSubId << 14)` so solid shading retrieves the true winning anatomical region and 0..19 nail digit frame (from primitive word 4 `.w`) without an extra SDF re-evaluation; all nail plates share one GPU domain and cuticles another, keeping the flat domain loop small.

Set-2 binding 3/4/5 carry a separate dynamic SDF scene layer built from `DynamicSdfRecord.hpp`: binding 3 is an array of `DynamicSdfBodyGpu` (192 B = 12 `vec4`/`uvec4` records: recomputed analytic body transform, world AABB, shape/radius, brick-wall parameters, fragment home centre/carve radius, cylindrical carve centre, cut box, seed/plane range/type), binding 4 is a flat `vec4` half-space plane array (capacity 8192) and binding 5 is a 16 B `DynamicSdfParamsGpu` count record (capacity 2048 bodies). Body types include sphere/box/brick wall/brick fragment/chip/dust plus the cinematic rounded boxes `kBrickBlock = 6` and `kMortarBlock = 7` (`shape.x` bevel radius, `shape.yzw` half extents), character organic primitives `kCapsule = 8` (tapered capsule/round cone: `shape.x` radius at local -Y, `shape.y` radius at +Y, `shape.z` half-length), `kEllipsoid = 9` (`shape.xyz` conservative semi-axis radii; legacy/human character records use `meta.y` region and `meta.z` CharacterMaterialStyle; wildlife records use the backwards-compatible palette encoding: `home.xyz` = resolved RGB albedo, `home.w = 1.0` marker, `meta.y` = WildlifePaletteSlot 0/1/2, `meta.z` = neutral wildlife style `kWildlifePaletteStyle=63` (unmatched by human shading branches, so human skin/shirt/hair styling leaves the resolved palette albedo with neutral matte defaults), detected by `DynamicSdfBodyGpu::hasWildlifePalette()` and shader `home.w` checks without changing record size or interpreting fields of any other type), `kMortarLattice = 10` (individual-brick masonry recessed mortar backing/carve record: `shape.x` bevel, `shape.yzw` half extents; `meta.y`/`meta.z` select carve spheres from the shared plane buffer; no Voronoi data), and the multilayer anatomy `kRoundedBox = 11` (`shape.x` bevel radius, `shape.yzw` half extents; `meta.y` granular region, `meta.z` CharacterMaterialStyle 0..34 covering legacy skin/shirt/pants/shoes/hair/eye plus bone/muscle/tendon/fascia/fat/visceral fat/teeth/gums/nail/cartilage/eye sclera/iris/pupil/epidermis/dermis/mucosa/tongue/ligament/eyelash/lip vermilion/brain/dental enamel/dentin/pulp/cementum/periodontal ligament/alveolar bone/nucleus pulposus), and `kCharacterField = 12` (the single 192 B combined-field record: `shape = (primitiveCount, sweptSegmentCount, primitiveNodeCount, groupCount)`, `cutMin = (primitiveOffset, sweepOffset, primitiveNodeOffset, groupOffset)`, `cutMax = (groupNodeOffset, groupRoot, skinSidecarWordOffset, groupNodeCount)`, `meta.w = 12`; `wall0/wall1/home/carveCenter` hold benign far-away brick-wall parameters so the frozen water-only legacy dynamic module safely misses character bodies). Three host-visible coherent body/plane/params buffer sets plus one character-word buffer per slot are created in `init()`, bound to every set-2 descriptor (bindings 3/4/5/7) and default to zero counts. `setDynamicSdfSimulation(const SdfWallDestructionSimulation*)` + `uploadDynamicSdf(frameIndex)` copy the current simulation snapshot (intact/cut wall, dense projectile sphere, Voronoi fragments, fine dust/chip visual spheres; the simulation floor is skipped because the static octree renders the brick floor) into the current slot after its fence wait; an inactive/disabled simulation uploads zero counts. `setDynamicSdfMasonrySimulation(const SdfMasonryWallSimulation*)` + `uploadDynamicSdf()` upload the individual-brick masonry film: one recessed `kMortarLattice` record with per-detached-brick carve spheres, one compact `kBrickBlock` record per brick (shared geometry, per-brick seed/row/col/detached flag), the projectile sphere and fine dust/chip records. Precedence is override body list > masonry simulation > Voronoi simulation. `setDynamicSdfBodiesOverride(const std::vector<DynamicSdfBodyGpu>*)` supplies a direct authored body list (used by the brick-text cinematic through `BrickTextRuntime` and by the Human Character Studio through `HumanCharacterStudioController`); while non-null it takes precedence over both simulations (an empty list uploads zero counts). `recordTraversalPass()` publishes the host writes with a `HOST_WRITE -> FRAGMENT_SHADER STORAGE_READ` memory barrier before the traversal scope. The renderer never uploads triangle meshes or convex hulls. `SdfWallDestructionSimulation` is queried directly by the renderer only to build these compact records; brick/mortar block records carry conservative world AABBs computed by the runtime.

The trace shader runs the static octree march and then `rmDynamicIntersect()` over the dynamic body list (for `kCharacterField = 12` it reads the binding-7 word buffer and evaluates the grouped combined field with nearest-first primitive BVH and conservative sphere/box pruning, returning the winning `CharacterMaterialStyle` plus region in packed `hitResult.material`), keeps the nearest hit and records dynamic hits with `meta.z = 3.0` (HIT | DYNAMIC) and the body index in `normalNode.w`. The solid shading pass branches on `meta.z >= 2.5` to `rmShadeDynamicHit()`, and the water pass explicitly ignores dynamic hits even when table root 0 is a water root. Dynamic bodies participate in directional/point lighting, SDF shadows (`rmDynamicOccluded()` added to `solidShadowTraceRange()`), one-bounce diffuse GI, water reflection/refraction secondary lobes and the metallic sphere's dynamic-SDF reflection ray; the combined character field defines character precision/shadow budgets and is skipped by GI bounce rays (`maxSteps <= 48`, no debris) to bound full-screen close-up GPU cost, while static octree GI and character primary/solid-shadow rays remain active. Brick/mortar blocks (`kBrickBlock`/`kMortarBlock`), the masonry `kMortarLattice` backing and Voronoi wall/fragments are opaque non-debris geometry: dynamic shading adds per-brick fired-clay variation/pore grain, damp lime-mortar grain, analytic edge/corner/pore cavity AO, floor-contact darkening, warm floor bounce, roughness-driven Fresnel specular, subtle exposed-fracture/edge wear highlights, grazing rim response and Henyey-Greenstein forward scattering for illuminated dust puffs; all participate in ray-marched SDF shadows, GI albedo and water reflection lobes. The wall scenes clear branding overlay layers and author key/fill/rim/bounce/impact lights, low-density volumetric ground dust and opt-in ACES filmic tone mapping. The dedicated wall-destruction scene keeps the flat octree variant: its procedural brush 57 floor still samples the generated procedural texture cache layer through the BrushMap MSB remap, while avoiding the large live-procedural shader variant that mixes with the dynamic-SDF module. The brick-text cinematic shares the same flat trace/shade path with the dynamic `"v0.5.0"` sign bodies.

## Auxiliary shadow-library consumers

`octreeDescriptorSetLayout()`, `octreeDescriptorSet(frameIndex)` and
`buildAuxiliaryPushConstants(frameIndex, width, height, out)` expose the exact
published set-2 table descriptors and 72-byte push block (root count, table
version, node count, optimization flags, hidden-root mask, transport controls)
to auxiliary full-screen passes that include the shared SDF shadow library.
The volumetric sunlight pass uses them for shadow-aware air samples; the
auxiliary builder clears `visibilityFlags` so those passes never touch the
per-pixel ray-visibility map or statistics buffer.

## Compressed SDF GPU table

Set-2 layout has seven bindings: 0 = node table (fragment + derive compute),
1 = layer roots (fragment), 2 = packed compressed scene table (fragment storage
buffer, `SdfCompressedGpuTable::serializeWords()`), 3/4/5 = dynamic SDF
bodies/planes/counts, 6 = surface-water SSBO and 7 = combined character SDF words. Binding 2 is always bound
because the layout is shared with the uncompressed pipeline variants; when no
compressed table is active it points at a zeroed 64-byte (16-word) header
dummy, which fails the shader's magic/version/active checks safely.

`uploadCompressed(frameIndex, words, version)` publishes the flat compressed
word table for a frame slot; `compressedTableActive()` reports whether any
slot currently has a compressed revision bound. Revisions are immutable
`CompressedRevision` buffers shared across frame slots like the node table.
Publishing keeps a persistent host staging buffer and a host mirror: only
changed 64 KiB pages are copied from staging, unchanged pages are device-copied
from the previous compressed revision's `TRANSFER_SRC` buffer, then one
transfer submission barriers `TRANSFER_WRITE -> FRAGMENT_SHADER|COMPUTE_SHADER`
for the fragment storage reads. First publishes, size changes or a base with no
live revision take the full upload path. An empty word vector releases the
slot's compressed revision and rebinds the dummy; logs report
`compressed table revision <v>: <words> words (<KiB>), upload=partial|full` and
`compressed table cleared; using the original octree path`.

The compressed shader variants extend the variant set to four variants per
stage: 0 flat, 1 procedural, 2 compressed-flat, 3 compressed-procedural
(`OctreeRaymarch{Trace,Shade,WaterShade,Telemetry}Compressed*`). They are
compiled lazily and asynchronously through `PipelineManager::asyncCompiler()`
only while a compressed table is active, choosing compressed-flat or
compressed-procedural to match the requested procedural state; compressed
solid shading publishes independently from the water module, and the full
compressed water-only module is opt-in via `VULKAN_COMPRESSED_WATER=1` (default
uses the flat water module because the duplicated compressed evaluator is very
slow to cold compile on RADV; the compressed trace still drives water
geometry/normals); while a compressed job is pending or after a failure the
renderer falls back to the
original modules (and `proceduralPipelinesPending()` includes pending
compressed compiles). In compressed variants the shader overrides
field/normal evaluation during primary, shadow and indirect traversal using the
scene-root dispatch, native encoding evaluators, LOD selection and conservative
structural clamping; the original node table remains the acceleration,
material and exact-fallback source. Debug view metadata in the table header
(flags bits 8..15) selects the compressed diagnostic views 2..12 through
`scShadeCompressionDebug`; view 0 keeps the exact original-node field.

## Ray visibility map and opacity accumulation

`OctreeRaymarchRenderer` owns the per-frame ray visibility map (8 B/px:
`uvec2` depth/opacity/state/class mask storage buffer) and a shared opt-in
statistics buffer in set 3 (bindings 3/4; bindings 0–2 are the hit-record
samplers). The traversal pass initialises the map and performs the mandatory
pre-march visibility test; the shading pass accumulates front-to-back opacity
across transparent solid layers and continues the primary ray behind them via
`rmTraversePrimaryFrom`, stopping at `PushConstants::opacityThreshold`
(default 0.995) or an opaque sample. Water secondary lobes apply the same
layered accumulation to their solid hits. Every ray-generation path (primary,
primary continuation, water reflection/refraction, directional/point shadows,
water surface shadow, diffuse GI) calls `rvmTestRay()` inside its march
function so a rejected ray executes zero marching steps. Secondary ray classes
have independent resolved bits and never reuse camera depth; rejection uses
only the class state or a call-site contribution weight at or below
`PushConstants::visibilityWeightEpsilon` (default 1/4096). The trace-to-shade
barrier publishes the visibility storage writes in the same pipeline barrier
that transitions the hit record; no extra pass or global synchronization is
added.

**Descriptor binding audit.** Trace, telemetry, water-shade and virtual-trace
shaders declare no live set-1 variables, so their pipeline layouts keep slot 1
occupied by the shared empty descriptor layout (`app->createDescriptorSetLayout(
nullptr, 0, ...)`) and their draws bind set 0 separately plus the set 2/3 tail
at `firstSet=2, setCount=2` instead of binding the brush-params set. Solid
shading still binds the brush layout at set 1. `deriveLayout_` uses the same
empty layout at slots 0/1 and binds only set 2. The virtual-debug passthrough
binds only set 3 (`hitRecordSets_[fi]` at `firstSet=3, setCount=1`). The
graphics pipelines share one `recordFullscreenDraw()` split-range binder so
`cmdState` and raw `vkCmdBindDescriptorSets` paths stay identical.

**Cold-compile memory fix (solid/water pipeline split).** The monolithic
shading fragment was responsible for unbounded RADV compiler memory during a
cold shader-cache compile (it inlined `rmMarchRoot`, the full solid shading
body and the water lobes together). Shading is now split into two specialised
fullscreen pipelines sharing the same layout and push constants:
`OctreeRaymarchShade.frag` compiles solid-only (primary solid shading + shadow
march + GI + compact transparent continuation, no `rmMarchRoot`) and
`OctreeRaymarchWaterShade.frag` compiles water-only (water composition,
visibility-tested compact solid-root trace, compact secondary-hit solid
shading). Both are recorded in the same solid colour scope and write disjoint
pixels via early discards. The cold compile of both modules completes in
bounded memory (measured peak host RSS ≈4.9 GiB while compiling the water
module; the previous monolithic module grew past 10 GiB and could exhaust RAM
and swap), and the pipeline cache holds both modules. The T10 pipeline
fingerprint now covers six modules (adding
`OctreeRaymarchWaterShade.frag.spv`).

Run-time controls (all read in `init()`, logged once): `VULKAN_VISIBILITY=0`
(or `VULKAN_VISIBILITY_MAP=0`) restores the original nearest-hit
single-layer renderer for A/B; `VULKAN_OPACITY_THRESHOLD=<0..1>` sets the
accumulated opacity termination threshold; `VULKAN_VISIBILITY_LAYERS=<1..16>`
bounds the transparent continuation loop; `VULKAN_VISIBILITY_EPSILON=<0..0.1>`
sets the contribution-weight rejection epsilon; `VULKAN_VISIBILITY_STATS=1`
enables per-class GPU counters (generated/rejected/entered/terminated/steps
plus global test/opacity/reject and active unified-transport counters at
words 68–72) and opt-in traversal attribution counters at words 80–100
(`rootTests`, `rootMarches`, `earlyRoots`, `nodeVisits`, leaf/non-leaf
iterations, `fieldEvals`, `carryHits`, `discardSkips`, `childSkips`,
`lodStops`, `bisectEvals`, `waterSecondary`, ring counters,
`materialClassify`, `gradientEvals`, `maxIters`, `rays`, `hits`) in the
128-word stats buffer, printed at shutdown. Traversal counters are written
only by the telemetry module (`OCTREE_TRAVERSAL_STATS`) in production (and by
the opt-in Task M7 `OctreeRaymarchTraceStatsFlat.frag.spv` artifact for the
counter instrumentation arm); production trace/shade paths compile the calls to
no-ops. Visibility and stats buffer sizes are logged with the hit-record target
line on init/resize.

## Exact traversal and shading optimization controls (19 December 2026)

`init()` reads `VULKAN_RAYMARCH_OPT` into `exactOptFlags_` (default
`kFlagsExactOptimizations = 483`: root-interval reuse, fast child exit,
exact shadow traversal, primary sky-clear gated per draw, separated child
displacement/snow bounds and primary-only frustum mask; `0`, `off`, `reference`
or `none` restores the reference path for in-binary A/B; `all`/`on` selects
483; numeric masks are accepted with `kFlagsWaterDistanceCaps` stripped).
Three experimental bits are opt-in only and excluded from the exact default
and `all`: bit 8 coarse-LOD child skip (measured Main mean image difference
0.040 vs the 0.0008 same-binary floor), bit 16 budget-refund batched descent
(displacement+snow mean 0.245 vs the 0.054 floor, fills grazing holes) and bit
512 shading ancestor-stack rebuild (Main mean 0.0133 vs 0.0008 floor). Pass a
numeric mask containing those bits to experiment with them. `VULKAN_SHADE_DEPTH_REJECT` defaults on; a leading
`0` builds the legacy depth-disabled shading pipelines. The effective flags and depth-rejection
mode are logged once. `MyApp::preRenderPass()` calls `setPrimaryView()` each
frame with the active view-projection, camera, displacement/tessellation and
snow bounds; `recordTraversalPass()` and `drawTelemetry()` evaluate
`computePrimaryVisibility()` against the exact `SharedRevision` the frame
slot binds, producing a conservative 32-bit primary-only `primaryRootMask`
and an O(1) `skyClear` flag. Secondary rays (shadow, reflection, refraction,
GI) keep using `hiddenRootMask` only; shading draws always push all-ones and
no sky-clear flag.

Shading pipelines use `depthTestEnable=true`, `depthWriteEnable=false`,
`depthCompareOp=VK_COMPARE_OP_GREATER`; `recordFullscreenDraw()` accepts a
pinned-viewport option and the solid/water shade draws set viewport depth
range `[1,1]`, so the shader's fixed fragment depth 1.0 passes every stored hit
and rejects the cleared miss sentinel 1.0. Accepted hit depth writes are
clamped by `rmHitDepth()` to `RM_MAX_HIT_DEPTH` (= `0x3F7FFFFF`, one ULP
below 1.0) so far-plane/far-water hits are still accepted; the post-process
composite normalises `sceneDepth > 0.9999999` back to 1.0 before its
far/sky branches. Each pinned shade draw restores the viewport depth range to
`[0,1]` afterwards, so the later raster passes in the solid command buffer
(tree impostors, leaf cards, droplets and debug overlays) keep normal depth
tests. Hit-record attachments remain cleared because derivative
helper invocations can read neighbouring miss texels; switching to
`DONT_CARE` was investigated and deferred. The trace shader defines
`OCTREE_NO_HIT_STACK` and `OCTREE_TRACE_ONLY`, trace/virtual-trace/telemetry
omit the unused ancestor-stack copy, and only telemetry compiles
`OCTREE_TRAVERSAL_STATS`. `MyApp` uses `drawSolidShading()` /
`drawWaterShading()` so profiler slots 4/5 and 6/7 report separate
`shade_solid` / `shade_water` means in `[Bench]`. See
[`../../../docs/reports/rendering_optimization_2026-12-19.tex`](../../../docs/reports/rendering_optimization_2026-12-19.tex)
for the A/B measurements and rejected alternatives.

## Unified ray transport controls

The 72 B `PushConstants` block appends `transportFlags` (bit 0 unified
traversal/B, bit 1 adaptive medium/C, bit 2 interval merging/D, bit 3
contribution-aware rejection/termination/E; settings default 12 = D|E, mode 0
is the exact reference A), `transportMediumSteps` (clamped 2..16, default 8)
and `transportContributionEpsilon` (clamped 0..0.05, default 0.01) plus `primaryRootMask` at offset 68 (formerly the reserved word; all-ones for shading/secondary draws). `MyApp::preRenderPass()` calls `setRayTransport()` every frame from the
clamped `Settings` fields (Raymarch widget or
`VULKAN_RAY_TRANSPORT=a|b|c|d|e|f|0..15`, `VULKAN_RAY_TRANSPORT_MEDIUM_STEPS`,
`VULKAN_RAY_TRANSPORT_EPSILON`), mirrors the same values into
`UniformObject::rayTransport`/`rayTransportParams` for the post composite, and
the renderer logs effective `unified ray transport flags=... mediumSteps=...
contributionEpsilon=...` on init/change. The flags are runtime-selected; no
extra shader variant is built. Optional debug views 134–137 expose
layers/transmittance, contribution/rejection, adaptive-medium usage and
traversal flags. Loading `Lisbon`/`Madeira` for benchmark matrices can skip the
CPU-only OSM inland-water stamping with `VULKAN_NO_INLAND_WATER=1` (default
scene unchanged).

## Experimental Shared Virtual SDF Octree controls

`OctreeRaymarchRenderer` owns the opt-in SVSO configuration and resources
(`setVirtualSdfConfig()` called each frame by `MyApp::preRenderPass()`):
local hierarchy enable, shared-cache enable (requires local), max depth 1..6,
per-ray node budget 1..1024, minimum cell size, sampling strategy bits
(0 centre, 1 centre+corners, 2 adaptive; bit 2 parent interval reuse), detailed
statistics, and the 64-bit material/Lab/transform revision maintained by
`MyApp` from `ProceduralMaterialGenerator::sceneParamsRevision()` and
`ProceduralTextureLabGpu::lastUploadedRevision()`. The separately compiled
`OctreeRaymarchVirtualTrace.frag` pipeline is queued asynchronously on request
(High priority) and selected only when ready and applicable; it supersedes the
normal procedural trace compile while requested/ready (same hit-record
contract, avoiding a duplicate large cold compile), and falls back to
requesting the normal procedural trace if the SVSO compile fails. Virtual debug
views 138..147 wait for it instead of falling back to the normal trace.
`proceduralPipelinesPending()` waits for the pending virtual trace when it
supersedes the normal procedural trace (and falls back to the normal trace
pending gate only if the virtual compile fails), so headless benchmarks wait
for the requested variant instead of a job that was intentionally skipped.

The SVSO pipeline has an isolated set-3 layout/descriptor sets with only the
four bindings its shader declares: 3 visibility buffer, 4 visibility statistics,
5 per-frame-slot device-local direct-mapped cache (default 16,384 entries ×
40 B × 3 slots = 1,920 KiB, configurable with
`VULKAN_PROCEDURAL_VIRTUAL_CACHE_ENTRIES` clamp 1024..262144) and 6
host-visible 32-word statistics buffer (normal set 3 keeps bindings 0–4 and its
original layout). Before
each SVSO traversal draw the renderer records `vkCmdFillBuffer(cache, 0)`
followed by a `TRANSFER_WRITE -> FRAGMENT_SHADER` barrier
(`SHADER_STORAGE_READ|WRITE`); the frame-slot fence wait guarantees the previous
use finished. The shader publishes entries with CAS/state 0→1→2 plus
`memoryBarrierBuffer()`, never overwrites a ready entry, and treats collisions
as local misses. Its `virtualPipelineLayout_` pushes the appended 104 B
`PushConstants` fields; normal layouts continue to push the original 72 B, so
normal octree pipeline cache entries stay valid. Diagnostic views 138–147 use
a tiny `OctreeRaymarchVirtualDebug.frag` passthrough pipeline that binds only
set 3 (`hitRecordSets_[fi]`, reading `hitRecordPosT` and `hitRecordMeta`)
instead of modifying the normal solid/water shade modules. With `VULKAN_PROCEDURAL_VIRTUAL_STATS=1` (widget "Detailed performance
statistics") `cleanup()` prints `[SVSO] stats: ...` covering total/exact/virtual
SDF evaluations, procedural geometry evaluations, node visits/subdivisions,
pruned outside/inside cells, cache hits/misses/collisions/writes, fallback and
bounds-unavailable counts, average/max depth, estimated field evaluations saved
and rays with visits. Defaults stay off; see
[`../../../docs/specs/virtual_sdf_octree.md`](../../../docs/specs/virtual_sdf_octree.md)
for math, cache invalidation, synchronization, benchmark matrix and measured
results. The exact shadow-march `(node,t)` carry-forward sample reuse is
unconditional (not gated on SVSO) and bit-identical.

## Task M7 opt-in tile-local primary-ordering prototype (default off)

`VULKAN_TILE_LOCAL_PRIMARY=1` enables a bounded, default-off primary traversal
path for the Task M7 GPU evaluation. `TileLocalPrimaryOrder` defines the fixed
16x16 pixel tile contract: tiles are visited in ascending transient 2D Morton
key order over a 128x128 padded tile field (x in even key bits, y in odd key
bits, 16384 padded instances, 98304 six-vertex tile quads, max extent
2048x2048), with deterministic row-major pixels inside each tile and exact
once-per-pixel coverage. The GPU vertex stage (`TileLocalTrace.vert`) emits one
screen-aligned quad per padded instance; out-of-grid instances are degenerate.
The production flat `OctreeRaymarchTrace.frag` fragment module, descriptor sets,
72 B push payload, hit-record/depth outputs and production shading pass are
reused unchanged; an isolated opt-in pipeline layout makes the 72 B push block
visible to vertex+fragment stages. The default production fullscreen pipeline,
layout, cache identity and behavior are untouched when the switch is off/0.
Any unsupported extent, non-flat/virtual trace, missing shader/pipeline or
failed opt-in layout logs one fallback and records the unchanged production
`Fullscreen.vert` trace. `VULKAN_TILE_LOCAL_PRIMARY_STATS=1` additionally uses
`OctreeRaymarchTraceStatsFlat.frag.spv` (same flat trace source with
`OCTREE_TRAVERSAL_STATS=1`) for both baseline and tile-local instrumentation
arms; normal trace/shade modules stay counter-free. `MyApp`'s
`VULKAN_TILE_LOCAL_PRIMARY_BENCH=1` emits a `[M7 Bench]` shutdown line with
mean/median/p95/min/max/stddev/IQR for traversal, total GPU and split shading
samples. Canonical Morton, Phase 6B, secondary rays and all production defaults
are unchanged. The bounded GPU evaluation and explicit Option B no-go decision
are in [`docs/morton_coherent_ray_batching_gpu_tile_local_prototype.tex`](../../../docs/morton_coherent_ray_batching_gpu_tile_local_prototype.tex)
(evidence under `logs/morton-coherent-ray-batching/m7-gpu-tile-local-prototype/`).

## Contents

| File | Purpose |
|---|---|
| `OctreeRaymarchRenderer.hpp`, `.cpp` | Table upload and revision tracking (node table plus revision-shared compressed scene table), set-2 layout/descriptors (binding 2 compressed table + zeroed dummy), traversal/shading split, compressed shader variant requests, telemetry-only debug pass, derive compute dispatch, the raymarch draws and experimental SVSO controls/cache/statistics resources. |
| `TileLocalPrimaryOrder.hpp`, `.cpp` | Task M7 CPU-side tile-local ordering contract/test mirror: fixed 16x16 tiles, 7-bit 128x128 padded Morton field, transient 2D tile Morton key/instance decode, deterministic pixel visit order, dimension eligibility/fallback and scheduled work-count helpers. Never changes canonical Morton or default rendering. |

## Notes

- **No cell vertex in the march.** The direct hit (`ro + rd * t`) and the
  trilinear field gradient are the shaded position and normal. The former
  32 B/node `RaymarchPayloads` stream and set-2 binding 2 are gone;
  `OctreeDerive.comp` now only caches the cell-centre material and inverse
  Lipschitz bound in the 96 B record. The raster mesher places vertices with
  the Surface-Nets mass point, and the offline CPU export uses the same mass
  point; the vertex normal is the trilinear gradient. Measured on the Main
  static benchmark (1280x720, 180 frames, 2,605,963-node table): octree pass
  median 172.3 ms before vs 162.6 ms after (two runs each) and total median
  185.9 ms vs 175.6 ms; the removed payload is 79.5 MiB for that revision. No
  validation errors.
- The primary camera-march budget is a push constant (`PushConstants::primarySteps`), read once from `VULKAN_PRIMARY_STEPS` in `init()` and clamped to `[kPrimaryStepsMin, kPrimaryStepsMax]` = `[64, 16384]`. The default `kPrimaryStepsDefault = 16384` equals the trace module's `RM_PRIMARY_MAX_STEPS` (raised from 1024 so dense Earth 32 m maximum-tier patches do not exhaust primary rays; the shading continuation keeps 1024); the displaced band keeps its 512 cap and the shadow budget is separate. This is the T1 step-budget A/B knob: it needs no shader edit, so the RADV pipeline cache stays warm.
- The record's `meta.w` carries the accepted primary march iteration count. Debug view 64 (`DebugMode::PrimaryMarchIterations`) runs this split pair; the 13 march-local displacement/normal/shadow/LOD views (`OriginalSdfSurface`, `DisplacementMagnitude`, `DisplacementBounds`, `DisplacedNormals`, `DisplacementIterations`, `DisplacementStep`, `DisplacementResidual`, `DisplacementShadow`, `PrimaryLod`, `ShadowLod`, `ShadowVisibility`, `ShadowDistance`, `ShadowLodMissing`) use the telemetry-only pipeline through `needsMarchTelemetry()`.
- The two passes use separate dynamic-rendering scopes because the hit-record layout transition needs a pipeline barrier, which is illegal inside a rendering instance.
- `init()` logs each raymarch pipeline compile *before* the `vkCreateGraphicsPipelines` call and the elapsed time afterwards, tagged `(flat)` or `(procedural)`. The flat trace and solid-shade pipelines are created in `init()`; the flat water-shading module is compiled lazily on the first frame whose published table contains a water-kind root (it keeps the compact pre-combined-field module; Task 02 adds only the wildlife palette marker branch, measured at +180 B SPIR-V; flat solid shading stays +20 B over baseline). The procedural trace and solid shading pipelines are **queued asynchronously at High priority through `PipelineManager::asyncCompiler()` on first request** instead of compiling on the frame/recording thread: each job publishes its finished handle into a shared mailbox and `resolveShaderVariants()` adopts it on a later frame. Frames keep binding the flat variant until then. The flat water pipeline is created on demand when a water root exists; the full procedural water-only pipeline duplicates the procedural evaluator into the water path and its cold RADV compile ballooned past the host memory budget (see below), so it is **opt-in via `VULKAN_PROCEDURAL_WATER=1`** (a separate High-priority async job whose handle is adopted when ready); by default the water pass stays on the flat module, which still samples the baked procedural texture arrays while solid shading uses the live procedural variant. This keeps a cold RADV procedural compile (minutes on the reference 680M for the ~1 MiB shaders) from blocking the UI or `asyncSolidFuture.get()`; the renderer is never a dangling pointer for a job that finishes after `cleanup()` (cancelled mailbox handles are released). The small telemetry pipeline uses the same low-priority asynchronous path on first use of one of the march-telemetry views, with the pass skipped until ready.
- **Shader variant selection** — `MyApp::preRenderPass()` passes the published raymarch table's raw referenced brush indices (`OctreeRaymarchTable::activeBrushIndices`, collected while building the table from stored nodes) to the generator, which expands procedural brushes and explicit Texture Mixer entries with per-entry MSB into the active procedural material set. It then asks `OctreeRaymarchRenderer::setProceduralShaderRequired()` for the trace (procedural CSG geometry when displacement is enabled + active relief) and shade (live procedural 3D shading when an active procedural brush/profile is enabled) variants. The renderer logs `shader variant trace=<flat|procedural> shade=<flat|procedural> selected` once per change. Loaded-only scenes stay `trace=flat shade=flat` and never request a procedural module; a procedural request logs `procedural ... pipeline queued (asynchronous compile, High priority)` (trace and solid shading independently; water shading only when `VULKAN_PROCEDURAL_WATER=1`) and selects the procedural variant once the corresponding job's handle is published; procedural Minimal flat uses `trace=flat shade=procedural`. `proceduralPipelinesPending()` reports unresolved requested variants so headless `VULKAN_BENCH_EXIT_AFTER` captures and benchmark sampling wait for the requested variant (including opt-in water shading) instead of exiting on flat fallback frames.
- **Compact live-stadium module for RADV Mesa 25.2.8** — the full procedural solid-shade module (`OctreeRaymarchShade.frag`, 1,854,024 B) reproducibly SIGSEGVs inside `libvulkan_radeon.so` during RADV Mesa 25.2.8 ACO cold compilation on the reference Rembrandt host, while the same SPIR-V creates a pipeline on llvmpipe. `ProceduralShadeMode.{hpp,cpp}` selects `ProceduralShadeMode::StadiumCompact` only when the active scene is Football Stadium and the queried driver is `radv` with `Mesa 25.2.8` in `driverInfo`; every other driver/scene keeps the full module. The compact variant is the same source compiled by the Makefile target `OctreeRaymarchShadeStadium.frag.spv` with `OCTREE_NO_LEGACY_PROCEDURAL=1 -DOCTREE_STADIUM_COMPACT_SHADE=1`: it compiles out the unused dynamic-SDF evaluator, Surface Effects/Graph runtime and generic Graph interpreter, and adds a live stadium overlay (`proc3ApplyStadiumLiveOverlay` in `MaterialMixSample.glsl`) over the generated procedural cache layer for dedicated bases 199..252 / profiles 113..166 (microgeometry, geometry-aware weathering, optical clamps and LED emission from the live profile table record). It is still a live procedural live-mode pipeline (never a flat/baked fallback): compile logs tag `(procedural, compact-stadium)`, adoption logs `procedural shading pipeline adopted (live mode=compact-stadium, module=..., handle=...)`, and selection logs `shade=procedural live_mode=compact-stadium`. The flat module remains bound only while the async compile is pending or if the live job genuinely fails; failure logs `fallback=flat` explicitly. The compact overlay also applies live-profile metallic from `surfaceA.z/surfaceA.w` for metal ids (the flat cache has no metallic channel), models translucent acrylic roof panels with profile-glaze-driven opacity/diffuse reduction and a Fresnel/sky-reflection floor (`proc3StadiumCompactAcrylicOptical`) while preserving tint/panel detail, and uses `Proc3StadiumCompact.glsl` strict half-Nyquist filtering (`proc3StadiumDetailFade`, full <=0.20 and zero at 0.50 cycles/pixel) for all micro/weathering/LED waves. Full procedural and flat SPIR-V stay byte-identical.
- **Compact flat Vehicle module for RADV and automotive materials** — Vehicle Lab selects `setVehicleCompactFlatShader(true)` per frame; on first Vehicle Lab shading the renderer compiles `OctreeRaymarchShadeFlatVehicle.frag.spv` (1,094,788 B; Makefile recipe `-DOCTREE_NO_PROCEDURAL_SDF=1 -DOCTREE_STADIUM_COMPACT_SHADE=1 -DOCTREE_AUTOMOTIVE_PBR=1`) with a `(flat, compact-vehicle)` compile log and activates it (`vehicle compact flat shading pipeline active`). It retains the flat near shading path (shadows, reflections, GI, transparency continuation) and the automotive PBR/clearcoat/glass branch while compiling out dynamic-SDF, Surface Effects/Graph runtime and debug-heavy stubs; on the reference RADV Mesa 25.2.8 host the cold compile succeeds in 62,152 ms where the 1,616,284 B appended-record flat module reproduced an ACO SIGSEGV. All non-Vehicle scenes keep the unchanged standard `OctreeRaymarchShadeFlat.frag.spv` (1,593,184 B, byte-identical to baseline), and the compact module is cleaned up in `cleanup()`. `OCTREE_STADIUM_COMPACT_SHADE` is the shared compile-out switch used by the compact Stadium procedural module, but the stadium live overlay in `MaterialMixSample.glsl` is gated on `OCTREE_AUTOMOTIVE_PBR`-off/procedural builds so the Vehicle module contains no stadium overlay.
- **Flat/procedural module split and trace-size guard** — flat modules (`OctreeRaymarch*Flat.frag.spv`) compile with `OCTREE_NO_PROCEDURAL_SDF` and exclude the legacy Proc3 evaluator/branches but keep the generic Graph runtime used by Surface Effects and Graph-driven materials; the procedural trace/telemetry base modules compile with the trace source's `OCTREE_PROCEDURAL_GEOMETRY_ONLY` (geometry-only SDF, no shading fBm). `scripts/bench_procedural_testshape.sh` and the GPU path of `scripts/test_procedural_materials.sh` fail if `OctreeRaymarchTraceFlat.frag.spv` exceeds 600,000 B or `OctreeRaymarchTrace.frag.spv` exceeds 740,000 B (or if flat is not smaller than procedural). The guard was raised from 340,000/600,000 B for the 19 December exact-traversal/telemetry pass and to 600,000/740,000 B for the Graph/Surface Effects field core in `RaymarchField.glsl`/`SurfaceEffectField.glsl`. Current sizes after the Graph/Surface Effects update are 554,388 B flat trace, 616,156 B procedural trace, 1,279,796 B flat/1,387,672 B procedural solid shade, 1,098,120 B flat/1,246,040 B procedural water shade, 640,776 B flat/702,576 B procedural telemetry, 649,716 B virtual trace and 1,628 B virtual debug. The full procedural solid module disables the compact geometry-aware indirect branch (`RaymarchCompactTrace.glsl`) and the water-only module skips Graph-backed appearance requests in `SurfaceEffectShading.glsl` to avoid a RADV/Rembrandt ACO segfault; the flat solid/water pipelines keep the Graph runtime and geometry field. Warm cache pipeline creation is 0–34 ms; cold RADV compiles remain expensive and are lazy/asynchronous.
- Shipped path is two passes: `OctreeRaymarchTrace.frag` marches and writes `gl_FragDepth` (via `rmHitDepth()`, strictly below the 1.0 miss sentinel) plus a per-pixel hit record; `OctreeRaymarchShade.frag` (solid) and `OctreeRaymarchWaterShade.frag` (water) read that record and run the shared shading body with pinned-depth `VK_COMPARE_OP_GREATER` miss rejection (depth write off; `VULKAN_SHADE_DEPTH_REJECT=0` restores the legacy depth-disabled pipelines). Both are built as flat (`OCTREE_NO_PROCEDURAL_SDF`) and procedural compile-time modules; loaded-only frames bind the flat trace/shade/water pair, procedural Minimal flat binds flat trace + procedural shading, and active procedural CSG binds procedural geometry trace + procedural shading. While a procedural job is still compiling, the pass uses the flat module(s). The water pipeline defaults to the flat water module with the baked procedural texture fallback; `VULKAN_PROCEDURAL_WATER=1` additionally queues the full procedural water-only module (`OctreeRaymarchWaterShade.frag`, ~1.2 MB SPIR-V) whose RADV cold compile ran for over 8 minutes and drove the 27 GiB reference machine into host-memory exhaustion/OOM, so it is never compiled unless requested. The 13 march-telemetry views instead use the `OctreeRaymarchTelemetry.frag` shader, which marches the primary ray, emits only those debug views, and is the module carrying production opt-in traversal attribution counters (the opt-in M7 stats flat trace artifact also compiles them for instrumentation); the dormant `OctreeRaymarch.frag` monolithic fallback is not compiled or loaded.
- **T10 shader iteration.** `init()` reports every OctreeRaymarch pipeline separately at default verbosity:
  `compiling split traversal pipeline...` → `traversal pipeline=<h> (compiled in <ms> ms)`,
  `compiling split shading pipeline...` → `shading pipeline=<h> (compiled in <ms> ms)`,
  `compiling split water shading pipeline...` → `water shading pipeline=<h> (compiled in <ms> ms)`,
  `compiling derive compute pipeline...` → `derive pipeline=<h> (compiled in <ms> ms)`, and
  telemetry is now queued asynchronously: `march-telemetry pipeline queued (low priority, <flat|procedural>); telemetry views skipped until ready` → later `march-telemetry pipeline=<h> (ready asynchronously)`; telemetry views render once the handle is published.
  It also prints one `pipeline variant <16 hex>` line: FNV-1a over the six SPIR-V modules those pipelines use (`Fullscreen.vert`, `OctreeRaymarchTelemetry`, `OctreeRaymarchTrace`, `OctreeRaymarchShade`, `OctreeRaymarchWaterShade`, `OctreeDerive`) with their byte sizes, so a compile time is attributable to a shader variant instead of to shell history.
  `scripts/pipeline_cache_snapshot.sh` now snapshots per variant: `variant` prints `rm-<12 hex>` over the same six modules, `save-variant [label]` snapshots the warm `bin/pipeline_cache.bin` under that id, and `restore-variant [label]` restores only a snapshot whose recorded variant matches the current `bin/shaders/` (otherwise it lists the candidates and refuses; plain `restore <name>` still forces any snapshot). The `list` output gains a `VARIANT (match|differs)` column. This is what makes an A/B cheap: the control's warm entries survive the edit in their own snapshot, and RADV keys its cache by shader code, so restoring a matching snapshot warms exactly the pipelines for those modules.
  **Pipeline management integration.** All raymarch graphics/compute pipelines now route through `PipelineManager` (canonical descriptions, shared content-addressed shader modules, shared layout registries and per-key deduplication) with device-specific persistent caching in `cache/pipelines/<device-identity>.bin` plus the legacy `pipeline_cache.bin` mirror used by the snapshot script; `PipelineCacheStore` records the cache identity/format/checksum and `scripts/bench_pipelines.sh` measures the octree cold/warm startup. `VK_EXT_graphics_pipeline_library` (`VULKAN_PIPELINE_LIBRARIES=1`) and `VK_KHR_pipeline_binary` (`VULKAN_PIPELINE_BINARIES=1`) are opt-in with automatic fallback; RADV was measured slower with GPL, and its pipeline-binary entry points do not resolve. A renderer-owned per-variant `VkPipelineCache` (separate from the shared cache) remains a possible future optimisation for shader-A/B isolation; it is not needed for correctness and would require passing an optional cache handle through the factory APIs.
- `upload()` must run after the frame-slot fence wait; the publish transfer and its barriers are submitted by `upload()`, and `recordDerive()` is recorded before `vkCmdBeginRendering`.
- **T7 budget gate.** Every published revision logs one line
  `budget revision=<v> roots=<r>/32 (<pct>%) nodes=<n>/<NODE_CAP> (<pct>%)`, plus
  `budget WARNING revision=<v> roots ...` / `... nodes ...` whenever that metric
  is at or above 80%. `SHADER_MAX_ROOTS = 32` mirrors `RM_MAX_ROOTS` in
  `shaders/includes/octree/RaymarchPrelude.glsl` (the shader's root-interval
  arrays are fixed at compile time), and `init()` prints both the limit and the
  requirement that the two match. T7 raised the pair from 16 to 32 after Lisbon
  published exactly 16/16 (100%, zero root headroom) with 42.7% node headroom;
  Lisbon's budget line now reads 16/32 (50%) and no longer warns. 32 is also the
  largest count the per-frame hidden-root gate can address
  (`PushConstants::hiddenRootMask` is one 32-bit word, asserted in the header),
  so a 33rd root needs a second visibility word before the publish gate can
  move. `init()` also checks `SHADER_MAX_ROOTS * 48 B = 1536 B` against the
  device's `maxStorageBufferRange`, logs it next to the `ROOT_CAP = 256`
  (12 KiB) ceiling, and refuses to start the raymarch path if it does not fit.
  A table with more than 32 roots, more than `NODE_CAP`, or more than the
  device's `maxNodes()` is **refused**: one `REFUSED revision=...` error line on
  stderr and the frame slot keeps the revision it already displays. The old
  silent `std::min()` truncation of roots and nodes is gone, so an over-budget
  scene is a logged failure instead of a missing tail. `init()` also logs the
  effective `NODE_CAP`/`maxNodes()` device-range cap once per run.
- **T8 partial publish.** The renderer keeps one persistent host-visible,
  `HOST_COHERENT`, persistently mapped staging arena (`UploadStaging`) that
  mirrors the last published revision's host bytes: node records at offset 0
  and root entries at `nodeBytes`. On the next revision it compares the new
  table against that mirror in 64 KiB node pages, writes only the changed pages
  (plus every root entry, ~48 B each) into the staging arena, and submits one
  transfer command buffer that
  1. device-copies the unchanged node ranges from the previous revision's node
     buffer (created with `TRANSFER_SRC` for exactly this),
  2. copies the changed node ranges and all roots from the staging arena,
  3. barriers the results `TRANSFER_WRITE -> SHADER_READ` for the fragment
     march and the derive compute pass.
  The publish log then reads
  `upload=partial <ms> ms (scan <ms> ms, submit <ms> ms, node gather <MB> MB in <n> range(s), root <KB> KB, copy <MB> MB from revision <v>)`.
  A `upload=full` line means the whole node table was gathered from the host;
  `upload=adopt` means node and root bytes were byte-identical, so the existing
  revision was re-keyed to the new version with no transfer. `upload=full-legacy`
  is the fallback when no host staging arena can be mapped (the old
  `createDeviceLocalBuffer()` path). A changed set that covers every 64 KiB page
  is reported and submitted as `upload=full` (there is nothing left to
  device-copy), so a `upload=partial` line always means at least one unchanged
  range moved by `vkCmdCopyBuffer`.
  The full host path is used for the first revision, a grown/reallocated
  staging arena, a base revision that is no longer displayed (its buffers were
  released), a base whose one-time `OctreeDerive.comp` dispatch has not yet been
  confirmed complete by the next fence-waited `upload()` for its frame slot, a
  changed set above 75% of the node bytes or 256 ranges, and any staging
  allocation failure. Records copied from the previous revision are re-derived
  by `OctreeDerive.comp`, so the rendered result is the same as a full upload;
  the adopted path skips the derive because its bytes did not change. A splice
  that changes the node count shifts every later record's `meta.y`, so the page
  diff marks the tail and the publish falls back to the full gather; per-record
  field uploads would need a shader/copy path the current revision format does
  not have.
  `VULKAN_OCTREE_PARTIAL_UPLOAD=0` keeps the staging arena but always takes the
  full gather, which is the pixel/A-B reference for the partial path. When a
  staging allocation, revision-buffer allocation or transfer fails, the error
  is logged once, the slot keeps its previous revision, and that table version
  is skipped until a new revision arrives (a per-frame retry would re-allocate
  the whole revision).
- **T8 second-revision verification.** The page-diff path only runs on a second
  revision, so it needs a scene edit. `VULKAN_OCTREE_PUBLISH_HASH=1` (read in
  `init()`, off by default) appends `hash=<16 hex>` — `octreeRaymarchTableHash()`
  of the exact uploaded bytes — to every publish/adopt line, computed after the
  publish timer so the diagnostic never hides in `upload=<ms>`. The headless
  check is `scripts/verify_octree_partial_publish.py`: against a running
  `make serve` it applies one bounded `brush.stroke` to one layer, waits for
  the next `revision ... shared:` line, records the publish path, byte counts,
  hash and a camera-fixed before/after PNG in
  `logs/octree_partial_publish/<mode>/`, and never starts or stops the engine.
  Run it once on the default path and once with
  `VULKAN_OCTREE_PARTIAL_UPLOAD=0 make serve`, then
  `scripts/verify_octree_partial_publish.py compare` checks that the second
  revision reports `upload=partial` in the default run, `upload=full` in the
  control run, and that both have the same node/root counts and table hash
  (frames are compared with `scripts/png_diff.py` within `--max-mean-diff`
  because sky/water/wind animation differs between two runs; the hash is the
  strict gate). An `upload=adopt` second publish means the edit did not change
  the table bytes and the page-diff was not exercised; a node-count-changing
  splice reports `upload=full` in both runs by design.

  ```bash
  # terminal 1 (default partial path)
  VULKAN_OCTREE_PUBLISH_HASH=1 make serve
  # terminal 2
  scripts/verify_octree_partial_publish.py run

  # close the app; control run with the full-upload path
  VULKAN_OCTREE_PUBLISH_HASH=1 VULKAN_OCTREE_PARTIAL_UPLOAD=0 make serve
  scripts/verify_octree_partial_publish.py run

  scripts/verify_octree_partial_publish.py compare
  ```
- **Staging memory.** The arena grows to the largest table this renderer ever
  publishes (tens to hundreds of MB per scene; `NODE_CAP * 96 B` ≈ 384 MiB at
  the cap) and is released when a cleared
  table ends the revision lineage and in `cleanup()`. It replaces the transient
  full-size staging buffer the old upload allocated per revision, so the
  publish peak is unchanged; between publishes it is one extra host allocation.
  Every `OctreeRaymarchRenderer` instance (one per scene-view pane) owns its own
  arena, so tiled panes each hold one mirror.
- Shaders: `../../../shaders/renderer/octree/`, with the march/shading body in `../../../shaders/includes/octree/`. Design notes: `../../../docs/handbook/chapters/geometry/10-octree-raymarcher.tex` and `../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex`.

## SDF raymarched shadows

Directional-sun visibility is evaluated per surface hit by raymarching the same
octree representation that produced the primary hit. There are no shadow maps,
cascade matrices, EVSM moments or PCF taps.

- **Exact inherited LOD** — the accepted primary hit stores its effective cell
  size (`rmInheritedLodSize`). Every shadow ray descends the octree only while a
  cell is coarser than that size, then samples that representation. Ray
  distance, screen-space error, camera distance and traversal heuristics cannot
  change it.
- **Missing-LOD policy** — a region without a stored cell at the inherited size
  is sampled with the only representation available and raises the
  `rmShadowDebugMissingLod` diagnostic; it is never silently replaced by a
  different LOD.
- **Displacement** — shadow rays use the same `F(p) = d(p) - h(p)` field,
  material resolver, cell-scale height mip (`rmDisplacementHeightLod`, bound
  `N/2^lod`) and conservative stepping as the camera ray, so a displaced surface
  casts against its actual visible geometry without coarse height-texture slope
  exhausting the band or producing block self-shadowing.
- **Bias** — the ray origin is lifted by a fraction of the inherited cell size
  plus the hit material's displacement bound, scaling with the representation
  instead of a fixed world offset (with a `0.05 * lodCell` floor that clears
  coarse-cell trilinear pockets).
- **Occlusion test** — an inside sample or a next-sample sign change occludes;
  because conservative stepping approaches a smooth zero asymptotically, a
  sample inside the cell-scaled acceptance band (`d <= max(nodeSize*2e-3,
  1e-4)`, beyond `1.5 * bias`) also occludes when the next conservative sample
  strictly decreases (`dNext < d`). Increasing samples are rays leaving the
  receiver or grazing away, so a bare positive epsilon band does not self-shadow
  coarse terrain.
- **Soft shadows** — an SDF penumbra estimate
  `visibility = min(visibility, k * fieldDistance / rayDistance)` is applied when
  `k > 0`; `k = 0` is the hard-shadow path.
- **Cost controls** — configurable maximum distance and step budget, early exit
  on the first occluder, and solid roots only (water does not cast an opaque
  shadow).
- **Debug views** — primary effective LOD, inherited shadow LOD (green = exact
  equality, red = mismatch), SDF shadow visibility, shadow-ray distance and
  missing-LOD regions.

`VULKAN_WATER_DISTANCE_CAPS=1` sets the `kFlagsWaterDistanceCaps` push bit; without it the water shading body runs the pre-T2 secondary lobes.

Phase 5 residency coordination preserves the existing `SharedRevision`/`slotRevision_`/`users`/frame-fence lifetime: page-out publishes a fresh immutable table revision via the normal update/upload path, old revisions release only after each slot updates after its fence wait, and no `vkDeviceWaitIdle` or new wait is added to page-out.


## Task F progressive GPU streaming (opt-in)

`VULKAN_PROGRESSIVE_GPU_STREAMING=1` enables the Task F production entry point
`OctreeRaymarchRenderer::uploadProgressive(frameIndex, nodeSet, source,
freshBase)`. It consumes an immutable Task D `ProgressiveNodeSet` and
authoritative Task E `ProgressiveSourceIdentity`, validates the exact 96 B
node / 48 B root table ABI, derives the deterministic upload plan through
`src/geometry/octree/raymarch/progressive/gpu/` (owned staging, CPU mirror
parity, full-replacement fallback, bounded batches), and executes the existing
immutable `SharedRevision` transfer (T8 partial device-copy unchanged ranges +
staging changed ranges, HOST->TRANSFER and TRANSFER_WRITE->FRAGMENT/COMPUTE
SHADER barriers). The new revision is bound to the current frame slot only
after transfer success; other slots keep their complete old revision until
their own frame-safe rebind; existing `SharedRevision::users` and the frame
slot fence wait govern retirement with no `vkDeviceWaitIdle`/`vkQueueWaitIdle`.
The opt-in is default off; the full-table `upload()` path remains unchanged
and fallback. `pumpProgressiveGpuStreaming`, `invalidateProgressiveGpuSource`,
`resetProgressiveGpuStreaming` and the coordinator diagnostics expose the
lifecycle; `MyApp::pumpProgressiveGpuStreaming` wires it to Task E/Task D or the
explicit `VULKAN_PROGRESSIVE_GPU_STREAMING_TEST=1` headless base-capture
diagnostic. Tests/benchmark live under `scripts/test_progressive_gpu_streaming.sh`
and `scripts/bench_progressive_gpu_streaming.sh` (logs under
`logs/camera-prioritized-morton/task-f/`). Task H adds diagnostic host timing
fields only (no new public API or ABI): `publishMs`/`tableHash` on Task F
publication logs, `bindMs` on Task G frame-slot bindings, and progressive
metadata on revision-release logs for retention/retirement analysis.

Task G adds the pre-publication `ProgressiveRaymarchTableValidator` gate inside
`publishRevision()` for progressive metadata (complete root/child graph,
bounds/dyadic/encoding/finiteness checks); it refuses an invalid table before
allocating GPU buffers and checks metadata ABI/version/count/hash agreement.
The existing per-slot descriptor update already binds the immutable
`SharedRevision` node/root buffers together for every primary/secondary shader
consumer, and Task G logs `Task G frame slot=...` bindings for validation and
benchmark evidence without adding a second revision or retirement system. See
`docs/specs/progressive_raymarch_integration.md`.


## Task 05 hair block in character words
The existing set-2 binding-7 character word buffer (`kCharacterSdfMaxWords=262144` vec4, 4 MiB per slot) carries an optional version-1 hair block appended immediately after the unchanged 286-word v3 skin sidecar (`offset = skinWordOffset + 286`): 8-word header + 6 vec4 per strand + 4 vec4 per BVH node (see `src/geometry/character/CharacterHairGpuBuffer.hpp`), bounded to 8192 strands/1,835,072 B peak and truncated to the available binding capacity. `DynamicSdfParamsGpu.counts.z` continues to carry the total uploaded word count; no new descriptor/binding/pipeline or change to the 192 B body or skin sidecar layout is introduced. Hair hits are produced in the existing dynamic SDF trace/shading path (see `shaders/includes/octree/README.md`).

**Compact character flat module (RADV ACO-safe validation).** The full
`OctreeRaymarchShadeFlat.frag.spv` (~1.17 MB stripped, ~1.6 MB unstripped)
still exceeds RADV Mesa 25.2.8 ACO cold-compile memory on the reference host
and SIGSEGVs while creating the hit-record shading pipeline, even before any
hair shader work. `OctreeRaymarchShadeFlatCharacter.frag.spv` is therefore
built from the same `OctreeRaymarchShade.frag` source with
`-DOCTREE_NO_PROCEDURAL_SDF=1 -DOCTREE_CHARACTER_COMPACT_SHADE=1` (~759 KiB
stripped): it compiles out non-character dynamic bodies (brick/mortar wall
fragments), the full static material graph and unused debug paths, uses a
compact Lambert/sky static background response, and preserves the complete
dynamic character field (Task 04 skin sidecar, Task 05 hair block/BVH/segments,
hair shading, brow/lash/eyelash material and all hair diagnostic modes).
`OctreeRaymarchRenderer::setCharacterCompactFlatShader(true)` builds it as the
flat pipeline at initialization when requested by `MyApp` startup human
controls, or lazily for later human scenes; `VULKAN_OCTREE_COMPACT_CHARACTER_SHADE=0`
disables it. Standard non-human scenes keep the unchanged flat/procedural/
compressed modules.
