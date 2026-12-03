# `vulkan/renderer/vegetation/`

Procedural grass rendering. `VegetationRenderer` builds a per-chunk instance stream of bladed tufts (no billboards at close range), draws them into its own offscreen color+depth targets, and drives the shared vector-fBm wind field. Far blades are replaced by impostor quads captured from a Fibonacci view grid by `ImpostorCapture`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VegetationRenderer.hpp`, `.cpp` | Instance generation (CPU and GPU placement), pending-chunk drain, blade/impostor pipelines, offscreen targets, wind settings and the shared `WindField` buffer. |
| `ImpostorCapture.hpp`, `.cpp` | Captures 20 views for each of 3 billboard types at 256 px, with mips for albedo/normal and exact depth fetches; publishes capture descriptor sets after the fence signals. |

## Notes

- Each tuft is 12 blades x 3 vertices, expanded procedurally in the vertex shader; per-instance height and surface normal are uploaded so grass follows the terrain.
- `VegetationPlacement.comp` writes instance records straight from the packed chunk span for GPU-resident builds; `VegetationRendererBake.comp` bakes time-independent per-instance scalars (the height scale) once per chunk version.
- Vegetation records asynchronously on the vegetation queue and composites through `PostProcessRenderer`; the solid pass does not share its depth.
- Shaders: `../../../shaders/renderer/vegetation/` and compute `../../../shaders/computation/vegetation/`.
- `WindField` (`../../ubo/WindField.hpp`) is owned here and bound on set 0 binding 27 for every wind consumer.

## Placement and LOD

- CPU and GPU placement share `utils/GrassPlacement`: area-weighted slots are
  expanded from the chunk triangles, sampled with deterministic hashes, gated by
  a dominant-vertex material test (which rejects rock/mix faces) and by a
  spatially coherent biome noise mask, then assigned a palette variant.
- `VegetationRenderer` drains pending chunk instances into device-local instance
  buffers over several frames; the GPU bake path writes them straight from the
  packed chunk span.
- Beyond `impostorDistance`, bladed tufts are replaced by impostor quads from a
  **20-view Fibonacci grid for each of 3 billboard types** (60 atlas layers).
  The color pass samples albedo/normal and reconstructs the captured depth; the
  impostor depth pass writes `gl_FragDepth` so the far LOD matches the blade
  prepass.
- Culling and compaction run in the shared `IndirectRenderer.comp` dispatch,
  alongside the terrain, SDF-debug and bounding-box streams.
