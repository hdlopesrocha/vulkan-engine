#include "GeometricVoronoiCut.hpp"

#include <algorithm>
#include <cmath>

#include "../math/Common.hpp"
#include "../utils/VoronoiPattern.hpp"

namespace scene {

size_t applyGeometricVoronoiCuts(
    OctreeRaymarchTable& table,
    const std::vector<MaterialProperties>& materials) {
    size_t modified = 0;

    for (OctreeRaymarchNode& node : table.nodes) {
        const int materialIndex = node.meta.z;
        if (materialIndex < 0 ||
            static_cast<size_t>(materialIndex) >= materials.size()) {
            continue;
        }
        const MaterialProperties& material = materials[static_cast<size_t>(materialIndex)];
        if (!material.voronoiGeometric || material.displacementPattern != 4) {
            continue;
        }

        const float cellSize = std::max(material.displacementPatternRepeat, 1.0e-4f);
        const float gap = std::max(
            0.0f, std::abs(material.displacementPatternDisplacement) *
                      std::max(material.displacementStrength, 0.0f) *
                      std::clamp(material.displacementSegmentIntensity, 0.0f, 1.0f));

        const glm::vec3 cubeMin(node.cubeMinSize);
        const float cubeSize = node.cubeMinSize.w;
        if (cubeSize <= 0.0f) continue;

        float corners[8] = {
            node.sdf0.x, node.sdf0.y, node.sdf0.z, node.sdf0.w,
            node.sdf1.x, node.sdf1.y, node.sdf1.z, node.sdf1.w};

        bool changed = false;
        for (int corner = 0; corner < 8; ++corner) {
            if (!std::isfinite(corners[corner])) continue;
            const glm::vec3 position =
                cubeMin + glm::vec3(CUBE_CORNERS[corner]) * cubeSize;
            const float cellField = voronoiCellSdf(position, cellSize, gap);
            if (cellField > corners[corner]) {
                corners[corner] = cellField;
                changed = true;
            }
        }
        if (!changed) continue;

        node.sdf0 = glm::vec4(corners[0], corners[1], corners[2], corners[3]);
        node.sdf1 = glm::vec4(corners[4], corners[5], corners[6], corners[7]);
        ++modified;
    }

    return modified;
}

} // namespace scene
