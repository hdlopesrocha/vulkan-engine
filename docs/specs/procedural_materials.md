# GPU procedural textures, brushIndex MSB, Material Groups and Dynamic Materials

A GPU-only procedural material system covering every one of the 113 source
materials in the engine material table, integrated into the existing
`MaterialManager` / `BrushMap` / Material Group / five-array texture
architecture. Every procedural material is a **true volumetric 3D SDF
composition** of four components (primary solid, secondary solid, joint/crevice
and accent) built from rounded boxes, ellipsoids, capsules, hex prisms, tori,
CSG and periodic 3D noise on integer-periodic lattices. The octree raymarcher
evaluates this 3D composition at every world-space march sample as true
union/carve CSG with the base terrain (protruding component solids and carved
joint voids change silhouettes, overhangs, normals and shadows); the solid
shading path evaluates the same composition for world-space albedo,
roughness, AO and component weights.
Component percentages and an organic blend control the composite and how biome
or ground contributions mix. The GPU generator additionally bakes a
representative 3D slice into the existing five texture arrays as preview and
legacy/raster fallback; it never creates texture data on the CPU and the normal
path never reads texture data back to the CPU. The live field uses continuous
3D coordinates (world or rigid local frame) and true-SDF displacement
`F(p)=d(p)-h(p)` with independent positive/negative gains and up to four
band-limited detail scales; accepted hit normals are adaptive central
differences of the final displaced field. The material library has 163
categorized per-material GLSL files (113 original + 48 expanded subtype
materials + 2 stadium-specific recipes) and a 112-entry CPU recipe catalogue.

Definitive handbook chapter: [`13-procedural-materials.tex`](../handbook/chapters/materials/13-procedural-materials.tex).
Widget: `widgets/ProceduralMaterialsWidget.*` (exact title
**Procedural Materials**). Scene type: `dynamic-materials` (display name
**Dynamic Materials**).

---

## Core design

### Procedural brushIndex most-significant bit

The octree still stores one 32-bit `int brushIndex` per vertex. Bit 31 marks a
procedural lookup and bits 0–30 are the normal base brush/material index
(`src/core/types/BrushIndex.hpp`, mirror `shaders/includes/BrushIndex.glsl`):

| Definition | Value / behaviour |
|---|---|
| `kProceduralBrushBit` | `0x80000000` |
| `brushBaseIndex(b)` | low 31 bits |
| `makeProceduralBrush(base)` | `base | 0x80000000` |
| `isProceduralBrush(b)` | bit 31 set, excluding the `-1` discard sentinel |
| `isValidBrush(b)` | painted brush, including valid negative procedural indices |
| `kProceduralBrushMapOffset` | `4096` (reserved BrushMap table range) |
| `kProceduralExtraPoolLayers` | `10` appended cache reserve layers |

Loaded-texture indices are unchanged (MSB clear). A procedural brush resolves as
follows:

* `materials[...]`, `materialMixRefs[...]`, `materialGroups[...]`,
  `terrainMixers[...]` and `textureMixers[...]` are always indexed by the base
  index (`brushBaseIndex()` in GLSL, `brushBaseIndex()` in C++ helpers).
* `BrushMap[kProceduralBrushMapOffset + base]` stores `{Image, cacheLayer}`; the
  generator rewrites it when a base material is assigned to a cache slot and
  resets it to the loaded source layer `base` when evicted. Shader
  `brushLayer(brush)` checks the MSB and resolves the procedural cache layer
  through this map; MSB-clear brushes keep the existing per-brush map.
* Land/Normal brush sentinels keep their values; a procedural sentinel
  (`makeProceduralBrush(LAND_BRUSH_INDEX)`) is classified by the same Land
  Brush palette and the MSB is preserved on the classified material.
* Solid tessellation, raymarch prelude/shading, displacement, brush preview,
  vegetation placement and the CPU octree/tessation paths all validate brush
  indices with `isValidBrush`/`brushIsValid` and mask only for material lookups.

### Material Groups are first-class

`mixEvaluateGroup()` propagates the incoming brush's procedural flag to every
variation contribution; terrain mixer fallbacks preserve it; direct groups and
explicit Texture Mixers are handled too. Explicit `TextureMixerEntry::material`
can also carry the MSB itself, allowing a single mixer to blend a loaded entry
and a procedural entry (used by multi-material Test shapes). The CPU mirror
`MaterialMixEvaluator` and validation mask the bit for lookups. When a
procedural brush is prepared, `ProceduralMaterialGenerator::ensureBrush()`
walks the `MaterialMixLibrary` (direct, group variations, terrain mixer groups,
texture mixer entries) and assigns cache slots for every base material the
shader may sample. All 32 distinct variations of the built-in Material Groups
fit simultaneously in the 43-layer cache (33 reused mixer layers + 10 reserve layers). `ensureBase()`/`ensureBrush()` are
checked (`bool` + diagnostic) and enforce slot capacity/pinned-pool failures
without corrupting existing mappings. Semantic tree builders publish plain raw
procedural-brush requests through a mutex-backed `ProceduralMaterialActivation`
queue; only the main/render thread drains them through
`activatePendingBrushes()`, expands brushes to bases, pins generation-owned
bases against LRU eviction, generates synchronously and reports failures while
keeping requests pending for retry and blocking raymarch publication until
ready. Generation tokens reject obsolete requests and release pins on scene
replacement/shutdown; texture recreation clears readiness so the next
activation regenerates required bases.

### CPU model and catalogue

| File | Role |
|---|---|
| `src/geometry/procedural/ProceduralTextureFamily.hpp/.cpp` | 13 families and expanded subtype name tables (161 named subtypes: 113 original + 48 new subtype materials) |
| `src/geometry/procedural/ProceduralCoordinateSpace.hpp/.cpp`, `ProceduralDisplacementEncoding.hpp/.cpp` | `ProceduralCoordinateSpace::{World,Local}` + name helper; 24-bit displacement control word pack/unpack (`positiveGain`, `negativeGain`, `strength`, `detailScale`, `noiseIntensity`, `scales`, `influence`) stored in reserved `lipParams.w` |
| `src/geometry/procedural/ProceduralMaterialRecipe.hpp`, `ProceduralMaterialRecipeCatalog.hpp/.cpp` | Curated recipe model and 112-entry catalogue (all 48 expanded subtypes + 64 existing-profile recipes) with category/shader-file mapping, `findProceduralMaterialRecipe()` and `applyProceduralMaterialRecipe()` |
| `src/geometry/procedural/ProceduralTextureDocument.hpp/.cpp`, `ProceduralTextureEntry.hpp` | Versioned `.vkprocedural` document (`assets/materials/scene.vkprocedural`) holding the 113-entry catalogue and all authored procedural variables (every `ProceduralTextureSettings` field); new coordinate/displacement fields are optional on load for backward compatibility; `builtin()` caches the asset and `resolvePath()` handles repo-root/`bin/` asset locations. |
| `src/geometry/procedural/ProceduralTextureSettings.hpp/.cpp` | Complete profile struct (colours, structure, imperfections, surface, component percentages/organic mix/3D relief, coordinate space/frequency/origin/yaw, displacement positive/negative gains/strength/detail scale/noise intensity/scales/influence), reset/pack/equality helpers and `applyProceduralTextureSubtypeDefaults()`; `resetProceduralTextureSettings()` reads the `.vkprocedural` entry (fallback compiled defaults only if the asset is absent) |
| `src/geometry/procedural/ProceduralTextureCatalog.hpp/.cpp` | 113-entry catalogue in `SceneMaterialTable` order (name, family, default subtype), loaded from `.vkprocedural` with the compiled table as fallback |
| `src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp` | 288-byte std430 mirror (`header`, `colorA-D`, `shapeA-D`, `surfaceA-B`, `extraA`, `componentA-B`, `qualityParams`, `lipParams`, `cellParams`, `cellOffset`) |
| `src/geometry/procedural/ProceduralSdfBounds.hpp/.cpp` | Conservative Lipschitz derivation `lipschitzBoundQ()` and geometry `proc3Cell` lattice metadata `cellLattice()` (including expanded subtype and lattice-offset bit) packed into the record |
| `services/ProceduralCompositionTechnique.hpp/.cpp` | `Union` / `Intersection` / `SurfaceShift` composition technique enum and names |

The `.vkprocedural` source of truth lives next to `.vktextures` and `.vkmixers`
in `assets/materials/`; see [`material-documents.md`](material-documents.md).
Every profile exposes: subtype, seed; four colour roles (primary, secondary,
joint/crevice, accent/moss/rust/glaze); colour variation, secondary mix, joint
tint, accent amount; pattern scale/aspect, junction width/depth, detail scale,
warp, erosion, bump amplitude; grain scale, porosity, cracks, moss/lichen,
strata scale, bevel, edge wear, relief; roughness, shininess, metallic look,
wetness, AO strength, micro detail, roughness variation, glaze; macro scale,
fibre scale, cell jitter, hue jitter; and the 3D composition controls:
`primaryFraction`, `secondaryFraction`, `jointFraction`, `accentFraction`
(percentages normalized by the evaluator), `organicBlend` (widens/noises
component boundaries), `sdfRelief` (physical relief depth in metres, scaled by
`relief * bumpAmplitude`) and `sdfEnabled` (master switch for the live 3D SDF
path). The true-displacement overhaul adds:

