# `src/core/math/` API

Camera state, procedural noise and height fields, brush painting interfaces, wind sampling and the small numeric helpers shared by the octree, tessellator and renderers.

## Classes

### `Camera` (`Camera.hpp`)
Event-driven view camera; inherits `IEventHandler`.
- `Camera(const glm::vec3 &pos, const glm::quat &orient)` — starts with an identity projection.
- `glm::mat4 getViewMatrix() const` — look-at matrix built directly from the stored orientation basis (not `glm::lookAt(position, position + forward, up)`), so the rotation stays exact at planet-fixed coordinates where `position + forward` quantizes to the world-position float ULP; only the translation dot products round.
- `glm::mat4 getViewProjectionMatrix() const` — `projection * getViewMatrix()`.
- `void setProjection(const glm::mat4 &proj)` — stores the projection matrix.
- `void setPose(const glm::vec3 &pos, const glm::quat &orient)` — absolute pose; normalizes the orientation and bypasses input events.
- `glm::vec3 getPosition() const`
- `glm::vec3 getForward() const`, `glm::vec3 getUp() const`, `glm::vec3 getRight() const` — normalized basis vectors derived from the orientation.
- `float getFovYDegrees() const` — vertical field of view of the stored projection; `60` when no perspective projection is set.
- `glm::quat getOrientation() const`
- `void translate(const glm::vec3 &d)` — immediate position offset.
- `void rotateEuler(float yawDeg, float pitchDeg, float rollDeg)` — immediate yaw/pitch/roll applied in that order.
- `void onEvent(const EventPtr &event) override` — handles `TranslateCameraEvent` and `RotateCameraEvent`.
- Public fields: `float speed = 512.0f`, `float angularSpeedRad = glm::radians(45.0f)`.

### `Math` (`Math.hpp`)
Static numeric and stream helpers.
- `static bool isBetween(float x, float min, float max)` — inclusive range test.
- `static int clamp(int val, int min, int max)`, `static float clamp(float val, float min, float max)`
- `static glm::quat eulerToQuat(float yaw, float pitch, float roll)` — degrees; returns `qYaw * qPitch * qRoll`.
- `static float squaredDistPointAABB(glm::vec3 p, glm::vec3 min, glm::vec3 max)` — squared distance from a point to an AABB.
- `static float check(float p, float min, float max)` — squared per-axis out-of-range contribution used by `squaredDistPointAABB`.
- `static float brightnessAndContrast(float color, float brightness, float contrast)` — additive brightness then multiplicative contrast, both clamped to `[-1, 1]`.

### `HeightFunction` (`HeightFunction.hpp`)
Pure `y = f(x, z)` height interface.
- `virtual ~HeightFunction()`
- `virtual float getHeightAt(float x, float z) const = 0`
- `glm::vec3 getNormal(float x, float z, float delta) const` — finite-difference normal from three height samples.

### `HeightMap` (`HeightMap.hpp`)
Finite `BoundingBox` plus a referenced `HeightFunction`; inherits `BoundingBox`.
- Inherited constructors via `using BoundingBox::BoundingBox`.
- `HeightMap(const HeightFunction &func_, BoundingBox box, float step_)`
- A spherical map domain is passed as `BoundingBox(sphere)`: the height field only needs the sampling box, while the sphere stays the caller's terrain clip volume.
- `HeightFieldColumn sampleColumn(float x, float z) const` — expensive height plus central-difference unit normal.
- `float distance(const glm::vec3 p, const HeightFieldColumn &column) const` — cheap signed distance using a column sample.
- `float distance(const glm::vec3 p) const` — samples the column first.

