#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/planetary/EarthGlobalStats.hpp"
#include "src/world/planetary/EarthSurfaceSample.hpp"
#include "src/world/planetary/EarthTerrainParameters.hpp"
#include "src/world/planetary/EarthTerrainSdf.hpp"

// Persistent Level-A global Earth representation: a complete, immediately
// available spherical body representation independent of any octree terrain
// chunk, camera position or residency state. The CPU half evaluates the exact
// deterministic EarthTerrainSdf anywhere on the sphere; the compact
// equirectangular RGBA float map (elevation, surface class, water depth,
// moisture) is generated deterministically from the same field and is the
// lightweight data uploaded by the GPU globe renderer. No high-resolution
// terrain chunk is required to show the complete planet. The representation is
// procedural geography (no measured Earth dataset).
class EarthGlobalRepresentation {
public:
    explicit EarthGlobalRepresentation(const EarthTerrainParameters& parameters = {});

    const EarthTerrainParameters& parameters() const { return parameters_; }
    const EarthTerrainSdf& terrain() const { return terrain_; }

    EarthSurfaceSample sampleDirection(const glm::vec3& direction,
                                       bool computeNormal = true) const;
    EarthSurfaceSample sampleGeodetic(double latitudeDeg, double longitudeDeg,
                                      bool computeNormal = true) const;

    // Builds (or returns the already built) deterministic equirectangular map
    // of width x height RGBA float texels: R=elevation metres, G=surface class
    // id, B=water depth metres, A=moisture [0,1]. Width/height 0 uses the
    // parameters' configured global map dimensions.
    const std::vector<glm::vec4>& buildGlobalMap(int width = 0, int height = 0);
    bool mapBuilt() const { return mapBuilt_; }
    int mapWidth() const { return mapWidth_; }
    int mapHeight() const { return mapHeight_; }
    const std::vector<glm::vec4>& mapPixels() const { return pixels_; }
    const EarthGlobalStats& stats() const { return stats_; }
    std::uint64_t dataRevision() const { return dataRevision_; }

    // Stable terrain/body recipe identity; independent of camera, orientation,
    // orbital position and resident chunks.
    std::string worldId() const;
    std::uint64_t worldIdHash() const;
    std::uint64_t recipeHash() const;

    // The global mapping is always deterministic procedural geography.
    bool proceduralGeography() const { return true; }
    bool measuredData() const { return false; }
    const char* sourceDescription() const { return "deterministic-procedural"; }

private:
    EarthTerrainParameters parameters_{};
    EarthTerrainSdf terrain_;
    std::vector<glm::vec4> pixels_;
    EarthGlobalStats stats_{};
    int mapWidth_ = 0;
    int mapHeight_ = 0;
    bool mapBuilt_ = false;
    std::uint64_t dataRevision_ = 1;
};
