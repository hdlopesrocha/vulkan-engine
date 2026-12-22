#pragma once

#include "src/core/settings/FoliageSettings.hpp"
#include "src/core/settings/SdfVegetationSettings.hpp"
#include "src/core/types/ProceduralSdfSettings.hpp"
#include "src/core/types/WindParticlesSettings.hpp"
#include "src/core/types/WindRaymarchSettings.hpp"
#include "src/world/weather/VolumetricSunlightSettings.hpp"

class Settings {
public:
    // Grass representation selector (Settings widget: "Grass"):
    //   Sdf        = wind-reactive SDF-repetition grass/flower/small-plant
    //                patches inside biomes (default; see sdfVegetation)
    //   Bladed     = legacy triangle blade tufts + captured impostors
    //   None       = no grass
    // Minimal selects None (trees are unaffected); default and Maximum use
    // Sdf. Leaf clusters can also use SDF repetition (sdfVegetation.sdfLeaves).
    enum class GrassMode { Bladed = 0, None = 1, Sdf = 2 };

    // Editor visual theme. Futuristic is the project default; Classic restores
    // the stock ImGui dark style.
    enum class UiTheme { Classic = 0, Futuristic = 1 };
    UiTheme uiTheme = UiTheme::Futuristic;

    void resetToDefaults() {
        *this = Settings{};
    }

