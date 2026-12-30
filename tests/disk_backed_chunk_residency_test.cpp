// CPU-only acceptance suite for native chunk storage and the bounded parallel
// pager (Phases 1-2 of disk-backed octree chunk residency). Covers stable
// manifest/key identity, exact OCTREE_GZIP and native SDFCMP01_NATIVE
// round-trips, container/header/corruption validation, atomic publication fault
// injection, revision/coalescing/cancel/budget behavior and real octree
// snapshot capture. No Vulkan/GPU code is linked or executed.
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeFile.hpp"
#include "src/geometry/octree/OctreeNodeSerialized.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"
#include "src/geometry/octree/compression/SdfErrorBounds.hpp"
#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"
#include "src/geometry/octree/compression/SdfGeometryTemplate.hpp"
#include "src/geometry/octree/compression/SdfSpatialInstance.hpp"
#include "src/geometry/octree/residency/ChunkCodec.hpp"
#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"
#include "src/geometry/octree/residency/ChunkEncodedPayload.hpp"
#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkErrorCode.hpp"
#include "src/geometry/octree/residency/ChunkFileHeader.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkLedgerState.hpp"
#include "src/geometry/octree/residency/ChunkPager.hpp"
#include "src/geometry/octree/residency/ChunkPagerConfig.hpp"
#include "src/geometry/octree/residency/ChunkPagerDiagnostics.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"
#include "src/geometry/octree/residency/ChunkSource.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/geometry/octree/residency/ChunkStoreFaults.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100)
            std::cerr << "FAIL: " << what << "\n";
    }
}

std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }

std::string tempBase() {
    const char* env = std::getenv("CHUNK_RESIDENCY_TEST_DIR");
    std::string base = env != nullptr ? env : "logs/disk-backed-chunk-residency";
    base += "/test-" + std::to_string(static_cast<long long>(::getpid()));
    return base;
}

void removeTree(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
}

std::vector<std::uint8_t> readFileBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
}

