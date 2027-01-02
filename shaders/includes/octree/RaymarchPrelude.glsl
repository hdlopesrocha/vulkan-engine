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
#include "../../includes/octree/RaymarchDynamicSdf.glsl"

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

#include "../../includes/DebugModes.glsl"
#include "../../includes/Textures.glsl"
// Set=1 binding 0: brush SDF description. shadeSolidSurface() evaluates it for
// PAINT/REMOVE tinting, exactly like the raster solid shader.
#include "../../includes/brush/BrushSdf.glsl"

#include "../../includes/Common.glsl"
// Thunderstorm lightning + sparse surface-water sampling (set 2 binding 6).
#include "../../includes/weather/Lightning.glsl"
#include "../../includes/weather/SurfaceWater.glsl"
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

// View-rotation-independent angular size of one pixel, recovered from the
// inverse view-projection. viewProjection[1][1] mixes the view rotation with
// the projection Y scale, so it collapses for steep/top-down cameras (e.g.
// the anatomy head-top view) and inflates screen-space fibre widths. The
// angular separation between the central ray and one vertical pixel offset
// is exact for every camera orientation.
float rmHairPixelWorldSize(float t) {
    const float ndcStep = 2.0 / max(pc.viewport.y, 1.0);
    const vec4 clipA = vec4(0.0, 0.0, 0.5, 1.0);
    const vec4 clipB = vec4(0.0, ndcStep, 0.5, 1.0);
    const vec4 wa = ubo.invViewProjection * clipA;
    const vec4 wb = ubo.invViewProjection * clipB;
    if (abs(wa.w) < 1.0e-6 || abs(wb.w) < 1.0e-6)
        return max(t, 0.0) * 0.001;
    const vec3 da = normalize(wa.xyz / wa.w - ubo.viewPosition);
    const vec3 db = normalize(wb.xyz / wb.w - ubo.viewPosition);
    return max(t, 0.0) * length(db - da);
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

#endif // OCTREE_RAYMARCH_PRELUDE_GLSL