    // ── Global ray-marched lighting gates ──────────────────────────────────
    // Each toggle suppresses the matching secondary ray entirely (not just
    // its contribution), so turning an effect off also removes its GPU cost.
    // The per-layer WaterSettings toggles/strengths still apply on top.
    // Defaults are the Minimal preset: the primary octree Solid/Water march
    // is the ONLY ray cast. Maximum enables every secondary technique below.
    bool enableShadows = false;
    bool enableReflections = false; // water mirror lobe + solid env reflection
    bool enableRefractions = false; // water Snell/bed lobe
    // One-bounce diffuse GI: cosine-weighted hemisphere rays march the same
    // solid octree and pick up the albedo of the surfaces they hit. The
    // secondary hit is shaded cheaply (albedo x sun/ambient, no shadow ray),
    // so bounce rays never recurse. Off by default: it is the most expensive
    // secondary effect (samples x march per shaded pixel).
    bool diffuseGIEnabled = false;
    int diffuseGISamples = 4;              // hemisphere rays (clamped 1..16)
    int diffuseGISteps = 48;               // trace steps per ray (clamped 8..128)
    float diffuseGIDistance = 128.0f;      // max bounce-ray length (m)
    float diffuseGIIntensity = 1.0f;       // bounce light multiplier
    // SDF shadow raymarch (octree path). The ray always inherits the primary
    // hit's effective LOD; these controls only bound cost and penumbra.
    // softness: 0 = hard, otherwise k in visibility = min(v, k * distance / t).
    // maxDistance: 0 = use the camera far plane (bounded by the shader cap).
    // maxSteps: early-out step budget (1..256, shader cap 256). Phase 3
    // A/B: 64 steps cuts the cork solid pass by ~12 ms against 256 with no
    // visible shadow change at the 2 km shadow distance; 128/256 remain
    // available from the widget and VULKAN_SHADOW_STEPS.
    float shadowSoftness = 8.0f;
    float shadowMaxDistance = 2048.0f;
    int shadowMaxSteps = 64;
    // Volumetric clouds (sky raymarch + ground shadows + reflections).
    // Minimal preset disables; Maximum enables. Default off: the sky
    // gradient renders without the volumetric march.
    bool cloudsEnabled = false;
    // Legacy bladed grass (triangle tufts + impostors). Derived from grassMode
    // every frame (MyApp): true only for GrassMode::Bladed. SDF grass is gated
    // by grassMode == Sdf and sdfVegetation.enabled.
    bool vegetationEnabled = false;
    // ── Procedural tree families (Main scene) ─────────────────────────────
    // Each family owns three hidden SDF layers (young/mature/old), each with
    // its own baked impostor atlas. Disabling a family hides both its real
    // geometry and its billboards; the other families are unaffected.
    bool corkTreesEnabled = true;
    bool eucalyptusTreesEnabled = true;
    bool pineTreesEnabled = true;
    // ── Wind-trail particles (WindRenderer) ────────────────────────────────
    // GPU-advected particles that follow the shared wind field and draw fading
    // world-space trails. Off by default (an optional visualization); toggle
    // it on here or in the Wind Trails widget. Trail duration/color/
    // width and the particle count live in `windParticles`
    // (WindParticlesWidget); the wind itself is the shared Wind widget field.
    bool windParticlesEnabled = false;
    WindParticlesSettings windParticles;
    // WindRaymarchRenderer: renders |wind| == targetSpeed as a raymarched
    // isosurface shape. Off by default (a diagnostic/visualization mode).
    bool windRaymarchEnabled = false;
    WindRaymarchSettings windRaymarch;
    // Shadow-aware volumetric sunlight and crepuscular rays. Disabled by
    // default so the baseline renderer output is preserved; presets, geometry
    // shadow marching, temporal accumulation and debug views are configured in
    // the dedicated Volumetric Lighting widget or headless environment.
    VolumetricSunlightSettings volumetricSunlight;
    // Instanced tree leaf cards (foliage/): shared by the loader, renderer
    // and Tree Foliage editor. The tree loader snapshots this block.
    foliage::FoliageSettings foliage;
    // SDF-repetition vegetation settings: grass/flower/small-plant patches
    // and tree leaf clusters. Active in GrassMode::Sdf (grass) and whenever
    // sdfLeaves is enabled (leaves).
    SdfVegetationSettings sdfVegetation;
    // Active grass representation (see GrassMode). Default: SDF repetition
    // inside biomes; Minimal selects None, Bladed remains selectable.
    GrassMode grassMode = GrassMode::Sdf;
    // Ray-cast quality: the SDF raymarcher AND the sky cloud raymarcher cast
    // one ray per NxN screen-pixel block (1 = one ray per pixel).
    // 4 = the Minimal default; Maximum uses the 2x2 reference tier.
    int raycastPixelSize = 4;
    // ── SDF march quality tiers (perf report 25 M12) ─────────────────────
    // Tier precedent: report-23 C1 (Settings::textureArraySize, default 1024,
    // low 512, idle-guarded reallocate) and report-24 H8 (tiered equirect
    // bake, recreate on tier change). Unlike those, march tiers need no
    // device idle and no target recreation: they stream through the existing
    // SdfRenderer setters into SdfParamsUBO (per-frame calls in MyApp, the
    // renderer dedupes unchanged values), so preset switches stay instant.
    // Maximum keeps the reference budgets; Minimal marches cheaper, and the
    // defaults below are that Minimal tier.
    //   sdfMaxSteps: march step budget (clamped 16..256 in the setter; the
    //     shader hard-caps at SDF_MAX_STEPS_HARD = 256). Minimal 32.
    //   sdfSmokeSamples: phase-B smoke resolve samples (clamped 4..12; the
    //     shader loop keeps the constant trip count 12 with an early break).
    //     Minimal 6. The fixed shadow-resolve constant is unchanged.
    // CPU distance-scaled maxSteps per container is NOT implemented: render()
    // issues one instanced draw over all containers from a single global UBO
    // budget, so per-container budgets need a draw split + shader plumbing
    // (see the TODO at SdfRenderer::render). Tier-only for now.
    int sdfMaxSteps = 32;
    int sdfSmokeSamples = 6;
    // Ray marching master gate: the generic SDF raymarcher (fire, smoke).
    // The sky cloud raymarch has its own Volumetric Clouds toggle.
    // Minimal preset turns this off; Maximum turns it on.
    bool rayMarchingEnabled = false;
    bool normalMappingEnabled = true;
    bool roughnessEnabled = true;
    bool aoEnabled = true;

