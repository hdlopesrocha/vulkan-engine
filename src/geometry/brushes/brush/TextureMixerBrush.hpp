#pragma once

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"

class MaterialMixLibrary;

// Paints a shared explicit-weight Texture Mixer. When the node already carries
// a texture mix, the new mixer is blended with the existing composition
// (weight `blendFactor` for the incoming contributions) and the result is
// deduplicated into the library, so consecutive strokes produce predictable
// transitions without duplicating texture data or allocating per-node state.
class TextureMixerBrush : public BrushPainter {
public:
    TextureMixerBrush(MaterialMixLibrary& library, uint32_t mixerId,
                      int fallbackBrush, glm::vec3 hsv = glm::vec3(0.0f, 0.5f, 0.5f),
                      float blendFactor = 0.5f);

    int paint(const OctreeNode& o) const override;
    int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override;
    glm::vec3 paintHSV(const OctreeNode& o) const override;

private:
    MaterialMixLibrary& library_;
    uint32_t mixerId_ = 0;
    int fallbackBrush_ = 0;
    glm::vec3 hsv_ = glm::vec3(0.0f, 0.5f, 0.5f);
    float blendFactor_ = 0.5f;
};
