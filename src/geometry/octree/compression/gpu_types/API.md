# `src/geometry/octree/compression/gpu_types/` API

## `SdfCompressedGpuEncoding` (`SdfCompressedGpuEncoding.hpp`)
- `enum class SdfCompressedGpuEncoding : uint32_t { Dense=0, Structural=1, Fourier=2, LowRank=3, DecodedDense=4, Wavelet=5, Progressive=6, OriginalTree=7, Count=8 }`
- `const char* sdfCompressedGpuEncodingName(SdfCompressedGpuEncoding)`.

## Records
- `SdfCompressedGpuHeader` (64 B): `magic`, `version`, `templateCount`, `instanceCount`, `lodCount`, `payloadWordCount`, `payloadOffsetWords`, `flags`, `errorBounds`, `reserved`. Table version is 2. `flags` bits 0/1/2/3 = active / explicitLod / automaticLod / hysteresis; bits 8..15 = debugView. `reserved.x` = rootCount (uint bits), `reserved.y` = explicitLodLevel (uint bits), `reserved.z` = maxScreenSpaceError, `reserved.w` = lodHysteresisBand.
- `SdfCompressedGpuTemplate` (96 B): `kind`, `encoding`, `payloadOffsetWords`, `payloadWordCount`, `lodOffset`, `lodCount`, `resolution`, `flags`, `errorBounds`, `evalInfo`, `extra`, `localBounds`. `localBounds.xyz` = localMin, `extra.xyz` = localMax; `evalInfo` carries gpuEvalCost, Lipschitz bound and structural flag in `.w`.
- `SdfCompressedGpuLod` (32 B): `level`, `kind` (encoding), `payloadOffsetWords`, `payloadWordCount`, `maxSdfError`, `rmsSdfError`, `surfaceErrorEstimate`, `gpuEvalCost`.
- `SdfCompressedGpuInstance` (96 B): `templateId`, `lodLevel`, `brushIndex`, `textureType`, `position` (xyz + `w` sourceNode), `scale` (xyz + `w` hasMaterialOverride), `rotation` (normalized w,x,y,z), `materialData` (data.xy, shapeScale.xy), `hsv` (rgb + `w` shapeScale.z).
- `SdfCompressedGpuSceneRoot` (16 B, `SdfCompressedGpuSceneRoot.hpp`): `instanceBase`, `instanceCount`, `rootInstance`, `flags` (bit 0 compressed data present, bit 1 structural root).

## `SdfCompressedGpuTable` (`SdfCompressedGpuTable.hpp`)
- Fields: `header`, `templates`, `instances`, `lods`, `roots` (empty for a single-document probe table; populated by the scene packer), `payload`.
- `uint32_t expectedPayloadOffsetWords() const` — includes the scene-root records.
- `bool valid() const` — checks magic, nonzero version, counts, payload offset, template/LOD/instance/root ranges and encoding tags.
- `uint64_t memoryBytes() const`.
- `std::vector<uint32_t> serializeWords() const` — layout header, templates, instances, LODs, roots, payload; `payloadOffsetWords` includes the roots.

## Packing
- `static SdfCompressedGpuTable SdfCompressedGpuPacker::pack(const SdfCompressedOctree&)` — validates the document and packs version 2 native encodings: Structural (1), Dense (0), Fourier (2), LowRank (3), Wavelet (5), Progressive (6), OriginalTree (7), with DecodedDense (4) as the reconstruction fallback. No Wavelet/Progressive dense fallback remains.
- `static SdfCompressedGpuTable SdfCompressedSceneGpuPacker::pack(const std::vector<const SdfCompressedOctree*>& documents, const std::vector<uint32_t>& rootIndices, uint32_t rootCount, const SdfCompressionConfig& config)` — merges per-layer documents into one scene table keyed by renderer root index: sparse `roots` records (present/structural flags), template/LOD/payload offset rebasing, structural child template-id remapping, header flags bits 0..3 (active/explicitLod/automaticLod/hysteresis), bits 8..15 debugView, and `reserved` rootCount/explicitLodLevel/maxScreenSpaceError/hysteresisBand.
