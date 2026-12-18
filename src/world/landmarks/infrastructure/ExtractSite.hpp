#pragma once

#include <string>

// Scene placement of an OpenStreetMap extract (roads or forest areas).
//
// The GeoJSON itself is plain WGS84; a site supplies the projection and the
// crop the extract was clipped to. The world convention is the engine one:
// +X east, +Z south, Y elevation, and the scene origin is a UTM point, i.e.
//
//     world = (easting - centerEasting, y, centerNorthing - northing)
//
// which is exactly what src/world/scenes/LisbonGeoreference.hpp and
// src/world/scenes/MadeiraGeoreference.hpp expose as `utmToWorld`.
struct ExtractSite {
    // Log label and the prefix of the tuning environment variables, e.g.
    // "LISBON" enables VULKAN_LISBON_ROADS / VULKAN_LISBON_ROAD_TILE.
    std::string name = "Lisbon";

    // UTM zone of the crop (northern hemisphere; both current scenes).
    int utmZone = 29;

    // Scene origin, in UTM metres.
    double centerEasting = 0.0;
    double centerNorthing = 0.0;

    // Crop half extents, in metres. Points outside the crop are already
    // clipped by the fetch script; the readers still drop any straggler.
    float halfExtentX = 0.0f;
    float halfExtentZ = 0.0f;
};
