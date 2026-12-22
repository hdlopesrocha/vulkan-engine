# `src/geometry/octree/compression/` API

All types are in the global namespace and Vulkan-free except the GPU table
packing helpers.

## Enums

- `enum class SdfCompressionAlgorithm : uint32_t { Recursive=0, Symbol, Fourier, Wavelet, LowRank, Hybrid, Lorenzo, BlockFloat, AdaptiveQuant, Count }`; `sdfCompressionAlgorithmName()`.
- `enum class SdfCompressionPreset : uint32_t { MaximumQuality=0, Balanced, MaximumCompression, MaximumPerformance, Custom, Count }`; `sdfCompressionPresetName()`.
- `enum class SdfCompressionDebugView : uint32_t { OriginalOctree=0, CompressedOctree, SharedTemplates, SpatialInstances, SymbolDictionary, FourierReconstruction, WaveletReconstruction, LowRankReconstruction, ResidualLayers, LodLevel, ApproximationError, RuntimeStrategy, QuantizationResidual, Count }`; `sdfCompressionDebugViewName()`.
- `enum class SdfRepresentationKind : uint32_t { Original=0, Structural, Symbol, Fourier, Wavelet, LowRank, Progressive, Lorenzo, BlockFloat, AdaptiveQuant, Count }`; `sdfRepresentationKindName()`.
- `enum class SdfGpuRuntimeStrategy : uint32_t { Auto=0, DirectCompressed, Predecoded, Count }`; `sdfGpuRuntimeStrategyName()`.

## `SdfCompressionConfig` (`SdfCompressionConfig.hpp`)
Per-scene selection and quality policy fields: `enabled`, `algorithm`, `preset`,
`maxSdfError`, `maxSurfaceDisplacement`, `maxNormalDeviationDegrees`,
`rmsErrorThreshold`, `samplingDensity`, `maxCompressionDepth`,
`fourierMaxFrequency`, `fourierMaxTerms`, `waveletLevels`, `waveletThreshold`,
`waveletPruneRedundant`, `lowRankMaxRank`, `lowRankTolerance`,
`lowRankOrientationSearch`, `symbolTolerance`, `adaptiveQuantBits`,
`bfpBlockSize`, `bfpMantissaBits`, `enableLorenzo`, `enableBlockFloat`,
`enableAdaptiveQuant`, `minSavingsRatio`, `qualityWeightLambda`,
`performanceWeightMu`, `memoryAccessWeight`, `gpuCostNormalization`,
`allowExplicitMethodNoSavings`, `keepOriginalFallback`, `gpuRuntimeStrategy`,
`predecodeResolution`, `compactStructuralTopology`, `mortonDenseLayout`,
`lodLevels`, `automaticLod`, `maxScreenSpaceError`, `lodHysteresis`,
`lodHysteresisBand`, `explicitLod`, `explicitLodLevel`, `debugView`.
- `void applyPreset(SdfCompressionPreset)`
- `void sanitize()`, `bool valid() const`, `operator==` / `operator!=`
- `void write(std::ostream&) const`, `bool read(std::istream&)` — versioned `SCFG` block used by scene bundle V7 (writes version 2 including all new fields; reads v1 blocks with safe defaults for new fields).

