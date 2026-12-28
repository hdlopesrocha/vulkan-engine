#pragma once

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"

class EnvironmentalField;
class OctreeNode;

// Material-only brush used with PaintSignedDistanceOperation to paint road
// and path surfaces/shoulders onto the existing opaque terrain octree. It
// preserves SDF geometry and resolves surface materials through the existing
// SceneMaterialTable indices, with geological adaptation from the shared
// EnvironmentalField. The legacy terrain/water/river brush is used outside the
// road core/shoulder so terrain material and procedural mapping stay intact.
class RoadPaintBrush : public BrushPainter {
public:
    RoadPaintBrush(const BrushPainter& baseBrush,
                   const LinearFeatureNetwork& network,
                   const EnvironmentalField* environmentField);

    int paint(const OctreeNode& o) const override;
    int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override;
    glm::vec3 paintHSV(const OctreeNode& o) const override;

private:
    const BrushPainter& base_;
    const LinearFeatureNetwork& network_;
    const EnvironmentalField* environment_ = nullptr;
};