void writeFileBytes(const std::string& path,
                    const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

std::vector<std::string> listFilesRecursive(const std::string& root) {
    std::vector<std::string> files;
    std::error_code ec;
    if (!std::filesystem::exists(root, ec)) return files;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(root, ec)) {
        if (entry.is_regular_file()) files.push_back(entry.path().string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

bool hasTempFiles(const std::string& root) {
    for (const std::string& path : listFilesRecursive(root))
        if (path.find(".tmp.") != std::string::npos) return true;
    return false;
}

int countOpenFds() {
    std::error_code ec;
    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd", ec))
        (void)entry, ++count;
    return count;
}

ChunkStoreManifest::Spec makeManifestSpec(const std::string& worldId =
                                               "disk-residency-test-world") {
    ChunkStoreManifest::Spec spec;
    spec.worldId = worldId;
    spec.worldIdHash = ChunkStoreManifest::hashWorldId(worldId);
    spec.latticeOrigin = glm::vec3(0.0f);
    spec.chunkSize = 8.0f;
    spec.hierarchyPolicy = ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
    spec.rootMin = glm::vec3(0.0f);
    spec.rootLength = 16.0f;
    spec.defaultGzipLevel = 1;
    spec.layers = {{1, "solid", 10}, {2, "water", 11}};
    return spec;
}

ChunkKey makeKey(const ChunkStoreManifest& manifest, std::uint32_t layer,
                 std::int32_t gx, std::int32_t gy, std::int32_t gz,
                 std::uint32_t level = 0) {
    ChunkKey key;
    key.worldIdHash = manifest.worldIdHash();
    key.layerId = layer;
    key.gridX = gx;
    key.gridY = gy;
    key.gridZ = gz;
    key.chunkLevel = level;
    return key;
}

ChunkCodecOptions smallCodecOptions() {
    ChunkCodecOptions options;
    options.gzipLevel = 1;
    options.gzipBufferBytes = 4096;
    options.maxUncompressedBytes = 8ull << 20;
    options.maxStoredBytes = 16ull << 20;
    options.maxSnapshotBytes = 8ull << 20;
    options.maxNodeCount = 200000;
    return options;
}

ChunkNodeRecord makeRecord(std::uint32_t index, std::uint32_t seed) {
    ChunkNodeRecord record;
    for (int i = 0; i < 8; ++i) {
        if (index == 0u) {
            static constexpr std::uint32_t special[8] = {
                0x7FC00001u, 0x7FA00001u, 0x7F800000u, 0xFF800000u,
                0x80000000u, 0x3F800000u, 0xBF800000u, 0x00000000u};
            record.sdfBits[static_cast<std::size_t>(i)] = special[i];
        } else {
            const float value =
                static_cast<float>(static_cast<int>(index) % 17 - 8) * 0.25f +
                static_cast<float>(i) * 0.125f +
                static_cast<float>(seed % 11u) * 0.0625f;
            record.sdfBits[static_cast<std::size_t>(i)] = bits(value);
        }
    }
    record.brushIndex = static_cast<std::int32_t>((index + seed) % 31) - 3;
    record.textureType = static_cast<std::int32_t>((index + seed) % 5);
    record.dataBits[0] = bits(static_cast<float>(index % 7) * 0.125f);
    record.dataBits[1] = bits(static_cast<float>(seed % 13) * 0.5f);
    record.hsvBits[0] = bits(static_cast<float>(index % 9) / 9.0f);
    record.hsvBits[1] = bits(0.5f);
    record.hsvBits[2] = bits(0.25f);
    record.bits = static_cast<std::uint8_t>(index % 3u);
    if ((index + seed) % 17u == 0u) record.bits |= 0x80u;
    record.lod = static_cast<std::uint8_t>((index + seed) % 13u);
    record.chunkLod = static_cast<std::uint8_t>((seed + index % 5u) % 8u);
    return record;
}

bool appendPreorder(std::vector<ChunkNodeRecord>& nodes,
                    std::vector<std::uint32_t>& versions,
                    std::uint32_t target, std::uint32_t depth,
                    std::uint32_t seed) {
    if (nodes.size() >= target) return true;
    const std::uint32_t index = static_cast<std::uint32_t>(nodes.size());
    nodes.push_back(makeRecord(index, seed));
    versions.push_back((index * 2654435761u + seed * 17u) & 0xFFFFu);
    if (nodes.size() >= target || depth >= 12u) return true;
    for (int slot = 0; slot < 8 && nodes.size() < target; ++slot) {
        // Deterministically leave some octants missing while retaining a
        // multi-level hierarchy.
        if (depth > 1u && ((slot + static_cast<int>(depth) + static_cast<int>(seed)) % 5 == 0))
            continue;
        const std::uint32_t childIndex = static_cast<std::uint32_t>(nodes.size());
        if (!appendPreorder(nodes, versions, target, depth + 1u, seed)) return false;
        if (childIndex < nodes.size())
            nodes[index].children[static_cast<std::size_t>(slot)] = childIndex;
    }
    return true;
}

ChunkSnapshot makeSyntheticSnapshot(const ChunkStoreManifest& manifest,
                                    const ChunkKey& key,
                                    std::uint64_t revision,
                                    std::uint32_t nodeCount,
                                    std::uint32_t seed) {
    glm::vec3 min{0.0f};
    float length = 0.0f;
    (void)manifest.boundsForKey(key, min, length);
    ChunkSnapshot snapshot;
    snapshot.key = key;
    snapshot.cubeMin = min;
    snapshot.cubeLength = length;
    snapshot.revision = revision;
    snapshot.payloadKind = ChunkPayloadKind::OctreeGzip;
    snapshot.payloadVersion = 1;
    appendPreorder(snapshot.nodes, snapshot.nodeVersions, nodeCount, 0, seed);
    return snapshot;
}

ChunkSnapshot copyWithRevision(ChunkSnapshot snapshot, std::uint64_t revision) {
    snapshot.revision = revision;
    return snapshot;
}

ChunkSnapshot makeEmptySnapshot(const ChunkStoreManifest& manifest,
                                const ChunkKey& key, std::uint64_t revision) {
    glm::vec3 min{0.0f};
    float length = 0.0f;
    (void)manifest.boundsForKey(key, min, length);
    ChunkSnapshot snapshot;
    check(ChunkSnapshot::createEmpty(key, min, length, revision, snapshot).success,
          "createEmpty snapshot succeeds");
    return snapshot;
}

ChunkFileHeader::Spec headerSpecFor(const ChunkSnapshot& snapshot,
                                    const ChunkEncodedPayload& encoded) {
    ChunkFileHeader::Spec spec;
    spec.containerVersion = ChunkFileHeader::kContainerVersion;
    spec.flags = encoded.hasNodeVersions ? ChunkFileHeader::kFlagHasNodeVersions
                                         : 0u;
    spec.payloadKind = encoded.payloadKind;
    spec.payloadVersion = encoded.payloadVersion;
    spec.layerId = snapshot.key.layerId;
    spec.chunkLevel = snapshot.key.chunkLevel;
    spec.gridX = snapshot.key.gridX;
    spec.gridY = snapshot.key.gridY;
    spec.gridZ = snapshot.key.gridZ;
    spec.cubeMin = snapshot.cubeMin;
    spec.cubeLength = snapshot.cubeLength;
    spec.worldIdHash = snapshot.key.worldIdHash;
    spec.chunkRevision = snapshot.revision;
    spec.nodeCount = encoded.nodeCount;
    spec.uncompressedBytes = encoded.uncompressedBytes;
    spec.storedBytes = encoded.storedBytes.size();
    spec.codec = encoded.codec;
    spec.codecFlags = encoded.codecFlags;
    spec.payloadCrc32 = encoded.payloadCrc32;
    return spec;
}

bool encodeAndPublish(ChunkStore& store, const ChunkSnapshot& snapshot,
                      const ChunkCodecOptions& options,
                      ChunkFileHeader* outHeader = nullptr,
                      ChunkEncodedPayload* outEncoded = nullptr,
                      const std::function<ChunkResult()>& guard = {}) {
    ChunkEncodedPayload encoded;
    if (!ChunkCodec::encode(snapshot, options, encoded).success) return false;
    const ChunkFileHeader header =
        ChunkFileHeader::fromSpec(headerSpecFor(snapshot, encoded));
    const ChunkResult result = store.publishChunk(
        snapshot.key, header, encoded.storedBytes, guard, true, true);
    if (!result.success) return false;
    if (outHeader != nullptr) *outHeader = header;
    if (outEncoded != nullptr) *outEncoded = encoded;
    return true;
}

bool decodeStored(const ChunkStore& store, const ChunkKey& key,
                  const ChunkCodecOptions& options, ChunkSnapshot& out,
                  ChunkFileHeader* outHeader = nullptr,
                  ChunkError* outError = nullptr) {
    ChunkFileHeader header;
    std::vector<std::uint8_t> payload;
    ChunkResult read = store.readChunk(key, options, header, payload);
    if (!read.success) {
        if (outError != nullptr) *outError = read.error;
        return false;
    }
    ChunkResult decoded = ChunkCodec::decode(header, payload.data(), payload.size(),
                                            options, out);
    if (!decoded.success) {
        if (outError != nullptr) *outError = decoded.error;
        return false;
    }
    if (outHeader != nullptr) *outHeader = header;
    return true;
}

ChunkSnapshot makeCompressedFixture(std::vector<std::uint8_t>* outBytes = nullptr) {
    SdfCompressedOctree doc;
    doc.config.sanitize();
    SdfGeometryTemplate tmpl;
    tmpl.kind = SdfRepresentationKind::Structural;
    tmpl.structural.valid = true;
    for (int i = 0; i < 8; ++i)
        tmpl.structural.sdf[i] =
            (i & 1) != 0 ? 0.3f : -0.4f;
    for (int i = 0; i < 8; ++i) tmpl.structural.children[i] = -1;
    const std::uint32_t tid = doc.addTemplate(tmpl);
    SdfSpatialInstance instance;
    instance.templateId = tid;
    instance.position = glm::vec3(1.0f, 2.0f, 3.0f);
    instance.scale = glm::vec3(4.0f);
    instance.brushIndex = 7;
    instance.textureType = 2;
    doc.addInstance(instance);
    SdfSpatialInstance shared = instance;
    shared.position = glm::vec3(9.0f, 2.0f, 3.0f);
    doc.addInstance(shared);
    doc.rootTemplate = 0;
    doc.rootInstance = 0;
    std::vector<std::uint8_t> bytes;
    std::string error;
    const bool okay = SdfCompressedSerializer::serialize(doc, bytes, &error);
    check(okay, "SDFCMP01 fixture serializes: " + error);
    if (outBytes != nullptr) *outBytes = bytes;
    ChunkSnapshot snapshot;
    const ChunkKey key = [] {
        ChunkKey k;
        k.worldIdHash = 999u;
        k.layerId = 1;
        k.gridX = 3;
        k.gridY = -2;
        k.gridZ = 5;
        return k;
    }();
    const ChunkResult created = ChunkSnapshot::createNative(
        key, glm::vec3(24.0f, -16.0f, 40.0f), 8.0f, 5, bytes, snapshot);
    check(created.success, "native SDFCMP01 snapshot creates/validates");
    return snapshot;
}

std::vector<std::uint8_t> makeEmptyV1SdfCmpBytes() {
    SdfCompressedOctree doc;
    doc.config.sanitize();
    std::vector<std::uint8_t> bytes;
    std::string error;
    check(SdfCompressedSerializer::serialize(doc, bytes, &error),
          "empty SDFCMP01 document serializes");
    if (bytes.size() >= 12u) {
        bytes[8] = 1;
        bytes[9] = 0;
        bytes[10] = 0;
        bytes[11] = 0;
    }
    SdfCompressedOctree decoded;
    check(SdfCompressedSerializer::deserialize(bytes.data(), bytes.size(),
                                               decoded, &error),
          "patched SDFCMP01 v1 bytes deserialize");
    return bytes;
}

template <typename Predicate>
bool waitUntil(Predicate predicate, int timeoutMs = 8000) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
               .count() < timeoutMs) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return predicate();
}

bool waitForSaves(ChunkPager& pager, std::size_t count,
                  std::vector<ChunkSaveCompletion>& out,
                  int timeoutMs = 8000) {
    const auto start = std::chrono::steady_clock::now();
    while (out.size() < count &&
           std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
                   .count() < timeoutMs) {
        auto batch = pager.pollSaveCompletions();
        if (!batch.empty()) {
            for (auto& item : batch) out.push_back(std::move(item));
            continue;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return out.size() >= count;
}

bool waitForLoads(ChunkPager& pager, std::size_t count,
                  std::vector<ChunkLoadCompletion>& out,
                  int timeoutMs = 8000) {
    const auto start = std::chrono::steady_clock::now();
    while (out.size() < count &&
           std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
                   .count() < timeoutMs) {
        auto batch = pager.pollLoadCompletions();
        if (!batch.empty()) {
            for (auto& item : batch) out.push_back(std::move(item));
            continue;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return out.size() >= count;
}

struct PagerFixture {
    std::string root;
    std::shared_ptr<ChunkStore> store;
    ChunkStoreManifest manifest;
    ChunkStoreFaults faults;
};

bool setupFixture(PagerFixture& fixture, const std::string& name) {
    fixture.root = tempBase() + "/" + name;
    removeTree(fixture.root);
    const ChunkStoreManifest manifest =
        ChunkStoreManifest::create(makeManifestSpec());
    if (!manifest.validate().ok()) return false;
    fixture.manifest = manifest;
    std::unique_ptr<ChunkStore> unique;
    const ChunkResult created =
        ChunkStore::create(fixture.root, manifest, unique, &fixture.faults);
    if (!created.success) return false;
    fixture.store = std::shared_ptr<ChunkStore>(std::move(unique));
    return true;
}

ChunkSource syntheticSource(const PagerFixture& fixture, const ChunkKey& key,
                            std::uint32_t nodeCount, std::uint32_t seed,
                            const ChunkCodecOptions& options) {
    ChunkSnapshot snapshot =
        makeSyntheticSnapshot(fixture.manifest, key, 1, nodeCount, seed);
    ChunkError validation = snapshot.validate();
    check(validation.ok(), "synthetic source snapshot validates");
    const std::uint64_t estimate = snapshot.estimatedBytes();
    if (estimate > options.maxSnapshotBytes) {
        // Keep tests honest if a caller asks for a bigger fixture.
        std::cerr << "WARNING: synthetic snapshot estimate " << estimate
                  << " exceeds cap " << options.maxSnapshotBytes << "\n";
    }
    return ChunkSource::snapshot(
        key, snapshot.cubeMin, snapshot.cubeLength,
        std::make_shared<const ChunkSnapshot>(std::move(snapshot)));
}

ChunkPagerConfig pagerConfigFor(std::uint32_t saveWorkers,
                                std::uint32_t loadWorkers) {
    ChunkPagerConfig config;
    config.saveWorkers = saveWorkers;
    config.loadWorkers = loadWorkers;
    config.codec = smallCodecOptions();
    config.codec.gzipBufferBytes = 4096;
    config.maxQueuedSaveRequests = 32;
    config.maxQueuedLoadRequests = 32;
    config.maxCompletedSaveNotices = 64;
    config.maxCompletedLoadNotices = 16;
    config.maxOpenFiles = 8;
    config.maxSaveScratchBytes = config.saveJobReservationBytes() * 4ull;
    config.maxLoadScratchBytes = config.loadJobReservationBytes() * 4ull;
    return config;
}

bool publishSnapshotDirect(PagerFixture& fixture, const ChunkKey& key,
                           std::uint32_t nodeCount, std::uint32_t seed,
                           std::uint64_t revision,
                           const ChunkCodecOptions& options,
                           ChunkSnapshot* outSnapshot = nullptr) {
    ChunkSnapshot snapshot =
        makeSyntheticSnapshot(fixture.manifest, key, revision, nodeCount, seed);
    if (snapshot.estimatedBytes() > options.maxSnapshotBytes) return false;
    if (outSnapshot != nullptr) *outSnapshot = snapshot;
    return encodeAndPublish(*fixture.store, snapshot, options);
}

void testManifestAndHeaderBasics() {
    const ChunkStoreManifest::Spec spec = makeManifestSpec();
    check(ChunkStoreManifest::create(spec, nullptr).validate().ok(),
          "manifest create/validate succeeds");
    ChunkStoreManifest decoded;
    const std::vector<std::uint8_t> bytes =
        ChunkStoreManifest::create(spec, nullptr).encode();
    check(ChunkStoreManifest::decode(bytes.data(), bytes.size(), decoded).success,
          "manifest encode/decode succeeds");
    check(decoded.worldId() == spec.worldId &&
              decoded.worldIdHash() == spec.worldIdHash &&
              decoded.chunkSize() == spec.chunkSize &&
              decoded.layers().size() == spec.layers.size() &&
              decoded.layers()[0].name == "solid",
          "manifest roundtrip preserves identity/lattice/layers");

    // Deterministic bounds and key validation.
    const ChunkKey key = makeKey(decoded, 1, -2, 3, 4);
    glm::vec3 min{0.0f};
    float len = 0.0f;
    check(decoded.boundsForKey(key, min, len).success && len == 8.0f &&
              min == glm::vec3(-16.0f, 24.0f, 32.0f),
          "manifest lattice bounds derive deterministically from integer key");
    check(ChunkKey{key} == key && !(key < ChunkKey{key}),
          "ChunkKey equality/order");
    ChunkKey shifted = key;
    shifted.gridX += 1;
    check(key.stableHash() == ChunkKey{key}.stableHash() &&
              key.stableHash() != shifted.stableHash(),
          "ChunkKey stable hash deterministic and distinct");
    ChunkKey wrongWorld = key;
    wrongWorld.worldIdHash ^= 1u;
    check(decoded.validateKey(wrongWorld).code == ChunkErrorCode::WorldMismatch,
          "manifest rejects wrong world identity");
    ChunkKey wrongLayer = key;
    wrongLayer.layerId = 77;
    check(decoded.validateKey(wrongLayer).code == ChunkErrorCode::LayerMismatch,
          "manifest rejects absent layer");
    ChunkKey wrongLevel = key;
    wrongLevel.chunkLevel = 1;
    check(decoded.validateKey(wrongLevel).code == ChunkErrorCode::KeyMismatch,
          "fixed lattice rejects nonzero chunk level");

    // Dyadic hierarchy policy.
    ChunkStoreManifest::Spec dyadicSpec = spec;
    dyadicSpec.hierarchyPolicy = ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
    ChunkStoreManifest dyadic(dyadicSpec);
    ChunkKey level2 = makeKey(dyadic, 1, 2, -1, 0, 2);
    glm::vec3 dMin{0.0f};
    float dLen = 0.0f;
    check(dyadic.validateKey(level2).ok() &&
              dyadic.boundsForKey(level2, dMin, dLen).success &&
              dLen == 2.0f && dMin == glm::vec3(4.0f, -2.0f, 0.0f),
          "dyadic policy scales cell edge from integer level");

    // Manifest corruption/version/CRC.
    {
        std::vector<std::uint8_t> corrupt = bytes;
        corrupt[0] ^= 0xFFu;
        ChunkStoreManifest out;
        check(ChunkStoreManifest::decode(corrupt.data(), corrupt.size(), out).error.code ==
                  ChunkErrorCode::ManifestInvalid,
              "manifest rejects bad magic");
        corrupt = bytes;
        corrupt[8] = 9u;
        check(ChunkStoreManifest::decode(corrupt.data(), corrupt.size(), out).error.code ==
                  ChunkErrorCode::HeaderChecksumMismatch,
              "manifest rejects CRC mismatch");
        const std::uint8_t* p = bytes.data();
        std::vector<std::uint8_t> truncated(p, p + bytes.size() / 2);
        check(ChunkStoreManifest::decode(truncated.data(), truncated.size(), out).error.code ==
                  ChunkErrorCode::HeaderChecksumMismatch ||
                  ChunkStoreManifest::decode(truncated.data(), truncated.size(), out).error.code ==
                  ChunkErrorCode::PayloadTruncated,
              "manifest rejects truncated bytes");
        ChunkStoreManifest::Spec badSpec = spec;
        badSpec.layers.push_back(badSpec.layers.front());
        check(ChunkStoreManifest(badSpec).validate().code ==
                  ChunkErrorCode::ManifestInvalid,
              "manifest rejects duplicate layer id");
        badSpec = spec;
        badSpec.chunkSize = 0.0f;
        check(ChunkStoreManifest(badSpec).validate().code ==
                  ChunkErrorCode::ManifestInvalid,
              "manifest rejects invalid chunk size");
        badSpec = spec;
        badSpec.schemaVersion = 7;
        check(ChunkStoreManifest(badSpec).validate().code ==
                  ChunkErrorCode::ManifestVersionUnsupported,
              "manifest rejects unsupported schema version");
    }

    // Header fixed layout and validation.
    ChunkFileHeader::Spec headerSpec;
    headerSpec.flags = ChunkFileHeader::kFlagHasNodeVersions;
    headerSpec.payloadKind = ChunkPayloadKind::OctreeGzip;
    headerSpec.payloadVersion = 1;
    headerSpec.layerId = 1;
    headerSpec.chunkLevel = 0;
    headerSpec.gridX = 2;
    headerSpec.gridY = -3;
    headerSpec.gridZ = 1;
    headerSpec.cubeMin = glm::vec3(16.0f, -24.0f, 8.0f);
    headerSpec.cubeLength = 8.0f;
    headerSpec.worldIdHash = decoded.worldIdHash();
    headerSpec.chunkRevision = 4;
    headerSpec.nodeCount = 1;
    headerSpec.uncompressedBytes =
        ChunkFileHeader::kOctreePreambleBytes + 96u + 4u;
    headerSpec.storedBytes = 123;
    headerSpec.codec = ChunkCodecId::Gzip;
    headerSpec.codecFlags =
        (static_cast<std::uint32_t>(ChunkFileHeader::kGzipWindowBits) << 8u) | 6u;
    headerSpec.payloadCrc32 = 0x12345678u;
    const ChunkFileHeader header = ChunkFileHeader::fromSpec(headerSpec);
    const std::vector<std::uint8_t> headerBytes = header.encode();
    check(headerBytes.size() == ChunkFileHeader::kFixedHeaderBytes &&
              ChunkFileHeader::kFixedHeaderBytes == 136u,
          "fixed chunk header is exactly 136 bytes");
    ChunkFileHeader parsed;
    check(ChunkFileHeader::decode(headerBytes.data(), headerBytes.size(), parsed).success &&
              parsed.spec().chunkRevision == 4 &&
              parsed.spec().gridY == -3 &&
              parsed.spec().payloadCrc32 == 0x12345678u,
          "fixed header roundtrip preserves fields");

    auto checkHeaderError = [&](const ChunkFileHeader::Spec& changed,
                                ChunkErrorCode expected,
                                const char* what) {
        const std::vector<std::uint8_t> encoded =
            ChunkFileHeader::fromSpec(changed).encode();
        ChunkFileHeader out;
        const ChunkResult result =
            ChunkFileHeader::decode(encoded.data(), encoded.size(), out);
        check(!result.success && result.error.code == expected, what);
    };
    ChunkFileHeader::Spec changed = headerSpec;
    changed.containerVersion = 99;
    checkHeaderError(changed, ChunkErrorCode::UnsupportedContainerVersion,
                     "header rejects unsupported container version");
    changed = headerSpec;
    changed.flags |= 0x100u;
    checkHeaderError(changed, ChunkErrorCode::UnsupportedFlags,
                     "header rejects unknown flags");
    changed = headerSpec;
    changed.payloadKind = static_cast<ChunkPayloadKind>(77);
    checkHeaderError(changed, ChunkErrorCode::UnsupportedPayloadKind,
                     "header rejects unsupported payload kind");
    changed = headerSpec;
    changed.payloadVersion = 9;
    checkHeaderError(changed, ChunkErrorCode::UnsupportedPayloadVersion,
                     "header rejects unsupported payload version");
    changed = headerSpec;
    changed.codec = ChunkCodecId::None;
    checkHeaderError(changed, ChunkErrorCode::UnsupportedCodec,
                     "header rejects codec/payload mismatches");
    changed = headerSpec;
    changed.codecFlags = (static_cast<std::uint32_t>(ChunkFileHeader::kGzipWindowBits) << 8u) |
                        0u;
    checkHeaderError(changed, ChunkErrorCode::HeaderInvalid,
                     "header rejects invalid gzip codec flags");
    changed = headerSpec;
    changed.reserved[2] = 3;
    checkHeaderError(changed, ChunkErrorCode::HeaderInvalid,
                     "header rejects non-zero reserved fields");
    changed = headerSpec;
    changed.storedBytes = UINT64_MAX;
    const std::vector<std::uint8_t> overflowBytes =
        ChunkFileHeader::fromSpec(changed).encode();
    ChunkFileHeader overflowOut;
    const ChunkResult overflowResult = ChunkFileHeader::decode(
        overflowBytes.data(), overflowBytes.size(), overflowOut);
    check(!overflowResult.success &&
              overflowResult.error.code == ChunkErrorCode::SizeOverflow,
          "header rejects overflowing declared payload size");

    std::vector<std::uint8_t> corruptHeader = headerBytes;
    corruptHeader[0] ^= 0x55u;
    ChunkFileHeader outHeader;
    check(ChunkFileHeader::decode(corruptHeader.data(), corruptHeader.size(), outHeader).error.code ==
              ChunkErrorCode::HeaderInvalid,
          "header rejects corrupted magic");
    corruptHeader = headerBytes;
    corruptHeader[116] ^= 0xFFu;
    check(ChunkFileHeader::decode(corruptHeader.data(), corruptHeader.size(), outHeader).error.code ==
              ChunkErrorCode::HeaderChecksumMismatch,
          "header rejects corrupted header CRC");
    check(ChunkFileHeader::decode(headerBytes.data(), 100, outHeader).error.code ==
              ChunkErrorCode::HeaderTruncated,
          "header rejects truncated header");
}

void testSnapshotValidationAndSyntheticCodec() {
    const ChunkStoreManifest manifest =
        ChunkStoreManifest::create(makeManifestSpec());
    const ChunkKey key = makeKey(manifest, 1, 0, 0, 0);

    // Empty explicit marker round-trip.
    {
        ChunkSnapshot empty = makeEmptySnapshot(manifest, key, 1);
        check(empty.validate().ok(), "empty octree snapshot validates");
        const ChunkCodecOptions options = smallCodecOptions();
        ChunkEncodedPayload encoded;
        check(ChunkCodec::encode(empty, options, encoded).success,
              "empty snapshot encodes");
        const ChunkFileHeader header =
            ChunkFileHeader::fromSpec(headerSpecFor(empty, encoded));
        ChunkSnapshot decoded;
        check(ChunkCodec::decode(header, encoded.storedBytes.data(),
                                 encoded.storedBytes.size(), options, decoded)
                  .success &&
                  decoded.nodes.empty() && decoded == empty,
              "empty snapshot decodes as explicit empty marker");
    }

    // Exact float bits + deterministic canonical payload + version table.
    const ChunkSnapshot snapshot =
        makeSyntheticSnapshot(manifest, key, 7, 257, 13);
    check(snapshot.validate().ok(), "synthetic snapshot validates");
    const ChunkCodecOptions options = smallCodecOptions();
    const std::vector<std::uint8_t> canonical1 =
        [&] {
            std::vector<std::uint8_t> out;
            check(ChunkCodec::serializeCanonicalOctree(snapshot, options, out).success,
                  "canonical octree serialization succeeds");
            return out;
        }();
    std::vector<std::uint8_t> canonical2;
    check(ChunkCodec::serializeCanonicalOctree(snapshot, options, canonical2).success &&
              canonical1 == canonical2,
          "canonical octree serialization is byte-deterministic");
    for (std::uint32_t expected : snapshot.nodes.front().sdfBits) {
        bool found = false;
        for (std::size_t i = 0; i + 4u <= canonical1.size(); i += 4u) {
            const std::uint32_t value =
                static_cast<std::uint32_t>(canonical1[i]) |
                (static_cast<std::uint32_t>(canonical1[i + 1]) << 8u) |
                (static_cast<std::uint32_t>(canonical1[i + 2]) << 16u) |
                (static_cast<std::uint32_t>(canonical1[i + 3]) << 24u);
            if (value == expected) {
                found = true;
                break;
            }
        }
        check(found, "canonical payload preserves exact float bit pattern");
    }
    ChunkEncodedPayload encoded;
    check(ChunkCodec::encode(snapshot, options, encoded).success,
          "synthetic snapshot encodes");
    check(encoded.storedBytes.size() >= 18u &&
              encoded.storedBytes[0] == 0x1f && encoded.storedBytes[1] == 0x8b,
          "OCTREE_GZIP stored payload carries standard gzip wrapper");
    const ChunkFileHeader header =
        ChunkFileHeader::fromSpec(headerSpecFor(snapshot, encoded));
    ChunkSnapshot decoded;
    check(ChunkCodec::decode(header, encoded.storedBytes.data(),
                             encoded.storedBytes.size(), options, decoded)
              .success,
          "synthetic snapshot decodes");
    check(decoded == snapshot, "exact octree snapshot round-trip equality");
    const std::vector<std::uint8_t> canonicalLoaded = [&] {
        std::vector<std::uint8_t> out;
        check(ChunkCodec::serializeCanonicalOctree(decoded, options, out).success,
              "decoded canonical serialization succeeds");
        return out;
    }();
    check(canonicalLoaded == canonical1,
          "decoded snapshot reproduces identical canonical bytes");
    ChunkEncodedPayload encodedAgain;
    check(ChunkCodec::encode(decoded, options, encodedAgain).success &&
              encodedAgain.storedBytes == encoded.storedBytes,
          "repeated encoding is byte-deterministic");

    // Malformed snapshot topology cases.
    auto expectInvalid = [&](ChunkSnapshot bad, ChunkErrorCode code,
                             const char* what) {
        const ChunkError error = bad.validate();
        check(!error.ok() && error.code == code, what);
    };
    {
        ChunkSnapshot bad = makeSyntheticSnapshot(manifest, key, 1, 2, 1);
        bad.nodes[1].children[0] = 0;
        expectInvalid(bad, ChunkErrorCode::InvalidTopology,
                      "snapshot validation rejects cyclic/zero child reference");
        bad = makeSyntheticSnapshot(manifest, key, 1, 3, 1);
        bad.nodes[0].children[0] = 99;
        expectInvalid(bad, ChunkErrorCode::InvalidTopology,
                      "snapshot validation rejects out-of-range child");
        bad = makeSyntheticSnapshot(manifest, key, 1, 3, 1);
        // Make two slots reference the same local record (duplicate parent).
        for (int i = 0; i < 8; ++i)
            if (bad.nodes[0].children[static_cast<std::size_t>(i)] !=
                ChunkNodeRecord::kNoChild) {
                for (int j = i + 1; j < 8; ++j)
                    if (bad.nodes[0].children[static_cast<std::size_t>(j)] ==
                        ChunkNodeRecord::kNoChild) {
                        bad.nodes[0].children[static_cast<std::size_t>(j)] =
                            bad.nodes[0].children[static_cast<std::size_t>(i)];
                        break;
                    }
                break;
            }
        expectInvalid(bad, ChunkErrorCode::InvalidTopology,
                      "snapshot validation rejects duplicate child reference");
        bad = makeSyntheticSnapshot(manifest, key, 1, 2, 1);
        bad.nodes.clear();
        bad.nodes.push_back(makeRecord(0, 1));
        bad.nodes.push_back(makeRecord(1, 1));
        bad.nodeVersions = {0, 0};
        expectInvalid(bad, ChunkErrorCode::InvalidTopology,
                      "snapshot validation rejects unreachable trailing record");
        bad = makeSyntheticSnapshot(manifest, key, 1, 2, 1);
        bad.nodes[0].children[0] = 2;
        bad.nodes[1].children[0] = ChunkNodeRecord::kNoChild;
        // Preorder requires 1 here, 2 is out of order/range.
        expectInvalid(bad, ChunkErrorCode::InvalidTopology,
                      "snapshot validation rejects non-preorder child order");
        bad = makeSyntheticSnapshot(manifest, key, 1, 2, 1);
        bad.nodeVersions.pop_back();
        expectInvalid(bad, ChunkErrorCode::InvalidSnapshot,
                      "snapshot validation rejects misaligned version table");
        bad = makeSyntheticSnapshot(manifest, key, 1, 2, 1);
        bad.cubeMin.x = INFINITY;
        expectInvalid(bad, ChunkErrorCode::BoundsMismatch,
                      "snapshot validation rejects non-finite bounds");
    }

    // Container/header corruption via codec decode.
    {
        ChunkSnapshot bad = snapshot;
        std::vector<std::uint8_t> bytes = encoded.storedBytes;
        bytes[bytes.size() / 2] ^= 0xAAu;
        ChunkFileHeader corruptHeader = header;
        ChunkFileHeader::Spec corruptSpec = corruptHeader.spec();
        corruptSpec.payloadCrc32 =
            ChunkCodec::crc32(bytes.data(), bytes.size());
        corruptHeader = ChunkFileHeader::fromSpec(corruptSpec);
        ChunkSnapshot out;
        check(ChunkCodec::decode(corruptHeader, bytes.data(), bytes.size(),
                                 options, out)
                      .error.code == ChunkErrorCode::DecompressionError,
              "codec rejects corrupted gzip stream after CRC match");
        bytes = encoded.storedBytes;
        bytes.resize(bytes.size() - 4);
        corruptSpec = header.spec();
        corruptSpec.storedBytes = bytes.size();
        corruptSpec.payloadCrc32 = ChunkCodec::crc32(bytes.data(), bytes.size());
        corruptHeader = ChunkFileHeader::fromSpec(corruptSpec);
        const ChunkErrorCode truncatedCode =
            ChunkCodec::decode(corruptHeader, bytes.data(), bytes.size(),
                               options, out)
                .error.code;
        check(truncatedCode == ChunkErrorCode::DecompressionError ||
                  truncatedCode == ChunkErrorCode::PayloadTruncated,
              "codec rejects truncated gzip stream");
        bytes = encoded.storedBytes;
        bytes.push_back(0u);
        corruptSpec = header.spec();
        corruptSpec.storedBytes = bytes.size();
        corruptSpec.payloadCrc32 = ChunkCodec::crc32(bytes.data(), bytes.size());
        corruptHeader = ChunkFileHeader::fromSpec(corruptSpec);
        check(ChunkCodec::decode(corruptHeader, bytes.data(), bytes.size(),
                                 options, out)
                      .error.code == ChunkErrorCode::PayloadCorrupt,
              "codec rejects trailing bytes after gzip stream");
        check(ChunkCodec::decode(header, encoded.storedBytes.data(),
                                 encoded.storedBytes.size(), options, out)
                      .success,
              "codec decodes original after corruption tests");
        (void)bad;
    }

    // Decompression cap / node count cap enforcement.
    {
        ChunkCodecOptions lowCap = options;
        lowCap.maxNodeCount = 10;
        check(ChunkCodec::decode(header, encoded.storedBytes.data(),
                                 encoded.storedBytes.size(), lowCap, decoded)
                      .error.code == ChunkErrorCode::NodeCountLimitExceeded,
              "decoder rejects node count above configured cap before inflate");
        lowCap = options;
        lowCap.maxUncompressedBytes = 64;
        check(ChunkCodec::decode(header, encoded.storedBytes.data(),
                                 encoded.storedBytes.size(), lowCap, decoded)
                      .error.code == ChunkErrorCode::SizeLimitExceeded,
              "decoder rejects declared uncompressed size above cap");
        // Independently compress large zero data: bounded inflate refuses it.
        std::vector<std::uint8_t> zeros(256u * 1024u, 0u);
        std::vector<std::uint8_t> bomb;
        check(ChunkCodec::gzipCompress(zeros.data(), zeros.size(), 9, 4096,
                                       4u << 20,
                                       bomb)
                  .success,
              "gzip bomb fixture compresses");
        std::vector<std::uint8_t> inflated;
        check(ChunkCodec::gzipDecompress(bomb.data(), bomb.size(), 4096,
                                         64u * 1024u, inflated)
                      .error.code == ChunkErrorCode::SizeLimitExceeded &&
                  inflated.empty(),
              "bounded decompress rejects output cap without partial data");
        std::vector<std::uint8_t> truncatedBomb(bomb.begin(), bomb.begin() + bomb.size() / 2);
        check(!ChunkCodec::gzipDecompress(truncatedBomb.data(),
                                          truncatedBomb.size(), 4096,
                                          4u << 20, inflated)
                   .success,
              "bounded decompress rejects truncated stream");
        // Header declares a smaller uncompressed size than the gzip stream.
        ChunkFileHeader::Spec trapSpec = header.spec();
        trapSpec.uncompressedBytes =
            ChunkFileHeader::kOctreePreambleBytes + 96u + 4u;
        // Keep payload CRC equal; inflate output cap is the smaller declared size.
        const ChunkFileHeader trapHeader = ChunkFileHeader::fromSpec(trapSpec);
        check(ChunkCodec::decode(trapHeader, encoded.storedBytes.data(),
                                 encoded.storedBytes.size(), options, decoded)
                      .error.code == ChunkErrorCode::SizeLimitExceeded,
              "inflate is bounded by header declared uncompressed size");
    }

    // Gzip level/buffer compatibility across levels and buffer sizes.
    {
        const std::vector<std::uint8_t> input = canonical1;
        for (int level : {1, 3, 6, 9}) {
            for (std::size_t buffer : {std::size_t(1024), std::size_t(16384),
                                       std::size_t(65536)}) {
                std::vector<std::uint8_t> compressed;
                const ChunkResult compress = ChunkCodec::gzipCompress(
                    input.data(), input.size(), level, buffer,
                    options.maxStoredBytes, compressed);
                check(compress.success,
                      "gzip compresses at level/buffer combination");
                std::vector<std::uint8_t> out;
                const ChunkResult decompress = ChunkCodec::gzipDecompress(
                    compressed.data(), compressed.size(), buffer,
                    options.maxUncompressedBytes, out);
                check(decompress.success && out == input,
                      "gzip roundtrip exact across level/buffer");
            }
        }
    }

    // Codec options validation.
    {
        ChunkCodecOptions bad = options;
        bad.gzipLevel = 0;
        check(!bad.validate().ok(), "codec validates gzip level range");
        bad = options;
        bad.gzipBufferBytes = 100;
        check(!bad.validate().ok(), "codec validates buffer range");
        bad = options;
        bad.maxNodeCount = 0;
        check(!bad.validate().ok(), "codec validates node cap");
    }
    (void)encodeAndPublish;
}

void applyBox(Octree& tree, const glm::vec3& center, float half,
              int brushIndex) {
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    const Transformation model(
        BoundingBox(center - glm::vec3(half), center + glm::vec3(half)), 0.0f,
        0.0f, 0.0f);
    const BoxDistanceFunction function(model, 0.0f);
    tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(brushIndex),
               painter, 0.5f, simplifier, update, remove);
}

void testRealOctreeSnapshotAndRoundtrip() {
    Octree tree(BoundingCube(glm::vec3(0.0f), 16.0f), 8.0f);
    applyBox(tree, glm::vec3(3.0f, 3.0f, 3.0f), 1.3f, 1);
    applyBox(tree, glm::vec3(11.0f, 3.0f, 3.0f), 1.1f, 2);
    applyBox(tree, glm::vec3(3.0f, 11.0f, 3.0f), 1.0f, 3);

    ChunkStoreManifest::Spec spec = makeManifestSpec("real-octree-world");
    spec.rootLength = 16.0f;
    const ChunkStoreManifest manifest =
        ChunkStoreManifest::create(spec);
    const ChunkCodecOptions options = smallCodecOptions();
    const ChunkKey key000 = makeKey(manifest, 1, 0, 0, 0);
    const ChunkKey key100 = makeKey(manifest, 1, 1, 0, 0);
    const ChunkKey key010 = makeKey(manifest, 1, 0, 1, 0);

    ChunkSnapshot snapshot000;
    std::uint64_t lockNs = 0;
    ChunkResult capture = ChunkSnapshotBuilder::captureOctree(
        tree, key000, glm::vec3(0.0f), 8.0f, 1, options, snapshot000, &lockNs);
    check(capture.success, "real octree cell (0,0,0) captures");
    if (capture.success) {
        check(snapshot000.validate().ok(), "captured real snapshot validates");
        check(snapshot000.nodes.size() > 1u,
              "real chunk capture copies a multi-level subtree");
        check(snapshot000.nodeVersions.size() == snapshot000.nodes.size(),
              "real capture carries aligned node version table");
        check(lockNs > 0u, "capture reports lock hold duration");
    } else {
        std::cerr << "capture detail: " << capture.error.toString() << "\n";
    }
    ChunkSnapshot snapshot100;
    ChunkSnapshot snapshot010;
    ChunkResult capture100 = ChunkSnapshotBuilder::captureOctree(
        tree, key100, glm::vec3(8.0f, 0.0f, 0.0f), 8.0f, 1, options, snapshot100);
    check(capture100.success,
          "real octree sibling cell (1,0,0) captures");
    if (!capture100.success)
        std::cerr << "capture100: " << capture100.error.toString() << "\n";
    ChunkResult capture010 = ChunkSnapshotBuilder::captureOctree(
        tree, key010, glm::vec3(0.0f, 8.0f, 0.0f), 8.0f, 1, options, snapshot010);
    check(capture010.success,
          "real octree sibling cell (0,1,0) captures");
    if (!capture010.success)
        std::cerr << "capture010: " << capture010.error.toString() << "\n";
    check(snapshot000.validate().ok() && snapshot100.validate().ok() &&
              snapshot010.validate().ok(),
          "sibling real chunk snapshots validate");

    // Capture determinism and detached immutability.
    ChunkSnapshot snapshot000again;
    check(ChunkSnapshotBuilder::captureOctree(
              tree, key000, glm::vec3(0.0f), 8.0f, 1, options,
              snapshot000again)
              .success &&
              snapshot000again == snapshot000,
          "repeated real capture is deterministic");
    const ChunkSnapshot beforeEdit = snapshot000;
    applyBox(tree, glm::vec3(3.0f, 3.0f, 3.0f), 1.4f, 9);
    check(snapshot000 == beforeEdit,
          "detached snapshot is unaffected by later live tree edits");
    ChunkSnapshot afterEdit;
    check(ChunkSnapshotBuilder::captureOctree(
              tree, key000, glm::vec3(0.0f), 8.0f, 2, options, afterEdit)
              .success &&
              afterEdit.revision == 2 &&
              !(afterEdit == snapshot000),
          "new live capture reflects edit/revision");

    // Missing/out-of-root cells produce typed errors.
    ChunkSnapshot missing;
    check(ChunkSnapshotBuilder::captureOctree(
              tree, makeKey(manifest, 1, 3, 0, 0), glm::vec3(24.0f, 0.0f, 0.0f),
              8.0f, 1, options, missing)
                  .error.code == ChunkErrorCode::BoundsMismatch,
          "capture rejects cell outside octree root");
    ChunkSnapshot absent;
    Octree emptyTree(BoundingCube(glm::vec3(0.0f), 16.0f), 8.0f);
    ChunkResult absentResult = ChunkSnapshotBuilder::captureOctree(
        emptyTree, makeKey(manifest, 1, 1, 1, 1), glm::vec3(8.0f), 8.0f, 1,
        options, absent);
    check(absentResult.error.code == ChunkErrorCode::ChunkNotFound,
          "capture reports absent chunk subtree as ChunkNotFound");

    // Exact store round-trip of the real captured snapshot.
    const std::string root = tempBase() + "/real-store";
    removeTree(root);
    std::unique_ptr<ChunkStore> store;
    check(ChunkStore::create(root, manifest, store).success,
          "real octree store creates");
    ChunkSnapshot rev1 = snapshot000;
    rev1.revision = 7;
    ChunkSnapshot loaded;
    check(encodeAndPublish(*store, rev1, options), "real chunk publishes");
    ChunkFileHeader header;
    check(decodeStored(*store, key000, options, loaded, &header),
          "real chunk loads/decodes");
    check(loaded == rev1, "real octree chunk exact snapshot round-trip");
    check(header.spec().chunkRevision == 7 &&
              header.spec().payloadKind == ChunkPayloadKind::OctreeGzip &&
              header.spec().codec == ChunkCodecId::Gzip &&
              header.spec().flags == ChunkFileHeader::kFlagHasNodeVersions,
          "real chunk header records revision/payload/codec/version-table flag");
    const std::string path = store->chunkPath(key000);
    const std::vector<std::uint8_t> raw = readFileBytes(path);
    check(raw.size() >= ChunkFileHeader::kFixedHeaderBytes + 2u &&
              raw[ChunkFileHeader::kFixedHeaderBytes] == 0x1f &&
              raw[ChunkFileHeader::kFixedHeaderBytes + 1] == 0x8b,
          "real chunk stored payload is gzip-wrapped");
    ChunkSnapshot rev1Again;
    check(encodeAndPublish(*store, rev1, options) &&
              decodeStored(*store, key000, options, rev1Again) &&
              rev1Again == rev1,
          "real chunk republish/load remains exact");
    const std::vector<std::uint8_t> rawAgain = readFileBytes(path);
    check(raw == rawAgain, "real chunk publication is byte-deterministic");
    check(store->chunkPath(key100) != path && store->chunkPath(key010) != path &&
              store->chunkPath(key100) != store->chunkPath(key010),
          "different chunks have deterministic independent paths");
    check(!hasTempFiles(root), "real store publication leaves no temp files");
}

void testNativeSdfCmpChunks() {
    std::vector<std::uint8_t> fixtureBytes;
    const ChunkSnapshot nativeSnapshot =
        makeCompressedFixture(&fixtureBytes);
    const ChunkCodecOptions options = smallCodecOptions();
    check(nativeSnapshot.payloadKind == ChunkPayloadKind::SdfCmp01Native &&
              nativeSnapshot.payloadVersion == 2 &&
              nativeSnapshot.nativeBytes == fixtureBytes &&
              nativeSnapshot.nodes.empty() &&
              nativeSnapshot.nodeVersions.empty(),
          "native snapshot owns exact SDFCMP01 v2 bytes only");
    check(fixtureBytes.size() >= 12u &&
              std::memcmp(fixtureBytes.data(), "SDFCMP01", 8) == 0,
          "native fixture carries SDFCMP01 magic without wrapper");

    ChunkEncodedPayload encoded;
    check(ChunkCodec::encode(nativeSnapshot, options, encoded).success,
          "SDFCMP01_NATIVE encodes");
    check(encoded.payloadKind == ChunkPayloadKind::SdfCmp01Native &&
              encoded.codec == ChunkCodecId::None && encoded.codecFlags == 0u &&
              !encoded.hasNodeVersions && encoded.nodeCount == 0u &&
              encoded.storedBytes == fixtureBytes &&
              encoded.payloadCrc32 ==
                  ChunkCodec::crc32(fixtureBytes.data(), fixtureBytes.size()),
          "native encoding stores exact bytes verbatim without gzip/transcode");
    const ChunkFileHeader header =
        ChunkFileHeader::fromSpec(headerSpecFor(nativeSnapshot, encoded));
    check(header.spec().codec == ChunkCodecId::None &&
              header.spec().payloadKind == ChunkPayloadKind::SdfCmp01Native &&
              header.spec().flags == 0u &&
              header.spec().payloadVersion == 2u,
          "native chunk header declares codec none and native kind");
    ChunkSnapshot decoded;
    check(ChunkCodec::decode(header, encoded.storedBytes.data(),
                             encoded.storedBytes.size(), options, decoded)
              .success &&
              decoded == nativeSnapshot,
          "native chunk decode preserves exact bytes/snapshot");

    // Store file bytes prove no gzip wrapper around the native payload.
    PagerFixture fixture;
    check(setupFixture(fixture, "native-store"), "native fixture setup");
    const ChunkKey key = makeKey(fixture.manifest, 1, 2, -1, 4);
    ChunkSnapshot native = nativeSnapshot;
    native.key = key;
    native.cubeMin = glm::vec3(16.0f, -8.0f, 32.0f);
    native.cubeLength = fixture.manifest.chunkSize();
    check(native.validate().ok(), "native snapshot with manifest key validates");
    check(encodeAndPublish(*fixture.store, native, options),
          "native chunk publishes to store");
    const std::vector<std::uint8_t> raw =
        readFileBytes(fixture.store->chunkPath(key));
    check(raw.size() == ChunkFileHeader::kFixedHeaderBytes + fixtureBytes.size(),
          "native chunk file size is header plus exact native bytes");
    check(std::memcmp(raw.data() + ChunkFileHeader::kFixedHeaderBytes,
                      fixtureBytes.data(), fixtureBytes.size()) == 0,
          "native chunk payload bytes are verbatim SDFCMP01");
    check(std::memcmp(raw.data() + ChunkFileHeader::kFixedHeaderBytes,
                      "SDFCMP01", 8) == 0,
          "native chunk payload is not gzip wrapped");
    ChunkSnapshot loaded;
    ChunkFileHeader loadedHeader;
    check(decodeStored(*fixture.store, key, options, loaded, &loadedHeader) &&
              loaded.nativeBytes == fixtureBytes &&
              loadedHeader.spec().codec == ChunkCodecId::None,
          "native chunk loads exact bytes without decompression");
    SdfCompressedOctree restored;
    std::string error;
    check(SdfCompressedSerializer::deserialize(loaded.nativeBytes.data(),
                                               loaded.nativeBytes.size(),
                                               restored, &error),
          "loaded native bytes validate with native serializer");
    SdfCompressedOctree original;
    check(SdfCompressedSerializer::deserialize(fixtureBytes.data(),
                                               fixtureBytes.size(), original,
                                               &error) &&
              restored.geometryHash() == original.geometryHash() &&
              restored.templates.size() == original.templates.size() &&
              restored.instances.size() == original.instances.size(),
          "loaded native document preserves geometry hash/config graph");

    // v1 compatibility: exact bytes stored verbatim and read back.
    const std::vector<std::uint8_t> v1Bytes = makeEmptyV1SdfCmpBytes();
    ChunkSnapshot v1Snapshot;
    ChunkKey v1Key = key;
    v1Key.gridX = 5;
    check(ChunkSnapshot::createNative(
              v1Key, glm::vec3(40.0f, -8.0f, 32.0f), 8.0f, 9, v1Bytes,
              v1Snapshot)
              .success &&
              v1Snapshot.payloadVersion == 1u,
          "SDFCMP01 v1 native snapshot accepted");
    ChunkSnapshot v1Loaded;
    check(encodeAndPublish(*fixture.store, v1Snapshot, options) &&
              decodeStored(*fixture.store, v1Key, options, v1Loaded) &&
              v1Loaded.nativeBytes == v1Bytes &&
              v1Loaded.payloadVersion == 1u,
          "SDFCMP01 v1 bytes round-trip verbatim");

    // Reject invalid/gzip-wrapped native candidates and wrong codec combos.
    std::vector<std::uint8_t> wrapped;
    check(ChunkCodec::gzipCompress(fixtureBytes.data(), fixtureBytes.size(), 1,
                                   4096, options.maxStoredBytes, wrapped)
              .success,
          "gzip-wrapped fixture builds");
    ChunkSnapshot wrappedSnapshot;
    check(!ChunkSnapshot::createNative(key, glm::vec3(0.0f), 8.0f, 1, wrapped,
                                       wrappedSnapshot)
               .success,
          "native snapshot rejects gzip-wrapped SDFCMP bytes");
    ChunkFileHeader::Spec badSpec = header.spec();
    badSpec.codec = ChunkCodecId::Gzip;
    ChunkFileHeader badHeader;
    const std::vector<std::uint8_t> badHeaderBytes =
        ChunkFileHeader::fromSpec(badSpec).encode();
    check(ChunkFileHeader::decode(badHeaderBytes.data(),
                                  badHeaderBytes.size(), badHeader)
                  .error.code == ChunkErrorCode::UnsupportedCodec,
          "header rejects native payload with gzip codec");
    std::vector<std::uint8_t> corrupt = fixtureBytes;
    corrupt[0] ^= 0x10u;
    ChunkSnapshot corruptSnapshot;
    check(!ChunkSnapshot::createNative(key, glm::vec3(0.0f), 8.0f, 1, corrupt,
                                       corruptSnapshot)
               .success,
          "native snapshot rejects corrupted SDFCMP magic");
    std::vector<std::uint8_t> truncated(fixtureBytes.begin(),
                                        fixtureBytes.begin() + fixtureBytes.size() / 2);
    check(!ChunkSnapshot::createNative(key, glm::vec3(0.0f), 8.0f, 1, truncated,
                                       corruptSnapshot)
               .success,
          "native snapshot rejects truncated SDFCMP document");
    // Empty octree and native kinds never gzip each other.
    check(nativeSnapshot.estimatedBytes() >= fixtureBytes.size(),
          "native snapshot estimates owned byte footprint");
}

void testStoreValidationAndCorruption() {
    PagerFixture fixture;
    check(setupFixture(fixture, "store-validation"), "store validation setup");
    const ChunkStoreManifest& manifest = fixture.manifest;
    const ChunkKey key = makeKey(manifest, 1, 0, 0, 0);
    const ChunkCodecOptions options = smallCodecOptions();
    ChunkSnapshot snapshot =
        makeSyntheticSnapshot(manifest, key, 3, 97, 5);
    ChunkFileHeader header;
    ChunkEncodedPayload encoded;
    check(encodeAndPublish(*fixture.store, snapshot, options, &header, &encoded),
          "valid chunk publishes for corruption tests");
    const std::string path = fixture.store->chunkPath(key);
    const std::vector<std::uint8_t> validFile = readFileBytes(path);
    check(path.find("v1/layers/1/") != std::string::npos &&
              path.find("l0_0_0_0.chk") != std::string::npos,
          "chunk path uses integer-derived layer/shard/name");
    check(!manifest.validateKey(makeKey(manifest, 1, 0, 0, 0, 1)).ok(),
          "fixed store key validation rejects level");

    // Missing file.
    ChunkFileHeader outHeader;
    std::vector<std::uint8_t> outPayload;
    const ChunkKey missingKey = makeKey(manifest, 1, 4, 4, 4);
    check(fixture.store->readChunk(missingKey, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::ChunkNotFound,
          "missing chunk file returns typed ChunkNotFound");

    // Header identity/bounds mismatches with valid header CRC.
    auto writeHeaderVariant = [&](const ChunkFileHeader::Spec& spec) {
        const std::vector<std::uint8_t> hb =
            ChunkFileHeader::fromSpec(spec).encode();
        std::vector<std::uint8_t> file = hb;
        file.insert(file.end(), encoded.storedBytes.begin(),
                    encoded.storedBytes.end());
        writeFileBytes(path, file);
    };
    ChunkFileHeader::Spec spec = header.spec();
    spec.worldIdHash ^= 0x1234u;
    writeHeaderVariant(spec);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::IdentityMismatch,
          "store rejects wrong world identity header");
    spec = header.spec();
    spec.layerId = 2;
    writeHeaderVariant(spec);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::LayerMismatch,
          "store rejects wrong layer header");
    spec = header.spec();
    spec.gridX = 1;
    writeHeaderVariant(spec);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::KeyMismatch,
          "store rejects wrong coordinate header");
    spec = header.spec();
    spec.cubeMin.x += 0.25f;
    writeHeaderVariant(spec);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::BoundsMismatch,
          "store rejects cube bounds not matching manifest key");
    spec = header.spec();
    spec.cubeLength = 4.0f;
    writeHeaderVariant(spec);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::BoundsMismatch,
          "store rejects cube edge not matching manifest key");
    spec = header.spec();
    spec.containerVersion = 9;
    writeHeaderVariant(spec);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::UnsupportedContainerVersion,
          "store rejects unsupported container version");
    writeFileBytes(path, validFile);

    // Caps validated before payload allocation.
    ChunkCodecOptions capped = options;
    capped.maxStoredBytes = encoded.storedBytes.size() - 1u;
    check(fixture.store->readChunk(key, capped, outHeader, outPayload)
                  .error.code == ChunkErrorCode::SizeLimitExceeded,
          "store rejects stored payload above cap before alloc");
    capped = options;
    capped.maxUncompressedBytes = snapshot.estimatedBytes();
    capped.maxUncompressedBytes = header.spec().uncompressedBytes - 1u;
    check(fixture.store->readChunk(key, capped, outHeader, outPayload)
                  .error.code == ChunkErrorCode::SizeLimitExceeded,
          "store rejects declared uncompressed size above cap");
    capped = options;
    capped.maxNodeCount = snapshot.nodes.size() - 1u;
    check(fixture.store->readChunk(key, capped, outHeader, outPayload)
                  .error.code == ChunkErrorCode::NodeCountLimitExceeded,
          "store rejects node count above cap");

    // Raw file truncation/trailing/corruption.
    writeFileBytes(path, std::vector<std::uint8_t>(validFile.begin(),
                                                   validFile.begin() + 100));
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::HeaderTruncated,
          "store rejects truncated fixed header");
    writeFileBytes(path, std::vector<std::uint8_t>(
                             validFile.begin(), validFile.end() - 3));
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::PayloadTruncated,
          "store rejects truncated payload");
    std::vector<std::uint8_t> trailing = validFile;
    trailing.push_back(0u);
    writeFileBytes(path, trailing);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::PayloadCorrupt,
          "store rejects trailing bytes after payload");
    std::vector<std::uint8_t> bitFlip = validFile;
    bitFlip[ChunkFileHeader::kFixedHeaderBytes + 10] ^= 0x1u;
    writeFileBytes(path, bitFlip);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::PayloadChecksumMismatch,
          "store rejects payload CRC mismatch");
    std::vector<std::uint8_t> badMagic = validFile;
    badMagic[0] ^= 0xFFu;
    writeFileBytes(path, badMagic);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::HeaderInvalid,
          "store rejects corrupt header magic");
    std::vector<std::uint8_t> badHeaderCrc = validFile;
    badHeaderCrc[116] ^= 0x10u;
    writeFileBytes(path, badHeaderCrc);
    check(fixture.store->readChunk(key, options, outHeader, outPayload)
                  .error.code == ChunkErrorCode::HeaderChecksumMismatch,
          "store rejects header CRC mismatch");
    writeFileBytes(path, validFile);

    // Orphan temp files are ignored by readers.
    const std::string tempPath = path + ".tmp.99999.1";
    writeFileBytes(tempPath, std::vector<std::uint8_t>{1, 2, 3});
    ChunkSnapshot loaded;
    check(decodeStored(*fixture.store, key, options, loaded) &&
              loaded == snapshot,
          "valid final chunk reads despite orphan temp file");
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);

    // Independent chunks write independent files.
    const ChunkKey key2 = makeKey(manifest, 1, 1, 0, 0);
    ChunkSnapshot snapshot2 = makeSyntheticSnapshot(manifest, key2, 1, 23, 9);
    check(encodeAndPublish(*fixture.store, snapshot2, options),
          "second independent chunk publishes");
    check(std::filesystem::exists(fixture.store->chunkPath(key2)) &&
              fixture.store->chunkPath(key2) != path,
          "different chunks occupy independent files");

    // Store reopen/restart, missing/corrupt manifest handling.
    std::unique_ptr<ChunkStore> reopened;
    check(ChunkStore::open(fixture.root, reopened).success &&
              reopened->manifest().worldId() == manifest.worldId(),
          "store reopens from manifest in a new instance");
    check(decodeStored(*reopened, key, options, loaded) && loaded == snapshot,
          "reopened store loads published chunk without regeneration");
    const std::string manifestPath = fixture.store->manifestPath();
    const std::vector<std::uint8_t> manifestBytes = readFileBytes(manifestPath);
    writeFileBytes(manifestPath, std::vector<std::uint8_t>{1, 2, 3});
    std::unique_ptr<ChunkStore> broken;
    check(!ChunkStore::open(fixture.root, broken).success,
          "store open rejects truncated/corrupt manifest");
    std::error_code rmEc;
    std::filesystem::remove(manifestPath, rmEc);
    check(!ChunkStore::open(fixture.root, broken).success,
          "store open reports missing manifest");
    writeFileBytes(manifestPath, manifestBytes);
    check(ChunkStore::open(fixture.root, reopened).success,
          "store reopens after manifest restored");

    check(ChunkPagerConfig{}.saveJobReservationBytes() > 0u &&
              ChunkPagerConfig{}.loadJobReservationBytes() > 0u,
          "default pager config reservation computes");
}

