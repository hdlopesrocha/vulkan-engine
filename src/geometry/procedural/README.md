# `src/geometry/procedural/`

CPU-side procedural SDF/material data: graph definitions and validation,
node operators, catalogue/family tables, source metrics, studio presets,
quality tiers, settings, packed GPU layout mirrors and the Procedural Texture
Lab state (`lab/`). No Vulkan calls live here; GPU dispatch lives in
`src/render/gpu/resources/procedural/` and `src/app/controllers/ProceduralTextureLabGpu`.

**API reference:** [API.md](API.md)

## Layout

| Path | Contents |
|---|---|
| `ProceduralSdfGraph*`, `ProceduralSdfNodeOp*`, `ProceduralSdfGraphValidation*`, `ProceduralSdfGraphCompiler*` | Graph model, node operator definitions and validation, plus the CPU compiler (`compileProceduralSdfGraphProgram()`): validation, backward dependency pruning of dead/disabled nodes, node/input/output compaction and deterministic packing into `ProceduralSdfGraphGpu` (`ProceduralSdfGraphCompileStats`). Used by `lab/LabGpuPack.cpp` for definition and entry graphs with raw-pack fallback; no constant folding or shader specialization. |
| `ProceduralTextureDocument*`, `ProceduralTextureEntry.hpp` | Versioned `.vkprocedural` document (`assets/materials/scene.vkprocedural`): catalogue identity and **all** `ProceduralTextureSettings` variables for the 113 bases, validated JSON, atomic save/load, cached `builtin()`, path resolution. |
| `ProceduralTextureCatalog*`, `ProceduralTextureFamily*`, `ProceduralTextureQuality*`, `ProceduralTextureSource*` | Texture-pack catalogue (loaded from `.vkprocedural` with the compiled table as fallback), families, quality tiers, reference maps and source metrics. |
| `ProceduralTextureStudio*`, `ProceduralCompositionTechnique*` | Authored studio definitions/catalogue and composition techniques. |
| `ProceduralTextureSettings*`, `ProceduralSdfBounds*`, `ProceduralSdfGraphGpuPack*` | Packed settings, bounds helpers and deterministic GPU packing. |
| `gpu_types/` | std430 layout mirrors shared with shaders. |
| `lab/` | `ProceduralTextureLabState`, presets, composition math, distribution/noise/shape settings and `LabGpuPack`. |
