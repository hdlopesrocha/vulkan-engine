# `src/geometry/procedural/` API

Public contracts live in their owning headers:

| Header | Public types / functions |
|---|---|
| `ProceduralSdfGraph.hpp` | `ProceduralSdfGraph` |
| `ProceduralSdfNodeOp.hpp` | Node operator catalogue/descriptors |
| `ProceduralSdfGraphValidation.hpp` | Graph validation results and validators |
| `ProceduralTextureCatalog.hpp`, `ProceduralTextureFamily.hpp` | Texture catalogue/family queries |
| `ProceduralTextureSettings.hpp`, `ProceduralSdfBounds.hpp` | Packed procedural settings and bound helpers |
| `ProceduralSdfGraphGpuPack.hpp` | Deterministic graph GPU packing |
| `ProceduralTextureStudioCatalog.hpp`, `ProceduralCompositionTechnique.hpp` | Studio definitions and composition techniques |
| `ProceduralTextureSourceMetrics.hpp` | Source metric tables |
| `gpu_types/*.hpp` | statically asserted std430 GPU mirrors |
| `lab/LabGpuPack.hpp`, `lab/ProceduralTextureLabState.hpp` | Lab state and GPU table packing |
