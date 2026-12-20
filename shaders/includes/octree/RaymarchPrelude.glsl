// ── Octree SDF raymarch: shared state and traversal helpers ───────────────
//
// Included by the octree fragment entry points so the traversal, the two
// shading passes and the march-telemetry debug module all execute the SAME
// field, hit resolution and shadow-march code:
//
//   OctreeRaymarchTrace.frag      pass 1: march -> per-pixel hit record,
//                                 depth and visibility-map state
//   OctreeRaymarchShade.frag      pass 2a: solid hit record -> solid colour
//   OctreeRaymarchWaterShade.frag pass 2b: water hit record -> water colour
//   OctreeRaymarchTelemetry.frag  march-only displacement debug views
//
// OctreeRaymarch.frag is the dormant pre-split monolith: it is not built and
// not loaded. There is no full-shading fallback in the runtime.
//
// This header owns everything the passes need: bindings/push constants, the
// shared fragment globals, the node-table helpers, the primary march
// (rmTraversePrimary), the LOD-locked shadow march and the water-surface
// helper. Shading itself lives in RaymarchShadeBody.glsl.

#ifndef OCTREE_RAYMARCH_PRELUDE_GLSL
#define OCTREE_RAYMARCH_PRELUDE_GLSL

// ── Octree SDF raymarcher ───────────────────────────────────────────────────
// Optional SDF path (Settings: "Octree SDF Raymarch", selected in the Ray
// Marching widget): instead of drawing the tessellated chunks of each layer,
// this fullscreen pass marches the octree's stored corner SDFs for EVERY
// terrain layer (Solid and Water) and shades the nearest isosurface hit. Solid
// layers go through the same shadeSolidSurface() routine the raster path uses
// (src/geometry/materials/mapping, LOD-locked SDF shadows); Water layers use a
// water-surface shading branch (Snell-refracted lake bed + SDF mirror ray,
// composed with the raster surface's Fresnel/strength mix).
//
// The node table (src/geometry/octree/raymarch/OctreeRaymarchTable.hpp) stores SURFACE cells only,
// flattened breadth-first per enabled terrain layer. Each layer contributes one
// root entry with the root's conservative surface AABB; roots are sorted by
// AABB entry, marched front to back and each later march is clamped to the
// nearest hit so far. The nearest hit wins, so solid and water surfaces occlude
// each other correctly in one pass. Non-surface children are not stored: their
// SpaceType is packed in the parent so Empty children (all corners outside) and
// Solid children (all corners inside) are both skipped — by construction the
// unbumped isosurface cannot cross either. Only node-cap-pruned Surface
// children fall back to the parent's trilinear field. With tessellation
// displacement active the skip is suspended: the bump (below) can move the
// surface across a child border, so those children are sampled through the
// parent field to keep the marched surface continuous with the displaced
// raster triangles.
//
// Tessellation parity: the raster TES displaces every tessellated vertex along
// its smooth cell normal by (height - 0.5) * tessHeightScale. The march folds
// that offset into the field (f_bumped = f_base - disp), which moves the
// isosurface by exactly the same amount; both paths therefore show the same
// bumped terrain with the same material height maps/gates.
//
// Distance LOD: the table stores every Surface level down to the finest leaf
// lattice, but the march only descends while the current cell is larger than
// the screen-space target for the ray distance traveled. Past that point the
// cell's trilinear field is sampled directly, so distant rays skip several
// hierarchy levels instead of walking to lod 0. Near cells still reach the
// leaf lattice and the hit-time ring reconstruction keeps its full detail.
//
// Brush blending: a hit rebuilds the local Surface-Nets triangle (the four
// quadrant cells around the nearest crossing edge, deduped and owner-rotated
// exactly like OctreeTriangles.comp) and shades with up to three unique brush
// slots blended by barycentric weights — the same compression the raster TCS
// performs. Material transitions across cells are therefore smooth instead of
// snapping to the hit cell's brush.
//
// Surface hits are depth-tested and write gl_FragDepth, so the water pass, the
// composite and the droplet pass keep their existing solid-depth dependency.
// Misses discard (no color, no depth).
//
// Debug view: DEBUG_MODE_OCTREE_SDF_RAYMARCH bypasses shading and paints the
// hit with its owning layer's hue plus the leaf-cell lattice/refinement data,
// so the per-layer octree SDF structure can be inspected directly.

// The node-table interface (set=2 bindings) comes first so the table struct is
// visible before the shading includes below. SdfCell and the push-constant
// block come next because SurfaceMapping.glsl (included through TextureMapping)
// evaluates the same SDF field and needs the shared raymarch rootCount/mask.
#include "../../includes/octree/SdfCell.glsl"
#include "../../includes/octree/RaymarchTable.glsl"
#ifdef OCTREE_SDF_COMPRESSION
#include "../../includes/octree/SdfCompression.glsl"
#endif

layout(push_constant) uniform OctreeRaymarchPush {
    vec4 viewport;
    uint rootCount;
    uint tableVersion;
    uint nodeCount;
    uint flags;
    uint hiddenRootMask;
    uint primarySteps;
    float opacityThreshold;
    uint visibilityFlags;
    uint opacityLayers;
    float visibilityWeightEpsilon;
    // Unified ray transport A/B flags + bounded-medium/contribution controls
    // (RayTransport.glsl). 72 B total; scalar pushes, 4 B aligned.
    uint transportFlags;
    uint transportMediumSteps;
    float transportContributionEpsilon;
    uint primaryRootMask;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
    // Shared Virtual SDF Octree runtime controls (SVSO experimental trace).
    // Only the separate virtual trace module declares these fields; the normal
    // flat/procedural trace and telemetry push blocks remain 72 B, and the
    // renderer pipeline layout's 104 B range safely covers both. 104 B fits the
    // 128 B minimum push-constant budget.
    uint virtualFlags;        // bit0 local, bit1 shared cache, bit2 stats
    uint virtualMaxDepth;     // 1..6 virtual subdivision levels below the node
    uint virtualMaxNodes;     // per-ray virtual node visit budget
    float virtualMinCellSize; // world-space minimum virtual cell edge (0 = none)
    uint virtualStrategy;     // low2 sampling mode, bit2 parent interval reuse
    uint virtualTableRevHi;   // high 32 bits of the octree table revision
    uint virtualMaterialRevLo; // low 32 bits of material/lab/transform revision
    uint virtualMaterialRevHi; // high 32 bits of that revision
#endif
} pc;

#include "../../includes/Locations.glsl"
#include "../../includes/SceneBindings.glsl"

#include "../../includes/weather/Gerstner.glsl"
#include "../../includes/weather/WaterFoam.glsl"
#include "../../includes/DebugModes.glsl"
#include "../../includes/Textures.glsl"
// Set=1 binding 0: brush SDF description. shadeSolidSurface() evaluates it for
// PAINT/REMOVE tinting, exactly like the raster solid shader.
#include "../../includes/brush/BrushSdf.glsl"

#include "../../includes/Common.glsl"
#include "../../includes/solid/TangentBasis.glsl"
#include "../../includes/solid/Triplanar.glsl"
// Shared true-displacement field definition: camera and shadow rays evaluate
// the identical displaced field/materials. The field keeps the Triplanar
// height projection in the raymarch loop so the traversal module stays within
// RADV cold-compile bounds; surface-following algorithms route all shading
// material channels (including height/bump/normal) through the mapped frame.
#define OCTREE_NO_MAPPING_FIELD 1
#include "../../includes/octree/DisplacementField.glsl"
// Dynamic weather snow: field offset + coverage shared with SolidSurface.
#include "../../includes/weather/Snow.glsl"
#include "../../includes/Hsv.glsl"
// rmWaterSurface (below) samples the shared wind field. The raster path gets
// windSVF() transitively through SolidSurface -> Clouds; the shading body now
// owns that include, so the shared prelude pulls the wind field in directly.
// Perlin must precede it (perlinNoise3D) exactly as Clouds.glsl does.
#include "../../includes/weather/WindField.glsl"

// Screen-space reflection refinement (set 0, bindings 19/20) required by
// shadeSolidSurface(); reflections fall back to the procedural sky.
layout(set = 0, binding = 19) uniform sampler2D ssrColorTex;
layout(set = 0, binding = 20) uniform sampler2D ssrDepthTex;

// Unified transport policy helpers (pure arithmetic; no march call sites).
// Included before RayVisibility so rvmTestRay's contribution predicate uses
// the same epsilon rule as the shading layer chains.
#include "../../includes/octree/RayTransport.glsl"
#include "../../includes/RayVisibility.glsl"

// Per-frame root visibility gate for the impostor hand-off. A layer that owns
// a baked billboard asset keeps its (static) SDF resident in the node table:
// the octree is populated once, so switching between the real geometry and the
// impostor must not rebuild or re-upload the table. The CPU silences the root
// here while the billboards own the distance; every root loop below (camera,
// shadow, water-bed) consults this, so a hidden root contributes no hit and no
// occlusion. Root indices are bounded by RM_MAX_ROOTS (32, T7), so one 32-bit
// word still covers the whole root list exactly.
bool rmRootVisible(uint root) {
    return (pc.hiddenRootMask & (1u << root)) == 0u;
}

// Runtime optimization flags (mirrors OctreeRaymarchRenderer::kFlags*).
const uint RM_FLAG_ROOT_INTERVAL_REUSE = 1u;
const uint RM_FLAG_FAST_CHILD_EXIT = 2u;
const uint RM_FLAG_WATER_DISTANCE_CAPS = 4u;
const uint RM_FLAG_COARSE_LOD_CHILD_SKIP = 8u;
const uint RM_FLAG_BATCH_DESCENT = 16u;
const uint RM_FLAG_SHADOW_EXACT = 32u;
const uint RM_FLAG_PRIMARY_SKY_CLEAR = 64u;
const uint RM_FLAG_PRIMARY_FRUSTUM_MASK = 128u;
const uint RM_FLAG_CHILD_DISP_BOUNDS = 256u;
const uint RM_FLAG_ANCESTOR_STACK = 512u;

// Primary-camera-only root mask: unlike hiddenRootMask (which hides roots from
// shadows and reflections too), this only skips roots that cannot intersect
// any primary camera ray. Shadow/reflection/water-bed loops keep using
// rmRootVisible().
bool rmRootPrimaryVisible(uint root) {
    if (!rmRootVisible(root)) return false;
    if ((pc.flags & RM_FLAG_PRIMARY_FRUSTUM_MASK) != 0u &&
        (pc.primaryRootMask & (1u << root)) == 0u)
        return false;
    return true;
}

// Largest representable float below 1.0: accepted hits are clamped to this
// value so the cleared miss depth (exactly 1.0) remains a unique sentinel for
// the pinned-viewport depth rejection in the split shading pipelines.
const float RM_MAX_HIT_DEPTH = 0.9999999403953552;
float rmHitDepth(vec4 clip) {
    return (clip.w > 1.0e-6)
        ? min(clamp(clip.z / clip.w, 0.0, 1.0), RM_MAX_HIT_DEPTH)
        : RM_MAX_HIT_DEPTH;
}

// Traversal attribution counters, piggybacked on the opt-in visibility stats
// buffer (words 80..). With stats disabled the check is a uniform branch and
// no atomics issue. Indices must stay in sync with RaymarchVisibility stats.
const uint RM_COUNTER_ROOT_TESTS = 80u;
const uint RM_COUNTER_EARLY_ROOTS = 81u;
const uint RM_COUNTER_ROOT_MARCHES = 82u;
const uint RM_COUNTER_NODE_VISITS = 83u;
const uint RM_COUNTER_LEAF_ITERS = 84u;
const uint RM_COUNTER_NONLEAF_ITERS = 85u;
const uint RM_COUNTER_FIELD_EVALS = 86u;
const uint RM_COUNTER_CARRY_HITS = 87u;
const uint RM_COUNTER_DISCARD_SKIPS = 88u;
const uint RM_COUNTER_HITS = 89u;
const uint RM_COUNTER_BISECT_EVALS = 90u;
const uint RM_COUNTER_WATER_SECONDARY = 91u;
const uint RM_COUNTER_RING_DESCENTS = 92u;
const uint RM_COUNTER_RING_CELLS = 93u;
const uint RM_COUNTER_RING_DUPLICATES = 94u;
const uint RM_COUNTER_MATERIAL_CLASSIFY = 95u;
const uint RM_COUNTER_GRADIENT_EVALS = 96u;
const uint RM_COUNTER_LOD_STOPS = 97u;
const uint RM_COUNTER_CHILD_SKIPS = 98u;
const uint RM_COUNTER_MAX_ITERS = 99u;
const uint RM_COUNTER_RAYS = 100u;

// Traversal attribution is compiled only into the telemetry diagnostics
// module (OCTREE_TRAVERSAL_STATS): the production trace/shade paths keep the
// original zero-cost no-op call sites and shader size.
#ifdef OCTREE_TRAVERSAL_STATS
void rmCount(uint idx) {
    if (!rvmStatsEnabled()) return;
    if (idx < RV_STAT_BUFFER_UINTS) atomicAdd(rvmStats[idx], 1u);
}
void rmCountMax(uint idx, uint value) {
    if (!rvmStatsEnabled()) return;
    if (idx < RV_STAT_BUFFER_UINTS) atomicMax(rvmStats[idx], value);
}
#else
#define rmCount(idx)
#define rmCountMax(idx, value)
#endif

// Terrain shadows are ray marched from the same node table. Declared before
// the shared shading body, defined below once the march helpers exist.
#define SOLID_SHADOW_TRACE 1
float solidShadowTrace(vec3 p, vec3 n, vec3 l, uint rayClass,
                       float visibilityWeight, out int shadowHint);
// Finite-length variant used by point lights: the ray stops at maxT, so
// geometry beyond the light never occludes it.
float solidShadowTraceRange(vec3 p, vec3 n, vec3 l, float maxT,
                            uint rayClass, float visibilityWeight,
                            float softness, out int shadowHint);

// One-bounce diffuse GI. shadeSolidSurface() publishes the albedo / shading
// normal / ambient occlusion it actually used; the octree entry point applies
// the bounce term once, outside the shared shading body, so the large GI
// helper is not inlined into every shadeSolidSurface() call site (primary,
// water bed and water reflection) — that duplication dominated the octree
// pipeline's cold compile memory. The raster solid shader does not define the
// macro and has no scene march. The traversal-only and march-telemetry
// shaders define OCTREE_NO_DIFFUSE_GI and compile the whole feature out.
#ifndef OCTREE_NO_DIFFUSE_GI
#define SOLID_INDIRECT_DIFFUSE 1
vec3 solidIndirectDiffuse(vec3 p, vec3 n, vec3 albedo, float ao);
vec3 fragIndirectAlbedo = vec3(0.0);
vec3 fragIndirectNormal = vec3(0.0, 1.0, 0.0);
float fragIndirectAO = 1.0;
#endif

// ── Fragment globals consumed by shadeSolidSurface() ───────────────────────
// The raster path fills these from tessellation varyings; a raymarched hit has
// no vertex stage, so the march result fills them instead. Same names/types as
// SolidRenderer.frag's inputs so the shared shading body compiles unchanged.
vec2 fragUV;
// Per-slot corner UV scales (no cross-term blending before projection).
vec2 fragUVScale0;
vec2 fragUVScale1;
vec2 fragUVScale2;
vec3 fragNormal;
vec3 fragPosWorld;
ivec3 fragTexIndices;
ivec3 fragTextureTypes;
vec3 fragPosWorldNotDisplaced;
vec3 fragTexWeights;
vec3 fragHSV;
vec3 fragSharpNormal;
vec3 fragTessLevel;
// Displacement SDF ambient occlusion (1 = open). SolidSurface multiplies it
// with the material AO texture; the raster-only path leaves it at 1.
float fragSdfAO = 1.0;
// True while solidShadowTrace marches: the shadow ray evaluates the base
// terrain field without the dynamic snow offset. Snow is a thin positive
// shell on top of the base surface; tracing that shell from a snow-surface
// origin produces cell-shaped false self-shadowing at coarse inherited LODs.
// Large-scale terrain shadows still come from the base field.
bool rmShadowFieldPass = false;
// Conservative |displacement| bound of the shaded hit (world units), used by
// the shadow-ray bias and debug views.
float fragDisplacementBound = 0.0;
// Additional world-space SDF shadow-origin bias for a secondary-SDF CSG hit.
// The CSG field is not a unit-distance field, so its hit-epsilon shell is
// wider than the node-scaled bias in world units; this clears it.
float fragShadowBias = 0.0;
// Dynamic snow albedo coverage. -1 defers evaluation to shadeSolidSurface(),
// which uses the smooth screen-space geometric normal for both the raster and
// raymarch paths. Precomputing it here from the per-cell hit normal made the
// slope gate switch whole octree cells at seams (a visible snow grid).
float fragSnowCoverage = -1.0;
#define FRAG_SNOW_COVERAGE_DECLARED 1
// Remaining primary-ray transmittance for the solid layer currently being
// shaded (1 = first/only layer) and the material opacity sampled by
// shadeSolidSurface(). The visibility tests inside the light/GI loops use
// these to compute the layer's actual visible contribution weight.
float rmLayerRemainingT = 1.0;
float rmShadeOpacity = 1.0;

// Global toggles (same as SolidRenderer.frag).
bool roughnessEnabled = (ubo.roughnessEnabled != 0u);
bool aoEnabled = (ubo.ambientOcclusionEnabled != 0u);

// LandBrush / NormalBrush material resolver. SdfCell was included above before
// the src/geometry/mapping/TextureMapping includes so SurfaceMapping.glsl sees the same
// analytic cell normal helpers.
#include "../../includes/octree/LandBrush.glsl"
// Material + Lipschitz helpers shared with the once-per-revision payload pass
// (OctreeDerive.comp): the cached payload and this fallback use one rule.
#include "../../includes/octree/RaymarchMaterial.glsl"

// Solid surface shading (extracted): writes outColor; debug branches return.
// Declared in RaymarchShadeBody.glsl together with outColor, so the
// traversal-only entry point (OctreeRaymarchTrace.frag) never compiles it.

const int RAYMARCH_DISCARD_BRUSH = RM_MATERIAL_DISCARD;
// Grazing rays through the depth-12 terrain leaf lattice can need ~800
// iteration steps (descent + empty/solid skips) before reaching the surface;
// 320 left visible holes wherever the budget ran out. The cost is only paid by
// pixels that actually take that many steps.
//
// RM_MAX_STEPS is the DEFAULT budget: the renderer pushes the effective value
// in pc.primarySteps (VULKAN_PRIMARY_STEPS, clamped to
// [RM_PRIMARY_MIN_STEPS, RM_MAX_STEPS]), so the T1 step-budget A/B needs no
// shader edit. Default 1024 reproduces the historical march exactly.
const int RM_MAX_STEPS = 1024;
const int RM_PRIMARY_MIN_STEPS = 64;
// Safety factor eta in the conservative step dt <= eta * clearance / L,
// 0 < eta < 1. All primary, shadow, water-lobe and secondary marches use it.
const float RM_STEP_ETA = 0.98;
// ── Primary step-budget distance LOD (T1) ──────────────────────────────────
// The primary budget is not a single global cap: the measured 256-step A/B
// halved Test (60.25 -> 31.54 ms) but regressed Main (39.96 -> 49.03 ms), so
// the whole frame cannot pay one smaller number. The over-march map shows why:
// the near ground needs 8-40 steps, while the distant ridge/horizon band is
// what saturates the display clamp, and the sky is a pure miss.
//
// This LOD therefore scales the budget per ROOT INTERVAL with the distance at
// which the camera ray enters that root's rejection box:
//   * entered at or before RM_PRIMARY_LOD_FULL_DIST  -> pc.primarySteps, i.e.
//     the exact pre-T1 march (near roots stay bit-for-bit);
//   * entered at or beyond RM_PRIMARY_LOD_FAR_DIST   -> half the budget,
//     never below RM_PRIMARY_LOD_MIN_STEPS;
//   * in between -> linear ramp (ceil, so the boundary loses no step at all).
//
// The floor is the measured-safe rate, not a guess: the 512-step A/B is within
// noise of 1024 on both Main (39.68 vs 39.96 ms) and Test (60.30 vs 60.25 ms),
// which means the reference scenes already terminate those rays well inside
// 512 steps, so the far hit records survive. The rule can only reduce the
// budget of a root that is far away; it never raises the A/B knob, so a
// VULKAN_PRIMARY_STEPS run at or below 512 is unchanged. This is the T1
// measurement gate for the orchestrator: pixel-diff Main default, Main cork
// and Test against the 1024-step baseline.
const float RM_PRIMARY_LOD_FULL_DIST = 300.0;  // m, root entry: full budget
const float RM_PRIMARY_LOD_FAR_DIST = 3000.0;  // m, root entry: floor reached
const int RM_PRIMARY_LOD_MIN_STEPS = 512;      // far floor (= measured-safe rate)
// Displaced-band rays are bounded more tightly: the field is no longer a
// distance field inside the band, and a grazing ray can otherwise spend the
// whole 1024-step budget per pixel. 512 is enough for the reference scenes at
// 1–4 px steps; unresolved rays discard instead of tripping the GPU watchdog.
// This is a cap on the primary budget, not a separate knob: an A/B below 512
// also bounds the displaced roots, and the shadow march keeps its own budget.
const int RM_DISPLACEMENT_STEPS = 512;
// Secondary rays do not need primary-ray precision: the water bed/reflection
// and sun-shadow traces use a smaller budget so a grazing displaced-band ray
// cannot burn the same worst case as the camera per pixel.
const int RM_SECONDARY_STEPS = 512;
const int RM_SHADOW_STEPS = 256;
// The flattened table's stored depth is bounded by log2(rootLength/minSize).
// The inland-water layer roots at 1,048,576 m (the Atlantic slab must contain
// the 480 km ocean square) and stamps 8 m leaves, i.e. 17 levels; Lisbon's
// 200 km water root plus a carved 8 m river reaches 15. 16 was measured before
// those layers existed and silently clamped deeper descents to the parent
// field, which flattened water bodies into large slabs and left the carved
// terrain unreachable. 24 keeps margin over the current maximum.
const int RM_MAX_STACK = 24;
// Root-interval sort budget (T7). Lisbon published exactly 16 roots at the old
// limit, i.e. zero headroom for one more landmark, while the node table still
// had 42.7% free. 32 doubles the root slots and still fits the one 32-bit
// hiddenRootMask. The renderer's SHADER_MAX_ROOTS must match this value: it is
// the publish gate, so a table with more roots is refused here as well.
// Costs one extra vec3 per slot in the per-invocation interval array, which is
// only touched by the primary, shadow and water-bed root lists. Roots past this
// budget keep the unsorted fallback loop.
const int RM_MAX_ROOTS = 32;
// Distance-scaled shadow-step budget (R2). The shadow march advances at most
// one stored cell per iteration, so a ray that can only travel `L` inside the
// scene and samples the inherited `lodCell` needs about L / lodCell iterations;
// the descent margin covers the hierarchy walk (one push and one pop per level,
// worst case the measured stored depth 12) plus the bias/nudge retries.
// The floor keeps the near cells -- the ones whose contact shadows the budget
// matters for -- at a usable sampling density. This is only a budget: the cell
// size itself (the LOD contract) is still `lodCell`, and ubo.shadowMaxSteps
// remains the hard safety cap.
const int RM_SHADOW_MIN_STEPS = 16;
const int RM_SHADOW_DESCENT_MARGIN = 2 * RM_MAX_STACK;
const int RM_BISECT_STEPS = 7;
// Safeguarded secant/bisection refinement budget for a bracketed crossing.
// The loop exits on the residual/width test, so the count is a hard safety
// cap rather than a fixed amount of work.
const int RM_REFINE_STEPS = 16;

// Invocation-local debug telemetry (debug views and tests). The march keeps
// these for the nearest accepted hit; they cost one register each and no
// extra work outside the debug views.
//
// rmDebugIterations is also the ONE telemetry value that crosses the split:
// OctreeRaymarchTrace.frag writes it into the hit record's meta.w channel and
// OctreeRaymarchShade.frag restores it, so the primary-step heat view can run
// the split pair (needsMarchTelemetry() stays unchanged). The other counters
// are march-local and use the march-only telemetry pipeline.
int rmDebugIterations = 0;
float rmDebugStep = 0.0;
float rmDebugResidual = 0.0;
float rmDebugDisplacement = 0.0;
float rmDebugBound = 0.0;
int rmDebugRefineIters = 0;
int rmDebugShadowSteps = 0;
float rmDebugShadowT = 0.0;
// Effective LOD (octree cell edge length) of the surface hit currently being
// shaded. Every shadow ray started from that hit inherits this exact value and
// may never choose another one from ray distance, screen error or traversal
// heuristics. Set by the camera march / secondary-hit shading before
// shadeSolidSurface() runs.
float rmInheritedLodSize = 1.0;
// Height-texture mip level of the most recent rmBaseFieldExLip() sample.
// Invocation-local: rmHitAllowed() -> rmDisplacedNormal() runs immediately
// after a field sample of the same node and reuses this level so the hit
// normal evaluates the identical cell-scale height mip as the marched field
// without repeating the texture-size/log computation.
float rmFieldDisplacementLod = 0.0;
#ifdef OCTREE_SDF_COMPRESSION
float rmPixelWorldSize(float t);
// Renderer root whose field is being sampled. Set by the primary/shadow/
// indirect marches and by the shading root wrappers; 0xFFFFFFFF disables the
// compressed field override so the original node table is authoritative.
uint rmCompressedRoot = 0xFFFFFFFFu;
// True when the bound compressed scene table supplies field values for the
// current root/point. View 0 (OriginalOctree) deliberately keeps the exact
// original-node field for A/B comparison.
bool rmCompressedEvaluate(vec3 p, out float value, out float errorBound,
                          out float lipBound, out uint instanceId) {
    value = 1.0e30;
    errorBound = 0.0;
    lipBound = 1.0;
    instanceId = 0u;
    if (rmCompressedRoot == 0xFFFFFFFFu || !scCompressedFieldEnabled())
        return false;
    const float pixelWorld = rmPixelWorldSize(length(p - ubo.viewPosition));
    return scEvaluateSceneRoot(rmCompressedRoot, p, pixelWorld, value,
                               lipBound, errorBound, instanceId);
}
#endif
// Shadow-ray diagnostics (debug views only; no effect on the visibility term).
int rmShadowDebugMissingLod = 0;
int rmShadowDebugLodMismatch = 0;
float rmShadowDebugPrimaryLod = 0.0;

