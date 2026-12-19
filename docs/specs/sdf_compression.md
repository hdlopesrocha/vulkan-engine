# Adaptive SDF Octree Compression

The normative architecture report is
[`docs/advanced_sdf_compression.tex`](../advanced_sdf_compression.tex). This
spec records the integration contract for scenes, save files and exporters.

- **Subsystem location:** `src/geometry/octree/compression/` (CPU model,
  algorithms, optimizer, editor, serializer, benchmark, `gpu_types/` packer).
- **Per-scene config:** `Scene::sdfCompression()` / `sdfCompressionStats()`.
  Config fields live in `SdfCompressionConfig` (algorithm, preset, error and
  RMS tolerances, sampling density/depth, per-algorithm parameters, optimizer
  weights, minimum savings, LOD/hysteresis/debug view).
- **Scene bundle V7:** appends `SdfCompressionConfig` (magic `SCFG`) after the
  raw Settings blob, followed by `uint32 compressedLayerCount` and per-layer
  `(layerIndex, byteCount, SdfCMP01 bytes)`. V1--V6 bundles remain readable and
  reset compression to disabled defaults. The original octree streams are
  always retained as exact fallback; `LocalScene::compressedLayers()` exposes
  validated imported compressed documents.
- **Blender sidecar v2:** adds `"compression": { enabled, algorithm, preset,
  quality/LOD fields, stats }`. `scripts/blender/octree_import.py` validates and
  normalizes the block, accepts `--compression` / `--compression-preset`
  overrides, and stores it on Blender scene custom properties.
- **UI:** `SdfCompressionWidget` in `WidgetCategory::Scene`; "Analyze Active
  Scene Layers" runs `SdfCompressionEngine` and refreshes stats.
- **Tests/benchmark:** `scripts/test_sdf_compression.sh`,
  `scripts/bench_sdf_compression.sh` (writes `logs/sdf-compression/benchmark.log`).
- **GPU status:** packed GPU table and GLSL evaluation library compile through
  `SdfCompressionProbe.comp`; primary raymarch traversal still uses the
  original node table (experimental/limited GPU integration).
