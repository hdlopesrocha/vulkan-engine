#pragma once

#include <cstdint>
#include <vector>

// Opt-in Task M7 tile-local primary-ray ordering contract.
//
// The GPU prototype draws 16x16 pixel quads in ascending 2D Morton order of
// their tile coordinates (x in even key bits, y in odd key bits). The tile
// grid is padded to a 128x128 Morton field so instance index equals Morton key;
// out-of-grid instances emit degenerate geometry and cover no pixels. Within a
// tile, pixels are visited in deterministic row-major order by rasterization
// and map to their original pixel exactly once. This class is the CPU-side
// contract/test mirror; it never changes canonical MortonCode semantics and is
// never used by the default (disabled) production path.
class TileLocalPrimaryOrder {
public:
    static constexpr uint32_t kTileSize = 16u;
    static constexpr uint32_t kPadBits = 7u;
    static constexpr uint32_t kPadDim = 1u << kPadBits;
    static constexpr uint32_t kMaxDimension = kTileSize * kPadDim;
    static constexpr uint32_t kPaddedInstanceCount = 1u << (2u * kPadBits);
    static constexpr uint32_t kVerticesPerTile = 6u;

    // Default-off environment switch parser: only exactly "1" enables the
    // opt-in M7 prototype.
    static bool envEnabled(const char* value);

    // True when the opt-in path is enabled, its pipeline is ready and the
    // target extent fits the fixed padded tile field. Any false result makes
    // the renderer fall back to the unchanged production fullscreen trace.
    static bool useTileLocal(bool enabled, bool pipelineReady, uint32_t width,
                             uint32_t height);

    // Supported dimensions for the fixed 7-bit padded tile field (positive,
    // <= 2048 per axis).
    static bool supportedDimensions(uint32_t width, uint32_t height);

    static uint32_t tilesX(uint32_t width);
    static uint32_t tilesY(uint32_t height);

    // Transient 2D Morton tile key: x bit b -> key bit 2b, y bit b -> 2b+1.
    // This is not canonical MortonCode and does not alter it.
    static uint32_t tileMortonKey(uint32_t tx, uint32_t ty);

    // Decodes a GPU instance index 0..kPaddedInstanceCount-1 into tile
    // coordinates, returning false for padded/out-of-screen tiles (the shader
    // emits degenerate geometry for those).
    static bool decodeInstance(uint32_t instanceIndex, uint32_t width,
                               uint32_t height, uint32_t& tx, uint32_t& ty);

    // Deterministic logical pixel visit order: valid tiles in ascending Morton
    // key order, row-major pixels within each tile. Every pixel occurs exactly
    // once when every valid tile covers the image.
    static std::vector<uint32_t> buildPixelVisitOrder(uint32_t width,
                                                      uint32_t height);

    // Workload/instrumentation counts of the scheduled draw: valid tiles,
    // covered pixels and the fixed padded vertex invocations (6 vertices per
    // padded tile instance). Used by the CPU contract tests and evidence.
    static uint64_t validTileCount(uint32_t width, uint32_t height);
    static uint64_t coveredPixelCount(uint32_t width, uint32_t height);
    static uint64_t vertexInvocationCount();
};
