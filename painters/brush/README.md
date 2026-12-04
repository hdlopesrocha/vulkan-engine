# `painters/brush/`

Material painters passed to `Octree::apply`. A painter chooses the material
index and HSV tint stored on each octree node; it never computes a surface
position, so it can run from the threaded octree build.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `SimpleBrush.hpp` / `.cpp` | Returns a fixed material index and HSV for every painted node; the general-purpose brush used by brush entries, trees and test scenes. |
| `NormalBrush.hpp` / `.cpp` | Returns `NORMAL_BRUSH_INDEX`; the GPU keeps only nodes whose solved normal faces the painter's +Y and resolves them to the configured material (used for water). |
| `LandBrush.hpp` / `.cpp` | Returns `LAND_BRUSH_INDEX`; the GPU classifies terrain material from height, slope and Perlin biome in `shaders/includes/octree/LandBrush.glsl`. |
| `SvgBrush.hpp` / `.cpp` | Returns the brush's material index and a fallback HSV tint for SVG-extruded chunks. |

## Notes

- Sentinels are defined in `math/BrushMode.hpp`: `DISCARD_BRUSH_INDEX` (-1), `NORMAL_BRUSH_INDEX` (254) and `LAND_BRUSH_INDEX` (255). They are resolved in `OctreeTriangles.comp` / `LandBrush.glsl`, not on the CPU.
- Engine HSV uses `(0, 0.5, 0.5)` as neutral; the solid shader doubles saturation and value.
- `SvgBrush` currently cannot reproduce per-contour fill tints because the octree build no longer knows the surface position; it returns the fallback tint instead. Restoring that needs the position on the node or a GPU-side tint.
- `paintHSV` has a neutral default in the `BrushPainter` base class; override it only when the material carries a tint.
