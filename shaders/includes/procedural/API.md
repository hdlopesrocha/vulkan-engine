# `shaders/includes/procedural/` API

Per-texture procedural material evaluator for the GPU texture generator.
Requires the generator's parameter binding declared by
[`../../ssbo/ProceduralTextureParams.glsl`](../../ssbo/ProceduralTextureParams.glsl)
(`layout(std430, set = 0, binding = 0) readonly buffer ProceduralTextureParamsBlock { ProceduralTextureParamsGpu procTex; };`).
Tileable 2D noise helpers come from
[`../noise/ProceduralNoise.glsl`](../noise/ProceduralNoise.glsl); seamless 3D
noise, Voronoi, SDF primitives/operators, top-surface and AO helpers come from
[`ProceduralSdf.glsl`](ProceduralSdf.glsl).

## 3D SDF library (`ProceduralSdf.glsl`)

- `uint procSdfHashU(uvec3 v)`, `float procSdfHash3(vec3 cell, float seed)`, `vec3 procSdfGradient3(vec3 cell, float seed)`, `vec3 procSdfFade(vec3 t)` — deterministic 3D hashing/fade helpers.
- `float procTilePerlin3(vec3 p, vec3 period, float seed)` — periodic 3D gradient noise in `[-1,1]`, each integer period component wrapped exactly.
- `float procTileFbm3(vec3 p, vec3 period, int octaves, float persistence, float lacunarity, float seed)` — seamlessly tiling 3D fBm (1–6 octaves, rounded integer octave periods).
- `float procSliceFbm(vec2 uv, float freq, float depth, int octaves, float seed)` — slice of a periodic 3D fBm at fixed depth; `freq` is the integer frequency per tile and the z axis uses the same period.
- `struct ProcVoronoi3 { float f1; float f2; float edge; float hash; vec3 cell; }` and `ProcVoronoi3 procTileVoronoi3(vec3 p, vec3 period, float jitter, float seed)` — periodic 3D Voronoi (nearest/second distance, boundary edge, cell hash, wrapped cell coordinate).
- `float procSdRoundBox(vec3 p, vec3 b, float r)`, `procSdSphere(vec3 p, float r)`, `procSdEllipsoid(vec3 p, vec3 r)`, `procSdCapsule(vec3 p, vec3 a, vec3 b, float r)`, `procSdVerticalCapsule(vec3 p, float h, float r)`, `procSdCylinder(vec3 p, float h, float r)`, `procSdTorus(vec3 p, vec2 t)`, `procSdHexPrism(vec3 p, vec2 h)`, `float procSdHexagon2(vec2 p, float r)` — 3D/2D signed-distance primitives; `procSdHexagon2` is positive inside the hexagon.
- `float procOpUnion(float a, float b)`, `procOpSmoothUnion(float a, float b, float k)`, `procOpSmoothSubtraction(float a, float b, float k)`, `procOpSmoothIntersection(float a, float b, float k)` — SDF boolean operators.
- Top-surface helpers returning the primitive's top extent at a 2D point: `float procRoundBoxTop(vec2 xy, vec3 b, float r)`, `procSphereTop(vec2 xy, float r)`, `procEllipsoidTop(vec2 xy, vec3 r)`, `procDomeTop(vec2 xy, float radius, float height)`, `procBarrelTop(float x, float r)`, `procHexTop(vec2 xy, float radius, float height, float bevel)`.
- Cavity/AO helpers: `float procJointAO(float edge, float width, float depth)`, `procGapAO(float edge, float width, float depth)`, `procSdfOcclusion(float distance, float radius, float strength)`.

## Types (`ProceduralTextureFields.glsl`)

- `struct ProcTexSample { float height; vec3 albedo; float roughness; float ao; }` — coherent sample in `[0,1]` height, linear RGB albedo, `[0.02,1]` roughness and `[0,1]` SDF cavity occlusion (1 = open).
- `struct ProcGrid { vec2 local; float edge; float hash; float hash2; }` — layout-cell sample for brick/tile/plank patterns.
- `struct ProcFace { float jointMask; float bevelMask; float faceHeight; vec3 albedo; float roughness; float ao; }` — shared joint/bevel/face record.

## Functions (`ProceduralTextureFields.glsl`)