## Data / algorithms
- `class SdfVolume`: `SdfVolume(int resolution, float fill = 0)`, `resolution()`, `valid()`, `sampleCount()`, `memoryBytes()`, `at()`, `sample(glm::vec3)`, `fill()`, `resampleFrom()`, `maxAbsFinite()`, `hasSurface()`, `deterministicHash()`.
- `class SdfSourceTree`: `nodes`, `nodeCubes`, `rootCube`, `rootIndex`; `fromOctree(const Octree&)`, `refreshCubes()`, `evaluate()`, `extractVolume()`, `extractVolumeInCube()`, `subtreeBytes()`, `subtreeNodeCount()`, `surfaceNodeCount()`.
- `class SdfSymbolDictionary`: `clear()`, `addSymbol()`, `findBest()`, `recordUse()`, `invalidateStats()`, `stats()`, `symbolCount()`, `symbols()`, `descriptors()`, `instancesFor()`, `static geometriesMatch()`.
- `class SdfFourierCompressor`: `static encode(const SdfVolume&, const SdfCompressionConfig&)`, `reconstruct(const SdfFourierModel&)`, `evaluate(const SdfFourierModel&, glm::vec3)`, `suitability(const SdfVolume&)`, `memoryBytes()`. Encode uses incremental separable basis accumulation (O(n^3) per selected term) instead of rebuilding a full inverse DCT for each prefix.
- `class SdfWaveletCompressor`: `encode`, `reconstruct(model, maxDetailLevel=-1)`, `evaluate(model, local, maxDetailLevel=-1)`, `maxDetailLevel`, `memoryBytes`; encode supports redundant-detail binary-search pruning (`config.waveletPruneRedundant`) while preserving max/RMS targets.
- `class SdfLowRankModel`: `gridResolution`, `rank`, `axis` (0=X vs YZ, 1=Y vs XZ, 2=Z vs XY), `left`, `right`.
- `class SdfLowRankCompressor`: `encode` (optional multi-axis unfolding orientation search via `config.lowRankOrientationSearch`), `reconstruct`, `evaluate`, `memoryBytes`.
- `class SdfProgressiveCompressor`: `encode(volume, baseResolution, levels, maxError)`, `reconstruct(model, maxLevel)`, `evaluate(model, local, maxLevel)`, `maxLevel`, `memoryBytes`.
- `class SdfRecursiveCompressor`: `static encode(const SdfSourceTree&, const SdfCompressionConfig&)`, `static decode(const SdfCompressedOctree&, SdfSourceTree&)`, `static structuralHash()`, `static geometryEqual()`.
- `struct SdfLorenzoModel` (`gridResolution`, `base`, `quantum`, `residuals` int16 lattice) and `class SdfLorenzoCompressor`: `encode` (capped at 8^3 direct lattice), `reconstruct`, `evaluate`, `decodeLattice`, `memoryBytes`.
- `struct SdfBlockFloatingPointModel` (`gridResolution`, `blockSize`, `mantissaBits` 8/16, `blockScales`, `mantissa8`/`mantissa16`) and `class SdfBlockFloatingPointCompressor`: `encode` (auto 8→16-bit mantissa selection or explicit config), `reconstruct`, `evaluate`, `memoryBytes`.
- `struct SdfAdaptiveQuantizedModel` (`gridResolution`, `bits` 4..16, `minValue`, `step`, bit-packed `packed`) and `class SdfAdaptiveQuantizedCompressor`: `encode` (auto minimal bit width or explicit `adaptiveQuantBits`), `reconstruct`, `evaluate`, `decodeCode`, `memoryBytes`.

