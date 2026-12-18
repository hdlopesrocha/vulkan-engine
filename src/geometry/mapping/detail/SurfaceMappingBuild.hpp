#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/mapping/detail/SurfaceMappingChartBuilder.hpp"
#include "src/geometry/mapping/detail/SurfaceMappingRecords.hpp"

class SurfaceMappingSdf;

namespace surface_mapping::detail {

struct BuildRegion {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
    bool valid = false;
};

struct MappingBuildSettings {
    // SDF Surface-Following (Implicit UVs).
    float seedSpacing = 30.0f;
    float seedMaxPatchRadius = 36.0f;
    int seedSteps = 16;
    bool seedCurvatureAware = true;
    float seedBlendWidth = 4.0f;
    int seedMaxConnections = 6;
    // Smoothed Geodesic Splines.
    ChartBuildParams chart{};
    float chartSampleDensity = 1.0f;
    float chartOverlapBlend = 6.0f;
    float chartPlacementSpacing = 32.0f;
    // Working-set placement.
    glm::vec3 cameraPos{0.0f};
};

// Compact CPU mirror of the UBO mapping metadata + two GPU buffers.
struct GpuMappingTable {
    std::vector<glm::vec4> dataWords;
    std::vector<uint32_t> gridWords;
    uint32_t seedCount = 0;
    uint32_t chartCount = 0;
    glm::vec3 seedGridMin{0.0f};
    float seedGridCellSize = 1.0f;
    glm::uvec4 seedGridDim{0u}; // x=wordOffset, yzw=dim
    uint32_t seedDataWordOffset = 0;
    uint32_t maxConnections = 0;
    glm::vec3 chartGridMin{0.0f};
    float chartGridCellSize = 1.0f;
    glm::uvec4 chartGridDim{0u}; // x=wordOffset, yzw=dim
    // Base word offset of the chart header block in mappingWords when both
    // mapping algorithms are published together.
    uint32_t chartHeaderWordOffset = 0;
};

// Build/update the SDF Surface-Following seed cache. `fullRebuild` ignores the
// existing records; otherwise records whose support intersects the dirty box are
// replaced and unaffected seeds/frames/offsets are preserved.
void updateSeedCache(const SurfaceMappingSdf& sdf,
                     const MappingBuildSettings& settings,
                     const BuildRegion& workRegion, bool fullRebuild,
                     const glm::vec3& dirtyMin, const glm::vec3& dirtyMax,
                     uint64_t revision, SeedCacheData& cache);

void updateChartCache(const SurfaceMappingSdf& sdf,
                      const MappingBuildSettings& settings,
                      const BuildRegion& workRegion, bool fullRebuild,
                      const glm::vec3& dirtyMin, const glm::vec3& dirtyMax,
                      uint64_t revision, ChartCacheData& cache);

void solveSeedAlignment(SeedCacheData& cache,
                        const std::vector<uint64_t>& fixedKeys,
                        const MappingBuildSettings& settings);

void solveChartAlignment(ChartCacheData& cache,
                         const std::vector<uint64_t>& fixedKeys,
                         const MappingBuildSettings& settings);

void packSeedMapping(const SeedCacheData& cache,
                     const MappingBuildSettings& settings,
                     GpuMappingTable& out);

void packChartMapping(const ChartCacheData& cache,
                      const MappingBuildSettings& settings,
                      GpuMappingTable& out);

// Combine independently packed seed/chart tables into one publication:
// seed data/grid stay at offset 0; chart headers, chart spline cell offsets
// and chart grid heads are rebased after them.
void combineGpuMappingTables(const GpuMappingTable& seed,
                             const GpuMappingTable& chart,
                             GpuMappingTable& out);

}  // namespace surface_mapping::detail
