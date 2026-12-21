# Recursive composite SDF brushes

A composite brush combines existing primitive brushes through nested SDF
operations. It has two representations:

* **CPU (source of truth):** `src/geometry/sdf/composition/CompositeBrush` — an editable,
  index-addressed graph of `CompositePrimitive` records and `OperationNode`s.
* **GPU (compiled):** `CompiledCompositeBrush` — a flat instruction array,
  parameter array and primitive-record array consumed by Vulkan shaders.

The GPU form is regenerated from the CPU form; it is never independently
edited or serialized.

## CPU model

`CompositePrimitive` carries the SDF-relevant subset of `BrushEntry` (primitive
id, transform, capsule/torus/tapered/prism parameters, effect, sweep, SVG path,
material). Every operation owns
its own parameter structure as a `std::variant`: `UnionParameters`,
`IntersectionParameters` and `SubtractionParameters` have no tunable fields;
`SmoothOperationParameters` holds the blend radius `k` and `BlendParameters`
holds the linear mix factor. Operands are
`BrushOperand { index, isOperation }` references into the primitive/operation
arenas, so editing one record does not rebuild unrelated branches, and copying
a `BrushEntry` for undo is cheap and deep.

`CompositeBrushEvaluator` constructs each primitive through the existing
`*DistanceFunction` classes (plus `SweepSignedDistanceFunction` and effect
wrappers), then folds operands in order:

| Operation | Fold (CPU and GPU) |
|---|---|
| Union | `min(a, b, ...)` |
| Intersection | `max(a, b, ...)` |
| Subtraction | `max(base, -cut)` — exactly two operands |
| Smooth variants | polynomial IQ `smin/smax` with per-node `k`, clamped to `[0, 2]` by the GLSL combinators |
| Blend | `mix(a, b, clamp(factor, 0, 1))` — exactly two operands, reuses `opInterpolation` |

`CompositeBrushSdf` adapts the evaluator to `SignedDistanceFunction` so the
existing `Octree::apply` / effect / painter pipeline is reused unchanged.
`BrushEntry::useComposite` enables this path; when disabled the original
single-primitive behaviour is exactly preserved.

## Validation

`validateCompositeBrush()` checks root and operand references, requires at
least two operands for union/intersection and exactly two for subtraction,
rejects non-finite smoothing radii/blend factors, invalid primitive ids
(`sdfType` outside 0..12) and cycles (three-state depth-first walk with a
configurable depth limit of 64). Subtraction and Blend require exactly two
operands. Compilation refuses any invalid composition.

## CPU-to-GPU compilation

`compileCompositeBrush()` walks the graph post-order. Before emitting an
operation's children it reserves a contiguous window of result slots for all
of that operation's operands; each child writes its result directly into its
reserved slot. This keeps every operand range `[start, start + count)` valid
even when one operand is a deep subtree and another is a single primitive.
A primitive instruction stores the index into the GPU primitive-record array
(not the CPU arena index, since one operand may be emitted more than once).

Example from the specification:

```text
SUBTRACTION
├── UNION(sphere, box, cylinder)
└── INTERSECTION(sphere, cone)
```

Compiled instruction stream (`op`, operand start, operand count, destination,
parameter index — 20 bytes per instruction):

```text
0  PRIMITIVE  sphere(0)           -> slot 3
1  PRIMITIVE  box(1)              -> slot 4
2  PRIMITIVE  cylinder(2)         -> slot 5
3  UNION      3..5 (3 operands)   -> slot 1
4  PRIMITIVE  sphere(3)           -> slot 6
5  PRIMITIVE  cone(4)             -> slot 7
6  INTERSECTION 6..7 (2 operands) -> slot 2
7  SUBTRACTION 1..2 (2 operands)  -> slot 0   (final result)
```

Root slot 0 is reserved first; union/intersection operand slots 3..5 and 6..7
are reserved before their children are emitted. Smooth operations add one
`vec4` record per operation to the parameter array and store its index in the
instruction.

Primitive-specific GPU packing: capsule/tapered-capsule use `params0 =
(capsuleA, radius)`, torus and tapered-cylinder store radii in `params0.xy`,
and prism (`sdfType 12`) packs `params0 = (float(prismSides), prismRadius,
prismHalfDepth, 0)`. `flags.x` carries the clamped primitive id `0..12`.

## GPU representation and execution

* `src/geometry/sdf/gpu_types/CompositeInstruction.hpp` / `shaders/ssbo/CompositeInstruction.glsl` — 5 × uint32, std430 stride 20 B.
* `src/geometry/sdf/gpu_types/CompositePrimitiveGpu.hpp` / `shaders/ssbo/CompositePrimitiveGpu.glsl` — 10 × vec4 (160 B), matching `brushPrimitiveAt`'s packing.
* `shaders/includes/brush/CompositeBrushSdf.glsl` — linear evaluator over a local `float[256]` stack. It reuses `brushEffectWarp`, `brushRawDistanceShape` and `sdfCombine`; no recursion or pointer traversal.

