#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <glm/glm.hpp>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/morton/MortonLattice.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

// Derived Morton spatial mapping over the existing ChunkKey/ChunkStoreManifest
// lattice. It changes no serialized bytes: keys, manifest encoding, file
// paths and persisted formats are untouched. A root window of `windowBits`
// chunkLevel-0 cells per axis is placed around a signed grid origin; a
// dyadic chunkLevel L maps to Morton depth windowBits + L, a fixed cell maps
// at depth windowBits. The default window is centered on the lattice origin
// (negative grid coordinates are first-class) and is documented by
// windowBits()/gridOrigin(). Grid/cell roundtrip uses manifest's existing
// validateKey/boundsForKey semantics.
class ChunkMortonMapping {
public:
    static constexpr std::uint32_t kDefaultDyadicWindowBits = 9;
    static constexpr std::uint32_t kDefaultFixedWindowBits = 12;

    // windowBits == 0 selects the policy default. gridOrigin is the signed
    // chunkLevel-0 grid coordinate of the root window's lower corner; when
    // absent, the window is centered on grid coordinate 0:
    // [-2^(windowBits-1), 2^(windowBits-1)). Returns nullopt for an invalid
    // manifest, invalid window/depth, non-finite world frame or unsafe grid
    // arithmetic.
    static std::optional<ChunkMortonMapping> create(
        const ChunkStoreManifest& manifest, std::uint32_t windowBits = 0,
        std::optional<glm::i64vec3> gridOrigin = std::nullopt);

    const ChunkStoreManifest& manifest() const { return manifest_; }
    std::uint32_t windowBits() const { return windowBits_; }
    glm::i64vec3 gridOrigin() const { return gridOrigin_; }
    std::uint32_t maxDepth() const { return maxDepth_; }
    const MortonLattice& lattice() const { return lattice_; }

    // Canonical spatial key for a valid manifest ChunkKey. Rejects keys that
    // fail manifest validation or fall outside the configured root window.
    bool tryEncodeKey(const ChunkKey& key, MortonCode& out,
                      std::string* error = nullptr) const;

    // Inverse mapping using a caller-supplied layer identity. Validates the
    // decoded key against the manifest lattice/layer table.
    bool tryDecodeKey(const MortonCode& key, std::uint32_t layerId,
                      ChunkKey& out, std::string* error = nullptr) const;

    // Decodes world cell bounds from the internal MortonLattice.
    bool tryWorldBounds(const MortonCode& key, glm::vec3& cubeMin,
                        float& cubeLength) const;

private:
    ChunkMortonMapping(const ChunkStoreManifest& manifest,
                       std::uint32_t windowBits, glm::i64vec3 gridOrigin,
                       std::uint32_t maxDepth,
                       const MortonLattice& lattice);

    ChunkStoreManifest manifest_;
    std::uint32_t windowBits_ = 0;
    glm::i64vec3 gridOrigin_{0};
    std::uint32_t maxDepth_ = 0;
    MortonLattice lattice_;
};
