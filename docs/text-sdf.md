# Font-to-SDF 3D text

The text subsystem turns a UTF-8 string and a TTF/OTF file into one logical
scene object built from independent, extruded glyph SDF volumes. It reuses the
existing SDF conventions: negative inside, world metres, the `SdfModel`
transform (`R = Rx * Ry * Rz`) and local-Z extrusion (the same construction as
`ExtrudeDistanceFunction`). There is no text-only rendering pipeline and no
triangle mesh fallback.

## Pipeline

1. **Font loading** — `text::FontFace` opens the font with FreeType and creates
   a HarfBuzz face/font. The path is resolved as `""`, `"bin/"`, `"../"` (the
   SVG loader convention). The font bytes are hashed (FNV-1a) for caching.
2. **Shaping** — each line is shaped with HarfBuzz. Unicode mapping, ligatures,
   kerning, mark/diacritic positioning, RTL/LTR runs and non-Latin scripts are
   HarfBuzz's output; no bitmap raster is involved. The line is split on
   `\n`/`\r\n`; empty lines still advance the baseline.
3. **Outline extraction** — only the glyphs in the shaped string are loaded.
   FreeType's `FT_Outline_Decompose` produces the original line, quadratic and
   cubic curves in em units. Holes and disconnected contours stay intact.
4. **Glyph SDF** — `text::GlyphSdf` evaluates the exact signed distance to the
   curves for every texel, using the nonzero winding rule for the sign. The
   result is a single-channel R16 field with distance padding. The outline is
   kept for the CPU field; the texture is not an intermediate outline.
5. **Extrusion** — `text::GlyphDistanceFunction` (CPU) and `sdTextGlyph()`
   (GPU) combine the 2D distance with the local Z slab:
   `d = max(d2, dz, 0) + min(max(d2, dz), 0)`, so front, back and side walls
   are all part of the same signed field.
6. **Composition** — `text::TextObject` centres the laid-out glyphs, converts em
   to metres, and emits:
   - one `SdfDefinition` (`SdfPrimitiveType::TextGlyph`) and one surface
     material for the object;
   - one `SdfGlyphRecord` per **unique** glyph (atlas rectangle, local bounds,
     distance range, tight outline half extents);
   - one `SdfContainer` (1×1×1 grid) and one `SdfInstance` per **placed**
     glyph, with its own world AABB and `glyphIdx`;
   - one CPU `GlyphDistanceFunction` per placed glyph inside a
     `TextDistanceFunction`, which evaluates the exact union minimum and keeps
     the tight per-glyph AABBs.
7. **Ray marching** — the existing `SdfRenderer` merges the text scene with the
   lava/smoke scenes. Because every glyph is its own container, the proxy
   rasterizer and the shader's AABB test reject each glyph independently; the
   hardware depth test resolves overlapping glyphs. Text is always shaded as an
   opaque surface, even when the global SDF mode is Volume/Emissive.

## Cache and editing

`GlyphSdfKey` contains the font content hash, glyph id, SDF pixels/em, height
in millimetres and extrusion depth in millimetres. `GlyphCache` keeps immutable
SDFs keyed by that tuple, so repeated characters share one SDF and one atlas
record. Changing the text only generates missing keys. Changing the font path
(or pressing **Reload font**) re-reads the file; unchanged content hashes still
hit the cache. The atlas is repacked from cached pixels and only uploaded to a
frame slot when its content revision changes.

`TextObject::scene()` and `atlas()` are consumed under the renderer's scene
mutex; `SdfRenderer::applyText()` rebuilds and re-merges on the main thread.
`Config::enabled` forces the SDF march to run even when the optional
fire/smoke raymarch setting is off.

## World dimensions

- `heightMeters` is the typographic em size (the classic "font size"). The
  visible glyph bounds can be smaller, exactly as in normal typesetting.
- `widthMeters = 0` preserves the font's natural proportions. A positive value
  is an explicit horizontal stretch; it changes X scale (and compensates the Z
  scale so `depthMeters` stays exact) but not the glyph SDF identity.
- `depthMeters` is the full front-to-back thickness, centred on the object's
  local Z plane.
- `position`, `rotation` (XYZ euler radians) and `scale` are the object
  transform. `position` is the world centre of the laid-out glyph bounds (not
  the baseline). Each glyph instance carries its own world position and AABB.

## GPU interface

- `SdfGlyphRecord` — set=1 binding=11, `shaders/types/SdfGlyphRecord.glsl`.
- `SdfGlyphAtlas` — R16_UNORM sampler at set=1 binding=12, one image per frame
  slot so a text edit never touches an in-flight atlas.
- `SdfContainer::flags` — `SDF_CONTAINER_TEXT` skips the smoke march-start
  dither, which would otherwise skip thin glyphs.
- `SdfInstance::glyphIdx` — selects the record for `SDF_PRIM_TEXT_GLYPH`.

## Test Shape integration

`TestShape::Text` reuses the same font-to-SDF core rather than a second text
path. `TestObjectCatalog::applyTextGlyph()` shapes the configured character
with `text::FontFace`, extracts the vector outline, and builds one
`text::GlyphDistanceFunction` with:

- actual glyph bounding-box height in metres (`heightMeters`),
- actual width in metres (`widthMeters`, 0 = natural aspect),
- full Z extrusion depth (`depthMeters`).

The function is stamped into the test octree with `AddSignedDistanceOperation`,
so it is rendered, lit and shadowed by the existing SDF pipeline. Its
`bounds()` is the exact rotated outline extent plus depth; the octree minimum
cell is derived from the requested height (~20 cells across the glyph), not a
fixed world size. The Test Scene widget exposes character, font
(discovered TTF/OTF files or a custom path), height, width and depth. The
`scene.generate` agent command accepts the same fields through its `text`
object.

## 2D profile / revolve

The same vector outline can also be consumed as a 2D `SignedDistance2D`
profile through `text::GlyphProfile2D`. It centres the finalized outline on
its bounding-box centre in em units and forwards distance queries directly to
`GlyphOutline::distance()`. Wrapped in `RevolveDistanceFunction`, profile x is
the radial coordinate and profile y the axial coordinate, so a glyph symmetric
across the vertical axis (such as the Revolve X test shape) is revolved from
its right half. No triangles or parallel font path are introduced.

## Limits

- One atlas is carried by a merged SDF scene; the current SDF renderer owns one
  `TextObject`, so this is not a constraint in practice.
- Atlas packing caps at 2048². A very large unique-glyph set at a high
  pixels/em can fail with a clear error; lowering the em size or resolution
  reduces the footprint.
- Paragraph-level bidi is not split into runs: each line is one HarfBuzz run,
  which covers the languages and mixed-script runs HarfBuzz can shape as a
  single run.
- Use the **Text SDF** widget or the `text.set`/`text.state`/`text.clear` agent
  commands to edit the live object.
