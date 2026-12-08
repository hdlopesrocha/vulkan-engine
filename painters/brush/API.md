# `painters/brush/` API

Material painters passed to `Octree::apply`: each one chooses the material index and HSV tint stored on every painted octree node.

## Classes

All painters inherit `BrushPainter` from `math/BrushPainter.hpp`; see [math/API.md](../../math/API.md).

### `SimpleBrush` (`SimpleBrush.hpp`)

Returns a fixed material index and HSV tint for every painted node.
- `SimpleBrush(int brush_, glm::vec3 hsv_ = glm::vec3(0.0f, 0.5f, 0.5f))` — fixed material index and tint.
- `int paint(const OctreeNode& o) const override` — returns the fixed material index.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns the fixed HSV tint.

### `NormalBrush` (`NormalBrush.hpp`)

Returns `NORMAL_BRUSH_INDEX`; the GPU keeps only nodes whose solved normal faces the painter's +Y and resolves them to the configured material.
- `NormalBrush(int brush_, glm::vec3 hsv_)` — configured material index and tint.
- `int paint(const OctreeNode& o) const override` — returns the normal-brush sentinel.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns the configured tint.

### `LandBrush` (`LandBrush.hpp`)

Terrain material classifier sentinel; the GPU classifies height, slope and Perlin biome per vertex in `shaders/includes/octree/LandBrush.glsl`.
- `LandBrush() = default` — construction.
- `int paint(const OctreeNode& o) const override` — returns `LAND_BRUSH_INDEX`.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns the land-brush tint.

### `OsmBrush` (`OsmBrush.hpp`)

Base class for the scene terrain brushes. `Octree::apply` calls the
position-aware overload with the node cube centre, so the brush can consult a
georeferenced OSM mask at stamp time.
- `OsmBrush(const ForestMask& mask, int forestMaterial, const WaterMask* waterMask = nullptr, int waterMaterial = -1)` — woodland mask/material plus the optional inland-water override.
- `int paint(const OctreeNode& o) const override` — returns `LAND_BRUSH_INDEX` (no position, so no mask lookup).
- `int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override` — returns `waterMaterial` when the centre is inside `waterMask`, else `forestMaterial` when inside the woodland mask, otherwise `LAND_BRUSH_INDEX`.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — neutral land tint.

### `MadeiraBrush` (`MadeiraBrush.hpp`)
- `explicit MadeiraBrush(const ForestMask& mask, const WaterMask* waterMask = nullptr)` — paints mapped inland water as `kSceneLayerSapphire001` (`Sapphire_001`), mapped woodland as `kSceneLayerForestFloor004` (`Forest_Floor_004`), falling back to LandBrush elsewhere.

### `LisbonBrush` (`LisbonBrush.hpp`)
- `explicit LisbonBrush(const ForestMask& mask, const WaterMask* waterMask = nullptr)` — paints mapped inland water as `kSceneLayerSapphire001` (`Sapphire_001`), mapped woodland as `kSceneLayerGroundForest003` (`Ground_Forest_003`), falling back to LandBrush elsewhere.

### `SvgBrush` (`SvgBrush.hpp`)

Per-vertex painter for SVG-extruded chunks: uses the brush's material index and a fallback HSV tint.
- `SvgBrush(int materialIndex, glm::vec3 fallbackHsv = glm::vec3(0.0f, 0.5f, 0.5f))` — material index and fallback tint.
- `int paint(const OctreeNode& o) const override` — returns the configured material index for every vertex.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns the fallback tint (the octree build no longer knows the surface position, so per-contour SVG fill tints are not reproduced).

## Contracts

- Sentinels are defined in `math/BrushMode.hpp` (see [math/API.md](../../math/API.md)): `DISCARD_BRUSH_INDEX` (-1), `NORMAL_BRUSH_INDEX` (254) and `LAND_BRUSH_INDEX` (255). They are resolved in `OctreeTriangles.comp` / `LandBrush.glsl`, not on the CPU.
- Painters never compute an exact surface position; `paint(o, nodeCenter)` receives the node cube centre for georeferenced lookups, so they can run from the threaded octree build.
- Engine HSV uses `(0, 0.5, 0.5)` as neutral; the solid shader doubles saturation and value.
- `paintHSV` has a neutral default in the `BrushPainter` base class; override it only when the material carries a tint.
- See [../textureCoordinates/API.md](../textureCoordinates/API.md) for the mapping painter counterpart.
