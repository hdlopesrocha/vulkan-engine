#pragma once

#include <cstdint>
#include <vector>

#include "LayerImpostorInstance.hpp"

namespace layerimpostor_detail {

constexpr uint32_t mipLevelCount(uint32_t width, uint32_t height) {
    uint32_t levels = 1;
    while (width > 1u || height > 1u) {
        width = width > 1u ? width / 2u : 1u;
        height = height > 1u ? height / 2u : 1u;
        ++levels;
    }
    return levels;
}

constexpr uint64_t mipChainBytes(uint32_t width, uint32_t height) {
    uint64_t total = 0;
    for (;;) {
        total += static_cast<uint64_t>(width) * height * 4u;
        if (width == 1u && height == 1u) break;
        width = width > 1u ? width / 2u : 1u;
        height = height > 1u ? height / 2u : 1u;
    }
    return total;
}

} // namespace layerimpostor_detail

// CPU-owned far-distance representation of a scene layer.
//
// A layer that supports impostors bakes its renderable content into a small
// billboard atlas (view cells laid out in a grid), its mip chain, plus the
// world placements that sample it. The Vulkan side mirrors this asset on the
// GPU; keeping the asset here means scene loaders stay Vulkan-free and an
// impostor survives the loader object (it is attached to the live Layer by
// LocalScene::loadScene).
//
// Two atlases share the same view-cell layout:
//   * `atlas`     — unlit linear albedo (RGB, premultiplied by coverage) and
//                   straight coverage (A). The mip chain is premultiplied, so
//                   minification and bilinear filtering cannot pull dark
//                   fringes into the leaf cut-outs.
//   * `normalAtlas` — octahedral tree-space shading normal (RG), foliage
//                   coverage (B) and baked ambient occlusion (A), sampled at
//                   level 0 only and re-lit by the live scene sun. It is half
//                   the colour tile resolution because the canopy normal is
//                   low-frequency and the atlas is never mipped.
//
// Layout: kAtlasColumns yaw views (30 degrees apart) by kAtlasRows pitch rows
// (6, 22, 42 and 90 degrees camera elevation), row-major, view 0 top-left. The
// 90-degree row is the top-down canopy view, so high and overhead cameras have
// a real direction instead of clamping to the 42-degree row.
// `canonicalHeight`/`canonicalWidth` describe the asset in its normalized
// generation space; an instance's `scale` is the uniform world-space
// multiplier applied to those dimensions.
//
// Storage cost for one tree layer (RGBA8):
//   colour base level 3072 x 1024      = 12.0 MiB
//   colour full 12-level mip chain     = 16.0 MiB
//   shading atlas     1536 x 512       = 3.0 MiB
// The app-global biome forest bakes nine tree layers, i.e. ~144 MiB of colour
// data and ~27 MiB of shading data; the CPU asset kept by `GlobalTrees` and the
// mirrored GPU images each hold that much.
struct LayerImpostor {
    static constexpr uint32_t kAtlasColumns = 12;
    static constexpr uint32_t kAtlasRows = 4;
    static constexpr uint32_t kViewCount = kAtlasColumns * kAtlasRows;
    static constexpr uint32_t kTileSize = 256;
    static constexpr uint32_t kAtlasWidth = kAtlasColumns * kTileSize;
    static constexpr uint32_t kAtlasHeight = kAtlasRows * kTileSize;

    // Shading atlas: half-resolution cells in the same 12x4 layout.
    static constexpr uint32_t kNormalTileSize = kTileSize / 2u;
    static constexpr uint32_t kNormalAtlasWidth =
        kAtlasColumns * kNormalTileSize;
    static constexpr uint32_t kNormalAtlasHeight =
        kAtlasRows * kNormalTileSize;
    static constexpr uint64_t kNormalAtlasBytes =
        static_cast<uint64_t>(kNormalAtlasWidth) * kNormalAtlasHeight * 4u;

    // Camera elevation of each baked pitch row, in radians. The runtime shader
    // blends between the two nearest rows, so the renderer also pushes these
    // values as a shader constant.
    static constexpr float kRowPitchRadians[kAtlasRows] = {
        0.10471976f, //  6 degrees (near-horizontal view)
        0.38397244f, // 22 degrees
        0.73303829f, // 42 degrees
        1.57079633f, // 90 degrees (top-down canopy view)
    };

    // Square framing shared by every atlas cell: the baked tree must fit the
    // larger of its height and 1.30x its horizontal extent, and it fills 78%
    // of that square so linear filtering never touches the cell border. The
    // runtime quad uses the same square extent, which keeps the billboard's
    // two axes isotropic (important for the top-down row).
    static constexpr float kWidthMargin = 1.30f;
    static constexpr float kCellFill = 0.78f;

    static constexpr uint32_t kMipLevels =
        layerimpostor_detail::mipLevelCount(kAtlasWidth, kAtlasHeight);
    // Exact byte size of atlas + every mip level, used to size the upload
    // staging buffer and to document the per-layer VRAM cost.
    static constexpr uint64_t kMipChainBytes =
        layerimpostor_detail::mipChainBytes(kAtlasWidth, kAtlasHeight);

    // RGBA8 linear premultiplied albedo + coverage, kAtlasWidth *
    // kAtlasHeight * 4 bytes. Empty when no impostor could be baked (the layer
    // then renders only its real geometry).
    std::vector<uint8_t> atlas;
    // Mip levels 1..kMipLevels-1 (level 0 is `atlas`), tightly packed RGBA8.
    // Empty for a base-level-only asset; the renderer then uploads one level.
    std::vector<std::vector<uint8_t>> mips;
    // RGBA8 octahedral tree-space normal (RG), leaf coverage (B) and baked AO
    // (A). Empty for a legacy/base-only asset; the renderer then uploads a
    // neutral shading atlas so the pipeline keeps working.
    std::vector<uint8_t> normalAtlas;
    std::vector<LayerImpostorInstance> instances;
    float canonicalHeight = 1.0f;
    float canonicalWidth = 1.0f;
    // 0 = use Settings::impostorDistance. Static landmarks such as the 2.3 km
    // bridge set their own hand-off radius so the real SDF stays visible from
    // across the Tagus.
    float impostorDistance = 0.0f;
    uint64_t revision = 0;

    static constexpr uint32_t mipWidth(uint32_t level) {
        uint32_t w = kAtlasWidth;
        for (uint32_t i = 0; i < level; ++i) w = w > 1u ? w / 2u : 1u;
        return w;
    }
    static constexpr uint32_t mipHeight(uint32_t level) {
        uint32_t h = kAtlasHeight;
        for (uint32_t i = 0; i < level; ++i) h = h > 1u ? h / 2u : 1u;
        return h;
    }

    bool valid() const {
        return !atlas.empty() && atlas.size() ==
            static_cast<size_t>(kAtlasWidth) * kAtlasHeight * 4u;
    }

    bool validNormalAtlas() const {
        return normalAtlas.size() ==
            static_cast<size_t>(kNormalAtlasBytes);
    }

    // True when `mips` holds exactly the complete chain expected for the
    // fixed atlas dimensions. A base-only asset is valid but has no chain.
    bool hasMipChain() const {
        if (mips.size() != kMipLevels - 1u) return false;
        for (uint32_t level = 1; level < kMipLevels; ++level) {
            const size_t expected = static_cast<size_t>(mipWidth(level)) *
                                    mipHeight(level) * 4u;
            if (mips[level - 1u].size() != expected) return false;
        }
        return true;
    }
};
