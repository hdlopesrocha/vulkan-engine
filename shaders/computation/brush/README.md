# `shaders/computation/brush/`

Compute-side evaluation of compiled recursive brush compositions.

| File | Purpose |
|---|---|
| `CompositeBrushEvaluate.comp` | One invocation per sample point; reads world positions and writes signed distances using the shared [`../../includes/brush/CompositeBrushSdf.glsl`](../../includes/brush/CompositeBrushSdf.glsl) interpreter. |

The shader reuses the brush set=1 descriptor set (UBO + three composite
storage buffers) built by `BrushSdfRenderer`, plus a private set=0 pair of
position/distance storage buffers. It is a synchronous tool/test path; the
per-frame preview uses the same GLSL evaluator from fragment shaders.
See [`../../../../docs/composite_brush.md`](../../../../docs/composite_brush.md).
API: [`API.md`](API.md).
