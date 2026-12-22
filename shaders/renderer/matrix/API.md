# `shaders/renderer/matrix/` API

| File | Stage | Interface |
|---|---|---|
| `MatrixSphere.frag` | Fragment (`Fullscreen.vert`) | Set 0 bindings 0 `MatrixFrameBlock` (`MatrixSphereUniform`), 1 `MatrixStreamBlock`, 2 `matrixShadowMap` (`sampler2DArray`); push `MatrixPush { int mode; int faceIndex; pad0; pad1; }`; output `vec4` (mode 0 opaque stage/back shell with `gl_FragDepth`, mode 1 premultiplied front shell). |
| `MatrixSourceMask.frag` | Fragment (`Fullscreen.vert`) | Set 0 binding 0 UBO + push block; output `vec4(mask, 0, 0, 1)` into RGBA8_UNORM. |
| `MatrixGlyph.vert/.frag` | Vertex/Fragment | No vertex inputs; procedural `gl_VertexIndex` quad + `gl_InstanceIndex` stream/glyph; set 0 bindings 0/1/2; push block; fragment additive emission, `discard` outside bitmap/volume. |
| `MatrixGlyphShadow.vert/.frag` | Vertex/Fragment | No vertex inputs; set 0 bindings 0/1; push `faceIndex`; depth-only alpha-tested output writing `gl_FragDepth = radialDistance / shadowFlags.y`. |

Shared includes:

- `includes/matrix/MatrixRainCommon.glsl` — `MatrixFrameBlock`, `MatrixStream` (64 B: `posSpeed`, `timing`, `shape`, `ids`), `MatrixPush`, quad table, deterministic glyph position/time/character helpers and green/lime trail colour hierarchy.
- `includes/matrix/MatrixShadow.glsl` — face selection, cube-face projection, linear radial depth compare and 3×3 deterministic PCF (softness/gap kernel, bias/distance/opacity gating).
- `includes/matrix/MatrixGlyphs.glsl` — 90 × 8×8 bitmap rows, `matrixHashU32`, `matrixGlyphSelect`, `matrixGlyphMask`, mirrored by `MatrixGlyphs.cpp`.