// World size of one pixel at distance t. viewProjection[1][1] holds
// 1/tan(fovy/2) and pc.viewport is the solid target extent in pixels.
float rmPixelWorldSize(float t) {
    float pixelAngle = 2.0 / max(abs(ubo.viewProjection[1][1]) * max(pc.viewport.y, 1.0), 1e-6);
    return max(t, 0.0) * pixelAngle;
}

// Distance-adaptive hit tolerance. The node epsilon is the base floor; with a
// screen-space tolerance enabled the band widens with the world size of one
// pixel at the sample distance, so distant and grazing rays stop as soon as
// the crossing is sub-pixel instead of over-resolving it.
float rmHitEpsilon(float nodeSize, float t) {
    float eps = max(nodeSize * 2.0e-3, 1.0e-4);
    float px = ubo.raymarchScreenEps;
    if (px <= 0.0) return eps;
    return max(eps, px * rmPixelWorldSize(t));
}

// Distance-adaptive octree LOD: the smallest cell worth descending into for a
// sample at distance t. The table stores the full Surface hierarchy down to
// the finest leaf lattice; walking every level is expensive and unnecessary
// once a cell covers only a few pixels. Past this target the march samples the
// current node's parent-like trilinear field instead of its stored children.
// Eight pixels keeps near cells at leaf detail while cutting the distant node
// count by several hierarchy levels. ubo.raymarchLodPixels overrides it at
// runtime (RaymarchWidget terrain section): larger = the march coarsens
// closer, smaller = it keeps leaf detail further out.
const float RM_LOD_CELL_PIXELS = 8.0;
float rmLodCellSize(float t) {
    float pixels = ubo.raymarchLodPixels > 0.0 ? ubo.raymarchLodPixels
                                               : RM_LOD_CELL_PIXELS;
    return max(rmPixelWorldSize(t) * pixels, 1.0e-4);
}

// Water layers hold thin prisms (one 8 m stamp tile tall for rivers), and a
// coarse LOD cell samples straight over them: with the solid target a river
// breaks into a chain of dots a couple of kilometres out. Water roots keep a
// finer screen-space target so the slab is still crossed; their trees are
// shallow (the ocean leaf is 2 km) and cover little screen area, so the extra
// node visits are cheap.
const float RM_WATER_LOD_SCALE = 0.25;

// Hit-time ring gate (R3). The march stops descending at the first cell no
// larger than rmLodCellSize(t), i.e. a cell covering at most the 8-pixel
// screen-space target, and that coarsened cell is the one that shades the hit.
// The finer Surface-Nets ring under it can only redistribute material / normal
// detail inside the same few pixels, so rmResolveHitShading() skips the
// descent and uses the cell's stored payload instead. The factor is a fidelity
// knob: 1.0 is exactly the march's own stop test (largest win, cell-sized
// material/normal snapping on distant terrain), 0.5 only gates hits whose cell
// is half the footprint (measured: two thirds of the win, ~1/255 mean image
// delta), 0.0 disables the gate.
const float RM_RING_LOD_FACTOR = 0.5;

vec3 rmCellCenter(uint id) {
    return rmNodeMin(id) + vec3(0.5 * rmNodeSize(id));
}

// Resolve a node's shading material at its cell centre. The classifier itself
// lives in RaymarchMaterial.glsl so OctreeDerive.comp resolves the identical
// index into meta.x. Only sentinel (LAND/NORMAL) brushes need the classifier.
// The no-fallback variant compiles this classifier out.
#ifndef OCTREE_NO_FALLBACK
int rmResolveMaterialAt(uint id) {
    int raw = rmNodes[id].meta.z;
    const int base = brushBaseIndex(raw);
    if (base != LAND_BRUSH_INDEX && base != NORMAL_BRUSH) return raw;

    rmCount(RM_COUNTER_MATERIAL_CLASSIFY);
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
    vec3 mn = rmNodeMin(id);
    float sz = rmNodeSize(id);
    vec3 center = rmCellCenter(id);
    vec3 n = sdfCellNormal(sdf, mn, sz, center);
    return rmResolveMaterialAtCorners(raw, center, n);
}
#endif

// Final material of a node, bit-for-bit the OctreeTriangles.comp
// nodeResolvedBrush() + writeVertexOnce() rule. A LAND cell that classifies as
// underground is still meshed by the raster path and its vertex payload
// substitutes the steep-terrain material, so the raymarch does the same instead
// of discarding the hit. DISCARD_BRUSH (-1) from a NORMAL/unpainted cell means
// "no surface here".
int rmResolvedBrush(uint id) {
    // Payload cache: OctreeDerive.comp already resolved the material into
    // meta.x once per revision. Only slots whose derive pass never ran (module
    // missing) or nodes without the flag take the centre classification below.
    if ((uint(rmNodes[id].meta.w) & RM_FLAG_PAYLOAD) != 0u) return rmNodes[id].meta.x;
    int raw = rmNodes[id].meta.z;
    if (brushBaseIndex(raw) != LAND_BRUSH_INDEX && brushBaseIndex(raw) != NORMAL_BRUSH) return raw;
#ifdef OCTREE_NO_FALLBACK
    // No classifier in this variant. A sentinel brush without a payload is a
    // precondition violation (the renderer only selects it when derive ran);
    // fall back to material 0 rather than an out-of-range sentinel index.
    return 0;
#else
    return rmResolveMaterialAt(id);
#endif
}

// Ring material lookup. The payload pass resolved the identical LandBrush /
// NormalBrush classifier result into meta.x, so the hit ring must not rerun the
// branchy Perlin classifier per quadrant cell. Cells without a payload (derive
// unavailable) keep the fragment-side centre classifier.
int rmRingMaterial(uint id) {
    if ((uint(rmNodes[id].meta.w) & RM_FLAG_PAYLOAD) != 0u) return rmNodes[id].meta.x;
#ifdef OCTREE_NO_FALLBACK
    int raw = rmNodes[id].meta.z;
    const int base = brushBaseIndex(raw);
    return (base == LAND_BRUSH_INDEX || base == NORMAL_BRUSH) ? 0 : raw;
#else
    return rmResolveMaterialAt(id);
#endif
}

vec3 rmNodeNormal(uint id, vec3 p) {
    rmCount(RM_COUNTER_GRADIENT_EVALS);
#ifdef OCTREE_SDF_COMPRESSION
    if (rmCompressedRoot != 0xFFFFFFFFu && scCompressedFieldEnabled()) {
        vec3 compressedNormal;
        const float pixelWorld = rmPixelWorldSize(length(p - ubo.viewPosition));
        if (scEvaluateSceneRootNormal(rmCompressedRoot, p, pixelWorld,
                                      compressedNormal))
            return compressedNormal;
    }
#endif
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
    return sdfCellNormal(sdf, rmNodeMin(id), rmNodeSize(id), p);
}

// Per-invocation material cache. rmResolvedBrush() may run the classifier and
// a cell gradient, so resolve it once per visited node instead of once per
// march step. GLSL globals here are invocation-local.
uint rmBrushNode = 0xFFFFFFFFu;
int rmBrushValue = RAYMARCH_DISCARD_BRUSH;
int rmCachedBrush(uint id) {
    if (id != rmBrushNode) {
        rmBrushNode = id;
        rmBrushValue = rmResolvedBrush(id);
    }
    return rmBrushValue;
}

// Far-plane exit of the child cell already containing `pn` (the ray origin
// nudged inside the cell). This is the cheap child-exit test used by the
// optional pc.flags fast-exit path and by interval merging; it has the same
// arithmetic as the far-plane half of rmRayBoxInv() when pn is inside the box.
// Defined above the hit-time ring helpers because the traversal-only trace
// compiles those out (OCTREE_TRACE_ONLY).
bool rmChildExitFast(vec3 pn, vec3 childMin, float childSize, vec3 rd,
                     vec3 invRd, out float c1) {
    c1 = 1.0e30;
    bool valid = true;
    bool haveAxis = false;
    if (abs(rd.x) > 1.0e-9) {
        float plane = rd.x > 0.0 ? childMin.x + childSize : childMin.x;
        float d = (plane - pn.x) * invRd.x;
        if (!(d > 0.0)) valid = false;
        else { c1 = min(c1, d); haveAxis = true; }
    }
    if (abs(rd.y) > 1.0e-9) {
        float plane = rd.y > 0.0 ? childMin.y + childSize : childMin.y;
        float d = (plane - pn.y) * invRd.y;
        if (!(d > 0.0)) valid = false;
        else { c1 = min(c1, d); haveAxis = true; }
    }
    if (abs(rd.z) > 1.0e-9) {
        float plane = rd.z > 0.0 ? childMin.z + childSize : childMin.z;
        float d = (plane - pn.z) * invRd.z;
        if (!(d > 0.0)) valid = false;
        else { c1 = min(c1, d); haveAxis = true; }
    }
    return valid && haveAxis;
}

// Child cell containing the ray at t + nudge (shared by primary/shadow descent
// and coarse-LOD child pruning; identical arithmetic/order to the inline code).
void rmChildCellAt(vec3 mn, float nodeSize, float t, vec3 ro, vec3 rd,
                   out float nudge, out float tn, out vec3 pn,
                   out float childSize, out vec3 childMin, out int slot) {
    nudge = max(nodeSize * 1.0e-5, 1.0e-4);
    tn = t + nudge;
    pn = ro + rd * tn;
    childSize = nodeSize * 0.5;
    vec3 local = (pn - mn) / max(nodeSize, 1e-8);
    ivec3 cell = clamp(ivec3(floor(local * 2.0)), ivec3(0), ivec3(1));
    slot = cell.x * 4 + cell.y * 2 + cell.z;
    childMin = mn + vec3(cell) * childSize;
}

// Shared child exit: cheap far-plane path when flagged, reference slab test
// otherwise. Returns false on a degenerate/behind result (caller advances a
// hair and retries, exactly like the pre-existing branches).
bool rmChildCellExit(vec3 pn, vec3 childMin, float childSize, vec3 rd,
                     vec3 invRd, bool fastExit, out float c1) {
    if (fastExit)
        return rmChildExitFast(pn, childMin, childSize, rd, invRd, c1);
    float c0;
    return rmRayBoxInv(childMin, childSize, pn, invRd, c0, c1) &&
           c1 > 0.0;
}

// Conservative Empty/Solid child skip under displacement. The base surface
// cannot cross a non-surface child when the displaced field F = base - disp
// keeps one sign over the whole child. The eight child-corner samples of the
// parent trilinear field bound its range over the child (multilinear
// interpolation); displacement can move the field by at most `dispBound`.
// Returns true only when the child is provably outside (Empty) or inside
// (Solid) for every displacement within the global bound, restoring
// empty-space skipping for displaced/procedural materials away from the
// surface.
bool rmCanSkipDisplacedChild(uint node, int childType, vec3 childMin,
                             float childSize, float dispBound,
                             float snowBound) {
    if (childType == RM_TYPE_SURFACE) return false;
    // Read the parent corners once and evaluate the eight child-corner
    // trilinear samples through rmTrilinearMix(). This runs on every skipped
    // Empty/Solid child, so the old local sdf array + rmTrilinearSdf path paid
    // finite-corner scratch-memory overhead on every empty-space step.
    const vec4 a = rmNodes[node].sdf0;
    const vec4 b = rmNodes[node].sdf1;
    if (!rmNodeCornersFinite(a, b)) return false;
    const vec3 mn = rmNodeMin(node);
    const float sz = max(rmNodeSize(node), 1.0e-8);
    // A multilinear field restricted to a subcube is the multilinear
    // interpolation of its values at the eight child corners, so its range is
    // bounded by the min/max of those corner samples. Child corners sit at
    // parent-local coordinates 0/0.5 or 0.5/1 on each axis.
    const vec3 l0 = clamp((childMin - mn) / sz, 0.0, 1.0);
    const vec3 l1 = clamp((childMin + vec3(childSize) - mn) / sz, 0.0, 1.0);
    float lo = 1.0e30;
    float hi = -1.0e30;
    for (int i = 0; i < 8; ++i) {
        const vec3 l = vec3((i & 4) != 0 ? l1.x : l0.x,
                            (i & 2) != 0 ? l1.y : l0.y,
                            (i & 1) != 0 ? l1.z : l0.z);
        const float v = rmTrilinearMix(a, b, l);
        lo = min(lo, v);
        hi = max(hi, v);
    }
    // Snow is a non-negative outer shell: F_snow = min(F, F - h) with
    // h in [0, snowBound]. Empty children must clear both the material
    // displacement and the snow shell (lo > disp + snow); Solid children need
    // only the base field to stay negative (hi < -disp), because snow never
    // turns negative field positive. Callers that want the old conservative
    // shared bound pass the combined value in dispBound and zero snowBound.
    const float d = max(dispBound, 0.0);
    const float emptyBound = d + max(snowBound, 0.0) + 1.0e-5;
    const float solidBound = d + 1.0e-5;
    if (childType == RM_TYPE_EMPTY) return lo > emptyBound;
    if (childType == RM_TYPE_SOLID) return hi < -solidBound;
    return false;
}

// ── True displacement field ("bend the SDF") ───────────────────────────────
// The displaced surface is the zero set of
//
//     F(p) = d_original(p) - disp(p)
//
// where `disp` is a signed world-space offset: positive moves the surface
// along the base outward normal, negative recesses it. The base field is the
// node's trilinear reconstruction of the stored corner SDFs (a conservative
// approximation of the original signed distance), and the offset is sampled
// from the material height map with the same mapping mode / UV scale the
// surface shader uses. DisplacementField.glsl owns the material resolution and
// sampling so camera and shadow rays evaluate the identical expression.
float rmDisplacementN(uint id, int material, vec3 p, vec3 n) {
    if (!brushIsValid(material)) return 0.0;
    RmDisplacement d = rmDisplacementParams(material);
    if (!d.enabled) return 0.0;
    MaterialNamed m = materialNamed(materials[brushBaseIndex(material)]);
    int texType = int(rmNodes[id].hsv0.w + 0.5);
    vec2 uvScale = rmNodes[id].hsv1.xy;
    float dispLod = (d.pattern == 0)
        ? rmDisplacementHeightLod(uvScale, d.frequency, rmNodeSize(id))
        : 0.0;
    return rmDisplacementValue(d, m, material, texType, uvScale, p, n,
                               dispLod);
}

// Small wrappers keep the march readable; the actual settings/sampling live in
// the shared include.
float rmDisplacement(uint id, int material, vec3 p) {
    if (!rmDisplacementActive(material)) return 0.0;
    return rmDisplacementN(id, material, p, rmNodeNormal(id, p));
}

float rmDisplacement(uint id, int material, vec3 p, vec3 n) {
    if (!rmDisplacementActive(material)) return 0.0;
    return rmDisplacementN(id, material, p, n);
}

// True when the marched field has a surface offset from either the material
// displacement/CSG or the dynamic snow layer. Used by the skip/normal paths
// that must stay conservative while any offset can move the isosurface.
bool rmFieldDisplacementActive(int material) {
    return snowActive() || (brushIsValid(material) && rmDisplacementActive(material));
}

// Node payload stores invLip = 1/max(L,1e-3) (OctreeDerive.comp). Recover a
// conservative bound L_B >= lip(trilinear). Without payload the historical
// fixed factor 0.5 corresponds to L_B = 2.0.
float rmNodeLipInv(uint id) {
    return ((uint(rmNodes[id].meta.w) & RM_FLAG_PAYLOAD) != 0u)
        ? rmNodes[id].hsv1.z : 0.5;
}
float rmNodeLipBound(uint id) {
    return 1.0 / max(rmNodeLipInv(id), 1.0e-6);
}

// Upper bound on ||D n||_2 of the normalized trilinear normal n(p) = g/|g|.
// The trilinear field is quadratic at most; its Hessian has zero diagonal and
// mixed entries bounded by corner differences / sz^2. Hessian spectral norm
// <= Frobenius norm sqrt(2*(hxy^2+hxz^2+hyz^2)); d(g/|g|) = (I-n n^T)Dg/|g|,
// hence ||Dn|| <= ||H||_F / |g|. Degenerate gradients (|g|<1e-6) use the
// sdfCellNormal fallback and return a very large bound so the march remains
// conservative.
float rmNodeNormalDerivativeBound(uint id, vec3 p) {
    const vec3 mn = rmNodeMin(id);
    const float sz = rmNodeSize(id);
    if (!(sz > 1.0e-8)) return 1.0e6;
    float sdf[8];
    for (int i = 0; i < 8; ++i) {
        sdf[i] = rmNodeSdf(id, i);
        if (!sdfIsFinite(sdf[i])) return 1.0e6;
    }
    vec3 local = clamp((p - mn) / sz, vec3(0.0), vec3(1.0));
    float s0 = sdf[0], s1 = sdf[1], s2 = sdf[2], s3 = sdf[3];
    float s4 = sdf[4], s5 = sdf[5], s6 = sdf[6], s7 = sdf[7];
    float dx = ((1.0 - local.y) * (1.0 - local.z) * (s4 - s0) +
                (1.0 - local.y) * local.z * (s5 - s1) +
                local.y * (1.0 - local.z) * (s6 - s2) +
                local.y * local.z * (s7 - s3)) / sz;
    float dy = ((1.0 - local.x) * (1.0 - local.z) * (s2 - s0) +
                (1.0 - local.x) * local.z * (s3 - s1) +
                local.x * (1.0 - local.z) * (s6 - s4) +
                local.x * local.z * (s7 - s5)) / sz;
    float dz = ((1.0 - local.x) * (1.0 - local.y) * (s1 - s0) +
                (1.0 - local.x) * local.y * (s3 - s2) +
                local.x * (1.0 - local.y) * (s5 - s4) +
                local.x * local.y * (s7 - s6)) / sz;
    float gl = length(vec3(dx, dy, dz));
    if (!(gl > 1.0e-6)) return 1.0e6;
    float inv2 = 1.0 / (sz * sz);
    float hxy = max(abs((s6 - s2) - (s4 - s0)),
                    abs((s7 - s3) - (s5 - s1))) * inv2;
    float hxz = max(abs((s5 - s1) - (s4 - s0)),
                    abs((s7 - s3) - (s6 - s2))) * inv2;
    float hyz = max(abs((s3 - s2) - (s1 - s0)),
                    abs((s7 - s6) - (s5 - s4))) * inv2;
    float frob = sqrt(2.0 * (hxy * hxy + hxz * hxz + hyz * hyz));
    return frob / gl;
}

// Bumped trilinear field with conservative Lipschitz metadata.
//   base/maxDisp/csgField keep their public semantics;
//   lip       = world-space Lipschitz bound of the ideal combined field
//               (base + material + snow at this sample);
//   clearance = guaranteed lower bound on |F_ideal(p)| at this sample;
//   early     = true when the returned value is the outside-band base
//               surrogate (its sign is the ideal field's sign and its
//               magnitude exceeds clearance by the band width).
// Every march step uses RM_STEP_ETA * clearance / max(lip,eps), which by the
// Lipschitz inequality guarantees the ideal field keeps the same sign and
// cannot cross zero inside the step.
float rmBaseFieldExLip(uint id, vec3 p, int material, bool waterRoot,
                       float extraBand, float extraLip,
                       out float base, out float maxDisp, out bool csgField,
                       out float lip, out float clearance, out bool early,
                       out float baseError) {
    vec3 mn = rmNodeMin(id);
    float sz = rmNodeSize(id);
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
    base = rmTrilinearSdf(sdf, mn, sz, p);
    float LB = rmNodeLipBound(id);
    baseError = 0.0;
#ifdef OCTREE_SDF_COMPRESSION
    float compressedValue, compressedError, compressedLip;
    uint compressedInstance;
    if (rmCompressedEvaluate(p, compressedValue, compressedError,
                             compressedLip, compressedInstance)) {
        base = compressedValue;
        baseError = max(compressedError, 0.0);
        LB = max(LB, compressedLip);
    }
#endif
    maxDisp = 0.0;
    csgField = false;
    lip = LB;
    clearance = max(abs(base) - baseError, 0.0);
    early = false;
    if (waterRoot || !brushIsValid(material) || !rmIsFinite(base)) return base;
    if (ubo.debugMode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) return base;

#ifndef OCTREE_NO_PROCEDURAL_SDF
    // Procedural Texture Lab fast path: read the active composition directly
    // from the studio table. Avoids materializing the full RmDisplacement /
    // 288-byte profile records on every field sample and keeps empty-space
    // early-outs independent of the unrelated global displacement bound.
    if (proc3IsLabBrush(material)) {
        const float reliefM = proc3BrushReliefMeters(material);
        if (ubo.displacementEnabled == 0u || !proc3BrushEnabled(material) ||
            reliefM <= 1.0e-6)
            return base;
        vec2 uvS = rmNodes[id].hsv1.xy;
        const float matBand = max(reliefM, 1.0e-4);
        const float Lshift = procLabGeometryLipschitzWorld(uvS, 1.0);
        const float Lmat = LB + Lshift;
        const float outerBand = matBand + extraBand + baseError;
        const float tol = max(sz * 2.0e-3, 1.0e-4);
        maxDisp = matBand;
        if (abs(base) > outerBand + tol) {
            early = true;
            csgField = false;
            lip = Lmat + extraLip;
            clearance = max(abs(base) - outerBand, 0.0);
            return base;
        }
        float shiftWorld;
        float rawSd;
        procProceduralBrushGeometry(material, 0u, p, uvS, 1.0, matBand, true,
                                    false, shiftWorld, rawSd);
        float f = base - shiftWorld;
        lip = Lmat;
        clearance = max(abs(f) - baseError, 0.0);
        csgField = false;
        return f;
    }
#endif

    RmDisplacement d = rmDisplacementParams(material);
    if (!d.enabled) return base;

#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (d.procedural) {
        vec2 uvS = rmNodes[id].hsv1.xy;
        float matBand = max(d.maxAbs, 1.0e-4);
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int profileBase = clamp(brushBaseIndex(material), 0, last);
        const uint ppSeed = proceduralMaterialParams[profileBase].header.w;
        const float Lq = max(proceduralMaterialParams[profileBase].lipParams.x, 1.0e-4);
        const float invLq = proceduralMaterialParams[profileBase].lipParams.y > 0.0
                                ? proceduralMaterialParams[profileBase].lipParams.y
                                : 1.0 / Lq;
        const float ws = proc3WorldScale(uvS, 1.0);
        const float tileWorld = 1.0 / max(ws, 1.0e-6);
        const int technique = clamp(
            int(proceduralMaterialParams[profileBase].componentB.z + 0.5), 0, 2);
        const bool shift = technique == PROC3_TECH_SURFACE_SHIFT;
        const float Lshift =
            shift ? (1.65 * abs(matBand) * Lq / max(tileWorld, 1.0e-6))
                  : 0.0;
        const float Lmat = shift ? (LB + Lshift) : max(LB, 1.0);
        const float outerBand = matBand + extraBand + baseError;
        const float tol = max(sz * 2.0e-3, 1.0e-4);
        maxDisp = matBand;
        if (abs(base) > outerBand + tol) {
            // Outside both the material shell and extra (snow) bound:
            // the ideal combined field has the sign of base and
            // |F| >= |base| - outerBand.
            early = true;
            csgField = false;
            lip = Lmat + extraLip;
            clearance = max(abs(base) - outerBand, 0.0);
            return base;
        }
        float shiftWorld;
        float rawSd;
        procProceduralBrushGeometry(material, ppSeed, p, uvS, 1.0,
                                    matBand, shift, false, shiftWorld, rawSd);
        if (shift) {
            float f = base - shiftWorld;
            lip = Lmat;
            clearance = max(abs(f) - baseError, 0.0);
            csgField = false;
            return f;
        }
        csgField = true;
        float materialSdf = rawSd * max(tileWorld, 1.0e-6) * invLq;
        float R = matBand;
        float shell = abs(base) - R;
        float addSolid = min(base, max(materialSdf, shell));
        float carved = max(addSolid, min(materialSdf, R - abs(base)));
        lip = Lmat;
        clearance = max(abs(carved) - baseError, 0.0);
        return carved;
    }
#endif

    if (!d.legacy && d.pattern > 0 && d.operation != RM_SECONDARY_DISPLACE) {
        csgField = true;
        maxDisp = d.maxAbs;
        float Lsec = max(d.secondaryCsgLip, 1.0);
        float secondary = rmSecondarySdf(d, p);
        if (!rmIsFinite(secondary)) {
            csgField = false;
            lip = LB;
            clearance = max(abs(base) - baseError, 0.0);
            return base;
        }
        float f;
        if (d.operation == RM_SECONDARY_UNION) f = min(base, secondary);
        else if (d.operation == RM_SECONDARY_INTERSECTION) f = max(base, secondary);
        else f = max(base, -secondary);
        lip = max(LB, Lsec);
        clearance = max(abs(f) - baseError, 0.0);
        return f;
    }

    // Scalar surface offset F = base - disp(p). Outside the amplitude band
    // (widened by extraBand for a snow offset) base has the combined sign and
    // |F| >= |base| - band.
    MaterialNamed mat = materialNamed(materials[brushBaseIndex(material)]);
    float Ldisp = 1.0;
    float dispLod = (d.pattern == 0)
        ? rmDisplacementHeightLod(rmNodes[id].hsv1.xy, d.frequency, sz)
        : 0.0;
    rmFieldDisplacementLod = dispLod;
    if (!d.legacy && d.pattern > 0) {
        Ldisp = max(d.patternDisplacementLip, 1.0e-4);
    } else {
        int hTexType = int(rmNodes[id].hsv0.w + 0.5);
        float normalLip = rmNodeNormalDerivativeBound(id, p);
        Ldisp = rmDisplacementHeightLipschitz(
            d, mat, material, hTexType, rmNodes[id].hsv1.xy, p,
            sdfCellNormal(sdf, mn, sz, p), normalLip, dispLod);
    }
    float Lmat = LB + Ldisp;
    float matBand = d.maxAbs;
    float outerBand = matBand + extraBand + baseError;
    float tol = max(sz * 2.0e-3, 1.0e-4);
    maxDisp = matBand;
    if (matBand > 0.0 && abs(base) > outerBand + tol) {
        early = true;
        csgField = false;
        lip = Lmat + extraLip;
        clearance = max(abs(base) - outerBand, 0.0);
        return base;
    }
    int texType = int(rmNodes[id].hsv0.w + 0.5);
    vec2 uvScale = rmNodes[id].hsv1.xy;
    float disp = rmDisplacementValueLegacy(d, mat, material, texType, uvScale,
                                           p, sdfCellNormal(sdf, mn, sz, p),
                                           dispLod);
    float f = base - disp;
    lip = Lmat;
    csgField = false;
    clearance = max(abs(f) - baseError, 0.0);
    return f;
}

