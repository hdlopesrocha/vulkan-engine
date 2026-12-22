# `shaders/renderer/matrix/`

Matrix Digital Rain Sphere shaders: the analytic SDF sphere shell/background,
the sphere-only lens-flare source mask, the upright GPU-instanced glyph
billboards and the alpha-tested cube-face glyph shadow depth pass. Shared
includes live in `shaders/includes/matrix/`; UBO twins are
`shaders/ubo/MatrixSphereUniform.glsl` and `MatrixLensFlareUniform.glsl`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `MatrixSphere.frag` | Fullscreen analytic sphere shell: push mode 0 draws dark stage background + inner shell receiving glyph shadows and writes sphere far depth; mode 1 draws the translucent premultiplied front shell. Uses `Fullscreen.vert`. |
| `MatrixSourceMask.frag` | Sphere-only emissive source mask (RGBA8_UNORM red channel); no glyph stream/bitmap reads. |
| `MatrixGlyph.vert/.frag` | Procedural upright world-vertical billboards expanded from the stream SSBO, shared 8×8 mask, green/lime/near-white trail hierarchy, additive emission and optional glyph-between-symbols shadow. |
| `MatrixGlyphShadow.vert/.frag` | Light-tangent glyph billboards rendered into six `D32_SFLOAT` cube faces; bitmap alpha test discards empty pixels and writes linear radial depth. |

## Contracts

- Visible and shadow stages use the same `MatrixGlyphs.glsl` bitmap table and
  character-selection hash.
- All motion/character/shadow state is evaluated from absolute
  `cameraPosTime.w` (no wall clock, no per-glyph CPU state).
- The shell/source-mask shaders perform the closed-form sphere intersection
  `||p - c|| - R`; there is no tessellation, displacement or deformation.
