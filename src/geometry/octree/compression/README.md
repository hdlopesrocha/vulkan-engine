# `src/geometry/octree/compression/` — Adaptive SDF octree compression

Vulkan-free, modular adaptive multi-representation compression for the octree
SDF world. See [`docs/advanced_sdf_compression.tex`](../../../../docs/advanced_sdf_compression.tex)
for the complete architecture, algorithms, status taxonomy, measurements and
limitations, and [`API.md`](API.md) for exact public signatures.

| File | Role |
|---|---|
| `SdfCompressionAlgorithm.*` | Algorithm selector enum/names (`Recursive`, `Symbol`, `Fourier`, `Wavelet`, `LowRank`, `Hybrid`). |
| `SdfCompressionPreset.*` | Quality/performance preset enum/names. |
| `SdfCompressionDebugView.*` | Debug visualization selector enum/names. |
| `SdfRepresentationKind.*` | Template payload kind enum/names. |
| `SdfCompressionConfig.*` | Per-scene settings: quality/error limits, algorithm parameters, optimizer weights, LOD policy and versioned stream codec. |
| `SdfCompressionStats.hpp` | Aggregate memory, node/instance/symbol counts, timing and error statistics. |
| `SdfErrorBounds.hpp` | Per-template/instance measured error and conservative metadata. |
| `SdfVolume.*` | Local normalized `[0,1]^3` SDF lattice with trilinear sampling and deterministic hash. |
| `SdfSourceNode.hpp`, `SdfSourceTree.*` | Octree snapshot tree (geometry + appearance) and local volume extraction/evaluation. |
| `SdfGeometryDescriptor.*` | Geometry descriptor for Symbol Dictionary bucketing. |
| `SdfSymbolDictionaryStats.hpp`, `SdfSymbolDictionary.*` | Descriptor-bucketed symbol matching, normalized comparison and reuse statistics. |
| `SdfStructuralNode.hpp`, `SdfGeometryTemplate.*` | Reusable placement-independent geometry templates (structural, symbol, Fourier, wavelet, low-rank, progressive, original fallback) with LODs and error bounds. |
| `SdfSpatialInstance.*` | Compact instance placement (position/rotation/scale), material overrides and conservative distance/normal transforms. |
| `SdfFourierModel.hpp`, `SdfFourierCompressor.*` | Sparse local 3D DCT-II Fourier representation, adaptive selection, suitability and modal evaluation. |
| `SdfWaveletModel.hpp`, `SdfWaveletCompressor.*` | Sparse multiresolution 3D Haar wavelet representation with progressive reconstruction. |
| `SdfLowRankModel.hpp`, `SdfLowRankCompressor.*` | Adaptive-rank matrix SVD factorization with direct factorized evaluation. |
| `SdfResidualLayer.hpp`, `SdfProgressiveModel.hpp`, `SdfProgressiveCompressor.*` | Progressive base + quantized sparse residual layers. |
| `SdfTemplateLod.hpp`, `SdfLodSelector.*` | LOD descriptors, projected screen-space selection, hysteresis and boundary consistency. |
| `SdfRecursiveCompressor.*` | Exact bottom-up structural deduplication DAG encoder/decoder. |
| `SdfErrorEvaluator.*` | Sampled max/RMS/surface-sensitive/normal/surface-displacement metrics, tolerance check and conservative stepping. |
| `SdfCompressionCandidate.hpp`, `SdfRateDistortionOptimizer.*` | Independent candidate cost/error/GPU-cost optimizer with minimum-savings enforcement. |
| `SdfCompressedOctree.*` | Compressed document (templates + instances + config + stats), validation and world evaluation. |
| `SdfCompressionEngine.*` | Entry point (`compress`, `compressRegion`, `summarize`) for all modes including adaptive Hybrid region splitting. |
| `SdfCompressionEditor.*` | Copy-on-Write template editing and incremental dirty-region recompression. |
| `SdfCompressedSerializer.*` | Deterministic versioned `SDFCMP01` binary codec with validation. |
| `SdfCompressionBenchmark*.*` | Repeatable CPU benchmark harness for all algorithms. |
| `gpu_types/` | 64/96/96/32-byte GPU table mirrors and flat word packer (`SdfCompressedGpuTable`, `SdfCompressedGpuPacker`). |

Shader-side counterparts: `shaders/types/SdfCompressionGpu.glsl`,
`shaders/ssbo/SdfCompressionTable.glsl`,
`shaders/includes/octree/SdfCompression.glsl` and the compile probe
`shaders/computation/octree/SdfCompressionProbe.comp`.

Notes:
- The original octree and `OctreeRaymarchNode` traversal remain the exact
  authoritative fallback; the compressed GPU shader library is experimental and
  not yet wired into the primary raymarch dispatch (see report limitations).
- Per-scene selection is exposed by `SdfCompressionWidget`, persisted in scene
  bundle V7 and exported in the Blender sidecar v2; scene loading retains the
  original octree streams as fallback.
