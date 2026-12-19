# `src/geometry/octree/compression/` API

All types are in the global namespace and Vulkan-free except the GPU table
packing helpers.

## Enums

- `enum class SdfCompressionAlgorithm : uint32_t { Recursive=0, Symbol, Fourier, Wavelet, LowRank, Hybrid, Count }`; `sdfCompressionAlgorithmName()`.
- `enum class SdfCompressionPreset : uint32_t { MaximumQuality=0, Balanced, MaximumCompression, MaximumPerformance, Custom, Count }`; `sdfCompressionPresetName()`.
- `enum class SdfCompressionDebugView : uint32_t { OriginalOctree=0, CompressedOctree, SharedTemplates, SpatialInstances, SymbolDictionary, FourierReconstruction, WaveletReconstruction, LowRankReconstruction, ResidualLayers, LodLevel, ApproximationError, Count }`; `sdfCompressionDebugViewName()`.
- `enum class SdfRepresentationKind : uint32_t { Original=0, Structural, Symbol, Fourier, Wavelet, LowRank, Progressive, Count }`; `sdfRepresentationKindName()`.

## `SdfCompressionConfig` (`SdfCompressionConfig.hpp`)
Per-scene selection and quality policy fields: `enabled`, `algorithm`, `preset`,
`maxSdfError`, `maxSurfaceDisplacement`, `maxNormalDeviationDegrees`,
`rmsErrorThreshold`, `samplingDensity`, `maxCompressionDepth`,
`fourierMaxFrequency`, `fourierMaxTerms`, `waveletLevels`, `waveletThreshold`,
`lowRankMaxRank`, `lowRankTolerance`, `symbolTolerance`, `minSavingsRatio`,
`qualityWeightLambda`, `performanceWeightMu`, `gpuCostNormalization`,
`allowExplicitMethodNoSavings`, `keepOriginalFallback`, `lodLevels`,
`automaticLod`, `maxScreenSpaceError`, `lodHysteresis`, `lodHysteresisBand`,
`explicitLod`, `explicitLodLevel`, `debugView`.
- `void applyPreset(SdfCompressionPreset)`
- `void sanitize()`, `bool valid() const`, `operator==` / `operator!=`
- `void write(std::ostream&) const`, `bool read(std::istream&)` — versioned `SCFG` block used by scene bundle V7.

## Data / algorithms
- `class SdfVolume`: `SdfVolume(int resolution, float fill = 0)`, `resolution()`, `valid()`, `sampleCount()`, `memoryBytes()`, `at()`, `sample(glm::vec3)`, `fill()`, `resampleFrom()`, `maxAbsFinite()`, `hasSurface()`, `deterministicHash()`.
- `class SdfSourceTree`: `nodes`, `nodeCubes`, `rootCube`, `rootIndex`; `fromOctree(const Octree&)`, `refreshCubes()`, `evaluate()`, `extractVolume()`, `extractVolumeInCube()`, `subtreeBytes()`, `subtreeNodeCount()`, `surfaceNodeCount()`.
- `class SdfSymbolDictionary`: `clear()`, `addSymbol()`, `findBest()`, `recordUse()`, `invalidateStats()`, `stats()`, `symbolCount()`, `symbols()`, `descriptors()`, `instancesFor()`, `static geometriesMatch()`.
- `class SdfFourierCompressor`: `static encode(const SdfVolume&, const SdfCompressionConfig&)`, `reconstruct(const SdfFourierModel&)`, `evaluate(const SdfFourierModel&, glm::vec3)`, `suitability(const SdfVolume&)`, `memoryBytes()`.
- `class SdfWaveletCompressor`: `encode`, `reconstruct(model, maxDetailLevel=-1)`, `evaluate(model, local, maxDetailLevel=-1)`, `maxDetailLevel`, `memoryBytes`.
- `class SdfLowRankCompressor`: `encode`, `reconstruct`, `evaluate`, `memoryBytes`.
- `class SdfProgressiveCompressor`: `encode(volume, baseResolution, levels, maxError)`, `reconstruct(model, maxLevel)`, `evaluate(model, local, maxLevel)`, `maxLevel`, `memoryBytes`.
- `class SdfRecursiveCompressor`: `static encode(const SdfSourceTree&, const SdfCompressionConfig&)`, `static decode(const SdfCompressedOctree&, SdfSourceTree&)`, `static structuralHash()`, `static geometryEqual()`.

