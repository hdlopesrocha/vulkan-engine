# Adaptive SDF Octree Compression

The normative architecture report is
[`docs/advanced_sdf_compression.tex`](../advanced_sdf_compression.tex). This
spec records the integration contract for scenes, save files, GPU evaluation
and exporters.

- **Subsystem location:** `src/geometry/octree/compression/` (CPU models,
  algorithms, optimizer, editor, serializer, benchmark, `gpu_types/` v2 packer
  and `SdfCompressedSceneGpuPacker`). Persistent CPU node-payload sharing lives
  in `src/geometry/octree/` (`OctreeNodePayloadPool`, owned by
  `OctreeAllocator`; `OctreeNodePayloadAnalysis` reports full vs separate
  lattice/material sharing) and is separate from the per-apply
  `ShapeSdfCache`.
- **Algorithms:** Recursive exact structural DAG, Symbol Dictionary, Fourier
  (incremental spatial-basis selection), Wavelet (redundant-detail pruning),
  LowRank (X/Y/Z unfolding orientation search), Lorenzo predictive lattice,
  Block Floating Point, Adaptive uniform quantization, Progressive residuals
  and memory-access-aware Hybrid. `SdfCompressionEngine` evaluates candidates
  with `J = R + lambda*D + mu*C`, `C = (gpuEvalCost + memoryAccessWeight *
  memoryAccessCost) / gpuCostNormalization`, mandatory finite/conservative
  error limits and minimum savings, splitting regions up to
  `maxCompressionDepth` and falling back to exact original subtrees when no
  candidate satisfies tolerance. `SdfCompressedOctree::validate()` additionally
  rejects malformed model payloads, non-finite bounds, negative errors,
  invalid local bounds and conservative error < max error; `SdfErrorEvaluator`
  adds 64 deterministic hash probes and validates finite bounds/Lipschitz.
- **Per-scene config:** `Scene::sdfCompression()` /
  `sdfCompressionStats()`. Config fields live in `SdfCompressionConfig`:
  algorithm/preset, error/RMS and sampling parameters, per-algorithm parameters
  (`fourier*`, `wavelet*`/`waveletPruneRedundant`, `lowRank*`/
  `lowRankOrientationSearch`, `symbolTolerance`, `adaptiveQuantBits`,
  `bfpBlockSize`, `bfpMantissaBits`, `enableLorenzo`/`enableBlockFloat`/
  `enableAdaptiveQuant`), optimizer weights (`qualityWeightLambda`,
  `performanceWeightMu`, `memoryAccessWeight`, `gpuCostNormalization`,
  `minSavingsRatio`), runtime policy (`gpuRuntimeStrategy` Auto/DirectCompressed/
  Predecoded, `predecodeResolution`, `compactStructuralTopology`,
  `mortonDenseLayout`) and LOD/debug view. `setSdfCompression()` and
  `markSdfCompressionChanged()` sanitize and bump `sdfCompressionRevision()` so
  the host repacks the live GPU table. `SCFG` config codec writes version 2 and
  reads v1 blocks with safe defaults for every new field.
- **Scene bundle V7:** appends `SdfCompressionConfig` (magic `SCFG`) after the
  raw Settings blob, followed by `uint32 compressedLayerCount` and per-layer
  `(layerIndex, byteCount, SdfCMP01 bytes)`. V1--V6 bundles remain readable and
  reset compression to disabled defaults; existing V7 files with SCFG v1 and
  `SDFCMP01` v1 documents remain readable. The original octree streams are
  always retained as exact fallback. `Scene` owns validated documents and
  aligned layer ids (`setCompressedLayerDocuments`, `compressedLayers`,
  `compressedLayerIds`, `compressedDocumentRevision`); `LocalScene::load()`
  maps each saved `layerIndex` to the corresponding non-global layer's
  `Layer::Id` and rejects out-of-range references with warning/fallback.
  `LocalScene::save()` stores the computed documents on the scene.
- **CPU node payload dedup:** `OctreeNode` stores control fields plus an
  immutable reference-counted `OctreeNodePayload` (SDF corners + material/UV
  state) interned in a 16-shard thread-safe `OctreeNodePayloadPool`; float keys
  canonicalize signed zero and NaN patterns while preserving ±Infinity.
  Editing setters are copy-on-write; `OctreeAllocator::allocate/deallocate/reset`
  bind/release payloads; `OctreeNodeFile` packs/unpacks through accessors, so
  node serialization is unchanged. `Octree::payloadPoolStats()` and
  `OctreeNodePayloadAnalysis::analyze()` expose reuse and memory numbers.
- **Blender sidecar v2:** adds `"compression": { enabled, algorithm, preset,
  quality/quantization/runtime/LOD fields, stats }`. `scripts/blender/octree_import.py`
  validates and normalizes the block (accepts all nine algorithm names and
  Auto/Direct Compressed/Predecoded runtime strategies), accepts `--compression`
  / `--compression-preset` overrides, and stores it on Blender scene custom
  properties.
- **Serialization:** `SdfCompressedSerializer` (`SDFCMP01`, `kVersion = 2`)
  writes LowRank axis and Lorenzo/BlockFloat/AdaptiveQuant model payloads;
  v1 documents deserialize with axis 0 and empty new models and are validated.
- **UI:** the default-open **Performance Stats** panel shows a compact SDF
  compression summary for the active scene when stats exist;
  `SdfCompressionWidget` in `WidgetCategory::Scene` edits config, displays
  detailed statistics/payload/timings, runtime direct/predecoded plan counts,
  per-layer results and runs the all-nine-algorithm benchmark. "Analyze Active
  Scene Layers" compresses every non-global layer, refreshes stats and
  publishes the documents to the scene for live GPU packing/upload.
