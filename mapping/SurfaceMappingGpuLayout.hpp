#pragma once

#include <cstdint>

// CPU/GPU shared layout constants for the surface-mapping data buffers.
// Keep in sync with shaders/includes/SurfaceMapping.glsl.
namespace surface_mapping {

inline constexpr uint32_t kDataBinding = 42;  // vec4 mapping data (seeds/charts)
inline constexpr uint32_t kGridBinding = 43;  // uint spatial-grid heads
inline constexpr uint32_t kStatsBinding = 44; // uint optional counters

inline constexpr uint32_t kMaxSeeds = 1024;
inline constexpr uint32_t kSeedWords = 11;
inline constexpr uint32_t kMaxSeedConnections = 8;
inline constexpr uint32_t kMaxCharts = 1024;
inline constexpr uint32_t kChartHeaderWords = 5;
inline constexpr uint32_t kChartCellWords = 16;
inline constexpr uint32_t kMaxRadialCurves = 32;
inline constexpr uint32_t kMaxRadialSteps = 16;
inline constexpr uint32_t kMaxGridCells = 262144;
inline constexpr uint32_t kEmptyGridSlot = 0xFFFFFFFFu;

inline constexpr const char* kMappingDataBufferName = "SurfaceMapping: data buffer";
inline constexpr const char* kMappingGridBufferName = "SurfaceMapping: grid buffer";
inline constexpr const char* kMappingStatsBufferName = "SurfaceMapping: stats buffer";

}  // namespace surface_mapping
