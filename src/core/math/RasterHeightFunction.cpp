#include "src/core/math/RasterHeightFunction.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iostream>
#include <iterator>
#include <mutex>
#include <utility>

#include <stb/stb_image.h>

#ifdef HAVE_GDAL
#include <cpl_error.h>
#include <cpl_string.h>
#include <gdal.h>
#include <gdal_utils.h>
#include <gdal_priv.h>
#endif

namespace {

// Same runtime search order used by the SVG loader: the app runs from bin/,
// while headless tools may run from the repository root.
constexpr const char *kPathPrefixes[] = {"", "bin/", "../"};

bool isGeoTiff(const std::string &path) {
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot + 1);
    for (char &c : ext) c = static_cast<char>(std::tolower(c));
    return ext == "tif" || ext == "tiff";
}

#ifdef HAVE_GDAL
// Resolves a GDAL source the same way the app resolves other runtime assets:
// direct path first, then bin/ and ../. `/vsi` paths are absolute virtual
// paths and bypass the prefix search.
GDALDatasetH openGdalSource(const std::string &rawPath, std::string &resolvedPath) {
    const bool virtualOrAbsolute =
        !rawPath.empty() &&
        (rawPath[0] == '/' || rawPath.rfind("/vsi", 0) == 0);
    const int prefixCount =
        virtualOrAbsolute ? 1 : static_cast<int>(std::size(kPathPrefixes));
    for (int i = 0; i < prefixCount; ++i) {
        const std::string candidate =
            virtualOrAbsolute ? rawPath
                              : std::string(kPathPrefixes[i]) + rawPath;
        GDALDatasetH dataset = GDALOpen(candidate.c_str(), GA_ReadOnly);
        if (dataset != nullptr) {
            resolvedPath = candidate;
            return dataset;
        }
    }
    return nullptr;
}

// Normalizes metres into the 16-bit field RasterHeightFunction samples.
void normalizeMetres(const std::vector<float> &metres, float minElevation,
                     float maxElevation, std::vector<uint16_t> &heights) {
    heights.resize(metres.size());
    const float span = maxElevation - minElevation;
    for (size_t i = 0; i < metres.size(); ++i) {
        const float elevation = std::clamp(metres[i], minElevation, maxElevation);
        const float normalized =
            span > 0.0f ? (elevation - minElevation) / span : 0.0f;
        heights[i] = static_cast<uint16_t>(
            std::clamp(normalized, 0.0f, 1.0f) * 65535.0f + 0.5f);
    }
}

