#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Detached, chunk-local node record. Mirrors the field semantics of the native
// packed OctreeNodeSerialized record while making float bit patterns, byte
// width and child topology explicit. `sdfBits`, `dataBits` and `hsvBits` hold
// raw IEEE-754 bit patterns and are never normalized or NaN-canonicalized.
// `children[slot]` is a local pre-order record index; kNoChild means absent.
struct ChunkNodeRecord {
    static constexpr std::uint32_t kNoChild = 0xFFFFFFFFu;
    static constexpr std::size_t kSerializedBytes = 96;
    static constexpr std::size_t kFieldBytes = 96;

    std::array<std::uint32_t, 8> sdfBits{};
    std::array<std::uint32_t, 8> children = {
        kNoChild, kNoChild, kNoChild, kNoChild,
        kNoChild, kNoChild, kNoChild, kNoChild};
    std::int32_t brushIndex = -1;
    std::int32_t textureType = 0;
    std::array<std::uint32_t, 2> dataBits{};
    std::array<std::uint32_t, 3> hsvBits{};
    std::uint8_t bits = 0;
    std::uint8_t lod = 0;
    std::uint8_t chunkLod = 0;

    bool operator==(const ChunkNodeRecord& other) const = default;
};
