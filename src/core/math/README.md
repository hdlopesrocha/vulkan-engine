# `src/core/math/`

Camera state, procedural noise and height fields, SDF painting
interfaces and small numeric utilities shared by the octree, tessellator and
renderers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `Camera.hpp` / `Camera.cpp` | Event-driven camera (`IEventHandler`): view/projection matrices (direct orientation-basis view matrix that stays exact at planetary coordinates), absolute pose, forward/up/right accessors, translate/rotate controls and `getFovYDegrees`. |
| `HeightFunction.hpp`, `HeightMap.hpp` / `HeightMap.cpp`, `HeightFieldColumn.hpp` | Pure `y = f(x, z)` interface, its finite bounding box plus SDF conversion, and the cached height+normal column sample used by the octree. |
| `RasterHeightFunction.hpp` / `RasterHeightFunction.cpp` | Image/tile-backed height field: mosaics GeoTIFF tiles (`/vsizip/` EU-DEM zips) through libgdal, or reads a single GeoTIFF / 16-bit PNG, maps values to world-metre elevation, samples bilinearly and reports the pixel footprint as the minimum usable tile size. |
| `PerlinSurface.*`, `GradientPerlinSurface.*` | Procedural terrain height fields: single Perlin and gradient-weighted multi-octave Perlin (with beach flattening). Open World SDF surfaces (`OpenWorldSurface`, Fibonacci terrain and the shared column grid) live in [`../world/terrain/`](../world/terrain/README.md). |
| `BrushPainter.hpp` / `BrushPainter.cpp`, `TextureCoordPainter.hpp` / `TextureCoordPainter.cpp` | Interfaces that paint a node's material/HSV and its texture technique/UV scale without computing a surface vertex. |
| `BrushMode.hpp`, `TextureType.hpp` | Brush sentinels (`DISCARD_BRUSH_INDEX`, `LAND_BRUSH_INDEX`, `NORMAL_BRUSH_INDEX`) and the per-vertex texture-mapping enum shared with the shaders. |
| `WindFieldCpu.hpp` | Header-only CPU mirror of the shared GPU wind fBm (`pcgHash`, `hash33`, Perlin octaves, ambient wind) used to integrate cloud drift. |
| `FbmParams.hpp` | `WindFieldCpu::FbmParams` POD: frequency/lacunarity/gain/amplitude/vertical/seed/speed/octaves subset of `weather::WindSettings` consumed by the ambient wind. |
| `TileablePerlinNoiseSettings.hpp` | Generation settings for one seamless fBm slice (`resolution`, `baseFrequency`, `octaves`, `persistence`, `lacunarity`, `seed`). |
| `TileablePerlinNoise.hpp` / `.cpp` | Seamless, tileable 2D Perlin/fBm generator for the material-mix masks: every octave wraps its integer lattice at its own period, and the slice is normalized to the full 8-bit range. `generate()` makes one R8 slice; `generateSlices()` makes a decorrelated family (seed/frequency/octave variation). |
| `NoiseFieldCpu.hpp` / `.cpp` | CPU mirror of the precomputed noise array uploaded by `src/render/gpu/resources/NoiseTextureLibrary`: same 256² / 8-slice / seed-1 configuration used by the app, same slice generator, wrapping bilinear sampling in `[0, 1]`. Used by `src/geometry/materials/MaterialMixEvaluator` and the vegetation distribution so CPU placement sees the same masks as the shader. |
| `MatrixGlyphs.hpp/.cpp` | Deterministic 90-glyph 8×8 bitmap alphabet (Katakana/Latin/digits/math/programming symbols), pixel lookup, avalanche hash and character-selection helper mirrored by `shaders/includes/matrix/MatrixGlyphs.glsl`. |
| `MatrixSphereMath.hpp/.cpp` | CPU twin of the analytic Matrix sphere SDF/ray intersection, vertical wrap, Fresnel, screen/sphere projection, lens-flare ghost layout and source-mask threshold energy. |
| `Math.hpp` / `Math.cpp`, `Common.hpp` | Clamp/range helpers, Euler-to-quaternion, QEF linear solve, brightness/contrast, gzip stream helpers, and the canonical `CUBE_CORNERS` table. |
| `geometry/` | Bounding volumes, ray/cube intersection, `Transformation`, the 64-byte `Vertex`/hasher and the `Geometry` builder; see `src/core/math/geometry/README.md`. |

## Notes

- `BrushPainter` and `TextureCoordPainter` receive an `OctreeNode`, not a `Vertex`; the octree build never calls `SDF::getPosition`. Land and normal brushes store sentinels that `OctreeTriangles.comp` resolves from the solved surface position/normal.
- `TextureType` and the brush sentinel values must stay in sync with `shaders/includes/TextureMapping.glsl` and `shaders/includes/octree/LandBrush.glsl`.
- `WindFieldCpu` constants and hashes must match `shaders/includes/weather/WindField.glsl`; drift diverges visibly if either side changes alone.
- `TileablePerlinNoise` is the only generator for the mix-mask slices. `NoiseFieldCpu` and `src/render/gpu/resources/NoiseTextureLibrary` both call it with the same base settings (`resolution`, `baseFrequency = 4`, `octaves = 4`, `persistence = 0.5`, `lacunarity = 2`, `seed = 1`) so the CPU and GPU masks agree; changing one side without the other breaks that mirror.
- `NoiseFieldCpu::sample` takes texel coordinates (not normalized UV), wraps at the slice resolution exactly like a `REPEAT` sampler and interpolates bilinearly; this matches `mixNoiseShaped()` in `shaders/includes/noise/MixNoise.glsl`.
- Open World terrain SDF surfaces (the preserved Classic fBM `OpenWorldSurface`, the independent `FibonacciTerrainSurface` and the shared `TerrainColumnGrid`) moved to [`src/world/terrain/`](../world/terrain/README.md); see that folder's README/API for the current contract.
- `RasterHeightFunction` reads a GeoTIFF (Float32/Float64 metres or UInt16 normalized) with GDAL when the build detects it, and otherwise a 16-bit PNG (`0` = minimum, `65535` = maximum), over the supplied world box, with image row 0 on the box's north (minimum-Z) edge. The tile-mosaic constructor opens a list of `/vsizip/` EU-DEM sources one by one, builds a VRT and warps it to the requested SRS and pixel size in memory; the Lisbon scene uses that path. `minimumCellSize()` is the raster's coarsest pixel footprint, which the scene uses as its `tileSize`.

| `Perlin2D.hpp/.cpp` | Shared 2D Perlin noise sampler (`Perlin2D::sample`), used by terrain brush classification and vegetation placement. |