* **Continuous 3D coordinates** — `coordinateSpace` (World default: `q = p *
  worldScale * frequency`; Local: `q = R_y(yaw) * (p - origin) * worldScale *
  frequency`), `coordinateFrequency` (0.05..32), `coordinateOrigin` (metres) and
  `coordinateYawDeg` (rotation about +Y). All geometry, normals, shading, LOD,
  cell-boundary clamps, Lab entries and Graph samples use the same transform.
* **True-SDF displacement** — `displacementPositive`/`displacementNegative`
  (independent outward/inward gains 0..2), `displacementStrength` (0..1.5),
  `displacementDetailScale` (frequency multiplier 0.25..3.36),
  `displacementNoiseIntensity` (detail amplitude 0..1), `displacementScales`
  (1..4 detail layers) and `displacementInfluence` (geometry blend-weight
  coupling 0..1).

The fixed 288-byte `ProceduralTextureParamsGpu` layout is unchanged: reserved
`lipParams.z` stores the signed coordinate frequency (positive=world,
negative=local), `lipParams.w` stores the 24-bit displacement word (positive
float32 exact integer), `cellOffset.xyz` stores the local origin and
`cellOffset.w` the local yaw in radians. The former constant gravel lattice
offset is reconstructed from `cellParams.w` bit 4 (`(0.37,0.61,0.19)`) so
`cellOffset` could be reclaimed; `lipParams.x/y` remain `L_q, 1/L_q`. Word bit
layout: bits 0..3 positive gain `n/7.5`, 4..7 negative gain `n/7.5`, 8..11
strength `n/10`, 12..15 log2 detail scale `2^((n-8)/4)`, 16..19 noise `n/15`,
20..21 scales-1, 22..23 influence `n/3`; zero word decodes to legacy defaults
(gains/strength/detail 1, noise 0, 1 scale, influence 0). The unowned
`shaders/types/ProceduralTextureParamsGpu.glsl` comment block still labels
`lipParams.z/w` reserved; layout/offsets are byte-identical.

`shaders/includes/procedural/ProceduralSdf.glsl` is the compatibility facade
over the modular seamless 3D libraries under
`shaders/includes/procedural/common/` (`ProceduralSdfNoise.glsl`,
`ProceduralSdfPrimitives.glsl`, `ProceduralSdfExtendedPrimitives.glsl`,
`ProceduralSdfLipschitz.glsl`, `ProceduralSdfRepeat.glsl`): periodic 3D gradient noise/fBm
(`procTilePerlin3`, `procTileFbm3`), ridged/turbulence/Worley/directional/
anisotropic noise, 3D Voronoi (`procTileVoronoi3`), core SDF primitives
(`procSdRoundBox`, `procSdSphere`, `procSdEllipsoid` (conservative 1-Lipschitz
form), `procSdCapsule`, `procSdVerticalCapsule`, `procSdCylinder`,
`procSdTorus`, `procSdHexPrism`, `procSdHexagon2`), extended primitives
(tapered capsules, truncated cones, regular-polygon prisms, rounded irregular
pebbles, faceted crystals, curved blades, fractured solids, organic shells),
smooth CSG operators (`procOpSmoothUnion`, `procOpSmoothSubtraction`,
`procOpSmoothIntersection`), bounded layer-shell/layer-blend helpers
(`ProcSdfLayer`), universal repetition (`procRepeat3`, staggered bonds,
hex/radial repetition, bounded 3x3x3 `procRepeatedPebble3`), conservative
`procLip*` bound helpers and top-cap/cavity/AO helpers.

`shaders/includes/procedural/ProceduralMaterial3D.glsl` is the pure GLSL 460
dispatcher for all 13 families and every profile. Shared types/math/lattice/
components/block/composition/displacement/subtype-detail/appearance helpers
live in `shaders/includes/procedural/common/Proc3*.glsl` (including
`Proc3Displacement.glsl`, `Proc3SubtypeDetail.glsl`, `Proc3Appearance.glsl`).
Under `shaders/includes/procedural/materials/`, 14 category folders (`ground`,
`snow_ice`, `grass`, `rock`, `sand`, `mud`, `gravel`, `masonry`, `tile`, `wood`,
`bark`, `metal`, `coating`, `organic`) each hold a `Category.glsl` dispatch
header and a shared `Recipe.glsl` parameter builder, plus **163 material
files** (113 original catalogue profiles + 48 expanded subtype materials + 2
stadium-specific recipes; 191 GLSL files total). Each material file owns only its four `vec4 recipeA..D`
structural/appearance/displacement parameter blocks; `Category.glsl` selects
the file by expanded subtype (`header.z`) or base profile (`header.x`) into
scope and calls `proc3Evaluate<Category>Category()` → `Recipe.glsl` builder
(zero call/context overhead; `snow_ice` delegates to the ground builder).
Every material file is include-guarded, unique-parameterized and referenced
exactly once; `tests/procedural_displacement_test.cpp` verifies this. Shared
primitives/noise/lattice/block/accent/water code lives in `common/`. The
evaluator takes the `ProceduralTextureParamsGpu` record and a continuous 3D
coordinate `q` (profile-transformed `worldPos * worldScale * |frequency|`, or
local rigid-frame transform). Expanded subtype tables (13 families):
Ground 16 (adds Compacted/Loose/Sandy/Stony Soil, Organic Debris, Roots, Ice,
Frozen Ice), Grass 7 (Wet Grass, Root-bound Turf), Rock 16 (Marble, Weathered/
Eroded/Cracked Rock, Embedded Pebbles, Mossy Limestone), Sand 9 (Desert, Stony,
Fine Sediment, Wet Rippled), Mud 9 (Compacted/Loose, Deep Cracked, Organic),
Gravel 8 (Stony Sediment, Wet Gravel, Loose Stones), Masonry 16 (Rough/Cracked
Concrete, Mortar, Worn/Weathered Brick), Tile 15 (Glazed/Worn Ceramic), Wood 13
(Smooth/Mossy/Lichen Wood, Weathered Roots), Bark 10 (Mossy/Lichen/Root Bark),
Metal 14 (Painted/Corroded/Worn Metal), Coating 13 (Rough/Cracked Concrete,
Mortar, Worn Paint), Organic 10. The CPU recipe catalogue
(`ProceduralMaterialRecipeCatalog`) exposes all 48 new subtype recipes plus 59
curated existing-profile recipes with category/shader-file metadata. It decodes the
per-material composition technique (`proc3Technique`/`proc3SurfaceShift` from
`componentB.z`), builds explicit per-component SDFs and geometric role masks
using the extended library and evaluates water film/puddles (`Proc3Water`).
Each family computes a `Proc3Fields` record containing real 3D signed fields
and role masks:

* **Ground / soil / leaf litter**: continuous periodic 3D wave body plus
  embedded 3D ellipsoid pebbles/clods or flattened leaf cards.
* **Grass**: continuous soil wave field + two tapered curved SDF blades per cell, smooth-unioned into the soil with a soil/joint mask.
* **Rock**: strata-modulated periodic 3D wave body, fractured cell-lattice
  cracks and embedded ellipsoid boulders/mineral chunks.
* **Sand**: 3D rippled wave field (periodic in all three axes) plus granular
  ellipsoid pebbles/shells on coarse/pebbled subtypes.
* **Mud**: rounded-box 3D plates with real cell gaps, 3D wave body, embedded
  stones on rocky/clay subtypes and puddle accent biases.
* **Gravel**: bounded-neighbour repeated pebble SDF (3x3x3 candidate search with conservative promotion) unioned with a denser complementary filler pebble lattice, each with its own material/colour role.
* **Masonry**: 3D rounded-box bricks/blocks with interleaved bond lattices, per-cell imperfect dimensions/mortar shifts, varied bevels and true SDF corner chips carved by conservative sphere cuts (`proc3ImperfectBlock`)
  (bricks are square in plan: cell counts and block half-extents are equal along
  X and Z, so their world-space footprints are square; along Y each alternating
  layer shifts by half a brick in both X and Z, so junctions are covered by a
  full brick above and every vertical face reads as running bond), recessed
  mortar joints, rubble/cobble ellipsoids, hex paver prisms, corner erosion and
  raised 3D chips.
* **Tile / roof / ceramic**: rounded-box tiles with the same per-cell dimension/mortar variation and chipped corners, slab∩cylinder barrel roof tiles, extruded hex prisms, square∩diamond octagon tiles, real geometric azulejo/patchwork motif relief (petal lobes/ring/diamond/corner arcs/insets) plus matching secondary colour masks and opened joints.
* **Wood**: elongated rounded-box planks, anisotropic 3D fibre fields, 3D knots
  (torus/ellipsoid bosses), hex wood prisms and a continuous raw-grain field.
