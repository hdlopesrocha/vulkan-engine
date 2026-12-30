#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkCodecId.hpp"
#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkStoreFaults.hpp"

// Versioned store manifest. It defines the world/store identity, canonical
// spatial lattice (origin, base chunk cell size and hierarchy policy), root
// cube metadata, layer id table and default payload policy. It is written once
// atomically and read at store open; chunk saves never rewrite it.
class ChunkStoreManifest {
public:
    static constexpr const char* kMagic = "VKCHMN01";
    static constexpr std::size_t kMagicBytes = 8;
    static constexpr std::uint32_t kSchemaVersion = 1;
    static constexpr std::uint32_t kImplementationVersion = 1;
    static constexpr std::uint32_t kMaxChunkLevel = 12;
    static constexpr std::size_t kMaxEncodedBytes = 1024u * 1024u;

    enum class HierarchyPolicy : std::uint32_t {
        FixedChunkCell = 0,
        DyadicSubdivision = 1
    };

    enum class StoreKind : std::uint32_t {
        SceneWorldLayers = 0
    };

    struct Layer {
        std::uint32_t id = 0;
        std::string name;
        std::uint32_t role = 0;
        bool operator==(const Layer&) const = default;
    };

    struct Spec {
        std::uint32_t schemaVersion = kSchemaVersion;
        std::uint32_t implementationVersion = kImplementationVersion;
        StoreKind storeKind = StoreKind::SceneWorldLayers;
        std::string worldId;
        std::uint64_t worldIdHash = 0;
        glm::vec3 latticeOrigin{0.0f};
        float chunkSize = 1.0f;
        HierarchyPolicy hierarchyPolicy = HierarchyPolicy::FixedChunkCell;
        glm::vec3 rootMin{0.0f};
        float rootLength = 1.0f;
        ChunkPayloadKind defaultPayloadKind = ChunkPayloadKind::OctreeGzip;
        ChunkCodecId defaultCodec = ChunkCodecId::Gzip;
        std::uint32_t defaultGzipLevel = 6;
        std::vector<Layer> layers;
    };

    ChunkStoreManifest();
    explicit ChunkStoreManifest(const Spec& spec);

    static ChunkStoreManifest create(const Spec& spec,
                                     std::string* error = nullptr);

    const Spec& spec() const { return spec_; }
    std::uint32_t schemaVersion() const { return spec_.schemaVersion; }
    std::uint32_t implementationVersion() const { return spec_.implementationVersion; }
    const std::string& worldId() const { return spec_.worldId; }
    std::uint64_t worldIdHash() const { return spec_.worldIdHash; }
    glm::vec3 latticeOrigin() const { return spec_.latticeOrigin; }
    float chunkSize() const { return spec_.chunkSize; }
    HierarchyPolicy hierarchyPolicy() const { return spec_.hierarchyPolicy; }
    const std::vector<Layer>& layers() const { return spec_.layers; }
    bool hasLayer(std::uint32_t layerId) const;

    ChunkError validate() const;
    std::vector<std::uint8_t> encode() const;

    static ChunkResult decode(const std::uint8_t* data, std::size_t size,
                              ChunkStoreManifest& out);
    static ChunkResult saveAtomic(const std::string& path,
                                  const ChunkStoreManifest& manifest,
                                  const ChunkStoreFaults* faults = nullptr);
    static ChunkResult load(const std::string& path, ChunkStoreManifest& out);

    // Validates key identity, layer membership and hierarchy level.
    ChunkError validateKey(const ChunkKey& key) const;
    // Deterministic manifest-lattice bounds for a valid key. The edge is
    // chunkSize / 2^chunkLevel for DyadicSubdivision (chunkSize for Fixed).
    ChunkResult boundsForKey(const ChunkKey& key, glm::vec3& cubeMin,
                             float& cubeLength) const;

    static std::uint64_t hashWorldId(const std::string& worldId);

private:
    Spec spec_;
};
