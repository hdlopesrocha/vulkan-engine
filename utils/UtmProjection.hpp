#pragma once

#include <glm/glm.hpp>

// Forward Transverse Mercator on WGS 84 for a northern UTM zone. This is the
// projection the OSM fetch scripts use (scripts/), kept dependency-free so the
// runtime readers and the generators agree to the centimetre.
namespace utm {

// Returns (easting, northing) in metres for a WGS84 latitude/longitude pair.
glm::dvec2 forward(double latitude, double longitude, int zone);

}  // namespace utm
