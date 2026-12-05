#pragma once

#include <glm/glm.hpp>

// Georeference for the wide Lisbon scene.
//
// The runtime DEM is the mosaic of the 16 EU-DEM zips (ETRS89-LAEA, 25 m),
// opened one by one through GDAL and warped to UTM zone 29N (EPSG:32629) at
// 125 m. heightmaps/lisbon/lisbon_wide.tif is the offline fallback/cache. The
// scene keeps the engine convention +X east, +Z south and Y up; its origin is
// the UTM point below. Landmarks are placed from their real UTM coordinates,
// so moving the map crop only requires updating these constants together with
// scripts/build_lisbon_dem.sh.
namespace lisbon {

// Map crop (must match scripts/build_lisbon_dem.sh).
inline constexpr double kCenterEasting = 493600.0;
inline constexpr double kCenterNorthing = 4283000.0;
inline constexpr int kImageWidth = 320;
inline constexpr int kImageHeight = 400;
inline constexpr float kPixelSize = 125.0f;
inline constexpr float kExtentX = 0.5f * kPixelSize * kImageWidth;   // 20 km
inline constexpr float kExtentZ = 0.5f * kPixelSize * kImageHeight;  // 25 km
inline constexpr float kMinElevation = -200.0f;
inline constexpr float kMaxElevation = 600.0f;
inline constexpr float kMinY = -300.0f;
inline constexpr float kMaxY = 900.0f;
inline constexpr const char *kHeightmapPath =
    "heightmaps/lisbon/lisbon_wide.tif";

// Convert a UTM 29N point to scene metres. `y` is the elevation above the
// scene's sea level.
inline glm::vec3 utmToWorld(double easting, double northing, float y = 0.0f) {
    return glm::vec3(static_cast<float>(easting - kCenterEasting), y,
                     static_cast<float>(kCenterNorthing - northing));
}

// Sanctuary of Christ the King (Cristo Rei), Alto do Pragal.
// 38.678611 N, 9.171389 W. The real plateau is 113 m above the Tagus; the
// 25 m DEM cell is a few metres lower, so the model uses the documented
// elevation and a terrace blends it into the terrain.
inline constexpr double kCristoReiEasting = 485096.48;
inline constexpr double kCristoReiNorthing = 4281126.50;
inline constexpr float kCristoReiGroundY = 113.0f;
inline constexpr float kCristoReiYawRadians = 0.0f;  // model front is -Z (north)

// Castelo de São Jorge, main-gate threshold (OSM way 1382432568).
inline constexpr double kCasteloSaoJorgeEasting = 488400.53;
inline constexpr double kCasteloSaoJorgeNorthing = 4285002.79;
// The 125 m DEM cell reads ~76 m; the documented hilltop is ~95 m. Seat the
// model on the DEM with a small stone plinth so the curtain walls are grounded.
inline constexpr float kCasteloSaoJorgeGroundY = 82.0f;
inline constexpr float kCasteloSaoJorgeYawRadians = 0.0f;

// Aqueduto das Águas Livres, Alcântara arcade centre (OSM way 95408926).
inline constexpr double kAquedutoEasting = 485277.0;
inline constexpr double kAquedutoNorthing = 4286717.0;
// Historic valley bed; the loader also carves a trench through the coarse DEM.
inline constexpr float kAquedutoGroundY = 35.0f;
inline constexpr float kAquedutoYawRadians = 2.339f;

// Padrão dos Descobrimentos, Belém waterfront (38.6936056 N, 9.2057194 W).
inline constexpr double kPadraoEasting = 482109.8;
inline constexpr double kPadraoNorthing = 4282796.6;
// The 125 m DEM cell is water here; the model includes a quay apron at +5 m.
inline constexpr float kPadraoGroundY = 5.0f;
inline constexpr float kPadraoYawRadians = 4.974188f;

// 25 de Abril Bridge, steel suspended structure. Origin is the midpoint
// between the two towers; local +X points north along the bridge axis. The
// bearing is 355.2 degrees (4.8 degrees west of north), so the scene yaw that
// maps local +X onto that direction is ~94.7 degrees.
inline constexpr double kBridgeSouthTowerEasting = 484734.25;
inline constexpr double kBridgeSouthTowerNorthing = 4281837.36;
inline constexpr double kBridgeNorthTowerEasting = 484651.82;
inline constexpr double kBridgeNorthTowerNorthing = 4282842.87;
inline constexpr double kBridgeCenterEasting =
    0.5 * (kBridgeSouthTowerEasting + kBridgeNorthTowerEasting);
inline constexpr double kBridgeCenterNorthing =
    0.5 * (kBridgeSouthTowerNorthing + kBridgeNorthTowerNorthing);
inline constexpr float kBridgeYawRadians = 1.6527147f;  // 94.69 degrees

// Bridge key dimensions (metres), from the 1966 structure as strengthened in
// 1999. The steel bridge is 2,277.64 m anchorage to anchorage.
inline constexpr float kBridgeMainSpan = 1012.88f;      // tower centres
inline constexpr float kBridgeSideSpan = 483.42f;
inline constexpr float kBridgeSouthBackstay = 98.64f;
inline constexpr float kBridgeNorthBackstay = 99.64f;   // two 99.64 m spans
inline constexpr float kBridgeTowerHeight = 190.47f;    // above water
inline constexpr float kBridgeClearance = 70.0f;        // underside of truss
inline constexpr float kBridgeTrussDepth = 10.70f;
inline constexpr float kBridgeRoadY =
    kBridgeClearance + kBridgeTrussDepth + 0.30f;       // road surface ~81 m
inline constexpr float kBridgeTrussHalfWidth = 8.0f;    // 16 m between planes
inline constexpr float kBridgeDeckHalfWidth = 12.25f;   // 24.5 m deck
inline constexpr float kBridgeMainSpanHalf = 0.5f * kBridgeMainSpan;

}  // namespace lisbon