* **Bark**: vertical 3D capsule ridges with furrows, rounded 3D pine plates and
  peeling/cork accent biases.
* **Metal**: brushed 3D streak field, rounded-plate panels, 3D sphere rivets,
  diamond-plate lozenges, corrosion-pit sphere/subtraction carving, mesh
  through-hole box subtraction and greeble bars.
* **Coating / floor**: periodic 3D wave plaster/stucco/concrete bodies with
  peel patches and crackAmount-gated cracks/pores, linoleum checker parity,
  asphalt plate + aggregate stone union, terrazzo chip and aggregate stone
  unions and pavement-stone rounded boxes.
* **Organic / crystal**: periodic gyroid/maze ribbon fields, cellular cell
  blobs with carved central pits, lava-crust plates with glowing fissure
  accent, crystal prism∩facet-plane intersections, marble veins, rotated woven
  plaid bars with nested diamond steps and terraced concentric rings.

Every structural field is wrapped into a component composite:
`Proc3Fields.sdSolid` (negative inside solids, positive in joints/gaps),
`sdAccent` (periodic 3D wave blobs biased by a wide `smoothstep(-0.12,0.23,
sdSolid)` crevice mask from the accent percentage/moss amount), shading-only
geometric role masks (`secondaryMix`, `jointMask`, `strata`, `motif`,
`waterMask`, `wetMask`) and an optional `bump` feature field (rivets, knots,
bosses). Structural geometry uses analytic periodic 3D waves (integer
frequencies, three cross-coupled integer-harmonic sine terms, exact tile wrap;
seed phases and arguments reduced mod 2π for float32 precision) and 3D SDF
primitives so the raymarcher evaluates the full field per step without
texture/hash noise cost; the richer 3D fBm (`procTileFbm3`) is used for shading
detail colour/roughness micro-detail, with the grain channel using the
analytic periodic `proc3Wave1` (one 2-octave fBm instead of two).
`procMaterial3DSolidWorld()` returns the world-metre solid field normalized to
be provably 1-Lipschitz (`min(sdSolid,sdAccent) * tileWorld / L_q` with `L_q`
derived analytically by `src/geometry/procedural/ProceduralSdfBounds` and packed into
`lipParams.x`); `procMaterial3DShiftWorld()` returns `clamp(-sd*1.65,-1,1) *
reliefM` with its bound `1.65*|reliefM|*L_q/tileWorld`. The true-displacement
helpers in `common/Proc3Displacement.glsl` generalise this shift to
`h(p) = s * r_asym * reliefM + s * noiseIntensity * reliefM * 0.24 *
detail(q)`, where `r = clamp(-sd*1.65,-1,1)`, `r_asym = r>0 ? r*positiveGain :
r*negativeGain`, and `detail` blends up to four integer-periodic multi-scale
detail waves with `proc3SubtypeDetailHeight()` (family/subtype anisotropic wave
vectors). `proc3ShiftFromSignedRelief()`/`proc3DetailDisplacementMeters()`
implement the world-metre shift, while `proc3ShiftLipschitzWorld()` (structural
term using max gain + detail Lipschitz term, scaled by `worldScale = ws *
coordFrequency`), `proc3DetailLipschitzWorld()`, `proc3ShiftMaxAbs()` and
`proc3DetailMaxAbs()` provide the conservative stepping/bounds metadata. For
Union/Intersection CSG profiles the detail term is subtracted from the final
CSG field `F = F_csg - h_detail`, bounded by the detail Lipschitz term in
`rmFieldExLip()`. `proc3ApplyProfileAppearance()` is shared by the legacy
3D evaluator and Graph samples, applying profile-role colours, spatially
varying roughness, metallic/glaze, cavity AO, porous wet film/puddles and
lava/crystal emission (`Proc3Sample.emissive`, forwarded through
`MaterialMixSample` into `CornerMix.emissive`); `Proc3Fields.materialStyle`
carries per-file roughness/AO/emissive/contrast biases into the legacy path.
`procMaterial3DField()` returns the signed normalized relief in `[-1,1]`;
`procEvaluateMaterial3D()` additionally resolves the component weights with
`proc3ComponentWeights()`, mixes the four colour roles plus motif/strata tints,
roughness, metallic/glaze response, cavity AO and the water response
(`Proc3Sample.water`/`wet`). Wet profiles darken the substrate, drop roughness
toward ~0.04 and lift AO in puddles; `MaterialMixSample` boosts procedural
reflection strength (`max(material, water*0.92 + wet*0.28)`) and flattens the
shading normal in puddles so the existing Fresnel sky reflection/direct
specular path renders a wet mirror surface. Wet defaults cover mud/clay/slurry,
wet ground, wet pebbles/rocks, wet cracking mud/flesh and damp glossy
pebble/ground surfaces; dry materials and glazed/polished low roughness are not
treated as water. Under Material Groups, Terrain Group Mixers and explicit
Texture Mixers the hierarchical contribution weights multiply these
per-material component mixes and blend appearance/provenance continuously, so
biome/ground transitions blend organically across contributions.

**Geometry-only procedural trace and flat octree variants.** The procedural
evaluator is split at compile time for the octree shaders. Trace and march
telemetry define `OCTREE_PROCEDURAL_GEOMETRY_ONLY`: `proc3FamilyFields` uses a reduced
`Proc3Fields` record and emits only the structural solid/accent SDF and macro
values; shading-only bump/role/motif/strata/water fields and shading fBm are
compiled out. `proc3Fbm`/`Proc3Sample`/`proc3ReliefField`/
`proc3ComponentWeights`/`procMaterial3DField`/`procMaterial3DHeight`/
`procEvaluateMaterial3D` and the shading geometry/height helpers
(`proc3EvaluateBrushSampleAndHeightLod`, `proc3DisplacementMeters`) are excluded; the shared
geometry bridge (`procProceduralBrushGeometry`/`procEntryGeometrySd`, now taking
table selectors and seeds so graph/profile records are read in place from
binding 45/46 instead of copied by value) and `procMaterial3DShiftWorld`
and `procMaterial3DSolidWorld` share the same structural evaluator so
Union/Intersection CSG and SurfaceShift displacement agree across variants. The full procedural shading modules (`OctreeRaymarchShade`,
`OctreeRaymarchWaterShade`) keep the complete evaluator and evaluate
`proc3FamilyFields` once per `procEvaluateMaterial3D` call, reusing it for
weights, relief, albedo, roughness and AO. Flat octree modules
(`OctreeRaymarch*Flat.frag.spv`, `-DOCTREE_NO_PROCEDURAL_SDF`) exclude the
procedural include and all `d.procedural`/`proc3*` branches completely and
sample the baked texture arrays; the renderer selects flat modules for
loaded-only frames and procedural shading modules for active procedural
brushes (trace remains flat in Minimal flat because CSG geometry is disabled;
procedural trace is used only when live procedural CSG is active). The
renderer builds flat pipelines eagerly and queues the procedural trace and
solid-shading pipelines as asynchronous High-priority jobs on
`PipelineManager::asyncCompiler()` on first request (each job logs
`procedural ... pipeline queued (asynchronous compile, High priority)` and the
existing `(procedural)` compile-time line). Until a job publishes its handle the
affected pass stays on the flat variant, so a cold RADV compile can never block
the frame thread; procedural solid shading activates as soon as its job
finishes. The water pass defaults to the flat water pipeline, which still
samples the baked procedural texture arrays for secondary (refracted/reflected)
solid hits; the full procedural water-only module
(`OctreeRaymarchWaterShade.frag`) is opt-in via `VULKAN_PROCEDURAL_WATER=1`
because its duplicated procedural evaluator made the cold RADV compile run
for over 8 minutes and drive the 27 GiB reference machine into host-memory
exhaustion/OOM.
The renderer logs the selected
`trace=<flat|procedural> shade=<flat|procedural>` variant once per change.

