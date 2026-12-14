#include "TextObject.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "math/geometry/Transformation.hpp"
#include "sdf/types/SdfDefinition.hpp"
#include "sdf/types/SdfInstance.hpp"
#include "sdf/types/SdfMaterial.hpp"
#include "text/FontFace.hpp"
#include "text/GlyphAtlas.hpp"
#include "text/GlyphDistanceFunction.hpp"

namespace text {
namespace {

constexpr uint32_t kSdfPaddingPx = 6;
constexpr float kDefaultLineHeightEm = 1.2f;

std::vector<std::string_view> splitLines(const std::string& text) {
    std::vector<std::string_view> lines;
    size_t start = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '\n') {
            size_t end = i;
            if (end > start && text[end - 1] == '\r') --end;
            lines.push_back(std::string_view(text.data() + start, end - start));
            start = i + 1;
        }
    }
    return lines;
}

glm::quat rotationFromEulerXYZ(const glm::vec3& euler) {
    // Same R = Rx * Ry * Rz as sdfEulerMat() in the SDF shader and
    // SdfScene::rotationFromEuler().
    const glm::mat4 rx = glm::rotate(glm::mat4(1.0f), euler.x, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::mat4 ry = glm::rotate(glm::mat4(1.0f), euler.y, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 rz = glm::rotate(glm::mat4(1.0f), euler.z, glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::normalize(glm::quat_cast(glm::mat3(rx * ry * rz)));
}

} // namespace

TextObject::TextObject() = default;

TextObject::~TextObject() = default;

void TextObject::reloadFont() {
    loadedFontPath_.clear();
    font_.reset();
    dirty_ = true;
}

void TextObject::clearSceneOnly() {
    scene_.clear();
    atlas_.reset();
    cpuSdf_.reset();
    glyphs_.clear();
    bounds_ = BoundingBox();
    stats_ = TextStats{};
}

void TextObject::clearGenerated() {
    clearSceneOnly();
    error_.clear();
    dirty_ = true;
    ++revision_;
}

bool TextObject::ensureBuilt() {
    if (!dirty_) return error_.empty();
    return rebuild();
}

bool TextObject::rebuild() {
    dirty_ = false;
    error_.clear();
    clearSceneOnly();
    ++revision_;

    const Config& cfg = config_;
    if (!cfg.enabled || cfg.text.empty()) {
        return true;
    }

    if (!font_ || loadedFontPath_ != cfg.fontPath) {
        auto font = std::make_unique<FontFace>();
        std::string loadError;
        if (!font->load(cfg.fontPath, loadError)) {
            error_ = loadError;
            return false;
        }
        font_ = std::move(font);
        loadedFontPath_ = cfg.fontPath;
    }
    if (!font_ || !font_->loaded()) {
        error_ = "font is not loaded";
        return false;
    }

    const FontMetrics& metrics = font_->metrics();
    const float upem = std::max(metrics.unitsPerEm, 1.0f);
    const float lineSpacing = std::max(cfg.lineSpacing, 0.01f);
    const float lineHeightEm = std::max(metrics.lineHeightEm() * lineSpacing,
                                        kDefaultLineHeightEm * 0.01f);
    const float emSize = std::max(cfg.heightMeters * std::max(cfg.scale, 1.0e-4f), 1.0e-4f);
    const uint32_t ppem = static_cast<uint32_t>(std::clamp(
        static_cast<int>(std::lround(emSize * 96.0f)), 24, 192));
    const float heightMeters = std::max(cfg.heightMeters, 1.0e-4f);
    const float depthMeters = std::max(cfg.depthMeters, 1.0e-4f);
    const uint32_t heightMm = static_cast<uint32_t>(std::clamp(
        static_cast<int>(std::lround(heightMeters * 1000.0f)), 0, 1000000));
    const uint32_t depthMm = static_cast<uint32_t>(std::clamp(
        static_cast<int>(std::lround(depthMeters * 1000.0f)), 0, 1000000));

    const std::vector<std::string_view> lines = splitLines(cfg.text);
    std::vector<TextGlyphPlacement> placements;
    glm::vec2 boundsMin(std::numeric_limits<float>::max());
    glm::vec2 boundsMax(-std::numeric_limits<float>::max());

    for (size_t lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        std::vector<ShapedGlyph> shaped;
        std::string shapeError;
        if (!font_->shapeLine(lines[lineIndex], shaped, shapeError)) {
            error_ = shapeError;
            return false;
        }
        const float baselineY = -static_cast<float>(lineIndex) * lineHeightEm;
        float penX = 0.0f;
        for (const ShapedGlyph& shapedGlyph : shaped) {
            const float advance = shapedGlyph.xAdvance / upem +
                                  cfg.letterSpacingEm +
                                  (shapedGlyph.isSpace ? cfg.wordSpacingEm : 0.0f);
            if (shapedGlyph.glyphId != 0u && !shapedGlyph.isSpace) {
                GlyphOutline outline;
                std::string outlineError;
                if (font_->glyphOutline(shapedGlyph.glyphId, outline, outlineError) &&
                    !outline.empty()) {
                    const float xOffset = shapedGlyph.xOffset / upem;
                    const float yOffset = shapedGlyph.yOffset / upem;
                    GlyphSdfKey key;
                    key.fontHash = font_->fontHash();
                    key.glyphId = shapedGlyph.glyphId;
                    key.pixelsPerEm = ppem;
                    key.heightMillimeters = heightMm;
                    key.depthMillimeters = depthMm;
                    std::shared_ptr<const GlyphSdf> sdf = cache_.get(
                        key, std::make_shared<GlyphOutline>(std::move(outline)),
                        kSdfPaddingPx);
                    if (sdf && sdf->outline() && !sdf->outline()->empty()) {
                        TextGlyphPlacement placement;
                        placement.glyphId = shapedGlyph.glyphId;
                        placement.cluster = shapedGlyph.cluster;
                        placement.isSpace = false;
                        placement.penEm = glm::vec2(penX, baselineY);
                        placement.sdf = std::move(sdf);
                        const glm::vec2 center = placement.sdf->outlineCenterEm;
                        placement.localCenterEm = glm::vec3(
                            penX + xOffset + center.x,
                            baselineY + yOffset + center.y,
                            0.0f);
                        const glm::vec2 half = placement.sdf->outline()->halfExtent();
                        const glm::vec2 center2(placement.localCenterEm.x,
                                                placement.localCenterEm.y);
                        boundsMin = glm::min(boundsMin, center2 - half);
                        boundsMax = glm::max(boundsMax, center2 + half);
                        placements.push_back(std::move(placement));
                    }
                }
                // Glyphs without a vector outline (zero-width joiners, bitmap
                // emoji fallbacks, ...) contribute advance only; this is not a
                // text failure.
            }
            penX += advance;
        }
    }

    if (placements.empty()) {
        return true;
    }

    const glm::vec2 localCenter = (boundsMin + boundsMax) * 0.5f;
    const glm::vec2 naturalExtent = glm::max(boundsMax - boundsMin, glm::vec2(0.0f));
    const float uni = std::max(heightMeters * std::max(cfg.scale, 1.0e-4f), 1.0e-4f);
    float xStretch = 1.0f;
    if (cfg.widthMeters > 0.0f && naturalExtent.x > 1.0e-6f) {
        xStretch = cfg.widthMeters / (naturalExtent.x * uni);
        xStretch = std::clamp(xStretch, 1.0e-3f, 1.0e3f);
    }
    const float halfDepthLocal = std::max(
        depthMeters * 0.5f / std::max(uni * xStretch, 1.0e-6f), 0.0f);
    const glm::quat rotation = rotationFromEulerXYZ(cfg.rotation);

    // Unique glyph records: repeated characters share one SDF and one atlas
    // rectangle.
    std::vector<std::shared_ptr<const GlyphSdf>> uniqueGlyphs;
    std::unordered_map<const GlyphSdf*, uint32_t> recordOf;
    std::vector<uint32_t> recordIndex(placements.size(), 0u);
    for (size_t i = 0; i < placements.size(); ++i) {
        const GlyphSdf* key = placements[i].sdf.get();
        auto it = recordOf.find(key);
        if (it == recordOf.end()) {
            const uint32_t index = static_cast<uint32_t>(uniqueGlyphs.size());
            uniqueGlyphs.push_back(placements[i].sdf);
            recordOf.emplace(key, index);
            recordIndex[i] = index;
        } else {
            recordIndex[i] = it->second;
        }
    }

    std::vector<SdfGlyphRecord> records;
    std::string atlasError;
    std::shared_ptr<const SdfGlyphAtlas> atlas =
        GlyphAtlasBuilder::build(uniqueGlyphs, records, atlasError);
    if (!atlas) {
        error_ = atlasError.empty() ? "glyph atlas construction failed" : atlasError;
        return false;
    }

    scene_ = sdf_gpu::SdfScene{};
    scene_.setGlyphAtlas(atlas);

    SdfDefinition definition;
    definition.prim = SdfPrimitiveType::TextGlyph;
    definition.op = SdfOpType::Union;
    definition.params0 = glm::vec4(halfDepthLocal, 0.0f, 0.0f, 0.0f);
    definition.params1 = glm::vec4(0.0f);
    definition.deformFlags = 0u;
    definition.smoothK = 0.0f;
    scene_.addDefinition(definition);

    SdfMaterial material;
    material.mode = SdfMaterialType::Surface;
    material.baseColor = cfg.color;
    material.roughness = std::clamp(cfg.roughness, 0.0f, 1.0f);
    material.metallic = std::clamp(cfg.metallic, 0.0f, 1.0f);
    material.opacity = 1.0f;
    // The surface shading path adds emission * 0.2; a zero emission intensity
    // must not add an unintended glow to ordinary text.
    material.emissionIntensity = std::max(cfg.emissionIntensity, 0.0f);
    material.emission = (material.emissionIntensity > 0.0f)
        ? glm::vec3(cfg.color.x, cfg.color.y, cfg.color.z) * material.emissionIntensity
        : glm::vec3(0.0f);
    material.density = 1.0f;
    material.turbulence = 0.0f;
    material.riseSpeed = 0.0f;
    scene_.addMaterial(material);

    for (const SdfGlyphRecord& record : records) {
        scene_.addGlyph(record);
    }

    for (size_t i = 0; i < placements.size(); ++i) {
        TextGlyphPlacement& placement = placements[i];
        placement.recordIndex = recordIndex[i];
        const glm::vec3 local(placement.localCenterEm.x - localCenter.x,
                              placement.localCenterEm.y - localCenter.y,
                              0.0f);
        placement.localCenterEm = local;
        placement.worldPosition = cfg.position +
            rotation * glm::vec3(local.x * uni * xStretch, local.y * uni, 0.0f);

        SdfInstance instance;
        instance.position = placement.worldPosition;
        instance.rotation = cfg.rotation;
        instance.scale = uni;
        instance.radiusScale = xStretch;
        instance.heightScale = 1.0f;
        instance.intensity = 1.0f;
        instance.seed = static_cast<float>(i);
        instance.defIdx = 0u;
        instance.matIdx = 0u;
        instance.containerIdx = static_cast<uint32_t>(i);
        instance.glyphIdx = placement.recordIndex;

        const BoundingBox box = scene_.computeInstanceBounds(instance);
        scene_.addContainer(box.getMin(), box.getMax(), glm::uvec3(1u, 1u, 1u),
                            kSdfContainerFlagsText);
        scene_.addInstance(instance);
        placement.worldBounds = box;
    }
    scene_.rebuild();

    std::vector<std::unique_ptr<GlyphDistanceFunction>> glyphFields;
    glyphFields.reserve(placements.size());
    for (const TextGlyphPlacement& placement : placements) {
        const Transformation model(
            glm::vec3(uni * xStretch, uni, uni * xStretch),
            placement.worldPosition, rotation);
        glyphFields.push_back(std::make_unique<GlyphDistanceFunction>(
            placement.sdf->outline(), placement.sdf->outlineCenterEm,
            model, halfDepthLocal));
    }
    cpuSdf_ = std::make_unique<TextDistanceFunction>(std::move(glyphFields));
    bounds_ = cpuSdf_->bounds();

    atlas_ = std::move(atlas);
    glyphs_ = std::move(placements);

    stats_.glyphCount = static_cast<uint32_t>(glyphs_.size());
    stats_.uniqueGlyphCount = static_cast<uint32_t>(uniqueGlyphs.size());
    stats_.atlasWidth = atlas_->width;
    stats_.atlasHeight = atlas_->height;
    stats_.pixelsPerEm = ppem;
    stats_.naturalWidthEm = naturalExtent.x;
    stats_.naturalHeightEm = naturalExtent.y;
    stats_.widthMeters = naturalExtent.x * uni * xStretch;
    stats_.heightMeters = naturalExtent.y * uni;
    stats_.depthMeters = depthMeters;
    stats_.xStretch = xStretch;
    return true;
}

} // namespace text