void testAtomicFaultInjection() {
    PagerFixture fixture;
    check(setupFixture(fixture, "atomic-faults"), "atomic fault fixture setup");
    const ChunkKey key = makeKey(fixture.manifest, 1, 0, 0, 0);
    const ChunkCodecOptions options = smallCodecOptions();
    ChunkSnapshot rev1 = makeSyntheticSnapshot(fixture.manifest, key, 1, 80, 4);
    check(encodeAndPublish(*fixture.store, rev1, options),
          "initial durable chunk publishes");
    const std::string path = fixture.store->chunkPath(key);
    const std::vector<std::uint8_t> rev1File = readFileBytes(path);
    ChunkSnapshot current;
    check(decodeStored(*fixture.store, key, options, current) &&
              current.revision == 1,
          "initial durable file loads rev1");

    auto attemptRev2 = [&](const ChunkStoreFaults& faults,
                           ChunkErrorCode expected, const char* label) {
        fixture.faults = faults;
        ChunkEncodedPayload encoded;
        ChunkSnapshot rev2 = copyWithRevision(rev1, 2);
        check(ChunkCodec::encode(rev2, options, encoded).success,
              "rev2 encodes for fault test");
        const ChunkFileHeader header =
            ChunkFileHeader::fromSpec(headerSpecFor(rev2, encoded));
        const ChunkResult result = fixture.store->publishChunk(
            key, header, encoded.storedBytes, {}, true, true);
        check(!result.success && result.error.code == expected,
              std::string("fault injection returns typed error: ") + label);
        check(!hasTempFiles(fixture.root),
              std::string("failed publish cleans temp: ") + label);
        fixture.faults = ChunkStoreFaults{};
        return result;
    };

    ChunkStoreFaults faults;
    faults.failTempCreate = true;
    attemptRev2(faults, ChunkErrorCode::IoOpenFailed, "temp create");
    check(readFileBytes(path) == rev1File, "temp-create failure preserves old file");

    faults = ChunkStoreFaults{};
    faults.failWrite = true;
    faults.failWriteAfterBytes = 40;
    attemptRev2(faults, ChunkErrorCode::IoWriteFailed, "partial write");
    check(readFileBytes(path) == rev1File, "partial-write failure preserves old file");

    faults = ChunkStoreFaults{};
    faults.failWrite = true;
    faults.failWriteAfterBytes = -1;
    attemptRev2(faults, ChunkErrorCode::IoWriteFailed, "write failure");
    check(readFileBytes(path) == rev1File, "write failure preserves old file");

    faults = ChunkStoreFaults{};
    faults.failFileFsync = true;
    attemptRev2(faults, ChunkErrorCode::IoFsyncFailed, "file fsync");
    check(readFileBytes(path) == rev1File, "file-fsync failure preserves old file");

    faults = ChunkStoreFaults{};
    faults.failClose = true;
    attemptRev2(faults, ChunkErrorCode::IoCloseFailed, "close");
    check(readFileBytes(path) == rev1File, "close failure preserves old file");

    faults = ChunkStoreFaults{};
    faults.failRename = true;
    attemptRev2(faults, ChunkErrorCode::IoRenameFailed, "rename");
    check(readFileBytes(path) == rev1File, "rename failure preserves old file");

    // Revision guard rejects older/newer-guarded publication before rename.
    {
        fixture.faults = ChunkStoreFaults{};
        ChunkEncodedPayload encoded;
        const ChunkSnapshot rev3 = copyWithRevision(rev1, 3);
        check(ChunkCodec::encode(rev3, options, encoded).success,
              "rev3 encodes for guard test");
        const ChunkFileHeader header =
            ChunkFileHeader::fromSpec(headerSpecFor(rev3, encoded));
        const ChunkResult guarded = fixture.store->publishChunk(
            key, header, encoded.storedBytes,
            []() {
                return ChunkResult::fail(ChunkErrorCode::StaleRevision,
                                         "test stale guard");
            },
            true, true);
        check(!guarded.success &&
                  guarded.error.code == ChunkErrorCode::StaleRevision &&
                  readFileBytes(path) == rev1File && !hasTempFiles(fixture.root),
              "publication guard rejects before rename and cleans temp");
    }

    // Post-rename directory sync failure reports typed error while the new
    // final file is complete/valid (durability not reported; ledger unchanged).
    {
        faults = ChunkStoreFaults{};
        faults.failDirectoryFsync = true;
        attemptRev2(faults, ChunkErrorCode::IoDirectorySyncFailed,
                    "directory fsync");
        ChunkSnapshot afterDirFail;
        check(decodeStored(*fixture.store, key, options, afterDirFail) &&
                  afterDirFail.revision == 2,
              "directory-sync failure still leaves complete valid final file");
        check(!hasTempFiles(fixture.root),
              "directory-sync failure leaves no temp file");
        // Restore rev1 for subsequent guards.
        check(encodeAndPublish(*fixture.store, rev1, options),
              "rev1 restored after directory-sync test");
    }

    // Manifest atomic publication faults preserve old manifest and clean temp.
    {
        const ChunkStoreManifest manifest = fixture.manifest;
        const std::string manifestPath = fixture.root + "/manifest.vkchunk";
        const std::vector<std::uint8_t> oldManifest = readFileBytes(manifestPath);
        ChunkStoreFaults manifestFaults;
        manifestFaults.failManifestWrite = true;
        ChunkResult failed =
            ChunkStoreManifest::saveAtomic(manifestPath, manifest, &manifestFaults);
        check(!failed.success && readFileBytes(manifestPath) == oldManifest &&
                  !hasTempFiles(fixture.root),
              "manifest write failure preserves old manifest and cleans temp");
        manifestFaults = ChunkStoreFaults{};
        manifestFaults.failRename = true;
        failed = ChunkStoreManifest::saveAtomic(manifestPath, manifest, &manifestFaults);
        check(!failed.success && readFileBytes(manifestPath) == oldManifest &&
                  !hasTempFiles(fixture.root),
              "manifest rename failure preserves old manifest and cleans temp");
    }
}

