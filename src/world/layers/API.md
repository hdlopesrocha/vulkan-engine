# `src/world/layers/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `Layer.hpp` | `Octree`, `LayerFoliage`, `Layer` |
| `LayerImpostor.hpp` | `LayerImpostor` |
| `LayerImpostorAtlas.hpp` | `LayerImpostorAtlas` |
| `LayerImpostorInstance.hpp` | `LayerImpostorInstance` |
| `LayerRendererType.hpp` | `LayerRendererType` |

### `SdfModelImpostor` (`SdfModelImpostor.hpp`)

- `std::shared_ptr<const LayerImpostorAtlas> bakeSdfModelImpostorAtlas(const SignedDistanceFunction& function, const glm::vec3& boundsMin, const glm::vec3& boundsMax, const glm::vec3& linearAlbedo, uint32_t seed = 0, uint32_t maxSteps = 56, float surfaceEpsilon = 0.004f, uint32_t tileResolution = 128)` — generic CPU orthographic SDF sphere-tracer filling the shared `LayerImpostor` 12x4 / 256 px colour atlas (premultiplied linear albedo and zero foliage mask for solid models, complete mip chain) and 128 px shading atlas (octahedral model-space normals, baked AO). `boundsMin`/`boundsMax` define the model-space framing box and canonical height/width; `linearAlbedo` supplies the unlit base colour; `tileResolution` trades bake time for detail while the atlas ABI stays fixed (the 128 px shading tile size). Deterministic for the same field, bounds and seed; the baker uses a bounded internal worker pool (up to 4).
