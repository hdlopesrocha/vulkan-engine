#include "LandBrush.hpp"

#include "../../math/BrushMode.hpp"
#include "../../types/BrushIndex.hpp"

LandBrush::LandBrush(int textureMixerBrush, glm::vec3 hsv)
    : textureMixerBrush_(textureMixerBrush), hsv_(hsv) {}

void LandBrush::setTextureMixerBrush(int brush, glm::vec3 hsv) {
    textureMixerBrush_ = brush;
    hsv_ = hsv;
}

int LandBrush::paint(const OctreeNode& o) const {
    (void)o;
    return isValidBrush(textureMixerBrush_) ? textureMixerBrush_ : LAND_BRUSH_INDEX;
}

glm::vec3 LandBrush::paintHSV(const OctreeNode& o) const {
    (void)o;
    return isValidBrush(textureMixerBrush_) ? hsv_ : glm::vec3(0.0f, 0.5f, 0.5f);
}
