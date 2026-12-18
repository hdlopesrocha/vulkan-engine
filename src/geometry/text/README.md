# `src/geometry/text/`

Font-to-SDF text subsystem. FreeType extracts the original vector outlines
(lines, quadratic and cubic Béziers) from TTF/OTF files; HarfBuzz shapes each
line (Unicode mapping, ligatures, kerning, mark positioning); every required
glyph becomes its own extruded 3D signed distance field with its own bounding
volume. Repeating characters share one cached glyph SDF and one atlas record.
The text is one logical `TextObject` composed of those independent glyph
volumes, and it feeds both the CPU `SignedDistanceFunction` path and the GPU
`SdfRenderer` (one container + instance per glyph, one R16 SDF atlas).

**API reference:** [API.md](API.md)  
**Design note:** [`docs/specs/text-sdf.md`](../docs/specs/text-sdf.md)

## Contents

| File | Purpose |
| --- | --- |
| `FontMetrics.hpp` | Normalized typographic metrics (`unitsPerEm`, ascender/descender, line gap, cap/x height). |
| `GlyphMetrics.hpp` | Unscaled glyph advance, horizontal/vertical bearings and box extent in em units. |
| `ShapedGlyph.hpp` | One HarfBuzz output glyph: glyph id, cluster, font-unit advances/offsets and space marker. |
| `GlyphCurve.hpp` / `.cpp` | Line/quadratic/cubic curve with point/derivative evaluation; the original vector representation is never replaced by a mesh. |
| `GlyphContour.hpp` | Closed contour holding the curves in font order (outer boundary or hole). |
| `GlyphOutline.hpp` / `.cpp` | Em-space outline, tight bounds, exact signed distance (nonzero winding) and the small flattened winding cache used only for inside/outside. |
| `GlyphProfile2D.hpp` / `.cpp` | `SignedDistance2D` profile view centred on the outline bounds, so the same glyph distance can be revolved (profile x = radial, y = axial) without a mesh or parallel font path. |
| `FontFace.hpp` / `.cpp` | FreeType face + HarfBuzz face/font; path resolution, metrics, shaping, outline decomposition, advances/kerning/cmap. |
| `GlyphSdf.hpp` / `.cpp` | Single-channel R16 SDF generated from one outline (exact per-texel vector distance, padding and range), with a bilinear `sample()` for CPU validation. |
| `GlyphCache.hpp` / `.cpp` | Geometry cache keyed by font content hash, glyph id, SDF resolution, requested height and extrusion depth; repeated glyphs reuse one immutable SDF. |
| `GlyphAtlas.hpp` / `.cpp` | Shelf-packs unique glyph SDFs into one 512²..2048² R16 atlas and emits matching `SdfGlyphRecord`s and a content revision. |
| `GlyphDistanceFunction.hpp` / `.cpp` | CPU SDF of one extruded glyph: exact 2D outline distance + local-Z slab combine, tight rotated world AABB per glyph. |
| `TextDistanceFunction.hpp` / `.cpp` | Owns the glyph fields, exposes their exact `min` through a `MultiUnionDistanceFunction` and reports the tight union of the per-glyph AABBs. |
| `TextObject.hpp` / `.cpp` | Logical scene object: config, shaping/layout over lines, em→metre conversion, per-glyph transforms/bounds, GPU `SdfScene`, CPU `TextDistanceFunction`, cache reuse and diagnostics. |

## Notes

- World dimensions are metres. `Config::heightMeters` is the typographic em
  size; the visible glyph bounds can be smaller. `widthMeters = 0` keeps the
  font's natural proportions; a positive value applies an explicit horizontal
  stretch. `depthMeters` is the full front-to-back extrusion.
- Layout runs in em units. Every glyph lies in its local XY plane and extrudes
  along local Z, matching `ExtrudeDistanceFunction`; the model scale converts
  em to metres.
- The GPU scene uses `SdfPrimitiveType::TextGlyph`, `SdfInstance::glyphIdx`,
  `SdfGlyphRecord` (set=1 binding=11) and the R16 atlas (binding=12). Each glyph
  gets its own container/grid cell so the march intersects and rejects its
  bounding volume independently; text containers carry
  `kSdfContainerFlagsText`, which skips the smoke march-start dither.
- The cache key includes the font bytes (FNV-1a), glyph id, SDF pixels/em,
  height in millimetres and depth in millimetres. Editing text only generates
  missing keys; changing the depth/height creates new geometry as required.
- Font path resolution follows the SVG loader convention: `""`, `"bin/"`,
  `"../"`. The shipped fonts live in `assets/fonts/` and are staged to
  `bin/assets/fonts/`.
- HarfBuzz shapes each line as one run; it handles LTR and RTL runs in visual
  order. This project does not perform a full bidi paragraph split, so a single
  line mixing RTL and LTR scripts is shaped as one HarfBuzz run.
- Related: [`../sdf/README.md`](../sdf/README.md),
  [`../vulkan/renderer/sdf/README.md`](../vulkan/renderer/sdf/README.md),
  [`../shaders/renderer/sdf/README.md`](../shaders/renderer/sdf/README.md),
  [`../assets/fonts/README.md`](../assets/fonts/README.md).
