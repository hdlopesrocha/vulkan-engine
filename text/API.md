# `text/` API

Font loading, shaping, vector glyph outlines, per-glyph SDF generation/caching,
atlas packing and the logical text object. All typographic inputs are em units;
`TextObject` owns the only em→metre conversion. Namespace: `text`.

## Classes

### `FontFace` (`FontFace.hpp`)
Owns one FreeType `FT_Library`/`FT_Face` and one HarfBuzz face/font. Not copyable; not thread-safe.
- `FontFace()` / `~FontFace()`
- `bool load(const std::string& path, std::string& error)` — resolves `path`, `bin/path`, `../path`, reads the bytes, creates FreeType/HarfBuzz, computes the content hash and metrics.
- `void unload()` / `bool loaded() const`
- `const std::string& resolvedPath() const`
- `uint64_t fontHash() const` — FNV-1a over the font bytes (cache identity).
- `const FontMetrics& metrics() const`
- `bool shapeLine(std::string_view utf8, std::vector<ShapedGlyph>& out, std::string& error) const` — HarfBuzz shaping for one line; advances/offsets are font units.
- `bool glyphOutline(uint32_t glyphId, GlyphOutline& out, std::string& error) const` — FreeType `FT_Outline_Decompose` without scale/hinting/bitmap; coordinates normalized to em.
- `float glyphAdvanceEm(uint32_t glyphId) const`
- `bool glyphMetrics(uint32_t glyphId, GlyphMetrics& out, std::string& error) const` — unscaled advance, `(horiBearingX, horiBearingY)` and box extent in em.
- `float kerningEm(uint32_t leftGlyph, uint32_t rightGlyph) const` — legacy `kern` table, em units (shaping already applies GPOS kerning).
- `uint32_t glyphIndex(uint32_t codepoint) const`

### `GlyphOutline` (`GlyphOutline.hpp`)
Vector outline in em units.
- Members: `std::vector<GlyphContour> contours`, `glm::vec2 min`, `glm::vec2 max`, `float advanceEm`.
- `bool empty() const`, `glm::vec2 center() const`, `glm::vec2 halfExtent() const`
- `void updateBounds()` — exact per-curve extrema (endpoints + `B'(t)` roots).
- `void finalize()` — bounds + flattened winding cache.
- `float distance(const glm::vec2& p) const` — signed distance to the line/quadratic/cubic curves; negative inside; nonzero winding.
- `int windingNumber(const glm::vec2& p) const`

### `GlyphProfile2D` (`GlyphProfile2D.hpp`) — public `SignedDistance2D`
2D profile view of a finalized glyph outline in em units, centred on the outline bounding-box centre; `x` is radial and `y` axial when revolved.
- `GlyphProfile2D(std::shared_ptr<const GlyphOutline> outline, glm::vec2 outlineCenterEm)`
- `float distance(const glm::vec2& p) const override` — `outline->distance(p + centerEm)`; far fallback `1e5` when empty.
- `float maxRadius() const override` — `length(halfExtentEm)`, clamped to at least `1e-4`.
- `const std::shared_ptr<const GlyphOutline>& outline() const`, `glm::vec2 centerEm() const`, `glm::vec2 halfExtentEm() const`

### `GlyphSdf` (`GlyphSdf.hpp`)
Immutable R16 SDF of one glyph. `0.5 - d/(2*rangeEm)` encoding, row 0 = local bottom.
- `static std::shared_ptr<const GlyphSdf> generate(std::shared_ptr<const GlyphOutline> outline, float pixelsPerEm, uint32_t paddingPx)`
- Members: `width`, `height`, `pixelsPerEm`, `halfExtentEm`, `outlineCenterEm`, `rangeEm`, `std::vector<uint16_t> pixels`.
- `const std::shared_ptr<const GlyphOutline>& outline() const`
- `float sample(glm::vec2 localEm) const` — bilinear decode for tests/validation.

### `GlyphCache` (`GlyphCache.hpp`)
- `static constexpr size_t kDefaultCapacity = 2048`
- `std::shared_ptr<const GlyphSdf> get(const GlyphSdfKey& key, std::shared_ptr<const GlyphOutline> outline, uint32_t paddingPx)`
- `void clear()`, `size_t size() const`, `void setCapacity(size_t)`

### `GlyphAtlasBuilder` (`GlyphAtlas.hpp`)
- `static std::shared_ptr<const SdfGlyphAtlas> build(const std::vector<std::shared_ptr<const GlyphSdf>>& glyphs, std::vector<SdfGlyphRecord>& outRecords, std::string& error)` — 512²..2048² shelf packing; record order matches input; fills `params.x = rangeEm`, `params.yz = outline half extents`.

### `GlyphDistanceFunction` (`GlyphDistanceFunction.hpp`) — public `SignedDistanceFunction`
- `GlyphDistanceFunction(std::shared_ptr<const GlyphOutline> outline, glm::vec2 outlineCenterEm, const Transformation& model, float halfDepthLocal, float bias = 0.0f)`
- `float distance(const glm::vec3& p) const override` — exact outline distance in XY + local-Z extrusion combine.
- `ContainmentType check(const BoundingCube& cube) const override` / `bool isContained(const BoundingCube& cube) const override` — tight rotated AABB.
- `BoundingSphere getSphere(const Transformation& model, float bias) const override`
- `const BoundingBox& bounds() const`, `const glm::vec2& localHalfExtent() const`, `float localHalfDepth() const`, `const std::shared_ptr<const GlyphOutline>& outline() const`, `glm::vec2 outlineCenterEm() const`