// Clamp a conservative step to the next material-cell discontinuity plane
// (procedural proc3Cell lattice or secondary pattern frame). The field is
// smooth with the declared bound inside each cell and may jump at faces; the
// march must not cross a face in a single step with the pre-face bound. On a
// face the distance is 0, so we advance a tiny numerical nudge and let the
// normal sign-change comparison sample the other side.
float rmClampToMaterialCell(int material, uint node, vec3 p, vec3 rd,
                            float t, float stepLen) {
    if (!brushIsValid(material)) return stepLen;
    float cellDist = 1.0e30;
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) {
        // Graph-backed Lab entries evaluate the graph SDF, whose
        // discontinuities are the graph Instance cell faces rather than the
        // legacy profile cell lattice. Only graph-disabled fallback entries
        // use the legacy profile lattice; checking the table header directly
        // also avoids rebuilding RmDisplacement every step.
        if (ubo.displacementEnabled != 0u && proc3BrushEnabled(material)) {
            bool anyLegacy = false;
            const int count = procLabActiveCount();
            for (int i = 0; i < count; ++i) {
                if (proceduralLab.entryGraphs[i].header.x == 0u) {
                    anyLegacy = true;
                    break;
                }
            }
            if (anyLegacy) {
                cellDist = proc3BrushCellBoundaryDistance(
                    material, p, rd, rmNodes[node].hsv1.xy);
            }
        }
    } else if (brushIsProcedural(material)) {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (ubo.displacementEnabled != 0u &&
            proceduralMaterialParams[base].componentB.w > 0.5 &&
            proc3TableReliefMeters(base) > 1.0e-6) {
            vec2 uvS = rmNodes[node].hsv1.xy;
            float ws = proc3WorldScale(uvS, 1.0);
            const vec4 cellParams = proceduralMaterialParams[base].cellParams;
            const vec3 cellOffset = proceduralMaterialParams[base].cellOffset.xyz;
            cellDist = proc3CellBoundaryDistanceFields(
                cellParams.xyz, int(cellParams.w + 0.5), cellOffset,
                proceduralMaterialParams[base].shapeB.y,
                proceduralMaterialParams[base].header.w,
                p * ws, rd * ws);
        }
    } else
#endif
    {
        RmDisplacement md = rmDisplacementParams(material);
        const int cellType = int(rmNodes[node].hsv0.w + 0.5);
        if (md.enabled && (md.legacy || md.pattern == 0) &&
            mappingUsesAngular(cellType)) {
            MaterialNamed mm = materialNamed(
                materials[brushBaseIndex(material)]);
            cellDist = min(cellDist, textureMappingAngularBranchCutDistance(
                                           mm, p, rd));
        }
        cellDist = min(cellDist, rmSecondaryCellBoundaryDistance(md, p, rd));
    }
    if (cellDist < stepLen) {
        float nudge = max(1.0e-7 * max(1.0, abs(t)), 1.0e-9);
        stepLen = cellDist <= nudge ? min(stepLen, nudge) : cellDist;
    }
    return stepLen;
}

// Legacy public signature (no Lipschitz metadata).
float rmBaseFieldEx(uint id, vec3 p, int material, bool waterRoot,
                    out float base, out float maxDisp, out bool csgField) {
    float lip, clearance, baseError;
    bool early;
    return rmBaseFieldExLip(id, p, material, waterRoot, 0.0, 0.0,
                            base, maxDisp, csgField, lip, clearance, early,
                            baseError);
}

// Public field: base material displacement/CSG plus the dynamic snow layer,
// with conservative Lipschitz bound and clearance for the exact combined
// geometry. Water roots never carry snow; shadows use the base field only
// (rmShadowFieldPass) by the existing LOD-locked shadow contract.
float rmFieldExLip(uint id, vec3 p, int material, bool waterRoot,
                   out float base, out float maxDisp, out bool csgField,
                   out float lip, out float clearance) {
    bool applySnow = !waterRoot && brushIsValid(material) && snowActive() &&
                     !rmShadowFieldPass &&
                     ubo.debugMode != DEBUG_MODE_ORIGINAL_SDF_SURFACE;
    float snowB = 0.0;
    float snowL = 0.0;
    if (applySnow) {
        snowB = snowHeightBound();
        float normalLip = rmNodeNormalDerivativeBound(id, p);
        snowL = snowHeightLipschitzWorld(normalLip);
    }
    float lipBase, clearBase, baseError;
    bool early;
    float field = rmBaseFieldExLip(id, p, material, waterRoot,
                                   applySnow ? snowB : 0.0,
                                   applySnow ? snowL : 0.0,
                                   base, maxDisp, csgField,
                                   lipBase, clearBase, early, baseError);
    if (applySnow) maxDisp += snowB;
    if (early) {
        lip = lipBase;
        clearance = clearBase;
        return field;
    }
    if (!applySnow) {
        lip = lipBase;
        clearance = clearBase;
        return field;
    }
    float tol = max(rmNodeSize(id) * 2.0e-3, 1.0e-4);
    lip = lipBase + snowL;
    if (abs(field) > snowB + tol) {
        // Outside the snow band. For field < 0 the snowCombinedField volume is
        // the base solid unchanged; for field > snowB the outer surface is
        // field - h with h in [0,snowB], so the field stays positive with
        // magnitude >= field - snowB.
        clearance = max((field > 0.0 ? max(field - snowB, 0.0)
                                    : abs(field)) - baseError, 0.0);
        return field;
    }
    vec3 baseN = rmNodeNormal(id, p);
    if (dot(baseN, baseN) <= 1.0e-12) baseN = vec3(0.0, 1.0, 0.0);
    float sf = snowCombinedField(p, field, baseN);
    clearance = max(abs(sf) - baseError, 0.0);
    return sf;
}

// Legacy signature.
float rmFieldEx(uint id, vec3 p, int material, bool waterRoot,
                out float base, out float maxDisp, out bool csgField) {
    float lip, clearance;
    return rmFieldExLip(id, p, material, waterRoot, base, maxDisp, csgField,
                        lip, clearance);
}

// Legacy Wrapper.
float rmField(uint id, vec3 p, int material, bool waterRoot,
              out float base, out float maxDisp) {
    bool csgField;
    float lip, clearance;
    return rmFieldExLip(id, p, material, waterRoot, base, maxDisp, csgField,
                        lip, clearance);
}

// Forward declaration: the legacy displacement wavelength needs the raster
// tessellation level, defined below.
float rmTessLevel(uint id, int material, vec3 p);

// World-space feature wavelength for the conservative in-band step. Uses the
// same settings object as rmField and the legacy tessellation spacing.
float rmDisplacementWavelengthForNode(uint id, int material) {
    const float snowW = snowActive() ? snowFeatureWavelength() : 0.0;
    RmDisplacement d = rmDisplacementParams(material);
    if (!d.enabled) return snowW;
    float legacyLevels = 1.0;
    if (d.legacy) {
        legacyLevels = clamp(rmTessLevel(id, material, rmNodeMin(id)) * 16.0, 1.0, 64.0);
    }
    const float materialW =
        rmDisplacementWavelength(d, rmNodes[id].hsv1.xy, rmNodeSize(id), legacyLevels);
    if (snowW > 0.0 && (materialW <= 0.0 || snowW < materialW)) return snowW;
    return materialW;
}

// Advance applied after a rejected (back-facing or discarded) sample. The raw
// hit epsilon is far below the pattern's declared feature resolution, so a
// smooth secondary-SDF surface (e.g. 3D Perlin) would otherwise be crawled
// along one epsilon at a time for the rest of the step budget: that rejection
// crawl dominated the Perlin test scene's full-screen frames. Use the same
// 1/8-feature floor the in-band march already treats as unresolvable detail.
// Conservative advancement after a rejected (backface/discard) crossing:
// never exceed eta*clearance/lip; a tiny numerical nudge only guarantees
// forward progress in float precision.
float rmRejectStepConservative(float clearance, float lip, float t) {
    float safe = RM_STEP_ETA * max(clearance, 0.0) / max(lip, 1.0e-6);
    return max(safe, max(1.0e-7 * max(1.0, abs(t)), 1.0e-9));
}

float rmRejectStep(bool csgField, int material, float nodeSize, float eps) {
    if (!csgField || !brushIsValid(material)) return eps;
    float repeat = max(materials[brushBaseIndex(material)].patternParams.z, 1.0e-4);
    float feature = clamp(repeat * 0.10, nodeSize * 1.0e-4, nodeSize * 0.5);
    return max(eps, feature * 0.125);
}

// Gradient of the combined field for a CSG secondary hit. The primary normal
// (trilinear gradient) is not valid once min/max selects the secondary field,
// so use a regular-tetrahedron finite difference of rmFieldEx itself. The
// stencil is clamped to half the owning cell to avoid mixing neighbour cells.
vec3 rmCsgNormal(uint id, vec3 p, int material, float eps) {
    const vec3 kTetra[4] = vec3[4](
        vec3( 0.57735026919,  0.57735026919,  0.57735026919),
        vec3( 0.57735026919, -0.57735026919, -0.57735026919),
        vec3(-0.57735026919,  0.57735026919, -0.57735026919),
        vec3(-0.57735026919, -0.57735026919,  0.57735026919)
    );

    vec3 mn = rmNodeMin(id);
    vec3 cellMax = mn + vec3(rmNodeSize(id));
    vec3 dFace = min(p - mn, cellMax - p);
    float faceDist = max(min(min(dFace.x, dFace.y), dFace.z), 0.0);
    float h = max(min(eps, faceDist * 0.5), 1.0e-6);

    vec3 grad = vec3(0.0);
    float f0 = 0.0;
    for (int i = 0; i < 5; ++i) {
        float b, m;
        bool c;
        const int ti = max(i - 1, 0);
        const vec3 sampleP = p + kTetra[ti] * ((i == 0) ? 0.0 : h);
        float fi = rmBaseFieldEx(id, sampleP, material, false, b, m, c);
        if (i == 0) {
            if (!rmIsFinite(fi)) return rmNodeNormal(id, p);
            f0 = fi;
        } else if (rmIsFinite(fi)) {
            grad += (fi - f0) * kTetra[ti];
        }
    }
    grad *= 3.0 / (4.0 * h);
    float gl = dot(grad, grad);
    if (!(gl > 1.0e-12) || isnan(gl) || isinf(gl)) return rmNodeNormal(id, p);
    return normalize(grad);
}

// Secant refinement of a hit accepted inside the (possibly screen-space
// widened) tolerance band. The march only knows the last two field samples of
// the same node, prevT/dPrev and t/d, which bracket the crossing when the band
// is wider than the step; a short secant iteration recovers the sub-band
// crossing, clamped to the band so the hit can never leave it. Only called
// when the screen-space tolerance is active; the plain node epsilon keeps the
// historical acceptance at the sampled t.


// Tessellation level the raster TCS would request for this material at this
// world position (computeEdgeTess with the hit's distance). Feeds the
// DEBUG_MODE_TESS_HEAT view and sizes the bump's fine march step; the raymarch
// itself has no tessellated vertices.
float rmTessLevel(uint id, int material, vec3 p) {
    if (ubo.tessellationEnabled == 0u || !brushIsValid(material)) return 1.0 / 16.0;
    MaterialNamed m = materialNamed(materials[brushBaseIndex(material)]);
    if (!m.mappingEnabled) return 1.0 / 16.0;
    float d = length(p - ubo.viewPosition);
    float t = clamp(1.0 - smoothstep(ubo.tessNearDist, ubo.tessFarDist, d), 0.0, 1.0);
    float minLevel = m.minLevel * ubo.tessellationFactor;
    float maxLevel = m.maxLevel * ubo.tessellationFactor;
    return clamp((mix(minLevel, maxLevel, t) + m.tessLevel * t) / 16.0, 0.0, 4.0);
}

// True displaced normal: N = normalize(grad(F)), F = base - disp.
//
// The base trilinear gradient is already available (rmNodeNormal). The
// displacement gradient is estimated with a regular-tetrahedron finite
// difference of the scalar displacement field:
//
//   grad(f) ~= (3 / 4h) * sum_i (f(p + h e_i) - f(p)) e_i
//
// where e_i are the four unit tetra directions (sum e_i e_i^T = 4/3 I). Four
// displacement samples give a stable, orientation-independent gradient without
// an axis-aligned stencil. `eps` is the world sample offset: large enough to
// avoid texture quantization noise, small enough to resolve the material's
// declared feature band (callers pass ~half a pixel at the hit distance).
vec3 rmDisplacedNormal(uint id, int material, vec3 p, vec3 baseNormal,
                       float eps, out float dispAtHit) {
    dispAtHit = 0.0;
    if (!brushIsValid(material) || !rmDisplacementActive(material)) return baseNormal;
    // CSG secondary hits use the combined-field gradient instead.
    if (rmSecondaryCsgActive(material)
#ifndef OCTREE_NO_PROCEDURAL_SDF
        || rmProceduralCsgActive(material)
#endif
        )
        return baseNormal;

    RmDisplacement d = rmDisplacementParams(material);
    if (!d.enabled) return baseNormal;
    MaterialNamed m = materialNamed(materials[brushBaseIndex(material)]);
    int texType = int(rmNodes[id].hsv0.w + 0.5);
    vec2 uvScale = rmNodes[id].hsv1.xy;
    float dispLod = rmFieldDisplacementLod;

    const vec3 kTetra[4] = vec3[4](
        vec3( 0.57735026919,  0.57735026919,  0.57735026919),
        vec3( 0.57735026919, -0.57735026919, -0.57735026919),
        vec3(-0.57735026919,  0.57735026919, -0.57735026919),
        vec3(-0.57735026919, -0.57735026919,  0.57735026919)
    );

    // Keep the tetra stencil inside the owning cell when the hit is close to a
    // shared face: the trilinear polynomial is defined outside, but its
    // gradient is not the neighbour's, and mixing cells would create a normal
    // seam exactly at the boundary.
    vec3 mn = rmNodeMin(id);
    vec3 cellMax = mn + vec3(rmNodeSize(id));
    vec3 dFace = min(p - mn, cellMax - p);
    float faceDist = max(min(min(dFace.x, dFace.y), dFace.z), 0.0);
    float h = max(min(eps, faceDist * 0.5), 1e-6);
    // The four tetrahedron vertices are centered on p (sum e_i = 0), so
    // (3/(4h)) * sum_i f(p + h e_i) e_i is already the exact linear gradient;
    // the previous center sample cancelled out of the sum and only served
    // dispAtHit. Sample the four vertices directly and report their average
    // as the scalar displacement for debug telemetry.
    float dispSum = 0.0;
    vec3 gradDisp = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec3 q = p + kTetra[i] * h;
        // Recompute the base normal at the sample so the triplanar weights
        // follow the real surface orientation instead of freezing the hit
        // basis (the field itself does the same during the march).
        vec3 nq = rmNodeNormal(id, q);
        float fi = rmDisplacementValue(d, m, material, texType, uvScale, q, nq, dispLod);
        dispSum += fi;
        gradDisp += fi * kTetra[i];
    }
    dispAtHit = dispSum * 0.25;
    gradDisp *= 3.0 / (4.0 * h);

    vec3 g = baseNormal - gradDisp;
    float gl = dot(g, g);
    if (!(gl > 1e-12) || isnan(gl) || isinf(gl)) return baseNormal;
    return normalize(g);
}

#ifndef OCTREE_TRACE_ONLY
// ── Hit-time brush blending (raster TCS parity) ────────────────────────────
// The raster path compresses the triangle's up-to-three corner materials into
// unique slots (SolidRenderer.tesc) and blends them with the barycentric
// weights of the fragment inside the emitted triangle. A raymarched hit has no
// vertex stream, so reconstruct the same local Surface-Nets triangle:
//   * find the cell edge nearest the hit that carries a sign change,
//   * sample the four quadrant cells around it exactly like sampleQuadrants()
//     in OctreeTriangles.comp,
//   * use each cell's centre as the triangle corner and barycentric weight,
//     falling back to inverse-distance blending when the hit lands slightly
//     off the dual mesh. The direct march hit and its gradient normal remain
//     the shaded surface; the ring only blends the neighbouring cell payloads.
// This smooths material transitions across cell boundaries instead of snapping
// to the hit cell's brush. The corner weights are cell-centre barycentrics,
// not the raster mesh triangle.

const uint RM_INVALID_NODE = 0xFFFFFFFFu;

// Phase 1: the nearest accepted hit's ancestor chain. rmMarchRoot copies its
// local stack here on acceptance, so the hit path can start its node queries
// from a containing ancestor instead of re-descending from the layer root.
// Invocation-local, like the material cache below.
uint rmHitStackNode[RM_MAX_STACK];
int rmHitStackDepth = 0;
uint rmHitStackRoot = 0xFFFFFFFFu;

struct RmSurfaceBlend {
    ivec3 indices; // up to three unique material indices (unused = index 0)
    ivec3 types;   // parallel per-vertex texture types
    vec3 weights;  // slot blend weights (sum = 1)
    vec2 uv;       // legacy barycentric blend of the corner UV scales
    // Per-slot corner UV scales. Each is projected with its own scale before
    // the three results are blended, avoiding the cross-term artifact caused
    // by blending scales before projection.
    vec2 uvScales[3];
    vec3 hsv;      // interpolated per-vertex HSV tint
    vec3 normal;   // interpolated per-vertex base normal (zero = use march normal)
};

// Same root descent as OctreeTriangles.comp findCellAt, over the flattened
// raymarch table. Stops at the deepest stored surface node containing `pos`;
// absent (non-surface/pruned) children stop at the parent, matching the
// raymarch field's own LoD fallback. `nonSurfaceStop` reports that the descent
// ended because the point lies in a Solid/Empty/absent child, in which case the
// caller must not treat the parent as a surface ring vertex (findCellAt would
// have returned that non-surface cell and isSurfaceCell would have rejected it).
uint rmDescendFrom(uint idx, vec3 pos, out bool nonSurfaceStop) {
    nonSurfaceStop = false;
    for (int i = 0; i < RM_MAX_STACK; ++i) {
        if (rmNodeIsLeaf(idx)) break;
        vec3 mn = rmNodeMin(idx);
        float halfSize = rmNodeSize(idx) * 0.5;
        int slot = (pos.x >= mn.x + halfSize ? 4 : 0)
                 + (pos.y >= mn.y + halfSize ? 2 : 0)
                 + (pos.z >= mn.z + halfSize ? 1 : 0);
        int child = rmNodeChild(idx, slot);
        if (child < 0) {
            // Absent slot: a pruned Surface child keeps the parent's field
            // (raymarch fallback); every other absent slot is a non-surface
            // region (Empty/Solid or a surface-push failure) and is not a ring
            // vertex, exactly like a non-surface cell in the raster walker.
            if (!rmNodeChildPruned(idx, slot)) nonSurfaceStop = true;
            break;
        }
        idx = uint(child);
    }
    return idx;
}

bool rmNodeContains(uint id, vec3 pos) {
    vec3 mn = rmNodeMin(id);
    return all(greaterThanEqual(pos, mn)) &&
           all(lessThanEqual(pos, mn + vec3(rmNodeSize(id))));
}

// Half-open membership matches the >= child-slot rule: a point on a shared
// face belongs to the positive child. Used when deciding whether a stacked
// ancestor is a safe starting point, so an exact boundary point cannot start
// in the sibling the root descent would not choose.
bool rmNodeContainsInterior(uint id, vec3 pos) {
    vec3 mn = rmNodeMin(id);
    return all(greaterThanEqual(pos, mn)) &&
           all(lessThan(pos, mn + vec3(rmNodeSize(id))));
}

uint rmFindNodeAtImpl(uint root, vec3 pos, out bool nonSurfaceStop) {
    nonSurfaceStop = false;
    if (!rmNodeContains(root, pos)) return RM_INVALID_NODE;
    return rmDescendFrom(root, pos, nonSurfaceStop);
}

// Phase 1 ancestor-start descent. The nearest accepted hit's node and its
// copied ancestor chain are safe starting points when they contain `pos`: the
// child choices below a containing node depend only on `pos`, so skipping the
// ancestors cannot change the result. Fall back to the layer root otherwise.
// Rebuild the ancestor chain in a shading module from the accepted hit node
// and position. The split traversal no longer copies its stack into the dead
// record (it is invocation-local); this descent reconstructs the same chain
// once per hit so ring/AO/water-normal lookups start from a containing
// ancestor. Stack entries from another layer root are rejected in
// rmFindNodeFromStack by rmHitStackRoot.
#ifndef OCTREE_NO_HIT_STACK
void rmRebuildHitStack(uint rootNode, uint hitNode, vec3 pos) {
    rmHitStackDepth = 0;
    rmHitStackRoot = rootNode;
    uint cur = rootNode;
    if (cur == hitNode) return;
    for (int i = 0; i < RM_MAX_STACK; ++i) {
        if (rmNodeIsLeaf(cur)) break;
        vec3 mn = rmNodeMin(cur);
        float halfSize = rmNodeSize(cur) * 0.5;
        int slot = (pos.x >= mn.x + halfSize ? 4 : 0)
                 + (pos.y >= mn.y + halfSize ? 2 : 0)
                 + (pos.z >= mn.z + halfSize ? 1 : 0);
        int child = rmNodeChild(cur, slot);
        if (child < 0) break;
        rmHitStackNode[rmHitStackDepth++] = cur;
        cur = uint(child);
        if (cur == hitNode) break;
    }
}
#endif // OCTREE_NO_HIT_STACK

uint rmFindNodeFromStack(uint root, uint hitNode, vec3 pos, out bool nonSurfaceStop) {
    if (hitNode != RM_INVALID_NODE && rmNodeContainsInterior(hitNode, pos))
        return rmDescendFrom(hitNode, pos, nonSurfaceStop);
    if (rmHitStackRoot == root) {
        for (int d = rmHitStackDepth - 1; d >= 0; --d) {
            uint n = rmHitStackNode[d];
            if (rmNodeContainsInterior(n, pos))
                return rmDescendFrom(n, pos, nonSurfaceStop);
        }
    }
    // Only a fallback that restarts at the layer root is a "ring descent" in
    // the counter sense; ancestor starts are the saving Phase 1 measures.
    rmCount(RM_COUNTER_RING_DESCENTS);
    return rmFindNodeAtImpl(root, pos, nonSurfaceStop);
}

// EdgeCell::isSurface() + nodeTopologyAllowed() from OctreeTriangles.comp: a
// ring vertex must be a Surface node whose own corners cross zero and whose
// paint is not a raw discard. (Infinity corners are skipped by sdfEvalType.)
// meta.y is the child base now, not a SpaceType: the table only stores Surface
// nodes, so the old type check is implied by construction.
bool rmBlendCellValid(uint id) {
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
    if (sdfEvalType(sdf) != SDF_TYPE_SURFACE) return false;
    int raw = rmNodes[id].meta.z;
    if (brushBaseIndex(raw) == NORMAL_BRUSH) return brushIsValid(rmResolvedBrush(id));
    return brushIsValid(raw);
}

// ownerLess(): cube size, min, then table identity (OctreeTriangles.comp uses
// the same rule so both sides of a boundary pick the same owner).
bool rmOwnerLess(uint a, uint b) {
    float sa = rmNodeSize(a);
    float sb = rmNodeSize(b);
    if (sa != sb) return sa < sb;
    vec3 ma = rmNodeMin(a);
    vec3 mb = rmNodeMin(b);
    if (ma.x != mb.x) return ma.x < mb.x;
    if (ma.y != mb.y) return ma.y < mb.y;
    if (ma.z != mb.z) return ma.z < mb.z;
    return a < b;
}

void rmEdgeAxes(int axis, out int u, out int v) {
    if (axis == 0) { u = 1; v = 2; }
    else if (axis == 1) { u = 0; v = 2; }
    else { u = 0; v = 1; }
}

// Quadrant sign pairs (SIGNS in OctreeTriangles.comp).
void rmQuadrantSigns(int axis, int quadrant, out int su, out int sv) {
    const int qs[24] = int[24](
        -1, -1,  -1, 1,   1, 1,   1, -1,
        -1, -1,   1, -1,  1, 1,  -1, 1,
        -1, -1,  -1, 1,   1, 1,   1, -1
    );
    su = qs[axis * 8 + quadrant * 2 + 0];
    sv = qs[axis * 8 + quadrant * 2 + 1];
}

// Barycentric coordinates of p on triangle (a,b,c), least-squares projected
// onto its plane (works when the hit is slightly off the dual mesh plane).
bool rmBary(vec3 p, vec3 a, vec3 b, vec3 c, out vec3 w) {
    vec3 v0 = b - a;
    vec3 v1 = c - a;
    vec3 v2 = p - a;
    float d00 = dot(v0, v0);
    float d01 = dot(v0, v1);
    float d11 = dot(v1, v1);
    float d20 = dot(v2, v0);
    float d21 = dot(v2, v1);
    float den = d00 * d11 - d01 * d01;
    if (abs(den) < 1e-12) {
        w = vec3(1.0, 0.0, 0.0);
        return false;
    }
    float v = (d11 * d20 - d01 * d21) / den;
    float u = (d00 * d21 - d01 * d20) / den;
    w = vec3(1.0 - v - u, v, u);
    return true;
}