## Geometry / document / optimization
- `class SdfGeometryTemplate`: `id`, `version`, `kind`, `localMin/localMax`, structural/original/canonical/Fourier/wavelet/lowRank/progressive/lorenzo/blockFloat/adaptiveQuant payloads, `lods`, `errorBounds`, `descriptor`, `structuralHash`, `geometrySignature`, `methodId`, `gpuEvalCost`, `encodedBytes`; `valid()`, `memoryBytes()`, `payloadBytes()`, `evaluateLocal(local, lodLevel=-1)`, `reconstructVolume(resolution, lodLevel=-1)`.
- `struct SdfSpatialInstance`: `id`, `templateId`, `position`, `scale`, `rotation`, material override fields, `shapeScale`, `sourceNode`, `lodLevel`, `metadata`, `errorBounds`; `localToWorld()`, `worldToLocal()`, `conservativeWorldDistance()`, `worldNormalFromLocal()`, `minimumScale()`, `maximumScale()`.
- `class SdfCompressedOctree`: `formatVersion`, `rootTemplate`, `rootInstance`, `templates`, `instances`, `config`, `stats`; `empty()`, `memoryBytes()`, `payloadBytes()`, `validate(string*)` (validates new model payloads, error bounds and finite metadata), `templateById()`, `addTemplate()`, `addInstance()`, `evaluate(world, lodLevel=-1)`, `evaluateInstance()`, `findRegionInstance()`, `reconstructRegion()`, `geometryHash()`.
- `class SdfErrorEvaluator`: `static evaluate(original, reconstructed, config, characteristicScale=1)` (deterministic grid + adaptive + 64 hash probes, finite/dominating conservative bounds), `static withinTolerance(bounds, config)` (validates finite non-negative bounds, Lipschitz ≥1 and conservative error ≥ max error), `static estimateLipschitz()`, `static conservativeStep(approx, error, lipschitz)`.
- `class SdfRateDistortionOptimizer`: `static regionAnalysisComplexity()`, `withinErrorLimits()`, `normalizedDistortion()`, `evaluationCost()`, `memoryAccessCost()`, `score()` (`C = (gpuEvalCost + memoryAccessWeight * memoryAccessCost) / gpuCostNormalization`), `select()`.
- `struct SdfCompressionCandidate`: includes `gpuEvalCost` and `memoryAccessCost`.
- `class SdfGpuRuntimeSelector`: `static SdfGpuRuntimeDecision decide(const SdfGeometryTemplate&, const SdfCompressionConfig&)` — cost-based direct vs predecoded choice (structural DAG always direct; automatic 75% margin over dense trilinear cost).
- `struct SdfGpuRuntimeDecision`: `predecoded`, `predecodeResolution`, `directEvalCost`, `predecodedEvalCost`, `directMemoryAccessCost`, `directBytes`, `predecodedBytes`.
- `class SdfCompressionEngine`: `static compress(const SdfSourceTree&, const SdfCompressionConfig&)`, `static compress(const Octree&, const SdfCompressionConfig&)`, `static compressRegion(const SdfSourceTree&, int32_t nodeIndex, const SdfCompressionConfig&)`, `static summarize(const SdfCompressedOctree&)`.
- `class SdfCompressionEditor`: `static referenceCount()`, `detachInstanceTemplate()`, `updateInstanceTemplate()`, `recompressRegion()`, `compactTemplates()`.
- `class SdfCompressedSerializer`: `kVersion = 2`, `magic()`, `serialize()`, `deserialize()`, `save()`, `load()`; `SDFCMP01` v2 appends LowRank axis and Lorenzo/BlockFloat/AdaptiveQuant model payloads; v1 documents remain readable.
- `struct SdfLodBlend` (`SdfLodBlend.hpp`): `int coarseLevel = -1`, `int fineLevel = -1`, `float coarseWeight = 0.0f`, `bool blended() const` (true only for distinct valid levels with weight strictly inside `(1e-5, 1-1e-5)`).
- `class SdfLodSelector`: `static projectedPixelError()`, `select()`, `boundaryConsistent()`, `selectCostAware(lods, distance, screenHeight, fovYDegrees, instanceScale, maxScreenSpaceError, costWeight, currentLod=0, hysteresis=false, hysteresisBand=0.15)`, `selectBlend(lods, distance, screenHeight, fovYDegrees, instanceScale, maxScreenSpaceError)` — returns adjacent coarse/fine levels and a smoothstep `coarseWeight` spanning their projected-error gap for continuous N/N+1 transitions.`
- `class SdfCompressionBenchmark`: `makeSyntheticSourceTree(depth)`, `makeSceneSourceTree(scene, depth)`, `sceneNames()`, `runOnSource()`, `runSynthetic(depth)`, `runScene(scene, depth)`, `runAllScenes(depth)`, `formatTable()`; scenes cover smooth, planes, hills, cliffs/caves/tunnels, spheres, multiprimitive, highfreq, sparse and repetitive fields.
- `SdfCompressionStats`: includes new region counters (`lorenzoRegions`, `blockFloatRegions`, `adaptiveQuantRegions`), timings (`lorenzoTimeMs`, `blockFloatTimeMs`, `adaptiveQuantTimeMs`), and runtime plan counters (`runtimeDirectTemplates`, `runtimePredecodedTemplates`).

## GPU packing (`gpu_types/`)
- `enum class SdfCompressedGpuEncoding : uint32_t { Dense=0, Structural=1, Fourier=2, LowRank=3, DecodedDense=4, Wavelet=5, Progressive=6, OriginalTree=7, Lorenzo=8, BlockFloat=9, AdaptiveQuant=10, CompactStructural=11, PredecodedDense=12, Count=13 }`; `sdfCompressedGpuEncodingName()`.
- `struct SdfCompressedGpuHeader` (64 B), `SdfCompressedGpuTemplate` (96 B; `flags` bit0 Morton dense order, bit1 predecoded dense), `SdfCompressedGpuInstance` (96 B), `SdfCompressedGpuLod` (32 B), `struct SdfCompressedGpuSceneRoot` (16 B: `instanceBase`, `instanceCount`, `rootInstance`, `flags` bit 0 present / bit 1 structural root).
- `struct SdfCompressedGpuTable`: `header`, `templates`, `instances`, `lods`, `roots`, `payload`; `expectedPayloadOffsetWords()` includes roots, `valid()` includes roots, `serializeWords()` appends roots after LODs and before payload; table version 2.
- `class SdfCompressedGpuPacker`: `static SdfCompressedGpuTable pack(const SdfCompressedOctree&)` and `pack(const SdfCompressedOctree&, const SdfCompressionConfig&)` — native encodings (Dense/Structural/CompactStructural/Fourier/LowRank/Wavelet/Progressive/OriginalTree/Lorenzo/BlockFloat/AdaptiveQuant), automatic or explicit runtime predecode to PredecodedDense, Morton dense layout flag, compact structural payloads, DecodedDense fallback.
- `class SdfCompressedSceneGpuPacker`: `static SdfCompressedGpuTable pack(const std::vector<const SdfCompressedOctree*>& documents, const std::vector<uint32_t>& rootIndices, uint32_t rootCount, const SdfCompressionConfig& config)` — sparse root records, template/LOD/payload offset rebasing, structural and compact-structural child template-id remapping, header flags (active/explicitLod/automaticLod/hysteresis/debugView) and `reserved` (rootCount, explicitLodLevel, maxScreenSpaceError, hysteresisBand) metadata.
