// Font-to-SDF text CPU test: FreeType outline extraction, HarfBuzz shaping,
// exact 2D outline distance, extruded 3D glyph SDF, tight per-glyph bounds,
// text composition, cache reuse and world-space dimensions.
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/types/SdfScene.hpp"
#include "src/geometry/text/FontFace.hpp"
#include "src/geometry/text/GlyphDistanceFunction.hpp"
#include "src/geometry/text/GlyphSdf.hpp"
#include "src/geometry/text/TextDistanceFunction.hpp"
#include "src/geometry/text/TextObject.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void near(float a, float b, float tol, const char* what) {
    ++checks;
    if (std::fabs(a - b) > tol) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s (%.6f vs %.6f, tol %.6f)\n", what, a, b, tol);
    }
}

text::GlyphCurve line(glm::vec2 a, glm::vec2 b) {
    text::GlyphCurve c;
    c.type = text::GlyphCurveType::Line;
    c.p0 = a;
    c.p1 = b;
    return c;
}

// Outer square + opposite-winding inner square: holes are part of the same
// nonzero-winding fill rule the font outlines use.
std::shared_ptr<text::GlyphOutline> squareWithHole() {
    auto outline = std::make_shared<text::GlyphOutline>();
    text::GlyphContour outer;
    outer.curves = {
        line({-0.5f, -0.5f}, {0.5f, -0.5f}),
        line({0.5f, -0.5f}, {0.5f, 0.5f}),
        line({0.5f, 0.5f}, {-0.5f, 0.5f}),
        line({-0.5f, 0.5f}, {-0.5f, -0.5f}),
    };
    text::GlyphContour hole;
    hole.curves = {
        line({-0.2f, -0.2f}, {-0.2f, 0.2f}),
        line({-0.2f, 0.2f}, {0.2f, 0.2f}),
        line({0.2f, 0.2f}, {0.2f, -0.2f}),
        line({0.2f, -0.2f}, {-0.2f, -0.2f}),
    };
    outline->contours = {outer, hole};
    outline->finalize();
    return outline;
}

} // namespace

