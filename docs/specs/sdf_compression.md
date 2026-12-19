# Adaptive SDF Octree Compression

The normative architecture report is
[`docs/advanced_sdf_compression.tex`](../advanced_sdf_compression.tex). This
spec records the integration contract for scenes, save files, GPU evaluation
and exporters.

- **Subsystem location:** `src/geometry/octree/compression/` (CPU model,
  algorithms, optimizer, editor, serializer, benchmark, `gpu_types/` v2 packer
  and `SdfCompressedSceneGpuPacker`).
- **Per-scene config:** `Scene::sdfCompression()` /
  `sdfCompressionStats()`. Config fields live in `SdfCompressionConfig`
  (algorithm, preset, error and RMS tolerances, sampling density/depth,
  per-algorithm parameters, optimizer weights, minimum savings,
  LOD/hysteresis/debug view). `setSdfCompression()` and
  `markSdfCompressionChanged()` sanitize and bump `sdfCompressionRevision()` so
  the host repacks the live GPU table.
- **Scene bundle V7:** appends `SdfCompressionConfig` (magic `SCFG`) after the
  raw Settings blob, followed by `uint32 compressedLayerCount` and per-layer
  `(layerIndex, byteCount, SdfCMP01 bytes)`. V1--V6 bundles remain readable and
  reset compression to disabled defaults. The original octree streams are
  always retained as exact fallback. `Scene` owns validated documents and
  aligned layer ids (`setCompressedLayerDocuments`, `compressedLayers`,
  `compressedLayerIds`, `compressedDocumentRevision`); `LocalScene::load()`
  maps each saved `layerIndex` to the corresponding non-global layer's
  `Layer::Id` and rejects out-of-range references with warning/fallback.
  `LocalScene::save()` stores the computed documents on the scene.
- **Blender sidecar v2:** adds `"compression": { enabled, algorithm, preset,
  quality/LOD fields, stats }`. `scripts/blender/octree_import.py` validates and
  normalizes the block, accepts `--compression` / `--compression-preset`
  overrides, and stores it on Blender scene custom properties.
- **UI:** the default-open **Performance Stats** panel shows a compact SDF
  compression summary for the active scene when stats exist;
  `SdfCompressionWidget` in `WidgetCategory::Scene` edits config, displays
  detailed statistics/payload/timings and runs the all-six-algorithm benchmark.
  "Analyze Active Scene Layers" compresses every non-global layer, refreshes
  stats and publishes the documents to the scene for live GPU packing/upload.
- **GPU table v2:** `SdfCompressedGpuTable` (header/templates/instances/LODs/
  scene roots/payload) uses native encodings Dense=0, Structural=1, Fourier=2,
  LowRank=3, DecodedDense=4, Wavelet=5, Progressive=6, OriginalTree=7.
  `SdfCompressedSceneGpuPacker` merges per-layer documents into one scene table
  with sparse 16-byte scene-root records, rebased template/LOD/payload offsets
  and structural child template-id remapping. Header `flags`: bit0 active,
  bit1 explicit LOD, bit2 automatic LOD, bit3 hysteresis, bits8..15 debug view.
  Header `reserved`: `x` = uint bits of root count, `y` = uint bits of explicit
  LOD level, `z` = max screen-space error, `w` = hysteresis band.
- **Renderer contract:** `OctreeRaymarchRenderer` binds the flat table at set 2
  binding 2 (zeroed 64-byte header dummy when inactive), publishes immutable
  shared compressed revisions through `uploadCompressed(frameIndex, words,
  version)` with 64 KiB changed-page incremental transfers (unchanged pages are
  device-copied from the previous revision), and lazily/asynchronously builds
  compressed shader variants (`OCTREE_SDF_COMPRESSION`, indices 2/3) for
  trace/shade/water/telemetry. The original flat/procedural variants stay
  unchanged and serve as fallback while compressed variants compile or fail.
  Under `OCTREE_SDF_COMPRESSION`, `RaymarchPrelude.glsl` overrides scalar field
  and base-normal evaluation with compressed scene-root values/error/Lipschitz
  bounds during primary, shadow and indirect traversal while retaining the
  original node table for acceleration, materials, displacement/CSG/snow and
  exact fallback. Debug views 0/1 keep original/compressed normal shading;
  views 2..10 render compressed diagnostics (SharedTemplates, SpatialInstances,
  SymbolDictionary, Fourier/Wavelet/LowRank reconstruction, ResidualLayers,
  LodLevel, ApproximationError). Compressed water secondary shading is opt-in
  with `VULKAN_COMPRESSED_WATER=1`; the flat water module handles it by default.
- **Live host plumbing:** `MyApp::refreshCompressedTable()` packs the active
  scene documents against the current raymarch root order when the raymarch
  table version, compressed document revision, compression config revision or
  root layer ids change, and calls `uploadCompressed()` each frame;
  `clearCompressedTable()` releases slots on reset/tab switch. Headless hook:
  `VULKAN_SDF_COMPRESSION=<algorithm name|1>` compresses non-global layers once
  after content is ready; optional `VULKAN_SDF_COMPRESSION_DEBUG=<name|index>`
  and `VULKAN_SDF_COMPRESSION_LOD=<level>` select a diagnostic view or explicit
  LOD.
- **Tests/benchmark:** `scripts/test_sdf_compression.sh` (219 CPU checks plus
  shader presence and GPU validation unless `SDF_COMPRESSION_SKIP_GPU=1`),
  `scripts/test_sdf_compression_gpu.sh` (headless Vulkan validation of all 8
  encodings, LOD samples and combined scene roots; `--benchmark` adds timestamp
  microbenchmark), `scripts/test_sdf_compression_runtime.sh` (optional headless
  Test-scene renderer integration check using `VULKAN_SDF_COMPRESSION`),
  `scripts/bench_sdf_compression.sh` (CPU benchmark writing
  `logs/sdf-compression/benchmark.log`).
- **Known limits:** compressed evaluation is a field/normal override inside
  the original node acceleration/material traversal, not an independent
  compressed spatial hierarchy; GPU LOD selection is threshold-based
  (CPU selector has hysteresis/boundary consistency); finite-difference
  compressed normals are approximate; no automated crack/seam test; compressed
  documents are rebuilt on scene load/analyze/save rather than automatically
  per brush edit; compressed pipeline cold compilation on RADV can take
  minutes (async, fallback active); GPU timing is a compute-kernel
  microbenchmark, not frame time.
