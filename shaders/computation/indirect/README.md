# `shaders/computation/indirect/`

Single compute pass that compacts the solid chunk draw list into indirect draw commands for the current view. Invocations cover four index ranges in one dispatch: terrain entries, SDF debug cubes, mesh bounding boxes and vegetation chunks. Each candidate is frustum-tested against planes extracted once per workgroup, terrain entries additionally pass through the hierarchical LoD gate, and survivors are appended to their own output stream. Consumed by [`src/render/passes/indirect/IndirectRenderer.cpp`](../../../vulkan/renderer/indirect/IndirectRenderer.cpp).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `IndirectRenderer.comp` | Culling/compaction pass, `local_size_x = 64`. Reads input `DrawCmd`s (binding 0), per-entry bounds and LoD meta (binding 2) and the vegetation chunk table (binding 9); writes solid commands/count, chosen-LoD stamps, vegetation impostor and blade-tuft streams, SDF and bbox streams, and cascades 0-2 with their counts. Uses the shared `DrawCmd` layout from [`../../ssbo/DrawCmd.glsl`](../../ssbo/DrawCmd.glsl). |

## Notes

- Entries with `cellSize <= 0` have no LoD data and are always kept; the parent cell of a gated entry is derived from the tree root lattice.
- Input indices cover four ranges in one dispatch: terrain entries first, then SDF debug cubes, then mesh bounding boxes, then vegetation chunks; each writes to its own output stream so buffers with different vertex layouts never mix.
- `VEG_BLADE_INDEX_COUNT` (36) must match `RendererUtils::kBladeIndicesPerTuft` and the blade tuft VBO/IBO used by [`src/render/passes/vegetation/`](../../../vulkan/renderer/vegetation/).
- Cascade output uses `firstInstance = draw entry index`, so the shadow draw reconstructs the mesh through the same instance buffer as the main pass.
