#pragma once
#include "../../math/BrushPainter.hpp"

// Terrain material classifier (height + slope + Perlin biome -> material
// index).
//
// The classification itself runs on the GPU (shaders/includes/LandBrush.glsl)
// per vertex, dispatched by the octree topology compute (OctreeTriangles.comp)
// where the surface position and normal are already available. On the CPU the
// painter only marks the node with LAND_BRUSH_INDEX.
class LandBrush : public BrushPainter {
public:
    LandBrush() = default;
    // Optional explicit mixer mode: paint a shared Texture Mixer brush index
    // instead of deferring classification to the GPU. The default constructor
    // keeps the original LAND_BRUSH_INDEX behaviour.
    explicit LandBrush(int textureMixerBrush,
                       glm::vec3 hsv = glm::vec3(0.0f, 0.5f, 0.5f));

    void setTextureMixerBrush(int brush, glm::vec3 hsv = glm::vec3(0.0f, 0.5f, 0.5f));
    int textureMixerBrush() const { return textureMixerBrush_; }

    int paint(const OctreeNode &o) const override;
    glm::vec3 paintHSV(const OctreeNode &o) const override;

private:
    int textureMixerBrush_ = -1;
    glm::vec3 hsv_ = glm::vec3(0.0f, 0.5f, 0.5f);
};