// Opens every source one by one, mosaics them through a VRT, warps the
// mosaic to the requested projected grid and reads the result into metres.
bool readGeoTiffSources(const std::vector<std::string> &sourcePaths,
                        const BoundingBox &bounds, glm::dvec2 geoOrigin,
                        const std::string &targetSrs, float targetPixelSize,
                        std::vector<float> &values, int &width, int &height,
                        glm::vec2 &pixelSize, std::string &error) {
    static std::once_flag registerOnce;
    std::call_once(registerOnce, []() { GDALAllRegister(); });

    CPLPushErrorHandler(CPLQuietErrorHandler);

    std::vector<std::string> opened;
    opened.reserve(sourcePaths.size());
    for (const std::string &source : sourcePaths) {
        std::string resolved;
        GDALDatasetH dataset = openGdalSource(source, resolved);
        if (dataset == nullptr) {
            std::cerr << "RasterHeightFunction: cannot open GDAL source '"
                      << source << "'" << std::endl;
            continue;
        }
        GDALClose(dataset);
        opened.push_back(std::move(resolved));
    }
    if (opened.empty()) {
        error = "no readable GeoTIFF tile found";
        CPLPopErrorHandler();
        return false;
    }

    std::vector<const char *> names;
    names.reserve(opened.size());
    for (const std::string &path : opened) names.push_back(path.c_str());

    char **vrtArgv = nullptr;
    vrtArgv = CSLAddString(vrtArgv, "-resolution");
    vrtArgv = CSLAddString(vrtArgv, "highest");
    GDALBuildVRTOptions *vrtOptions = GDALBuildVRTOptionsNew(vrtArgv, nullptr);
    CSLDestroy(vrtArgv);
    GDALDatasetH mosaic = GDALBuildVRT(
        "", static_cast<int>(names.size()), nullptr, names.data(), vrtOptions,
        nullptr);
    GDALBuildVRTOptionsFree(vrtOptions);
    if (mosaic == nullptr) {
        error = "GDAL could not build the GeoTIFF VRT mosaic: " +
                std::string(CPLGetLastErrorMsg());
        CPLPopErrorHandler();
        return false;
    }

    const glm::vec3 min = bounds.getMin();
    const glm::vec3 max = bounds.getMax();
    const double minEasting = geoOrigin.x + static_cast<double>(min.x);
    const double maxEasting = geoOrigin.x + static_cast<double>(max.x);
    const double maxNorthing = geoOrigin.y - static_cast<double>(min.z);
    const double minNorthing = geoOrigin.y - static_cast<double>(max.z);

    char **warpArgv = nullptr;
    const auto addArg = [&warpArgv](const std::string &value) {
        warpArgv = CSLAddString(warpArgv, value.c_str());
    };
    addArg("-of");
    addArg("MEM");
    addArg("-t_srs");
    addArg(targetSrs);
    addArg("-te");
    addArg(std::to_string(minEasting));
    addArg(std::to_string(minNorthing));
    addArg(std::to_string(maxEasting));
    addArg(std::to_string(maxNorthing));
    addArg("-tr");
    addArg(std::to_string(targetPixelSize));
    addArg(std::to_string(targetPixelSize));
    addArg("-r");
    addArg("bilinear");
    addArg("-ot");
    addArg("Float32");
    addArg("-dstnodata");
    addArg("-200");

    GDALWarpAppOptions *warpOptions = GDALWarpAppOptionsNew(warpArgv, nullptr);
    CSLDestroy(warpArgv);
    int usageError = 0;
    GDALDatasetH warped = GDALWarp("", nullptr, 1, &mosaic, warpOptions,
                                   &usageError);
    GDALWarpAppOptionsFree(warpOptions);
    GDALClose(mosaic);
    if (warped == nullptr || usageError) {
        if (warped != nullptr) GDALClose(warped);
        error = "GDAL could not warp the GeoTIFF mosaic: " +
                std::string(CPLGetLastErrorMsg());
        CPLPopErrorHandler();
        return false;
    }

    width = GDALGetRasterXSize(warped);
    height = GDALGetRasterYSize(warped);
    GDALRasterBandH band = GDALGetRasterBand(warped, 1);
    if (width <= 0 || height <= 0 || band == nullptr) {
        GDALClose(warped);
        error = "GDAL warp produced an empty raster";
        CPLPopErrorHandler();
        return false;
    }

    values.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0.0f);
    const CPLErr readError =
        GDALRasterIO(band, GF_Read, 0, 0, width, height, values.data(), width,
                     height, GDT_Float32, 0, 0);
    GDALClose(warped);
    CPLPopErrorHandler();
    if (readError != CE_None) {
        error = "GDAL band read failed";
        return false;
    }

    pixelSize = glm::vec2(targetPixelSize, targetPixelSize);
    std::cout << "RasterHeightFunction: opened " << opened.size()
              << " GeoTIFF source(s) with GDAL" << std::endl;
    return true;
}

