#pragma once

#include <string>

#include "src/geometry/geodata/ForestMask.hpp"
#include "src/world/landmarks/infrastructure/ExtractSite.hpp"

// OpenStreetMap forest areas for one scene crop.
//
// Reads the plain GeoJSON FeatureCollection written by
// scripts/fetch_osm_forest.py (landuse=forest / natural=wood polygons and
// multipolygons, ODbL), projects WGS84 -> UTM -> scene metres and rasterizes the
// rings into a ForestMask. The mask is the placement gate of the scene-local
// biome forest: groves only grow inside real mapped woodland, instead of on a
// procedural noise field that ignores the island.
class OsmForestAreas {
public:
    struct Stats {
        size_t features = 0;
        size_t rings = 0;
        size_t points = 0;
        double areaKm2 = 0.0;
        float coverage = 0.0f;  // masked cells / crop cells
    };

    // `cellSize` is the mask resolution in scene metres. 100 m keeps the
    // OSM polygon edges sharper than the 200 m DEM without a large grid.
    explicit OsmForestAreas(ExtractSite site, float cellSize = 100.0f);

    bool load(const std::string &path, std::string &error);

    // Tries the staged runtime path first, then the source-tree paths, so the
    // app works both from bin/ and from the repository root.
    static std::string resolveDataPath(const std::string &relativePath);

    const ForestMask &mask() const { return mask_; }
    const Stats &stats() const { return stats_; }
    bool empty() const { return mask_.empty() || mask_.cellCount() == 0; }

private:
    ExtractSite site_;
    ForestMask mask_;
    Stats stats_;
};