**Compact live-stadium module (RADV Mesa 25.2.8).** The full procedural
solid-shade module (`OctreeRaymarchShade.frag`, 1,854,024 B) reproducibly
SIGSEGVs inside `libvulkan_radeon.so` during RADV Mesa 25.2.8 ACO cold
compilation on the reference Rembrandt host, while the identical SPIR-V
creates a pipeline on llvmpipe. `ProceduralShadeMode.{hpp,cpp}`
(`src/render/passes/octree/`) selects `ProceduralShadeMode::StadiumCompact`
only when the active scene is Football Stadium and the queried driver is
`radv` with `Mesa 25.2.8` in `driverInfo`; all other scenes/drivers keep
`ProceduralShadeMode::Full`. The Makefile compiles the same solid-shade
source with `OCTREE_NO_LEGACY_PROCEDURAL=1 -DOCTREE_STADIUM_COMPACT_SHADE=1`
into `OctreeRaymarchShadeStadium.frag.spv`. Under the compact macro the
unused dynamic-SDF evaluator, Surface Effects geometry/shading, Surface
runtime/Graph interpreter and generic procedural graph interpreter are
compiled out/stubbed, and `MaterialMixSample.glsl` adds
`proc3ApplyStadiumLiveOverlay`: over the runtime-generated procedural cache
base, every dedicated stadium slot (bases 199--252, profiles 113--166) reads
the live 288-byte GPU record and executes live `Proc3Stadium` microgeometry,
geometry-aware weathering (`surfaceRuntime`), optical clamps and LED/lamp
emission. This is a live procedural live-mode pipeline, never the flat
fallback: compile logs tag `(procedural, compact-stadium)`, adoption logs
`procedural shading pipeline adopted (live mode=compact-stadium, module=...,
handle=...)`, and selection logs `shade=procedural live_mode=compact-stadium`.
The flat module stays bound only while the async job is pending or if the
live job genuinely fails, in which case the log explicitly includes
`fallback=flat`. `VULKAN_DISABLE_PROCEDURAL_SHADING=1` remains the explicit
manual flat compatibility switch. The shared STADIUM-MAT-03 energy-conserving
specular and pre-light albedo HSV changes alter both full and flat solid-shade
SPIR-V relative to the pre-task baseline; the new hashes and reproducible
compile gate are recorded in the implementation report.

The compact live path includes `Proc3StadiumCompact.glsl` in place of the
shared `Proc3Stadium.glsl`: it adds a strict Nyquist fade
(`proc3StadiumDetailFade`, full <=0.20 cycles/pixel and zero at 0.50) for all
stadium micro/weathering/LED waves, applies live-profile metallic
(`proc3StadiumCompactMetallic`, `surfaceA.z*(1-0.35*surfaceA.w)`) to metal
profiles, and gives profile 127 a translucent acrylic optical response
(`proc3StadiumCompactAcrylicOptical`: `glaze`-driven diffuse/opacity reduction
`mix(1,0.18,glaze)` / `mix(1,0.34,glaze)` plus reflectionStrength floor
`mix(0.52,0.84,glaze)`) so night floodlighting does not wash out roof detail
while day transparency/Fresnel reflection and tint are preserved. No global
exposure, scene lighting or profile/table mapping changes are made.

`ProceduralMaterialScene.glsl` bridges brush indices and the world-space
profile table (set 0 binding 45), computing `q = worldPos * proc3WorldScale`,
`proc3ReliefMeters()` and the fallback scalar helpers. The octree raymarcher
consumes the procedural material as a **true 3D SDF CSG volume**, not a scalar
displacement/POM offset. With `R = proc3ReliefMeters(profile)` and the material
solid SDF `P(p)` in world metres, the field evaluated in `rmBaseFieldEx()` is:

```
shell   = abs(d_base(p)) - R
add     = min(d_base(p), max(P(p), shell))    // union with solid components
F(p)    = max(add, min(P(p), -shell))         // subtract gap/void components
```

`add` unions real protruding 3D component solid volumes with the base terrain,
clipped to a shell of thickness `R` around the base surface; the second `max`
carves the material's gap/joint void volume to the same depth, creating real
walls, floors, overhangs and silhouette changes. In `rmBaseFieldEx()` the field
is flagged as a CSG field and (for the non-Lab Graph/definition path)
subtracts bounded multi-scale `proc3DetailDisplacementMeters()` detail;
`rmHitAllowed()`/`rmResolveHitShading()` use the final-field adaptive
central-difference normal (`rmCsgNormal` → `rmFinalFieldCentralNormal` over
base + scalar/CSG displacement + geometric effects + snow, epsilon clamped
inside the owning cell) as the true surface normal and skip the displacement
inverse mapping; shadows, water secondary rays, SDF AO, GI/continuation and
`rmCanSkipDisplacedChild()` all sample the exact same final field and effective
displacement bound (`proc3BrushDisplacementMaxAbs()`). The solid
shading path's `evaluateCornerMix()` evaluates `procEvaluateMaterial3D()` at
the true CSG hit point for each procedural contribution and skips the baked
array fetch, so bricks/mortar/moss/pebbles/leaves have both real geometry and
matching component appearance. For **SurfaceShift** profiles (`componentB.z ==
2`: plaster, stucco, linoleum, sand ripples, raw grain, smooth bark, brushed
metal, maze/wavy), Graph-backed profiles and Lab entries,
`procProceduralBrushGeometry()` instead evaluates `proc3ShiftFromSignedRelief()`
(continuous coordinate transform, independent positive/negative gains,
multi-scale and subtype detail) as a bounded scalar offset;
`rmProceduralCsgActive()` is false so the hit normal uses
`rmDisplacedNormal()` (the same final-field central difference). The
raster TES displacement helper remains a bounded scalar fallback for
non-ray-marched geometry (terrain rendering uses the octree raymarcher).
Surface mapping remains active for loaded textures and dynamic snow, while the
procedural 3D volume uses continuous 3D coordinates (world or rigid local
frame) that stay coherent across octree cells and charts. Local-space
transforms use an orthogonal yaw rotation so the Lipschitz scale is uniform;
cell-boundary clamps transform both `p` and ray direction by the same transform.

**Conservative Lipschitz bounds and stepping.** Every procedural geometry
operation propagates a proven conservative Lipschitz bound:
`src/geometry/procedural/ProceduralSdfBounds` derives the q-space bound `L_q` from the recipe
formulas (warp Jacobian `1+4π·amount`, periodic wave partials `(4,3,4)·(0.8/3)·2π·f_i`,
Perlin/Worley/fBm bounds, cell scaling `max(counts)·Jw`, smoothstep weak slope
`1.5/|e1-e0|`, primitive bounds, smooth-CSG max-preservation and the accent
transition) and packs it with precomputed geometry cell-lattice metadata into
the 288-byte record. `procMaterial3DSolidWorld()` scales by `tileWorld/L_q` so
the world field is 1-Lipschitz; `procMaterial3DShiftWorld()` has bound
`1.65·|reliefM|·L_q/tileWorld`. With coordinate frequency and controls the
effective bounds are `proc3ShiftLipschitzWorld()` = `(1.65·|R|·s·maxGain·L_q +
|R|·s·noise·0.24·L_detail_q)·ws·|frequency|` and detail bound
`proc3DetailLipschitzWorld()`; Graph-backed paths keep the historical 2×
allowance on top. `rmDisplacementWavelength()` divides the base world tile by
the profile coordinate frequency. The expanded subtype detail can increase
`L_q`; all 163 material files' defaults and shape/texture combinations are
covered by the CPU bound checks and, on GPU, by `ProceduralSdfValidation.comp`
(which evaluates every profile's legacy/expanded evaluator). `rmFieldExLip()` combines the trilinear node
bound `rmNodeLipBound()`, the material/offset bounds and the snow bound
`snowHeightLipschitzWorld()` into `(lip, clearance)`; every primary, shadow,
water-lobe and secondary march uses `RM_STEP_ETA=0.98 · clearance / max(lip,ε)`
and clamps to the next material cell face or cylindrical `atan2` branch cut
(`proc3CellBoundaryDistanceFields`/`proc3CellBoundaryDistance` with per-axis
warp-speed bounds and forward-face distance when the axial term dominates the
warp derivative, or `rmSecondaryCellBoundaryDistance`); graph-backed Lab
entries skip the unrelated legacy profile lattice. The old feature-wavelength floors and
heuristic scaling were removed. `src/geometry/procedural/ProceduralSdfBounds` mirrors the
shader's float32 lattice arithmetic (cell count expressions and
`floor(freq + 0.5f)`) so packed `cellParams` and conservative bounds agree with
`proc3Cell`/`proc3Wave1` on borderline values; the masonry/tile
`proc3ImperfectBlock` chip helper stays within the existing `2*C` recipe bound
(box and sphere cuts are both 2-Lipschitz in cell-local coordinates and `max`
preserves the bound). Numerical validation on the GPU
(`tests/sdf_lipschitz_gpu_test.cpp`) checks actual gradients against these
bounds over all 113 profiles and the snow layer (final max ratios combined/solid
0.9992, accent 0.7026, shift 0.9992; limit 1.03).

