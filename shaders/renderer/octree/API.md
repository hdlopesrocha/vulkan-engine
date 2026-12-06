# `shaders/renderer/octree/` API

Fullscreen octree-SDF terrain/water interface, exposed as a traversal pass that writes a per-pixel hit record plus depth, a shading pass that consumes it, and a single-pass fallback for march-telemetry debug views.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `OctreeRaymarchTrace.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | defines `OCTREE_NO_DIFFUSE_GI 1` | Inputs: push constant `OctreeRaymarchPush`; set 0 scene layout including SSR textures (bindings 19/20); set 1 `BrushSdfBlock` (binding 0); set 2 `RaymarchNodes` (0), `RaymarchRoots` (1), `RaymarchPayloads` (2). Outputs: `location 0` = `vec4(hitPos.xyz, t)`, `location 1` = `vec4(normal.xyz, nodeIndex)`, `location 2` = `vec4(rootIndex, material, flags, marchIterations)` with `flags bit 0 = HIT`, plus `gl_FragDepth`. Misses `discard` (no colour, no depth). |
| `OctreeRaymarchShade.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | none | Inputs: same push constant; set 0 scene layout; set 1 `BrushSdfBlock`; set 2 node table; set 3 `hitRecordPosT` (0), `hitRecordNormalNode` (1), `hitRecordMeta` (2), all `sampler2D`. Output: `FRAG_OUT_COLOR` (0, vec4); `discard` when `meta.z < 0.5` (miss). Writes the primary-march step heat and returns when `ubo.debugMode == DEBUG_MODE_PRIMARY_MARCH_ITERATIONS` (64). Does not write depth. |
| `OctreeRaymarch.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | defines `OCTREE_NO_DIFFUSE_GI 1` | Single-pass combination of the two interfaces: same push constant and set 0/1/2 inputs; output `FRAG_OUT_COLOR` (0) and `gl_FragDepth`; misses `discard`. |

## Parameters

- Push constant `OctreeRaymarchPush`: `vec4 viewport` (xy = target extent in pixels), `uint rootCount`, `uint tableVersion`, `uint nodeCount`, `uint flags` (bit 1 = cheap child-exit test), `uint hiddenRootMask` (one bit per root entry), `uint primarySteps` (primary camera-march step budget, 64..1024; default 1024 = `RM_MAX_STEPS`, set from `VULKAN_PRIMARY_STEPS`).
- Set 2 node table: `RaymarchNodes` (`std430`, binding 0), `RaymarchRoots` (`std430`, binding 1), `RaymarchPayloads` (`std430`, binding 2). Record/root/payload layouts and the `RM_INF` sentinel are defined in [`../../includes/octree/RaymarchTable.glsl`](../../includes/octree/RaymarchTable.glsl), [`RaymarchNodeRecord.glsl`](../../includes/octree/RaymarchNodeRecord.glsl) and [`RaymarchPayload.glsl`](../../includes/octree/RaymarchPayload.glsl).
- Set 1 binding 0 `BrushSdfBlock`: [`../../includes/brush/BrushSdf.glsl`](../../includes/brush/BrushSdf.glsl). Set 0 scene UBO, materials, texture arrays, sky, water and brush map: [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/Textures.glsl`](../../includes/Textures.glsl). SSR colour/depth: set 0 bindings 19/20.
- Scene values consumed include `ubo.viewProjection`, `ubo.invViewProjection`, `ubo.viewPosition`, `ubo.debugMode`, `ubo.raymarchScreenEps`, `ubo.shadowsEnabled`, `ubo.reflectionsEnabled`, `ubo.refractionsEnabled`, `ubo.diffuseGI*`, the `sky` snow block and the tessellation/material fields read by the shared shading body.
- The scene field also includes the weather ground-snow offset (`includes/weather/Snow.glsl`); its bound widens the root AABB and the displacement step band. See [`../../includes/weather/API.md`](../../includes/weather/API.md).

## Contracts

- The shipped path is two dynamic-rendering scopes: traversal writes colour attachments 0-2 as `RGBA32F` and `gl_FragDepth`; shading reads the record at set 3 and renders colour attachment 0 with depth test and depth write disabled. The record attachments are cleared to 0 by the traversal pass load-op, so a miss reads `flags = 0`.
- `meta.w` is the accepted primary march's iteration count (`rmDebugIterations`). The shading pass restores it and renders `DEBUG_MODE_PRIMARY_MARCH_ITERATIONS` (64) as a blue→green→red heat of `rmDebugIterations / 1024` before `rmShadeResolvedHit()`; the view is deliberately absent from `needsMarchTelemetry()` so the split record path is the one measured. Misses discard, so sky pixels are not tinted.
- The single-pass fallback is selected only by `OctreeRaymarchRenderer::needsMarchTelemetry()` for the displacement debug modes; it writes colour 0 and depth in one pass.
- The traversal and single-pass entry points define `OCTREE_NO_DIFFUSE_GI`; the shading pass compiles the bounce-ray term. All three share [`RaymarchPrelude.glsl`](../../includes/octree/RaymarchPrelude.glsl) and the shading bodies in [`RaymarchShadeBody.glsl`](../../includes/octree/RaymarchShadeBody.glsl).
- A hit writes `gl_FragDepth = clamp(clip.z / clip.w, 0, 1)`; the water pass, composite and droplet pass keep their solid-depth input. The shade pass must not touch depth.
- CPU owner: [`../../../vulkan/renderer/octree/OctreeRaymarchRenderer.hpp`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.hpp). Related: [`../post/API.md`](../post/API.md), [`../solid/API.md`](../solid/API.md), [`../water/API.md`](../water/API.md), [`../../../docs/raymarch-displacement.md`](../../../docs/raymarch-displacement.md).
