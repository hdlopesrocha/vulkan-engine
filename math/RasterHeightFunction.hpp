#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "HeightFunction.hpp"
#include "geometry/BoundingBox.hpp"

// Height field backed by a raster image: a 16-bit PNG (stb) or a GeoTIFF read
// through GDAL when available. Application builds enable GDAL when
// `pkg-config --exists gdal`; the wide Lisbon DEM is a Float32 UTM GeoTIFF, so
// the loader uses libgdal instead of a pre-encoded PNG.
//
// PNG rasters store normalized elevation: pixel 0 is `minElevation` metres and
// pixel 65535 is `maxElevation` metres. GeoTIFF rasters store metres directly
// (Float32/Float64) or the same normalized 16-bit range; both are converted to
// the normalized grid here. The world box maps the image onto the terrain in
// metres with the image's top row on the box's minimum-Z (north) edge, so (x, z)
// use the engine's normal horizontal axes and Y is elevation.
// Sampling is bilinear and clamps at the raster border; the field is therefore
// defined everywhere and callers still clip it to a finite volume.
//
// `minimumCellSize()` reports the coarsest pixel footprint (metres per pixel,
// max of the two axes). It is the smallest octree leaf that does not
// undersample the image, so scene loaders use it as their `tileSize`.
class RasterHeightFunction : public HeightFunction {
public:
    // Loads and decodes `imagePath`, trying the usual runtime locations
    // (`path`, `bin/<path>`, `../<path>`). A failed load leaves the field at
    // `minElevation` and records `error()`; callers should check isLoaded().
    RasterHeightFunction(const std::string &imagePath, const BoundingBox &worldBounds,
                         float minElevation, float maxElevation);

    // Runtime GDAL mosaic: opens every source (a GeoTIFF, a `/vsizip/` EU-DEM
    // tile, ...) one by one, builds a VRT, warps it to `targetSrs` and reads
    // the target grid into memory. `geoOrigin` is the target-SRS coordinate of
    // world (0, 0), so the world bounds map onto the requested projected crop.
    // This is the Lisbon path: the EU-DEM zips are the primary source and the
    // prebuilt GeoTIFF is only a fallback.
    RasterHeightFunction(const std::vector<std::string> &sourcePaths,
                         const BoundingBox &worldBounds, glm::dvec2 geoOrigin,
                         const std::string &targetSrs, float targetPixelSize,
                         float minElevation, float maxElevation);

    float getHeightAt(float x, float z) const override;

    bool isLoaded() const { return imageWidth_ > 0 && imageHeight_ > 0; }
    int imageWidth() const { return imageWidth_; }
    int imageHeight() const { return imageHeight_; }
    glm::vec2 pixelSize() const { return pixelSize_; }
    // Coarsest ground footprint of one pixel; the minimum usable tile size.
    float minimumCellSize() const;
    const BoundingBox &bounds() const { return bounds_; }
    const std::string &error() const { return error_; }

private:
    std::vector<uint16_t> heights_;
    BoundingBox bounds_;
    glm::vec2 pixelSize_{0.0f};
    int imageWidth_ = 0;
    int imageHeight_ = 0;
    float minElevation_ = 0.0f;
    float maxElevation_ = 0.0f;
    std::string error_;
};
