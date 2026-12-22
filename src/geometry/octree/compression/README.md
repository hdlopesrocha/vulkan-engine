# `src/geometry/octree/compression/` — Adaptive SDF octree compression

Vulkan-free, modular adaptive multi-representation compression for the octree
SDF world. See [`docs/advanced_sdf_compression.tex`](../../../../docs/advanced_sdf_compression.tex)
for the complete architecture, algorithms, measurements and limitations, and
[`API.md`](API.md) for exact public signatures.

| File | Role |
|---|---|
| `SdfCompressionAlgorithm.*` | Algorithm selector enum/names (`Recursive`, `Symbol`, `Fourier`, `Wavelet`, `LowRank`, `Hybrid`, `Lorenzo`, `BlockFloat`, `AdaptiveQuant`). |
| `SdfCompressionPreset.*` | Quality/performance preset enum/names. |
| `SdfCompressionDebugView.*` | Debug visualization selector enum/names (views 0..12, including RuntimeStrategy and QuantizationResidual). |
| `SdfRepresentationKind.*` | Template payload kind enum/names (`Original`, `Structural`, `Symbol`, `Fourier`, `Wavelet`, `LowRank`, `Progressive`, `Lorenzo`, `BlockFloat`, `AdaptiveQuant`). |
| `SdfGpuRuntimeStrategy.*` | GPU runtime policy enum/names (`Auto`, `DirectCompressed`, `Predecoded`). |
| `SdfCompressionConfig.*` | Per-scene settings: quality/error limits, algorithm and new quantization parameters, optimizer weights including memory access, runtime strategy/predecode/compact/Morton flags, LOD policy and versioned stream codec (v2 writes; v1 compatible read). |
| `SdfCompressionStats.hpp` | Aggregate memory, node/instance/symbol counts, timing and error statistics plus runtime direct/predecoded template counts. |
| `SdfErrorBounds.hpp` | Per-template/instance measured error and conservative metadata. |
| `SdfVolume.*` | Local normalized `[0,1]^3` SDF lattice with trilinear sampling and deterministic hash. |
| `SdfSourceNode.hpp`, `SdfSourceTree.*` | Octree snapshot tree (geometry + appearance) and local volume extraction/evaluation. |
| `SdfGeometryDescriptor.*` | Geometry descriptor for Symbol Dictionary bucketing. |
| `SdfSymbolDictionaryStats.hpp`, `SdfSymbolDictionary.*` | Descriptor-bucketed symbol matching, normalized comparison and reuse statistics. |
| `SdfStructuralNode.hpp`, `SdfGeometryTemplate.*` | Reusable placement-independent geometry templates (structural, symbol, Fourier, wavelet, low-rank, progressive, Lorenzo, BlockFloat, AdaptiveQuant, original fallback) with LODs and error bounds. |
| `SdfSpatialInstance.*` | Compact instance placement (position/rotation/scale), material overrides and conservative distance/normal transforms. |
| `SdfFourierModel.hpp`, `SdfFourierCompressor.*` | Sparse local 3D DCT-II Fourier representation, adaptive selection with incremental O(n^3) spatial basis accumulation, suitability and modal evaluation. |
| `SdfWaveletModel.hpp`, `SdfWaveletCompressor.*` | Sparse multiresolution 3D Haar wavelet representation with progressive reconstruction and redundant-detail pruning. |
| `SdfLowRankModel.hpp`, `SdfLowRankCompressor.*` | Adaptive-rank matrix SVD factorization with axis orientation search (X/Y/Z unfoldings) and direct factorized evaluation. |
| `SdfResidualLayer.hpp`, `SdfProgressiveModel.hpp`, `SdfProgressiveCompressor.*` | Progressive base + quantized sparse residual layers. |
| `SdfLorenzoModel.hpp`, `SdfLorenzoCompressor.*` | 3D Lorenzo predictive lattice coding with error-scaled signed 16-bit residuals. |
| `SdfBlockFloatingPointModel.hpp`, `SdfBlockFloatingPointCompressor.*` | Block Floating Point representation with cache-separated per-block scales and 8/16-bit mantissas. |
| `SdfAdaptiveQuantizedModel.hpp`, `SdfAdaptiveQuantizedCompressor.*` | Adaptive-bit uniform scalar quantization with bit-packed code stream. |
| `SdfTemplateLod.hpp`, `SdfLodBlend.hpp`, `SdfLodSelector.*` | LOD descriptors, projected screen-space selection, hysteresis, boundary consistency, cost-aware selection and continuous adjacent-level N/N+1 blending (`selectBlend` returns `SdfLodBlend{coarseLevel, fineLevel, coarseWeight}`). |
| `SdfRecursiveCompressor.*` | Exact bottom-up structural deduplication DAG encoder/decoder. |
| `SdfErrorEvaluator.*` | Deterministic sampled max/RMS/surface-sensitive/normal/surface-displacement metrics with 64 hash probes, strict tolerance check and conservative stepping. |
| `SdfCompressionCandidate.hpp`, `SdfRateDistortionOptimizer.*` | Independent candidate cost/error/GPU-evaluation and memory-access optimizer with minimum-savings enforcement. |
| `SdfGpuRuntimeDecision.hpp`, `SdfGpuRuntimeSelector.*` | Direct-compressed vs predecoded dense runtime cost model (selector per template). |
| `SdfCompressedOctree.*` | Compressed document (templates + instances + config + stats), strict validation and world evaluation. |
| `SdfCompressionEngine.*` | Entry point (`compress`, `compressRegion`, `summarize`) for all modes including adaptive Hybrid region splitting and runtime plan stats. |
| `SdfCompressionEditor.*` | Copy-on-Write template editing and incremental dirty-region recompression. |
| `SdfCompressedSerializer.*` | Deterministic versioned `SDFCMP01` binary codec (v2, reads v1) with validation. |
| `SdfCompressionBenchmark*.*` | Repeatable CPU benchmark harness for all nine algorithms and nine synthetic scene families. |
| `gpu_types/` | 64/96/96/32-byte GPU table mirrors, 16-byte scene-root records and flat word packers (`SdfCompressedGpuTable`, `SdfCompressedGpuPacker`, `SdfCompressedSceneGpuPacker`); version 2 table with native new quantized/predictive encodings, compact structural topology and predecoded runtime mode. |