void testPagerCoreConcurrencyAndCoalescing() {
    PagerFixture fixture;
    check(setupFixture(fixture, "pager-concurrency"), "pager concurrency fixture");
    const ChunkCodecOptions options = smallCodecOptions();
    ChunkPagerConfig config = pagerConfigFor(2, 2);
    config.maxOpenFiles = 4;
    auto pager = std::make_unique<ChunkPager>(fixture.store, config);
    check(pager->init().success, "pager init succeeds with valid config");
    check(pager->running(), "pager reports running after init");

    // Config validation failure.
    {
        ChunkPagerConfig bad = pagerConfigFor(0, 2);
        ChunkPager badPager(fixture.store, bad);
        check(!badPager.init().success, "pager rejects zero save workers");
        bad = pagerConfigFor(2, 2);
        bad.maxSaveScratchBytes = bad.saveJobReservationBytes() - 1u;
        ChunkPager badPager2(fixture.store, bad);
        check(!badPager2.init().success,
              "pager rejects transient budget below one job reservation");
        ChunkPagerConfig defaults;
        check(defaults.validate().ok(),
              "default pager config validates (2 save/2 load)");
        check(defaults.saveWorkers == 2u && defaults.loadWorkers == 2u &&
                  defaults.maxQueuedSaveRequests == 32u &&
                  defaults.maxQueuedLoadRequests == 32u,
              "default pager worker/queue bounds match target");
    }

    // Source registration validation + dirty revision API.
    const ChunkKey keyA = makeKey(fixture.manifest, 1, 0, 0, 0);
    const ChunkKey keyB = makeKey(fixture.manifest, 1, 1, 0, 0);
    ChunkSource sourceA = syntheticSource(fixture, keyA, 160, 3, options);
    ChunkSource sourceB = syntheticSource(fixture, keyB, 210, 7, options);
    check(pager->registerSource(sourceA).success, "register octree/snapshot source A");
    check(pager->registerSource(sourceB).success, "register source B");
    check(pager->registerSource(sourceA).error.code ==
              ChunkErrorCode::AlreadyRegistered,
          "duplicate source registration rejected");
    ChunkSource wrongBounds = ChunkSource::snapshot(
        keyA, sourceA.cubeMin() + glm::vec3(0.5f), sourceA.cubeLength(),
        std::make_shared<const ChunkSnapshot>(
            makeSyntheticSnapshot(fixture.manifest, keyA, 1, 10, 1)));
    check(pager->registerSource(wrongBounds).error.code ==
              ChunkErrorCode::BoundsMismatch,
          "source bounds not matching manifest key rejected");
    ChunkKey wrongLayer = keyA;
    wrongLayer.layerId = 99;
    ChunkSource badLayer = syntheticSource(fixture, wrongLayer, 10, 1, options);
    check(pager->registerSource(badLayer).error.code ==
              ChunkErrorCode::LayerMismatch,
          "source with wrong layer rejected");

    std::uint64_t rev = 0;
    check(pager->markDirty(keyA, &rev).success && rev == 2u,
          "markDirty increments revision");
    ChunkLedgerState ledger;
    check(pager->queryLedger(keyA, ledger).success &&
              ledger.currentRevision == 2u && ledger.dirty &&
              ledger.persistedRevision == 0u &&
              ledger.saveState == ChunkSaveState::Dirty,
          "ledger records dirty state/current/persisted revisions");
    check(pager->currentRevision(keyA) == 2u &&
              pager->persistedRevision(keyA) == 0u,
          "revision queries reflect ledger");
    ChunkKey unknownKey = makeKey(fixture.manifest, 1, 7, 7, 7);
    check(pager->requestSave(unknownKey).error.code ==
              ChunkErrorCode::UnknownSource &&
              pager->requestLoad(makeKey(fixture.manifest, 77, 0, 0, 0))
                      .error.code == ChunkErrorCode::LayerMismatch,
          "request validation rejects unknown source/invalid key");

    // Multiple independent chunks saved concurrently, then loaded concurrently.
    constexpr int kChunkCount = 10;
    std::vector<ChunkKey> keys;
    std::vector<ChunkSnapshot> expected;
    for (int i = 0; i < kChunkCount; ++i) {
        const ChunkKey key = makeKey(fixture.manifest, 1, i, 0, 0);
        const std::uint32_t nodes =
            static_cast<std::uint32_t>(120 + i * 23);
        ChunkSnapshot snap =
            makeSyntheticSnapshot(fixture.manifest, key, 1, nodes, i + 11);
        check(snap.validate().ok(), "concurrent fixture snapshot validates");
        keys.push_back(key);
        expected.push_back(snap);
        if (key == keyA || key == keyB) continue;
        check(pager->registerSource(
                         ChunkSource::snapshot(
                             key, snap.cubeMin, snap.cubeLength,
                             std::make_shared<const ChunkSnapshot>(snap)))
                  .success,
              "register concurrent source");
    }
    // keyA/keyB already registered with 160/210 nodes; include them as-is.
    std::vector<std::uint64_t> saveTickets;
    for (const ChunkKey& key : keys) {
        std::uint64_t ticket = 0;
        check(pager->requestSave(key, ChunkPriority::Normal, &ticket).success,
              "concurrent save request accepted");
        saveTickets.push_back(ticket);
    }
    std::vector<ChunkSaveCompletion> saveCompletions;
    check(waitForSaves(*pager, kChunkCount, saveCompletions),
          "all concurrent saves complete");
    int saveSuccess = 0;
    for (const ChunkSaveCompletion& completion : saveCompletions) {
        if (completion.success) ++saveSuccess;
    }
    check(saveSuccess == kChunkCount,
          "all concurrent chunk saves published successfully");
    check(!hasTempFiles(fixture.root), "concurrent saves clean temp files");
    ChunkPagerDiagnostics diag = pager->diagnostics();
    check(diag.peakActiveSaveJobs <= 2u && diag.peakActiveSaveJobs >= 1u,
          "save worker concurrency bounded by saveWorkers");
    check(diag.peakOpenFiles <= config.maxOpenFiles,
          "open file permit bound respected");
    check(diag.peakSaveReservedBytes <= config.maxSaveScratchBytes,
          "save transient reservation peak within budget");
    check(diag.snapshotCaptures >= kChunkCount,
          "snapshot capture diagnostics count saved chunks");
    std::set<std::string> paths;
    for (const ChunkKey& key : keys) {
        paths.insert(fixture.store->chunkPath(key));
        const std::uint64_t expectedRevision = (key == keyA) ? 2u : 1u;
        ChunkLedgerState state;
        check(pager->queryLedger(key, state).success &&
                  state.persistedRevision == expectedRevision &&
                  state.currentRevision == expectedRevision && !state.dirty &&
                  state.saveState == ChunkSaveState::Clean &&
                  state.hasPersistedFile && state.fileBytes > 0u,
              "save completion updates ledger clean/persisted metadata");
    }
    check(paths.size() == static_cast<std::size_t>(kChunkCount),
          "concurrent chunks wrote independent distinct files");

    // Concurrent loads.
    std::vector<std::uint64_t> loadTickets;
    for (const ChunkKey& key : keys) {
        std::uint64_t ticket = 0;
        check(pager->requestLoad(key, ChunkPriority::Normal, &ticket).success,
              "concurrent load request accepted");
        loadTickets.push_back(ticket);
    }
    std::vector<ChunkLoadCompletion> loadCompletions;
    check(waitForLoads(*pager, kChunkCount, loadCompletions),
          "all concurrent loads complete");
    int loadSuccess = 0;
    for (const ChunkLoadCompletion& completion : loadCompletions) {
        if (!completion.success) continue;
        ++loadSuccess;
        const auto it = std::find(keys.begin(), keys.end(), completion.key);
        check(it != keys.end(), "load completion key was requested");
        if (it != keys.end()) {
            ChunkSnapshot expectedSnap =
                *std::find_if(expected.begin(), expected.end(),
                              [&](const ChunkSnapshot& snap) {
                                  return snap.key == completion.key;
                              });
            expectedSnap.revision = 1;
            if (completion.key != keyA && completion.key != keyB)
                check(completion.snapshot == expectedSnap,
                      "concurrent load returns exact detached snapshot");
        }
    }
    check(loadSuccess == kChunkCount, "all concurrent chunk loads succeeded");
    diag = pager->diagnostics();
    check(diag.peakActiveLoadJobs <= 2u && diag.peakActiveLoadJobs >= 1u,
          "load worker concurrency bounded by loadWorkers");
    check(diag.peakLoadReservedBytes <= config.maxLoadScratchBytes &&
              diag.peakDecodedStagingBytes <= config.maxLoadScratchBytes,
          "load transient/staging peaks within budget");
    check(diag.totalBytesWritten > 0u && diag.totalBytesRead > 0u,
          "byte throughput counters recorded");
    for (const ChunkKey& key : keys) {
        const std::uint64_t expectedRevision = (key == keyA) ? 2u : 1u;
        ChunkLedgerState state;
        check(pager->queryLedger(key, state).success &&
                  state.loadState == ChunkLoadState::Completed &&
                  state.lastLoadedRevision == expectedRevision,
              "load completion updates ledger");
    }

    // Coalescing duplicate saves: second save while first active coalesces to
    // the same job/ticket set.
    {
        const ChunkKey key = makeKey(fixture.manifest, 1, 20, 0, 0);
        ChunkSnapshot snap = makeSyntheticSnapshot(fixture.manifest, key, 1, 20000, 31);
        check(pager->registerSource(ChunkSource::snapshot(
                           key, snap.cubeMin, snap.cubeLength,
                           std::make_shared<const ChunkSnapshot>(snap)))
                  .success,
              "register coalesce save source");
        std::uint64_t t1 = 0, t2 = 0;
        check(pager->requestSave(key, ChunkPriority::Normal, &t1).success,
              "first duplicate save accepted");
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return pager->queryLedger(key, state).success &&
                         state.saveState == ChunkSaveState::Saving;
              }),
              "coalesce save becomes active");
        check(pager->requestSave(key, ChunkPriority::High, &t2).success,
              "second duplicate save accepted/coalesced");
        std::vector<ChunkSaveCompletion> completions;
        check(waitForSaves(*pager, 1, completions) &&
                  completions.front().success &&
                  completions.front().requestIds.size() == 2u,
              "duplicate save coalesces into one completion with both tickets");
        check(std::find(completions.front().requestIds.begin(),
                        completions.front().requestIds.end(), t1) !=
                  completions.front().requestIds.end() &&
                  std::find(completions.front().requestIds.begin(),
                            completions.front().requestIds.end(), t2) !=
                  completions.front().requestIds.end(),
              "coalesced save completion lists both request ids");
        check(pager->diagnostics().savesCoalesced >= 1u,
              "save coalescing diagnostic counted");
        completions.clear();
        check(!waitForSaves(*pager, 1, completions, 100), "only one save completion");
    }

    // Coalescing duplicate loads by keeping load worker 0 busy with a queued
    // blocker: request keyB twice while keyA load is active.
    {
        ChunkPagerConfig mergeConfig = pagerConfigFor(2, 1);
        mergeConfig.maxLoadScratchBytes = mergeConfig.loadJobReservationBytes() * 4ull;
        auto mergePager = std::make_unique<ChunkPager>(fixture.store, mergeConfig);
        check(mergePager->init().success, "merge load pager init");
        const ChunkKey blockKey = makeKey(fixture.manifest, 1, 21, 0, 0);
        const ChunkKey mergeKey = makeKey(fixture.manifest, 1, 22, 0, 0);
        check(publishSnapshotDirect(fixture, blockKey, 50000, 41, 1, options) &&
                  publishSnapshotDirect(fixture, mergeKey, 300, 42, 1, options),
              "coalesce load fixtures saved");
        std::uint64_t blocker = 0;
        check(mergePager->requestLoad(blockKey, ChunkPriority::Normal, &blocker)
                  .success,
              "blocking load accepted");
        // Wait until the blocking load is active; then queue two requests for
        // mergeKey which must coalesce in the bounded queue.
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return mergePager->queryLedger(blockKey, state).success &&
                         state.loadState == ChunkLoadState::Loading;
              }),
              "blocking load starts");
        std::uint64_t a = 0, b = 0;
        check(mergePager->requestLoad(mergeKey, ChunkPriority::Normal, &a).success &&
                  mergePager->requestLoad(mergeKey, ChunkPriority::High, &b).success,
              "duplicate queued loads accepted/coalesced");
        std::vector<ChunkLoadCompletion> completions;
        check(waitForLoads(*mergePager, 2, completions),
              "coalesced loads complete");
        const ChunkLoadCompletion* mergeCompletion = nullptr;
        for (const auto& completion : completions)
            if (completion.key == mergeKey) mergeCompletion = &completion;
        check(mergeCompletion != nullptr && mergeCompletion->success &&
                  mergeCompletion->requestIds.size() == 2u &&
                  std::find(mergeCompletion->requestIds.begin(),
                            mergeCompletion->requestIds.end(), a) !=
                      mergeCompletion->requestIds.end() &&
                  std::find(mergeCompletion->requestIds.begin(),
                            mergeCompletion->requestIds.end(), b) !=
                      mergeCompletion->requestIds.end(),
              "duplicate load returns same completion with both request ids");
        check(mergePager->diagnostics().loadsCoalesced >= 1u,
              "load coalescing diagnostic counted");
    }

    // Restart/reopen store and load existing chunk in a new pager instance.
    {
        std::unique_ptr<ChunkStore> reopenedUnique;
        check(ChunkStore::open(fixture.root, reopenedUnique).success,
              "reopen store for pager restart");
        auto reopened = std::shared_ptr<ChunkStore>(std::move(reopenedUnique));
        ChunkPagerConfig restartConfig = pagerConfigFor(1, 1);
        auto restartPager = std::make_unique<ChunkPager>(reopened, restartConfig);
        check(restartPager->init().success &&
                  restartPager->requestLoad(keyA).success,
              "new pager instance requests persisted chunk");
        std::vector<ChunkLoadCompletion> completions;
        check(waitForLoads(*restartPager, 1, completions) &&
                  completions.front().success &&
                  completions.front().key == keyA &&
                  completions.front().snapshot.validate().ok(),
              "restart pager loads previously saved chunk from disk");
        restartPager->stop();
        check(!restartPager->running(), "restart pager stops cleanly");
    }

    pager->stop();
    check(!pager->running(), "pager reports stopped");
    check(pager->requestSave(keyA).error.code == ChunkErrorCode::PagerStopped,
          "requests after stop rejected with PagerStopped");
    ChunkPagerDiagnostics stoppedDiag = pager->diagnostics();
    check(stoppedDiag.saveReservedBytes == 0u &&
              stoppedDiag.loadReservedBytes == 0u &&
              stoppedDiag.saveSnapshotBytes == 0u &&
              stoppedDiag.decodedStagingBytes == 0u,
          "stop releases all transient reservations/staging");
    check(!hasTempFiles(fixture.root), "pager shutdown leaves no temp files");
}