- **GPU table v2:** `SdfCompressedGpuTable` (header/templates/instances/LODs/
  scene roots/payload) uses encodings Dense=0, Structural=1, Fourier=2,
  LowRank=3, DecodedDense=4, Wavelet=5, Progressive=6, OriginalTree=7,
  Lorenzo=8, BlockFloat=9, AdaptiveQuant=10, CompactStructural=11,
  PredecodedDense=12. `SdfCompressedGpuPacker` selects direct native payloads
  or predecoded dense lattices per template through `SdfGpuRuntimeSelector`
  (Auto 75% cost margin; Structural always direct; `predecodeResolution` 2..16),
  emits compact structural payloads (corner floats + child mask + packed 16-bit
  child ids) and optional Morton-ordered dense payloads (template `flags` bit 0;
  bit 1 marks predecoded). `SdfCompressedSceneGpuPacker` merges per-layer
  documents into one scene table with sparse 16-byte scene-root records, rebased
  template/LOD/payload offsets and structural/compact-structural child
  template-id remapping. Header `flags`: bit0 active, bit1 explicit LOD, bit2
  automatic LOD, bit3 hysteresis, bits8..15 debug view. Header `reserved`:
  `x` = uint bits of root count, `y` = uint bits of explicit LOD level,
  `z` = max screen-space error, `w` = hysteresis band.
- **Renderer contract:** `OctreeRaymarchRenderer` binds the flat table at set 2
  binding 2 (zeroed 64-byte header dummy when inactive), publishes immutable
  shared compressed revisions through `uploadCompressed(frameIndex, words,
  version)` with 16 KiB changed-page incremental transfers (unchanged pages are
  device-copied from the previous revision), adopts unchanged-content revisions
  with zero staged bytes, and lazily/asynchronously builds compressed shader
  variants (`OCTREE_SDF_COMPRESSION`, indices 2/3) for
  trace/shade/water/telemetry. The original flat/procedural variants stay
  unchanged and serve as fallback while compressed variants compile or fail.
  Under `OCTREE_SDF_COMPRESSION`, `RaymarchPrelude.glsl` overrides scalar field
  and base-normal evaluation with compressed scene-root values/error/Lipschitz
  bounds during primary, shadow and indirect traversal while retaining the
  original node table for acceleration, materials, displacement/CSG/snow and
  exact fallback. Debug views 0/1 keep original/compressed normal shading;
  views 2..12 render compressed diagnostics (SharedTemplates, SpatialInstances,
  SymbolDictionary, Fourier/Wavelet/LowRank reconstruction, ResidualLayers,
  LodLevel, ApproximationError, RuntimeStrategy, QuantizationResidual).
  Compressed water secondary shading is opt-in with `VULKAN_COMPRESSED_WATER=1`;
  the flat water module handles it by default.
- **Live host plumbing:** `MyApp::refreshCompressedTable()` packs the active
  scene documents against the current raymarch root order when the raymarch
  table version, compressed document revision, compression config revision or
  root layer ids change, and calls `uploadCompressed()` each frame;
  `clearCompressedTable()` releases slots on reset/tab switch. Headless hook:
  `VULKAN_SDF_COMPRESSION=<algorithm name|1>` compresses non-global layers once
  after content is ready; optional `VULKAN_SDF_COMPRESSION_DEBUG=<name|index>`,
  `VULKAN_SDF_COMPRESSION_LOD=<level>`,
  `VULKAN_SDF_COMPRESSION_RUNTIME=<auto|direct|predecoded>`,
  `VULKAN_SDF_COMPRESSION_PREDECODE=<2..16>` and
  `VULKAN_SDF_COMPRESSION_MORTON=<0|1>` control diagnostics/runtime policy.
- **LOD blending:** `SdfLodSelector::selectBlend()` returns `SdfLodBlend{coarseLevel, fineLevel, coarseWeight}` for adjacent LOD levels N/N+1 across their projected-error gap; the GPU `scSelectInstanceLodBlend` / `scEvaluateInstanceAtLodBlend` / `scEvaluateInstanceNormalAtLodBlend` twin mixes both template evaluations with a smoothstep weight and multiplies the Lipschitz margin by 1.5 while blended.
- **Tests/benchmark:** `scripts/test_sdf_compression.sh` (312 CPU checks plus
  shader presence and GPU validation unless `SDF_COMPRESSION_SKIP_GPU=1`),
  `scripts/test_sdf_compression_gpu.sh` (headless Vulkan validation of all 13
  encodings including direct/predecoded/Morton, LOD samples and combined scene
  roots; `--benchmark` adds timestamp microbenchmark with direct/predecoded,
  Morton and compact comparisons), `scripts/test_sdf_compression_runtime.sh`
  (headless Maximum-quality Test-scene renderer integration check using
  `VULKAN_SDF_COMPRESSION` and optional runtime/debug view),
  `scripts/bench_sdf_compression.sh` (nine-scene CPU benchmark writing
  `logs/sdf-compression/benchmark.log` plus Wavelet/LowRank A/B evidence), and
  `scripts/test_octree_payload_pool.sh` (persistent octree payload-pool
  validation/measurement writing `logs/sdf-compression/octree_payload_pool.log`).
- **Known limits:** compressed evaluation is a field/normal override inside
  the original node acceleration/material traversal, not an independent
  compressed spatial hierarchy; GPU LOD selection is threshold-based (CPU
  selector has hysteresis/boundary consistency/cost-aware selection);
  finite-difference compressed normals are approximate; no automated crack/seam
  test; compressed documents are rebuilt on scene load/analyze/save rather than
  automatically per brush edit; compressed pipeline cold compilation on RADV can
  take minutes (async, fallback active); GPU timing is a compute-kernel
  microbenchmark, not frame time; Morton dense layout measured slower and is
  opt-in/off by default.