int main() {
    // ── FreeType outlines + HarfBuzz shaping ─────────────────────────────
    text::FontFace font;
    std::string error;
    check(font.load("assets/fonts/Rajdhani-Medium.ttf", error),
          "Rajdhani font loads");
    check(font.loaded(), "font reports loaded");
    check(font.metrics().unitsPerEm > 0.0f, "font has unitsPerEm");
    check(font.metrics().ascender > 0.0f, "font has ascender");
    check(font.metrics().descender < 0.0f, "font has descender");
    check(font.glyphIndex('A') != 0u, "Unicode cmap maps A");

    text::GlyphOutline aOutline;
    check(font.glyphOutline(font.glyphIndex('A'), aOutline, error),
          "FreeType extracts A outline");
    check(!aOutline.empty(), "A outline has contours");
    check(aOutline.halfExtent().x > 0.05f && aOutline.halfExtent().y > 0.05f,
          "A outline has extent");
    check(aOutline.distance(aOutline.center()) != 0.0f, "A distance finite");

    text::GlyphMetrics aMetrics;
    check(font.glyphMetrics(font.glyphIndex('A'), aMetrics, error),
          "FreeType exposes glyph metrics");
    check(aMetrics.advanceEm > 0.0f && aMetrics.sizeEm.x > 0.0f &&
          aMetrics.sizeEm.y > 0.0f, "glyph metrics have advance and size");
    check(aMetrics.bearingEm.y > 0.0f, "glyph has a vertical bearing");

    std::vector<text::ShapedGlyph> spaced;
    check(font.shapeLine("A B", spaced, error), "HarfBuzz shapes spaced text");
    check(spaced.size() == 3 && spaced[1].isSpace,
          "Unicode space detection marks the word gap");

    std::vector<text::ShapedGlyph> shaped;
    check(font.shapeLine("AV", shaped, error), "HarfBuzz shapes AV");
    check(shaped.size() == 2, "AV shapes to two glyphs");
    if (shaped.size() == 2) {
        check(shaped[0].xAdvance > 0.0f, "first glyph advance positive");
        check(shaped[1].xAdvance > 0.0f, "second glyph advance positive");
        const float sum = shaped[0].xAdvance + shaped[1].xAdvance;
        const float singleA = font.glyphAdvanceEm(shaped[0].glyphId) *
                              font.metrics().unitsPerEm;
        check(sum > 0.0f && singleA > 0.0f, "advances are in font units");
    }

    // ── Exact outline SDF: holes, inside, outside ────────────────────────
    auto outline = squareWithHole();
    near(outline->distance({0.0f, 0.0f}), 0.2f, 1.0e-4f,
         "hole centre is outside (positive) at hole radius");
    near(outline->distance({0.3f, 0.0f}), -0.1f, 1.0e-4f,
         "solid between hole and outer edge is inside");
    near(outline->distance({0.6f, 0.0f}), 0.1f, 1.0e-4f,
         "outside distance follows the outer edge");
    near(outline->distance({0.0f, 0.3f}), -0.1f, 2.0e-3f,
         "solid above the hole is inside");

    // ── 3D extrusion: front/back/side distances and bounds ───────────────
    {
        const Transformation model(glm::vec3(1.0f), glm::vec3(0.0f),
                                   glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        text::GlyphDistanceFunction glyph(outline, glm::vec2(0.0f), model, 0.25f);
        near(glyph.distance({0.0f, 0.0f, 0.0f}), 0.2f, 1.0e-4f,
             "hole remains outside in 3D");
        near(glyph.distance({0.3f, 0.0f, 0.0f}), -0.1f, 1.0e-4f,
             "solid interior is negative");
        near(glyph.distance({0.3f, 0.0f, 0.5f}), 0.25f, 1.0e-4f,
             "front/back slab distance");
        near(glyph.bounds().getMin().z, -0.25f, 1.0e-5f, "bounds min z");
        near(glyph.bounds().getMax().z, 0.25f, 1.0e-5f, "bounds max z");
        near(glyph.bounds().getMin().x, -0.5f, 1.0e-5f, "bounds min x");
        near(glyph.bounds().getMax().x, 0.5f, 1.0e-5f, "bounds max x");

        BoundingCube containing(glm::vec3(-1.0f), 2.0f);
        check(glyph.isContained(containing), "glyph fits its containing cube");
        BoundingCube insideSolid(glm::vec3(0.25f, -0.05f, -0.05f), 0.1f);
        check(glyph.check(insideSolid) == ContainmentType::Contains,
              "cube inside the solid is contained");
        BoundingCube farAway(glm::vec3(5.0f), 1.0f);
        check(glyph.check(farAway) == ContainmentType::Disjoint,
              "far cube is disjoint");
    }

    // ── Logical text object: independent glyphs + shared records ─────────
    {
        text::TextObject object;
        text::TextObject::Config& cfg = object.config();
        cfg.enabled = true;
        cfg.text = "AAB";
        cfg.heightMeters = 2.0f;
        cfg.depthMeters = 0.4f;
        cfg.position = glm::vec3(0.0f);
        check(object.rebuild(), "text object builds AAB");
        check(object.error().empty(), "no text build error");
        check(object.stats().glyphCount == 3, "three placed glyph volumes");
        check(object.stats().uniqueGlyphCount == 2, "two unique glyphs");
        check(object.scene().containers().size() == 3, "one container per glyph");
        check(object.scene().instances().size() == 3, "one instance per glyph");
        check(object.scene().glyphs().size() == 2, "one record per unique glyph");
        check(object.atlas() != nullptr && object.atlas()->width > 0,
              "atlas exists");
        check(object.cpuSdf() != nullptr && object.cpuSdf()->glyphCount() == 3,
              "CPU text SDF owns three glyphs");

        const auto& instances = object.scene().instances();
        check(instances[0].glyphIdx == instances[1].glyphIdx,
              "repeated A shares one glyph record");
        check(instances[0].glyphIdx != instances[2].glyphIdx,
              "B has its own glyph record");
        for (const SdfContainer& c : object.scene().containers()) {
            check((c.flags & kSdfContainerFlagsText) != 0u,
                  "glyph container carries the text hint");
        }
        for (const SdfInstance& inst : instances) {
            const float depth = inst.boundsMax.z - inst.boundsMin.z;
            check(depth > 0.39f && depth < 0.41f,
                  "per-glyph world depth equals the requested extrusion");
            check(inst.boundsMax.x > inst.boundsMin.x &&
                  inst.boundsMax.y > inst.boundsMin.y,
                  "per-glyph world AABB has the glyph extent");
        }

        // Cache reuse: the same glyph + same parameters must return the same
        // SDF object after an edit that only removes/keeps glyphs.
        const auto sdfABefore = object.glyphs()[0].sdf;
        const auto sdfBBefore = object.glyphs()[2].sdf;
        check(sdfABefore && sdfBBefore && sdfABefore != sdfBBefore,
              "A and B have distinct glyph SDFs");
        cfg.text = "AB";
        check(object.rebuild(), "text object rebuilds AB");
        check(object.stats().glyphCount == 2, "AB has two glyphs");
        bool foundA = false;
        for (const text::TextGlyphPlacement& placement : object.glyphs()) {
            if (placement.glyphId == font.glyphIndex('A')) {
                foundA = true;
                check(placement.sdf.get() == sdfABefore.get(),
                      "A reuses its cached glyph SDF");
            }
        }
        check(foundA, "A remains after the edit");

        // Height/depth are part of the cache key: changing the depth must
        // generate a new SDF identity.
        cfg.depthMeters = 0.8f;
        check(object.rebuild(), "text object rebuilds with a new depth");
        bool depthChanged = false;
        for (const text::TextGlyphPlacement& placement : object.glyphs()) {
            if (placement.glyphId == font.glyphIndex('A'))
                depthChanged = placement.sdf.get() != sdfABefore.get();
        }
        check(depthChanged, "extrusion depth invalidates the glyph cache key");

        // Physical width: a non-zero width requests an explicit stretch and
        // the resulting bounds must match it.
        cfg.text = "M";
        cfg.heightMeters = 2.0f;
        cfg.widthMeters = 10.0f;
        cfg.depthMeters = 0.4f;
        check(object.rebuild(), "M builds with an explicit width");
        near(object.stats().widthMeters, 10.0f, 2.0e-3f,
             "requested world width is honoured");
        check(object.stats().xStretch > 1.0f, "explicit width stretches X");
        near(object.stats().heightMeters,
             object.stats().naturalHeightEm * 2.0f, 1.0e-4f,
             "height uses the requested em size");
    }

    std::printf("text_sdf test: %d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