    // ── Water droplets (GPU particle system + SDF ray-marched rendering) ──
    // 2048 particles are simulated on the GPU (spatial-hash broad phase,
    // sphere/SDF contacts, impulse solver) and rendered by ray marching their
    // SDF spheres with refraction + reflection. The simulation is re-seeded
    // inside `dropletSpawnRadius` every `dropletResetSeconds`, centred at
    // (0, terrainHeight + dropletSpawnHeight, 0) — i.e. a ball of droplets
    // hovering above the height map that then falls onto and into it, colliding
    // with the terrain SDF and with each other.
    // Physics and rendering are independent: the values below never change the
    // terrain's rendering LOD and the render LOD never changes the collision.
    bool dropletsEnabled = false;       // master gate (sim + draw)
    int dropletCount = 2048;           // simulated particles (<= capacity 8192)
    float dropletSpawnRadius = 128.0f; // spawn volume radius (m)
    float dropletSpawnHeight = 600.0f; // spawn centre height ABOVE the terrain (m)
    float dropletRadius = 2.5f;        // particle sphere radius (m), sim + render
    float dropletResetSeconds = 30.0f; // full re-seed interval (s)
    float dropletGravity = 9.81f;      // m/s^2 (downward)
    float dropletRestitution = 0.25f;  // bounce factor at SDF/water contacts
    float dropletFriction = 0.35f;     // tangential (Coulomb-clamped) friction
    float dropletDamping = 0.02f;      // per-second linear drag
    float dropletIor = 1.333f;         // refraction index for the render
    int dropletSolverIterations = 3;   // pairwise impulse iterations per substep
    int dropletSubsteps = 4;           // fixed substeps per frame (dt = frame/n)
    bool dropletStats = false;         // read contact/overflow counters (log)

    // ── Scene server (serve THIS application's live scene) ─────────────────
    // When enabled, MyApp starts a SceneServer bound to its own LocalScene:
    // remote clients (the bundled web viewer, or another engine instance in
    // --remote mode) receive the chunk ladder and every live octree edit, the
    // same protocol bin/server speaks. Off by default; the port must be free.
    bool serveScene = false;
    int serveScenePort = 8090;

    // Debug visuals
    bool showBoundingBoxes = false;
    bool showSDFDebug = false;

    // Debug: canonical view IDs in src/render/gpu/includes/debug/DebugMode.hpp (0 = normal
    // render). Drives the raster solid/water shaders and the RT reference-path
    // forcing; both surfaces dispatch on the same IDs.
    int debugMode = 0;

    // Triplanar
    float triplanarThreshold = 0.12f;
    float triplanarExponent = 1.0f;

    // ── Surface texture mapping ────────────────────────────────────────────
    // Surface mapping is selected per material (MaterialProperties::
    // surfaceMappingMode); these settings tune the shared SDF/spline
    // preprocessing caches. The raw Settings layout keeps the legacy 4-byte
    // global mode slot reserved so saved bundles keep every following field's
    // offset.
    uint32_t reservedLegacySurfaceMappingMode = 0u;

    // SDF Surface-Following (Implicit UVs: pointwise logarithmic maps with
    // CPU seed placement / geodesic seed graph and frame+offset alignment).
    float sdfMappingSeedSpacing = 30.0f;    // metres, world-space seed lattice
    float sdfMappingMaxPatchRadius = 36.0f; // metres, max log-map walk radius
    int sdfMappingIntegrationSteps = 16;    // bounded log-map walk iterations (4..64)
    bool sdfMappingCurvatureAware = true;   // curvature-aware second-order walk
    float sdfMappingBlendWidth = 4.0f;      // metres, smooth seed frontier blend
    int sdfMappingMaxConnections = 6;       // seed adjacency degree (1..8)