The live 3D CSG geometry is gated by `Settings::displacementEnabled`. The
default **Minimal** graphics preset sets it (and tessellation) off, so its
primary octree march is a **flat base surface** while the solid shading pass
still evaluates the 3D material for albedo/roughness/AO. **Maximum** enables the
master, restoring true 3D CSG marching; the Raymarch widget's **True
displacement master** or `VULKAN_DISPLACEMENT=1` overrides the preset
(`VULKAN_DISPLACEMENT=0` forces the flat march). `MyApp::preRenderPass()` now
feeds `ProceduralMaterialGenerator::setActiveSceneBrushes()` from the
published raymarch table's raw referenced brush indices
(`OctreeRaymarchTable::activeBrushIndices`, collected while building/splicing
the table). The generator expands procedural brushes and explicit Texture Mixer
entries with per-entry MSB through `MaterialMixLibrary`, with a conservative
all-profile fallback only when unconfigured or an active procedural brush cannot
be resolved. `hasActiveProceduralMaterials()` selects the
full procedural shading modules whenever an active procedural profile is
enabled; `hasActiveSdfMaterials()`/`maxSdfReliefMeters()` gate
`ubo.displacementEnabled`/`displacementMaxBound` (used for root rejection-box
expansion and shadow bias) and the procedural trace variant (procedural CSG
active). `rmRootTestBox()` and the shadow march's root box clamp the expanded
surface AABB to the root node cube so the marched interval never leaves the
cube; an expanded box past the cube boundary otherwise makes child-exit tests
fail and burns the step budget on hair-length nudges for every miss ray in a
scene whose stored surface AABB spans the root cube (such as the Lab). The
displaced Empty/Solid child skip instead uses the resolved node material's own
`rmDisplacementBoundForMaterial()` bound plus snow, so one scene material with
a large secondary-pattern bound does not suppress empty-space skipping for
procedural relief fields. Loaded-only scenes therefore stay on the flat octree
shader variants instead of activating every default profile.

`ProceduralTextureFields.glsl` is now a thin binding-free generator adapter: it
evaluates the same `procEvaluateMaterial3D()` at the canonical slice
`q = (u, v, 0.5)` and returns `ProcTexSample` for the surface -> normal ->
preview compute chain plus the material-picker thumbnail pass. The baked arrays
and thumbnails are therefore previews/fallbacks of the true 3D material, not a
separate 2D pattern definition. `ProceduralPreview.glsl` holds the shared
`kProceduralPreviewNormalScale` slope factor and `procPreviewLighting()` fixed
studio-light/gamma helper used by both `ProceduralTexturePreview.comp` and
`ProceduralTextureThumbnail.comp`.

The 13 families and subtype cadence cover every source texture name:

* **Ground** — soil, dirt, forest floor, leaf litter, wet ground, snow, mossy
  ground, peat.
* **Grass** — lush, dry, short turf, tall, forest.
* **Rock** — stratified, granite, basalt columns, layered sandstone, slate,
  pitted limestone, canyon strata, mossy, wet, chipped boulder.
* **Sand** — dune ripples, fine, coarse beach, wet tidal, pebbled.
* **Mud** — wet smooth, dry cracked, rocky, clay, slurry.
* **Gravel** — rounded pebbles, angular, wet, mixed cobble, fine.
* **Masonry** — running-bond brick, herringbone, basket weave, stacked block,
  rubble, cobblestone, flagstone, concrete block, Portuguese wave paving,
  brick pavers, hex concrete pavers (junction depth/width, mortar tint, brick
  colours, per-brick hue/value jitter, moss in joints, erosion, edge wear,
  shininess, roughness).
* **Tile / Roof / Ceramic** — square, terracotta floor, curved roof, flat roof,
  Japanese roof, wooden roof shingle, blue azulejo, patterned azulejo, hex,
  octagon, glazed quarry, terracotta wall, patchwork accent tile.
* **Wood** — horizontal/vertical planks, parquet, weathered, polished, rough
  timber, shingles, raw continuous wood grain, hex wood tiles.
* **Bark** — furrowed, ridged, smooth, peeling, pine plate, cork, grey
  weathered.
* **Metal / Tech** — brushed, patterned, riveted plates, panels, greeble,
  sci-fi armor/floor/wall, diamond plate, rusted steel, plastic mesh.
* **Coating / Floor** — smooth plaster, rough stucco, cracked plaster,
  asphalt, linoleum, terrazzo, painted concrete, pavement stone, concrete.
* **Organic / Crystal** — swirling/cellular/wavy abstract, flesh, lava crust,
  sapphire crystal, crystal metal, marble vein, plaid abstract, concentric
  rings.

The catalogue defaults are further refined per source texture by authored
palette/scale/surface overrides (for example the basket-weave
`Pavement_Brick_001`, checkerboard `Linoleum_Floor_001`, hexagonal
`Concrete_Blocks_013`/`Wood_012_Tiles`, dry cracked `Mud_001`, patched
`Tiles_028`/`Tiles_027`, patterned azulejo variants, warm wet rocks, teal
Japanese roof tiles and orange/cyan metal plates) so each procedural default
tracks its loaded source texture's look while remaining fully editable.

### GPU generation

```
ProceduralTextureSettings (CPU profile, widget-edited)
  -> packProceduralTextureParameters() -> 288 B record
       -> host-coherent scene table (253 records, set 0 binding 45)
       -> 288 B generator parameter SSBO (compute binding 0)
  -> Stage 1 ProceduralTextureSurface.comp
       procEvaluateMaterial3D(procTex, vec3(uv, 0.5))  [same 3D evaluator]
       -> albedoOut (RGBA8) and surfaceTex (RGBA32F: R height, G roughness,
          B SDF cavity AO)
  -> Stage 2 ProceduralTextureNormal.comp
       wrapped height gradient -> normal; two-radius height cavity combined
       with stored SDF cavity AO -> AO; writes normal/height/roughness/AO
       (the five existing layers)
  -> Stage 3 ProceduralTexturePreview.comp (when selected)
       lit preview from the actual generated layers -> shared RGBA8 preview
  -> Material-picker thumbnail pass ProceduralTextureThumbnail.comp
       one dispatch (z = 253): procEvaluateTexture() centre + 4 wrapped height
       neighbours -> shared normal/cavity + procPreviewLighting() -> 64x64
       RGBA8 image2DArray layer per procedural base
```

Transactions use one Synchronization2 command buffer via
`runSingleTimeCommands()`: host-write→compute barrier; surface dispatch;
storage barrier; normal dispatch; optional preview dispatch; output layer
transitions `GENERAL -> TRANSFER_DST_OPTIMAL`, mip generation and
`SHADER_READ_ONLY_OPTIMAL`; persistent `RGBA32F` intermediate (16 MiB at
1024²), one shared `RGBA8` preview (4 MiB) and the 64x64x253 `RGBA8` thumbnail
array (3.95 MiB). Set 0 bindings: 0 parameter SSBO, 1 `surfaceTex`, 2 albedo,
3 normal, 4 height, 5 roughness, 6 AO, 7 preview image; the thumbnail pass
uses its own two-binding set (0 all 253 profile records, 1 write-only
`image2DArray`). All patterns use integer-frequency periodic noise/Voronoi from
`shaders/includes/noise/ProceduralNoise.glsl` and periodic 3D noise/Voronoi/SDF
primitives from `shaders/includes/procedural/ProceduralSdf.glsl` (modular
`common/ProceduralSdf*.glsl` files), keeping every material seamless and
repeatable.

Every field has an effect across families: family-specific evaluators consume
their pattern controls, and a shared final pass applies subtle global micro-
junctions (pattern scale/aspect, junction width/depth, bevel, edge wear, joint
tint), colour variation/secondary mix, accent/moss, erosion, pores, cracks,
strata, fibres, cell/hue jitter, grain/detail and surface response so no
control is a dead field for any texture.

### Cache, throttling and resolution

The generator reuses the 33 legacy mixer array layers (`[113,146)`, already
allocated and unused for sampling because Material Groups/Terrain Group Mixers
are GPU-evaluated) plus 10 appended reserve layers (`[148,158)`). The default
array shape is therefore 158 layers at 1024² (source 113, mixer/cache 33, paint
margin 2, reserve 10). Cache slots are assigned by base material, pinned while
referenced, and LRU-evicted only when the 43-slot cache overflows. Dedicated
stadium material bases (199--252) are protected from silent LRU eviction: the
reserve is sized so all 43 active stadium bases fit simultaneously, and an
overflow fails loudly (capacity exhausted) instead of evicting a stadium base
or falling back to cache layer 0. Mapping pairs remain fallback-safe for
source bases: an evicted source base falls back to its loaded source layer;
low brushMap entries 113--198 are never modified.

`ProceduralMaterialGenerator::update()` coalesces edits (80 ms throttle / 30 ms
settle) and dispatches at most one pending base per frame: profile edits run
surface + normal (+ preview when selected), selection of an already generated
base only re-runs preview, and steady state does no work. The generator owns
one host-visible 288-byte parameter buffer, one host-coherent scene-wide
253-record profile table (~72.9 KiB), 43 compute descriptor sets (one per
cache slot, persistent storage layer views), lazily registered sampled-image
ImGui descriptors (`ImGui_ImplVulkan_AddTexture`) for the shared preview and
thumbnails, and
optional 4-query timestamp profiling. `onTextureArraysRecreated()` rebuilds
intermediates/views/descriptors and `regenerateAssignedNow()` regenerates
assigned slots after a resolution change. Resolution follows
`Settings::textureArraySize` (512/1024/2048 selector).

