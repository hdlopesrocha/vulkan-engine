# `src/render/passes/video/`

Video-material scene layer. `VideoRenderer` draws every video shape after solid and water into its own offscreen color+depth targets: the original Test-scene `VideoCube` plus `VideoSphere1/2/3` and `VideoCube1/2/3` are all analytic-SDF true-displacement surfaces intersected by the camera ray. The color target stores albedo in RGB and the encoded blend mode in alpha, because the layer must blend against the already composed scene; `PostProcessRenderer` decodes the mode and applies it.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VideoRenderer.hpp`, `.cpp` | Owns the offscreen targets, the two analytic-SDF pipelines, the video texture array binding and the layer descriptor set; `draw()` clears the target, binds the active displaced shape and restores the layout. `hasActiveShape()` lets `MyApp` skip the whole pass when no shape is set. There is no raster mesh, no indirect cull and no base-depth fallback. |
| `VideoTextureService.hpp`, `.cpp` | Decodes clips on per-clip workers into the dedicated upload-ring array, owns staging/ring synchronization and previews, and provides the deterministic offline playback mode (`beginDeterministicPlayback`/`endDeterministicPlayback`: synchronous software decode, upload and publish per output frame, restoring saved clocks on exit). |

## Notes

- The pass is gated on `hasActiveShape()` (R2 in `docs/handbook/chapters/world/22-services-and-media.tex`): with no active shape nothing is cleared, transitioned or drawn, the profiler slot is reset without timestamps and the composite binds the 1x1 alpha-0 dummy for both video inputs. A video target left over from a previous scene therefore never reaches the composite, and the next active frame transitions from the tracked `SHADER_READ_ONLY_OPTIMAL` layout as before.
- `VideoRenderer` no longer owns an `IndirectRenderer`. Video layers are SDF-raymarched; `SceneRenderer::indirectForLayer()` returns `nullptr` for `LayerRendererType::Video`, and no video mesh pool exists.
- `setTestShape()` selects the active shape: `Sphere` for `VideoSphere1/2/3`, `Cube` for `VideoCube1/2/3` and the original `VideoCube`. It forwards the material, the video-array layer and the shape's centre/extent. `MyApp` passes the **physical upload-ring layer** returned by `VideoTextureService::sampleLayer()` (the material index stays logical), so the shape samples the layer published by the newest completed upload. The original cube keeps its 128 m catalogue box (half extent 64), origin, Screen-blended material and logical video slot 0; the six analytic test shapes use half extent/radius 40 and their reserved Normal-blended materials.
- Both pipelines draw one fullscreen triangle with the shared `Fullscreen.vert`: `VideoTestShape.frag` intersects `F(p) = length(p - centre) - radius - H(dir(p))` and `VideoTestCube.frag` intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`, sampling `H` on the undisplaced base surface. Both write colour plus the true hit depth into the same targets. Each physical video-array layer carries a mip chain capped at 8 levels, so colour filters implicitly; the geometry march uses a stable `log2(0.10 * textureSize)` LOD, and the bump normal reuses the colour's queried mip so the sampled ring layer is shaded from the displayed video texels. The shared 48-byte push constants live in `../../pipeline/VideoTestShapePushConstants.hpp`.
- With no `VideoTextureService`, set 1 keeps a 1x1 black dummy; an active shape then samples black instead of a clip, and an inactive layer never samples the full-resolution target at all.
- Shaders: `../../../shaders/renderer/video/VideoTestShape.frag` and `VideoTestCube.frag` with `../../../shaders/renderer/Fullscreen.vert`. The old `VideoRenderer.frag` raster shader was removed.
- Decoding, asset layout, bump controls and material conventions are documented in `../../../docs/specs/videos.md`.
- Deterministic offline mode bypasses the async worker: each `update(dt)` advances the fixed clip clock, decodes at/after the requested PTS with a single-threaded fresh software decoder, uploads through the normal ring path, waits for that upload fence and publishes the layer before capture recording. `beginDeterministicPlayback()` waits for prior uploads, resets the ring/current layer to 0 and saves playback state; `endDeterministicPlayback()` restores it and wakes the async workers.