void testPagerWorkerCountDeterminismAndPriority() {
    // Worker count determinism: same snapshots saved with 1 vs 4 save workers.
    std::vector<std::uint8_t> filesOne;
    std::vector<std::uint8_t> filesFour;
    auto runSaveWithWorkers = [&](std::uint32_t workers,
                                  std::vector<std::uint8_t>& fileBytes) {
        PagerFixture fixture;
        const std::string name =
            std::string("determinism-") + std::to_string(workers);
        check(setupFixture(fixture, name), "determinism fixture setup");
        ChunkPagerConfig config = pagerConfigFor(workers, 1);
        config.maxOpenFiles = 8;
        ChunkPager pager(fixture.store, config);
        check(pager.init().success, "determinism pager init");
        std::vector<ChunkKey> keys;
        for (int i = 0; i < 6; ++i) {
            const ChunkKey key = makeKey(fixture.manifest, 1, i, 0, 0);
            ChunkSnapshot snap =
                makeSyntheticSnapshot(fixture.manifest, key, 4,
                                      90 + static_cast<std::uint32_t>(i * 17), i);
            keys.push_back(key);
            check(pager.registerSource(
                             ChunkSource::snapshot(
                                 key, snap.cubeMin, snap.cubeLength,
                                 std::make_shared<const ChunkSnapshot>(snap)))
                      .success,
                  "determinism register source");
            check(pager.requestSave(key).success, "determinism request save");
        }
        std::vector<ChunkSaveCompletion> completions;
        check(waitForSaves(pager, 6, completions), "determinism saves complete");
        for (const ChunkKey& key : keys) {
            const auto bytes = readFileBytes(fixture.store->chunkPath(key));
            fileBytes.insert(fileBytes.end(), bytes.begin(), bytes.end());
        }
        pager.stop();
    };
    runSaveWithWorkers(1, filesOne);
    runSaveWithWorkers(4, filesFour);
    check(!filesOne.empty() && filesOne == filesFour,
          "save output is byte-identical across worker counts 1 and 4");

    // Priority scheduling: a big blocker active job lets us queue low/high/
    // normal requests; worker must pick Critical before Normal before Background.
    {
        PagerFixture fixture;
        check(setupFixture(fixture, "priority"), "priority fixture setup");
        ChunkCodecOptions bigOptions = smallCodecOptions();
        bigOptions.maxSnapshotBytes = 16ull << 20;
        bigOptions.maxUncompressedBytes = 16ull << 20;
        bigOptions.maxStoredBytes = 16ull << 20;
        bigOptions.maxNodeCount = 200000;
        ChunkPagerConfig config = pagerConfigFor(1, 1);
        config.codec = bigOptions;
        config.maxSaveScratchBytes = config.saveJobReservationBytes() * 2ull;
        ChunkPager pager(fixture.store, config);
        check(pager.init().success, "priority pager init");
        const ChunkKey blockerKey = makeKey(fixture.manifest, 1, 30, 0, 0);
        const ChunkKey lowKey = makeKey(fixture.manifest, 1, 31, 0, 0);
        const ChunkKey highKey = makeKey(fixture.manifest, 1, 32, 0, 0);
        const ChunkKey normalKey = makeKey(fixture.manifest, 1, 33, 0, 0);
        for (const auto& entry :
             std::vector<std::pair<ChunkKey, std::uint32_t>>{
                 {blockerKey, 60000u}, {lowKey, 200u}, {highKey, 200u},
                 {normalKey, 200u}}) {
            ChunkSnapshot snap = makeSyntheticSnapshot(
                fixture.manifest, entry.first, 1, entry.second, 7);
            check(pager.registerSource(ChunkSource::snapshot(
                              entry.first, snap.cubeMin, snap.cubeLength,
                              std::make_shared<const ChunkSnapshot>(snap)))
                      .success,
                  "priority register source");
        }
        check(pager.requestSave(blockerKey, ChunkPriority::Normal).success,
              "priority blocker save accepted");
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return pager.queryLedger(blockerKey, state).success &&
                         state.saveState == ChunkSaveState::Saving;
              }),
              "priority blocker starts");
        check(pager.requestSave(lowKey, ChunkPriority::Background).success &&
                  pager.requestSave(highKey, ChunkPriority::Critical).success &&
                  pager.requestSave(normalKey, ChunkPriority::Normal).success,
              "priority queued requests accepted");
        std::vector<ChunkSaveCompletion> completions;
        check(waitForSaves(pager, 4, completions, 15000),
              "priority saves complete");
        std::vector<ChunkKey> order;
        for (const auto& completion : completions)
            order.push_back(completion.key);
        check(order.size() == 4u && order[0] == blockerKey &&
                  order[1] == highKey && order[2] == normalKey &&
                  order[3] == lowKey,
              "bounded queue serves Critical > Normal > Background after active");
        pager.stop();
    }
}

