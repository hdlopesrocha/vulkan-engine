# `shaders/computation/brush/` API

## `CompositeBrushEvaluate.comp`

- Entry point: `main`; local size 64 × 1 × 1.
- Set 0, `std430`: binding 0 `readonly vec4 positions[]` (xyz = world sample point); binding 1 `writeonly float distances[]`.
- Set 1: the shared brush descriptor set — binding 0 `BrushSdfBlock` (std140 UBO), bindings 1..3 the compiled instruction/parameter/primitive buffers (see [`../../includes/brush/API.md`](../../includes/brush/API.md)).
- Push constants (16 B): `uint count`, then three reserved words.
- Dispatch: `ceil(count / 64)` workgroups, one distance per position.
- Reads the instruction count and result slot from `BrushSdfBlock::xComposite`; calls `compositeBrushDistance(vec3)`.

Host side: [`services/CompositeBrushCompute.hpp`](../../../services/CompositeBrushCompute.hpp).