### Existing channels preserved

| Array | Written content |
|---|---|
| `albedoArray` | linear RGB + alpha 1 |
| `normalArray` | encoded `n*0.5+0.5`, neutral `(0.5,0.5,1)` |
| `heightArray` | normalized height in `.r` |
| `roughnessArray` | roughness in `.r` (shininess/glaze/metallic/wetness reduce it) |
| `aoArray` | cavity AO in `.r`, 1 = open |

No extra channel, material kind or PBR model was added. The generated
`roughnessArray` modulates existing specular exponent/shine; `metallic` is
expressed through gloss/roughness response.

---

## Widget (`Procedural Materials`)

`widgets/ProceduralMaterialsWidget.*` borrows the generator, array manager,
`Settings`, brush manager and material-mix library.

* Material selector over all 113 catalogue entries; shows base brush index,
  procedural brush index (`0x80000000 | base`), cache slot, array layer,
  generation status, family/subtype, and Material Group membership with quick
  jump buttons for the group's variants.
* Buttons: **Use as Procedural Brush**, **Use as Loaded Brush**, **Reset to
  Catalogue Defaults**.
* **Material Library / Recipes** section: category-grouped combo over the
  112-entry `ProceduralMaterialRecipeCatalog` (name, `[category]`, `(new
  subtype)` badge, description, shader file), optional subtype-retarget
  checkbox and **Apply Recipe** button that writes settings and marks the base
  profile edited.
* **Continuous 3D Coordinates** section: world/local space combo, coordinate
  frequency, local origin and local yaw.
* **True SDF Displacement** section: SDF enable, positive/negative gain,
  overall strength, amplitude/SDF relief, detail scale, noise intensity,
  detail scales 1..4, blend influence, and readouts of raw amplitude, effective
  maximum `|h|` and conservative `L' <= Ld + Lh`.
* **Displacement & Surface Diagnostics** quick buttons for original/displaced/
  final-normal/magnitude/conservative-bounds/step-residual/iterations/weights/
  Lipschitz/hit-LOD debug modes (the Raymarch widget still exposes the full
  list).
* Subtype combo per family and seed control.
* All colour, structure/junction, imperfection/organic and surface-response
  sliders/colour editors listed above.
* **3D SDF Components & Biome Mixing** section: primary/secondary/joint/accent
  percentages, organic mixing, 3D SDF relief depth (metres) and the live 3D SDF
  material toggle.
* Seven preview tabs using actual GPU resources: Combined GPU lit preview
  (generator preview descriptor), Albedo, Normal, Height, Roughness, AO and
  Loaded Albedo (source array layer).
* Resolution selector + profiling: generation/dispatch/preview/eviction
  counters, per-stage GPU timestamps, CPU wall/avg, update latency, intermediate
  and preview bytes, cache slot occupancy.

No restart or scene/terrain rebuild is needed for edits; the same `notifyEdited`
/ `update` path is used headlessly.

---

## Test scene material pickers

The Test scene's default and first dropdown entry is **Cube**
(`TestShape::Cube = 0`): a 128 m `BoxDistanceFunction` stamped with triplanar
mapping and the default Main texture brush (7, `Rough_rock_021`). Its
three-quarter camera pose frames all three visible faces for immediate
loaded/procedural A/B comparison. All pre-existing `TestShape` values keep
their relative order after Cube (their enum index shifts by one).

`scenes/TestShapeMaterials.hpp/.cpp` describes per-shape material roles:
video-only shapes expose none; most shapes expose one **Main texture** (or
**Bark texture** for trees); `GrassSandSphere` and `CompositeBlend` expose two
pickers (**Material A / Material B**) blended through the shared explicit
Texture Mixer. `TestSceneWidget` renders one 4-row paginated thumbnail picker
per role (`ImGuiComponents::PaginatedTexturePicker`, like the Textures panel)
sorted by **base brushIndex id ignoring the MSB**: tile pairs list the loaded
entry (`0x00000000|base`, source albedo layer via
`TextureArrayManager::getImTexture`) and procedural entry (`0x80000000|base`,
GPU-generated by `ProceduralTextureThumbnail.comp` into a 64x64 lit RGBA8
array with a `P` badge) adjacently for quick A/B comparison. Hover shows the
base/name/family/brush; the current-material readout states whether the pick
is the shape default, loaded or procedural; a **Reset Material Picks** button
clears overrides. `MyApp` requests thumbnails when a Test scene loads/switches
and the picker also requests them while visible; profile edits refresh the
array in one dispatch after the edit debounce settles. Picks persist across shape
changes in `MyApp` and are snapshotted into `LoadOptions`/`SceneTab`
(`testMaterialBrushes`, sentinel `kNoTestMaterialOverride = 0x7fffffff`).

`TestObjectCatalog` routes every brush (SimpleBrush, SvgBrush, tree bark,
pattern materials, SDF-Given cube) through `materialBrush(role, default)`. This editor/test shape path remains an unrelated raw material-index path and
does not interpret the six-slot botanical semantic binding; likewise
`PlantCache`, `DesertBiome` plant layers and `TestObjectCatalog` tree roles stay
outside semantic tree stamping (authored `.vktree` runtime trees use
`TreeMaterialStampPlan` and the semantic `TreeHandler::applyToOctree` overload;
empty legacy bindings or synthetic fallbacks use explicit raw policy).
`MyApp::prepareLoadOptions()` warms procedural picks synchronously
(`ensureBrush(..., true)`), configures per-entry MSB materials for the shared
multi-material mixer, and ensures all group variations before Dynamic
Materials loads. Headless hooks:
`VULKAN_TEST_MATERIAL_BASE`/`VULKAN_TEST_MATERIAL_PROC` and
`VULKAN_TEST_MATERIAL2_BASE`/`VULKAN_TEST_MATERIAL2_PROC`.

---

## Dynamic Materials scene

`scene::kDynamicMaterialsType = "dynamic-materials"`, display name **Dynamic
Materials**. `OpenWorldTerrain` derives from `OpenWorldTerrain` and sets
`terrainBrushIndex = makeProceduralBrush(LAND_BRUSH_INDEX)` (MSB | 255 =
-2147483393; base 255). Open World still defaults to `-1`, preserving its
original behavior exactly; the new Open World Terrain selector is exposed only
for the `open-world` scene type, and Dynamic Materials explicitly forces the
Classic fBM defaults (`OpenWorldTerrain::defaultTerrainSettings()`).
Dynamic Materials reuses Open World's real-world Classic fBM terrain SDF,
water volume, camera pose, far plane, light preset, weather/environment and
scene-local forest on the same heightmap, but the Land Brush classification
returns base materials with
the MSB preserved; every terrain surface then samples the procedural cache
layer through the material-group hierarchy. `prepareLoadOptions()` calls
`ensureAllGroupMaterials(true)` before the build so all 32 group variations are
resident on frame 0. No octree or terrain rebuild is needed for widget edits.

---

## Validation

`scripts/test_procedural_materials.sh` runs:

1. CPU tests `tests/procedural_material_test.cpp` (288 B layout and
   component/quality/Lipschitz/cell offsets, technique and water defaults,
   quality-preset payload, MSB encoding/validity, families/subtypes, all 113
   catalogue entries, default-value sanity, known mappings, field packing,
   equality/reset and the Minimal/Maximum preset displacement gates — 2534
   checks) and `tests/procedural_displacement_test.cpp` (2056 checks: A.
   continuous coordinates/world-local encoding, seamless integer-periodic
   waves and orthogonal/invertible yaw; displacement word quantization/
   round-trip/legacy zero word; B/C positive/negative zero-set movement and
   independence; D final-field central-difference normals vs high-precision
   reference at eight orientations; E conservative Lipschitz bound/stepping and
   no missed front crossing + finite bounds over all profiles/subtypes; F
   weighted blend continuity, recipe category coverage, 163 categorized
   material files referenced exactly once with unique guards/unique parameter
   tuples and 112 recipes mapping to existing files; G/H/I shader source
   contracts for shadows/water lobes/GI/LOD normals/bounds/final field and
   emission; J CPU microbenchmarks). The universal SDF CPU test
   `tests/universal_sdf_test.cpp` (144 checks) validates repetition/wrapped-hash
   periodicity, negative-coordinate safety, bounded 3x3x3 pebble equivalence to
   brute force, volumetric shell zero sets, conservative stepping and quality
   presets; `tests/sdf_lipschitz_gpu_test.cpp` dispatches
   `ProceduralSdfValidation.comp` and `SnowValidation.comp` on the GPU and
   checks actual finite-difference gradients against the declared conservative
   bounds for all 113 profiles and the snow layer.
   `scripts/test_procedural_materials.sh` compiles/runs both CPU tests before
   the GPU suite. Measured CPU microbenchmark (g++ -O2, reference machine):
   profile packing 0.186–0.195 µs/profile, 4-layer multi-scale detail
   0.334–0.341 µs/eval (single layer 0.143–0.145), central-difference normal
   proxy 2.02–2.06 µs/hit (single layer 0.61). Shader syntax verified with
   `glslc --target-env=vulkan1.3 -Ishaders/includes` for generator compute
   stages, both validation shaders and octree trace/telemetry/virtual/shade/
   water-shade variants including flat/compressed/procedural macros; procedural
   trace SPIR-V 686,812 B (< 740,000 B guard), flat trace 561,816 B (< 600,000 B
   guard), no -O as in the Makefile.
