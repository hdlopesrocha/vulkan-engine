#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/HeightMap.hpp"
#include "src/core/math/RasterHeightFunction.hpp"

// Signed distance to a satellite-derived raster heightmap.
//
// The image is a 16-bit single-channel PNG decoded by RasterHeightFunction and
// turned into a height field in metres: X is east, Z is south and Y is the
// elevation above sea level. `worldBounds` maps the raster onto the terrain,
// and the SDF step is derived from the image resolution, so the field always
// samples at least one pixel per octree leaf.
//
// Like HeightMapDistanceFunction the field is infinite (the raster clamps at
// its border); callers clip it to a finite volume with an
// IntersectedDistanceFunction (box or sphere) before using it as an octree
// domain.
class SatelliteDistance : public SignedDistanceFunction,
                          public HeightFieldSurface,
                          public HeightFunction {
public:
    SatelliteDistance(const std::string &imagePath, const BoundingBox &worldBounds,
                      float minElevation, float maxElevation);
    // Runtime GDAL mosaic of GeoTIFF sources (the EU-DEM `/vsizip/` tiles are
    // opened one by one and warped to `targetSrs`). This is the Lisbon path;
    // `geoOrigin` is the target-SRS coordinate of world (0, 0).
    SatelliteDistance(const std::vector<std::string> &sourcePaths,
                      const BoundingBox &worldBounds, glm::dvec2 geoOrigin,
                      const std::string &targetSrs, float targetPixelSize,
                      float minElevation, float maxElevation);
    SatelliteDistance(const SatelliteDistance &) = delete;
    SatelliteDistance &operator=(const SatelliteDistance &) = delete;
    ~SatelliteDistance() override = default;

    float distance(const glm::vec3 &p) const override;
    float getHeightAt(float x, float z) const override {
        return surface_.getHeightAt(x, z);
    }
    HeightFieldColumn sampleColumn(float x, float z) const override;
    float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const override;
    glm::vec3 getCenter() const override;

    bool isInfinite() const override { return true; }
    const HeightFieldSurface *heightFieldSurface() const override { return this; }

    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;

    bool isLoaded() const { return surface_.isLoaded(); }
    const BoundingBox &bounds() const { return surface_.bounds(); }
    // Coarsest raster pixel footprint: the minimum octree tile size.
    float tileSize() const { return surface_.minimumCellSize(); }
    const std::string &error() const { return surface_.error(); }

private:
    // Declaration order matters: heightMap_ references surface_.
    RasterHeightFunction surface_;
    HeightMap heightMap_;
};
