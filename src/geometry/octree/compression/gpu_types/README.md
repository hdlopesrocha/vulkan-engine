# `src/geometry/octree/compression/gpu_types/`

Flat GPU mirrors and packers for the compressed SDF table bound at set 2
binding 2 of the octree raymarch renderer (see
[`../README.md`](../README.md), [`API.md`](API.md) and the architecture report).

| File | Role |
|---|---|
| `SdfCompressedGpuEncoding.hpp` | Payload encoding tag enum/names (`Dense=0`, `Structural=1`, `Fourier=2`, `LowRank=3`, `DecodedDense=4`, `Wavelet=5`, `Progressive=6`, `OriginalTree=7`). |
| `SdfCompressedGpuHeader.hpp` | 64-byte table header (magic, version 2, counts, payload offset, error bounds, flags and `reserved` runtime LOD metadata). |
| `SdfCompressedGpuTemplate.hpp` | 96-byte template record (kind, encoding, payload/lod offsets, resolution, bounds `localMin`/`localMax` in xyz of `localBounds`/`extra`). |
| `SdfCompressedGpuLod.hpp` | 32-byte LOD descriptor record (level, encoding kind, payload slice, errors, GPU cost). |
| `SdfCompressedGpuInstance.hpp` | 96-byte spatial instance (template id, transform, material override, LOD, source metadata in spare `w` channels). |
| `SdfCompressedGpuSceneRoot.hpp` | 16-byte per-renderer-root scene record (`instanceBase`, `instanceCount`, `rootInstance`, `flags`: bit 0 compressed data present, bit 1 structural root). |
| `SdfCompressedGpuTable.hpp/.cpp` | Host table vectors (header, templates, instances, LODs, scene roots, payload), `expectedPayloadOffsetWords()`, `valid()` and deterministic flat word-buffer serializer. |
| `SdfCompressedGpuPacker.hpp/.cpp` | CPU document -> flat GPU payload encoder with native Structural/Dense/Fourier/LowRank/Wavelet/Progressive/OriginalTree encodings (DecodedDense fallback). |
| `SdfCompressedSceneGpuPacker.hpp/.cpp` | Merges per-layer documents into one scene table: sparse root records in renderer root order, template/LOD/payload offset rebasing, structural child template-id remapping and header LOD/debug metadata. |

Layout and metadata: the flat word buffer is header, templates, instances, LODs,
scene roots, then payload. Header flags bits 0/1/2/3 are active, explicit LOD,
automatic LOD and hysteresis; bits 8..15 carry the debug view selector.
`reserved.x` holds the root count as uint bits, `reserved.y` the explicit LOD
level as uint bits, `reserved.z` `maxScreenSpaceError` and `reserved.w`
`lodHysteresisBand`.

Mirrors: `shaders/types/SdfCompressionGpu.glsl`,
`shaders/ssbo/SdfCompressionTable.glsl`,
`shaders/includes/octree/SdfCompression.glsl`. The compressed shader variants
(`OCTREE_SDF_COMPRESSION`) override field/normal evaluation during
primary/shadow/indirect traversal while the original node table remains the
acceleration, material and exact-fallback source; the uncompressed variants
never read this table (a zeroed 64-byte header dummy is bound instead).