2. Headless Test scene loaded vs procedural brick (`base 57`) in the default Cube:
   both load once, validation clean, screenshots differ; the flat trace SPIR-V
   size guard passes; loaded-only stays `trace=flat shade=flat` and never
   requests or builds procedural modules, while procedural Minimal flat queues
   the procedural shading job asynchronously and selects
   `trace=flat shade=procedural` once its handle is published (live 3D shading
   with the fast flat march; a cold compile no longer hangs `preRenderPass`).
   The headless logs also assert the material-picker thumbnail pass ran
   (`[ProceduralMaterials] thumbnails refreshed bases=113 size=64`) and that a
   live profile edit refreshed it again.
   `scripts/bench_procedural_testshape.sh` additionally runs the eight-case
   loaded/procedural × default/fullscreen × Minimal-flat/`VULKAN_DISPLACEMENT=1`
   TestShape matrix with trace/GPU budgets and variant assertions.
3. Live brick parameter edit: no scene rebuild, regenerate ≥2 times via the
   throttled pump.
4. Multi-material Grass/Sand Sphere: procedural entry A + loaded entry B
   through the explicit mixer, validation clean.
5. One representative of all 13 families generated on the GPU.
6. All 113 source textures generated on the GPU including cache eviction.
7. Dynamic Materials scene: procedural LandBrush base 255, all Material Group
   variations generated (≥33 including startup base 0), Open World root budget
   reused, validation clean.

Other env hooks: `VULKAN_DISABLE_PROCEDURAL_SHADING=1` (explicit compatibility fallback: keeps the procedural geometry trace/displacement but skips queueing the live procedural shading module and binds the flat shading module with baked texture layers; on RADV Mesa 25.2.8 the normal Football Stadium live path automatically uses the compact live-stadium module instead, while this switch remains available for diagnostics/other drivers), `VULKAN_PROCEDURAL_WATER=1` (opt-in full procedural water-only secondary shading variant; default uses the flat water module with baked procedural fallback), `VULKAN_PROCEDURAL_TEST_EDIT=brick|color|group|all_families|all_bases|preview|resolution`,
`VULKAN_PROCEDURAL_STATS` (state summary logging), `VULKAN_SDF_MATERIALS_TEST=0..8` /
`VULKAN_SDF_MATERIAL_SCENE=1` (dedicated SDF Materials scene), `VULKAN_SDF_QUALITY=performance|balanced|high|ultra`
(procedural SDF quality preset override) and `VULKAN_GENERATE_SCENE=sdf-materials|sdf`.
`scripts/bench_sdf_materials.sh` measures representative pads and all four quality presets
with `VULKAN_BENCH_REPORT=1` and writes `logs/sdf_materials_bench/results.csv`.

Representative measurements (AMD RADV Rembrandt, 1024², debug build,
timestamps quantized to ~0.5–1 ms): one 113-family texture generation runs
surface+normal in ~1–7 ms GPU / ~5–10 ms CPU; all 113 bases generate cleanly in
one run (with 70 cache evictions since 43 slots < 113). The 33 Dynamic
Materials group generations complete cleanly before the scene build. Memory:
array allocation 158 layers × 5 maps = 4213 MiB at 1024² with mip chain
(baseline 148 layers = 3947 MiB; the 10 extra reserve layers add ~267 MiB,
while 33 mixer layers are reused rather than added), generator scratch = 16 MiB RGBA32F intermediate +
4 MiB shared preview + 3.95 MiB 64x64x253 thumbnail array; the picker thumbnail
pass is one compute dispatch on first Test-scene request and after settled
profile edits (immediately presented as sampled-image ImGui descriptors).

### Known limitations

* Procedural defaults are authored procedural approximations of each loaded
  source texture (3D SDF geometry class, palette, scale and surface response),
  not pixel-identical copies; every profile remains editable.
* Procedural profiles are app-global per base material and persist in the
  versioned app-level `procedural_materials.bin` file (magic `PROCPRO1`, v2)
  loaded after generator initialization and saved on shutdown; a `.scene`
  bundle V6 additionally persists the appended `ProceduralSdfSettings` quality
  block and keeps its brushIndex (with/without MSB), resolving to the
  regenerated procedural counterpart. Older V1–V5 bundles stay readable with
  safe defaults for appended fields.
* An opt-in experimental Shared Virtual SDF Octree (`docs/specs/virtual_sdf_octree.md`)
  can cache conservative procedural SDF intervals in a temporary spatial
  hierarchy and a per-frame-slot GPU hash cache; it defaults off, keeps the
  exact march as the leaf fallback and does not change the procedural material
  evaluator or the 113 profile contracts.
* The live procedural path is a true 3D SDF CSG volume evaluated per march
  sample and per shaded contribution; the five texture arrays remain a baked
  z=0.5 slice generated from the same 3D evaluator for preview and fallback
  when the live 3D path or global displacement is disabled. Material solid and
  gap components are combined with the base terrain through real union/carve
  CSG inside a bounded shell `|d_base| <= R`; the shell bound is what keeps
  the periodic 3D material from filling empty space away from the surface.
  Components therefore protrude, carve, overhang at their own SDF boundaries
  and change silhouettes/shadows; there is no implicit inverse-height mapping
  or screen-space POM.
* Procedural water is a shading film/puddle response (puddle mask,
  roughness, AO lift, normal flattening, reflection-strength boost), not a
  separate ray-marched water volume; Snow remains a volumetric shell integrated
  into `rmFieldEx()` with thickness/orientation/wind/compaction.
* Live 3D CSG field evaluation costs more than a baked texture fetch because
  the material volume and shell composition are evaluated per sample; structural
  geometry uses cheap analytic periodic waves, geometry-only trace variants,
  quality presets and conservative 8-corner Empty/Solid child skipping.
  Conservative Lipschitz stepping can require more steps near steep cracks and
  micro-detail; `Settings::proceduralSdf` quality presets filter micro-detail
  and shading fBm while keeping repetition positions and SDF geometry. Shading
  additionally applies per-sample distance LOD: `procNoiseOctaveBudget` fades
  octaves continuously across the Nyquist band for the legacy, GPU graph and
  Lab shading paths (`procEvaluateMaterial3DLod`, `procGraphEvaluateStudioLod`,
  `procEvaluateLabSampleLod`) without moving lattice positions, seeds or the
  marched geometry. Debug view 109 shows the per-sample LOD (red), geometry
  detail (green) and octave count (blue).
* The legacy Angular UV mapping keeps its spherical coordinates for shading,
  but height displacement is now regularized and bounded: it is faded to zero
  inside a sine-latitude pole cap (`TEXTURE_ANGULAR_POLE_S0..S1`), the
  conservative height-displacement bound includes the finite spherical UV
  gradient and pole-fade derivative, and the march clamps to the angular
  `atan(d.z,d.x)` branch cut (`textureMappingAngularBranchCutDistance`). The
  raster TES uses the same pole weight; the procedural SDF material paths and
  secondary SDF patterns have no such singularity.
* The world-space 3D field uses the per-vertex UV scale multiplied by the
  profile coordinate frequency (`coordinateFrequency`; signed `lipParams.z`
  selects world/local) as its tile frequency (isotropic in metres); changing
  either scale changes the physical feature size, bounds and relief wavelength
  consistently with the loaded texture path. Local space is a rigid material
  frame (`coordinateOrigin`, `coordinateYawDeg`), still continuous across
  octree cells. Surface mapping is preserved for loaded textures/snow and
  raster displacement, while procedural 3D coordinates are coherent across
  charts.
* Expanded subtype profiles are extended family defaults + per-material
  recipeA..D parameter blocks, not new asset textures: the five texture arrays
  and 113 source profiles/caches are unchanged. `displacementInfluence`
  couples Lab geometry contribution weights (`w^(1+influence)`, always <= w so
  the conservative bound holds); ordinary single-material brushes have weight
  1 and are unaffected. The live octree base path uses the Graph interpreter
  (`definitionGraphs`) plus shared `Proc3Displacement`/`Proc3SubtypeDetail`/
  `Proc3Appearance` injection; legacy per-material recipe files are used by
  generator bakes/previews, validation and fallback. The pre-existing unowned
  GPU type header comment in `shaders/types/ProceduralTextureParamsGpu.glsl`
  still calls `lipParams.z/w` reserved although packing and shaders now use
  them; layout/offsets are unchanged.
