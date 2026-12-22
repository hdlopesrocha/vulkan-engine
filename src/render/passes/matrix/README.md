# `src/render/passes/matrix/`

Matrix Digital Rain Sphere scene renderer. It draws the isolated night stage,
one pure analytic SDF sphere shell, the GPU-instanced camera-upright glyph
volume expanded from a logical stream SSBO, real alpha-tested cube-map glyph
shadows and a sphere-only emissive source mask consumed by
`PostProcessRenderer`'s cinematic lens flare.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `MatrixSphereRenderer.hpp`, `.cpp` | Owns the pipeline layout, five dynamic-rendering pipelines (source mask, glyph shadow depth, shell back/background, glyph visible, shell front), per-frame UBO/stream buffers, descriptor sets, six-face `D32_SFLOAT` glyph shadow maps and RGBA8 sphere source masks. |

## Shaders

- `../../../../shaders/renderer/matrix/MatrixSphere.frag` — full-screen analytic
  sphere shell (mode 0 back/background + far depth, mode 1 front translucent
  premultiplied shell), reusing `shaders/renderer/Fullscreen.vert`.
- `../../../../shaders/renderer/matrix/MatrixSourceMask.frag` — sphere-only
  emissive mask (no glyph/stream/bitmap reads).
- `../../../../shaders/renderer/matrix/MatrixGlyph.vert/.frag` — upright
  world-vertical glyph billboards, shared bitmap mask, additive emission.
- `../../../../shaders/renderer/matrix/MatrixGlyphShadow.vert/.frag` —
  light-tangent glyph billboards writing alpha-tested linear radial depth.
- Shared includes under `shaders/includes/matrix/`: `MatrixGlyphs.glsl`,
  `MatrixRainCommon.glsl`, `MatrixShadow.glsl`; UBO twins under
  `shaders/ubo/MatrixSphereUniform.glsl` and `MatrixLensFlareUniform.glsl`.

## Integration and synchronization

- `MyApp::preRenderPass()` lazily calls `init()` and then `prepareFrame()` on
  the main thread before the solid task launches. The per-frame UBO and (only
  on rain revision change) the stream descriptor table are written into
  host-visible coherent buffers for the current frame slot.
- `MyApp`'s async solid-shade command buffer records `recordPrepass()` before
  opening the solid colour/depth scope. It emits a documented HOST_WRITE →
  vertex/fragment barrier, runs the six depth-only shadow faces with explicit
  `DEPTH_STENCIL_ATTACHMENT_OPTIMAL → SHADER_READ_ONLY_OPTIMAL` transitions,
  and renders the sphere source mask with explicit colour-attachment
  transitions.
- `drawScene()` runs inside the existing solid colour+depth scope after the
  generic scene draws: back shell/background writes sphere far depth, visible
  glyphs are additive depth-tested ridged billboards, and the front shell
  blends premultiplied over them.
- The solid target is transitioned to shader-read by the existing code; the
  post-process composite waits on `tlSolid` and binds the source-mask view on
  binding 43 with the Matrix lens-flare UBO on binding 42.

## Contracts

- One pure analytic SDF sphere `d(p) = ||p - c|| - R`; no deformation,
  tessellation or displacement.
- Glyphs are expanded entirely on the GPU from `streamCount *
  charsPerStream` instanced quads; the CPU never allocates an object per glyph
  and never rebuilds glyphs per frame.
- Visible and shadow passes share the exact same `MatrixGlyphs.glsl` bitmap
  table and character-selection hash; shadow fragments discard transparent
  billboard pixels so no rectangular card can cast a shadow.
- All motion, character changes, shadows, shell emission and source mask are
  pure functions of absolute animation time and logical settings.