void testPagerRevisionsStaleCoalescingEdits() {
    PagerFixture fixture;
    check(setupFixture(fixture, "revisions"), "revisions fixture setup");
    ChunkCodecOptions bigOptions = smallCodecOptions();
    bigOptions.maxSnapshotBytes = 16ull << 20;
    bigOptions.maxUncompressedBytes = 16ull << 20;
    bigOptions.maxStoredBytes = 16ull << 20;
    bigOptions.maxNodeCount = 200000;
    ChunkPagerConfig config = pagerConfigFor(1, 1);
    config.codec = bigOptions;
    config.maxSaveScratchBytes = config.saveJobReservationBytes() * 2ull;
    config.maxLoadScratchBytes = config.loadJobReservationBytes() * 2ull;
    ChunkPager pager(fixture.store, config);
    check(pager.init().success, "revision pager init");
    const ChunkKey key = makeKey(fixture.manifest, 1, 0, 0, 0);
    ChunkSnapshot snap =
        makeSyntheticSnapshot(fixture.manifest, key, 1, 50000, 17);
    check(pager.registerSource(ChunkSource::snapshot(
                      key, snap.cubeMin, snap.cubeLength,
                      std::make_shared<const ChunkSnapshot>(snap)))
              .success,
          "revision source registered");
    std::uint64_t ticket = 0;
    check(pager.requestSave(key, ChunkPriority::Normal, &ticket).success,
          "rev1 save accepted");
    check(waitUntil([&]() {
              ChunkLedgerState state;
              return pager.queryLedger(key, state).success &&
                     state.saveState == ChunkSaveState::Saving &&
                     state.inFlightSaveRevision == 1u;
          }),
          "rev1 save becomes active");
    // Concurrent edit while rev1 save is active: bump revision and request the
    // trailing save. Both must be preserved and execute in order.
    check(pager.markDirty(key).success, "concurrent edit bumps revision to 2");
    std::uint64_t trailingTicket = 0;
    check(pager.requestSave(key, ChunkPriority::High, &trailingTicket).success,
          "newer revision save request preserved while older active");
    std::vector<ChunkSaveCompletion> completions;
    check(waitForSaves(pager, 2, completions, 15000),
          "both rev1 and rev2 saves complete");
    check(completions[0].revision == 1u &&
              completions[0].persistedRevision == 1u,
          "older rev1 completion publishes rev1 durable file");
    check(completions[1].revision == 2u &&
              completions[1].persistedRevision == 2u &&
              completions[1].success,
          "trailing rev2 save executes after rev1 and persists latest");
    check(pager.persistedRevision(key) == 2u &&
              pager.currentRevision(key) == 2u,
          "ledger persisted/current revision converge at 2");
    ChunkLedgerState state;
    check(pager.queryLedger(key, state).success &&
              state.dirty == false &&
              state.saveState == ChunkSaveState::Clean &&
              state.inFlightSaveRevision == 0u,
          "ledger clean after latest durable publish");
    ChunkSnapshot loaded;
    ChunkFileHeader header;
    check(decodeStored(*fixture.store, key, bigOptions, loaded, &header) &&
              header.spec().chunkRevision == 2u && loaded.revision == 2u,
          "durable file contains newest revision 2");
    check(completions[0].stale && !completions[1].stale,
          "older completion marked stale while newer current dirty");

    // Stale load rejection: local revision 3 > durable file rev2.
    check(pager.markDirty(key).success, "edit to revision 3");
    {
        std::uint64_t loadTicket = 0;
        check(pager.requestLoad(key, ChunkPriority::Normal, &loadTicket).success,
              "stale load request accepted");
        std::vector<ChunkLoadCompletion> loadCompletions;
        check(waitForLoads(pager, 1, loadCompletions, 15000) &&
                  loadCompletions.front().stale &&
                  !loadCompletions.front().success &&
                  loadCompletions.front().error.code == ChunkErrorCode::LoadStale &&
                  loadCompletions.front().snapshot.nodes.empty(),
              "load older than local dirty revision rejected as stale");
        check(pager.persistedRevision(key) == 2u,
              "stale load leaves persisted revision unchanged");
        ChunkFileHeader stillHeader;
        ChunkSnapshot stillLoaded;
        check(decodeStored(*fixture.store, key, bigOptions, stillLoaded,
                           &stillHeader) &&
                  stillHeader.spec().chunkRevision == 2u,
              "stale load leaves durable file intact");
    }
    {
        std::uint64_t saveTicket = 0;
        check(pager.requestSave(key, ChunkPriority::Normal, &saveTicket).success,
              "rev3 save request");
        std::vector<ChunkSaveCompletion> saveCompletions;
        check(waitForSaves(pager, 1, saveCompletions, 15000) &&
                  saveCompletions.front().revision == 3u &&
                  saveCompletions.front().success,
              "rev3 save publishes");
        std::uint64_t loadTicket = 0;
        check(pager.requestLoad(key, ChunkPriority::Normal, &loadTicket).success,
              "fresh load request");
        std::vector<ChunkLoadCompletion> loadCompletions;
        check(waitForLoads(pager, 1, loadCompletions, 15000) &&
                  loadCompletions.front().success &&
                  !loadCompletions.front().stale &&
                  loadCompletions.front().snapshot.revision == 3u,
              "load matching current revision succeeds with exact snapshot");
    }

    // Concurrent edit without requesting another save: older completion must
    // not clear dirty/newer revision.
    {
        const ChunkKey key2 = makeKey(fixture.manifest, 1, 1, 0, 0);
        ChunkSnapshot snap2 =
            makeSyntheticSnapshot(fixture.manifest, key2, 1, 45000, 23);
        check(pager.registerSource(ChunkSource::snapshot(
                          key2, snap2.cubeMin, snap2.cubeLength,
                          std::make_shared<const ChunkSnapshot>(snap2)))
                  .success,
              "concurrent edit source registered");
        check(pager.requestSave(key2).success, "key2 rev1 save accepted");
        check(waitUntil([&]() {
                  ChunkLedgerState ledger;
                  return pager.queryLedger(key2, ledger).success &&
                         ledger.saveState == ChunkSaveState::Saving &&
                         ledger.inFlightSaveRevision == 1u;
              }),
              "key2 rev1 save active");
        check(pager.markDirty(key2).success, "key2 edit to revision 2");
        std::vector<ChunkSaveCompletion> saveCompletions;
        check(waitForSaves(pager, 1, saveCompletions, 15000),
              "key2 rev1 completion arrives");
        check(saveCompletions.front().success &&
                  saveCompletions.front().revision == 1u &&
                  saveCompletions.front().stale &&
                  saveCompletions.front().persistedRevision == 1u,
              "older save completion reported stale success at rev1");
        ChunkLedgerState key2State;
        check(pager.queryLedger(key2, key2State).success &&
                  key2State.currentRevision == 2u &&
                  key2State.persistedRevision == 1u &&
                  key2State.dirty &&
                  key2State.saveState == ChunkSaveState::Dirty,
              "older completion never marks newer current revision persisted/clean");
        check(pager.requestSave(key2).success, "key2 rev2 save request");
        saveCompletions.clear();
        check(waitForSaves(pager, 1, saveCompletions, 15000) &&
                  saveCompletions.front().revision == 2u &&
                  saveCompletions.front().success &&
                  pager.persistedRevision(key2) == 2u,
              "key2 rev2 saves after concurrent edit");
    }
    pager.stop();
}