// Default blend: the hit cell's own material/type/UV/HSV (previous behavior).
RmSurfaceBlend rmDefaultBlend(uint id) {
    RmSurfaceBlend b;
    int m = rmCachedBrush(id);
    b.indices = ivec3(brushIsValid(m) ? m : 0);
    b.types = ivec3(int(rmNodes[id].hsv0.w + 0.5));
    b.weights = vec3(1.0, 0.0, 0.0);
    b.uv = rmNodes[id].hsv1.xy;
    b.uvScales[0] = rmNodes[id].hsv1.xy;
    b.uvScales[1] = rmNodes[id].hsv1.xy;
    b.uvScales[2] = rmNodes[id].hsv1.xy;
    b.hsv = rmNodes[id].hsv0.xyz;
    b.normal = vec3(0.0); // caller keeps the march's analytic normal
    return b;
}

RmSurfaceBlend rmBlendAtHit(uint root, uint hitId, vec3 baseHit) {
    RmSurfaceBlend outBlend = rmDefaultBlend(hitId);

    float sz = rmNodeSize(hitId);
    vec3 mn = rmNodeMin(hitId);

    // Nearest crossing edge of the hit cell. The hit cell's field crosses zero,
    // so at least one of the 12 edges has a sign change. The dual polygon that
    // covers the hit is generated around the edge closest to it. Edge selection
    // uses the UNDISPLACED base point: the topology/material corners come from
    // the base mesh, while the barycentric weights below use the displaced
    // corners the raster actually draws.
    int bestAxis = -1;
    int bestU = 0, bestV = 0;
    float bestFixedU = 0.0, bestFixedV = 0.0;
    float bestStart = 0.0, bestEnd = 0.0;
    float bestPos = 0.0;
    float bestDist = 1e30;
    for (int e = 0; e < 12; ++e) {
        ivec2 ec = SDF_CELL_EDGES[e];
        float d0 = rmNodeSdf(hitId, ec.x);
        float d1 = rmNodeSdf(hitId, ec.y);
        if ((d0 < 0.0) == (d1 < 0.0)) continue;

        vec3 p0 = mn + SDF_CELL_CORNERS[ec.x] * sz;
        vec3 p1 = mn + SDF_CELL_CORNERS[ec.y] * sz;
        vec3 d = abs(p1 - p0);
        int axis = (d.x >= d.y && d.x >= d.z) ? 0 : ((d.y >= d.x && d.y >= d.z) ? 1 : 2);
        int u, v;
        rmEdgeAxes(axis, u, v);

        float fixedU = p0[u];
        float fixedV = p0[v];
        float start = min(p0[axis], p1[axis]);
        float end = max(p0[axis], p1[axis]);
        float t = clamp(baseHit[axis], start, end);
        float du = baseHit[u] - fixedU;
        float dv = baseHit[v] - fixedV;
        float dist = du * du + dv * dv;
        if (dist < bestDist) {
            bestDist = dist;
            bestAxis = axis;
            bestU = u;
            bestV = v;
            bestFixedU = fixedU;
            bestFixedV = fixedV;
            bestStart = start;
            bestEnd = end;
            bestPos = t;
        }
    }
    if (bestAxis < 0) return outBlend;

    // Same nudge as makeEdgeSpan(): small enough to stay inside a cell but
    // large enough to survive FTZ on the axis planes.
    float offset = max(sz * 1e-3, 1e-6);
    float tSample = clamp(bestPos, bestStart + offset, bestEnd - offset);
    if (bestStart + offset >= bestEnd - offset) {
        tSample = 0.5 * (bestStart + bestEnd);
    }

    // sampleQuadrants(): four cells around the edge, deduped by node/position.
    // Each corner keeps the cell payload (material, type, UV scale, HSV) and
    // its centre, which weights the blend. The surface position and normal are
    // the march's direct hit and gradient, not a reconstructed vertex.
    uint ringId[4];
    vec3 ringPos[4];
    vec3 ringNormal[4];
    int ringMat[4];
    int ringType[4];
    vec2 ringUv[4];
    vec3 ringHsv[4];
    int ringCount = 0;
    float dedupEps = max(sz * 1e-4, 1e-6);
    for (int q = 0; q < 4; ++q) {
        rmCount(RM_COUNTER_RING_CELLS);
        int su, sv;
        rmQuadrantSigns(bestAxis, q, su, sv);
        vec3 sp = vec3(0.0);
        sp[bestAxis] = tSample;
        sp[bestU] = bestFixedU + (su < 0 ? -offset : offset);
        sp[bestV] = bestFixedV + (sv < 0 ? -offset : offset);

        bool nonSurfaceStop;
        uint id = rmFindNodeFromStack(root, hitId, sp, nonSurfaceStop);
        if (nonSurfaceStop || id == RM_INVALID_NODE || !rmBlendCellValid(id)) continue;
        vec3 cp = rmCellCenter(id);
        bool duplicate = false;
        for (int k = 0; k < ringCount; ++k) {
            vec3 dq = cp - ringPos[k];
            if (ringId[k] == id || dot(dq, dq) <= dedupEps * dedupEps) {
                rmCount(RM_COUNTER_RING_DUPLICATES);
                duplicate = true;
                break;
            }
        }
        if (!duplicate && ringCount < 4) {
            ringId[ringCount] = id;
            ringPos[ringCount] = cp;
            ringNormal[ringCount] = rmNodeNormal(id, cp);
            ringMat[ringCount] = rmRingMaterial(id);
            ringType[ringCount] = int(rmNodes[id].hsv0.w + 0.5);
            ringUv[ringCount] = rmNodes[id].hsv1.xy;
            ringHsv[ringCount] = rmNodes[id].hsv0.xyz;
            ++ringCount;
        }
    }
    if (ringCount < 3) return outBlend;

    // Rotate the polygon so the shared owner leads (identical rule to
    // emitSegment()): both sides of a chunk boundary then pick the same
    // triangle fan and material slot order.
    int owner = 0;
    for (int i = 1; i < ringCount; ++i) {
        if (rmOwnerLess(ringId[i], ringId[owner])) owner = i;
    }
    if (owner > 0) {
        uint rid[4]; vec3 rpos[4]; vec3 rnorm[4];
        int rmat[4]; int rtype[4]; vec2 ruv[4]; vec3 rhsv[4];
        for (int i = 0; i < ringCount; ++i) {
            int k = (i + owner) % ringCount;
            rid[i] = ringId[k];
            rpos[i] = ringPos[k];
            rnorm[i] = ringNormal[k];
            rmat[i] = ringMat[k];
            rtype[i] = ringType[k];
            ruv[i] = ringUv[k];
            rhsv[i] = ringHsv[k];
        }
        for (int i = 0; i < ringCount; ++i) {
            ringId[i] = rid[i];
            ringPos[i] = rpos[i];
            ringNormal[i] = rnorm[i];
            ringMat[i] = rmat[i];
            ringType[i] = rtype[i];
            ringUv[i] = ruv[i];
            ringHsv[i] = rhsv[i];
        }
    }

    // Barycentric blend on the same fan the raster emits: (0,1,2) and, for a
    // four-quadrant ring, (0,2,3). Choose the triangle containing the hit (the
    // least-negative minimum weight is the fallback when neither strictly does).
    int ci0 = 0, ci1 = 1, ci2 = 2;
    vec3 triW = vec3(1.0, 0.0, 0.0);
    bool haveWeights = false;
    if (ringCount == 3) {
        haveWeights = rmBary(baseHit, ringPos[0], ringPos[1], ringPos[2], triW);
    } else {
        vec3 w0, w1;
        bool ok0 = rmBary(baseHit, ringPos[0], ringPos[1], ringPos[2], w0);
        bool ok1 = rmBary(baseHit, ringPos[0], ringPos[2], ringPos[3], w1);
        float min0 = ok0 ? min(min(w0.x, w0.y), w0.z) : -1e9;
        float min1 = ok1 ? min(min(w1.x, w1.y), w1.z) : -1e9;
        if (ok0 && (min0 >= -0.02 || min1 < min0)) {
            ci0 = 0; ci1 = 1; ci2 = 2;
            triW = w0;
            haveWeights = true;
        } else if (ok1) {
            ci0 = 0; ci1 = 2; ci2 = 3;
            triW = w1;
            haveWeights = true;
        }
    }
    if (haveWeights && min(min(triW.x, triW.y), triW.z) < -0.5) {
        haveWeights = false; // wildly off the fan: use IDW below
    }

    if (!haveWeights) {
        // Inverse-distance fallback over the ring cells (still blends the
        // local brushes; only the weight shape differs from barycentrics).
        float dw[4];
        float eps2 = dedupEps * dedupEps;
        for (int i = 0; i < ringCount; ++i) {
            vec3 dq = ringPos[i] - baseHit;
            dw[i] = 1.0 / (dot(dq, dq) + eps2);
        }
        // Keep the three strongest quadrants (the raster never blends four).
        int i0 = 0, i1 = 1, i2 = 2;
        if (ringCount == 4) {
            int worst = 0;
            if (dw[1] < dw[worst]) worst = 1;
            if (dw[2] < dw[worst]) worst = 2;
            if (dw[3] > dw[worst]) {
                if (worst == 0) i0 = 3;
                else if (worst == 1) i1 = 3;
                else i2 = 3;
            }
        }
        ci0 = i0; ci1 = i1; ci2 = i2;
        triW = vec3(dw[i0], dw[i1], dw[i2]);
        float wsum = triW.x + triW.y + triW.z;
        if (wsum <= 1e-12) return outBlend;
        triW /= wsum;
    }

    // Clamp/renormalize the barycentrics (a hit can sit marginally outside the
    // dual triangle because the march samples the trilinear field).
    vec3 w = max(triW, vec3(0.0));
    float wsum = w.x + w.y + w.z;
    if (wsum <= 1e-12) return outBlend;
    w /= wsum;

    int mats[3] = int[3](ringMat[ci0], ringMat[ci1], ringMat[ci2]);
    int types[3] = int[3](ringType[ci0], ringType[ci1], ringType[ci2]);
    vec2 uvs[3] = vec2[3](ringUv[ci0], ringUv[ci1], ringUv[ci2]);
    vec3 hsvs[3] = vec3[3](ringHsv[ci0], ringHsv[ci1], ringHsv[ci2]);

    // Unique-slot compression, mirroring SolidRenderer.tesc exactly: slot 0 is
    // corner 0, slot 1 the first differing corner 1, slot 2 the first differing
    // corner 2. Corners with negative material indices get zero weight.
    int u0 = brushIsValid(mats[0]) ? mats[0] : -1;
    int u1 = -1;
    int u2 = -1;
    if (brushIsValid(mats[1]) && mats[1] != u0) u1 = mats[1];
    if (brushIsValid(mats[2]) && mats[2] != u0 && mats[2] != u1) u2 = mats[2];

    vec3 slotW = vec3(0.0);
    for (int i = 0; i < 3; ++i) {
        if (!brushIsValid(mats[i])) continue;
        if (mats[i] == u0) slotW.x += w[i];
        else if (mats[i] == u1) slotW.y += w[i];
        else slotW.z += w[i];
    }
    float slotSum = slotW.x + slotW.y + slotW.z;
    if (slotSum <= 1e-12 || u0 == -1) return outBlend;
    slotW /= slotSum;

    int type0 = brushIsValid(mats[0]) ? types[0] : 0;
    int type1 = (brushIsValid(mats[1]) && mats[1] != u0) ? types[1] : 0;
    int type2 = (brushIsValid(mats[2]) && mats[2] != u0 && mats[2] != u1) ? types[2] : 0;

    outBlend.indices = ivec3(u0, (u1 != -1) ? u1 : u0, (u2 != -1) ? u2 : u0);
    outBlend.types = ivec3(type0, (u1 != -1) ? type1 : type0,
                           (u2 != -1) ? type2 : type0);
    outBlend.weights = slotW;
    // Keep the legacy averaged scale for debug/displacement consumers, but
    // expose each unique slot's own scale for shading.
    outBlend.uv = uvs[0] * w.x + uvs[1] * w.y + uvs[2] * w.z;
    outBlend.uvScales[0] = uvs[0];
    outBlend.uvScales[1] = u1 != -1 ? (mats[1] == u1 ? uvs[1] : uvs[2]) : uvs[0];
    outBlend.uvScales[2] = u2 != -1 ? uvs[2] : uvs[0];
    outBlend.hsv = hsvs[0] * w.x + hsvs[1] * w.y + hsvs[2] * w.z;
    // Smooth the per-cell analytic normals across the same fan. Both the
    // undisplaced solid path (rmResolveHitShading) and the curved water path
    // consume this blend to remove cell-boundary gradient jumps/facets.
    outBlend.normal = ringNormal[ci0] * w.x + ringNormal[ci1] * w.y + ringNormal[ci2] * w.z;
    return outBlend;
}

#endif // !OCTREE_TRACE_ONLY

// ── Octree SDF debug view helpers (DEBUG_MODE_OCTREE_SDF_RAYMARCH) ─────────
// Stable per-layer hue: Layer::Id is a stable handle, so a layer keeps its
// colour across table rebuilds. Golden-ratio hue spacing keeps neighbouring
// ids far apart.
vec3 rmLayerDebugColor(int layerId) {
    float hue = fract(float(layerId) * 0.618033988749895) * 360.0;
    return hsvToRgb(vec3(hue, 0.68, 0.95));
}

