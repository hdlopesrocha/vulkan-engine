# `src/geometry/octree/compression/gpu_types/` API

- `SdfCompressedGpuHeader` (64 B): `magic`, `version`, `templateCount`, `instanceCount`, `lodCount`, `payloadWordCount`, `payloadOffsetWords`, `flags`, `errorBounds`, `reserved`.
- `SdfCompressedGpuTemplate` (96 B): `kind`, `encoding`, `payloadOffsetWords`, `payloadWordCount`, `lodOffset`, `lodCount`, `resolution`, `flags`, `errorBounds`, `evalInfo`, `extra`, `localBounds`.
- `SdfCompressedGpuLod` (32 B): `level`, `kind`, `payloadOffsetWords`, `payloadWordCount`, `maxSdfError`, `rmsSdfError`, `surfaceErrorEstimate`, `gpuEvalCost`.
- `SdfCompressedGpuInstance` (96 B): `templateId`, `lodLevel`, `brushIndex`, `textureType`, `position`, `scale`, `rotation`, `materialData`, `hsv`.
- `SdfCompressedGpuTable`: `header`, `templates`, `instances`, `lods`, `payload`; `bool valid() const`, `uint64_t memoryBytes() const`, `std::vector<uint32_t> serializeWords() const`.
- `SdfCompressedGpuPacker::pack(const SdfCompressedOctree&)` -> `SdfCompressedGpuTable` (encodings: 0 dense, 1 structural, 2 Fourier, 3 low-rank, 4 decoded dense fallback).
