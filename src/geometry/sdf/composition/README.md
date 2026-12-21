# Composite SDF brushes (`src/geometry/sdf/composition/`)

Recursive, editable SDF brush compositions and their compiled GPU form.

The CPU composition is the **single source of truth**. The linear GPU program
is generated from it, cached by revision, and never edited independently.
Design notes: [`../../docs/specs/composite_brush.md`](../../docs/specs/composite_brush.md).
Signature reference: [`API.md`](API.md).

| File | Role |
|---|---|
| `CompositeOperationType.hpp` | Operation ids (union, intersection, subtraction, smooth variants and linear Blend), shared with the GLSL combinators |
| `UnionParameters.hpp`, `IntersectionParameters.hpp`, `SubtractionParameters.hpp`, `SmoothOperationParameters.hpp`, `BlendParameters.hpp` | Dedicated per-operation parameter structures |
| `BrushOperand.hpp` | Index-based reference to a primitive or an operation |
| `CompositePrimitive.hpp` / `.cpp` | Existing brush parameters; conversion to/from `BrushEntry` |
| `OperationNode.hpp` | One operation: type, own parameter variant, operand list, revision |
| `CompositeBrush.hpp` / `.cpp` | Authoritative arenas, root reference, mutation and revision tracking |
| `BrushPrimitiveFactory.hpp` | Dispatches to the existing `*DistanceFunction` classes (including `PrismDistanceFunction` for sdfType 12) and the sweep wrapper |
| `BrushSdfFunctionBundle.hpp` / `.cpp` | Owns a primitive SDF plus its optional effect wrapper |
| `CompositeBrushEvaluator.hpp` / `.cpp` | Recursive CPU evaluation and conservative bounds |
| `CompositeBrushSdf.hpp` / `.cpp` | `SignedDistanceFunction` adapter for the existing `Octree::apply` path |
| `CompositeBrushCompiler.hpp` / `.cpp` | Validation and post-order flattening into `CompiledCompositeBrush` |
| `CompiledCompositeBrush.hpp` | Linear instruction/parameter/primitive buffers plus source revision |
| `CompositeBrushSerializer.hpp` / `.cpp` | Versioned binary serialization of the CPU model (magic `CMPSDFB2`, version 2, includes prism parameters) |
| `BrushEntryJson.hpp` / `.cpp` | Canonical JSON codec for the complete `BrushEntry` value (all primitive/effect/secondary-SDF/two-SDF target fields plus the recursive `CompositeBrush` primitives/operations/root). Generic: used by animation command snapshots/`ApplyBrush` replay, the `.vkscene` scene-program `brushes` map (the Football Stadium document embeds its eight graphs there via `brushEntryFromJson`), and `tests/football_stadium_sdf_test.cpp`. |

Primitives keep using their existing implementations (`sdf/primitives`) and
effects (`sdf/effects`); only construction dispatch is centralised here.
Hard and smooth operations reuse the conventions in
[`../operations/`](../operations/) and
[`shaders/includes/sdf/operations/`](../../shaders/includes/sdf/operations/).

Related: [`../README.md`](../README.md), [`../../types/BrushEntry.hpp`](../../types/BrushEntry.hpp),
[`../../shaders/includes/brush/README.md`](../../shaders/includes/brush/README.md),
[`../../vulkan/ssbo/README.md`](../../vulkan/ssbo/README.md).
