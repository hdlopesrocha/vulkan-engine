#pragma once

#include <glm/glm.hpp>

// Georeference for the Madeira archipelago scene.
//
// The three Copernicus GLO-30 tiles (N32W018, N32W017, N33W017) are in WGS 84
// (EPSG:4326). The scene opens them through GDAL, mosaics the VRT and warps it
// to UTM zone 28N (EPSG:32628) at 200 m. The crop is 112 x 88 km, centred on
// 32.765 N, 16.78 W, and covers Madeira, the Desertas and Porto Santo.
//
// +X is east, +Z is south, Y is elevation; world (0, 0, 0) is the UTM point
// below. The constants mirror src/world/scenes/LisbonGeoreference.hpp.
namespace madeira {

// Map crop (keep in sync with docs/specs/madeira.md and the loader).
inline constexpr double kCenterEasting = 333000.0;
inline constexpr double kCenterNorthing = 3626500.0;
inline constexpr float kPixelSize = 200.0f;
inline constexpr float kExtentX = 56'000.0f;   // 112 km east-west
inline constexpr float kExtentZ = 44'000.0f;   // 88 km north-south
inline constexpr int kImageWidth = 560;
inline constexpr int kImageHeight = 440;
inline constexpr float kMinElevation = -200.0f;
inline constexpr float kMaxElevation = 2000.0f;
inline constexpr float kMinY = -300.0f;
inline constexpr float kMaxY = 2300.0f;
inline constexpr float kMapRootSize = 262'144.0f;  // power-of-two cube
inline constexpr const char *kTargetSrs = "EPSG:32628";
inline constexpr const char *kHeightmapDirectory = "assets/osm/heightmaps/madeira";

inline glm::vec3 utmToWorld(double easting, double northing,
                            float y = 0.0f) {
    return glm::vec3(static_cast<float>(easting - kCenterEasting), y,
                     static_cast<float>(kCenterNorthing - northing));
}

}  // namespace madeira
