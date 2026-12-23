# `src/geometry/brushes/`

Material and texture-coordinate painters passed to `Octree::apply`. A painter
chooses node attributes during the threaded octree build; it never computes a
surface position, so it stays independent of the meshing/topology pass.

**API reference:** [API.md](API.md)

## Contents

| Folder | Purpose |
|---|---|
| `brush/` | Material painters: fixed material/HSV (`SimpleBrush`), normal-gated material (`NormalBrush`), GPU terrain classification (`LandBrush`), OSM-mask terrain brushes (`OsmBrush`/`MadeiraBrush`/`LisbonBrush`), painted-river overlay marker (`RiverPaintBrush`) and SVG material fallback (`SvgBrush`). |
| `textureCoordinates/` | Mapping painters: triplanar, X/Y/Z planar projections and angular mapping. Each writes a `TextureType` plus its UV scale to the node. |

## Notes

- Both families receive an `OctreeNode`, not a `Vertex`, and are called from the
  octree build workers. Any state a painter needs must be immutable.
- The brush sentinels (`DISCARD_BRUSH_INDEX`, `NORMAL_BRUSH_INDEX`,
  `LAND_BRUSH_INDEX`) are resolved on the GPU in `OctreeTriangles.comp` and
  `LandBrush.glsl`; the CPU painters only store them.
- Mapping painters must stay in sync with `shaders/includes/TextureMapping.glsl`
  and `src/core/math/TextureType.hpp`; a changed enum or scale convention shifts every
  textured surface.
- Base interfaces live in `src/core/math/BrushPainter.hpp` and
  `src/core/math/TextureCoordPainter.hpp`; see
  [src/core/math/README.md](../math/README.md) for the shared `Octree::apply` contract.
