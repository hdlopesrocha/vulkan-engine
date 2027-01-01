#include "src/render/passes/octree/TileLocalPrimaryOrder.hpp"

#include <algorithm>
#include <cstring>

bool TileLocalPrimaryOrder::envEnabled(const char* value) {
    return value != nullptr && std::strcmp(value, "1") == 0;
}

bool TileLocalPrimaryOrder::useTileLocal(bool enabled, bool pipelineReady,
                                         uint32_t width, uint32_t height) {
    return enabled && pipelineReady && supportedDimensions(width, height);
}

bool TileLocalPrimaryOrder::supportedDimensions(uint32_t width,
                                                uint32_t height) {
    return width > 0u && height > 0u && width <= kMaxDimension &&
           height <= kMaxDimension;
}

uint32_t TileLocalPrimaryOrder::tilesX(uint32_t width) {
    return (width + kTileSize - 1u) / kTileSize;
}

uint32_t TileLocalPrimaryOrder::tilesY(uint32_t height) {
    return (height + kTileSize - 1u) / kTileSize;
}

uint32_t TileLocalPrimaryOrder::tileMortonKey(uint32_t tx, uint32_t ty) {
    uint32_t key = 0u;
    for (uint32_t bit = 0u; bit < kPadBits; ++bit) {
        key |= ((tx >> bit) & 1u) << (2u * bit);
        key |= ((ty >> bit) & 1u) << (2u * bit + 1u);
    }
    return key;
}

bool TileLocalPrimaryOrder::decodeInstance(uint32_t instanceIndex,
                                           uint32_t width, uint32_t height,
                                           uint32_t& tx, uint32_t& ty) {
    tx = 0u;
    ty = 0u;
    for (uint32_t bit = 0u; bit < kPadBits; ++bit) {
        tx |= ((instanceIndex >> (2u * bit)) & 1u) << bit;
        ty |= ((instanceIndex >> (2u * bit + 1u)) & 1u) << bit;
    }
    return tx < tilesX(width) && ty < tilesY(height);
}

std::vector<uint32_t> TileLocalPrimaryOrder::buildPixelVisitOrder(
        uint32_t width, uint32_t height) {
    std::vector<uint32_t> order;
    if (!supportedDimensions(width, height)) return order;
    order.reserve(static_cast<size_t>(width) * static_cast<size_t>(height));
    for (uint32_t inst = 0u; inst < kPaddedInstanceCount; ++inst) {
        uint32_t tx = 0u;
        uint32_t ty = 0u;
        if (!decodeInstance(inst, width, height, tx, ty)) continue;
        const uint32_t x0 = tx * kTileSize;
        const uint32_t y0 = ty * kTileSize;
        const uint32_t x1 = std::min(x0 + kTileSize, width);
        const uint32_t y1 = std::min(y0 + kTileSize, height);
        for (uint32_t y = y0; y < y1; ++y)
            for (uint32_t x = x0; x < x1; ++x)
                order.push_back(y * width + x);
    }
    return order;
}

uint64_t TileLocalPrimaryOrder::validTileCount(uint32_t width,
                                               uint32_t height) {
    if (!supportedDimensions(width, height)) return 0u;
    return static_cast<uint64_t>(tilesX(width)) *
           static_cast<uint64_t>(tilesY(height));
}

uint64_t TileLocalPrimaryOrder::coveredPixelCount(uint32_t width,
                                                  uint32_t height) {
    if (!supportedDimensions(width, height)) return 0u;
    return static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
}

uint64_t TileLocalPrimaryOrder::vertexInvocationCount() {
    return static_cast<uint64_t>(kPaddedInstanceCount) *
           static_cast<uint64_t>(kVerticesPerTile);
}
