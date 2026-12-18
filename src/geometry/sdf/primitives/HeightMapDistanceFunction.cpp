#include "src/geometry/sdf/primitives/HeightMapDistanceFunction.hpp"
#include "src/core/math/HeightMap.hpp"

HeightMapDistanceFunction::HeightMapDistanceFunction(HeightMap * map_)
    : SignedDistanceFunction(map_->getCenter(), Transformation()), map(map_) {}

float HeightMapDistanceFunction::distance(const glm::vec3 &p) const {
    return distanceFromColumn(p, sampleColumn(p.x, p.z));
}

HeightFieldColumn HeightMapDistanceFunction::sampleColumn(float x, float z) const {
    return map->sampleColumn(x, z);
}

float HeightMapDistanceFunction::distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const {
    return map->distance(p, column);
}

glm::vec3 HeightMapDistanceFunction::getCenter() const {
    return m_center;
}

ContainmentType HeightMapDistanceFunction::check(const BoundingCube &cube) const {
    (void)cube;
    return ContainmentType::Intersects;
}

bool HeightMapDistanceFunction::isContained(const BoundingCube &cube) const {
    (void)cube;
    return false;
}
