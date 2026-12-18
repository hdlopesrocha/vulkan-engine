#include "src/core/math/HeightMap.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/Math.hpp"

HeightMap::HeightMap(const HeightFunction &func_, BoundingBox box, float step_)  : BoundingBox(box), step(step_), func(func_){

}

HeightFieldColumn HeightMap::sampleColumn(float x, float z) const {
    const float h = func.getHeightAt(x, z);

    const float h_xp = func.getHeightAt(x + step, z);
    const float h_xm = func.getHeightAt(x - step, z);
    const float h_zp = func.getHeightAt(x, z + step);
    const float h_zm = func.getHeightAt(x, z - step);

    const float dhdx = (h_xp - h_xm) / (2.0f * step);
    const float dhdz = (h_zp - h_zm) / (2.0f * step);

    HeightFieldColumn column;
    column.height = h;
    column.normal = glm::normalize(glm::vec3(-dhdx, 1.0f, -dhdz));
    return column;
}

float HeightMap::distance(const glm::vec3 p, const HeightFieldColumn &column) const {
    const glm::vec3 delta = p - glm::vec3(p.x, column.height, p.z);

    return glm::dot(delta, column.normal);
}

float HeightMap::distance(const glm::vec3 p) const {
    return distance(p, sampleColumn(p.x, p.z));
}