    // Smoothed Geodesic Splines (Madan & Levin 2025: radial curves with
    // adaptive curvature substepping, holonomy smoothing, periodic/natural
    // cubic splines and a bounded inverse query).
    int splineMappingRadialCurves = 12;     // even radial directions (4..32)
    float splineMappingRadialStep = 4.0f;   // metres per radial control step
    float splineMappingMaxRadius = 32.0f;   // metres, max chart radius
    int splineMappingMaxRadialSteps = 8;    // radial control steps (1..16)
    float splineMappingNormalAlignment = 0.70710678f; // cos(pi/4) substep gate
    float splineMappingHolonomyStrength = 0.05f;      // periodic Laplacian regularizer (0..1)
    float splineMappingSampleDensity = 1.0f;          // overlap sampling multiplier (0.25..4)
    float splineMappingOverlapBlend = 6.0f;           // metres, chart overlap blend width

    // LoD rendering: per-chunk LoD ladder selection. Each chunk publishes
    // decimated levels (0 = full detail, N = coarsest). The GPU gate walks the
    // ladder hierarchically: a cell is subdivided while the camera is closer to
    // its AABB than `baseCell * level * lodBias`, and the first cell that is
    // not recursed into is the one drawn — exactly one rung per region (no
    // holes, no overlap). Larger values push coarser levels farther away (more
    // detail, more triangles) and smaller values switch to coarse meshes sooner
    // (fewer triangles). 0 = always coarsest, 64+ = effectively full detail
    // everywhere.
    float lodBias = 8.0f;

    // LoD rendering: maximum target LoD level the GPU band test may select for a
    // chunk. Clamps the coarsest level chosen, so geometry never renders coarser
    // than this level. 16 = effectively unlimited (chunk ladders rarely exceed
    // ~5 levels); lower values force only the finer chunk levels to be drawn
    // (more triangles, fewer coarse ancestors).
    int maxTargetLod = 16;

    // Tessellation
    bool tessellationEnabled = false; // user-enabled (was default false)
    // Terrain is rendered exclusively by the full-screen octree SDF raymarch
    // (Solid and Water layers in one pass); there is no terrain rasterizer and
    // no terrain chunk VBO/IBO path. The raymarch applies the same tessellation
    // height displacement as the retired raster path by folding it into the
    // SDF (Settings::tessellationEnabled).
    //
    // Screen-space hit tolerance in pixels; 0 = off; 0.25 is the recommended
    // start; larger values cut distant/grazing march steps at a sub-pixel
    // accuracy cost.
    float octreeRaymarchScreenEps = 0.0f;
    // Distance-adaptive octree raymarch LOD, exposed in the Raymarch widget.
    // `octreeRaymarchLodPixels` is the screen-space cell target: the march
    // stops descending into children once a cell covers at most that many
    // pixels, so it is the distance where LOD coarsening starts (8 px default;
    // larger = coarsen closer = faster/blockier, smaller = finer/further).
    // The two distances shape the per-root primary step-budget ramp: roots
    // entered before `octreeRaymarchLodFullDist` keep the full budget, roots
    // past `octreeRaymarchLodFarDist` get the half-budget floor, linear in
    // between (300 m / 3000 m defaults).
    float octreeRaymarchLodPixels = 8.0f;
    float octreeRaymarchLodFullDist = 300.0f;
    float octreeRaymarchLodFarDist = 3000.0f;
    // True raymarched displacement master switches (material fields live in
    // MaterialProperties; these gate true displacement and the live 3D
    // procedural SDF CSG path globally). Default/Minimal keeps the primary
    // octree march on the flat base surface; Maximum restores it.
    bool displacementEnabled = false;
    bool displacementAOEnabled = true;
    float tessellationFactor = 1.0f;
    float tessMaxDistance = 512.0f;
    float tessMinDistance = 1.0f;

    // Camera clip planes
    float nearPlane = 0.1f;
    float farPlane = 8092.0f;

    // ── Infinite terrain (Main scene) ──────────────────────────────────────
    // HeightmapIslandTerrain installs a camera listener that keeps the procedural
    // heightmap populated in a horizontal radius around the camera. Only
    // never-generated cells are stamped, and every stamp is a boolean union
    // with the existing octree, so props and brush edits are never replaced.
    // The initial finite Main map is always built; this extends it without
    // bounds as the camera moves.
    bool infiniteTerrainEnabled = true;
    // Horizontal coverage radius in metres (clamped to 128..32768 by the
    // listener). Adjustable live: the next coverage scan uses the new value.
    float infiniteTerrainRadius = 1024.0f;

