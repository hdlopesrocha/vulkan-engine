# `src/geometry/octree/compression/gpu_types/`

Flat GPU mirrors and packer for the experimental compressed SDF table (see
[`../README.md`](../README.md) and the architecture report).

| File | Role |
|---|---|
| `SdfCompressedGpuHeader.hpp` | 64-byte table header (counts, payload offset, scene error bounds). |
| `SdfCompressedGpuTemplate.hpp` | 96-byte template record (kind, encoding, payload/lod offsets, resolution, bounds). |
| `SdfCompressedGpuLod.hpp` | 32-byte LOD descriptor record. |
| `SdfCompressedGpuInstance.hpp` | 96-byte spatial instance (template id, transform, material override, LOD). |
| `SdfCompressedGpuTable.hpp/.cpp` | Host table vectors and deterministic flat word-buffer serializer. |
| `SdfCompressedGpuPacker.hpp/.cpp` | CPU document -> flat GPU payload encoder (structural/dense/Fourier/low-rank native, wavelet/progressive dense fallback). |

Mirrors: `shaders/types/SdfCompressionGpu.glsl`,
`shaders/ssbo/SdfCompressionTable.glsl`,
`shaders/includes/octree/SdfCompression.glsl`. The primary raymarch traversal
still uses the original octree table; this GPU representation is experimental.
