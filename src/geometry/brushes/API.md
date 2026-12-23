# `src/geometry/brushes/` API

Painter implementations passed to `Octree::apply`. This folder declares no
types of its own; the public classes live in the two subfolders and inherit the
interfaces in [`../../math/API.md`](../../math/API.md).

## Folders

- [brush/API.md](brush/API.md) — `SimpleBrush`, `NormalBrush`, `LandBrush`,
  `RiverPaintBrush` and `SvgBrush`.
- [textureCoordinates/API.md](textureCoordinates/API.md) —
  `TriplanarMappingPainter`, `ProjectionX/Y/ZMappingPainter` and
  `AngularMappingPainter`.

## Contracts

- Painters receive an `OctreeNode`, never a `Vertex`, and must not compute a
  surface position. They may run concurrently from the octree build workers.
- Brush sentinels are CPU-side constants from `src/core/math/BrushMode.hpp`; their
  material classification is resolved on the GPU.
- Texture-coordinate output must match `src/core/math/TextureType.hpp` and
  `shaders/includes/TextureMapping.glsl`.
- Base contracts: [brush/API.md](brush/API.md),
  [textureCoordinates/API.md](textureCoordinates/API.md) and
  [../../math/API.md](../../math/API.md).
