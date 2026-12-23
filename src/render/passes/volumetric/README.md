# `src/render/passes/volumetric/`

Shadow-aware volumetric sunlight and crepuscular-ray pass.
`VolumetricSunlightRenderer` owns the volumetric pipeline, its descriptor set
layout, per-frame-in-flight `RGBA16F` output/history colour and `R32F`
history-depth targets, per-frame `VolumetricSunlightUniform` buffers and the
pass recording helper. The pass is recorded inside the async solid-shade
command buffer after opaque depth is published and before the solid timeline
signal; its linear in-scatter RGB + luminance transmittance is consumed by
`PostProcessRenderer`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VolumetricSunlightRenderer.hpp/.cpp` | Renderer lifecycle, descriptor sets, pipeline, targets, history preparation, pass recording, resize/render-scale recreation and cleanup. |

## Behaviour

- Uses scene set 0, octree set 2 and its own set 3 for its scene-depth
  sampler, previous history colour/depth samplers, dummy visibility SSBOs and
  `VolumetricSunlightUniform`; set 1 retains a shared empty descriptor-set
  layout slot because the compiled shader statically references only sets
  `{0, 2, 3}` (the `RaymarchPrelude` brush bindings are unused), so it is
  never bound. The octree set layout,
  per-slot descriptors and auxiliary 72-byte push block are supplied by
  `OctreeRaymarchRenderer` so the shared SDF shadow library sees the exact
  published revision and hidden-root mask. Automatic shadow LOD cells snap
  to octree power-of-two sizes; the shader applies an exposure calibration/soft
  source shoulder so presets never clip the un-tonemapped sRGB output.
- Output is disabled by default; when disabled the pass is not recorded and
  `PostProcessRenderer` keeps its existing analytic atmosphere path.
- Each frame the prepared UBO carries the sanitised settings, previous camera
  matrices/position, sun direction/day factor and history validity. Temporal
  history is only published after the pass successfully renders a slot; debug
  views never become history.
- Resolution scale changes recreate the scaled targets under an idle-guarded
  call from `MyApp`/`SceneRenderer`; swapchain resize recreation is performed
  from `SceneRenderer::onSwapchainResized()` after `SolidRenderer` recreates its
  depth views.
- Output/history targets remain in `SHADER_READ_ONLY_OPTIMAL` between frames;
  each recorded pass transitions them to colour-attachment and back with
  Synchronization2 barriers outside the dynamic-rendering scope.