## Geometry / document / optimization
- `class SdfGeometryTemplate`: `id`, `version`, `kind`, `localMin/localMax`, structural/original/canonical/Fourier/wavelet/lowRrank/progressive payloads, `lods`, `errorBounds`, `descriptor`, `structuralHash`, `geometrySignature`, `methodId`, `gpuEvalCost`, `encodedBytes`; `valid()`, `memoryBytes()`, `payloadBytes()`, `evaluateLocal(local, lodLevel=-1)`, `reconstructVolume(resolution, lodLevel=-1)`.
- `struct SdfSpatialInstance`: `id`, `templateId`, `position`, `scale`, `rotation`, material override fields, `shapeScale`, `sourceNode`, `lodLevel`, `metadata`, `errorBounds`; `localToWorld()`, `worldToLocal()`, `conservativeWorldDistance()`, `worldNormalFromLocal()`, `minimumScale()`, `maximumScale()`.
- `class SdfCompressedOctree`: `formatVersion`, `rootTemplate`, `rootInstance`, `templates`, `instances`, `config`, `stats`; `empty()`, `memoryBytes()`, `payloadBytes()`, `validate(string*)`, `templateById()`, `addTemplate()`, `addInstance()`, `evaluate(world, lodLevel=-1)`, `evaluateInstance()`, `findRegionInstance()`, `reconstructRegion()`, `geometryHash()`.
- `class SdfErrorEvaluator`: `static evaluate(original, reconstructed, config, characteristicScale=1)`, `static withinTolerance(bounds, config)`, `static estimateLipschitz()`, `static conservativeStep(approx, error, lipschitz)`.
- `class SdfRateDistortionOptimizer`: `static regionAnalysisComplexity()`, `withinErrorLimits()`, `normalizedDistortion()`, `evaluationCost()`, `score()`, `select()`.
- `class SdfCompressionEngine`: `static compress(const SdfSourceTree&, const SdfCompressionConfig&)`, `static compress(const Octree&, const SdfCompressionConfig&)`, `static compressRegion(const SdfSourceTree&, int32_t nodeIndex, const SdfCompressionConfig&)`, `static summarize(const SdfCompressedOctree&)`.
- `class SdfCompressionEditor`: `static referenceCount()`, `detachInstanceTemplate()`, `updateInstanceTemplate()`, `recompressRegion()`, `compactTemplates()`.
- `class SdfCompressedSerializer`: `kVersion`, `magic()`, `serialize()`, `deserialize()`, `save()`, `load()`.
- `class SdfLodSelector`: `static projectedPixelError()`, `select()`, `boundaryConsistent()`.
- `class SdfCompressionBenchmark`: `makeSyntheticSourceTree()`, `runOnSource()`, `runSynthetic()`, `formatTable()`.

## GPU packing (`gpu_types/`)
- `enum class SdfCompressedGpuEncoding : uint32_t { Dense=0, Structural=1, Fourier=2, LowRank=3, DecodedDense=4, Wavelet=5, Progressive=6, OriginalTree=7, Count=8 }`; `sdfCompressedGpuEncodingName()`.
- `struct SdfCompressedGpuHeader` (64 B), `SdfCompressedGpuTemplate` (96 B), `SdfCompressedGpuInstance` (96 B), `SdfCompressedGpuLod` (32 B), `struct SdfCompressedGpuSceneRoot` (16 B: `instanceBase`, `instanceCount`, `rootInstance`, `flags` bit 0 present / bit 1 structural root).
- `struct SdfCompressedGpuTable`: `header`, `templates`, `instances`, `lods`, `roots`, `payload`; `expectedPayloadOffsetWords()` includes roots, `valid()` includes roots, `serializeWords()` appends roots after LODs and before payload; table version 2.
- `class SdfCompressedGpuPacker`: `static SdfCompressedGpuTable pack(const SdfCompressedOctree&)` — native Structural/Dense/Fourier/LowRank/Wavelet/Progressive/OriginalTree payloads (DecodedDense fallback).
- `class SdfCompressedSceneGpuPacker`: `static SdfCompressedGpuTable pack(const std::vector<const SdfCompressedOctree*>& documents, const std::vector<uint32_t>& rootIndices, uint32_t rootCount, const SdfCompressionConfig& config)` — sparse root records, template/LOD/payload offset rebasing, structural child template-id remapping, header flags (active/explicitLod/automaticLod/hysteresis/debugView) and `reserved` (rootCount, explicitLodLevel, maxScreenSpaceError, hysteresisBand) metadata.
