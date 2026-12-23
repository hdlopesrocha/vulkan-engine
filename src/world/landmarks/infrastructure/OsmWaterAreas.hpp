#pragma once

#include <functional>
#include <span>
#include <string>
#include <vector>

#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include "src/geometry/geodata/WaterMask.hpp"
#include "src/world/landmarks/infrastructure/ExtractSite.hpp"

// OpenStreetMap inland-water extract for one scene crop.
//
// Reads the GeoJSON FeatureCollection written by scripts/fetch_osm_water.py
// (lakes/reservoirs/riverbanks as polygons, river/stream/canal centrelines as
// LineStrings, ODbL), projects WGS84 -> UTM -> scene metres and rasterizes the
// features into a union WaterMask.
//
// Water level is the scene DEM at the feature. Polygons and river points at or
// below `minInlandHeight` are dropped: the sea slabs already cover the coast
// and the Tagus estuary, and stamping a second surface there would duplicate
// the water. The extracted rings/centrelines are exposed as callbacks:
// forEachLake() feeds the transparent lake prisms in
// src/world/scenes/InlandWaterStamp, while forEachRiver() feeds the opaque
// terrain river paint (RiverPaintBrush/PaintSignedDistanceOperation) that
// RiverSurface.glsl shades as flowing procedural water over the terrain
// surface. The mask remains the fast coverage/statistics view.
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

    // Callbacks receive world-space XZ geometry (X east, Z south). Lakes are
    // closed outer rings; rivers are open centrelines with a scene width in
    // metres. The loader supplies the DEM water level when stamping them.
    using LakeFn = std::function<void(std::span<const glm::vec2>)>;
    using RiverFn = std::function<void(std::span<const glm::vec2>, float)>;
    void forEachLake(const LakeFn &fn) const;
    void forEachRiver(const RiverFn &fn) const;

    const Stats &stats() const { return stats_; }
    bool empty() const { return features_.empty(); }

private:
    struct Feature {
        bool lake = false;
        std::vector<glm::vec2> points;
        float width = 0.0f;
    };

    ExtractSite site_;
    const HeightFieldSurface &height_;
    float minInlandHeight_ = 1.0f;
    WaterMask mask_;
    std::vector<Feature> features_;
    Stats stats_;
};