Shader-side counterparts: `shaders/types/SdfCompressionGpu.glsl`,
`shaders/ssbo/SdfCompressionTable.glsl`,
`shaders/includes/octree/SdfCompression.glsl`, the compile probe
`shaders/computation/octree/SdfCompressionProbe.comp` and the validation
compute shader `shaders/computation/octree/SdfCompressionValidation.comp`.

Notes:
- The compressed field/normal override is active in the compressed shader
  variants (`OCTREE_SDF_COMPRESSION`) during primary, shadow and indirect
  traversal; the shader library evaluates all native encodings (dense, linear
  and Morton, structural and compact structural, Fourier, low-rank with axis,
  sparse wavelet, sparse progressive residual layers, Lorenzo, BlockFloat,
  AdaptiveQuant, predecoded dense and exact original source trees), selects
  per-instance LODs and dispatches combined scene roots with conservative
  structural clamping. The original octree and `OctreeRaymarchNode` table remain
  the acceleration, material and exact-fallback source (and are authoritative
  for debug view 0).
- CPU persistent octree payload deduplication lives in the parent
  `src/geometry/octree/` folder (`OctreeNodePayloadPool`, owned by
  `OctreeAllocator`, separate from `ShapeSdfCache`); see the octree README/API.
- Per-scene selection is exposed by `SdfCompressionWidget`, persisted in scene
  bundle V7 with SCFG v2 and exported in the Blender sidecar v2. Analyzed
  documents are published to the active `Scene` by layer id, packed by
  `SdfCompressedSceneGpuPacker` in raymarch root order (per-template automatic
  direct/predecoded selection) and uploaded to `OctreeRaymarchRenderer`; scene
  loading retains the original octree streams as fallback.
- Remaining limitations: normals come from approximate finite differences of
  the reconstructed field, there is no automated cross-instance seam validation,
  and the GPU timing microbenchmark measures isolated compute evaluation with
  timestamp queries rather than end-to-end raymarch frame time.