- `float procTexSeed(const ProceduralTextureParamsGpu p)` — seed from `header.w`; `vec3 procColorJitter(vec3 c, float jitter, float amount, float seed)`, `float procHueValue(float cellHash, float hueJitter)`, `float procFaceValue(float h)` — deterministic colour/value variation helpers.
- `float procTileValue(vec2 uv, float period, float seed)` — periodic value noise in `[0,1]`.
- `ProcGrid procGridCell(vec2 uv, float cellsY, float aspect, int offsetMode, float jitter, float seed)` / `ProcGrid procVoronoiCell(vec2 uv, float cells, float aspect, float jitter, float seed)` / `ProcGrid procHerringboneCell(vec2 uv, float cells, float aspect, float jitter, float seed)` / `ProcGrid procBasketCell(vec2 uv, float cells, float jitter, float seed)` — periodic masonry/tile/plank layout cells.
- `ProcVoronoi procTileVoronoiAniso(vec2 uv, float cellsX, float cellsY, float jitter, float seed, out float cellHash2)` — periodic anisotropic Voronoi (f1 distance, edge, cell hash).
- `ProcFace procEvaluateFace(ProcGrid g, float jointWidth, float bevel, float jointDepth, float erosion, float porosity, float crackAmount, float mossAmount, float edgeWear, float hueJitter, float colorVar, float secondaryMix, float jointTint, float accentAmt, vec3 primary, vec3 secondary, vec3 jointColor, vec3 accent, float grainScale, float worm, float detailScale, float seed, float roughBase)` — shared joint/bevel/chip/pore/moss face evaluator for masonry and tile.
- Family evaluators, each `ProcTexSample proc<Family>(const ProceduralTextureParamsGpu p, vec2 uv, vec2 wuv, float seed)` and switching on `header.z` subtype. Their relief, joints/gaps and AO are built from 3D SDF primitives/noise:
  - `procGround` — Soil, Dirt, Forest Floor, Leaf Litter, Wet Ground, Snow, Mossy Ground, Peat.
  - `procGrass` — Lush Grass, Dry Grass, Short Turf, Tall Grass, Forest Grass.
  - `procRock` — Stratified Rock, Granite, Basalt Columns, Layered Sandstone, Slate, Pitted Limestone, Canyon Strata, Mossy Rock, Wet Rock, Chipped Boulder.
  - `procSand` — Dune Ripples, Fine Sand, Coarse Beach, Wet Tidal Sand, Pebbled Sand.
  - `procMud` — Wet Smooth Mud, Dry Cracked Mud, Rocky Mud, Clay, Slurry.
  - `procGravel` — Rounded Pebbles, Angular Gravel, Wet Pebbles, Mixed Cobble, Fine Gravel.
  - `procMasonry` — Running Bond Brick, Herringbone Brick, Basket Weave Brick, Stacked Stone Block, Rubble Stone, Cobblestone, Flagstone, Concrete Block, Portuguese Wave Paving, Brick Pavers, Hex Concrete Pavers.
  - `procTile` — Square Tile, Terracotta Floor, Curved Roof Tile, Flat Roof Tile, Japanese Roof Tile, Wood Roof Shingle, Blue Azulejo, Patterned Azulejo, Hex Tile, Octagon Tile, Glazed Quarry Tile, Terracotta Wall Tile, Patchwork Tile.
  - `procWood` — Horizontal Planks, Vertical Planks, Parquet, Weathered Wood, Polished Wood, Rough Timber, Wood Shingles, Raw Wood Grain, Hex Wood Tiles.
  - `procBark` — Furrowed Bark, Ridged Bark, Smooth Bark, Peeling Bark, Pine Plate Bark, Cork Bark, Grey Weathered Bark.
  - `procMetal` — Brushed Metal, Patterned Metal, Riveted Plates, Metal Panels, Greeble Tech, Sci-Fi Armor, Sci-Fi Floor, Sci-Fi Wall, Diamond Plate, Rusted Steel, Plastic Mesh.
  - `procCoating` — Smooth Plaster, Rough Stucco, Cracked Plaster, Asphalt, Linoleum, Terrazzo Floor, Painted Concrete, Pavement Stone, Concrete.
  - `procOrganic` — Swirling Abstract, Cellular Abstract, Wavy Abstract, Flesh, Lava Crust, Sapphire Crystal, Crystal Metal, Marble Vein, Plaid Abstract, Concentric Rings.
- `ProcTexSample procEvaluateTexture(const ProceduralTextureParamsGpu p, vec2 uv)` — applies periodic domain warp (`shapeB.y`), dispatches on `header.y` family, then applies the shared macro/micro variation, micro-junction network, erosion, porosity, cracks, moss/accent, wetness, glaze, metallic and edge-wear controls to height, albedo, roughness and AO (clamped).

## Contracts

- All `uv` inputs are in `[0,1)^2`; every noise frequency is an integer, every
  noise/Voronoi lattice wraps by its integer period, and every 3D primitive or
  placement lattice uses an integer number of cells per tile, so results are
  periodic and seamless under REPEAT addressing.
- Family ids and subtype counts/names mirror `services/ProceduralTextureFamily.hpp`;
  the 113 catalogue entries and default profiles live in
  `services/ProceduralTextureCatalog.*` / `ProceduralTextureSettings.*`.
- Materials are baked 3D SDF fields: the family evaluator returns the visible
  top surface in `height`, the solid's cavity/joint response in `ao`, and the
  surface stage stores both (plus roughness) in `surfaceTex`; the normal stage
  derives normals from the stored height and multiplies this SDF AO with a
  height-cavity AO, so all five material arrays describe the same surface. See
  [`../../../docs/procedural_materials.md`](../../../docs/procedural_materials.md).
