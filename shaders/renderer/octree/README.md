# `shaders/renderer/octree/`

Ray-marches the octree SDF terrain and water for the main scene view. The shipped path is a two-pass split: traversal writes a per-pixel hit record and depth, shading resolves material and water colour from that record. A single-pass variant remains for debug views that need march-local telemetry.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `OctreeRaymarchTrace.frag` | Fragment | Pass 1: marches all layer roots for the nearest solid/water hit, writes `gl_FragDepth` and a 48 B/px hit record (position + t, normal + node, root + material + flags + accepted march iterations) into three RGBA32F attachments; misses discard. |
| `OctreeRaymarchShade.frag` | Fragment | Pass 2: reads the hit record from set 3, decodes node/root/material/march iterations, then runs the shared solid/water shading; depth test and depth write are disabled and misses discard. It also renders the primary-march step-heat view (`DEBUG_MODE_PRIMARY_MARCH_ITERATIONS`). |
| `OctreeRaymarch.frag` | Fragment | Single-pass fallback that marches and shades in one fragment; bound only for the displacement-telemetry debug modes selected by `needsMarchTelemetry()`. |

## Notes

- All three pipelines use the shared [`../Fullscreen.vert`](../Fullscreen.vert); each fragment reconstructs its primary ray from the inverse view-projection.
- The primary camera march reads its step budget from the push constant (`pc.primarySteps`, default `RM_MAX_STEPS` 1024). `OctreeRaymarchRenderer` sets it from `VULKAN_PRIMARY_STEPS` (clamped 64..1024) so the step-budget A/B needs no shader edit; the displaced band keeps its 512 cap. The budget is then reduced per root interval by `rmPrimaryStepBudget()` (T1: full to 300 m, 512 from 3000 m), so near roots are unchanged and the A/B at or below 512 is unchanged too.
- The traversal runs the T1 sky/horizon and empty-interval early-outs before any march: a ray that provably leaves every root interval returns the cleared record, which is the same result as a full march that found nothing. Misses discard, so the record stays cleared and the shading pass skips the pixel.
- The water path (shared with pass 2 through `RaymarchShadeBody.glsl`) always scales the reflection march budget with the camera-to-water-hit distance (`rmWaterReflectionBudget()`); the refracted bed and the surface shadow keep their own budgets. The opt-in `VULKAN_WATER_DISTANCE_CAPS` path is unchanged and still off by default.
- `RM_MAX_ROOTS` is 32 (T7); the renderer's `SHADER_MAX_ROOTS` publish gate must match, and `pc.hiddenRootMask` covers exactly the 32 root slots.
- The traversal pass writes the accepted march-iteration count into the record's `meta.w`; the shading pass restores it into `rmDebugIterations`. The primary-march step-heat view (`DebugMode::PrimaryMarchIterations`, 64, "Primary March Iterations (split)") is therefore the one march-telemetry view that runs the split pair; `needsMarchTelemetry()` keeps the other displacement counters on the single-pass shader.
- Traversal and shading share [`RaymarchPrelude.glsl`](../../includes/octree/RaymarchPrelude.glsl) and [`RaymarchShadeBody.glsl`](../../includes/octree/RaymarchShadeBody.glsl); the water branch uses [`Gerstner.glsl`](../../includes/weather/Gerstner.glsl).
- The single-pass shader defines `OCTREE_NO_DIFFUSE_GI`; the split pair are separate dynamic-rendering scopes because the hit-record layout barrier cannot sit inside one.
- CPU owner: [`OctreeRaymarchRenderer`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.hpp); tiled scene windows reuse it through [`SceneViewRenderer`](../../../vulkan/renderer/sceneview/SceneViewRenderer.hpp).
- Displacement details: [`docs/raymarch-displacement.md`](../../../docs/raymarch-displacement.md).
- Dynamic ground snow is a weather field offset on top of the material displacement/CSG; it is documented in [`../../includes/weather/README.md`](../../includes/weather/README.md).
