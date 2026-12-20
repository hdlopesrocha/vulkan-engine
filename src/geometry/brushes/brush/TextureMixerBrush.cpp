#include "src/geometry/brushes/brush/TextureMixerBrush.hpp"
#include "src/core/types/BrushIndex.hpp"

#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/geometry/materials/TextureMaterialMixer.hpp"
#include "src/geometry/octree/OctreeNode.hpp"

TextureMixerBrush::TextureMixerBrush(MaterialMixLibrary& library, uint32_t mixerId,
                                     int fallbackBrush, glm::vec3 hsv, float blendFactor)
    : library_(library), mixerId_(mixerId), fallbackBrush_(fallbackBrush),
      hsv_(hsv), blendFactor_(blendFactor) {}

int TextureMixerBrush::paint(const OctreeNode& o) const {
    const int target = library_.bindTextureMixer(mixerId_);
    const int fallback = target >= 0 ? target : fallbackBrush_;
    if (blendFactor_ <= 0.0f || mixerId_ >= library_.textureMixerCount() ||
        !isValidBrush(o.getBrush()))
        return fallback;

    const MaterialMixReference existing =
        library_.resolve(static_cast<uint32_t>(brushBaseIndex(o.getBrush())));
    if (existing.mode != MaterialMixMode::TextureMix ||
        existing.index >= library_.textureMixerCount())
        return fallback;

    TextureMaterialMixer base = library_.textureMixer(existing.index);
    const TextureMaterialMixer incoming = library_.textureMixer(mixerId_);
    const TextureMaterialMixer combined = TextureMaterialMixer::blended(base, incoming, blendFactor_);
    const int mixerId = library_.getOrCreateTextureMixer(combined);
    if (mixerId < 0) return fallback;
    const int brush = library_.bindTextureMixer(static_cast<uint32_t>(mixerId));
    return brush >= 0 ? brush : fallback;
}

int TextureMixerBrush::paint(const OctreeNode& o, const glm::vec3&) const {
    return paint(o);
}

glm::vec3 TextureMixerBrush::paintHSV(const OctreeNode&) const { return hsv_; }
