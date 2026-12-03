#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

// CPU-owned far-distance representation of a scene layer.
//
// A layer that supports impostors bakes its renderable content into a small
// billboard atlas (view cells laid out in a grid) plus the world placements
// that sample it. The Vulkan side mirrors this asset on the GPU; keeping the
// asset here means scene loaders stay Vulkan-free and an impostor survives the
// loader object (it is attached to the live Layer by LocalScene::loadScene).
//
// The atlas is RGBA8, straight alpha. Cells are ordered row-major, view 0 in
// the top-left cell. `canonicalHeight`/`canonicalWidth` describe the asset in
// its normalized generation space; an instance's `scale` is the uniform
// world-space multiplier applied to those dimensions.
struct LayerImpostorInstance {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;    // radians around +Y
    float scale = 1.0f;  // uniform world scale of the canonical asset
    glm::vec3 tint{1.0f};
};

struct LayerImpostor {
    static constexpr uint32_t kAtlasColumns = 8;
    static constexpr uint32_t kAtlasRows = 2;
    static constexpr uint32_t kViewCount = kAtlasColumns * kAtlasRows;
    static constexpr uint32_t kTileSize = 256;
    static constexpr uint32_t kAtlasWidth = kAtlasColumns * kTileSize;
    static constexpr uint32_t kAtlasHeight = kAtlasRows * kTileSize;

    // RGBA8, kAtlasWidth * kAtlasHeight * 4 bytes. Empty when no impostor
    // could be baked (the layer then renders only its real geometry).
    std::vector<uint8_t> atlas;
    std::vector<LayerImpostorInstance> instances;
    float canonicalHeight = 1.0f;
    float canonicalWidth = 1.0f;
    uint64_t revision = 0;

    bool valid() const {
        return !atlas.empty() && atlas.size() ==
            static_cast<size_t>(kAtlasWidth) * kAtlasHeight * 4u;
    }
};