// Blue -> green -> red heat ramp for the LOD diagnostics.
vec3 rmLodHeat(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 heat = mix(vec3(0.15, 0.25, 1.0), vec3(0.0, 1.0, 0.25),
                    clamp(t * 2.0, 0.0, 1.0));
    return mix(heat, vec3(1.0, 0.15, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
}

// One hue per stored-cell level, cycling every eight levels. Used by the
// "Raymarch Hit LOD" view: adjacent levels are unmistakable (a continuous
// ramp hides them), so the distance LOD gate and RM_WATER_LOD_SCALE show up
// as flat colour bands across the terrain and water.
vec3 rmLevelColor(float level) {
    const vec3 bands[8] = vec3[](
        vec3(0.10, 0.25, 0.95),  // +0 root level: blue
        vec3(0.10, 0.75, 0.95),  // +1 cyan
        vec3(0.10, 0.90, 0.45),  // +2 green
        vec3(0.65, 0.95, 0.10),  // +3 lime
        vec3(1.00, 0.90, 0.10),  // +4 yellow
        vec3(1.00, 0.45, 0.10),  // +5 orange
        vec3(0.95, 0.10, 0.10),  // +6 red
        vec3(0.85, 0.15, 0.85)); // +7 magenta
    const int band = int(mod(level + 0.5, 8.0));
    return bands[clamp(band, 0, 7)];
}

// Cheap integer hash in [0,1) so adjacent leaf cells get different tints.
float rmHash01(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x & 0x00ffffffu) * (1.0 / 16777216.0);
}

// Cell-local coordinates (0..1 per axis) of the leaf cube that produced the
// hit. rmNodeMin/rmNodeSize are the exact cube the CPU stored for this node.
vec3 rmCellLocal(uint node, vec3 p) {
    return clamp((p - rmNodeMin(node)) / max(rmNodeSize(node), 1e-8), 0.0, 1.0);
}

// Distance to the nearest of the 12 leaf-cube edges in cell-local space. Using
// edges (not the 6 faces) is deliberate: a surface that lies exactly on a cell
// face would otherwise cover the whole face with a "grid line". An edge is
// close only where the two nearest face distances are both small, so the
// lattice stays a thin outline along the surface patch's cell rim.
float rmCellEdge(vec3 l) {
    vec3 f = min(l, 1.0 - l); // distances to the six faces
    float a = min(f.x, min(f.y, f.z));
    float c = max(f.x, max(f.y, f.z));
    float b = f.x + f.y + f.z - a - c;
    float edgeDist = sqrt(a * a + b * b);
    return 1.0 - smoothstep(0.0, 0.06, edgeDist);
}

// Refinement depth: 0 at the layer root, 1 for cells 2^16 smaller. Deeper
// leaves are brighter so the refinement gradient is visible.
float rmCellDepth(uint rootNode, uint node) {
    float rootSize = rmNodeSize(rootNode);
    float nodeSize = rmNodeSize(node);
    if (rootSize <= 0.0 || nodeSize <= 0.0) return 0.0;
    return clamp(log2(rootSize / max(nodeSize, 1e-8)) / 16.0, 0.0, 1.0);
}

#ifdef OCTREE_VIRTUAL_SDF_OCTREE
#ifndef OCTREE_NO_PROCEDURAL_SDF
// Experimental Shared Virtual SDF Octree module (only compiled into the
// separate OctreeRaymarchVirtualTrace.frag pipeline so the normal trace and
// telemetry modules stay unchanged).
#include "../../includes/octree/VirtualSdfOctree.glsl"
#endif
#endif

// Safeguarded root refinement for a sign-change bracket [t0,t1] of the
// displaced field. The first two iterations bisect (guaranteed bracket
// reduction); later iterations try a secant step clamped to the bracket and
// fall back to bisection when the secant leaves it. The loop stops on the
// residual or interval-width tolerance, so a hard iteration cap never
// determines ordinary precision.
// Unified field-sample refinement for both the hit-band secant and the
// crossing bracket. One static rmField() call site covers both algorithms
// (mode 0 = hit band, mode 1 = crossing); the previous separate functions
// duplicated the complete procedural field evaluator after inlining.
float rmRefineField(int mode, uint node, vec3 ro, vec3 rd, int material,
                    bool waterRoot, float a0, float fa0, float a1, float fa1,
                    float eps, out float residual, out int iters) {
    residual = abs(fa1);
    iters = 0;

    // Mode 0: secant refinement of a tolerance-band hit, clamped to the band.
    float hitT0 = a0, hitF0 = fa0, hitT1 = a1, hitF1 = fa1;
    int hitIter = 0;
    const float hitBaseT = a1;
    if (mode == 0) {
        if (!(hitT0 < hitT1) || !(abs(hitT1 - hitT0) > 1.0e-8) ||
            abs(hitF0) <= eps)
            return hitT1;
    }

    // Mode 1: safeguarded bisection/secant refinement of a sign change.
    float lo = a0, flo = fa0, hi = a1, fhi = fa1;
    float fieldEps = max(eps * 0.05, 1.0e-6);
    int step = 0;
    bool finalSample = false;

    while (true) {
        float sampleT;
        bool sampleIsHit = false;
        bool sampleIsFinal = false;
        bool countSample = false;

        if (mode == 0) {
            if (hitIter >= 2 || abs(hitF1 - hitF0) < 1.0e-12)
                return clamp(hitT1, hitBaseT - eps, hitBaseT + eps);
            float den0 = hitF1 - hitF0;
            sampleT = clamp(hitT1 - hitF1 * (hitT1 - hitT0) / den0,
                            min(hitT0, hitT1), max(hitT0, hitT1));
            sampleT = clamp(sampleT, hitBaseT - eps, hitBaseT + eps);
            sampleIsHit = true;
            countSample = true;
        } else {
            bool done = finalSample || step >= RM_REFINE_STEPS;
            if (done) {
                sampleT = 0.5 * (lo + hi);
                sampleIsFinal = true;
            } else if (hi - lo <= fieldEps) {
                finalSample = true;
                continue;
            } else {
                float den1 = fhi - flo;
                if (step >= 2 && abs(den1) > 1.0e-12) {
                    sampleT = hi - fhi * (hi - lo) / den1;
                    if (!(sampleT > lo && sampleT < hi))
                        sampleT = 0.5 * (lo + hi);
                } else {
                    sampleT = 0.5 * (lo + hi);
                }
                countSample = true;
            }
        }

        if (countSample) rmCount(RM_COUNTER_BISECT_EVALS);
        float bBase, bMax;
        float fm = rmField(node, ro + rd * sampleT, material, waterRoot,
                           bBase, bMax);
        if (sampleIsHit) {
            if (isnan(fm))
                return clamp(hitT1, hitBaseT - eps, hitBaseT + eps);
            hitT0 = hitT1;
            hitF0 = hitF1;
            hitT1 = sampleT;
            hitF1 = fm;
            ++hitIter;
            if (abs(hitF1) < 1.0e-6)
                return clamp(hitT1, hitBaseT - eps, hitBaseT + eps);
        } else {
            if (sampleIsFinal) {
                if (!isnan(fm)) residual = abs(fm);
                return sampleT;
            }
            ++iters;
            if (isnan(fm)) {
                finalSample = true;
                continue;
            }
            if (fm > 0.0) { lo = sampleT; flo = fm; }
            else { hi = sampleT; fhi = fm; }
            residual = abs(fm);
            ++step;
            if (residual <= fieldEps) finalSample = true;
        }
    }
}

float rmRefineCrossing(uint node, vec3 ro, vec3 rd, int material, bool waterRoot,
                       float t0, float f0, float t1, float f1, float eps,
                       out float residual, out int iters) {
    return rmRefineField(1, node, ro, rd, material, waterRoot,
                         t0, f0, t1, f1, eps, residual, iters);
}

// March one layer root, stopping at tMax. Adaptive descent: the ray is
// confined to the current cell's [t, nodeExit] interval and follows stored
// Surface children. Empty and Solid children are skipped (neither can contain
// an isosurface crossing); only node-cap-pruned Surface children fall back to
// the parent trilinear field. Within a cell the field is sphere-traced with the
// node's cached 1/Lipschitz bound (0.5 safety factor when no payload is
// available) and a sign-change bisection refines the crossing. Discarded
// (underground / -Y NormalBrush) surfaces are skipped and the march continues.
// tMax is the nearest hit already found by an earlier root: it clamps the root
// box exit and aborts the loop as soon as the ray reaches it, so a root ordered
// behind a hit costs only its AABB test. Exact: the caller only passes a hit
// distance produced by the same field, and a first crossing at or beyond it can
// never be the nearest.
// Hit acceptance (raster-parity visibility rules).
//   Solid: back-face culling (the raster solid pipeline culls back faces) and
//          DISCARD_BRUSH_INDEX cells are not surfaces at all.
//   Water: the NormalBrush layer defines a water volume, so BOTH the top and
//          bottom water faces are visible (the raster water back-face pass
//          renders the underside when the camera is underwater). Accept
//          horizontal faces with either sign of n.y; reject the near-vertical
//          volume sides, which are the NormalBrush discards that used to
//          appear as water walls.
// Hit acceptance with the actual displaced normal. `baseNormal` is the
// trilinear cell gradient (used to recover the undisplaced shading point);
// `normal` is normal(grad(base - displacement)) and is what visibility,
// lighting, AO, shadow bias and secondary rays consume.
bool rmHitAllowed(uint node, vec3 p, vec3 rd, int material, bool waterRoot,
                  bool frontCrossing, float normalEps, out vec3 baseNormal,
                  out vec3 normal, out float displacement) {
    baseNormal = rmNodeNormal(node, p);
    normal = baseNormal;
    displacement = 0.0;
    if (waterRoot) return abs(normalize(baseNormal).y) > 1.0e-3;
    if (material == RAYMARCH_DISCARD_BRUSH) return false;
    if (ubo.debugMode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) {
        // The field bypasses displacement/CSG in this view; keep the
        // visibility test on the base normal so it shows the original
        // isosurface.
        return dot(normalize(baseNormal), rd) < 0.0;
    }
    if (rmSecondaryCsgActive(material)
#ifndef OCTREE_NO_PROCEDURAL_SDF
        || rmProceduralCsgActive(material)
#endif
        ) {
        // The combined field's gradient is the true surface normal. A CSG
        // field can have a discontinuous gradient at a sharp seam (cube
        // corners, star spikes); if the march arrived from outside, this is
        // still a front crossing and must not be culled just because the
        // finite-difference normal flipped. The shading normal is corrected
        // to face the ray later, so accepting the front crossing preserves
        // closed solids.
        normal = rmCsgNormal(node, p, material, normalEps);
        if (snowActive()) normal = snowAdjustNormal(p, baseNormal, normal);
        return frontCrossing || dot(normalize(normal), rd) < 0.0;
    }
    normal = rmDisplacedNormal(node, material, p, baseNormal, normalEps,
                               displacement);
    if (snowActive()) {
        const float terrainDisplacement = displacement;
        normal = snowAdjustNormal(p, baseNormal, normal);
        displacement = terrainDisplacement + snowHeight(p, baseNormal);
    }
    return dot(normalize(normal), rd) < 0.0;
}

bool rmMarchRoot(uint root, vec3 ro, vec3 rd, vec3 invRd,
                 float tMax, bool haveRootInterval, float rootT0, float rootT1,
                 float tStart,
                 out uint hitNode, out float hitT, out int hitBrush,
                 out vec3 hitNormal, bool waterRoot, int stepBudget) {
    hitNormal = vec3(0.0);
    float t0, t1;
    if (haveRootInterval) {
        // The caller already tested the root's conservative rejection box
        // (displacement/tessellation active) with the same invRd.
        t0 = rootT0;
        t1 = rootT1;
    } else if (!rmRayBoxInv(rmNodeMin(root), rmNodeSize(root), ro, invRd, t0, t1)) {
        rmCount(RM_COUNTER_EARLY_ROOTS);
        return false;
    }
    t1 = min(t1, tMax);
    // Continuation rays start behind the accepted transparent hit. The loop
    // still uses the absolute field so a solid interior is traversed by its
    // distance bound until the next front crossing or the root exit.
    float t = max(max(t0, tStart), 0.0);
    if (t >= t1) {
        rmCount(RM_COUNTER_EARLY_ROOTS);
        return false;
    }
    rmCount(RM_COUNTER_ROOT_MARCHES);
    rmCount(RM_COUNTER_NODE_VISITS);

    uint stackNode[RM_MAX_STACK];
    float stackExit[RM_MAX_STACK];
    int depth = 0;

    uint node = root;
    float nodeExit = t1;

    // Carry-forward sample. The loop evaluates the field at t and then at
    // t+dt; on the next iteration it would evaluate the same node at the same
    // t again. Reuse that exact value when neither the node nor the parameter
    // changed. The cache is invocation-local registers, so it needs no
    // invalidation beyond the equality test.
    uint cachedNode = 0xFFFFFFFFu;
    float cachedT = -1.0;
    float cachedD = 0.0;
    float cachedBase = 0.0;
    float cachedMaxDisp = 0.0;
    float cachedLip = 1.0;
    float cachedClearance = 0.0;
    bool cachedCsg = false;

    // Previous accepted sample of the CURRENT node, for the secant refinement
    // of a hit accepted inside a screen-space-widened tolerance band. Reset on
    // every discard path so a stale bracket is never reused.
    uint prevNode = 0xFFFFFFFFu;
    float prevT = -1.0;
    float prevD = 0.0;
    // True after skipping an all-outside child: the ray is known to approach
    // the next sampled cell from air, even though no sample was taken there.
    bool prevOutside = false;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
    // Last exact sample was inside (used only to permit skipping a virtual
    // cell proven entirely inside after the front crossing was already handled).
    bool vsoPrevInside = false;
    uint vsoPrevInsideNode = 0xFFFFFFFFu;
#endif

    int batchedDescents = 0;
    for (int iter = 0; iter < stepBudget; ++iter) {
        ++rmDebugShadowSteps; // reset by solidShadowTrace; debug telemetry only
        rvmStatStep();
        // An earlier root already found a nearer hit: this march cannot
        // improve it and every candidate from here on is behind tMax.
        if (t >= tMax) return false;
        // Left the current cell: resume the parent (or stop at the root).
        if (t >= nodeExit) {
            if (depth == 0) return false;
            --depth;
            node = stackNode[depth];
            nodeExit = stackExit[depth];
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
            vsoPrevInside = false;
            vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
            continue;
        }

        vec3 p = ro + rd * t;
        float nodeSize = rmNodeSize(node);
        if (rmNodeIsLeaf(node)) rmCount(RM_COUNTER_LEAF_ITERS);
        else rmCount(RM_COUNTER_NONLEAF_ITERS);

        // The step below must never jump over the child cell that contains p:
        // stored Surface children are only noticed when the sample lands inside
        // them, and a thin front-face shell is much smaller than the distance
        // step that a coarse parent field (pruned children or the distance LOD
        // gate) produces. Clamp every step to this child's exit so the ray
        // visits the next cell (and descends into a Surface child) instead of
        // skipping it. When the LOD gate stops descending, cellExit stays at
        // nodeExit and the parent field is sampled for the whole node.
        float cellExit = nodeExit;

        // Distance-adaptive LOD gate. Once this cell is no larger than the
        // screen-space target for the current ray distance, keep sampling its
        // trilinear field for the rest of the cell instead of descending into
        // the stored children. The children remain available to the hit-time
        // ring reconstruction; only the march itself is coarsened. At close
        // range the target is below the leaf size, so lod 0 is still reached.
        // Water roots use a finer target (RM_WATER_LOD_SCALE): their prisms are
        // only a few metres thick and a solid-rate cell samples over them.
        const float lodCell =
            rmLodCellSize(t) * (waterRoot ? RM_WATER_LOD_SCALE : 1.0);
        bool descend = !rmNodeIsLeaf(node) && nodeSize > lodCell;
        if (!descend) rmCount(RM_COUNTER_LOD_STOPS);

        // Descend into the child cell containing p. Select the cell at a small
        // forward nudge: after a cell skip/exit t lands exactly on a shared
        // face, where floor(local*2) rounds back into the cell being left and
        // the child ray-box test can report c1<=0. The default cellExit then
        // stays at the parent's exit, so the same node is re-entered with a
        // far-too-large interval and every sibling in between is skipped (the
        // observed cause of the missing terrain). The nudge is negligible at
        // cell scale but strictly inside the cell the ray is about to enter.
        if (descend) {
            vec3 mn = rmNodeMin(node);
            float nudge, tn, childSize;
            vec3 pn, childMin;
            int slot;
            rmChildCellAt(mn, nodeSize, t, ro, rd, nudge, tn, pn,
                          childSize, childMin, slot);
            float c1;
            if (!rmChildCellExit(pn, childMin, childSize, rd, invRd,
                                 (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                 c1)) {
                // Degenerate slab/ray-plane result: advance a hair and retry.
                t = min(t + nudge, nodeExit);
                continue;
            }
            cellExit = min(nodeExit, tn + c1);
            int child = rmNodeChild(node, slot);

            if (child >= 0) {
                if (depth < RM_MAX_STACK) {
                    stackNode[depth] = node;
                    stackExit[depth] = nodeExit;
                    ++depth;
                    node = uint(child);
                    nodeExit = cellExit;
                    rmCount(RM_COUNTER_NODE_VISITS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                    vsoPrevInside = false;
                    vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
                    if ((pc.flags & RM_FLAG_BATCH_DESCENT) != 0u) {
                        // Pure hierarchy descent needs no field sample and no
                        // budget iteration: undo the loop increment so this
                        // descent is folded into the current iteration. The
                        // accepted hit records the true total (iteration +
                        // batched descents) for debug-view parity.
                        ++batchedDescents;
                        --iter;
                    }
                    continue; // p is already inside the child: keep t
                }
            } else if (!rmNodeChildPruned(node, slot) &&
                       rmNodeChildType(node, slot) != RM_TYPE_SURFACE) {
                // Empty (all-outside) or Solid (all-inside): the unbumped
                // isosurface cannot pass through, so skip to the child's
                // ray-box exit without sampling. Pruned SURFACE children also
                // have no stored index, but their pruned bit keeps them out of
                // this branch: they fall through to the parent field below.
                //
                // Tessellation bump: base - disp CAN cross inside this child
                // even though the child's own corners are all one sign (the
                // bump pushes the rasterized surface across cell borders), so
                // while this node's material is displaced, keep sampling the
                // parent field instead of skipping. Without an active bump the
                // skip is exact and stays enabled.
                // Water roots never carry the solid material bump (see
                // rmField), so their Empty/Solid children keep the exact skip
                // and must not fall back to the parent field.
                int bumpBrush = rmCachedBrush(node);
                const int childType = rmNodeChildType(node, slot);
                const bool childBoundOpt =
                    (pc.flags & RM_FLAG_CHILD_DISP_BOUNDS) != 0u;
                const bool matDispActive = brushIsValid(bumpBrush) &&
                    rmDisplacementActive(bumpBrush);
                const bool snowBump = !waterRoot && snowActive() &&
                    (childBoundOpt ? brushIsValid(bumpBrush) : true);
                bool bumpActive;
                if (childBoundOpt)
                    bumpActive = !waterRoot && (snowBump || matDispActive);
                else
                    bumpActive = !waterRoot &&
                        (snowActive() || matDispActive);
                // A confined secondary-SDF CSG (intersection/subtraction)
                // cannot cross the primary isosurface from outside, so an
                // all-outside child can never contain its zero set even though
                // the material reports displacement active. The shadow path
                // uses the same rule; both then skip empty space exactly.
                bool emptySkip = !waterRoot && brushIsValid(bumpBrush) &&
                    rmCsgConfinedToBase(bumpBrush) &&
                    childType == RM_TYPE_EMPTY;
                // Displaced/procedural materials: skip a child only when the
                // base field stays beyond the global displacement bound over
                // the whole child (conservative centre/Lipschitz test).
                bool displacedSkip = false;
                float childDispBound = 0.0;
                float childSnowBound = 0.0;
                // CSG secondary fields can carve or add inside deep solid
                // children far from the primary surface, so they keep the
                // original suspended-skip path; offset/snow/procedural
                // displacements are bounded by the global band and may skip.
                if (bumpActive && !emptySkip && brushIsValid(bumpBrush) &&
                    !rmSecondaryCsgActive(bumpBrush)) {
                    if (childBoundOpt) {
                        childSnowBound =
                            snowBump ? snowHeightBound() : 0.0;
                        childDispBound = matDispActive
                            ? rmDisplacementBoundForMaterial(bumpBrush) : 0.0;
                    } else {
                        childSnowBound = 0.0;
                        childDispBound = rmDisplacementBoundForMaterial(bumpBrush) +
                                         (snowActive() ? snowHeightBound() : 0.0);
                    }
                    displacedSkip = rmCanSkipDisplacedChild(
                        node, childType, childMin, childSize,
                        childDispBound, childSnowBound);
                }
                if (!bumpActive || emptySkip || displacedSkip) {
                    rmCount(RM_COUNTER_CHILD_SKIPS);
                    prevOutside = childType == RM_TYPE_EMPTY;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                    vsoPrevInside = false;
                    vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
                    t = max(cellExit, t + nudge); // nudge guards a zero-length skip
                    if (rmTransportIntervalMerge()) {
                        // Interval merging (transport flag D): coalesce adjacent
                        // provably-skipped Empty/Solid child cells of this parent
                        // into one traversal event. Non-displaced children use
                        // the exact occupancy rule; displaced/snow/CSG roots
                        // only merge siblings that pass the same conservative
                        // rmCanSkipDisplacedChild test as the single-child path.
                        const int mergeBudget = int(min(pc.transportMediumSteps, 8u));
                        for (int merge = 0; merge < mergeBudget; ++merge) {
                            if (t >= nodeExit || t >= tMax) break;
                            float tm = t + nudge;
                            if (tm >= nodeExit) break;
                            vec3 pm = ro + rd * tm;
                            vec3 localM = (pm - mn) / max(nodeSize, 1.0e-8);
                            ivec3 cellM = clamp(ivec3(floor(localM * 2.0)),
                                                ivec3(0), ivec3(1));
                            int slotM = cellM.x * 4 + cellM.y * 2 + cellM.z;
                            int childM = rmNodeChild(node, slotM);
                            if (childM >= 0 || rmNodeChildPruned(node, slotM)) break;
                            int childTypeM = rmNodeChildType(node, slotM);
                            if (childTypeM == RM_TYPE_SURFACE) break;
                            vec3 childMinM = mn + vec3(cellM) * childSize;
                            if (bumpActive) {
                                bool emptySkipM = !waterRoot &&
                                    brushIsValid(bumpBrush) &&
                                    rmCsgConfinedToBase(bumpBrush) &&
                                    childTypeM == RM_TYPE_EMPTY;
                                bool displacedSkipM = false;
                                if (!emptySkipM && brushIsValid(bumpBrush) &&
                                    !rmSecondaryCsgActive(bumpBrush)) {
                                    displacedSkipM = rmCanSkipDisplacedChild(
                                        node, childTypeM, childMinM, childSize,
                                        childDispBound, childSnowBound);
                                }
                                if (!emptySkipM && !displacedSkipM) break;
                            }
                            float c1m;
                            if (!rmChildCellExit(
                                    pm, childMinM, childSize, rd, invRd,
                                    (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                    c1m))
                                break;
                            prevOutside = childTypeM == RM_TYPE_EMPTY;
                            t = max(min(nodeExit, tm + c1m), tm);
                            rmCount(RM_COUNTER_CHILD_SKIPS);
                        }
                    }
                    continue;
                }
            }
            // Pruned surface child (also: stack exhausted): keep sampling the
            // parent field, but only up to the end of this child cell.
        } else if ((pc.flags & RM_FLAG_COARSE_LOD_CHILD_SKIP) != 0u &&
                   !rmNodeIsLeaf(node)) {
#ifndef OCTREE_NO_COARSE_LOD_SKIP
            // The distance LOD stopped descent, so the parent trilinear field
            // is sampled below. Stored non-surface child metadata still proves
            // that a child cell cannot contain the unbumped surface; skip that
            // cell interval instead of sampling sign-definite field. Restricted
            // to globally non-bumped scenes (no displacement master, no snow)
            // or water roots (which never take the material bump) so the
            // proof is exact; bumped fields keep the legacy sampling path.
            const bool coarseBump = !waterRoot &&
                (ubo.displacementEnabled != 0u ||
                 ubo.tessellationEnabled != 0u || snowActive());
            if (!coarseBump) {
                const vec3 mn = rmNodeMin(node);
                float nudge, tn, childSize;
                vec3 pn, childMin;
                int slot;
                rmChildCellAt(mn, nodeSize, t, ro, rd, nudge, tn, pn,
                              childSize, childMin, slot);
                if (tn < nodeExit) {
                    const int child = rmNodeChild(node, slot);
                    if (child < 0 && !rmNodeChildPruned(node, slot)) {
                        const int childType = rmNodeChildType(node, slot);
                        if (childType != RM_TYPE_SURFACE &&
                            (childType == RM_TYPE_EMPTY ||
                             childType == RM_TYPE_SOLID)) {
                            float c1c;
                            if (rmChildCellExit(
                                    pn, childMin, childSize, rd, invRd,
                                    (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                    c1c)) {
                                rmCount(RM_COUNTER_CHILD_SKIPS);
                                prevOutside = childType == RM_TYPE_EMPTY;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                                vsoPrevInside = false;
                                vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
                                t = max(min(nodeExit, tn + c1c), t + nudge);
                                continue;
                            }
                        }
                    }
                }
            }
#endif // OCTREE_NO_COARSE_LOD_SKIP
        }

#ifdef OCTREE_VIRTUAL_SDF_OCTREE
        // Experimental SVSO: skip/reject virtual cells for procedural fields
        // before evaluating the exact field at t. The exact march remains the
        // leaf fallback and the sole authority for accepted hits.
        if (rmVsoLocalEnabled() && !waterRoot && !vsoBudgetExhausted) {
            int vsoMaterial = rmCachedBrush(node);
            bool vsoPrevInsideNodeOk =
                vsoPrevInside && vsoPrevInsideNode == node;
            if (rmVsoMaterialProcedural(vsoMaterial)) {
                float vsoNewT;
                bool vsoNewInside, vsoNewOutside;
                if (rmVsoAdvance(node, vsoMaterial, ro, rd, invRd, t,
                                 cellExit, vsoPrevInsideNodeOk, vsoNewT,
                                 vsoNewInside, vsoNewOutside) &&
                    vsoNewT > t) {
                    t = vsoNewT;
                    cachedNode = 0xFFFFFFFFu;
                    cachedT = -1.0;
                    prevNode = 0xFFFFFFFFu;
                    prevOutside = vsoNewOutside;
                    vsoPrevInside = vsoNewInside;
                    vsoPrevInsideNode = vsoNewInside ? node : 0xFFFFFFFFu;
                    continue;
                }
            }
        }
#endif

        int material = rmCachedBrush(node);
        float baseD;
        float maxDisp;
        float lip;
        float clearance;
        bool csgD;
        float d;
        if (node == cachedNode && t == cachedT) {
            // Exact reuse: same node, same parameter, same expression.
            rmCount(RM_COUNTER_CARRY_HITS);
            d = cachedD;
            baseD = cachedBase;
            maxDisp = cachedMaxDisp;
            lip = cachedLip;
            clearance = cachedClearance;
            csgD = cachedCsg;
        } else {
            rmCount(RM_COUNTER_FIELD_EVALS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
            ++vsoRayExactFieldEvals;
            if (brushIsProcedural(material)) ++vsoRayExactProcFieldEvals;
#endif
            d = rmFieldExLip(node, p, material, waterRoot, baseD, maxDisp,
                             csgD, lip, clearance);
        }
        if (isnan(d)) d = 1.0; // defensive: never let a bad sample freeze the march
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
        vsoPrevInside = (d <= 0.0);
        vsoPrevInsideNode = node;
#endif
        float eps = rmHitEpsilon(nodeSize, t);
        // The stellated icosahedron is deliberately sharp: its conservative
        // plane field approaches zero on the circumsphere between spikes. A
        // screen-pixel epsilon can accept that near-zero shell as a surface.
        // Cap the tolerance for a CSG field that includes the star; the real
        // spike surface is still resolved by the bracket refinement.
        if (csgD && brushIsValid(material) &&
            (int(materials[brushBaseIndex(material)].patternParams.x) ==
                 RM_PATTERN_STAR_ICOSAHEDRON ||
             int(materials[brushBaseIndex(material)].patternBlendParams.x) ==
                 RM_PATTERN_STAR_ICOSAHEDRON)) {
            eps = min(eps, max(nodeSize * 5.0e-4, 1.0e-4));
        }

        // Cross-node front crossing. A cell boundary (including the LOD
        // gate's parent/child switch) can fall between the last outside sample
        // and the first sample in the next node, and skipping an all-outside
        // child can enter a Surface cell whose coarse trilinear field already
        // reads inside; the within-node d>0 -> dNext<=0 path never sees either
        // pair. Accept the entry sample as a front crossing instead of
        // silently skipping the surface and later hitting the back face. For a
        // displaced/CSG field the secondary part is world-global and the
        // finite-difference hit is safe; the same-material check avoids
        // treating a material seam as a crossing there.
        bool fromOutside = prevOutside ||
            (prevNode != 0xFFFFFFFFu && prevNode != node && prevD > 0.0);

        // Candidate-hit acceptance funnel: cross-node front crossing, the
        // tolerance-band hit and the within-cell sign-change refinement all
        // reach rmHitAllowed() through this single static call site. The NIR
        // inliner expands a callee per call site, so the previous three sites
        // duplicated the complete normal/field evaluator three times.
        bool advanceOuter = false;
        int hitAttempt = 0; // 0 = cross-node, 1 = tolerance, 2 = sign change
        while (hitAttempt < 3) {
            float tHit = t;
            bool frontCrossing = false;
            bool haveCandidate = false;
            float candDebugStep = 0.0;
            float candDebugResidual = abs(d);
            int candDebugRefineIters = 0;
            int refineMode = -1;
            float refineA0 = 0.0, refineA1 = 0.0;
            float refineB0 = 0.0, refineB1 = 0.0;

            if (hitAttempt == 0) {
                if (fromOutside && d <= 0.0 &&
                    (!csgD || (prevNode != 0xFFFFFFFFu &&
                               rmCachedBrush(prevNode) == material))) {
                    frontCrossing = true;
                    candDebugStep = abs(t - prevT);
                    haveCandidate = true;
                } else {
                    prevOutside = false;
                    hitAttempt = 1;
                    continue;
                }
            } else if (hitAttempt == 1) {
                prevOutside = false;
                if (abs(d) <= eps) {
                    // Screen-space tolerance: the accepted sample can sit up
                    // to `eps` before the true crossing. Refine with the secant
                    // of the two same-node bracket samples, clamped to the band.
                    if (ubo.raymarchScreenEps > 0.0 && prevNode == node) {
                        refineMode = 0;
                        refineA0 = prevT; refineA1 = prevD;
                        refineB0 = t; refineB1 = d;
                    }
                    // Raster-parity visibility: solid back faces and
                    // DISCARD_BRUSH_INDEX cells are not shaded; water accepts
                    // only the +Y surface, not the volume sides/bottom.
                    frontCrossing = (prevNode == node && prevD > 0.0);
                    candDebugStep =
                        (prevNode == node) ? abs(t - prevT) : 0.0;
                    haveCandidate = true;
                } else {
                    hitAttempt = 2;
                    continue;
                }
            } else {
                // Conservative sphere-trace step. rmFieldExLip returns a
                // proven Lipschitz bound `lip` and a guaranteed lower bound
                // `clearance` on the true combined |F| at this sample.
                float stepLen = RM_STEP_ETA * clearance / max(lip, 1.0e-6);
                // Confined secondary CSG (intersection/subtraction): F >=
                // base > 0 whenever base > 0, so base/L_B is also a valid safe
                // step.
                if (csgD && baseD > 0.0 && rmCsgConfinedToBase(material)) {
                    float confined =
                        RM_STEP_ETA * baseD / max(rmNodeLipBound(node), 1.0e-6);
                    if (confined > stepLen) stepLen = confined;
                }
                stepLen = rmClampToMaterialCell(material, node, p, rd, t,
                                                stepLen);
                float tNext = min(t + stepLen, cellExit);
                // Numerical guard: a zero/negative step would spin the
                // bounded loop for its whole budget on one sample. Advance a
                // hair or leave the cell.
                if (!(tNext > t)) {
                    float tAdvance = min(
                        t + max(1.0e-7 * max(1.0, abs(t)), 1.0e-9), nodeExit);
                    if (!(tAdvance > t)) return false;
                    t = tAdvance;
                    prevNode = 0xFFFFFFFFu;
                    advanceOuter = true;
                    break;
                }
                float dNextBase;
                float dNextMax;
                float dNextLip;
                float dNextClear;
                bool dNextCsg;
                rmCount(RM_COUNTER_FIELD_EVALS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                ++vsoRayExactFieldEvals;
                if (brushIsProcedural(material))
                    ++vsoRayExactProcFieldEvals;
#endif
                float dNext = rmFieldExLip(node, ro + rd * tNext, material,
                                           waterRoot, dNextBase, dNextMax,
                                           dNextCsg, dNextLip, dNextClear);
                if (isnan(dNext)) {
                    // Cache only finite values: the displacement branch
                    // consumes baseD/maxDisp too, and a NaN there would poison
                    // the next reuse.
                    dNext = -1.0;
                    dNextBase = -1.0;
                    dNextMax = 0.0;
                    dNextLip = 1.0;
                    dNextClear = 0.0;
                    dNextCsg = false;
                }

                // Sign change inside this cell: safeguarded secant/bisection.
                if (d > 0.0 && dNext <= 0.0) {
                    refineMode = 1;
                    refineA0 = t; refineA1 = d;
                    refineB0 = tNext; refineB1 = dNext;
                    frontCrossing = true;
                    candDebugStep = stepLen;
                    haveCandidate = true;
                } else {
                    cachedNode = node;
                    cachedT = tNext;
                    cachedD = dNext;
                    cachedBase = dNextBase;
                    cachedMaxDisp = dNextMax;
                    cachedLip = dNextLip;
                    cachedClearance = dNextClear;
                    cachedCsg = dNextCsg;
                    // Bracket endpoint for the next iteration's hit refinement.
                    prevNode = node;
                    prevT = t;
                    prevD = d;
                    t = tNext;
                    break;
                }
            }

            if (!haveCandidate) continue;
            if (refineMode >= 0) {
                float refineResidual;
                int refineIters;
                tHit = rmRefineField(refineMode, node, ro, rd, material,
                                     waterRoot, refineA0, refineA1, refineB0,
                                     refineB1, eps, refineResidual,
                                     refineIters);
                if (refineMode == 1) {
                    candDebugResidual = refineResidual;
                    candDebugRefineIters = refineIters;
                }
            }
            float normalEps = clamp(rmPixelWorldSize(tHit) * 0.5,
                                    nodeSize * 2.0e-4, nodeSize * 0.05);
            vec3 candidateBase, candidateNormal;
            float candidateDisp;
            if (rmHitAllowed(node, ro + rd * tHit, rd, material, waterRoot,
                             frontCrossing, normalEps, candidateBase,
                             candidateNormal, candidateDisp)) {
                hitNode = node;
                hitT = tHit;
                hitBrush = material;
                hitNormal = candidateNormal;
                rmDebugIterations = iter + batchedDescents;
                rmDebugStep = candDebugStep;
                rmDebugResidual = candDebugResidual;
                rmDebugRefineIters = candDebugRefineIters;
                rmDebugDisplacement = candidateDisp;
                rmDebugBound = maxDisp;
#ifndef OCTREE_NO_HIT_STACK
                rmHitStackDepth = depth;
                rmHitStackRoot = root;
                for (int i = 0; i < depth; ++i)
                    rmHitStackNode[i] = stackNode[i];
#endif
                return true;
            }
            if (hitAttempt == 0) {
                prevOutside = false;
                hitAttempt = 1;
                continue;
            }
            rmCount(RM_COUNTER_DISCARD_SKIPS);
            if (hitAttempt == 1) {
                t += rmRejectStepConservative(clearance, lip, t);
            } else {
                // tHit moved at most |tHit - t| from the sampled point;
                // remove that much from the conservative clearance.
                float rejectClearance =
                    max(clearance - lip * abs(tHit - t), 0.0);
                t = tHit + rmRejectStepConservative(rejectClearance, lip, tHit);
            }
            prevNode = 0xFFFFFFFFu;
            advanceOuter = true;
            break;
        }
        if (advanceOuter) continue;
    }
    return false;
}

#ifndef OCTREE_TRACE_ONLY
// ── Hit shading payload (primary surface and underwater bed) ──────────────
// Reconstruct the same undisplaced base point / material blend / normal the
// raster TES + TCS produce for the triangle under a marched hit. Shared by the
// primary hit and by the lake bed traced for water refraction.
struct RmHitShading {
    vec3 basePos;
    vec3 baseNormal;
    vec3 normal;
    RmSurfaceBlend blend;
    uint blendCell;
    float ao;        // SDF occlusion of the displaced surface (1 = open)
    float dispBound; // |displacement| bound (shadow bias / debug)
    float shadowBias; // extra world-space SDF shadow-origin bias (CSG)
    float snowCoverage; // snow albedo coverage at the hit (0 = bare)
};

// SDF ambient occlusion of the displaced surface. Four hemisphere probes on a
// rotated tangent basis sample the SAME field the camera march uses; a probe
// that lands close to or inside the surface contributes occlusion. A plane
// (field ~= distance) contributes nothing because the probe threshold is
// below the geometric distance along a tilted ray, so only real displaced
// overhangs / peaks darken the crevices. This is multiplied with the material
// AO texture; it is not a replacement for it.
float rmSdfAO(uint rootNode, uint hitNode, vec3 p, vec3 n, int material,
              float radius) {
    if (ubo.ambientOcclusionEnabled == 0u || ubo.displacementAOEnabled == 0u ||
        !rmFieldDisplacementActive(material) || !(radius > 0.0)) return 1.0;

    vec3 up = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(up, n));
    vec3 b = cross(n, t);

    float occ = 0.0;
    float thresh = radius * 0.35;
    for (int i = 0; i < 4; ++i) {
        float ang = (float(i) + 0.5) * 1.57079632679;
        vec3 dir = normalize(n * 0.8 +
                             (cos(ang) * t + sin(ang) * b) * 0.6);
        vec3 q = p + dir * radius;
        bool nonSurface;
        uint id = rmFindNodeFromStack(rootNode, hitNode, q, nonSurface);
        if (id == RM_INVALID_NODE || nonSurface) continue;
        int probeMat = rmRingMaterial(id);
        float bBase, bMax;
        float f = rmField(id, q, probeMat, false, bBase, bMax);
        if (!rmIsFinite(f)) continue;
        float o = clamp((thresh - f) / thresh, 0.0, 1.0);
        occ += o * o;
    }
    return clamp(1.0 - 0.5 * occ, 0.0, 1.0);
}

// Debug-only reconstruction of the solid hit normal used by the displacement
// diagnostic views and the shadow-debug ray origin. It mirrors the normal
// selection in rmResolveHitShading() without resolving the full shading payload
// (which would duplicate the complete resolver in this module).
vec3 rmDebugSolidNormal(uint rootNode, uint node, int material, vec3 hitPos,
                        vec3 rd, vec3 acceptedNormal) {
    vec3 baseNormal = rmNodeNormal(node, hitPos);
    if (dot(baseNormal, baseNormal) <= 1.0e-12) {
        baseNormal = (dot(acceptedNormal, acceptedNormal) > 1.0e-12)
            ? normalize(acceptedNormal) : vec3(0.0, 1.0, 0.0);
    }
#ifndef OCTREE_NO_PROCEDURAL_SDF
    const bool procCsg = rmProceduralCsgActive(material);
#else
    const bool procCsg = false;
#endif
    const bool csg = rmSecondaryCsgActive(material) || procCsg;
    vec3 n;
    if (csg || rmFieldDisplacementActive(material)) {
        n = (dot(acceptedNormal, acceptedNormal) > 1.0e-12)
            ? normalize(acceptedNormal) : baseNormal;
    } else {
        // Undisplaced solid: ring-blended per-cell normal with direct gradient
        // fallback, matching rmResolveHitShading().
        vec3 fallbackNormal = baseNormal;
        if (dot(fallbackNormal, fallbackNormal) <= 1.0e-12)
            fallbackNormal = rmNodeNormal(node, hitPos);
        const float ringFootprint =
            rmLodCellSize(length(hitPos - ubo.viewPosition)) * RM_RING_LOD_FACTOR;
        uint blendCell;
        RmSurfaceBlend blend;
        if (rmNodeSize(node) <= ringFootprint) {
            blendCell = node;
            blend = rmDefaultBlend(node);
        } else {
            bool nonSurface;
            blendCell = rmFindNodeFromStack(rootNode, node, hitPos, nonSurface);
            if (blendCell == RM_INVALID_NODE || nonSurface) blendCell = node;
            blend = rmBlendAtHit(rootNode, blendCell, hitPos);
        }
        n = (dot(blend.normal, blend.normal) > 1.0e-12)
            ? normalize(blend.normal) : fallbackNormal;
    }
    if (dot(n, rd) > 0.0) n = -n;
    return n;
}

RmHitShading rmResolveHitShading(uint rootNode, uint node, int material,
                                 vec3 hitPos, vec3 rd, vec3 acceptedNormal) {
    RmHitShading h;
    // Recover the UNDISPLACED base point for material sampling: the height map
    // is evaluated at the base vertex and the offset is applied along the base
    // normal. Two fixed-point steps converge for offsets small relative to the
    // feature scale. `acceptedNormal` is the displaced normal (the true
    // surface normal); the base normal is recomputed from the trilinear field
    // and used ONLY for this inverse mapping, never for lighting.
#ifndef OCTREE_NO_PROCEDURAL_SDF
    const bool procCsg = rmProceduralCsgActive(material);
#else
    const bool procCsg = false;
#endif
    const bool csg = rmSecondaryCsgActive(material) || procCsg;
    vec3 baseNormal = rmNodeNormal(node, hitPos);
    if (dot(baseNormal, baseNormal) <= 1e-12) {
        baseNormal = (dot(acceptedNormal, acceptedNormal) > 1e-12)
            ? normalize(acceptedNormal) : vec3(0.0, 1.0, 0.0);
    }
    // Fixed-point displacement inversion. One rmDisplacement()/snowHeight()
    // call site covers the initial hit sample and both refinement iterations
    // (the NIR inliner duplicates them per static site otherwise).
    float hitDisplacement = 0.0;
    h.basePos = hitPos;
    for (int iter = 0; iter <= 2; ++iter) {
        vec3 sampleP = hitPos;
        if (iter > 0) {
            if (hitDisplacement == 0.0) break;
            baseNormal = rmNodeNormal(node, h.basePos);
            sampleP = h.basePos;
        }
        const float terrainDisp = csg ? 0.0
            : rmDisplacement(node, material, sampleP, baseNormal);
        const float snowDisp = snowActive()
            ? snowHeight(sampleP, baseNormal) : 0.0;
        hitDisplacement = terrainDisp + snowDisp;
        if (iter > 0 || hitDisplacement != 0.0)
            h.basePos = hitPos - baseNormal * hitDisplacement;
    }
    h.baseNormal = baseNormal;

    // R3: skip the ring when the hit cell is already at the LOD target. The
    // footprint is measured from the camera to the hit point: for the primary
    // ray this is exactly the march's t (hitPos = viewPosition + rd * t), and a
    // secondary lobe hit is measured by its true on-screen size, which only
    // makes the gate more conservative.
    uint blendCell;
    const float ringFootprint =
        rmLodCellSize(length(hitPos - ubo.viewPosition)) * RM_RING_LOD_FACTOR;
    if (rmNodeSize(node) <= ringFootprint) {
        blendCell = node;
        // Stored material/type/UV/HSV, zero corner normal (the caller keeps the
        // march's analytic normal).
        h.blend = rmDefaultBlend(node);
    } else {
        // The raster material blend belongs to the base (undisplaced) cell: use
        // that cell when it is in the table, otherwise the hit's own cell.
        bool baseCellNonSurface;
        blendCell = rmFindNodeFromStack(rootNode, node, h.basePos, baseCellNonSurface);
        if (blendCell == RM_INVALID_NODE || baseCellNonSurface) blendCell = node;
        // A CSG hit has no undisplaced base point; the ring must not apply the
        // surface-displacement corner offset.
        h.blend = rmBlendAtHit(rootNode, blendCell, h.basePos);
    }

    // True displacement: use normal(grad(base - disp)) computed by
    // rmDisplacedNormal at the accepted hit; CSG uses the combined-field
    // gradient. The undisplaced solid path must use the ring's interpolated
    // base normal when the ring reconstructed one: the raw per-cell trilinear
    // gradient jumps at every octree cell boundary and visibly facets smooth
    // terrain (the same seams the water path avoids with this same blend).
    if (csg) {
        // rmHitAllowed already solved the combined-field gradient.
        h.normal = (dot(acceptedNormal, acceptedNormal) > 1e-12)
            ? normalize(acceptedNormal) : baseNormal;
    } else if (rmFieldDisplacementActive(material)) {
        // rmHitAllowed already evaluated normal(grad(base - disp)) at this
        // exact hit (same base normal and epsilon) and used it for the
        // visibility test. Re-running the four-tap displacement gradient here
        // duplicated that work. Reuse the accepted normal.
        h.normal = (dot(acceptedNormal, acceptedNormal) > 1.0e-12)
            ? normalize(acceptedNormal) : baseNormal;
    } else {
        // Undisplaced solid: use the ring-blended per-cell normals when the
        // ring is active, exactly like raster vertex-normal interpolation.
        // Fall back to the direct cell gradient when the ring was gated off or
        // could not reconstruct a valid fan (degenerate/isolated cells).
        vec3 fallbackNormal = baseNormal;
        if (dot(fallbackNormal, fallbackNormal) <= 1e-12) {
            fallbackNormal = rmNodeNormal(node, hitPos);
        }
        h.normal = (dot(h.blend.normal, h.blend.normal) > 1e-12)
            ? normalize(h.blend.normal) : fallbackNormal;
    }
    if (dot(h.normal, rd) > 0.0) h.normal = -h.normal; // front surface only
    h.blendCell = blendCell;
    // Snow coverage is resolved in the shared shading body from the same
    // screen-space geometric normal the raster path uses. The per-cell hit
    // normal jumps at octree seams, so evaluating the slope gate here with
    // it switched whole cells between snow and bare terrain and produced a
    // visible cell-sized grid on snowfields. A negative coverage defers the
    // evaluation to shadeSolidSurface().
    h.snowCoverage = snowActive() ? -1.0 : 0.0;

    // Displacement-aware SDF AO: probe radius covers the material's offset
    // amplitude and half a feature wavelength, clamped to the hit cell so the
    // probes stay in the node table region the march already sampled.
    RmDisplacement d = rmDisplacementParams(material);
    // CSG hits are not a surface offset; the shadow bias must follow the
    // inherited cell size, not the (potentially huge) secondary bounds.
    // Snow adds a smooth positive offset on top of every solid shape.
    h.dispBound = csg ? 0.0
                      : d.maxAbs + (snowActive() ? snowHeightBound() : 0.0);
    // CSG hits need their own world-space shadow bias. The combined field is
    // not a unit-distance field: an accepted hit can sit a visible fraction of
    // a feature inside the zero set in world units, and a unit-SDF-style
    // bias (node epsilon) leaves the shadow origin within that shell, where
    // a shallow Perlin/platonic field still reads as inside and self-shadows
    // pixel by pixel. Use a small fraction of the pattern's declared feature
    // wavelength (`repeat * 0.10`, the same band the march resolves).
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (csg && procCsg) {
        // Procedural 3D CSG surfaces can sit inside carved joints or on
        // protruding bricks; bias the shadow origin by a fraction of the
        // declared feature/relief band instead of the texture repeat cell.
        float wavelength = rmDisplacementWavelengthForNode(node, material);
        h.shadowBias = max(wavelength, d.maxAbs) * 0.025;
    } else
#endif
    {
        h.shadowBias = csg ? max(d.patternRepeat, 1.0e-4) * 0.10 * 0.025 : 0.0;
    }
    h.ao = 1.0;
    float aoRadius = 0.0;
    if (d.enabled) {
        float wavelength = rmDisplacementWavelengthForNode(node, material);
        aoRadius = max(d.maxAbs * 2.0, wavelength * 0.5);
    }
    if (snowActive()) {
        aoRadius = max(aoRadius, max(snowHeightBound() * 2.0,
                                     snowFeatureWavelength() * 0.25));
    }
    if (aoRadius > 0.0) {
        aoRadius = clamp(aoRadius, rmNodeSize(node) * 5.0e-4,
                         rmNodeSize(node) * 0.5);
        h.ao = rmSdfAO(rootNode, node, hitPos, h.normal, material, aoRadius);
    }
    return h;
}

// Fill the fragment globals shadeSolidSurface() reads. gl_FragDepth is NOT
// touched here: the primary hit owns the depth of the water/solid surface,
// while a secondary (underwater bed) shading pass must not overwrite it.
void rmWriteFragGlobals(vec3 hitPos, RmHitShading h) {
    fragPosWorld = hitPos;
    fragPosWorldNotDisplaced = h.basePos;
    fragNormal = h.normal;
    fragSharpNormal = h.normal;
    fragTexIndices = h.blend.indices;
    fragTextureTypes = h.blend.types;
    fragTexWeights = h.blend.weights;
    fragHSV = h.blend.hsv;
    // Interpolated per-vertex UV scale (OctreeNode::data), matching the
    // raster's interpolated fragUV.
    fragUV = h.blend.uv;
    fragUVScale0 = h.blend.uvScales[0];
    fragUVScale1 = h.blend.uvScales[1];
    fragUVScale2 = h.blend.uvScales[2];
    // Same feed the TES writes (tess levels / 16, clamped to the heat range).
    // The raster's tess levels are per base cell, not per bumped hit.
    fragTessLevel = vec3(rmTessLevel(h.blendCell, rmCachedBrush(h.blendCell), h.basePos));
    fragSdfAO = h.ao;
    fragDisplacementBound = h.dispBound;
    fragShadowBias = h.shadowBias;
    fragSnowCoverage = h.snowCoverage;
}

#endif // !OCTREE_TRACE_ONLY

// Front-to-back root scheduling shared by the primary march and the water
// lobes. Each entry is the root's ray interval entry parameter; sorting by
// entry lets a root behind an already-found hit be skipped without marching
// it. The rejection box (see rmRootTestBox) is a conservative bound on every
// point the root march can sample, so a missed or behind-origin box cannot
// hide a crossing.
struct RmRootInterval {
    uint root;
    float t0;
    float t1;
};

// Stable insertion into the ascending-t0 list: roots with the same entry keep
// their table order, so exact ties select the same root as the old unsorted
// loop. t1 is retained so the march can reuse the caller's rejection-box slab
// result when displacement/tessellation is active.
void rmInsertRootInterval(inout RmRootInterval iv[RM_MAX_ROOTS],
                          inout int count, uint root, float t0, float t1) {
    int j = count;
    while (j > 0 && iv[j - 1].t0 > t0) {
        iv[j] = iv[j - 1];
        --j;
    }
    iv[j].root = root;
    iv[j].t0 = t0;
    iv[j].t1 = t1;
    ++count;
}

// Secondary/continuation traces see at most a handful of layer roots. Keep
// their interval schedule compact (8 entries instead of the primary's 32) and
// fall back to the historical unsorted loop when a scene exposes more; this
// avoids reserving a 32-entry invocation-local array in the shading modules.
const int RM_SECONDARY_MAX_ROOTS = 8;

void rmInsertSecondaryRootInterval(
    inout RmRootInterval iv[RM_SECONDARY_MAX_ROOTS],
    inout int count, uint root, float t0, float t1) {
    int j = count;
    while (j > 0 && iv[j - 1].t0 > t0) {
        iv[j] = iv[j - 1];
        --j;
    }
    iv[j].root = root;
    iv[j].t0 = t0;
    iv[j].t1 = t1;
    ++count;
}

// Root rejection box. The stored-cell surface AABB bounds the unbumped
// isosurface exactly, but solid displacement/snow can move the surface outside
// those cells, so the solid box expands by the conservative bounds. Water
// roots never take the material bump (rmField), so their surface AABB stays
// exact and also keeps the march out of the empty water-volume cells.
//
// The expanded box is clamped to the root node cube. rmMarchRoot descends the
// root node's stored cells inside that cube; a rejection box extending past
// the cube would hand rmMarchRoot an end plane beyond its last cell, where
// rmChildExitFast rejects every axis (exit plane behind the nudged point) and
// the traversal falls back to a fixed hair-length nudge per iteration until the
// step budget is exhausted. Clamping keeps the box conservative for rejection
// and sorting while guaranteeing the marched interval stays inside the root
// cube.
void rmRootTestBox(uint root, out vec3 mn, out vec3 mx) {
    const uint node = rmRoots[root].node;
    const vec3 cubeMin = rmNodeMin(node);
    const vec3 cubeMax = cubeMin + vec3(rmNodeSize(node));
    const bool displacedSolid =
        (ubo.displacementEnabled != 0u || ubo.tessellationEnabled != 0u) &&
        rmRoots[root].kind != 1u;
    mn = rmRoots[root].surfaceMin.xyz;
    mx = rmRoots[root].surfaceMax.xyz;
    float bound = 0.0;
    if (displacedSolid) bound += max(ubo.displacementMaxBound, 0.0);
    // Snow can push the solid isosurface outside the stored surface AABB.
    if (rmRoots[root].kind != 1u && snowActive()) bound += snowHeightBound();
    if (bound > 0.0) {
        vec3 b = vec3(bound);
        mn -= b;
        mx += b;
    }
    mn = max(mn, cubeMin);
    mx = min(mx, cubeMax);
}

// Shadow-ray rejection box. The shadow field skips dynamic snow (see
// rmShadowFieldPass), so the box only expands solid roots by the material
// displacement bound and clamps to the root node cube. Using this single
// definition in the caller's interval schedule and inside rmShadowMarchRoot
// removes the duplicate slab test and the snow-expanded over-estimate.
#ifndef OCTREE_TRACE_ONLY
void rmShadowRootTestBox(uint root, out vec3 mn, out vec3 mx) {
    const uint node = rmRoots[root].node;
    const vec3 cubeMin = rmNodeMin(node);
    const vec3 cubeMax = cubeMin + vec3(rmNodeSize(node));
    const vec3 b = vec3(max(ubo.displacementMaxBound, 0.0));
    mn = max(rmRoots[root].surfaceMin.xyz - b, cubeMin);
    mx = min(rmRoots[root].surfaceMax.xyz + b, cubeMax);
}
#endif // !OCTREE_TRACE_ONLY

// True when displacement/tessellation is active, so the caller's slab result
// for the clamped conservative rejection box can be reused by rmMarchRoot
// instead of re-testing the root cube.
bool rmRootBoxIsCube() {
    return ubo.displacementEnabled != 0u || ubo.tessellationEnabled != 0u;
}

#ifndef OCTREE_TRACE_ONLY
// Nearest hit among the SOLID layer roots only. The water refraction and
// reflection paths use it to reach the lake bed / mirror target behind the
// water surface (the primary march stops at the water layer).
//
// `stepBudget` is the per-call iteration ceiling (T2). The two water lobes have
// different fidelity needs, so they pass different values instead of sharing
// one constant: the refracted bed is a primary-visible surface and keeps
// RM_SECONDARY_STEPS, while the reflection lobe scales it down with the
// camera-to-water-hit distance (rmWaterReflectionBudget in the shading body).
// The value is clamped to [1, RM_SECONDARY_STEPS] so a secondary march can
// never ask for more than the precision the primary budget reserves.
bool rmMarchSolidRoots(vec3 ro, vec3 rd, int stepBudget,
                       uint rayClass, float visibilityWeight, float tStart,
                       out uint hitRoot, out uint hitNode,
                       out float hitT, out int hitBrush, out vec3 hitNormal) {
    rmCount(RM_COUNTER_WATER_SECONDARY);
    hitT = 1.0e30;
    hitRoot = 0u;
    hitNode = 0u;
    hitBrush = RAYMARCH_DISCARD_BRUSH;
    hitNormal = vec3(0.0);
    rvRayStatClass = rayClass;
    if (rvmTestRay(rvmPixelIndex(), rayClass, visibilityWeight, false, 0.0)) {
        return false;
    }
    rvmStatEntered(rayClass);
    const int budget = clamp(stepBudget, 1, RM_SECONDARY_STEPS);
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));
    float bestT = 1.0e30;
    bool found = false;
    const uint sortedRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    // Unified traversal (B): build the same front-to-back root interval
    // schedule the primary and shadow traversals use, instead of marching
    // roots in table order. Skip the schedule when only zero/one solid root is
    // eligible (sorting cannot help) or when more than the compact secondary
    // cap is visible (fall back to the reference order).
    bool unified = rmTransportUnified();
    if (unified) {
        int candidates = 0;
        for (uint r = 0u; r < sortedRoots; ++r) {
            if (rmRoots[r].kind == 0u && rmRootVisible(r)) ++candidates;
        }
        if (candidates <= 1 || candidates > RM_SECONDARY_MAX_ROOTS)
            unified = false;
    }
    RmRootInterval iv[RM_SECONDARY_MAX_ROOTS];
    int ivCount = 0;
    if (unified) {
        for (uint r = 0u; r < sortedRoots; ++r) {
            if (rmRoots[r].kind != 0u || !rmRootVisible(r)) continue;
            vec3 mn, mx;
            rmRootTestBox(r, mn, mx);
            float t0, t1;
            if (!rmRayBoxInv(mn, mx - mn, ro, invRd, t0, t1)) continue;
            if (t1 <= tStart) continue;
            rmInsertSecondaryRootInterval(iv, ivCount, r, t0, t1);
        }
    }
    const int marchCount = unified ? ivCount : int(sortedRoots);
    for (int k = 0; k < marchCount; ++k) {
        uint r;
        float t0, t1;
        if (unified) {
            if (iv[k].t0 >= bestT) break;
            r = iv[k].root;
            t0 = iv[k].t0;
            t1 = min(iv[k].t1, bestT);
        } else {
            r = uint(k);
            if (rmRoots[r].kind != 0u || !rmRootVisible(r)) continue;
            vec3 mn, mx;
            rmRootTestBox(r, mn, mx);
            if (!rmRayBoxInv(mn, mx - mn, ro, invRd, t0, t1)) continue;
            t1 = min(t1, bestT);
        }
        float t = max(max(t0, tStart), 0.0);
        if (t >= t1) continue;
        float prevT = t;
        float prevD = 1.0;
        bool havePrev = false;
        // Incremental hierarchy state for this root: the previous sample's
        // node is reused as the descent root while the ray remains inside it.
        uint lastNode = RM_INVALID_NODE;
        for (int iter = 0; iter < budget && t < t1; ++iter) {
            rvmStatStep();
            vec3 p = ro + rd * t;
            bool nonSurface;
            uint node;
            if (unified && lastNode != RM_INVALID_NODE &&
                rmNodeContains(lastNode, p)) {
                node = rmNodeIsLeaf(lastNode)
                           ? lastNode
                           : rmDescendFrom(lastNode, p, nonSurface);
            } else {
                node = rmFindNodeAtImpl(rmRoots[r].node, p, nonSurface);
            }
            if (node == RM_INVALID_NODE) break;
            lastNode = node;
            int material = rmCachedBrush(node);
            float nodeSize = rmNodeSize(node);
            float baseD, maxDisp;
            float lip, clearance;
            bool csgField;
            float d = rmFieldExLip(node, p, material, false, baseD, maxDisp,
                                   csgField, lip, clearance);
            if (isnan(d)) { d = 1.0; lip = 1.0; clearance = 0.0; }
            float eps = rmHitEpsilon(nodeSize, t);

            if (havePrev && prevD > 0.0 && d <= eps) {
                float residual;
                int refineIters;
                float tHit = rmRefineCrossing(node, ro, rd, material, false,
                                              prevT, prevD, t, d, eps,
                                              residual, refineIters);
                float normalEps = clamp(rmPixelWorldSize(tHit) * 0.5,
                                        nodeSize * 2.0e-4, nodeSize * 0.05);
                vec3 cBase, cNormal;
                float cDisp;
                if (rmHitAllowed(node, ro + rd * tHit, rd, material, false,
                                 true, normalEps, cBase, cNormal, cDisp)) {
                    if (tHit < bestT) {
                        hitRoot = r;
                        hitNode = node;
                        hitT = tHit;
                        hitBrush = material;
                        hitNormal = cNormal;
                        bestT = tHit;
                        found = true;
                    }
                    break;
                }
                prevT = t;
                prevD = d;
                t += rmRejectStepConservative(clearance, lip, t);
                havePrev = true;
                continue;
            }

            float stepLen = RM_STEP_ETA * clearance / max(lip, 1.0e-6);
            if (csgField && baseD > 0.0 && rmCsgConfinedToBase(material)) {
                float confined = RM_STEP_ETA * baseD /
                                 max(rmNodeLipBound(node), 1.0e-6);
                if (confined > stepLen) stepLen = confined;
            }
            stepLen = rmClampToMaterialCell(material, node, p, rd, t, stepLen);
            float tNext = min(t + stepLen, t1);
            if (!(tNext > t))
                tNext = min(t + max(1.0e-7 * max(1.0, abs(t)), 1.0e-9), t1);
            if (!(tNext > t)) break;
            prevT = t;
            prevD = d;
            havePrev = true;
            t = tNext;
        }
    }
    if (found) rvmStatTerminated(rayClass);
    return found;
}

// ── One-bounce diffuse GI ──────────────────────────────────────────────────
// The bounce rays deliberately do NOT reuse rmMarchRoot: that block is the
// engine's largest shader function and every extra call site is a full inlined
// clone (the octree pipeline's compile time and memory are dominated by those
// clones). GI needs only a short, approximate ray, so it gets a compact
// trilinear-only trace: base SDF surface, no displacement/CSG, one node
// descent per sample. The result is indistinguishable at bounce-light scale
// and keeps the module size bounded. The compact trace is always available so
// the primary transparent-layer continuation can share it even in shaders
// that compile the GI term out. The `includeWaterRoots` flag keeps the GI
// caller solid-only while the primary continuation also sees later water
// layers (bounded trilinear trace, still no rmMarchRoot/displacement clone).
const int RM_GI_MAX_STEPS = 128;
const int RM_GI_MAX_SAMPLES = 16;

// Trilinear distance of the node containing p (compressed override when a
// compressed scene root covers p; returns the conservative Lipschitz bound).
float rmIndirectDistance(uint node, vec3 p, out float lipBound) {
    lipBound = rmNodeLipBound(node);
#ifdef OCTREE_SDF_COMPRESSION
    if (rmCompressedRoot != 0xFFFFFFFFu) {
        float value, errorBound, compressedLip;
        uint instanceId;
        if (rmCompressedEvaluate(p, value, errorBound, compressedLip,
                                 instanceId)) {
            lipBound = max(lipBound, compressedLip);
            return value;
        }
    }
#endif
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(node, i);
    return rmTrilinearSdf(sdf, rmNodeMin(node), rmNodeSize(node), p);
}

// Short nearest-hit compact trace across the visible layer roots. Returns the
// hit in `hitPos`/`hitNode`/`hitRoot`/`hitNormal`; `maxDistance` bounds every
// step. `includeWaterRoots` selects the primary continuation (solid + water)
// instead of the GI solid-only trace. The mandatory rvmTestRay() predicate is
// preserved on both paths, including its primary-space depth/state semantics
// via `rayClass == RV_CLASS_PRIMARY` and `tStart`.
bool rmMarchIndirectRay(vec3 ro, vec3 rd, float maxDistance, int steps,
                        float visibilityWeight, uint rayClass, float tStart,
                        bool acceptStartHits, bool includeWaterRoots,
                        out vec3 hitPos, out uint hitNode, out uint hitRoot,
                        out vec3 hitNormal) {
    hitPos = ro;
    hitNode = RM_INVALID_NODE;
    hitRoot = 0u;
    hitNormal = vec3(0.0);
    rvRayStatClass = rayClass;
    if (rvmTestRay(rvmPixelIndex(), rayClass, visibilityWeight,
                   rayClass == RV_CLASS_PRIMARY, tStart)) {
        return false;
    }
    rvmStatEntered(rayClass);
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));
    float bestT = maxDistance;
    bool found = false;
    const uint rootCount = min(pc.rootCount, uint(RM_MAX_ROOTS));
    // Unified traversal (B): sorted root-interval schedule for the compact
    // continuation / GI trace. Kept invocation-local and compact; one eligible
    // root or more than the compact cap keeps the historical order.
    bool unified = rmTransportUnified();
    if (unified) {
        int candidates = 0;
        for (uint r = 0u; r < rootCount; ++r) {
            const bool waterRoot = rmRoots[r].kind == 1u;
            if (waterRoot ? !includeWaterRoots : (rmRoots[r].kind != 0u)) continue;
            if (rmRootVisible(r)) ++candidates;
        }
        if (candidates <= 1 || candidates > RM_SECONDARY_MAX_ROOTS)
            unified = false;
    }
    RmRootInterval iv[RM_SECONDARY_MAX_ROOTS];
    int ivCount = 0;
    if (unified) {
        for (uint r = 0u; r < rootCount; ++r) {
            const bool waterRoot = rmRoots[r].kind == 1u;
            if (waterRoot ? !includeWaterRoots : (rmRoots[r].kind != 0u)) continue;
            if (!rmRootVisible(r)) continue;
            vec3 mn, mx;
            rmRootTestBox(r, mn, mx);
            float t0, t1;
            if (!rmRayBoxInv(mn, mx - mn, ro, invRd, t0, t1)) continue;
            if (t1 <= tStart) continue;
            rmInsertSecondaryRootInterval(iv, ivCount, r, t0, t1);
        }
    }
    const int marchCount = unified ? ivCount : int(rootCount);
#ifdef OCTREE_SDF_COMPRESSION
    const uint indirectPrevRoot = rmCompressedRoot;
#endif
    for (int k = 0; k < marchCount; ++k) {
        uint r;
        float t0, t1;
        if (unified) {
            if (iv[k].t0 >= bestT) break;
            r = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
        } else {
            r = uint(k);
            const bool isWaterRoot = rmRoots[r].kind == 1u;
            // Solid roots always participate; water roots only for the all-root
            // primary continuation. Unknown kinds are skipped like before.
            if (isWaterRoot ? !includeWaterRoots : (rmRoots[r].kind != 0u)) continue;
            if (!rmRootVisible(r)) continue;
            vec3 mn, mx;
            rmRootTestBox(r, mn, mx);
            if (!rmRayBoxInv(mn, mx - mn, ro, invRd, t0, t1)) continue;
        }
        const bool waterRoot = rmRoots[r].kind == 1u;
#ifdef OCTREE_SDF_COMPRESSION
        rmCompressedRoot = r;
#endif
        float t = max(max(t0, tStart), 0.0);
        float tEnd = min(t1, bestT);
        if (t >= tEnd) continue;
        bool outside = acceptStartHits;
        uint lastNode = RM_INVALID_NODE;
        for (int i = 0; i < steps && t < tEnd; ++i) {
            rvmStatStep();
            vec3 p = ro + rd * t;
            bool nonSurface;
            uint node;
            if (unified && lastNode != RM_INVALID_NODE &&
                rmNodeContains(lastNode, p)) {
                node = rmNodeIsLeaf(lastNode)
                           ? lastNode
                           : rmDescendFrom(lastNode, p, nonSurface);
            } else {
                node = rmFindNodeAtImpl(rmRoots[r].node, p, nonSurface);
            }
            if (node == RM_INVALID_NODE) break;
            lastNode = node;
            float indirectLip;
            float d = rmIndirectDistance(node, p, indirectLip);
            if (isnan(d)) d = 1.0;
            float cell = max(rmNodeSize(node), 1.0e-4);
            float eps = max(cell * 2.0e-3, 1.0e-4);
            // Conservative trilinear step: |grad| <= declared node/compressed lip.
            float triStep = RM_STEP_ETA * abs(d) /
                            max(indirectLip, 1.0e-6);
            if (d <= eps) {
                if (outside) {
                    vec3 n = rmNodeNormal(node, p);
                    bool accept = true;
                    if (waterRoot) {
                        // Same raster-parity visibility gate as rmHitAllowed():
                        // water accepts horizontal top/bottom faces and rejects
                        // the near-vertical NormalBrush volume sides.
                        float nl = length(n);
                        accept = nl > 1.0e-12 && abs(n.y / nl) > 1.0e-3;
                    }
                    if (accept) {
                        hitPos = p;
                        hitNode = node;
                        hitRoot = r;
                        hitNormal = n;
                        bestT = t;
                        found = true;
                        break;
                    }
                    // Rejected water volume side: treat it as a non-surface
                    // and walk the volume interior instead of re-accepting the
                    // same wall on the next step.
                    outside = false;
                    t += max(triStep, 1.0e-7 * max(1.0, abs(t)));
                    continue;
                }
                // Starting behind a transparent surface: step through the
                // solid interior with the conservative absolute-field bound
                // until it emerges, then require a fresh crossing.
                t += max(triStep, 1.0e-7 * max(1.0, abs(t)));
            } else {
                outside = true;
                t += max(triStep, 1.0e-7 * max(1.0, abs(t)));
            }
        }
    }
#ifdef OCTREE_SDF_COMPRESSION
    rmCompressedRoot = indirectPrevRoot;
#endif
    return found;
}

#ifndef OCTREE_NO_DIFFUSE_GI
// Cheap albedo fetch for a bounce hit. GI is indirect light: it does not need
// the hit ring / displacement reconstruction the primary path performs, but
// it does need the same mapping mode and per-node UV scale so the bounce
// colour follows the authored texture instead of a flat material colour.
vec3 rmIndirectAlbedo(uint node, int material, vec3 p, vec3 n) {
    if (!brushIsValid(material)) return vec3(0.0);
    int texType = int(rmNodes[node].hsv0.w + 0.5);
    vec2 uvScale = rmNodes[node].hsv1.xy;
    if (mappingUsesTriplanar(texType)) {
        const uint mode = surfaceMappingModeForMaterial(material);
        if (surfaceMappingModeSelected(mode)) {
            SurfaceMappingResult sm =
                surfaceMappingEvaluatePoint(p, n, mode);
            if (sm.valid > 0.5)
                return computeSurfaceMappedAlbedo(material, sm.uv * uvScale);
        }
    }
    vec2 uvX, uvY, uvZ;
    vec3 weights;
    computeMaterialUVs(texType, material, p, n, uvScale,
                       ubo.triplanarThreshold, ubo.triplanarExponent,
                       uvX, uvY, uvZ, weights);
    // computeTriplanarAlbedoUVs also consumes the one-hot weights of the
    // single-projection / Angular / Custom mapping modes.
    return computeTriplanarAlbedoUVs(weights, material, uvX, uvY, uvZ);
}

// Cosine-weighted hemisphere marching: the estimator for
//   L_o = (albedo / pi) * integral L_i * cos(theta) dOmega
// reduces to albedo * mean(L_i) because the sample pdf is cos(theta)/pi.
// A bounced surface is shaded with its albedo, the direct sun term (no shadow
// ray: a GI ray must not recurse into another secondary march) and its
// ambient factor. Misses return no bounce: the sky ambient is already part of
// the primary shading, so adding it here would double count it.
vec3 solidIndirectDiffuse(vec3 p, vec3 n, vec3 albedo, float ao) {
    if (ubo.diffuseGIEnabled == 0u) return vec3(0.0);
    if (max(max(albedo.r, albedo.g), albedo.b) <= 1.0e-4) return vec3(0.0);

    const int samples = clamp(int(ubo.diffuseGISamples), 1, RM_GI_MAX_SAMPLES);
    const int steps = clamp(int(ubo.diffuseGISteps), 8, RM_GI_MAX_STEPS);
    const float distance = max(ubo.diffuseGIDistance, 0.0);
    const float intensity = max(ubo.diffuseGIIntensity, 0.0);
    if (intensity <= 0.0 || distance <= 0.0) return vec3(0.0);

    vec3 nn = normalize(n);
    vec3 up = abs(nn.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, nn));
    vec3 bitangent = cross(nn, tangent);

    // Bias scaled like the shadow origin (and with the same 4x epsilon lift):
    // the primary hit can be accepted up to rmHitEpsilon() outside the
    // trilinear zero set, so a single-epsilon lift could still sample inside
    // and self-hit. Four hit-epsilons clear the accepted residual band.
    float hitEps = max(rmInheritedLodSize * 2.0e-3, 1.0e-4);
    float bias = max(hitEps * 4.0, fragDisplacementBound * 0.05);

    // Per-pixel rotation hides the low sample count as noise instead of bands.
    float rotation = fract(52.9829189 * fract(dot(gl_FragCoord.xy,
                                                  vec2(0.06711056, 0.00583715))));
    vec3 toSun = normalize(-ubo.lightDirection);
    vec3 sum = vec3(0.0);
    // GI belongs to the current visible solid layer. The layer weight bounds
    // the maximum pixel change if the whole bounce contribution is rejected.
    // This aggregate skip is not a ray-generation site, so it does not bump
    // the per-ray counters; each bounce ray performs the mandatory test inside
    // rmMarchIndirectRay.
    float giWeight = rmLayerRemainingT * rmShadeOpacity;
    const bool transportContribution = rmTransportContribution();
    const float transportContributionEps = transportContribution
        ? rmTransportContributionEpsilon() : 0.0;
    if (transportContribution && !isnan(giWeight) &&
        giWeight <= transportContributionEps) {
#ifndef OCTREE_NO_TRANSPORT_DEBUG
        if (rmTransportDebugActive()) ++rmTransportRejections;
#endif
        return vec3(0.0);
    }
    if (rvmEnabled()) {
        uint giW = rvmLoadWord(rvmPixelIndex());
        uint giMask = rvmWordMask(giW);
        if ((giMask & (1u << RV_CLASS_GI)) != 0u) return vec3(0.0);
        if (rmTransportRejectWeight(giWeight))
            return vec3(0.0);
    }
    // Both loop bounds are runtime values: the driver must not unroll the
    // samples x steps body into the already-large octree fragment.
    for (int i = 0; i < samples; ++i) {
        // Cosine-weighted direction: stratified sqrt(u1) radius, golden-angle
        // azimuth plus the per-pixel rotation.
        float u1 = (float(i) + 0.5) / float(samples);
        float u2 = fract(float(i) * 0.61803398875 + rotation);
        float r = sqrt(u1);
        float phi = 6.28318530718 * u2;
        vec3 dir = normalize(tangent * (r * cos(phi)) +
                             bitangent * (r * sin(phi)) +
                             nn * sqrt(max(1.0 - u1, 0.0)));

        vec3 origin = p + nn * bias + dir * (bias * 0.5);
        vec3 hitPos;
        uint hitNode;
        vec3 hitNormal;
        uint hitRootDummy = 0u;
        if (!rmMarchIndirectRay(origin, dir, distance, steps, giWeight,
                                RV_CLASS_GI, 0.0, true, false,
                                hitPos, hitNode, hitRootDummy, hitNormal)) {
            continue;
        }
        int hitBrush = rmCachedBrush(hitNode);
        if (!brushIsValid(hitBrush)) continue;

        vec3 hn = (dot(hitNormal, hitNormal) > 1.0e-12)
            ? normalize(hitNormal) : vec3(0.0, 1.0, 0.0);
        if (dot(hn, dir) > 0.0) hn = -hn;

        vec3 hitAlbedo = rmIndirectAlbedo(hitNode, hitBrush, hitPos, hn);
        MaterialNamed hitMat = materialNamed(materials[brushBaseIndex(hitBrush)]);
        float ndl = max(dot(hn, toSun), 0.0);
        // Outgoing radiance of the bounced surface: sun diffuse + ambient.
        sum += hitAlbedo * (ubo.lightColor * ndl + vec3(hitMat.ambientFactor));
        if (ubo.moonLight.directionEnabled.w > 0.5) {
            vec3 toMoon = -normalize(ubo.moonLight.directionEnabled.xyz);
            float ndlMoon = max(dot(hn, toMoon), 0.0);
            sum += hitAlbedo * ubo.moonLight.colorShadow.rgb * ndlMoon;
        }
    }

    vec3 indirect = albedo * (sum / float(samples)) * intensity * clamp(ao, 0.0, 1.0);
    return min(indirect, vec3(4.0));
}
#endif // OCTREE_NO_DIFFUSE_GI

// ── LOD-locked SDF shadow march ───────────────────────────────────────────
// The primary march's effective LOD is the node whose trilinear field produced
// the accepted surface hit (rmInheritedLodSize). A shadow ray must evaluate
// that SAME cell size everywhere along its path:
//
//   * the descent gate is `nodeSize > inheritedCellSize`, with no dependence
//     on ray distance, screen-space error, pixel footprint or camera distance;
//   * once a cell reaches the inherited size its field is sampled directly and
//     the traversal never descends below it (no independent refinement);
//   * a node that is already coarser than the inherited size is never replaced
//     by an available finer child, so the ray cannot switch representations;
//   * when the hierarchy has no stored cell at the inherited size (leaf above
//     it, pruned/non-surface child, cross-layer level mismatch), the region is
//     sampled with the coarsest field that actually exists and
//     rmShadowDebugMissingLod is raised. This is the explicit, visible
//     fallback mandated by the LOD contract — never a silent substitution.
//
// The field expression, material resolution, displacement, corner-sentinel
// handling and conservative stepping are the same helpers the primary march
// uses, so a shadow sample evaluates exactly the same geometric representation.
//
// Cost bounds (all inside the same LOD contract):
//   * tMax is the per-ray distance bound (min(ubo.shadowMaxDistance, far plane,
//     last SOLID root exit on the ray)); the box test and every child interval
//     are clipped to it, so the march stops at the bound instead of sampling
//     past it;
//   * stepBudget is derived from the per-ray distance bound / lodCell by the
//     caller (the uniform is the cap), so short/coarse rays retire after
//     proportionally fewer cells;
//   * the horizon test in the loop proves "no sign change before the root's
//     interval end" from the field's own conservative lower bound and ends the
//     root immediately.
bool rmShadowMarchRoot(uint root, vec3 ro, vec3 rd, vec3 invRd, float tMax,
                       float lodCell, float biasDist, int stepBudget,
                       float softness, bool haveRootInterval,
                       float rootT0, float rootT1,
                       out float occlT, inout float visibility) {
    occlT = 0.0;

    // Reuse the caller's already-computed displacement-only interval when the
    // shadow exact-opt flag is active; otherwise re-test the local root box
    // (reference behavior). Shadows skip snow, so no snow expansion is used.
    float t0, t1;
    if (haveRootInterval && (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u) {
        t0 = rootT0;
        t1 = rootT1;
    } else {
        vec3 boxMin, boxMax;
        rmShadowRootTestBox(root, boxMin, boxMax);
        if (!rmRayBoxInv(boxMin, boxMax - boxMin, ro, invRd, t0, t1))
            return false;
    }
    t1 = min(t1, tMax);
    float t = max(t0, 0.0);
    if (t >= t1) return false;

    uint stackNode[RM_MAX_STACK];
    float stackExit[RM_MAX_STACK];
    int depth = 0;
    uint node = root;
    float nodeExit = t1;

    // Exact cell-size comparison tolerance. The octree subdivides by exact
    // powers of two, so equality is the common case; the tolerance only covers
    // float round-off from the stored cube sizes.
    float lodTol = max(lodCell * 1.0e-3, 1.0e-5);

    // Carry-forward sample (exact intra-ray reuse, matching rmMarchRoot):
    // each positive step evaluates the field at tNext and the next iteration
    // samples the same node at the same t again. Reuse that exact value when
    // neither the node nor the parameter changed; the equality test is the
    // only validity condition needed.
    uint scNode = 0xFFFFFFFFu;
    float scT = -1.0;
    float scD = 0.0;
    float scBase = 0.0;
    float scMax = 0.0;
    float scLip = 1.0;
    float scClear = 0.0;
    bool scCsg = false;

    for (int iter = 0; iter < RM_SHADOW_STEPS; ++iter) {
        if (iter >= stepBudget) break;
        ++rmDebugShadowSteps;
        rvmStatStep();
        if (t >= tMax) return false;
        if (t >= nodeExit) {
            if (depth == 0) return false;
            --depth;
            node = stackNode[depth];
            nodeExit = stackExit[depth];
            continue;
        }

        vec3 p = ro + rd * t;
        float nodeSize = rmNodeSize(node);
        // Per-ray distance bound: the root interval was clipped to tMax above
        // and every child interval is min()'d with its parent's, so `nodeExit`
        // -- and therefore the next step -- never reaches past the shadow
        // distance. A cell that starts beyond tMax is never entered (the
        // `t >= tMax` test at the loop head), so occluders past the bound are
        // simply outside the ray.
        float cellExit = nodeExit;
        const bool coarser = nodeSize > lodCell + lodTol;
        const bool finer = nodeSize < lodCell - lodTol;

        // Fixed-LOD descent: only the inherited cell size decides whether the
        // traversal may enter a child. There is deliberately no `t`-dependent
        // term here.
        bool descend = !rmNodeIsLeaf(node) && coarser;
        if (descend) {
            vec3 mn = rmNodeMin(node);
            float nudge, tn, childSize;
            vec3 pn, childMin;
            int slot;
            rmChildCellAt(mn, nodeSize, t, ro, rd, nudge, tn, pn,
                          childSize, childMin, slot);
            float c1;
            if (rmChildCellExit(
                    pn, childMin, childSize, rd, invRd,
                    (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u, c1)) {
                cellExit = min(nodeExit, tn + c1);
            } else {
                t = min(t + nudge, nodeExit);
                continue;
            }

            if (childSize < lodCell - lodTol) {
                // The root's hierarchy cannot represent the inherited cell size
                // (different layer root / mixed level). Do not refine
                // independently; sample this node and flag the missing LOD.
                rmShadowDebugMissingLod = 1;
            } else {
                int child = rmNodeChild(node, slot);
                if (child >= 0) {
                    if (depth < RM_MAX_STACK) {
                        stackNode[depth] = node;
                        stackExit[depth] = nodeExit;
                        ++depth;
                        node = uint(child);
                        nodeExit = cellExit;
                        continue;
                    }
                    // Stack exhausted: keep the parent's field for this child
                    // interval (flagged, as in the primary march).
                    rmShadowDebugMissingLod = 1;
                } else if (rmNodeChildPruned(node, slot)) {
                    // Pruned surface child: the primary march samples the
                    // parent's trilinear field over this interval. Same sample,
                    // same explicit flag.
                    rmShadowDebugMissingLod = 1;
                } else {
                    int childType = rmNodeChildType(node, slot);
                    if (childType != RM_TYPE_SURFACE) {
                        int brush = rmCachedBrush(node);
                        const bool shadowExact =
                            (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u;
                        bool displaced = shadowExact
                            ? (brushIsValid(brush) && rmDisplacementActive(brush))
                            : (snowActive() ||
                               (brushIsValid(brush) && rmDisplacementActive(brush)));
                        // A confined secondary-SDF CSG (intersection or
                        // subtraction) cannot cross the primary isosurface from
                        // outside: max(base, secondary) and max(base, -secondary)
                        // both keep base's positive sign when base > 0. An
                        // all-outside (Empty) child therefore holds no caster
                        // even though the material is "displaced", and it may be
                        // skipped exactly. Without this, every shadow ray leaving
                        // the surface fell back to the parent's coarse trilinear
                        // field, whose interpolation error could dip negative
                        // just outside the visible surface and produce
                        // pixel-scale false self-shadowing on the noise-pattern
                        // CSG scenes.
                        bool emptySkip = childType == RM_TYPE_EMPTY &&
                            brushIsValid(brush) && rmCsgConfinedToBase(brush);
                        bool displacedSkip = false;
                        float shadowDispBound = 0.0;
                        if (displaced && !emptySkip && brushIsValid(brush) &&
                            !rmSecondaryCsgActive(brush)) {
                            if (shadowExact) {
                                shadowDispBound =
                                    rmDisplacementBoundForMaterial(brush);
                                displacedSkip = rmCanSkipDisplacedChild(
                                    node, childType, childMin, childSize,
                                    shadowDispBound, 0.0);
                            } else {
                                shadowDispBound =
                                    rmDisplacementBoundForMaterial(brush) +
                                    (snowActive() ? snowHeightBound() : 0.0);
                                displacedSkip = rmCanSkipDisplacedChild(
                                    node, childType, childMin, childSize,
                                    shadowDispBound, 0.0);
                            }
                        }
                        if (!displaced || emptySkip || displacedSkip) {
                            if (childType == RM_TYPE_SOLID) {
                                // The unbumped field is entirely inside this
                                // child (the primary march skips it because no
                                // isosurface can cross it). Entering it means the
                                // ray has already crossed the visible surface.
                                occlT = t;
                                return true;
                            }
                            // Empty: no isosurface can cross. Skip exactly.
                            t = max(cellExit, t + nudge);
                            if (rmTransportIntervalMerge()) {
                                // Bounded sibling skip coalescing as in the
                                // primary march. Non-displaced empty cells are
                                // always exact; displaced empty cells must also
                                // pass the same conservative skip test.
                                const int mergeBudget =
                                    int(min(pc.transportMediumSteps, 8u));
                                for (int merge = 0; merge < mergeBudget; ++merge) {
                                    if (t >= nodeExit || t >= tMax) break;
                                    float tm = t + nudge;
                                    if (tm >= nodeExit) break;
                                    vec3 pm = ro + rd * tm;
                                    vec3 localM = (pm - mn) / max(nodeSize, 1.0e-8);
                                    ivec3 cellM = clamp(ivec3(floor(localM * 2.0)),
                                                        ivec3(0), ivec3(1));
                                    int slotM = cellM.x * 4 + cellM.y * 2 + cellM.z;
                                    int childM = rmNodeChild(node, slotM);
                                    if (childM >= 0 || rmNodeChildPruned(node, slotM)) break;
                                    int childTypeM = rmNodeChildType(node, slotM);
                                    if (childTypeM != RM_TYPE_EMPTY) break;
                                    vec3 childMinM = mn + vec3(cellM) * childSize;
                                    if (displaced) {
                                        bool emptySkipM = brushIsValid(brush) &&
                                            rmCsgConfinedToBase(brush);
                                        bool displacedSkipM = false;
                                        if (!emptySkipM && brushIsValid(brush) &&
                                            !rmSecondaryCsgActive(brush)) {
                                            displacedSkipM = rmCanSkipDisplacedChild(
                                                node, childTypeM, childMinM,
                                                childSize, shadowDispBound, 0.0);
                                        }
                                        if (!emptySkipM && !displacedSkipM) break;
                                    }
                                    float c1m;
                                    if (!rmChildCellExit(
                                            pm, childMinM, childSize, rd, invRd,
                                            (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                            c1m))
                                        break;
                                    t = max(min(nodeExit, tm + c1m), tm);
                                }
                            }
                            continue;
                        }
                        // Displacement can move the surface across the border,
                        // exactly as in the primary march: keep sampling the
                        // parent field. Coarser than the inherited LOD by one
                        // level; flag it explicitly.
                        rmShadowDebugMissingLod = 1;
                    } else {
                        // Surface child without a stored record (table cap or
                        // missing index): the primary fallback samples the
                        // parent field. Same explicit fallback.
                        rmShadowDebugMissingLod = 1;
                    }
                }
            }
        }

        if (coarser || finer) {
            // Reached a leaf above the inherited LOD, a pruned/non-surface
            // fallback, or a cross-layer level mismatch. The flag makes this
            // visible to the debug views; the sample still uses the only field
            // that exists in the region.
            rmShadowDebugMissingLod = 1;
            rmShadowDebugLodMismatch = 1;
        }

        int material = rmCachedBrush(node);
        // Tolerance follows the cell actually sampled (the inherited LOD in
        // the normal case, the explicit fallback cell in a missing-LOD region).
        float eps = max(nodeSize * 2.0e-3, 1.0e-4);
        float fieldT = t;
        bool outerContinue = false;
        float nearField = -1.0;
        // One rmFieldExLip() call site covers both the current sample and the
        // next step sample. The NIR inliner expands a callee per static site,
        // so the previous two sites duplicated the complete field evaluator.
        for (int samplePhase = 0; samplePhase < 2; ++samplePhase) {
            float baseD;
            float maxDisp;
            float lip;
            float clearance;
            bool csgD;
            float d;
            if (samplePhase == 0 && node == scNode && t == scT) {
                // Exact reuse: same node, same parameter, same field expression.
                d = scD;
                baseD = scBase;
                maxDisp = scMax;
                lip = scLip;
                clearance = scClear;
                csgD = scCsg;
            } else {
                d = rmFieldExLip(node, ro + rd * fieldT, material, false,
                                 baseD, maxDisp, csgD, lip, clearance);
            }
            if (samplePhase == 0) {
                if (isnan(d)) {
                    d = 1.0;
                    lip = 1.0;
                    clearance = 0.0;
                } // defensive
                if (d <= 0.0) {
                    // A lifted origin can still sample inside the receiver's
                    // own cell: the trilinear reconstruction is not a distance
                    // field and can be negative over a broad patch at the
                    // inherited LOD. Near the origin, skip the whole owning
                    // cell instead of re-testing inside the same false-negative
                    // region; only a negative sample beyond that first cell
                    // counts as an occluder.
                    if (t <= biasDist * 1.5) {
                        float tAdvance = min(cellExit,
                                             t + max(biasDist * 2.0, nodeSize));
                        if (tAdvance > t) {
                            t = tAdvance;
                            outerContinue = true;
                            break;
                        }
                    }
                    occlT = t;
                    return true;
                }
                // Conservative stepping approaches a smooth zero set
                // asymptotically (dt = eta * d / L < d / |slope|), so a shadow
                // ray that truly enters a solid approaches the surface without
                // ever sampling a negative value. A sample in the cell-scaled
                // acceptance band is therefore tested by the next step: if
                // the field keeps decreasing the ray is converging on a front
                // crossing (occluded); if it increases the ray is leaving the
                // surface (receiver or grazing miss). This uses only the field
                // values, so displaced/CSG fields behave like the base field.
                nearField = (d <= eps && t > biasDist * 1.5) ? d : -1.0;
                // Occlusion is proven by the field sign above, the converging
                // acceptance band below, or a sign change at the next sample.
                // Soft-shadow penumbra estimate (IQ-style): the closest
                // approach of the ray to the field bounds the visibility.
                if (softness > 0.0 &&
                    t > max(biasDist * 4.0, eps * 4.0)) {
                    visibility = min(visibility,
                                     softness * d / max(t, 1.0e-4));
                }
                // Conservative step, identical to the primary march's field
                // rule: eta * clearance / lip from rmFieldExLip.
                float stepLen =
                    RM_STEP_ETA * clearance / max(lip, 1.0e-6);
                if (csgD && baseD > 0.0 && rmCsgConfinedToBase(material)) {
                    float confined = RM_STEP_ETA * baseD /
                                     max(rmNodeLipBound(node), 1.0e-6);
                    if (confined > stepLen) stepLen = confined;
                }
                stepLen = rmClampToMaterialCell(material, node, p, rd, t,
                                                stepLen);
                float safeSpan = stepLen;
                if (!coarser && !isnan(safeSpan) && !isinf(safeSpan) &&
                    t + safeSpan >= t1)
                    return false;

                float tNext = min(t + stepLen, cellExit);
                if (!(tNext > t)) {
                    float tAdvance = min(
                        t + max(1.0e-7 * max(1.0, abs(t)), 1.0e-9), nodeExit);
                    if (!(tAdvance > t)) return false;
                    t = tAdvance;
                    outerContinue = true;
                    break;
                }
                fieldT = tNext;
            } else {
                if (isnan(d)) {
                    d = -1.0;
                } else {
                    scNode = node;
                    scT = fieldT;
                    scD = d;
                    scBase = baseD;
                    scMax = maxDisp;
                    scLip = lip;
                    scClear = clearance;
                    scCsg = csgD;
                }
                // Any sign change or inside sample occludes. The shadow does
                // not need the primary's exact crossing position.
                if (d <= 0.0) {
                    if (fieldT <= biasDist * 1.5) {
                        t = fieldT;
                        outerContinue = true;
                        break;
                    }
                    occlT = fieldT;
                    return true;
                }
                // Converging acceptance band: the sample was already within
                // the primary hit epsilon and the field decreased over the
                // conservative step, so the ray is entering the front face.
                if (nearField >= 0.0 && d < nearField) {
                    occlT = fieldT;
                    return true;
                }
                t = fieldT;
            }
        }
        if (outerContinue) continue;
    }
    return false;
}

// Primary-hit sun shadow: march the SOLID layer roots from the shaded point
// toward the light using the inherited primary-hit LOD. Returns 1.0 when the
// light is blocked, 0.0 when it is visible (the convention used by
// shadeSolidSurface). No raster CSM term is sampled: terrain shadows are
// evaluated against the same octree representation that rendered the surface.
float solidShadowTraceRange(vec3 p, vec3 n, vec3 l, float rangeLimit,
                            uint rayClass, float visibilityWeight,
                            float softness, out int shadowHint) {
    shadowHint = 0;
    if (ubo.shadowsEnabled == 0u) return 0.0;

    vec3 toSun = normalize(l);
    float ndl = max(dot(n, toSun), 0.0);
    // A surface facing away from the sun cannot receive direct light; skip the
    // shadow ray entirely (same early-out as the shared shading path).
    if (ndl <= 0.01) return 1.0;

    // Mandatory visibility test before entering the shadow march loop. A
    // rejected shadow contributes the unshadowed value (0.0 in this
    // convention) and executes zero marching steps.
    rvRayStatClass = rayClass;
    if (rvmTestRay(rvmPixelIndex(), rayClass, visibilityWeight, false, 0.0)) {
        return 0.0;
    }
    rvmStatEntered(rayClass);

    // Inherited LOD: exactly the cell size of the node that produced the hit.
    // rmInheritedLodSize is written before shading (camera march, water bed or
    // reflection ray). No distance/screen-space term is consulted here.
    const float lodCell = max(rmInheritedLodSize, 1.0e-4);
    rmShadowDebugPrimaryLod = lodCell;
    rmShadowDebugMissingLod = 0;
    rmShadowDebugLodMismatch = 0;
    rmDebugShadowSteps = 0;
    rmDebugShadowT = 0.0;

    // Bias in world units: a fraction of the inherited cell size (local SDF
    // sampling resolution) plus the material's displacement amplitude. This
    // scales with the actual representation instead of a fixed world offset.
    // The primary hit can be accepted up to rmHitEpsilon() OUTSIDE the
    // trilinear zero set (and marginally inside it after refinement), so the
    // origin must clear that residual band: one cell epsilon is exactly the
    // band the camera march accepts, and a single-epsilon lift could still
    // sample inside. Four hit-epsilons is a small fraction of a cell (0.8%)
    // while safely clearing the accepted residual without visible peter-panning.
    float eps = max(lodCell * 2.0e-3, 1.0e-4);
    float bias = max(eps * 4.0,
                     max(fragDisplacementBound * 0.05, fragShadowBias));
    // Coarse inherited cells have a trilinear reconstruction whose gradient
    // can dip below zero away from the visible surface; a sub-percent bias
    // leaves contact cells self-shadowing in broad blocks. Use a small
    // fraction of the inherited cell as the floor.
    bias = max(bias, lodCell * 0.05);
    // The field skips the snow shell during the shadow pass, so the snow hit
    // p is already above the base terrain by the local snow depth. Starting
    // there (rather than at the inverse-mapped base point, which can land
    // marginally below the trilinear surface) keeps the origin outside the
    // base field on every slope.
    vec3 ro = p + n * bias + toSun * (bias * 0.05);
    vec3 rd = toSun;
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));

    float maxT = rangeLimit;
    if (!(maxT > 0.0)) {
        maxT = max(ubo.farPlane, 1.0);
    }

    // Front-to-back root intervals among SOLID roots only: water is
    // transparent and must not cast an opaque shadow.
    RmRootInterval iv[RM_MAX_ROOTS];
    int ivCount = 0;
    // Farthest SOLID exit along the ray. Past it no solid root contains the
    // ray at all, so it is a hard per-ray distance bound (it can only be
    // shorter than ubo.shadowMaxDistance) and the natural scale for the step
    // budget below. The rejection box is the same conservative one the march
    // itself samples: the stored surface AABB, expanded by the global
    // displacement bound while displacement can move the surface outside its
    // stored cells (rmRootTestBox).
    const bool shadowExact = (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u;
    float rayEnd = 0.0;
    const uint sortedRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    for (uint i = 0u; i < sortedRoots; ++i) {
        if (rmRoots[i].kind != 0u || !rmRootVisible(i)) continue;
        vec3 testMin, testMax;
        if (shadowExact) rmShadowRootTestBox(i, testMin, testMax);
        else rmRootTestBox(i, testMin, testMax);
        float t0, t1;
        if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) continue;
        // Roots whose interval starts beyond the distance bound are dropped
        // here (and again in the fallback list below and in the march itself,
        // which clips every interval to its tMax argument).
        if (t1 <= 0.0 || t0 >= maxT) continue;
        rayEnd = max(rayEnd, min(t1, maxT));
        rmInsertRootInterval(iv, ivCount, i, t0, t1);
    }

    // Per-ray shadow distance. Inside this the march is unchanged; beyond it
    // there is no SOLID geometry on the ray, so clipping every interval to it
    // cannot hide an occluder. Roots past the interval-sort budget are marched
    // in table order and their extents are not known yet, so the full maxT is
    // kept in that (rare) case.
    float rayLimit = (pc.rootCount > sortedRoots) ? maxT : min(rayEnd, maxT);

    // Distance-scaled step budget (R2). A ray that is only `rayLimit` long and
    // samples the inherited `lodCell` can need about rayLimit / lodCell cells;
    // the margin covers the hierarchy descent/pops and retries. The near field
    // (small lodCell) therefore keeps the full budget, while distant hits with
    // coarse cells and rays that leave the layers early retire much sooner.
    // ubo.shadowMaxSteps stays the hard cap (and wins when it is smaller), and
    // the sampled cell size stays exactly `lodCell`: only the number of samples
    // changes, never the LOD contract.
    const int stepCap = clamp(int(ubo.shadowMaxSteps), 1, RM_SHADOW_STEPS);
    const int scaledBudget = int(ceil(rayLimit / max(lodCell, eps))) +
                             RM_SHADOW_DESCENT_MARGIN;
    const int stepBudget = min(stepCap, max(RM_SHADOW_MIN_STEPS, scaledBudget));

    float visibility = 1.0;
    // Sorted intervals first, then the roots past the sorting budget in table
    // order: one rmShadowMarchRoot call site for both lists (the driver clones
    // each call site, and the shadow march body is one of the largest blocks in
    // the shader).
    const int shadowCount = ivCount + int(pc.rootCount - sortedRoots);
    rmShadowFieldPass = true;
#ifdef OCTREE_SDF_COMPRESSION
    const uint shadowPrevRoot = rmCompressedRoot;
#endif
    for (int k = 0; k < shadowCount; ++k) {
        uint root;
        float t0, t1;
        if (k < ivCount) {
            root = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
            if (t0 >= rayLimit) continue;
        } else {
            root = uint(k - ivCount) + sortedRoots;
            if (rmRoots[root].kind != 0u || !rmRootVisible(root)) continue;
            vec3 testMin, testMax;
            if (shadowExact) rmShadowRootTestBox(root, testMin, testMax);
            else rmRootTestBox(root, testMin, testMax);
            if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) continue;
            if (t1 <= 0.0 || t0 >= rayLimit) continue;
        }
        float occlT;
#ifdef OCTREE_SDF_COMPRESSION
        rmCompressedRoot = root;
#endif
        if (rmShadowMarchRoot(root, ro, rd, invRd, rayLimit, lodCell,
                              bias, stepBudget, softness, shadowExact,
                              t0, t1, occlT, visibility)) {
            rmDebugShadowT = occlT;
            rvmStatTerminated(rayClass);
            rmShadowFieldPass = false;
#ifdef OCTREE_SDF_COMPRESSION
            rmCompressedRoot = shadowPrevRoot;
#endif
            return 1.0;
        }
    }
    rmShadowFieldPass = false;
#ifdef OCTREE_SDF_COMPRESSION
    rmCompressedRoot = shadowPrevRoot;
#endif
    return clamp(1.0 - visibility, 0.0, 1.0);
}

// Directional-sun wrapper: same march bounded by the scene shadow distance.
float solidShadowTrace(vec3 p, vec3 n, vec3 l, uint rayClass,
                       float visibilityWeight, out int shadowHint) {
    float maxT = (ubo.shadowMaxDistance > 0.0)
        ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
        : max(ubo.farPlane, 1.0);
    return solidShadowTraceRange(p, n, l, maxT, rayClass, visibilityWeight,
                                 ubo.shadowSoftness, shadowHint);
}

#endif // !OCTREE_TRACE_ONLY

#ifndef OCTREE_TRACE_ONLY
// ── Ray-marched water surface waves ───────────────────────────────────────
// The SDF water surface is flat, so the raster water's animated swell is
// recovered per pixel exactly like its fragment normal: the shared fBm wind
// field sets the propagation direction and the saturating wind-sea amplitude,
// and the analytic Gerstner gradient tilts the SDF normal. The same sample
// returns the vertical wave height so the reflection/refraction origins ride
// the moving surface.
struct RmWaterSurface {
    vec3 normal;  // wave-perturbed interface normal
    float height; // vertical displacement along the flat SDF normal (m)
    float crest;  // normalised Gerstner crest profile (wf.swell, [-1,1])
    float slope;  // normalised Gerstner crest slope (wf.swellSlope)
};

RmWaterSurface rmWaterSurface(WaterParamsNamed wp, vec3 p, vec3 N, float detail,
                               vec2 dPosdx, vec2 dPosdy) {
    RmWaterSurface s;
    s.normal = N;
    s.height = 0.0;
    s.crest = 0.0;
    s.slope = 0.0;

    // Shared animation clock (SkyUniform::windTime is the live main clock,
    // advanced every frame even when the raster water pass is skipped).
    float t = sky.windTime;
    vec3 w = windSVF(p, t);
    vec2 windXZ = w.xz;
    float windSpeed = length(windXZ);
    // Propagation direction: the live wind; the authored angle is only the
    // still-air fallback (same rule as waterWindWave() in WaterTese.glsl).
    vec2 dir = (windSpeed > 1e-4) ? windXZ / windSpeed
                                  : normalize(wp.waveDirection + vec2(1e-5, 0.0));

    // The raster surface applies the per-pixel FBM ripple normal independently
    // of the Gerstner swell (sub-tessellation detail), so the ray-marched
    // surface does the same. Without it a hit with waves off falls back to the
    // perfectly flat SDF normal and reads as flat shading.
    if (!wp.enableWaves || wp.bumpAmplitude <= 0.0) {
        s.normal = waterRippleNormal(N, N, p, dir, t, wp, detail);
        return s;
    }

    // Saturating wind response: calm air leaves nearly flat water, strong wind
    // builds the authored sea. response = 0 keeps the height constant.
    float ref = max(wp.windWaveReference, 0.5);
    float windNorm = 1.0 - exp(-max(windSpeed, 0.0) / ref);
    float ampScale = mix(1.0, windNorm, clamp(wp.windWaveResponse, 0.0, 1.0));

    // Deep-water sentinel: the SDF layer does not store a column depth here.
    // Using the shore fade would flatten the whole lake; the waterline case is
    // already handled by the near-zero water thickness at the shore.
    WaterWaveField wf = waterWaveField(p, t, -1.0,
        wp.bumpAmplitude * ampScale, dir, wp, false, 3,
        dPosdx, dPosdy);
    if (wf.calmMask <= 0.0) {
        s.normal = waterRippleNormal(N, N, p, dir, t, wp, detail);
        return s;
    }

    vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    vec3 n = normalize(N - dot(wf.grad, T) * T - dot(wf.grad, B) * B);
    if (!(dot(n, n) > 0.25)) n = N;
    if (dot(n, N) < 0.0) n = -n;
    s.normal = waterRippleNormal(n, N, p, dir, t, wp, detail);
    s.height = wf.height;
    s.crest = wf.swell;
    s.slope = wf.swellSlope;
    return s;
}

#endif // !OCTREE_TRACE_ONLY

// ── Primary budget LOD and sky/horizon early-out (T1) ──────────────────────
// Distance-adaptive budget for ONE root march. `t0` is the ray-box entry of the
// root interval (< 0 when the origin already sits inside the root box, which is
// the near case). The result is a pure function of (budget, t0), so a root's
// march is identical every frame the root entry distance is: no temporal
// flicker, and the near tiers are the historical budget exactly.
int rmPrimaryStepBudget(int budget, float t0) {
    // Runtime override (RaymarchWidget): an invalid pair keeps the constants.
    const bool lodOverride = ubo.raymarchLodFullDist > 0.0 &&
                             ubo.raymarchLodFarDist > ubo.raymarchLodFullDist;
    const float fullDist = lodOverride ? ubo.raymarchLodFullDist
                                       : RM_PRIMARY_LOD_FULL_DIST;
    const float farDist = lodOverride ? ubo.raymarchLodFarDist
                                      : RM_PRIMARY_LOD_FAR_DIST;
    // Near root, or a NaN/absent entry: keep the caller's budget untouched.
    if (!(t0 > fullDist)) return budget;
    // The LOD may only ever REDUCE the primary budget. min() also keeps a
    // lowered VULKAN_PRIMARY_STEPS A/B intact (at <= 512 nothing changes).
    const int farBudget = min(budget, max(budget / 2, RM_PRIMARY_LOD_MIN_STEPS));
    if (t0 >= farDist) return farBudget;
    const float k = clamp((t0 - fullDist) / (farDist - fullDist), 0.0, 1.0);
    // ceil(): a root that just crossed the near boundary keeps the full budget
    // (the ramp leaves an integer step only once it has really lost one).
    return clamp(int(ceil(mix(float(budget), float(farBudget), k))),
                 farBudget, budget);
}

// Conservative sky/horizon early-out. True only when the ray PROVABLY produces
// no hit for any root, which is the case when it leaves the scene volume
// upward: rd.y > 0 AND every visible root rejection box is entirely below the
// origin (its top is below ro.y). Then every box's y-slab exits behind the
// origin, rmRayBoxInv() rejects each one, and the loop below would test them
// all and find nothing. The proof never covers a root the loop still reaches:
//   * a root past the interval-sort budget takes the unsorted fallback loop, so
//     the scan cannot see it and the early-out stays off in that case;
//   * a descending ray (rd.y <= 0) can enter a root below the eye: no proof;
//   * NaN inputs make the comparisons fail "unsafe" (no early-out), never
//     "safe".
// The scan stops at the first visible root that reaches the camera height, so
// ground-facing pixels pay one box compare. The win is the sky/horizon band of
// an elevated camera (Lisbon ~450 m and Madeira ~2.2 km above the water, plus
// the mostly-sky Main default): those pixels skip the per-root slab tests, the
// interval sort and the whole traversal, and return the cleared record (no
// depth, no colour, no shading) exactly like a march that exhausted every root.
bool rmPrimaryRayEscapesUpward(vec3 ro, vec3 rd) {
    if (!(rd.y > 0.0)) return false;
    if (pc.rootCount > uint(RM_MAX_ROOTS)) return false;
    // CPU-precomputed "camera strictly above every primary-visible root box"
    // predicate: exact O(1) replacement for the per-pixel root scan.
    if ((pc.flags & RM_FLAG_PRIMARY_SKY_CLEAR) != 0u) return true;
    for (uint i = 0u; i < pc.rootCount; ++i) {
        if (!rmRootPrimaryVisible(i)) continue;
        vec3 testMin, testMax;
        rmRootTestBox(i, testMin, testMax);
        if (!(ro.y > testMax.y)) return false; // this root can still be entered
    }
    return true;
}

// ── Primary camera-ray traversal (pass 1 of the split) ────────────────────
// Marches every visible terrain layer root and returns the nearest accepted
// hit. Writes NO colour and no shading state: the caller owns gl_FragDepth
// and, in the split path, the hit record. rmInheritedLodSize is set here for
// the dormant pre-split source; the shading pass recomputes what it needs
// from the record (rmShadeResolvedHit).
bool rmTraversePrimaryFrom(vec3 ro, vec3 rd, float tStart,
                           out float nearestT, out uint nearestNode,
                           out uint nearestRoot, out int nearestBrush,
                           out vec3 nearestNormal) {
    rmCount(RM_COUNTER_RAYS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
    rmVsoResetRay();
#endif
#ifndef OCTREE_TRACE_ONLY
    rmHitStackDepth = 0;
    rmHitStackRoot = 0xFFFFFFFFu;
#endif
    // The out parameters are the march's accumulators: initialize them here so
    // the moved loop body preserves the original march order.
    nearestT = 1.0e30;
    nearestNode = 0u;
    nearestRoot = 0u;
    nearestBrush = RAYMARCH_DISCARD_BRUSH;
    nearestNormal = vec3(0.0);
    bool found = false;
    // Initialize the visibility record for a new camera ray; continuation
    // rays keep the accumulated opacity/depth and only test their own state.
    uint pixel = rvmPixelIndex();
    if (tStart <= 0.0) rvmInitPixel(pixel);
    rvRayStatClass = RV_CLASS_PRIMARY;
    if (rvmTestRay(pixel, RV_CLASS_PRIMARY, 1.0, true, tStart)) {
        return false;
    }
    rvmStatEntered(RV_CLASS_PRIMARY);
    // T1 sky/horizon early-out: a ray that provably leaves every root interval
    // before entering one is a cleared record. It runs before the guarded
    // reciprocals below so those pixels pay a single y-compare, not a divide.
    if (rmPrimaryRayEscapesUpward(ro, rd)) {
        rvmMarkPrimaryMiss(pixel);
        return false;
    }
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));

    // Nearest hit across every visible terrain layer root (Solid + Water).
    // Roots are ordered by rejection-box entry (the stored-cell surface AABB,
    // or the root cube while tessellation displacement is active), so the first
    // hit found clamps every later march. The box bounds every point the root
    // march samples, so rejecting a missed root or stopping behind a hit cannot
    // skip geometry.

    // Primary step budget (T1 step-budget A/B). The renderer clamps
    // VULKAN_PRIMARY_STEPS to [RM_PRIMARY_MIN_STEPS, RM_MAX_STEPS] and pushes
    // it in pc.primarySteps, so the default push marches exactly like the old
    // hard-coded RM_MAX_STEPS and an A/B is a run, not a shader edit. The
    // displaced band keeps its tighter RM_DISPLACEMENT_STEPS cap, but never
    // above the knob, so lowering the budget also bounds displaced roots.
    // Shadow rays read their own budget (solidShadowTrace) and are unaffected.
    const int primaryBudget =
        clamp(int(pc.primarySteps), RM_PRIMARY_MIN_STEPS, RM_MAX_STEPS);
    const int displacedBudget = min(RM_DISPLACEMENT_STEPS, primaryBudget);

    RmRootInterval iv[RM_MAX_ROOTS];
    int ivCount = 0;
    const uint sortedRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    for (uint i = 0u; i < sortedRoots; ++i) {
        if (!rmRootPrimaryVisible(i)) continue;
        vec3 testMin, testMax;
        rmRootTestBox(i, testMin, testMax);
        float t0, t1;
        rmCount(RM_COUNTER_ROOT_TESTS);
        if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) {
            rmCount(RM_COUNTER_EARLY_ROOTS);
            continue;
        }
        if (t1 <= tStart) continue;
        rmInsertRootInterval(iv, ivCount, i, t0, t1);
    }

    // One traversal over the sorted intervals followed by the roots past the
    // sorting budget (which keep their table order, exactly like the old
    // unsorted fallback loop). The two lists share ONE rmMarchRoot call site:
    // a second call site makes the driver's inliner clone the whole per-root
    // march (field, displacement, hit validation) into the fragment, which is
    // what made the startup pipeline compile take minutes on RADV.
    const int marchCount = ivCount + int(pc.rootCount - sortedRoots);
    // T1 empty-root early-out: no root entered a positive interval and no root
    // is left for the unsorted fallback, so no candidate exists. A successful
    // rmRayBoxInv() always reports t1 >= 0, so "no candidate" is exactly "no
    // interval inserted", and the loop below would call rmMarchRoot() for
    // nothing. Return the cleared record instead.
    if (marchCount == 0) {
        rvmMarkPrimaryMiss(pixel);
        return false;
    }
    for (int k = 0; k < marchCount; ++k) {
        uint i;
        float t0, t1;
        if (k < ivCount) {
            i = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
            if (t0 >= nearestT || t1 <= tStart) {
                rmCount(RM_COUNTER_EARLY_ROOTS);
                continue;
            }
        } else {
            i = uint(k - ivCount) + sortedRoots;
            if (!rmRootPrimaryVisible(i)) continue;
            vec3 testMin, testMax;
            rmRootTestBox(i, testMin, testMax);
            rmCount(RM_COUNTER_ROOT_TESTS);
            if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) {
                rmCount(RM_COUNTER_EARLY_ROOTS);
                continue;
            }
            if (t1 <= tStart) continue;
        }
        // T1 distance-adaptive budget for this root: near roots keep the full
        // primary budget, distant/horizon roots get fewer steps. A displaced
        // solid root still honours its own tighter cap, applied after the LOD
        // so this rule can only reduce the value. The hit record itself
        // (t/node/root/brush/normal) is written for any distance, so only the
        // iteration ceiling changes, never what is recorded for an accepted hit.
        const int baseBudget = (ubo.displacementEnabled != 0u &&
                                rmRoots[i].kind != 1u)
            ? displacedBudget : primaryBudget;
        const int rootBudget = min(baseBudget,
                                   rmPrimaryStepBudget(primaryBudget, t0));
        uint node;
        float t;
        int brush;
        vec3 normal;
#ifdef OCTREE_SDF_COMPRESSION
        rmCompressedRoot = i;
#endif
        const bool haveRootInterval =
            ((pc.flags & RM_FLAG_ROOT_INTERVAL_REUSE) != 0u) ||
            rmRootBoxIsCube();
        if (rmMarchRoot(rmRoots[i].node, ro, rd, invRd, nearestT,
                        haveRootInterval, t0, t1, tStart,
                        node, t, brush, normal, rmRoots[i].kind == 1u,
                        rootBudget) &&
            t < nearestT) {
            nearestT = t;
            nearestNode = node;
            nearestRoot = i;
            nearestBrush = brush;
            nearestNormal = normal;
            found = true;
        }
    }
    if (!found) {
        rvmMarkPrimaryMiss(pixel);
        return false;
    }
    rvmSetPrimaryDepth(pixel, nearestT);
    rvmStatTerminated(RV_CLASS_PRIMARY);
    rmCount(RM_COUNTER_HITS);
    rmCountMax(RM_COUNTER_MAX_ITERS,
               uint(max(rmDebugIterations, 0)));
    // Effective primary LOD at the accepted hit. Preserved verbatim so every
    // shadow ray launched while shading this surface evaluates the same octree
    // representation (rmShadowMarchRoot).
    rmInheritedLodSize = rmNodeSize(nearestNode);
#ifdef OCTREE_SDF_COMPRESSION
    rmCompressedRoot = nearestRoot;
#endif
    const bool isWater = rmRoots[nearestRoot].kind == 1u;
    // rmHitAllowed() already rejected solid DISCARD_BRUSH_INDEX cells and
    // non-upward water faces. Keep the solid guard as a defensive backstop;
    // water shading is driven by the +Y surface geometry, not the material
    // index (shore cells may still carry the NormalBrush discard value).
    if (!isWater && nearestBrush == RAYMARCH_DISCARD_BRUSH) return false;
    return true;
}

// Original entry point: camera ray starting at t=0. Kept as a thin wrapper so
// existing callers stay unchanged while the continuation path shares the exact
// same root traversal and visibility contract.
bool rmTraversePrimary(vec3 ro, vec3 rd,
                       out float nearestT, out uint nearestNode,
                       out uint nearestRoot, out int nearestBrush,
                       out vec3 nearestNormal) {
    return rmTraversePrimaryFrom(ro, rd, 0.0, nearestT, nearestNode,
                                 nearestRoot, nearestBrush, nearestNormal);
}

#endif // OCTREE_RAYMARCH_PRELUDE_GLSL
