#pragma once

#include <string>

#include "../../sdf/core/HeightFieldSurface.hpp"
#include "../../utils/WaterMask.hpp"
#include "ExtractSite.hpp"

// OpenStreetMap inland-water extract for one scene crop.
//
// Reads the GeoJSON FeatureCollection written by scripts/fetch_osm_water.py
// (lakes/reservoirs/riverbanks as polygons, river/stream/canal centrelines as
// LineStrings, ODbL), projects WGS84 -> UTM -> scene metres and rasterizes the
// features into a union WaterMask.
//
// Water level is the scene DEM at the feature. Polygons and river points at or
// below `minInlandHeight` are dropped: the sea slabs already cover the coast
// and the Tagus estuary, and carving a second surface there would duplicate
// the water. The mask is consumed by the scene terrain brush, so hundreds of
// OSM reaches cost no per-feature octree apply.
class OsmWaterAreas {
public:
    struct Stats {
        size_t features = 0;
        size_t polygons = 0;
        size_t corridors = 0;
        size_t points = 0;
        double lakeAreaKm2 = 0.0;
        double riverLengthKm = 0.0;
        float coverage = 0.0f;
    };

    // `cellSize` is the mask resolution in scene metres. 100 m keeps lakes and
    // the wider river corridors visible at the 125/200 m terrain leaves.
    OsmWaterAreas(ExtractSite site, const HeightFieldSurface &height,
                  float cellSize = 100.0f, float minInlandHeight = 1.0f);

    bool load(const std::string &path, std::string &error);

    // Tries the staged runtime path first, then the source-tree paths, so the
    // app works both from bin/ and from the repository root.
    static std::string resolveDataPath(const std::string &relativePath);

    const WaterMask &mask() const { return mask_; }
    const Stats &stats() const { return stats_; }
    bool empty() const { return mask_.empty(); }

private:
    ExtractSite site_;
    const HeightFieldSurface &height_;
    float minInlandHeight_ = 1.0f;
    WaterMask mask_;
    Stats stats_;
};
