# `math/`

Camera and lighting state, procedural height fields, SDF painting interfaces and
small numeric utilities shared by the octree, tessellator and renderers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `Camera.hpp` / `Camera.cpp` | Event-driven camera (`IEventHandler`): view/projection matrices, absolute pose, forward/up/right accessors, translate/rotate controls and `getFovYDegrees`. |
| `Light.hpp` / `Light.cpp` | Directional light with color/intensity and spherical azimuth/elevation setters. Forces GLM's Vulkan `[0,1]` depth range. |
| `HeightFunction.hpp`, `HeightMap.hpp` / `HeightMap.cpp`, `HeightFieldColumn.hpp` | Pure `y = f(x, z)` interface, its finite bounding box plus SDF conversion, and the cached height+normal column sample used by the octree. |
| `PerlinSurface.*`, `GradientPerlinSurface.*`, `OpenWorldSurface.*` | Procedural height fields: single Perlin, gradient-weighted multi-octave Perlin with a beach flattening, and the open-world fBm/domain-warp/ridged-mountain composition. |
| `BrushPainter.hpp` / `BrushPainter.cpp`, `TextureCoordPainter.hpp` / `TextureCoordPainter.cpp` | Interfaces that paint a node's material/HSV and its texture technique/UV scale without computing a surface vertex. |
| `BrushMode.hpp`, `TextureType.hpp` | Brush sentinels (`DISCARD_BRUSH_INDEX`, `LAND_BRUSH_INDEX`, `NORMAL_BRUSH_INDEX`) and the per-vertex texture-mapping enum shared with the shaders. |
| `WindFieldCpu.hpp` | Header-only CPU mirror of the shared GPU wind fBm (`pcgHash`, `hash33`, Perlin octaves, ambient wind) used to integrate cloud drift. |
| `Math.hpp` / `Math.cpp`, `Common.hpp` | Clamp/range helpers, Euler-to-quaternion, QEF linear solve, brightness/contrast, gzip stream helpers, and the canonical `CUBE_CORNERS` table. |
| `geometry/` | Bounding volumes, ray/cube intersection, `Transformation`, the 64-byte `Vertex`/hasher and the `Geometry` builder; see `math/geometry/README.md`. |

## Notes

- `BrushPainter` and `TextureCoordPainter` receive an `OctreeNode`, not a `Vertex`; the octree build never calls `SDF::getPosition`. Land and normal brushes store sentinels that `OctreeTriangles.comp` resolves from the solved surface position/normal.
- `TextureType` and the brush sentinel values must stay in sync with `shaders/includes/TextureMapping.glsl` and `shaders/includes/octree/LandBrush.glsl`.
- `WindFieldCpu` constants and hashes must match `shaders/includes/vegetation/WindField.glsl`; drift diverges visibly if either side changes alone.
- `OpenWorldSurface::Parameters` are in metres and feed `HeightMap`, which `HeightMapDistanceFunction` turns into a terrain SDF.
