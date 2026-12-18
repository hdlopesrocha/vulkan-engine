#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/types/SdfGlyphAtlas.hpp"
#include "src/geometry/sdf/types/SdfScene.hpp"
#include "src/geometry/text/GlyphCache.hpp"
#include "src/geometry/text/GlyphSdf.hpp"
#include "src/geometry/text/TextDistanceFunction.hpp"

// One placed glyph inside a text object. It keeps its own SDF, its own world
// bounding box, its own local transform and its own glyph identity; the text
// object simply groups them and produces one GPU SdfScene where every glyph is
// a separate container + instance.
namespace text {

class FontFace;

struct TextGlyphPlacement {
    uint32_t glyphId = 0;
    uint32_t cluster = 0;
    uint32_t recordIndex = 0;
    bool isSpace = false;
    glm::vec2 penEm{0.0f};          // shaping pen before this glyph
    glm::vec3 localCenterEm{0.0f};  // relative to the text object's centre
    glm::vec3 worldPosition{0.0f};
    BoundingBox worldBounds;
    std::shared_ptr<const GlyphSdf> sdf;
};

struct TextStats {
    uint32_t glyphCount = 0;
    uint32_t uniqueGlyphCount = 0;
    uint32_t atlasWidth = 0;
    uint32_t atlasHeight = 0;
    uint32_t pixelsPerEm = 0;
    float naturalWidthEm = 0.0f;
    float naturalHeightEm = 0.0f;
    float widthMeters = 0.0f;
    float heightMeters = 0.0f;
    float depthMeters = 0.0f;
    float xStretch = 1.0f;
};

// Logical scene object: a UTF-8 string shaped with HarfBuzz, laid out from font
// metrics, rendered as one extruded SDF volume per required glyph. Only glyphs
// present in the string generate geometry; repeated glyphs reuse one cached
// SDF and one atlas record. Editing the string/font/size/depth rebuilds the
// layout and reuses every still-compatible cached glyph.
//
// All world dimensions are metres. Layout runs in em units; FontMetrics maps
// the requested em size to world scale, so no pixel/point size is ever a final
// world dimension. The text lies in the local XY plane and extrudes along
// local Z, matching ExtrudeDistanceFunction.
class TextObject {
public:
    struct Config {
        bool enabled = false;
        std::string fontPath = "assets/fonts/Rajdhani-Medium.ttf";
        std::string text;
        // Typographic em size in metres (the classic "font size"). The actual
        // glyph bounds can be smaller, exactly as in normal typesetting.
        float heightMeters = 1.0f;
        // Final world width; 0 = natural width (uniform typographic scale).
        // A non-zero value requests an explicit horizontal stretch.
        float widthMeters = 0.0f;
        float depthMeters = 0.10f;
        float letterSpacingEm = 0.0f;
        float wordSpacingEm = 0.0f;
        float lineSpacing = 1.0f;
        // World centre of the laid-out glyph bounds (not the baseline).
        glm::vec3 position{0.0f, 1.0f, 0.0f};
        // XYZ euler radians, R = Rx * Ry * Rz (the SdfModel convention).
        glm::vec3 rotation{0.0f};
        float scale = 1.0f;
        glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
        float roughness = 0.45f;
        float metallic = 0.0f;
        float emissionIntensity = 0.0f;
    };

    TextObject();
    ~TextObject();

    TextObject(const TextObject&) = delete;
    TextObject& operator=(const TextObject&) = delete;

    Config& config() { return config_; }
    const Config& config() const { return config_; }
    void markDirty() { dirty_ = true; }
    bool dirty() const { return dirty_; }
    // Drops the loaded face and forces the next rebuild to re-read the font
    // file (the cache still keys by content hash, so unchanged glyphs reuse
    // their SDFs after the reload).
    void reloadFont();

    // Rebuilds only when dirty. Returns false and fills error() when the font
    // or outline cannot be produced; the previous successful scene is cleared
    // so a stale string is never rendered under the new configuration.
    bool ensureBuilt();
    bool rebuild();

    const sdf_gpu::SdfScene& scene() const { return scene_; }
    const std::shared_ptr<const SdfGlyphAtlas>& atlas() const { return atlas_; }
    const TextDistanceFunction* cpuSdf() const { return cpuSdf_.get(); }
    const BoundingBox& bounds() const { return bounds_; }
    const std::vector<TextGlyphPlacement>& glyphs() const { return glyphs_; }
    const TextStats& stats() const { return stats_; }
    const std::string& error() const { return error_; }
    uint64_t revision() const { return revision_; }

private:
    void clearSceneOnly();

    Config config_;
    bool dirty_ = true;
    std::unique_ptr<FontFace> font_;
    std::string loadedFontPath_;
    GlyphCache cache_;
    sdf_gpu::SdfScene scene_;
    std::shared_ptr<const SdfGlyphAtlas> atlas_;
    std::unique_ptr<TextDistanceFunction> cpuSdf_;
    std::vector<TextGlyphPlacement> glyphs_;
    BoundingBox bounds_;
    TextStats stats_;
    std::string error_;
    uint64_t revision_ = 0u;
};

} // namespace text