* The octree final-field normal uses six final-field samples per accepted hit
  (plus fallback retry/telemetry when debug displacement views are active),
  and legacy height normal uses the same central helper; benchmark and GPU
  validation for real frames remain with the main integration agent.
* The 43-slot cache fits all 32 Material Group variations plus up to 11 direct
  textures. Dedicated stadium bases (199--252) are protected from LRU eviction:
  the 43 active stadium bases fit simultaneously, and overflow fails loudly
  instead of silently evicting a stadium base or falling back to cache layer 0.
  Source procedural bases still LRU-evict and fall back to their loaded layers.
* The existing five-map channel set is preserved: no separate metallic or
  specular map exists; shininess/metallic/gloss modulate the roughness map and
  existing engine shading.
* Preview is a fixed-light GPU composite of the actual generated maps, not the
  live scene lighting.
* The 128-bit baked grass-blade mask is indexed by base material, so procedural
  grass brushes (MSB set) now seed blades using their base index; group
  vegetation rules remain keyed to the existing groups.


## Procedural Texture Lab composition integration

The Procedural Texture Lab (`docs/specs/procedural_texture_lab.md`) builds arbitrary multi-material compositions from the same catalogue/settings/evaluator without adding a second procedural architecture. The reserved lab brush (`makeLabBrush()`, MSB | base 253; 254/255 remain Normal/Land brush sentinels) routes through `ProceduralMaterialScene.glsl` to `ProceduralTextureLab.glsl`, which evaluates up to `maxActiveMaterials` active entries packed into the fixed 215776-byte GPU composition/graph table at set 0 binding 46 (2816-byte composition base + 113 definition graphs + 8 live entry graphs) (`src/geometry/procedural/gpu_types/ProceduralLabGpuTable.hpp`). Geometry sums every active entry's weighted real 3D SDF relief field in the raymarcher; shading evaluates every active entry with `procEvaluateMaterial3D()` and blends albedo/roughness/metallic/AO/water/wet/relief/component weights plus an explicit background record. `Proc3Sample`/`CornerMix` now carry an explicit metallic channel, and debug ids 129–133 were appended for the Lab preview views. `ProceduralMaterialGenerator::setActiveLabComposition()` includes the lab brush in active procedural/SDF gates and relief bounds without touching the 113 base profiles or cache slots. The existing flat/procedural wall is preserved; the procedural trace SPIR-V size guard is documented in `scripts/test_procedural_materials.sh` (600000 B flat / 740000 B procedural after the Graph/Surface Effects field-core update; measured 554388 B flat / 616156 B procedural) while the flat variant stays below its procedural counterpart. The generic Graph runtime is compiled in both variants; flat excludes only the legacy Proc3 evaluator/branches, and the full procedural solid module disables the compact geometry-aware indirect branch on RADV. The studio graph system and all 113 individual definitions are documented in [`procedural_sdf_studio.md`](procedural_sdf_studio.md).


## Football Stadium profiles (canonical slots 113--166; material bases 199--252)

The 113 source profiles 0--112 in `assets/materials/scene.vkprocedural` remain
unchanged. `assets/materials/stadium.vkprocedural` contains 54 authored
Football Stadium profiles in the same `vulkan-procedural` format at canonical
profile slots 113--166 (`kBaseSlot=113`, `kProfileCount=54`,
`kSlotCount=167`). Those integers are **profile authoring slots only**: the
engine material/brush table already uses 113--145 for the 33 terrain-mix
slots (`assets/materials/scene.vkmixers` targets 113--145), 146--151 for
paint/video/extra materials, 152--183 for explicit texture-mixer brushes and
184--198 for secondary-SDF patterns. The correction task therefore maps the 54
profiles one-to-one onto the existing unused material slots **199--252**
(`StadiumMaterialProfiles::kMaterialBase=199`,
`kMaterialSlotCount=54`, `kMaterialSlotLimit=253`); profile slot 113 maps to
material base 199, ..., profile slot 166 maps to material base 252. The
terrain-mix/video/texture-mixer slots are not modified.

`resetProceduralTextureSettings()` and `packProceduralTextureParameters()`
resolve stadium material bases 199--252 from the stadium document; the
288-byte `ProceduralTextureParamsGpu` layout, 113-entry source catalogue and
geometry-only trace contract are unchanged. The scene profile buffer has 253
records (`kBaseMaterialCount = kMaterialSlotLimit`), and for every stadium
base the CPU material index, packed `header.x`, GPU table index and material
table index are identical; `header.y/z/w` carry the authored family, subtype
and seed. `MaterialMixLibrary` leaves bases 199--252 in direct mode, so they
never expand through the terrain-mix hierarchy. The nine stadium `.vkmodel`
programs declare active material aliases over 43 distinct stadium material
bases (199--252, adding precast facade concrete base 200 and ceramic wall/floor
tile base 236 in addition to the previous 41), exactly fitting the enlarged
43-layer procedural cache (33 reused mixer/cache layers + 10 reserve layers).
Dedicated stadium bases are protected from LRU eviction in
`ProceduralMaterialActivation::assignBase()`; the reserve has no silent
overflow path.

`ProceduralMaterialGenerator::publishMapping()` publishes the generated cache
layer to `brushMap[4096 + base]` for every valid base and, only for the
dedicated stadium material bases 199--252, also to the low `brushMap[base]`
fallback slot. Low entries 113--198 stay owned by terrain mixers, paint/video/
extra materials and texture-mixer brushes. Source base layers remain
unmodified. `SceneMaterialTable.cpp` applies stadium optical properties only
to material bases 199--252; slots 113--198 keep their existing properties.
The stadium grass-mask override uses dedicated grass material bases 229/230
(profile slots 143/144) and compares the MSB-stripped base in the vegetation
sampler.

The category dispatcher uses `proc3StadiumProfileId()` (`Proc3Math.glsl`,
material base 199..252 -> profile ID 113..166): masonry concrete profiles
113--116 use the refined architectural `Rough_Concrete`/`Cracked_Concrete`
formwork/seam/aggregate recipe (no periodic chevron waves) and profile 117 uses
`Pavement_006`; metal profiles 123/124/156 use `Stadium_Brushed_Metal`, 127
uses `Stadium_Acrylic_Roof` (large polycarbonate panels, no oval/rivet motif)
and LED profiles 133/162--166 use `Stadium_LED_Module` (dark matte module grid);
coating profiles 125/126/128/134/145 use `Stadium_Smooth_Coating`, 129--132 and
152 use `Stadium_Paint_Render` (matte paint/render with pre-light HSV pigment),
148/158--161 use `Stadium_Fabric_Weave`, 155 uses `Stadium_Net_Fibre`, 151 uses
`Stadium_Floor_Terrazzo` (large-format terrazzo/linoleum) and 153 uses
`Stadium_Ceiling_Panel` (modular acoustic ceiling); ceramic profile 150 uses
the refined `Worn_Ceramic` tile grid. Profiles 123/124/156 are authored in the
Metal family. `Proc3Stadium.glsl` adds
material-specific microgeometry, geometry-aware weathering
(`surfaceRuntime.y/z/w` packed from optional
`sceneConfiguration.proceduralWeathering`), optical clamps and LED emission on
the live procedural shading path. `Proc3Stadium.glsl` is compiled out of flat
(`OCTREE_NO_PROCEDURAL_SDF`) and geometry-only builds. The shared solid shading
path carries the STADIUM-MAT-03 energy-conserving dielectric/metal specular
lobe (`EnergySpecular.glsl`) and pre-light albedo HSV pigment
(`applyHsvPigment` in `Hsv.glsl`), so the full/flat SPIR-V hashes differ from
the pre-task baseline; the new hashes and reproducibility gate are recorded
in the implementation report and `scripts/test_stadium_live_procedural_pipeline.sh`. `ProcGraphCommon.glsl` and `ProceduralMaterialScene.glsl`
bounds-check every `definitionGraphs[113]` / `entryGraphs[8]` lookup; under
`OCTREE_NO_LEGACY_PROCEDURAL` graph-less stadium brushes fall back to their
generated cache layer in `MaterialMixSample.glsl` instead of returning a
neutral sample. For Football Stadium on RADV Mesa 25.2.8 the compact
live-stadium module (`OctreeRaymarchShadeStadium.frag.spv`, about 1.37 MB)
keeps live `Proc3Stadium` microgeometry/weathering/optical/LED evaluation via
`proc3ApplyStadiumLiveOverlay` over that cache layer (now with full authored
metal metallic and per-profile coordinate frequency scaling of the base cache)
and compiles below the driver failure; unaffected drivers/scenes keep the full
module. The live
validation evidence, day/night captures, probe logs and remaining limitations
are recorded in `docs/live_procedural_shading_radv_crash_isolation.tex` and
`logs/stadium-live-procedural-validation/`; the previous flat-compatibility
captures remain under `logs/stadium-material-correction/`.
