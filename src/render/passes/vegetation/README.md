# `src/render/passes/vegetation/`

Legacy/selectable bladed-grass rendering. `VegetationRenderer` builds a per-chunk instance stream of bladed tufts (no billboards at close range), draws them into its own offscreen color+depth targets, and drives the shared vector-fBm wind field. The default `Settings::GrassMode::Sdf` renders SDF-repetition grass/flowers/small plants in `SdfRenderer.frag`; this renderer is the `Bladed` path selectable in the Settings widget/`VULKAN_GRASS=1`. Far blades are replaced by impostor quads captured from a Fibonacci view grid by `ImpostorCapture`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VegetationRenderer.hpp`, `.cpp` | Instance generation (CPU and retained GPU placement), pending-chunk drain, blade/impostor pipelines, offscreen targets, wind settings, the shared `WindField` buffer and the material-mix manager registration used by the retained GPU placement path. |
| `ImpostorCapture.hpp`, `.cpp` | Captures 20 views for each of 3 billboard types at 256 px, with mips for albedo/normal and exact depth fetches; publishes capture descriptor sets after the fence signals. |

## Notes

- Each tuft is 12 blades x 3 vertices, expanded procedurally in the vertex shader; per-instance height and surface normal are uploaded so grass follows the terrain, and the instance normal's `.w` carries the dominant terrain material for the texture-driven blade tint.
- `VegetationPlacement.comp` writes instance records straight from the packed chunk span for GPU-resident builds; `VegetationRendererBake.comp` bakes time-independent per-instance scalars (the height scale) once per chunk version. It is a **retained path**: `init()` sets `useGpuPlacement = false` because terrain no longer has a GPU chunk mesh, so live grass comes from CPU placement (`app::VegetationSampler::buildVegetationSamples()` → `grass::placeInstances()`).
- The retained GPU placement pipeline builds its own descriptor set layout: bindings 0–3 (chunk vertex/index/instance span + counter) plus the material-mixing bindings 14–17, so `VegetationPlacement.comp` can evaluate `mixVegetationDensity()` against the same records the solid pass reads. `setMaterialMixManager()` supplies those resources; the layout is independent of the scene set 0. It is never dispatched live (`useGpuPlacement = false`).
- Vegetation records asynchronously on the vegetation queue and composites through `PostProcessRenderer`; the solid pass does not share its depth.
- `createRenderTargets()` initializes the recreated color/depth targets with one dynamic-rendering clear (transparent color, depth 1.0). The composite samples these targets even when the vegetation task is skipped (empty/disabled layer); without the clear a fresh depth allocation reads as 0 and falsely occludes the video layer after a swapchain resize.
- Shaders: `../../../shaders/renderer/vegetation/` and compute `../../../shaders/computation/vegetation/`.
- `WindField` (`../../ubo/WindField.hpp`) is owned here and bound on set 0 binding 27 for every wind consumer. `init()` no longer activates a default tornado: all four tornado slots start inactive and the shared field begins with the ambient fBm wind only (realistic m/s speeds); funnels are opt-in from the Wind widget. `VegetationRenderer.vert` scales absolute wind sway/drag by `clamp(billboardScale/10, 0.05, 2.0)` because the wind strength is authored for 10 m reference tufts, so diorama-scale tufts (e.g. the 0.7–0.9 m cinematic billboard scales) do not bend metres or several times their height.
- `ImpostorCapture` uses a single-set pipeline layout (set 0: dynamic per-view `CaptureUBO`). Its `VEG_CAPTURE` vertex variant and `ImpostorCapture.frag` declare only set 0 — no legacy texture-sampler set and no wind-params set; wind is compiled out of the capture path and `windEnabled` is 0. Its UBO descriptor layout/pool are plain write-once resources (no `UPDATE_AFTER_BIND`; pool kept freeable for teardown).
- Blade/depth pipeline layout is `{set 0 global, set 1 wind params}`; the single-pass impostor color layout is `{set 0 global, set 1 impostor (albedo/normal/depth/inverse-VP), set 2 wind params}`. There is no legacy billboard texture descriptor set or reallocation listener, and the never-bound impostor depth pipeline has been removed (the impostor fragment writes `gl_FragDepth` directly).
- Design note for the material/vegetation coupling: [`docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md).

## Placement and LOD

- CPU and GPU placement share `src/world/vegetation/GrassPlacement`: area-weighted slots are
  expanded from the chunk triangles, sampled with deterministic hashes, gated by
  a dominant-vertex material test (which rejects rock/mix faces) and by a
  spatially coherent biome noise mask, then assigned a palette variant.
- Material-driven density: the live CPU path evaluates
  `MaterialVegetationContext::sampleAt()` once per surface node and scales the
  sample count by the mixed surface's grass density, so a grass-to-rock seam
  thins out instead of ending at a hard boundary. The retained
  `VegetationPlacement.comp` applies the same rule through
  `mixVegetationDensity()`.
- `VegetationRenderer` drains pending chunk instances into device-local instance
  buffers over several frames; the GPU bake path writes them straight from the
  packed chunk span. The fixed reservation is 65,536 chunks x 128 instances
  (8.4M total, ~576 MB double-buffered): the chunk ceiling must cover the
  raymarch placement buckets, which reach ~36k in a full Madeira forest.
- Instance records stay 32 bytes: `vec4(position, variant + rotationFraction)`
  and `vec4(normal, float(dominantBrush))`. The blade fragment uses that material
  to sample `albedoArray` at the tuft's world XZ and to read the owning Material
  Group's `vegetationTint`, so blade colour follows the terrain (no global green
  tint).
- Beyond `impostorDistance`, bladed tufts are replaced by impostor quads from a
  **20-view Fibonacci grid for each of 3 billboard types** (60 atlas layers).
  The single-pass impostor color pipeline samples albedo/normal/depth and writes
  `gl_FragDepth` from the reconstructed surface point so the far LOD matches the
  blade prepass.
- Culling and compaction run in the shared `IndirectRenderer.comp` dispatch,
  alongside the terrain, SDF-debug and bounding-box streams.
