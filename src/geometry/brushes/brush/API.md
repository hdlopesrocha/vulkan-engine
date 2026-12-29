# `src/geometry/brushes/brush/` API

Material painters passed to `Octree::apply`: each one chooses the material index and HSV tint stored on every painted octree node.

## Classes

All painters inherit `BrushPainter` from `src/core/math/BrushPainter.hpp`; see [src/core/math/API.md](../../math/API.md).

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
- `LandBrush() = default` — construction (original GPU-classifier behaviour).
- `explicit LandBrush(int textureMixerBrush, glm::vec3 hsv = {0, 0.5, 0.5})` — optional shared explicit mixer brush index.
- `int paint(const OctreeNode& o) const override` — returns the mixer brush when set, otherwise `LAND_BRUSH_INDEX`.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns the mixer tint or the neutral land-brush tint.

### `TextureMixerBrush` (`TextureMixerBrush.hpp`)

- `TextureMixerBrush(MaterialMixLibrary& library, uint32_t mixerId, int fallbackBrush, glm::vec3 hsv = {0, 0.5, 0.5}, float blendFactor = 0.5f)`.
- `int paint(const OctreeNode&) const override` / `int paint(const OctreeNode&, const glm::vec3&) const override` — resolve the mixer brush; if the node already carries a texture mix, blend weights (incoming fraction `blendFactor`) and reuse the deduplicated shared mixer.
- `glm::vec3 paintHSV(const OctreeNode&) const override`.

### `OsmBrush` (`OsmBrush.hpp`)

Base class for the scene terrain brushes. `Octree::apply` calls the
position-aware overload with the node cube centre, so the brush can consult a
georeferenced OSM mask at stamp time.
- `OsmBrush(const ForestMask& mask, int forestMaterial)` — mask and the single material painted inside it.
- `OsmBrush(const ForestMask& mask, std::span<const int> forestMaterials)` — mask and the Material Group members painted inside it; the pick is an FNV-1a hash of the node centre modulo the list size, so neighbouring cells alternate between the group's packs and the woodland reads as the blended group. Pass a list whose members share one group (mixer, vegetation rules, tree-density band).
- `int paint(const OctreeNode& o) const override` — returns `LAND_BRUSH_INDEX` (no position, so no mask lookup).
- `int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override` — returns the painted material (the list's single entry, or the hashed member) when the node centre is inside the mask, otherwise `LAND_BRUSH_INDEX`.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — neutral land tint.

### `MadeiraBrush` (`MadeiraBrush.hpp`)
- `explicit MadeiraBrush(const ForestMask& mask)` — paints mapped woodland with the Forest Floor Material Group (`kSceneLayerForestFloor004`, `kSceneLayerGroundForest002`, `kSceneLayerGroundForest003` picked per node), falling back to LandBrush elsewhere.

### `LisbonBrush` (`LisbonBrush.hpp`)
- `explicit LisbonBrush(const ForestMask& mask)` — paints mapped woodland with the Forest Floor Material Group (`kSceneLayerGroundForest003`, `kSceneLayerGroundForest002`, `kSceneLayerForestFloor004` picked per node), falling back to LandBrush elsewhere.

### `RiverPaintBrush` (`RiverPaintBrush.hpp`)

Opaque-terrain river paint brush for Lisbon/Madeira; keeps the underlying terrain material and writes the reserved river HSV marker for `shaders/includes/octree/RiverSurface.glsl`.
- `static constexpr float kMarkerHueSpan = 720.0f`, `kMarkerHue = -720.0f`, `kMarkerSaturation = 4.0f`, `kMarkerValue = 4.0f`, `kValidHsvMax = 1.0f`.
- `explicit RiverPaintBrush(const BrushPainter& baseBrush)` — stores a reference to the scene terrain brush (`LisbonBrush`/`MadeiraBrush`/`LandBrush`); the caller keeps it alive for the synchronous `Octree::apply`.
- `int paint(const OctreeNode& o) const override` — delegates to `baseBrush.paint(o)`.
- `int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override` — delegates to `baseBrush.paint(o, nodeCenter)`, preserving the woodland/LandBrush classification.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns `markerHsv()`.
- `static glm::vec3 markerHsv()` — `(-720, 4, 4)` (negative hue outside authored [0, 360] and S/V outside [0, 1]).
- `static bool isMarkerHsv(const glm::vec3& hsv)` — true when `hue < 0` or `hue > 360` or `S/V > 1`, so every positive linear blend with neutral `(0, 0.5, 0.5)` is detected.
- `static float markerMask(const glm::vec3& hsv)` — smooth 0..1 mask (max of the linear negative-hue and S/V ramps): neutral/valid HSV is 0, full marker is 1, an interpolated blend weight `t` maps to `t`.

### `SvgBrush` (`SvgBrush.hpp`)

Per-vertex painter for SVG-extruded chunks: uses the brush's material index and a fallback HSV tint.
- `SvgBrush(int materialIndex, glm::vec3 fallbackHsv = glm::vec3(0.0f, 0.5f, 0.5f))` — material index and fallback tint.
- `int paint(const OctreeNode& o) const override` — returns the configured material index for every vertex.
- `glm::vec3 paintHSV(const OctreeNode& o) const override` — returns the fallback tint (the octree build no longer knows the surface position, so per-contour SVG fill tints are not reproduced).

## Contracts

- Sentinels are defined in `src/core/math/BrushMode.hpp` (see [src/core/math/API.md](../../math/API.md)): `DISCARD_BRUSH_INDEX` (-1), `NORMAL_BRUSH_INDEX` (254) and `LAND_BRUSH_INDEX` (255). They are resolved in `OctreeTriangles.comp` / `LandBrush.glsl`, not on the CPU.
- Painters never compute an exact surface position; `paint(o, nodeCenter)` receives the node cube centre for georeferenced lookups, so they can run from the threaded octree build.
- Engine HSV uses `(0, 0.5, 0.5)` as neutral; the solid shader doubles saturation and value.
- `paintHSV` has a neutral default in the `BrushPainter` base class; override it only when the material carries a tint.
- See [../textureCoordinates/API.md](../textureCoordinates/API.md) for the mapping painter counterpart.

### `ContourRainbowBrushPainter` (`ContourRainbowBrushPainter.hpp`)

Inherits `BrushPainter`; reads a `ContourRainbowConfig` and calls the shared `ContourRainbow` mapping.
- `ContourRainbowBrushPainter(int brush, ContourRainbowConfig config)`
- `int paint(const OctreeNode& o) const override` / `int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override`
- `glm::vec3 paintHSV(const OctreeNode& o) const override` / `glm::vec3 paintHSV(const OctreeNode& o, const glm::vec3& nodeCenter) const override` — position-aware tint used by `Octree::shape`.
- `const ContourRainbowConfig& config() const`
