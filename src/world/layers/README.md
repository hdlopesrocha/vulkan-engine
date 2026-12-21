# `src/world/layers/`

Scene layer container (`Layer`) and impostor/foliage layer descriptors shared by scenes and renderers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Layer.cpp` | cpp source |
| `Layer.hpp` | One scene layer. A layer owns its octree (shared: worker tasks keep a |
| `LayerImpostor.hpp` | CPU-owned far-distance representation of a scene layer. |
| `LayerImpostorAtlas.hpp` | CPU-only billboard atlas shared by every placement of one baked tree model. |
| `LayerImpostorInstance.hpp` | One world placement of a layer impostor atlas (see LayerImpostor.hpp). |
| `SdfModelImpostor.hpp` / `.cpp` | Generic CPU SDF-model impostor baker: orthographic sphere-traces any `SignedDistanceFunction`/`CompositeBrushSdf` into the fixed 12x4 view atlas (3072x1024 premultiplied colour base + full mips, 1536x512 octahedral normal/AO atlas), solid-only coverage mask, deterministic and bounded to a fixed worker count. Used by the football stadium Seats layer. |
| `LayerRendererType.hpp` | Per-layer renderer selection (edited by the LayersWidget). Solid layers |
