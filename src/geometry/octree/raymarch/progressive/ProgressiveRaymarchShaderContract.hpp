#pragma once

#include <cstdint>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"

// Audited Task G CPU/shader contract constants consumed by the production
// octree ray-marching shaders. No new GPU record ABI is introduced: node/root
// layouts remain the 96 B / 48 B Task F ABI and the shader binding slots below
// match shaders/includes/octree/RaymarchTable.glsl.
struct ProgressiveRaymarchShaderContract {
    static constexpr std::uint32_t kSetIndex = 2u;
    static constexpr std::uint32_t kNodeBufferBinding = 0u;
    static constexpr std::uint32_t kRootBufferBinding = 1u;
    static constexpr std::uint32_t kMaxRoots = 32u;
    static constexpr std::uint32_t kMaxStackDepth = 24u;
    static constexpr std::uint32_t kNodeBytes =
        ProgressiveGpuAbi::kNodeBytes;
    static constexpr std::uint32_t kRootBytes =
        ProgressiveGpuAbi::kRootBytes;
    static constexpr std::uint32_t kNodeAlignment =
        static_cast<std::uint32_t>(ProgressiveGpuAbi::kNodeAlignment);
    static constexpr std::uint32_t kRootAlignment =
        static_cast<std::uint32_t>(ProgressiveGpuAbi::kRootAlignment);
    static constexpr std::uint32_t kFlagLeaf = OctreeRaymarchTable::FLAG_LEAF;
    static constexpr std::uint32_t kFlagPayload =
        OctreeRaymarchTable::FLAG_PAYLOAD;
    static constexpr std::uint32_t kPrunedChildShift =
        OctreeRaymarchTable::PRUNED_CHILD_SHIFT;
    static constexpr std::uint32_t kChildTypeShift =
        OctreeRaymarchTable::CHILD_TYPE_SHIFT;
    static constexpr std::uint32_t kTypeEmpty = 0u;
    static constexpr std::uint32_t kTypeSurface = 1u;
    static constexpr std::uint32_t kTypeSolid = 2u;

    static constexpr std::uint32_t rootCountFor(
        const OctreeRaymarchTable& table) {
        return static_cast<std::uint32_t>(table.layerRoots.size());
    }
    static constexpr std::uint32_t nodeCountFor(
        const OctreeRaymarchTable& table) {
        return static_cast<std::uint32_t>(table.nodes.size());
    }
    static constexpr std::uint64_t nodeBufferBytes(
        const OctreeRaymarchTable& table) {
        return static_cast<std::uint64_t>(table.nodes.size()) * kNodeBytes;
    }
    static constexpr std::uint64_t rootBufferBytes(
        const OctreeRaymarchTable& table) {
        return static_cast<std::uint64_t>(table.layerRoots.size()) *
               kRootBytes;
    }
};