### `TextDistanceFunction` (`TextDistanceFunction.hpp`) — public `SignedDistanceFunction`
- `explicit TextDistanceFunction(std::vector<std::unique_ptr<GlyphDistanceFunction>> glyphs)`
- `float distance(const glm::vec3& p) const override` — exact `min` through a `MultiUnionDistanceFunction` BVH.
- `ContainmentType check(const BoundingCube& cube) const override` / `bool isContained(const BoundingCube& cube) const override` — per-glyph tight AABB checks.
- `glm::vec3 getCenter() const override`, `BoundingSphere getSphere(const Transformation& model, float bias) const override`
- `const std::vector<std::unique_ptr<GlyphDistanceFunction>>& glyphs() const`, `size_t glyphCount() const`, `const BoundingBox& bounds() const`

### `TextObject` (`TextObject.hpp`)
Logical text object; one GPU container + instance and one CPU glyph SDF per placed glyph.
- `struct Config { bool enabled; std::string fontPath; std::string text; float heightMeters; float widthMeters; float depthMeters; float letterSpacingEm; float wordSpacingEm; float lineSpacing; glm::vec3 position; glm::vec3 rotation; float scale; glm::vec4 color; float roughness; float metallic; float emissionIntensity; }`
  - `heightMeters` = typographic em size in metres; `widthMeters = 0` = natural width; `position` is the world centre of the laid-out glyph bounds (not the baseline); `rotation` is XYZ euler radians (`R = Rx*Ry*Rz`); `scale` multiplies the em size.
- `TextObject()` / `~TextObject()` (not copyable)
- `Config& config()` / `const Config& config() const`
- `void markDirty()`, `bool dirty() const`, `void reloadFont()`
- `bool ensureBuilt()` — rebuild only when dirty.
- `bool rebuild()` — reshapes/lays out, regenerates only missing cached glyphs, packs the atlas, builds `SdfScene` and `TextDistanceFunction`.
- `const sdf_gpu::SdfScene& scene() const`
- `const std::shared_ptr<const SdfGlyphAtlas>& atlas() const`
- `const TextDistanceFunction* cpuSdf() const`
- `const BoundingBox& bounds() const`
- `const std::vector<TextGlyphPlacement>& glyphs() const`
- `const TextStats& stats() const`, `const std::string& error() const`, `uint64_t revision() const`
- `void clearGenerated()`

## Structs and enums

| Type | Header | Fields | Notes |
| --- | --- | --- | --- |
| `FontMetrics` | `FontMetrics.hpp` | `unitsPerEm`, `ascender`, `descender`, `lineGap`, `capHeight`, `xHeight` | em-normalized; `lineHeightEm()` returns ascender−descender+gap (fallback 1.2). |
| `GlyphMetrics` | `GlyphMetrics.hpp` | `advanceEm`, `bearingEm` (`vec2`), `sizeEm` (`vec2`) | Unscaled glyph layout metrics; bearing is pen→left/top edge, font Y up. |
| `ShapedGlyph` | `ShapedGlyph.hpp` | `glyphId`, `cluster`, `xAdvance`, `yAdvance`, `xOffset`, `yOffset`, `isSpace` | font units; HarfBuzz already applied kerning/ligatures/GPOS. |
| `GlyphCurveType` | `GlyphCurve.hpp` | `Line=0`, `Quadratic=1`, `Cubic=2` | Original outline segment types. |
| `GlyphCurve` | `GlyphCurve.hpp` | `type`, `p0`, `p1`, `p2`, `p3` | `pointAt(t)`, `derivativeAt(t)`, `endPoint()`, `isFinite()`. |
| `GlyphContour` | `GlyphContour.hpp` | `curves`, `closed` | Closed outer/hole contour. |
| `GlyphSdfKey` | `GlyphCache.hpp` | `fontHash`, `glyphId`, `pixelsPerEm`, `heightMillimeters`, `depthMillimeters` | Cache identity; default equality + `GlyphSdfKeyHash`. |
| `TextGlyphPlacement` | `TextObject.hpp` | `glyphId`, `cluster`, `recordIndex`, `isSpace`, `penEm`, `localCenterEm`, `worldPosition`, `worldBounds`, `sdf` | One placed glyph; owns its SDF and world AABB. |
| `TextStats` | `TextObject.hpp` | `glyphCount`, `uniqueGlyphCount`, `atlasWidth`, `atlasHeight`, `pixelsPerEm`, `naturalWidthEm`, `naturalHeightEm`, `widthMeters`, `heightMeters`, `depthMeters`, `xStretch` | Read-only diagnostics for the UI/agent. |

## Free functions

None.

## Contracts

- `FontFace` keeps the FreeType face alive for outline extraction and the
  HarfBuzz font for shaping; glyph ids agree between both for the same font.
- `GlyphOutline` keeps the Bézier control points; only the inside/outside test
  uses a tolerance-bounded polyline, never the distance/geometry.
- `GlyphSdf::generate` evaluates the vector outline per texel; the SDF is the
  only raster representation and is not a substitute for the outline.
- `GlyphCache` stores immutable SDFs; the atlas copies their pixels but never
  mutates them. Changing the font path/content, glyph, ppem, height or depth
  creates a new key.
- `TextObject` owns one `FontFace`, one `GlyphCache`, the current `SdfScene`,
  atlas and `TextDistanceFunction`. `Config::scale` multiplies the em size;
  `widthMeters` only changes the X stretch (never the SDF or glyph identity).
- Text containers carry `kSdfContainerFlagsText`
  (`sdf/types/SdfContainer.hpp`), which the SDF shader uses to skip the smoke
  march-start dither.
- See [`../sdf/types/API.md`](../sdf/types/API.md) for `SdfGlyphRecord`,
  `SdfGlyphAtlas`, `SdfInstance::glyphIdx` and `SdfScene` integration.