// Reads one Float32 band in metres. `flow` is the raster's geotransform-derived
// pixel size. GDAL is the source of truth for the wide Lisbon DEM; the image is
// already on the target UTM grid, so no runtime reprojection is needed.
bool readGeoTiff(const std::string &path, std::vector<float> &values,
                 int &width, int &height, glm::vec2 &pixelSize,
                 std::string &error) {
    static std::once_flag registerOnce;
    std::call_once(registerOnce, []() { GDALAllRegister(); });

    CPLPushErrorHandler(CPLQuietErrorHandler);
    GDALDataset *dataset =
        static_cast<GDALDataset *>(GDALOpen(path.c_str(), GA_ReadOnly));
    if (dataset == nullptr) {
        CPLPopErrorHandler();
        error = "GDAL cannot open '" + path + "'";
        return false;
    }
    width = dataset->GetRasterXSize();
    height = dataset->GetRasterYSize();
    if (width <= 0 || height <= 0 || dataset->GetRasterCount() < 1) {
        GDALClose(dataset);
        CPLPopErrorHandler();
        error = "GDAL raster has no data band";
        return false;
    }

    GDALRasterBand *band = dataset->GetRasterBand(1);
    const GDALDataType type = band->GetRasterDataType();
    values.assign(static_cast<size_t>(width) * height, 0.0f);
    const CPLErr readError = band->RasterIO(
        GF_Read, 0, 0, width, height, values.data(), width, height,
        GDT_Float32, 0, 0);
    if (readError != CE_None) {
        GDALClose(dataset);
        CPLPopErrorHandler();
        error = "GDAL band read failed";
        return false;
    }

    // A UInt16 source is still the old normalized encoding (0..65535); a
    // floating source stores metres directly.
    if (type == GDT_UInt16 || type == GDT_Byte) {
        const float scale = (type == GDT_Byte) ? 255.0f : 65535.0f;
        for (float &value : values) value /= scale;
    }

    double transform[6] = {0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
    if (dataset->GetGeoTransform(transform) == CE_None) {
        pixelSize = glm::vec2(static_cast<float>(std::abs(transform[1])),
                              static_cast<float>(std::abs(transform[5])));
    }
    GDALClose(dataset);
    CPLPopErrorHandler();
    return true;
}
#endif

}  // namespace


RasterHeightFunction::RasterHeightFunction(const std::string &imagePath,
                                           const BoundingBox &worldBounds,
                                           float minElevation, float maxElevation)
    : bounds_(worldBounds), minElevation_(minElevation), maxElevation_(maxElevation) {
    if (maxElevation_ < minElevation_) std::swap(maxElevation_, minElevation_);

    const glm::vec3 length = bounds_.getLength();
    if (length.x <= 0.0f || length.z <= 0.0f) {
        error_ = "world bounds must have a non-zero X/Z extent";
        std::cerr << "RasterHeightFunction: " << error_ << std::endl;
        return;
    }

    unsigned short *decoded = nullptr;
    std::string resolvedPath;
    bool usedGdal = false;
#ifdef HAVE_GDAL
    if (isGeoTiff(imagePath)) {
        for (const char *prefix : kPathPrefixes) {
            const std::string candidate = std::string(prefix) + imagePath;
            std::vector<float> metres;
            std::string gdalError;
            glm::vec2 gdalPixel{0.0f};
            if (!readGeoTiff(candidate, metres, imageWidth_, imageHeight_,
                             gdalPixel, gdalError)) {
                continue;
            }
            normalizeMetres(metres, minElevation_, maxElevation_, heights_);
            if (gdalPixel.x > 0.0f && gdalPixel.y > 0.0f) {
                pixelSize_ = gdalPixel;
            }
            resolvedPath = candidate;
            usedGdal = true;
            break;
        }
    }
#endif

    if (!usedGdal) {
        for (const char *prefix : kPathPrefixes) {
            const std::string candidate = std::string(prefix) + imagePath;
            int width = 0;
            int height = 0;
            int channels = 0;
            decoded = stbi_load_16(candidate.c_str(), &width, &height, &channels, 1);
            if (decoded != nullptr) {
                imageWidth_ = width;
                imageHeight_ = height;
                resolvedPath = candidate;
                break;
            }
        }

        if (decoded == nullptr || imageWidth_ <= 0 || imageHeight_ <= 0) {
            error_ = "cannot read heightmap image '" + imagePath + "': " +
                     (stbi_failure_reason() != nullptr ? stbi_failure_reason()
                                                       : "unknown error");
            std::cerr << "RasterHeightFunction: " << error_ << std::endl;
            return;
        }

        heights_.assign(decoded,
                        decoded + static_cast<size_t>(imageWidth_) * imageHeight_);
        stbi_image_free(decoded);
    }

    if (pixelSize_.x <= 0.0f || pixelSize_.y <= 0.0f) {
        pixelSize_ = glm::vec2(length.x / static_cast<float>(imageWidth_),
                               length.z / static_cast<float>(imageHeight_));
    }
    std::cout << "RasterHeightFunction: loaded " << resolvedPath << " ("
              << imageWidth_ << "x" << imageHeight_ << ", " << pixelSize_.x
              << "x" << pixelSize_.y << " m/pixel, elevation "
              << minElevation_ << ".." << maxElevation_ << " m"
              << (usedGdal ? ", GDAL GeoTIFF" : ", stb image") << ")"
              << std::endl;
}

