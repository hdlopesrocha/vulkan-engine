# `math/`

Camera state, procedural noise and height fields, SDF painting
interfaces and small numeric utilities shared by the octree, tessellator and
renderers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `Camera.hpp` / `Camera.cpp` | Event-driven camera (`IEventHandler`): view/projection matrices, absolute pose, forward/up/right accessors, translate/rotate controls and `getFovYDegrees`. |
| `HeightFunction.hpp`, `HeightMap.hpp` / `HeightMap.cpp`, `HeightFieldColumn.hpp` | Pure `y = f(x, z)` interface, its finite bounding box plus SDF conversion, and the cached height+normal column sample used by the octree. |
| `RasterHeightFunction.hpp` / `RasterHeightFunction.cpp` | Image/tile-backed height field: mosaics GeoTIFF tiles (`/vsizip/` EU-DEM zips) through libgdal, or reads a single GeoTIFF / 16-bit PNG, maps values to world-metre elevation, samples bilinearly and reports the pixel footprint as the minimum usable tile size. |
| `PerlinSurface.*`, `GradientPerlinSurface.*`, `OpenWorldSurface.*` | Procedural terrain: single Perlin and gradient-weighted multi-octave Perlin height fields (with beach flattening), and `OpenWorldSurface`, a signed distance field generated with Inigo Quilez's fBM SDF construction (configurable random-radius lattice corner primitive — capped cylinders by default, or spheres/original IQ — smooth-clipped/unioned with a host plane) whose noise parameters mirror MainScene's HeightMap. |
| `BrushPainter.hpp` / `BrushPainter.cpp`, `TextureCoordPainter.hpp` / `TextureCoordPainter.cpp` | Interfaces that paint a node's material/HSV and its texture technique/UV scale without computing a surface vertex. |
| `BrushMode.hpp`, `TextureType.hpp` | Brush sentinels (`DISCARD_BRUSH_INDEX`, `LAND_BRUSH_INDEX`, `NORMAL_BRUSH_INDEX`) and the per-vertex texture-mapping enum shared with the shaders. |
| `WindFieldCpu.hpp` | Header-only CPU mirror of the shared GPU wind fBm (`pcgHash`, `hash33`, Perlin octaves, ambient wind) used to integrate cloud drift. |
| `FbmParams.hpp` | `WindFieldCpu::FbmParams` POD: frequency/lacunarity/gain/amplitude/vertical/seed/speed/octaves subset of `weather::WindSettings` consumed by the ambient wind. |
| `TileablePerlinNoiseSettings.hpp` | Generation settings for one seamless fBm slice (`resolution`, `baseFrequency`, `octaves`, `persistence`, `lacunarity`, `seed`). |
| `TileablePerlinNoise.hpp` / `.cpp` | Seamless, tileable 2D Perlin/fBm generator for the material-mix masks: every octave wraps its integer lattice at its own period, and the slice is normalized to the full 8-bit range. `generate()` makes one R8 slice; `generateSlices()` makes a decorrelated family (seed/frequency/octave variation). |
| `NoiseFieldCpu.hpp` / `.cpp` | CPU mirror of the precomputed noise array uploaded by `services/NoiseTextureLibrary`: same 256² / 8-slice / seed-1 configuration used by the app, same slice generator, wrapping bilinear sampling in `[0, 1]`. Used by `materials/MaterialMixEvaluator` and the vegetation distribution so CPU placement sees the same masks as the shader. |
| `Math.hpp` / `Math.cpp`, `Common.hpp` | Clamp/range helpers, Euler-to-quaternion, QEF linear solve, brightness/contrast, gzip stream helpers, and the canonical `CUBE_CORNERS` table. |
| `geometry/` | Bounding volumes, ray/cube intersection, `Transformation`, the 64-byte `Vertex`/hasher and the `Geometry` builder; see `math/geometry/README.md`. |

## Notes

- `BrushPainter` and `TextureCoordPainter` receive an `OctreeNode`, not a `Vertex`; the octree build never calls `SDF::getPosition`. Land and normal brushes store sentinels that `OctreeTriangles.comp` resolves from the solved surface position/normal.
- `TextureType` and the brush sentinel values must stay in sync with `shaders/includes/TextureMapping.glsl` and `shaders/includes/octree/LandBrush.glsl`.
- `WindFieldCpu` constants and hashes must match `shaders/includes/weather/WindField.glsl`; drift diverges visibly if either side changes alone.
- `TileablePerlinNoise` is the only generator for the mix-mask slices. `NoiseFieldCpu` and `services/NoiseTextureLibrary` both call it with the same base settings (`resolution`, `baseFrequency = 4`, `octaves = 4`, `persistence = 0.5`, `lacunarity = 2`, `seed = 1`) so the CPU and GPU masks agree; changing one side without the other breaks that mirror.
- `NoiseFieldCpu::sample` takes texel coordinates (not normalized UV), wraps at the slice resolution exactly like a `REPEAT` sampler and interpolates bilinearly; this matches `mixNoiseShaped()` in `shaders/includes/noise/MixNoise.glsl`.
- `OpenWorldSurface` is an infinite `SignedDistanceFunction` (with a `getHeightAt()` compatibility trace for heightmap callers): finite scenes clip it with `IntersectedDistanceFunction` (Open World uses a `BoxDistanceFunction` map boundary). Its default `Parameters` match MainSceneLoader's HeightMap noise: `amplitude = 2048`, `frequency = 1/(256*16)`, `offset = -64`, `octaves = 16`, `gain = 0.5`; `inflation = 0.1` and `smoothness = 0.3` are IQ's fBM SDF layer controls. The base lattice cell is `1/frequency` (4096 m), giving the default 2048 m radius and the article's 0.5-cell radii. `Parameters::baseShape` is constructor-configurable: `BaseShape::Sphere` selects the original IQ random-sphere field (which can contain detached overhangs/flyovers); `BaseShape::CappedCylinder` is the default Open World terrain — it preserves the same fBm top surface and original sphere radii, but fills every vertical column below that surface toward -Y (intersected with the map box in the scene), removing detached overhangs/flyovers while keeping the map unchanged. A map-bounded constructor bakes the bilinear top-surface column grid at tile spacing plus a conservative local slope bound (the returned distance is scaled so the octree/raymarcher cannot overstep the steep cliffs); unbounded construction traces columns on demand, and queries outside the baked grid fall back to the sphere field with the column sign extension. The default `OpenWorldLoader` uses it with the map box and 16 m tile size. Further shapes extend `BaseShape` and the field construction in `OpenWorldSurface.cpp`.
- `RasterHeightFunction` reads a GeoTIFF (Float32/Float64 metres or UInt16 normalized) with GDAL when the build detects it, and otherwise a 16-bit PNG (`0` = minimum, `65535` = maximum), over the supplied world box, with image row 0 on the box's north (minimum-Z) edge. The tile-mosaic constructor opens a list of `/vsizip/` EU-DEM sources one by one, builds a VRT and warps it to the requested SRS and pixel size in memory; the Lisbon scene uses that path. `minimumCellSize()` is the raster's coarsest pixel footprint, which the scene uses as its `tileSize`.
