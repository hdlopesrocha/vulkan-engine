#include "src/geometry/sdf/primitives/SatelliteDistance.hpp"

#include <algorithm>
#include <limits>

SatelliteDistance::SatelliteDistance(const std::string &imagePath,
                                     const BoundingBox &worldBounds,
                                     float minElevation, float maxElevation)
    : SignedDistanceFunction(worldBounds.getCenter(), Transformation()),
      surface_(imagePath, worldBounds, minElevation, maxElevation),
      // A failed load reports a zero footprint; keep the HeightMap step valid
      // and let isLoaded()/distance() turn the field into an empty shape.
      heightMap_(surface_, worldBounds, std::max(surface_.minimumCellSize(), 1.0f)) {}

SatelliteDistance::SatelliteDistance(
    const std::vector<std::string> &sourcePaths, const BoundingBox &worldBounds,
    glm::dvec2 geoOrigin, const std::string &targetSrs, float targetPixelSize,
    float minElevation, float maxElevation)
    : SignedDistanceFunction(worldBounds.getCenter(), Transformation()),
      surface_(sourcePaths, worldBounds, geoOrigin, targetSrs, targetPixelSize,
               minElevation, maxElevation),
      heightMap_(surface_, worldBounds, std::max(surface_.minimumCellSize(), 1.0f)) {}

float SatelliteDistance::distance(const glm::vec3 &p) const {
    if (!isLoaded()) return std::numeric_limits<float>::infinity();
    return heightMap_.distance(p);
}

HeightFieldColumn SatelliteDistance::sampleColumn(float x, float z) const {
    return heightMap_.sampleColumn(x, z);
}

float SatelliteDistance::distanceFromColumn(const glm::vec3 &p,
                                            const HeightFieldColumn &column) const {
    if (!isLoaded()) return std::numeric_limits<float>::infinity();
    return heightMap_.distance(p, column);
}

glm::vec3 SatelliteDistance::getCenter() const {
    return m_center;
}

ContainmentType SatelliteDistance::check(const BoundingCube &cube) const {
    (void)cube;
    return ContainmentType::Intersects;
}

bool SatelliteDistance::isContained(const BoundingCube &cube) const {
    (void)cube;
    return false;
}
