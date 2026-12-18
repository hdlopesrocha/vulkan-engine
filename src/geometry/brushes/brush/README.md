# `src/geometry/brushes/brush/`

Material painters passed to `Octree::apply`. A painter chooses the material
index and HSV tint stored on each octree node. It never computes an exact
surface position, so it can run from the threaded octree build; the
position-aware overload receives the node cube centre for georeferenced scene
brushes (OSM masks).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `SimpleBrush.hpp` / `.cpp` | Returns a fixed material index and HSV for every painted node; the general-purpose brush used by brush entries, trees and test scenes. |
| `NormalBrush.hpp` / `.cpp` | Returns `NORMAL_BRUSH_INDEX`; the GPU keeps only nodes whose solved normal faces the painter's +Y and resolves them to the configured material (used for water). |
| `LandBrush.hpp` / `.cpp` | Default returns `LAND_BRUSH_INDEX`; the GPU classifies terrain material from height, slope and Perlin biome in `shaders/includes/octree/LandBrush.glsl`. With an optional mixer brush index it paints a shared `TextureMaterialMixer` instead. |
| `TextureMixerBrush.hpp` / `.cpp` | Paints a shared explicit-weight mixer; blends with an existing node mixer for predictable consecutive strokes and deduplicates the combined weights in `MaterialMixLibrary`. |
| `OsmBrush.hpp` / `.cpp` | Base class for the scene terrain brushes: a node whose cube centre falls inside a scene's OSM woodland mask is painted with the brush's forest material, every other node keeps `LAND_BRUSH_INDEX` so the per-vertex LandBrush classifier paints it. With a material list it paints the whole Material Group, picking one member per node from a hash of the cube centre. |
| `MadeiraBrush.hpp` / `.cpp` | Madeira terrain brush: mapped laurisilva/plantation woodland paints the Forest Floor group (`Forest_Floor_004` / `Ground_Forest_002` / `Ground_Forest_003` per node); everything else falls back to LandBrush. |
| `LisbonBrush.hpp` / `.cpp` | Lisbon terrain brush: mapped woodland paints the Forest Floor group (`Ground_Forest_003` / `Ground_Forest_002` / `Forest_Floor_004` per node); everything else falls back to LandBrush. |
| `SvgBrush.hpp` / `.cpp` | Returns the brush's material index and a fallback HSV tint for SVG-extruded chunks. |

## Notes

- Sentinels are defined in `src/core/math/BrushMode.hpp`: `DISCARD_BRUSH_INDEX` (-1), `NORMAL_BRUSH_INDEX` (254) and `LAND_BRUSH_INDEX` (255). They are resolved in `OctreeTriangles.comp` / `LandBrush.glsl`, not on the CPU. A non-negative explicit mixer brush bypasses the sentinel and resolves through `MaterialMixRefGpu` mode 3.
- Engine HSV uses `(0, 0.5, 0.5)` as neutral; the solid shader doubles saturation and value.
- `SvgBrush` currently cannot reproduce per-contour fill tints because the octree build no longer knows the surface position; it returns the fallback tint instead. Restoring that needs the position on the node or a GPU-side tint.
- `paintHSV` has a neutral default in the `BrushPainter` base class; override it only when the material carries a tint.
- `MadeiraBrush`/`LisbonBrush` consume the `ForestMask` loaded by their loader; with a missing or empty OSM extract they paint the sentinel only, i.e. the scene renders exactly as with `LandBrush`.