### `RasterHeightFunction` (`RasterHeightFunction.hpp`)
Image-backed `HeightFunction`; inherits `HeightFunction`.
- `RasterHeightFunction(const std::string &imagePath, const BoundingBox &worldBounds, float minElevation, float maxElevation)` — loads a GeoTIFF through GDAL when `HAVE_GDAL` is set (Float32/Float64 metres or UInt16 normalized), else decodes a 16-bit single-channel PNG with `stb_image` (tries `path`, `bin/<path>`, `../<path>`), and maps the raster onto `minElevation..maxElevation` metres over `worldBounds`; a failure is reported through `isLoaded()`/`error()` instead of throwing.
- `RasterHeightFunction(const std::vector<std::string> &sourcePaths, const BoundingBox &worldBounds, glm::dvec2 geoOrigin, const std::string &targetSrs, float targetPixelSize, float minElevation, float maxElevation)` — runtime GDAL mosaic: opens every source one by one (including `/vsizip/` EU-DEM zips), builds a VRT, warps to `targetSrs` at `targetPixelSize`, treats sea/nodata as −200 m and samples the resulting in-memory grid; `geoOrigin` is the target-SRS coordinate of world (0, 0).
- `float getHeightAt(float x, float z) const override` — bilinear sample in world metres; row 0 is the box's minimum-Z (north) edge and the border clamps.
- `bool isLoaded() const`, `const std::string &error() const` — decode status and diagnostic.
- `glm::vec2 pixelSize() const` — metres-per-pixel on each axis.
- `float minimumCellSize() const` — max pixel footprint in metres; the smallest octree tile that does not undersample the image.
- `const BoundingBox &bounds() const` — world-metre mapping passed to the constructor.

### `PerlinSurface` (`PerlinSurface.hpp`)
Single-octave Perlin height field; inherits `HeightFunction`.
- Public fields: `float amplitude`, `float frequency`, `float offset`.
- `PerlinSurface(float amplitude_, float frequency_, float offset_)`
- `float getHeightAt(float x, float z) const override`

### `GradientPerlinSurface` (`GradientPerlinSurface.hpp`)
Gradient-weighted multi-octave Perlin field with beach flattening; inherits `PerlinSurface`.
- `GradientPerlinSurface(float amplitude_, float frequency_, float offset_)`
- `float getHeightAt(float x, float z) const override`

### Open World terrain surfaces

The Classic fBM `OpenWorldSurface` and the independent Fibonacci Curves terrain moved to [`../world/terrain/`](../world/terrain/API.md). See that module's API for `OpenWorldSurface`, `FibonacciTerrainSurface`, `FibonacciCurveNetwork`, `TerrainColumnGrid` and `OpenWorldTerrainAlgorithm`.

### `BrushPainter` (`BrushPainter.hpp`)
Paints a node's material assignment from the node itself.
- `virtual int paint(const OctreeNode &o) const = 0` — brush index written to the node.
- `virtual int paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const` — position-aware overload; `Octree::shape` passes the node cube centre so a scene brush can consult georeferenced data (an OSM mask). The default forwards to `paint(o)`.
- `virtual glm::vec3 paintHSV(const OctreeNode &o) const` — HSV tint; default `(0, 0.5, 0.5)`.

### `TextureCoordPainter` (`TextureCoordPainter.hpp`)
Paints a node's texture-coordinate technique and UV state; every `Octree::apply` takes both painters.
- `virtual ~TextureCoordPainter()`
- `virtual TextureType textureType() const = 0` — value written to `Vertex::textureType`.
- `virtual glm::vec2 paintUV(const OctreeNode &o) const` — value written to the node's `data` / vertex `texCoord`; default `(0, 0)`.

### `TileablePerlinNoiseSettings` (`TileablePerlinNoiseSettings.hpp`)

```cpp
struct TileablePerlinNoiseSettings {
    uint32_t resolution = 256;   // power of two strongly recommended; >= 2
    uint32_t baseFrequency = 4;  // lattice cells across the tile, first octave
    uint32_t octaves = 4;        // clamped to [1, 8] by generate()
    float persistence = 0.5f;    // clamped to [0, 1]
    float lacunarity = 2.0f;     // clamped to >= 1
    uint32_t seed = 1;
};
```

### `TileablePerlinNoise` (`TileablePerlinNoise.hpp`)
Static generator for seamless periodic fBm slices used as material-mix masks. Every octave wraps its integer lattice at its own period, so the tile repeats without a seam at any frequency multiple.
- `static std::vector<uint8_t> generate(const TileablePerlinNoiseSettings& settings)` — one R8 slice, values `0..255`, normalized to the full range (`lo` maps to 0, `hi` to 255); deterministic per seed.
- `static TileablePerlinNoiseSettings sliceSettings(const TileablePerlinNoiseSettings& settings, uint32_t index)` — exact settings of slice `index`: `seed = hashU32(settings.seed + index * 0x27d4eb2d + 1)`, `baseFrequency = settings.baseFrequency * (1 + index % 3)` and `octaves = clamp(settings.octaves + (index % 2), 1, 8)`.
- `static std::vector<std::vector<uint8_t>> generateSlices(const TileablePerlinNoiseSettings& settings, uint32_t sliceCount)` — `sliceCount` decorrelated slices, each generated with `sliceSettings(settings, i)`.