    // Impostor rendering hand-off distance (m): beyond this distance bladed
    // grass tufts are drawn as pre-captured camera-facing impostor quads.
    // 0 = disabled (every tuft stays geometric).
    float impostorDistance = 512.0f;

    // ── Vegetation offscreen render scale (perf report 22 M12) ─────────────
    // The vegetation color + depth targets render at this fraction of the
    // swapchain size; the composite upsamples (color bilinear; the depth takes
    // the CLOSEST of the 2x2 taps when scaled, so vegetation silhouettes are
    // never eroded by the averaged sky value). Vegetation detail is leaf-scale,
    // which the impostor path already abandons at range, so 0.5 on the dense
    // presets is a 4x cut in shaded vegetation pixels. Applied when the
    // targets are (re)created: immediately on change, or on swapchain resize.
    float vegetationRenderScale = 1.0f;

    // ── Main material texture-array resolution (perf report 23 C1) ─────────
    // The five material arrays (albedo/normal/bump/roughness/ao) are RGBA8
    // with a full mip chain at Size x Size per layer and are the largest
    // single image commitment in the engine (~750 MB at 1024 with the
    // content-derived layer count). 1024 is the default; the low presets set
    // 512, which quarters the commitment. Applied on the frame the value
    // changes: one device idle, then the layers are re-uploaded and the
    // mixer's generated layers refreshed (the array semantics — layer
    // indices, materials, mixer targets — are resolution-independent).
    int textureArraySize = 1024;

    // ── Universal procedural SDF material quality (appended so older scene
    // bundles' raw Settings prefix remains compatible; V6 stores the tail) ──
    // Independent from the global displacement master; changing it never
    // disables SDF geometry or alters repetition/seed positions.
    ProceduralSdfSettings proceduralSdf;

    // ── Unified ray transport A/B controls (appended; older scene bundles'
    // raw Settings prefix remains compatible) ─────────────────────────────
    // Bit flags: 1 unified traversal (B), 2 adaptive bounded-medium
    // integration (C), 4 traversal interval merging (D), 8 contribution-aware
    // rejection/termination (E). 15 is the combined configuration (F); 0 is
    // the reference renderer (A). The default 12 (D|E) is the exact-traversal
    // performance preset; set 0 or VULKAN_RAY_TRANSPORT=A for reference parity.
    // Clamped to [0,15] when uploaded.
    int rayTransportMode = 12;
    // Bounded medium segment budget for the adaptive atmosphere integrator,
    // clamped to [2, 16]. Defaults to 8 (matches the cloud shadow tap cap).
    int rayTransportMediumSteps = 8;
    // Contribution epsilon used by the E transport mode and adaptive-medium
    // early termination, clamped to [0, 0.05]. Default 0.01 bounds the dropped
    // radiance of rejected secondary rays/terminated layers at 1%.
    float rayTransportContributionEpsilon = 0.01f;

    // ── Shared Virtual SDF Octree (SVSO, experimental) ────────────────────
    // Disabled by default until correctness and measured gains are shown. A
    // temporary per-ray spatial hierarchy reuses conservative procedural SDF
    // intervals; the existing exact ray marcher stays the leaf fallback.
    bool proceduralVirtualOctreeEnabled = false;
    bool proceduralVirtualSharedCache = false;
    int proceduralVirtualMaxDepth = 3;       // 1..6 subdivision levels
    int proceduralVirtualMaxNodes = 64;      // per-ray virtual node budget
    float proceduralVirtualMinCellSize = 0.1f; // world metres (0 = no floor)
    // Strategy bits: low2 sampling mode (0 centre, 1 centre+corners,
    // 2 adaptive corners), bit 2 parent interval reuse.
    int proceduralVirtualStrategy = 0;
    bool proceduralVirtualStats = false;     // opt-in atomic counters
};