void testPagerCancelBackpressureAndShutdown() {
    PagerFixture fixture;
    check(setupFixture(fixture, "backpressure"), "backpressure fixture setup");
    ChunkCodecOptions options = smallCodecOptions();
    options.maxSnapshotBytes = 16ull << 20;
    options.maxUncompressedBytes = 16ull << 20;
    options.maxStoredBytes = 16ull << 20;
    options.maxNodeCount = 200000;

    // Queue-full backpressure and queued cancellation.
    {
        ChunkPagerConfig config = pagerConfigFor(1, 1);
        config.codec = options;
        config.maxQueuedSaveRequests = 2;
        config.maxQueuedLoadRequests = 2;
        config.maxSaveScratchBytes = config.saveJobReservationBytes() * 2ull;
        config.maxLoadScratchBytes = config.loadJobReservationBytes() * 2ull;
        ChunkPager pager(fixture.store, config);
        check(pager.init().success, "queue-full pager init");
        const ChunkKey keyA = makeKey(fixture.manifest, 1, 10, 0, 0);
        const ChunkKey keyB = makeKey(fixture.manifest, 1, 11, 0, 0);
        const ChunkKey keyC = makeKey(fixture.manifest, 1, 12, 0, 0);
        const ChunkKey keyD = makeKey(fixture.manifest, 1, 13, 0, 0);
        for (const auto& entry :
             std::vector<std::pair<ChunkKey, std::uint32_t>>{
                 {keyA, 50000u}, {keyB, 200u}, {keyC, 200u}, {keyD, 200u}}) {
            ChunkSnapshot snap = makeSyntheticSnapshot(
                fixture.manifest, entry.first, 1, entry.second, 3);
            check(pager.registerSource(ChunkSource::snapshot(
                              entry.first, snap.cubeMin, snap.cubeLength,
                              std::make_shared<const ChunkSnapshot>(snap)))
                      .success,
                  "queue-full register source");
        }
        check(pager.requestSave(keyA).success, "queue-full blocker save accepted");
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return pager.queryLedger(keyA, state).success &&
                         state.saveState == ChunkSaveState::Saving;
              }),
              "queue-full blocker active");
        std::uint64_t saveBTicket = 0, saveCTicket = 0;
        check(pager.requestSave(keyB, ChunkPriority::Normal, &saveBTicket).success &&
                  pager.requestSave(keyC, ChunkPriority::Normal, &saveCTicket).success,
              "two queued saves fill bounded queue");
        check(pager.requestSave(keyD).error.code == ChunkErrorCode::QueueFull,
              "request beyond bounded save queue rejected with QueueFull");
        check(pager.diagnostics().savesQueueFullRejections == 1u,
              "queue-full rejection counted");
        check(pager.cancelRequest(saveBTicket).success,
              "queued save cancellation succeeds");
        check(pager.cancelRequest(saveBTicket).error.code ==
                  ChunkErrorCode::InvalidArgument,
              "cancelling removed save ticket rejected");

        // Load queue full/cancel: save load fixtures first via direct store.
        const ChunkKey loadA = makeKey(fixture.manifest, 1, 14, 0, 0);
        const ChunkKey loadB = makeKey(fixture.manifest, 1, 15, 0, 0);
        const ChunkKey loadC = makeKey(fixture.manifest, 1, 16, 0, 0);
        check(publishSnapshotDirect(fixture, loadA, 50000, 3, 1, options) &&
                  publishSnapshotDirect(fixture, loadB, 200, 4, 1, options) &&
                  publishSnapshotDirect(fixture, loadC, 200, 5, 1, options),
              "load queue fixtures published");
        std::uint64_t loadBlockerTicket = 0;
        check(pager.requestLoad(loadA, ChunkPriority::Normal, &loadBlockerTicket)
                  .success,
              "load blocker accepted");
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return pager.queryLedger(loadA, state).success &&
                         state.loadState == ChunkLoadState::Loading;
              }),
              "load blocker active");
        std::uint64_t loadBTicket = 0, loadCTicket = 0;
        check(pager.requestLoad(loadB, ChunkPriority::Normal, &loadBTicket).success &&
                  pager.requestLoad(loadC, ChunkPriority::Normal, &loadCTicket).success,
              "two queued loads fill queue");
        check(pager.requestLoad(makeKey(fixture.manifest, 1, 17, 0, 0))
                      .error.code ==
                  ChunkErrorCode::QueueFull,
              "request beyond bounded load queue rejected with QueueFull");
        check(pager.cancelRequest(loadBTicket).success,
              "queued load cancellation succeeds");
        check(pager.cancelRequest(loadBTicket).error.code ==
                  ChunkErrorCode::InvalidArgument,
              "cancelling completed/removed ticket rejected");
        std::vector<ChunkSaveCompletion> saveCompletions;
        std::vector<ChunkLoadCompletion> loadCompletions;
        // Wait for all active/queued jobs except canceled keyB save/load.
        const auto start = std::chrono::steady_clock::now();
        while ((saveCompletions.size() < 2u || loadCompletions.size() < 2u) &&
               std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
                       .count() < 15000) {
            auto s = pager.pollSaveCompletions();
            for (auto& item : s) saveCompletions.push_back(std::move(item));
            auto l = pager.pollLoadCompletions();
            for (auto& item : l) loadCompletions.push_back(std::move(item));
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        check(saveCompletions.size() == 2u && loadCompletions.size() == 2u,
              "all non-canceled queue jobs complete without extra canceled notice");
        bool canceledSaveNoticeSeen = false;
        bool canceledLoadNoticeSeen = false;
        for (const auto& completion : saveCompletions)
            for (std::uint64_t id : completion.requestIds)
                if (id == saveBTicket) canceledSaveNoticeSeen = true;
        for (const auto& completion : loadCompletions) {
            for (std::uint64_t id : completion.requestIds)
                if (id == loadBTicket) canceledLoadNoticeSeen = true;
        }
        check(!canceledSaveNoticeSeen && !canceledLoadNoticeSeen,
              "canceled queued tickets receive no completion");
        check(pager.diagnostics().loadsCancelled >= 1u &&
                  pager.diagnostics().savesCancelled >= 1u,
              "queued save/load cancellation counted");
        ChunkLedgerState canceledLoadState;
        check(pager.queryLedger(loadB, canceledLoadState).success &&
                  canceledLoadState.loadState == ChunkLoadState::Idle,
              "canceled queued load returns ledger state to Idle");
        pager.stop();
        ChunkPagerDiagnostics diag = pager.diagnostics();
        check(diag.saveReservedBytes == 0u && diag.loadReservedBytes == 0u,
              "queue pager stop releases reservations");
    }

    // Byte budget backpressure + completion-handoff budget enforcement.
    {
        ChunkPagerConfig config = pagerConfigFor(2, 2);
        config.codec = options;
        config.maxQueuedSaveRequests = 8;
        config.maxQueuedLoadRequests = 8;
        config.maxSaveScratchBytes = config.saveJobReservationBytes(); // one job
        config.maxLoadScratchBytes = config.loadJobReservationBytes(); // one job
        config.maxCompletedLoadNotices = 8;
        ChunkPager pager(fixture.store, config);
        check(pager.init().success, "byte-budget pager init");
        const ChunkKey key1 = makeKey(fixture.manifest, 1, 20, 0, 0);
        const ChunkKey key2 = makeKey(fixture.manifest, 1, 21, 0, 0);
        const ChunkKey key3 = makeKey(fixture.manifest, 1, 22, 0, 0);
        for (const auto& entry : std::vector<std::pair<ChunkKey, std::uint32_t>>{
                 {key1, 1500u}, {key2, 1800u}, {key3, 2100u}}) {
            ChunkSnapshot snap = makeSyntheticSnapshot(
                fixture.manifest, entry.first, 1, entry.second, 11);
            check(pager.registerSource(ChunkSource::snapshot(
                              entry.first, snap.cubeMin, snap.cubeLength,
                              std::make_shared<const ChunkSnapshot>(snap)))
                      .success,
                  "budget register source");
            check(pager.requestSave(entry.first).success,
                  "budget save requested");
        }
        std::vector<ChunkSaveCompletion> saveCompletions;
        check(waitForSaves(pager, 3, saveCompletions, 15000),
              "all budgeted saves complete");
        ChunkPagerDiagnostics diag = pager.diagnostics();
        check(diag.peakActiveSaveJobs == 1u &&
                  diag.peakSaveReservedBytes <= config.maxSaveScratchBytes &&
                  diag.savesBudgetDeferred > 0u,
              "save byte budget limits active jobs and defers queued work");
        // Handoff: one job budget; leave first completion unpolled, second load
        // cannot start until first completion staging is consumed.
        check(pager.requestLoad(key1).success &&
                  pager.requestLoad(key2).success,
              "budget load requests accepted");
        check(waitUntil([&]() {
                  ChunkPagerDiagnostics current = pager.diagnostics();
                  return current.pendingLoadNotices == 1u &&
                         current.activeLoadJobs == 0u &&
                         current.queuedLoadJobs == 1u;
              }, 15000),
              "first load parks completed staging; second waits for budget");
        ChunkPagerDiagnostics parked = pager.diagnostics();
        check(parked.loadReservedBytes == config.loadJobReservationBytes() &&
                  parked.decodedStagingBytes > 0u &&
                  parked.peakActiveLoadJobs == 1u,
              "completion handoff staging stays charged to bounded load budget");
        auto firstLoads = pager.pollLoadCompletions(1);
        check(firstLoads.size() == 1u && firstLoads.front().success,
              "polling completion releases handoff budget");
        std::vector<ChunkLoadCompletion> rest;
        check(waitForLoads(pager, 1, rest, 15000) && rest.front().success,
              "second load proceeds after budget release");
        parked = pager.diagnostics();
        check(parked.peakActiveLoadJobs == 1u &&
                  parked.peakLoadReservedBytes <= config.maxLoadScratchBytes &&
                  parked.peakDecodedStagingBytes <= config.maxLoadScratchBytes &&
                  parked.loadsBudgetDeferred > 0u,
              "load byte budget bounds staging/active jobs");
        pager.stop();
    }

    // Active cancellation + shutdown draining active/queued jobs.
    {
        ChunkPagerConfig config = pagerConfigFor(1, 1);
        config.codec = options;
        config.maxSaveScratchBytes = config.saveJobReservationBytes() * 2ull;
        config.maxLoadScratchBytes = config.loadJobReservationBytes() * 2ull;
        ChunkPager pager(fixture.store, config);
        check(pager.init().success, "cancel/shutdown pager init");
        const ChunkKey activeKey = makeKey(fixture.manifest, 1, 30, 0, 0);
        ChunkSnapshot snap =
            makeSyntheticSnapshot(fixture.manifest, activeKey, 1, 60000, 13);
        check(pager.registerSource(ChunkSource::snapshot(
                          activeKey, snap.cubeMin, snap.cubeLength,
                          std::make_shared<const ChunkSnapshot>(snap)))
                  .success,
              "cancel source registered");
        std::uint64_t ticket = 0;
        check(pager.requestSave(activeKey, ChunkPriority::Normal, &ticket)
                  .success,
              "active cancel save requested");
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return pager.queryLedger(activeKey, state).success &&
                         state.saveState == ChunkSaveState::Saving;
              }),
              "active cancel save starts");
        check(pager.cancelRequest(ticket).success,
              "active save cancellation ticket accepted");
        check(waitUntil([&]() {
                  ChunkPagerDiagnostics d = pager.diagnostics();
                  return d.activeSaveJobs == 0u &&
                         d.saveReservedBytes == 0u;
              }, 15000),
              "active save cancellation drains without leak");
        // The canceled save must not publish a partial/final file; it may have
        // been canceled before publish (expected) or already durable complete
        // file (complete valid); never partial.
        if (std::filesystem::exists(fixture.store->chunkPath(activeKey))) {
            ChunkSnapshot complete;
            check(decodeStored(*fixture.store, activeKey, options, complete),
                  "any published file after cancel is complete/valid");
        }
        check(!hasTempFiles(fixture.root), "active cancel cleans temp files");
        check(pager.diagnostics().savesCancelled >= 1u,
              "active save cancellation counted");

        // Active load cancellation: cancel the ticket while loading a large
        // chunk; the worker aborts at a phase boundary with no snapshot notice
        // and releases its staging reservation.
        const ChunkKey cancelLoadKey = makeKey(fixture.manifest, 1, 35, 0, 0);
        check(publishSnapshotDirect(fixture, cancelLoadKey, 90000, 29, 1, options),
              "active cancel load fixture published");
        std::uint64_t loadCancelTicket = 0;
        check(pager.requestLoad(cancelLoadKey, ChunkPriority::Normal,
                                &loadCancelTicket)
                  .success,
              "active cancel load requested");
        check(waitUntil([&]() {
                  ChunkLedgerState state;
                  return pager.queryLedger(cancelLoadKey, state).success &&
                         state.loadState == ChunkLoadState::Loading;
              }),
              "active cancel load starts");
        const std::uint64_t cancelledBefore =
            pager.diagnostics().loadsCancelled;
        check(pager.cancelRequest(loadCancelTicket).success,
              "active load cancellation ticket accepted");
        check(waitUntil([&]() {
                  ChunkPagerDiagnostics d = pager.diagnostics();
                  return d.activeLoadJobs == 0u &&
                         d.loadReservedBytes == 0u &&
                         d.decodedStagingBytes == 0u;
              }, 15000),
              "active load cancellation drains without leak");
        check(pager.diagnostics().loadsCancelled >= cancelledBefore + 1u,
              "active load cancellation counted");
        std::vector<ChunkLoadCompletion> cancelLoadNotices;
        cancelLoadNotices = pager.pollLoadCompletions();
        bool canceledLoadNotice = false;
        for (const auto& notice : cancelLoadNotices)
            for (std::uint64_t id : notice.requestIds)
                if (id == loadCancelTicket) canceledLoadNotice = true;
        check(!canceledLoadNotice,
              "sole canceled active load emits no snapshot completion");

        // Shutdown with active and queued save/load work; stop must cancel,
        // join and release all staging/temp files.
        const ChunkKey shutdownKey = makeKey(fixture.manifest, 1, 31, 0, 0);
        const ChunkKey shutdownLoad = makeKey(fixture.manifest, 1, 32, 0, 0);
        ChunkSnapshot shutdownSnap =
            makeSyntheticSnapshot(fixture.manifest, shutdownKey, 1, 50000, 19);
        check(pager.registerSource(ChunkSource::snapshot(
                          shutdownKey, shutdownSnap.cubeMin,
                          shutdownSnap.cubeLength,
                          std::make_shared<const ChunkSnapshot>(shutdownSnap)))
                  .success &&
                  publishSnapshotDirect(fixture, shutdownLoad, 50000, 21, 1,
                                        options),
              "shutdown fixtures ready");
        check(pager.requestSave(shutdownKey).success &&
                  pager.requestSave(shutdownKey).success &&
                  pager.requestLoad(shutdownLoad).success &&
                  pager.requestLoad(shutdownLoad).success,
              "shutdown requests queued/coalesced");
        pager.stop();
        check(!pager.running(), "shutdown stops pager");
        ChunkPagerDiagnostics stopped = pager.diagnostics();
        check(stopped.saveReservedBytes == 0u &&
                  stopped.loadReservedBytes == 0u &&
                  stopped.decodedStagingBytes == 0u &&
                  stopped.openFiles == 0u,
              "shutdown releases all reservations/staging/open-file permits");
        check(!hasTempFiles(fixture.root), "shutdown leaves no temp files");
        ChunkLedgerState afterStop;
        check(pager.queryLedger(shutdownKey, afterStop).success,
              "ledger remains queryable after stop");
    }
}