RasterHeightFunction::RasterHeightFunction(
    const std::vector<std::string> &sourcePaths, const BoundingBox &worldBounds,
    glm::dvec2 geoOrigin, const std::string &targetSrs, float targetPixelSize,
    float minElevation, float maxElevation)
    : bounds_(worldBounds), minElevation_(minElevation),
      maxElevation_(maxElevation) {
    if (maxElevation_ < minElevation_) std::swap(maxElevation_, minElevation_);

    const glm::vec3 length = bounds_.getLength();
    if (length.x <= 0.0f || length.z <= 0.0f) {
        error_ = "world bounds must have a non-zero X/Z extent";
        std::cerr << "RasterHeightFunction: " << error_ << std::endl;
        return;
    }
    if (sourcePaths.empty()) {
        error_ = "no GeoTIFF sources provided";
        std::cerr << "RasterHeightFunction: " << error_ << std::endl;
        return;
    }
    if (targetPixelSize <= 0.0f) {
        error_ = "target pixel size must be positive";
        std::cerr << "RasterHeightFunction: " << error_ << std::endl;
        return;
    }

#ifdef HAVE_GDAL
    std::vector<float> metres;
    std::string gdalError;
    glm::vec2 gdalPixel{0.0f};
    if (readGeoTiffSources(sourcePaths, worldBounds, geoOrigin, targetSrs,
                           targetPixelSize, metres, imageWidth_, imageHeight_,
                           gdalPixel, gdalError)) {
        // The script treats sea/nodata as a flat -200 m seabed; mirror that
        // here so the runtime path and the committed GeoTIFF agree.
        for (float &value : metres) {
            if (!std::isfinite(value) || value <= 0.0f) value = -200.0f;
        }
        normalizeMetres(metres, minElevation_, maxElevation_, heights_);
        pixelSize_ = gdalPixel;
        std::cout << "RasterHeightFunction: loaded " << sourcePaths.size()
                  << " GeoTIFF source(s) through GDAL (runtime VRT + warp, "
                  << imageWidth_ << "x" << imageHeight_ << ", "
                  << pixelSize_.x << "x" << pixelSize_.y << " m/pixel, "
                  << targetSrs << ")" << std::endl;
        return;
    }
    error_ = gdalError;
#else
    error_ = "built without GDAL; cannot read EU-DEM tile archives";
#endif
    std::cerr << "RasterHeightFunction: " << error_ << std::endl;
}

float RasterHeightFunction::getHeightAt(float x, float z) const {
    if (!isLoaded()) return minElevation_;

    const glm::vec3 min = bounds_.getMin();
    // Map world metres to pixel centres: pixel 0 covers the first cell, so its
    // centre sits half a pixel inside the box edge.
    const float px = (x - min.x) / pixelSize_.x - 0.5f;
    const float pz = (z - min.z) / pixelSize_.y - 0.5f;
    const float cx = std::clamp(px, 0.0f, static_cast<float>(imageWidth_ - 1));
    const float cz = std::clamp(pz, 0.0f, static_cast<float>(imageHeight_ - 1));

    const int x0 = static_cast<int>(std::floor(cx));
    const int z0 = static_cast<int>(std::floor(cz));
    const int x1 = std::min(x0 + 1, imageWidth_ - 1);
    const int z1 = std::min(z0 + 1, imageHeight_ - 1);
    const float tx = cx - static_cast<float>(x0);
    const float tz = cz - static_cast<float>(z0);

    const auto sample = [this](int ix, int iz) {
        return static_cast<float>(heights_[static_cast<size_t>(iz) * imageWidth_ + ix]);
    };
    const float value = glm::mix(glm::mix(sample(x0, z0), sample(x1, z0), tx),
                                 glm::mix(sample(x0, z1), sample(x1, z1), tx), tz);

    return minElevation_ + value * (maxElevation_ - minElevation_) / 65535.0f;
}

float RasterHeightFunction::minimumCellSize() const {
    return std::max(pixelSize_.x, pixelSize_.y);
}
