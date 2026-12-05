#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "../../space/Octree.hpp"
#include "HighwayClass.hpp"

// Lisbon main-highway network loaded from OpenStreetMap.
//
// The data is a plain GeoJSON FeatureCollection of LineStrings written by
// scripts/fetch_lisbon_roads.py (OSM motorway/trunk/primary and their _link
// variants clipped to the scene crop, ODbL). This class owns the minimal
// dependency-free GeoJSON reader, the WGS84 -> UTM 29N -> scene projection and
// the stamped representation.
//
// Stamping is a single additive bench edit of the existing opaque terrain
// octree: a prism (carriageway plus 4 m shoulders) from 30 m below the sampled
// road height up to it. The height field follows the DEM through a local
// maximum envelope, so the bench is never buried by the 125 m terrain and no
// cutting pass can open a slit through the coarse leaves. The SDF is a
// grid-free BVH over the swept segments, so it stays exact far from the
// network and lets Octree::apply prune whole branches. The 32/64 m leaves
// cannot resolve a separate thin paint cap, so the bench prism itself carries
// the asphalt material.
//
// The source file remains standard GeoJSON; tunnels and bridges are kept in
// it (with their OSM tags) but are not stamped: a tunnel has no visible
// surface, and a bridge deck cannot be reconstructed from the DEM. Their
// approach roads still connect, and the two Tagus crossings have dedicated
// landmark layers in the Lisbon scene.
class LisbonRoads {
public:
    static constexpr size_t kClassCount =
        static_cast<size_t>(HighwayClass::Count);

    struct Stats {
        size_t sourceWays = 0;
        size_t sourcePoints = 0;
        std::array<size_t, kClassCount> sourceByClass{};
        std::array<size_t, kClassCount> stampedByClass{};
        size_t stampedWays = 0;
        size_t segments = 0;
        size_t skippedTunnels = 0;
        size_t skippedBridges = 0;
        size_t skippedWater = 0;
        double lengthKm = 0.0;
        double corridorAreaKm2 = 0.0;
    };

    using HeightSampler = std::function<float(float x, float z)>;

    // 32 m is the finest power-of-two octree leaf that keeps the full network
    // inside the raymarch table cap; the DEM terrain itself is stamped at
    // 125 m, so roads are still four times finer than the ground. Primary
    // roads are stamped at 64 m because their total length dominates the
    // corridor perimeter (the octree cost is roughly 2 * length / tile).
    static constexpr float kDefaultTileSize = 32.0f;
    static constexpr float kMinorTileSize = 64.0f;

    // Real-world carriageway widths. `lanes` (OSM total lane count) widens a
    // road past the class default only when the lane count implies more.
    static float widthFor(HighwayClass highwayClass, int lanes);
    static const char *className(HighwayClass highwayClass);

    bool load(const std::string &path, std::string &error);

    // Stamps the loaded network into `octree` (one additive bench apply for
    // each tile group). The sampler supplies the DEM height in scene metres
    // at (x, z).
    void stamp(Octree &octree,
               const HeightSampler &heightAt,
               Octree::OctreeNodeDataHandler &updateHandler,
               Octree::OctreeNodeDataHandler &deleteHandler,
               float tileSize = kDefaultTileSize);

    const Stats &stats() const { return stats_; }
    bool empty() const { return ways_.empty(); }
    size_t wayCount() const { return ways_.size(); }

    // Tries the staged runtime path first, then the source-tree paths, so the
    // app works both from bin/ and from the repository root.
    static std::string resolveDataPath(const std::string &relativePath);

private:
    struct Way {
        HighwayClass highwayClass = HighwayClass::Primary;
        int lanes = 0;
        bool bridge = false;
        bool tunnel = false;
        std::vector<glm::dvec2> lonLat;  // x = longitude, y = latitude
    };

    std::vector<Way> ways_;
    Stats stats_;
};