### `NoiseFieldCpu` (`NoiseFieldCpu.hpp`)
CPU mirror of the precomputed seamless noise array (`src/render/gpu/resources/NoiseTextureLibrary`). Wraps bilinearly like the GPU sampler, so CPU distributions and unit tests evaluate the same masks as the terrain shader.
- Constants: `static constexpr uint32_t kDefaultResolution = 256`, `kDefaultSliceCount = 8`.
- `NoiseFieldCpu() = default` — invalid until constructed with sizes.
- `NoiseFieldCpu(uint32_t resolution, uint32_t sliceCount, uint32_t seed = 1u)` — clamps `resolution` to `>= 2`, `sliceCount` to `>= 1`, and generates the slices with the same base settings as `NoiseTextureLibrary::init`.
- `bool valid() const` — true once slices exist.
- `uint32_t resolution() const`, `uint32_t sliceCount() const`.
- `float sample(uint32_t layer, float u, float v) const` — bilinear, wrapping sample of one R8 slice normalized to `[0, 1]`; `u`/`v` are texel coordinates, not normalized UV. Returns `0.5` for an invalid field or slice.

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `HeightFieldColumn` | `HeightFieldColumn.hpp` | `float height; glm::vec3 normal;` | Per-column heightfield sample reused by all 3D queries at that column. |
| `WindFieldCpu::FbmParams` | `FbmParams.hpp` | `frequency=0.002`, `lacunarity=2`, `gain=0.5`, `amplitude=16`, `vertical=1`, `seed=0`, `speed=0.75`, `octaves=3` | Mirrors the subset of `weather::WindSettings` (re-exported as `VegetationRenderer::WindSettings`) read by the ambient wind; passed to the `WindFieldCpu.hpp` samplers. |
| `TileablePerlinNoiseSettings` | `TileablePerlinNoiseSettings.hpp` | `resolution=256`, `baseFrequency=4`, `octaves=4`, `persistence=0.5f`, `lacunarity=2.0f`, `seed=1` | One seamless fBm slice's generation settings; `generateSlices()` varies seed/frequency/octaves per slice. |
| `TextureType` | `TextureType.hpp` | `Triplanar=0`, `ProjectionX=1`, `ProjectionY=2`, `ProjectionZ=3`, `Angular=4`, `Custom=5` | Per-vertex mapping technique; values mirror `shaders/includes/TextureMapping.glsl`. |
| Brush sentinels | `BrushMode.hpp` | `DISCARD_BRUSH_INDEX=-1`, `LAND_BRUSH_INDEX=255`, `NORMAL_BRUSH_INDEX=254` | Resolved by `OctreeTriangles.comp`; must stay in sync with `shaders/includes/octree/LandBrush.glsl`. |
| `CUBE_CORNERS` | `Common.hpp` | Eight `glm::ivec3` corner offsets `(0,0,0)` … `(1,1,1)` | Canonical child/corner order shared with `BoundingCube` and the lattice. |

## Free functions

- `std::stringstream gzipDecompressFromIfstream(std::ifstream& inputFile)` — gunzips a stream; throws `std::runtime_error` on I/O or inflate failure.
- `void gzipCompressToOfstream(std::istream& inputStream, std::ofstream& outputFile)` — gzips a stream; throws `std::runtime_error` on I/O or deflate failure.
- `uint32_t WindFieldCpu::pcgHash(uint32_t v)` — PCG hash matching `Perlin.glsl`.
- `float WindFieldCpu::uintToUnitFloat(uint32_t x)` — uniform `[0, 1)` float from hash bits.
- `uint32_t WindFieldCpu::floatBits(float f)` — bit-cast without UB.
- `glm::vec3 WindFieldCpu::hash33(const glm::vec3& p)` — three decorrelated `[-1, 1]` gradient components.
- `float WindFieldCpu::perlinNoise3D(const glm::vec3& p)` — quintic-faded gradient noise.
- `glm::vec3 WindFieldCpu::windFbm3(const glm::vec3& p, float time, const FbmParams& q)` — vector fBm with per-component decorrelated offsets.
- `glm::vec3 WindFieldCpu::windAmbient(const glm::vec3& p, float time, const FbmParams& q)` — ambient wind velocity in m/s, with the vertical component weighted.