`shaders/includes/brush/BrushSdf.glsl` calls `compositeBrushDistance()` when
`BrushSdfBlock::xComposite.x` is set, so the brush preview, the solid PAINT/
REMOVE test and the octree raymarch shading body all see the composite. The CPU
`CompositeBrushEvaluator` mirrors the same compiled program for tools and tests.

Subtraction is emitted as `sdfCombine(cut, base, SDF_OP_SUBTRACTION, k)` to
match the CPU `max(base, -cut)` convention — note the existing GLSL
`opSubtraction(d1, d2)` subtracts `d1` from `d2`.

## Caching and uploads

`BrushSdfRenderer` allocates fixed-capacity (256 entries) host-coherent
storage buffers per frame slot at init and writes bindings 1..3 of the brush
descriptor set once. `setCompositeProgram()` uploads only when the compilation
result changed and patches the `xComposite` control word (enabled, instruction
count, result slot, parameter count) in the per-frame `BrushSdfUBO`. A
host→shader `vkCmdPipelineBarrier2` is recorded only on frames that received
an upload. `MyApp` keeps one `CompiledCompositeBrush` and recompiles only when
`CompositeBrush::revision()` changes; `compiled.isUpToDateWith()` is the
dirty check. Buffer capacities match the compiler's hard limits, so no buffer
or descriptor recreation happens at runtime.

## Serialization

`CompositeBrushSerializer` writes a versioned binary record of primitives,
operations, parameter kinds, operand order and the root reference. The format
is magic `CMPSDFB2`, version 2; each primitive record appends `prismSides`,
`prismRadius` and `prismHalfDepth` after `svgTintFromFill`. It rejects bad
magic/version (including v1 files), truncated input, excessive counts and
trailing bytes. Deserialization rebuilds the recursive CPU model; the GPU
program is then recompiled from it. Primitive ids and effect fields map 1:1 to
`BrushEntry`, so existing primitive parameters survive unchanged.

## JSON snapshot codec

`BrushEntryJson.hpp/.cpp` serializes the complete effective `BrushEntry` —
including secondary-SDF, two-SDF interpolation target and the recursive
composite primitives/operations/root — as deterministic JSON. It is the
generic codec for Animation Lab `CreateBrush`/`EditBrush`/`ApplyBrush` command
snapshots and for `.vkscene` scene-program `brushes` (decoded by
`SceneProgram`). Decoding rebuilds the CPU `CompositeBrush`; derived
revision/GPU programs are never serialized. `tests/animation_command_test.cpp`
asserts exact JSON round-trip and immutable application snapshots after later
brush edits.

## Document-supplied composite brushes

There is no C++ built-in brush catalog. The eight reusable complete
`BrushEntry` composite graphs used by the football stadium live in
`assets/scenes/football-stadium.vkscene` under
`sceneConfiguration.program.brushes`: `stadium-seat`, `goal-frame`,
`scoreboard`, `roof-support`, `advertising-board`, `handrail`, `floodlight`
and `bench`. `SceneProgram::parse()` decodes each entry with the generic
`BrushEntryJson` codec (`brushEntryFromJson`) and validates/compiles it through
`validateCompositeBrush()`/`compileCompositeBrush()`; `SceneProgramScene`
resolves `{composite: {brush, position, rotation, scale}}` shapes and bakes
rigid placement plus component scale into the graph primitives (the outer
graph has no transform node). The document is pretty-printed but remains
compact because steps use functions, loops and finite repetition rather than
enumerated object lists. `scripts/test_football_stadium_sdf.sh` (168 checks)
parses all eight definitions out of `sceneConfiguration.program.brushes` via
`BrushEntryJson` and covers validation, compile, CPU evaluation, binary
serializer and JSON round-trips; `scripts/test_scene_program.sh` (176 checks)
covers the generic expression engine and program runner.

## Tests and limitations

`scripts/test_composite_brush.sh` runs `tests/composite_brush_test.cpp` (60+
checks): CPU evaluation of all operation shapes (including Blend) and nesting,
compilation order and ranges, validation/cycles, serialization round-trip and
header/trailing checks, dirty caching, prism primitive validation/GPU packing/
CPU evaluation/serialization, and a line-by-line CPU twin of the GLSL
evaluator compared against CPU evaluation.

Current limitations:

* The ImGui brush editor does not yet expose a tree view for building
  compositions; compositions are created through the `CompositeBrush` C++ API
  (integration point for a future UI).
* SVG primitives are CPU-only; the GPU primitive table falls back to the
  existing tapered-capsule behaviour for `sdfType == 10`, matching the current
  single-brush preview.
* The legacy two-SDF interpolation fields of `BrushEntry` and the secondary-SDF
  material pattern still apply to the single primitive path; linear shape
  blending is now available as the nested `Blend` composite operation, and the
  separate interpolation window and baked Texture Mixer editor were removed.
* The compiled program is evaluated by the CPU `CompositeBrushEvaluator` in tools/tests and by the shared GLSL `CompositeBrushSdf.glsl` evaluator in the fragment preview/solid shaders; there is no separate compute-shader pass.