void testPagerNativePathAndMemoryCycles() {
    PagerFixture fixture;
    check(setupFixture(fixture, "pager-native"), "pager native fixture setup");
    ChunkPagerConfig config = pagerConfigFor(2, 2);
    config.maxOpenFiles = 1; // also exercises open-file permit bound
    ChunkPager pager(fixture.store, config);
    check(pager.init().success, "native pager init");
    std::vector<std::uint8_t> fixtureBytes;
    ChunkSnapshot nativeSnapshot = makeCompressedFixture(&fixtureBytes);
    const ChunkKey key = makeKey(fixture.manifest, 1, 0, 0, 0);
    nativeSnapshot.key = key;
    nativeSnapshot.cubeMin = glm::vec3(0.0f);
    nativeSnapshot.cubeLength = fixture.manifest.chunkSize();
    nativeSnapshot.revision = 1;
    check(nativeSnapshot.validate().ok(), "native pager snapshot validates");
    check(pager.registerSource(ChunkSource::nativeSdfCmp01(
                      key, nativeSnapshot.cubeMin, nativeSnapshot.cubeLength,
                      std::make_shared<const std::vector<std::uint8_t>>(
                          fixtureBytes)))
              .success,
          "native SDFCMP source registered");
    std::uint64_t saveTicket = 0;
    check(pager.requestSave(key, ChunkPriority::Normal, &saveTicket).success,
          "native save requested");
    std::vector<ChunkSaveCompletion> saveCompletions;
    check(waitForSaves(pager, 1, saveCompletions) &&
              saveCompletions.front().success &&
              saveCompletions.front().kind ==
                  ChunkPayloadKind::SdfCmp01Native,
          "native save via pager succeeds");
    const std::vector<std::uint8_t> raw =
        readFileBytes(fixture.store->chunkPath(key));
    check(raw.size() == ChunkFileHeader::kFixedHeaderBytes +
                            fixtureBytes.size() &&
              std::memcmp(raw.data() + ChunkFileHeader::kFixedHeaderBytes,
                          fixtureBytes.data(), fixtureBytes.size()) == 0,
          "pager native publication stores exact bytes with no gzip");
    std::uint64_t loadTicket = 0;
    check(pager.requestLoad(key, ChunkPriority::Normal, &loadTicket).success,
          "native load requested");
    std::vector<ChunkLoadCompletion> loadCompletions;
    check(waitForLoads(pager, 1, loadCompletions) &&
              loadCompletions.front().success &&
              loadCompletions.front().snapshot.nativeBytes == fixtureBytes &&
              loadCompletions.front().snapshot.payloadKind ==
                  ChunkPayloadKind::SdfCmp01Native,
          "native load via pager returns exact detached bytes");
    ChunkPagerDiagnostics diag = pager.diagnostics();
    check(diag.peakOpenFiles <= 1u,
          "maxOpenFiles=1 permit bound respected");
    pager.stop();

    // Repeated save/load cycles on one chunk: no data loss, fd/temp leaks, and
    // revision progression remains monotonic.
    {
        PagerFixture cycles;
        check(setupFixture(cycles, "pager-cycles"), "cycles fixture setup");
        ChunkPagerConfig cycleConfig = pagerConfigFor(2, 2);
        cycleConfig.maxOpenFiles = 4;
        ChunkPager cyclePager(cycles.store, cycleConfig);
        check(cyclePager.init().success, "cycles pager init");
        const ChunkKey cycleKey = makeKey(cycles.manifest, 1, 4, 4, 4);
        ChunkSnapshot cycleSnap =
            makeSyntheticSnapshot(cycles.manifest, cycleKey, 1, 900, 8);
        const ChunkSnapshot original = cycleSnap;
        check(cyclePager.registerSource(ChunkSource::snapshot(
                           cycleKey, cycleSnap.cubeMin, cycleSnap.cubeLength,
                           std::make_shared<const ChunkSnapshot>(cycleSnap)))
                  .success,
              "cycles source registered");
        const int fdBefore = countOpenFds();
        for (int cycle = 0; cycle < 8; ++cycle) {
            const std::uint64_t rev = static_cast<std::uint64_t>(cycle + 1);
            if (cycle > 0)
                check(cyclePager.markDirty(cycleKey).success,
                      "cycle edit marks dirty");
            check(cyclePager.requestSave(cycleKey).success,
                  "cycle save requested");
            std::vector<ChunkSaveCompletion> saves;
            check(waitForSaves(cyclePager, 1, saves) &&
                      saves.front().success &&
                      saves.front().revision == rev &&
                      cyclePager.persistedRevision(cycleKey) == rev,
                  "cycle save persists current revision");
            std::vector<ChunkLoadCompletion> loads;
            check(cyclePager.requestLoad(cycleKey).success &&
                      waitForLoads(cyclePager, 1, loads) &&
                      loads.front().success &&
                      loads.front().snapshot.revision == rev &&
                      loads.front().snapshot.key == original.key &&
                      loads.front().snapshot.nodes == original.nodes &&
                      loads.front().snapshot.nodeVersions ==
                          original.nodeVersions &&
                      loads.front().snapshot.payloadVersion ==
                          original.payloadVersion &&
                      loads.front().snapshot.cubeMin == original.cubeMin &&
                      loads.front().snapshot.cubeLength == original.cubeLength,
                  "cycle load restores exact snapshot without data loss");
        }
        const int fdAfter = countOpenFds();
        check(fdAfter <= fdBefore + 2,
              "repeated save/load cycles do not leak file descriptors");
        check(!hasTempFiles(cycles.root), "repeated cycles leave no temp files");
        cyclePager.stop();
        ChunkPagerDiagnostics cdiag = cyclePager.diagnostics();
        check(cdiag.peakSaveReservedBytes <= cycleConfig.maxSaveScratchBytes &&
                  cdiag.peakLoadReservedBytes <= cycleConfig.maxLoadScratchBytes &&
                  cdiag.savesCompleted >= 8u && cdiag.loadsCompleted >= 8u,
              "repeated cycle diagnostics bounded and accounted");
    }
}

void testPagerRealOctreeSource() {
    PagerFixture fixture;
    check(setupFixture(fixture, "pager-real-octree"), "real pager fixture setup");
    auto tree = std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 16.0f), 8.0f);
    applyBox(*tree, glm::vec3(3.0f, 3.0f, 3.0f), 1.3f, 1);
    applyBox(*tree, glm::vec3(11.0f, 3.0f, 3.0f), 1.1f, 2);
    const ChunkKey key = makeKey(fixture.manifest, 1, 0, 0, 0);
    ChunkPagerConfig config = pagerConfigFor(2, 2);
    ChunkPager pager(fixture.store, config);
    check(pager.init().success, "real octree pager init");
    check(pager.registerSource(ChunkSource::octree(
                      key, tree, glm::vec3(0.0f), 8.0f))
              .success,
          "real octree source registered with shared owner");
    // Drop external owner: pager/source must keep the tree alive for workers.
    const ChunkSnapshot directReference = [&] {
        ChunkSnapshot out;
        check(ChunkSnapshotBuilder::captureOctree(
                  *tree, key, glm::vec3(0.0f), 8.0f, 1, config.codec, out)
                  .success,
              "reference real capture succeeds");
        return out;
    }();
    tree.reset();
    check(pager.requestSave(key).success, "real octree save requested");
    std::vector<ChunkSaveCompletion> saves;
    check(waitForSaves(pager, 1, saves, 15000) && saves.front().success,
          "real octree chunk saves through pager after owner drop");
    ChunkSnapshot loaded;
    check(decodeStored(*fixture.store, key, config.codec, loaded) &&
              loaded.nodes == directReference.nodes &&
              loaded.nodeVersions == directReference.nodeVersions &&
              loaded.cubeMin == directReference.cubeMin &&
              loaded.cubeLength == directReference.cubeLength,
          "real octree pager chunk round-trips exact node/version data");
    ChunkPagerDiagnostics diag = pager.diagnostics();
    check(diag.snapshotCaptures >= 1u &&
              diag.maxSnapshotLockHoldNs > 0u &&
              diag.totalSnapshotLockHoldNs > 0u,
          "real octree pager records shared-lock hold duration");
    std::uint64_t loadTicket = 0;
    check(pager.requestLoad(key, ChunkPriority::High, &loadTicket).success,
          "real octree load requested");
    std::vector<ChunkLoadCompletion> loads;
    check(waitForLoads(pager, 1, loads, 15000) && loads.front().success &&
              loads.front().snapshot.nodes == directReference.nodes &&
              loads.front().snapshot.nodeVersions ==
                  directReference.nodeVersions,
          "real octree load returns detached exact snapshot");
    pager.stop();
}

} // namespace

int main() {
    const std::string base = tempBase();
    removeTree(base);
    std::filesystem::create_directories(base);
    try {
        testManifestAndHeaderBasics();
        testSnapshotValidationAndSyntheticCodec();
        testRealOctreeSnapshotAndRoundtrip();
        testNativeSdfCmpChunks();
        testStoreValidationAndCorruption();
        testAtomicFaultInjection();
        testPagerCoreConcurrencyAndCoalescing();
        testPagerWorkerCountDeterminismAndPriority();
        testPagerRevisionsStaleCoalescingEdits();
        testPagerCancelBackpressureAndShutdown();
        testPagerNativePathAndMemoryCycles();
        testPagerRealOctreeSource();
    } catch (const std::exception& exception) {
        check(false, std::string("unexpected exception: ") + exception.what());
    }
    removeTree(base);
    std::cout << "disk_backed_chunk_residency_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