## Contracts

- `Camera` controls view state only; rendering consumers read its matrices each frame. The sun light lives in [`../weather/API.md`](../weather/API.md).
- `HeightMap` references the `HeightFunction`; the function must outlive the map. `HeightMapDistanceFunction` uses `sampleColumn`/`distance` so the octree can cache one column per `(x, z)`.
- `BrushPainter` and `TextureCoordPainter` receive `OctreeNode`, not `Vertex`; they must not compute an exact surface position. `BrushPainter::paint(o, nodeCenter)` may use the node cube centre for georeferenced lookups. `TextureCoordPainter.hpp` also includes the concrete painters in `../painters/textureCoordinates/`.
- `TextureType` values and the brush sentinels are wire/ABI constants shared with GLSL; change both sides together.
- `WindFieldCpu` must reproduce the shared GPU wind field exactly (`shaders/includes/noise/Perlin.glsl`, `shaders/includes/weather/WindField.glsl`).
- `TileablePerlinNoise` output is deterministic for a `Settings` value and normalized per slice. `NoiseFieldCpu` and `src/render/gpu/resources/NoiseTextureLibrary` call the same generator with the same base settings, so they produce the same slice bytes; `NoiseFieldCpu::sample` mirrors the `REPEAT` sampler's wrapping bilinear fetch (GPU filtering may differ in the last bit). `src/geometry/materials/MaterialMixEvaluator` and `src/world/vegetation/VegetationDistribution` rely on that mirror to match `shaders/includes/noise/MixNoise.glsl`.
- `NoiseFieldCpu` takes texel coordinates, not normalized UV: feed `worldProjection * noiseScale * resolution` (see `MaterialMixEvaluator::shapedNoise`).
- Geometry types and transforms are documented in [geometry/API.md](geometry/API.md); the consumer contracts are in [../sdf/core/API.md](../sdf/core/API.md) and [../space/API.md](../space/API.md).

### `Perlin2D` (`Perlin2D.hpp`)

- `static float sample(const glm::vec2& p)` — 2D Perlin noise sample, exact CPU twin of `shaders/includes/noise/Perlin2D.glsl`.

### `MatrixGlyphs` (`MatrixGlyphs.hpp`)

- `static uint32_t glyphCount()`, `glyphName(uint32_t)`, `glyphCategory(uint32_t)`, `glyphRow(uint32_t, uint32_t)`, `pixel(uint32_t, uint32_t col, uint32_t row)`.
- `static uint32_t hashU32(uint32_t)`, `selectCharacter(uint32_t seed, uint32_t streamId, uint32_t charIndex, uint32_t timeIndex)`.

### `MatrixSphereMath` (`MatrixSphereMath.hpp`)

- `static float sdf(const glm::vec3& p, const glm::vec3& center, float radius)`
- `static bool intersect(origin, dir, center, radius, float& tNear, float& tFar)`
- `static float wrap(float value, float halfExtent)`, `fresnel(float f0, float cosTheta)`
- `static bool projectToScreen(viewProjection, world, glm::vec2& outUv, float* outDepth = nullptr)`
- `static bool projectSphereSource(viewProjection, center, radius, glm::vec2& outUv, float& outScreenRadius, float& outDepth)`
- `static glm::vec2 lensFlareGhostPosition(const glm::vec2& sourceUv, int index, int count)`
- `static float lensFlareEnergy(float sourceMask, float threshold)`
- `static float sphereImageHeightFraction(float radius, float distance, float fovDegrees)`

## `BrushPainter` (`BrushPainter.hpp`)
- `virtual int paint(const OctreeNode& o) const`
- `virtual int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const` — position-aware material index override (forwards to `paint(o)` by default).
- `virtual glm::vec3 paintHSV(const OctreeNode& o) const`
- `virtual glm::vec3 paintHSV(const OctreeNode& o, const glm::vec3& nodeCenter) const` — position-aware HSV tint override (forwards to `paintHSV(o)` by default); `Octree::shape` passes the node cube centre.
