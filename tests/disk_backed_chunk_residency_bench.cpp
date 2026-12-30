// Reproducible CPU benchmark for native chunk storage and the bounded parallel
// pager. Measures snapshot extraction, canonical serialization, streaming gzip
// levels/buffers, independent file read/write and atomic publication latency,
// pager save/load scaling 1/2/4/8 workers with utilization/queue/memory
// diagnostics and a whole-tree OctreeFile baseline. No GPU/Vulkan is used.
// Writes benchmark_raw.json + human-readable rows into the output directory.
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/vfs.h>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeFile.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/residency/ChunkCodec.hpp"
#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"
#include "src/geometry/octree/residency/ChunkEncodedPayload.hpp"
#include "src/geometry/octree/residency/ChunkFileHeader.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkPager.hpp"
#include "src/geometry/octree/residency/ChunkPagerConfig.hpp"
#include "src/geometry/octree/residency/ChunkPagerDiagnostics.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"
#include "src/geometry/octree/residency/ChunkSource.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

std::string jsonEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\' || c == '"') out.push_back('\\');
        if (c == '\n') {
            out += "\\n";
            continue;
        }
        out.push_back(c);
    }
    return out;
}

std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }

std::uint32_t xorshift(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

struct Json {
    std::ostringstream out;
    bool first = true;
    void beginObject() {
        out << "{";
        first = true;
    }
    void endObject() { out << "}"; }
    void beginArray(const char* key = nullptr) {
        if (key != nullptr) out << (first ? "" : ",") << "\"" << key << "\":";
        out << "[";
        first = true;
    }
    void endArray() {
        out << "]";
        first = false;
    }
    void keyPrefix(const char* key) {
        if (!first) out << ",";
        out << "\"" << key << "\":";
    }
    void number(const char* key, double value) {
        keyPrefix(key);
        out << std::setprecision(9) << value;
        first = false;
    }
    void integer(const char* key, std::uint64_t value) {
        keyPrefix(key);
        out << value;
        first = false;
    }
    void string(const char* key, const std::string& value) {
        keyPrefix(key);
        out << "\"" << jsonEscape(value) << "\"";
        first = false;
    }
    void objectStart(const char* key) {
        keyPrefix(key);
        out << "{";
        first = true;
    }
    void objectEnd() {
        out << "}";
        first = false;
    }
    void arrayStart(const char* key) {
        keyPrefix(key);
        out << "[";
        first = true;
    }
    void arrayEnd() {
        out << "]";
        first = false;
    }
    void rawObjectStart() {
        if (!first) out << ",";
        out << "{";
        first = true;
    }
    void rawObjectEnd() {
        out << "}";
        first = false;
    }
    std::string str() const { return out.str(); }
};

std::string readCpuModel() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            const auto pos = line.find(':');
            if (pos != std::string::npos) return line.substr(pos + 1);
        }
    }
    return "unknown";
}

std::uint64_t processRssBytes() {
    std::ifstream in("/proc/self/statm");
    std::uint64_t size = 0, resident = 0;
    if (!(in >> size >> resident)) return 0;
    const long page = ::sysconf(_SC_PAGESIZE);
    return resident * static_cast<std::uint64_t>(page > 0 ? page : 4096);
}

std::uint64_t processPeakRssBytes() {
    std::ifstream in("/proc/self/status");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            std::istringstream fields(line.substr(6));
            std::uint64_t kib = 0;
            fields >> kib;
            return kib * 1024u;
        }
    }
    return 0;
}

ChunkStoreManifest::Spec benchManifestSpec(float chunkSize = 8.0f) {
    ChunkStoreManifest::Spec spec;
    spec.worldId = "disk-residency-benchmark-world";
    spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
    spec.latticeOrigin = glm::vec3(0.0f);
    spec.chunkSize = chunkSize;
    spec.hierarchyPolicy = ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
    spec.rootMin = glm::vec3(0.0f);
    spec.rootLength = 32.0f;
    spec.defaultGzipLevel = 6;
    spec.layers = {{1, "solid", 10}};
    return spec;
}

ChunkKey benchKey(const ChunkStoreManifest& manifest, std::int32_t x, std::int32_t y,
                  std::int32_t z, std::uint32_t layer = 1) {
    ChunkKey key;
    key.worldIdHash = manifest.worldIdHash();
    key.layerId = layer;
    key.gridX = x;
    key.gridY = y;
    key.gridZ = z;
    key.chunkLevel = 0;
    return key;
}

ChunkNodeRecord benchRecord(std::uint32_t index, std::uint32_t seed,
                            bool highEntropy) {
    ChunkNodeRecord record;
    std::uint32_t random = seed * 2654435761u + index * 40503u + 12345u;
    for (int i = 0; i < 8; ++i) {
        if (highEntropy) {
            record.sdfBits[static_cast<std::size_t>(i)] = xorshift(random);
        } else {
            const float value =
                static_cast<float>(static_cast<int>(index % 23) - 11) * 0.09f +
                static_cast<float>(i) * 0.07f +
                static_cast<float>(seed % 7u) * 0.03f;
            record.sdfBits[static_cast<std::size_t>(i)] = bits(value);
        }
    }
    record.brushIndex = static_cast<std::int32_t>((index + seed) % 17) - 2;
    record.textureType = static_cast<std::int32_t>((index + seed) % 4);
    if (highEntropy) {
        record.dataBits[0] = xorshift(random);
        record.dataBits[1] = xorshift(random);
        record.hsvBits[0] = xorshift(random);
        record.hsvBits[1] = xorshift(random);
        record.hsvBits[2] = xorshift(random);
    } else {
        record.dataBits[0] = bits(static_cast<float>(index % 9) * 0.125f);
        record.dataBits[1] = bits(static_cast<float>(seed % 5) * 0.25f);
        record.hsvBits[0] = bits(0.2f + static_cast<float>(index % 11) * 0.05f);
        record.hsvBits[1] = bits(0.55f);
        record.hsvBits[2] = bits(0.35f);
    }
    record.bits = static_cast<std::uint8_t>((index + seed) % 3u);
    record.lod = static_cast<std::uint8_t>((index + seed) % 9u);
    record.chunkLod = static_cast<std::uint8_t>((seed + index) % 5u);
    return record;
}

void appendPreorder(std::vector<ChunkNodeRecord>& nodes,
                    std::vector<std::uint32_t>& versions, std::uint32_t target,
                    std::uint32_t depth, std::uint32_t seed, bool highEntropy) {
    if (nodes.size() >= target) return;
    const std::uint32_t index = static_cast<std::uint32_t>(nodes.size());
    nodes.push_back(benchRecord(index, seed, highEntropy));
    versions.push_back((index * 2654435761u + seed) & 0xFFFFu);
    if (nodes.size() >= target || depth >= 12u) return;
    for (int slot = 0; slot < 8 && nodes.size() < target; ++slot) {
        if (depth > 1u && ((slot + static_cast<int>(depth) + static_cast<int>(seed)) % 5 == 0))
            continue;
        const std::uint32_t child = static_cast<std::uint32_t>(nodes.size());
        appendPreorder(nodes, versions, target, depth + 1u, seed, highEntropy);
        if (child < nodes.size())
            nodes[index].children[static_cast<std::size_t>(slot)] = child;
    }
}

ChunkSnapshot benchSnapshot(const ChunkStoreManifest& manifest,
                            const ChunkKey& key, std::uint32_t nodeCount,
                            std::uint32_t seed, bool highEntropy = false,
                            std::uint64_t revision = 1) {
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
    appendPreorder(snapshot.nodes, snapshot.nodeVersions, nodeCount, 0, seed,
                   highEntropy);
    return snapshot;
}

void applyBenchBox(Octree& tree, const glm::vec3& center, float half,
                   int brushIndex, float minSize) {
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    const Transformation model(
        BoundingBox(center - glm::vec3(half), center + glm::vec3(half)), 0.0f,
        0.0f, 0.0f);
    const BoxDistanceFunction function(model, 0.0f);
    tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(brushIndex),
               painter, minSize, simplifier, update, remove);
}

double percentile(std::vector<double> values, double fraction) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const std::size_t index = static_cast<std::size_t>(
        fraction * static_cast<double>(values.size() - 1));
    return values[index];
}

struct ScalingSample {
    double meanActive = 0.0;
    double maxActive = 0.0;
    double meanQueued = 0.0;
    double maxQueued = 0.0;
    double meanPending = 0.0;
};

ScalingSample samplePager(ChunkPager& pager, std::atomic<bool>& done,
                          bool saveDirection) {
    double sumActive = 0.0, sumQueued = 0.0, sumPending = 0.0;
    double maxActive = 0.0, maxQueued = 0.0;
    std::uint64_t samples = 0;
    while (!done.load(std::memory_order_relaxed)) {
        const ChunkPagerDiagnostics d = pager.diagnostics();
        const double active = saveDirection ? d.activeSaveJobs : d.activeLoadJobs;
        const double queued = saveDirection ? d.queuedSaveJobs : d.queuedLoadJobs;
        const double pending =
            saveDirection ? d.pendingSaveNotices : d.pendingLoadNotices;
        sumActive += active;
        sumQueued += queued;
        sumPending += pending;
        maxActive = std::max(maxActive, active);
        maxQueued = std::max(maxQueued, queued);
        ++samples;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    const ChunkPagerDiagnostics d = pager.diagnostics();
    const double finalActive = saveDirection ? d.activeSaveJobs : d.activeLoadJobs;
    (void)finalActive;
    ScalingSample sample;
    if (samples > 0) {
        sample.meanActive = sumActive / static_cast<double>(samples);
        sample.meanQueued = sumQueued / static_cast<double>(samples);
        sample.meanPending = sumPending / static_cast<double>(samples);
    }
    sample.maxActive = maxActive;
    sample.maxQueued = maxQueued;
    return sample;
}

} // namespace

int main(int argc, char** argv) {
    const std::string outDir = argc > 1 ? argv[1] : "logs/disk-backed-chunk-residency";
    const std::string workRoot = outDir + "/bench-work";
    std::error_code ec;
    std::filesystem::remove_all(workRoot, ec);
    std::filesystem::create_directories(workRoot);
    Json json;
    json.beginObject();

    // Environment metadata.
    json.objectStart("host");
    struct utsname unameInfo {};
    if (::uname(&unameInfo) == 0) {
        json.string("sysname", unameInfo.sysname);
        json.string("release", unameInfo.release);
        json.string("machine", unameInfo.machine);
    }
    char hostname[256] = {};
    if (::gethostname(hostname, sizeof(hostname)) == 0)
        json.string("hostname", hostname);
    else
        json.string("hostname", "unknown");
    json.string("cpu_model", readCpuModel());
    json.integer("hardware_threads", std::thread::hardware_concurrency());
    json.string("compiler", __VERSION__);
    json.string("cxx_std", "c++23");
    json.string("output_dir", outDir);
    struct statfs fsInfo {};
    json.integer("fs_type_magic",
                 ::statfs(outDir.c_str(), &fsInfo) == 0
                     ? static_cast<std::uint64_t>(fsInfo.f_type)
                     : 0u);
    json.endObject();

    const ChunkStoreManifest manifest = ChunkStoreManifest::create(benchManifestSpec());
    const ChunkCodecOptions options = [] {
        ChunkCodecOptions o;
        o.gzipLevel = 6;
        o.gzipBufferBytes = 64u * 1024u;
        o.maxUncompressedBytes = 4ull << 20;
        o.maxStoredBytes = 8ull << 20;
        o.maxSnapshotBytes = 4ull << 20;
        o.maxNodeCount = 200000;
        return o;
    }();

    // 1. Real octree snapshot extraction benchmark.
    std::cout << "== Snapshot extraction (real Octree) ==\n";
    Octree benchTree(BoundingCube(glm::vec3(0.0f), 32.0f), 16.0f);
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 center(
            (i & 1) ? 24.0f : 8.0f,
            (i & 2) ? 24.0f : 8.0f,
            (i & 4) ? 24.0f : 8.0f);
        applyBenchBox(benchTree, center, 2.6f, i + 1, 1.0f);
    }
    const ChunkStoreManifest::Spec extractionSpec = benchManifestSpec(16.0f);
    const ChunkStoreManifest extractionManifest =
        ChunkStoreManifest::create(extractionSpec);
    for (int i = 0; i < 8; ++i) {
        const ChunkKey key = benchKey(extractionManifest, i & 1,
                                      (i >> 1) & 1, (i >> 2) & 1);
        ChunkSnapshot captured;
        if (ChunkSnapshotBuilder::captureOctree(
                benchTree, key,
                glm::vec3((i & 1) ? 16.0f : 0.0f,
                          (i & 2) ? 16.0f : 0.0f,
                          (i & 4) ? 16.0f : 0.0f),
                16.0f, 1, options, captured)
                .success) {
            std::vector<double> captureMs;
            std::vector<double> lockMs;
            std::uint64_t maxNodes = 0;
            for (int r = 0; r < 8; ++r) {
                ChunkSnapshot snap;
                std::uint64_t lockNs = 0;
                const auto start = Clock::now();
                const bool okay = ChunkSnapshotBuilder::captureOctree(
                                     benchTree, key,
                                     glm::vec3((i & 1) ? 16.0f : 0.0f,
                                               (i & 2) ? 16.0f : 0.0f,
                                               (i & 4) ? 16.0f : 0.0f),
                                     16.0f, 1, options, snap, &lockNs)
                                     .success;
                captureMs.push_back(msSince(start));
                lockMs.push_back(static_cast<double>(lockNs) / 1.0e6);
                if (!okay) continue;
                maxNodes = std::max<std::uint64_t>(maxNodes, snap.nodeCount());
            }
            const double avgMs =
                std::accumulate(captureMs.begin(), captureMs.end(), 0.0) /
                static_cast<double>(captureMs.size());
            const double p50Ms = percentile(captureMs, 0.5);
            const double p95Ms = percentile(captureMs, 0.95);
            const double avgLock =
                std::accumulate(lockMs.begin(), lockMs.end(), 0.0) /
                static_cast<double>(lockMs.size());
            std::cout << "chunk " << key.gridX << "," << key.gridY << ","
                      << key.gridZ << " nodes=" << maxNodes
                      << " capture_avg_ms=" << avgMs << " p50=" << p50Ms
                      << " p95=" << p95Ms << " lock_avg_ms=" << avgLock
                      << " lock_max_ms=" << percentile(lockMs, 1.0) << "\n";
        }
    }
    std::uint64_t totalTreeNodes = 0;
    {
        const auto stats = benchTree.memoryStats();
        totalTreeNodes = stats.nodeLive;
        std::cout << "real tree live nodes=" << stats.nodeLive
                  << " reserved_bytes=" << stats.reservedBytes << "\n";
    }

    // 1b. Concurrent apply observation (baseline vs capture contention).
    double applyBaselineMs = 0.0;
    double applyWithCaptureMs = 0.0;
    {
        Octree treeA(BoundingCube(glm::vec3(0.0f), 32.0f), 16.0f);
        Octree treeB(BoundingCube(glm::vec3(0.0f), 32.0f), 16.0f);
        applyBenchBox(treeA, glm::vec3(8.0f, 8.0f, 8.0f), 2.6f, 1, 1.0f);
        applyBenchBox(treeB, glm::vec3(8.0f, 8.0f, 8.0f), 2.6f, 1, 1.0f);
        auto start = Clock::now();
        applyBenchBox(treeA, glm::vec3(24.0f, 8.0f, 8.0f), 2.6f, 2, 1.0f);
        applyBaselineMs = msSince(start);
        std::atomic<bool> running{true};
        std::thread observer([&]() {
            const ChunkKey key = benchKey(extractionManifest, 0, 0, 0);
            while (running.load(std::memory_order_relaxed)) {
                ChunkSnapshot snap;
                ChunkSnapshotBuilder::captureOctree(
                    treeB, key, glm::vec3(0.0f), 16.0f, 1, options, snap);
            }
        });
        start = Clock::now();
        applyBenchBox(treeB, glm::vec3(24.0f, 8.0f, 8.0f), 2.6f, 2, 1.0f);
        applyWithCaptureMs = msSince(start);
        running.store(false, std::memory_order_relaxed);
        observer.join();
    }
    json.objectStart("snapshot_extraction");
    json.integer("real_tree_live_nodes", totalTreeNodes);
    json.number("apply_baseline_ms", applyBaselineMs);
    json.number("apply_with_capture_ms", applyWithCaptureMs);
    json.endObject();

    // Interleaved JSON: keep object open; helper lambda to add directly.
    // (We build the rest into a separate object string appended before final }.)

    // 2. Serialization throughput.
    const ChunkKey serKey = benchKey(manifest, 0, 0, 0);
    ChunkSnapshot serSnapshot = benchSnapshot(manifest, serKey, 12000, 3);
    std::vector<std::uint8_t> canonical;
    {
        const auto start = Clock::now();
        ChunkCodec::serializeCanonicalOctree(serSnapshot, options, canonical);
        const double elapsed = msSince(start);
        const double mb = static_cast<double>(canonical.size()) / (1024.0 * 1024.0);
        std::cout << "canonical serialize: bytes=" << canonical.size()
                  << " ms=" << elapsed << " mb_s=" << mb / (elapsed / 1000.0)
                  << "\n";
    }
    double serializeMs = 0.0;
    for (int i = 0; i < 5; ++i) {
        std::vector<std::uint8_t> out;
        const auto start = Clock::now();
        ChunkCodec::serializeCanonicalOctree(serSnapshot, options, out);
        serializeMs += msSince(start);
    }
    serializeMs /= 5.0;
    ChunkFileHeader::Spec parseSpec;
    parseSpec.flags = ChunkFileHeader::kFlagHasNodeVersions;
    parseSpec.payloadKind = ChunkPayloadKind::OctreeGzip;
    parseSpec.payloadVersion = 1;
    parseSpec.layerId = serKey.layerId;
    parseSpec.chunkLevel = 0;
    parseSpec.gridX = serKey.gridX;
    parseSpec.gridY = serKey.gridY;
    parseSpec.gridZ = serKey.gridZ;
    parseSpec.cubeMin = serSnapshot.cubeMin;
    parseSpec.cubeLength = serSnapshot.cubeLength;
    parseSpec.worldIdHash = serKey.worldIdHash;
    parseSpec.chunkRevision = serSnapshot.revision;
    parseSpec.nodeCount = serSnapshot.nodeCount();
    parseSpec.uncompressedBytes = canonical.size();
    parseSpec.storedBytes = canonical.size();
    parseSpec.codec = ChunkCodecId::Gzip;
    parseSpec.codecFlags =
        (static_cast<std::uint32_t>(ChunkFileHeader::kGzipWindowBits) << 8u) | 1u;
    const ChunkFileHeader parseHeader = ChunkFileHeader::fromSpec(parseSpec);
    double parseMs = 0.0;
    for (int i = 0; i < 5; ++i) {
        ChunkSnapshot out;
        const auto start = Clock::now();
        ChunkCodec::parseCanonicalOctree(canonical.data(), canonical.size(),
                                         parseHeader, options, out);
        parseMs += msSince(start);
    }
    parseMs /= 5.0;
    const double canonicalMb = static_cast<double>(canonical.size()) / (1024.0 * 1024.0);
    std::cout << "serialization: serialize_ms=" << serializeMs
              << " parse_ms=" << parseMs
              << " serialize_mb_s=" << canonicalMb / (serializeMs / 1000.0)
              << " parse_mb_s=" << canonicalMb / (parseMs / 1000.0) << "\n";

    // 3. Streaming gzip matrix (levels 1/3/6/9 x buffers 1/16/64/256 KiB).
    std::cout << "== Gzip matrix ==\n";
    const ChunkKey smoothKey = benchKey(manifest, 1, 0, 0);
    const ChunkKey entropyKey = benchKey(manifest, 2, 0, 0);
    ChunkSnapshot smoothSnap = benchSnapshot(manifest, smoothKey, 6000, 5, false);
    ChunkSnapshot entropySnap = benchSnapshot(manifest, entropyKey, 6000, 7, true);
    std::vector<std::uint8_t> smoothCanonical, entropyCanonical;
    ChunkCodec::serializeCanonicalOctree(smoothSnap, options, smoothCanonical);
    ChunkCodec::serializeCanonicalOctree(entropySnap, options, entropyCanonical);
    std::vector<std::string> gzipRows;
    for (const auto& dataset : {std::make_pair(std::string("compressible"), &smoothCanonical),
                                std::make_pair(std::string("high_entropy"), &entropyCanonical)}) {
        const std::vector<std::uint8_t>& input = *dataset.second;
        const std::uint32_t crcInput =
            ChunkCodec::crc32(input.data(), input.size());
        for (int level : {1, 3, 6, 9}) {
            for (std::size_t buffer : {std::size_t(1024), std::size_t(16384),
                                       std::size_t(65536), std::size_t(262144)}) {
                std::vector<std::uint8_t> compressed;
                const auto cStart = Clock::now();
                const ChunkResult cRes = ChunkCodec::gzipCompress(
                    input.data(), input.size(), level, buffer,
                    options.maxStoredBytes, compressed);
                const double cMs = msSince(cStart);
                std::vector<std::uint8_t> inflated;
                const auto dStart = Clock::now();
                const std::uint32_t crcCompressed = ChunkCodec::crc32(
                    compressed.data(), compressed.size());
                const ChunkResult dRes = ChunkCodec::gzipDecompress(
                    compressed.data(), compressed.size(), buffer,
                    options.maxUncompressedBytes, inflated);
                const std::uint32_t outCrc = ChunkCodec::crc32(
                    inflated.data(), inflated.size());
                const double dMs = msSince(dStart);
                const bool exact = cRes.success && dRes.success &&
                                   inflated == input && outCrc == crcInput &&
                                   crcCompressed ==
                                       ChunkCodec::crc32(compressed.data(),
                                                         compressed.size());
                const double originalMb =
                    static_cast<double>(input.size()) / (1024.0 * 1024.0);
                std::ostringstream row;
                row << std::setprecision(6)
                    << dataset.first << "," << level << "," << buffer << ","
                    << input.size() << "," << compressed.size() << ","
                    << (static_cast<double>(compressed.size()) / input.size())
                    << "," << cMs << "," << (originalMb / (cMs / 1000.0)) << ","
                    << dMs << "," << (originalMb / (dMs / 1000.0)) << ","
                    << (cRes.success && exact ? 1 : 0);
                gzipRows.push_back(row.str());
                std::cout << row.str() << "\n";
            }
        }
    }

    // 4. Independent file publication/read latency and throughput.
    std::cout << "== Independent chunk store IO ==\n";
    const std::string ioRoot = workRoot + "/io-store";
    std::unique_ptr<ChunkStore> ioStore;
    ChunkStore::create(ioRoot, manifest, ioStore);
    constexpr int kIoFiles = 32;
    std::vector<ChunkSnapshot> ioSs;
    std::vector<ChunkEncodedPayload> ioEncoded;
    std::vector<ChunkFileHeader> ioHeaders;
    std::vector<std::size_t> ioPayloadBytes;
    for (int i = 0; i < kIoFiles; ++i) {
        ChunkKey key = benchKey(manifest, i, 0, 0);
        ChunkSnapshot snap = benchSnapshot(manifest, key, 1500, i + 1);
        ChunkEncodedPayload encoded;
        ChunkCodec::encode(snap, options, encoded);
        ChunkFileHeader::Spec spec;
        spec.flags = ChunkFileHeader::kFlagHasNodeVersions;
        spec.payloadKind = ChunkPayloadKind::OctreeGzip;
        spec.payloadVersion = 1;
        spec.layerId = key.layerId;
        spec.chunkLevel = key.chunkLevel;
        spec.gridX = key.gridX;
        spec.gridY = key.gridY;
        spec.gridZ = key.gridZ;
        spec.cubeMin = snap.cubeMin;
        spec.cubeLength = snap.cubeLength;
        spec.worldIdHash = key.worldIdHash;
        spec.chunkRevision = snap.revision;
        spec.nodeCount = encoded.nodeCount;
        spec.uncompressedBytes = encoded.uncompressedBytes;
        spec.storedBytes = encoded.storedBytes.size();
        spec.codec = encoded.codec;
        spec.codecFlags = encoded.codecFlags;
        spec.payloadCrc32 = encoded.payloadCrc32;
        ioSs.push_back(std::move(snap));
        ioEncoded.push_back(std::move(encoded));
        ioHeaders.push_back(ChunkFileHeader::fromSpec(spec));
        ioPayloadBytes.push_back(ioHeaders.back().spec().storedBytes);
    }
    std::vector<double> publishSyncLatencies;
    {
        const auto start = Clock::now();
        for (int i = 0; i < kIoFiles; ++i) {
            const auto oneStart = Clock::now();
            ChunkResult res = ioStore->publishChunk(
                ioSs[i].key, ioHeaders[i], ioEncoded[i].storedBytes, {}, true, true);
            publishSyncLatencies.push_back(msSince(oneStart));
            if (!res.success) std::cerr << "publish sync failed\n";
        }
        const double total = msSince(start);
        const double bytes = std::accumulate(ioPayloadBytes.begin(),
                                             ioPayloadBytes.end(), 0.0) +
                             static_cast<double>(kIoFiles * 136);
        std::cout << "publish_sync=(" << total << " ms,"
                  << publishSyncLatencies.front() << " first ms,"
                  << percentile(publishSyncLatencies, 0.5) << " p50,"
                  << percentile(publishSyncLatencies, 0.95) << " p95)\n";
        json.objectStart("store_io");
        json.integer("chunk_files", kIoFiles);
        json.integer("total_file_bytes", static_cast<std::uint64_t>(bytes));
        json.number("publish_sync_total_ms", total);
        json.number("publish_sync_p50_ms", percentile(publishSyncLatencies, 0.5));
        json.number("publish_sync_p95_ms", percentile(publishSyncLatencies, 0.95));
        json.number("publish_sync_max_ms", percentile(publishSyncLatencies, 1.0));
        json.number("publish_sync_mb_s", (bytes / (1024.0 * 1024.0)) / (total / 1000.0));
    }
    std::vector<double> publishNoSyncLatencies;
    {
        // Overwrite same independent files without fsync/dir sync to separate
        // write throughput from durability latency.
        const auto start = Clock::now();
        for (int i = 0; i < kIoFiles; ++i) {
            const auto oneStart = Clock::now();
            ChunkResult res = ioStore->publishChunk(
                ioSs[i].key, ioHeaders[i], ioEncoded[i].storedBytes, {}, false, false);
            publishNoSyncLatencies.push_back(msSince(oneStart));
            if (!res.success) std::cerr << "publish nosync failed\n";
        }
        const double total = msSince(start);
        const double bytes = std::accumulate(ioPayloadBytes.begin(),
                                             ioPayloadBytes.end(), 0.0) +
                             static_cast<double>(kIoFiles * 136);
        std::cout << "publish_nosync=(" << total << " ms,"
                  << percentile(publishNoSyncLatencies, 0.5) << " p50 ms,"
                  << percentile(publishNoSyncLatencies, 0.95) << " p95)\n";
        json.number("publish_nosync_total_ms", total);
        json.number("publish_nosync_p50_ms", percentile(publishNoSyncLatencies, 0.5));
        json.number("publish_nosync_p95_ms", percentile(publishNoSyncLatencies, 0.95));
        json.number("publish_nosync_mb_s", (bytes / (1024.0 * 1024.0)) / (total / 1000.0));
    }
    std::vector<double> readLatencies;
    {
        const auto start = Clock::now();
        std::size_t totalRead = 0;
        for (int i = 0; i < kIoFiles; ++i) {
            ChunkFileHeader header;
            std::vector<std::uint8_t> payload;
            const auto oneStart = Clock::now();
            ChunkResult res = ioStore->readChunk(ioSs[i].key, options, header, payload);
            readLatencies.push_back(msSince(oneStart));
            if (res.success) totalRead += payload.size() + 136u;
        }
        const double total = msSince(start);
        std::cout << "read=(" << total << " ms,"
                  << percentile(readLatencies, 0.5) << " p50 ms,"
                  << percentile(readLatencies, 0.95) << " p95)\n";
        json.number("read_total_ms", total);
        json.number("read_p50_ms", percentile(readLatencies, 0.5));
        json.number("read_p95_ms", percentile(readLatencies, 0.95));
        json.number("read_mb_s", (static_cast<double>(totalRead) / (1024.0 * 1024.0)) /
                                      (total / 1000.0));
        json.endObject();
    }

    // 5. Bounded parallel pager save/load scaling: 48 independent chunks.
    std::cout << "== Pager save/load scaling (48 independent chunks) ==\n";
    constexpr int kScaleChunks = 48;
    constexpr std::uint32_t kScaleNodes = 1500;
    std::vector<ChunkSnapshot> scaleSnapshots;
    for (int i = 0; i < kScaleChunks; ++i) {
        ChunkKey key = benchKey(manifest, i, 3, 0);
        scaleSnapshots.push_back(benchSnapshot(manifest, key, kScaleNodes, i + 1));
    }
    auto scaleConfig = [&](std::uint32_t workers) {
        ChunkPagerConfig config;
        config.saveWorkers = workers;
        config.loadWorkers = workers;
        config.maxQueuedSaveRequests = 64;
        config.maxQueuedLoadRequests = 64;
        config.maxCompletedSaveNotices = 64;
        config.maxCompletedLoadNotices = 64;
        config.maxOpenFiles = std::max<std::uint32_t>(16u, workers * 2u);
        config.codec = options;
        config.codec.maxStoredBytes = 4ull << 20;
        config.codec.maxSnapshotBytes = 1ull << 20;
        config.codec.maxUncompressedBytes = 1ull << 20;
        config.maxSaveScratchBytes =
            config.saveJobReservationBytes() * static_cast<std::uint64_t>(workers);
        config.maxLoadScratchBytes =
            config.loadJobReservationBytes() * static_cast<std::uint64_t>(workers);
        return config;
    };
    Json saveScaling;
    Json loadScaling;
    saveScaling.beginObject();
    loadScaling.beginObject();
    for (std::uint32_t workers : {1u, 2u, 4u, 8u}) {
        // Save scaling with a fresh store per run.
        const std::string saveRoot =
            workRoot + "/save-w" + std::to_string(workers);
        std::remove(saveRoot.c_str());
        std::unique_ptr<ChunkStore> uniqueSaveStore;
        ChunkStore::create(saveRoot, manifest, uniqueSaveStore);
        auto saveStore = std::shared_ptr<ChunkStore>(std::move(uniqueSaveStore));
        ChunkPagerConfig config = scaleConfig(workers);
        auto pager = std::make_unique<ChunkPager>(saveStore, config);
        pager->init();
        for (const ChunkSnapshot& snap : scaleSnapshots) {
            pager->registerSource(ChunkSource::snapshot(
                snap.key, snap.cubeMin, snap.cubeLength,
                std::make_shared<const ChunkSnapshot>(snap)));
        }
        const auto start = Clock::now();
        for (const ChunkSnapshot& snap : scaleSnapshots)
            pager->requestSave(snap.key);
        std::vector<ChunkSaveCompletion> completions;
        std::atomic<bool> done{false};
        ScalingSample sample;
        std::thread sampler([&]() { sample = samplePager(*pager, done, true); });
        while (completions.size() < kScaleChunks && msSince(start) < 60000.0) {
            auto batch = pager->pollSaveCompletions();
            for (auto& item : batch) completions.push_back(std::move(item));
            if (completions.size() < kScaleChunks)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const double wall = msSince(start);
        done.store(true, std::memory_order_relaxed);
        sampler.join();
        ChunkPagerDiagnostics diag = pager->diagnostics();
        pager->stop();
        const double writtenMb =
            static_cast<double>(diag.totalBytesWritten) / (1024.0 * 1024.0);
        std::cout << "save workers=" << workers << " wall_ms=" << wall
                  << " chunks_s=" << (kScaleChunks / (wall / 1000.0))
                  << " mean_active=" << sample.meanActive
                  << " max_active=" << sample.maxActive
                  << " mean_queued=" << sample.meanQueued
                  << " peak_save_reserved=" << diag.peakSaveReservedBytes
                  << " peak_snapshot=" << diag.peakSaveSnapshotBytes
                  << " peak_stored=" << diag.peakSaveStoredBytes
                  << " peak_compression=" << diag.peakCompressionBufferBytes
                  << "\n";
        const std::string key = "workers_" + std::to_string(workers);
        saveScaling.objectStart(key.c_str());
        saveScaling.integer("workers", workers);
        saveScaling.number("wall_ms", wall);
        saveScaling.number("chunks_per_s", kScaleChunks / (wall / 1000.0));
        saveScaling.number("mb_s", writtenMb / (wall / 1000.0));
        saveScaling.number("mean_active_workers", sample.meanActive);
        saveScaling.number("max_active_workers", sample.maxActive);
        saveScaling.number("mean_queued_jobs", sample.meanQueued);
        saveScaling.integer("peak_save_reserved_bytes", diag.peakSaveReservedBytes);
        saveScaling.integer("peak_save_snapshot_bytes", diag.peakSaveSnapshotBytes);
        saveScaling.integer("peak_save_stored_bytes", diag.peakSaveStoredBytes);
        saveScaling.integer("peak_compression_buffer_bytes",
                            diag.peakCompressionBufferBytes);
        saveScaling.integer("peak_open_files", diag.peakOpenFiles);
        saveScaling.endObject();

        // Load scaling using the just-saved store.
        auto loadStore = saveStore; // keep store alive after pager uniqueness
        auto loadPager = std::make_unique<ChunkPager>(loadStore, config);
        loadPager->init();
        const auto loadStart = Clock::now();
        for (const ChunkSnapshot& snap : scaleSnapshots)
            loadPager->requestLoad(snap.key);
        std::vector<ChunkLoadCompletion> loads;
        std::atomic<bool> loadDone{false};
        ScalingSample loadSample;
        std::thread loadSampler(
            [&]() { loadSample = samplePager(*loadPager, loadDone, false); });
        while (loads.size() < kScaleChunks && msSince(loadStart) < 60000.0) {
            auto batch = loadPager->pollLoadCompletions();
            for (auto& item : batch) loads.push_back(std::move(item));
            if (loads.size() < kScaleChunks)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const double loadWall = msSince(loadStart);
        loadDone.store(true, std::memory_order_relaxed);
        loadSampler.join();
        ChunkPagerDiagnostics loadDiag = loadPager->diagnostics();
        loadPager->stop();
        std::cout << "load workers=" << workers << " wall_ms=" << loadWall
                  << " chunks_s=" << (kScaleChunks / (loadWall / 1000.0))
                  << " mean_active=" << loadSample.meanActive
                  << " max_active=" << loadSample.maxActive
                  << " mean_queued=" << loadSample.meanQueued
                  << " peak_load_reserved=" << loadDiag.peakLoadReservedBytes
                  << " peak_load_stored=" << loadDiag.peakLoadStoredBytes
                  << " peak_staging=" << loadDiag.peakDecodedStagingBytes
                  << "\n";
        std::string loadKey = "workers_" + std::to_string(workers);
        loadScaling.objectStart(loadKey.c_str());
        loadScaling.integer("workers", workers);
        loadScaling.number("wall_ms", loadWall);
        loadScaling.number("chunks_per_s", kScaleChunks / (loadWall / 1000.0));
        loadScaling.number(
            "mb_s",
            (static_cast<double>(loadDiag.totalBytesRead) / (1024.0 * 1024.0)) /
                (loadWall / 1000.0));
        loadScaling.number("mean_active_workers", loadSample.meanActive);
        loadScaling.number("max_active_workers", loadSample.maxActive);
        loadScaling.number("mean_queued_jobs", loadSample.meanQueued);
        loadScaling.integer("peak_load_reserved_bytes",
                            loadDiag.peakLoadReservedBytes);
        loadScaling.integer("peak_load_stored_bytes",
                            loadDiag.peakLoadStoredBytes);
        loadScaling.integer("peak_decoded_staging_bytes",
                            loadDiag.peakDecodedStagingBytes);
        loadScaling.integer("peak_open_files", loadDiag.peakOpenFiles);
        loadScaling.endObject();
        std::filesystem::remove_all(saveRoot, ec);
    }
    saveScaling.endObject();
    loadScaling.endObject();

    // 6. Whole-tree OctreeFile baseline on the real extraction tree.
    std::cout << "== Whole-tree OctreeFile baseline ==\n";
    double wholeWriteMs = 0.0;
    double wholeReadMs = 0.0;
    double wholeGzipMs = 0.0;
    double wholeGunzipMs = 0.0;
    std::size_t wholeBytes = 0;
    std::size_t wholeGzipBytes = 0;
    std::uint64_t wholeLiveNodes = 0;
    {
        OctreeFile writer(&benchTree, "bench-tree");
        std::ostringstream raw(std::ios::binary);
        const auto start = Clock::now();
        writer.writeToStream(raw);
        wholeWriteMs = msSince(start);
        const std::string streamBytes = raw.str();
        wholeBytes = streamBytes.size();
        wholeLiveNodes = benchTree.memoryStats().nodeLive;
        std::vector<std::uint8_t> gz;
        const auto gStart = Clock::now();
        ChunkCodec::gzipCompress(
            reinterpret_cast<const std::uint8_t*>(streamBytes.data()),
            streamBytes.size(), 9, 1024, 64ull << 20, gz);
        wholeGzipMs = msSince(gStart);
        wholeGzipBytes = gz.size();
        std::vector<std::uint8_t> ungz;
        const auto gdStart = Clock::now();
        ChunkCodec::gzipDecompress(gz.data(), gz.size(), 1024,
                                   64ull << 20, ungz);
        wholeGunzipMs = msSince(gdStart);
        Octree readTree(BoundingCube(glm::vec3(0.0f), 32.0f), 16.0f);
        readTree.reset();
        std::istringstream input(streamBytes);
        OctreeFile reader(&readTree, "bench-tree");
        const auto rStart = Clock::now();
        reader.readFromStream(input);
        wholeReadMs = msSince(rStart);
        std::cout << "whole_tree nodes=" << wholeLiveNodes
                  << " bytes=" << wholeBytes << " write_ms=" << wholeWriteMs
                  << " read_ms=" << wholeReadMs
                  << " gzip9_bytes=" << wholeGzipBytes
                  << " gzip9_ms=" << wholeGzipMs
                  << " gunzip_ms=" << wholeGunzipMs << "\n";
    }

    // 7. Process RSS after all work (informational peak not available from
    // statm retroactively; diagnostics peaks are reported above).
    json.objectStart("serialization");
    json.integer("nodes", serSnapshot.nodeCount());
    json.integer("canonical_bytes", canonical.size());
    json.number("serialize_ms", serializeMs);
    json.number("parse_ms", parseMs);
    json.number("serialize_mb_s", canonicalMb / (serializeMs / 1000.0));
    json.number("parse_mb_s", canonicalMb / (parseMs / 1000.0));
    json.endObject();
    json.arrayStart("gzip");
    for (const std::string& row : gzipRows) {
        // Emit preformatted CSV rows as JSON objects via parsing fields.
        std::vector<std::string> fields;
        std::stringstream ss(row);
        std::string field;
        while (std::getline(ss, field, ',')) fields.push_back(field);
        if (fields.size() != 11u) continue;
        json.rawObjectStart();
        json.string("dataset", fields[0]);
        json.integer("level", std::stoull(fields[1]));
        json.integer("buffer_bytes", std::stoull(fields[2]));
        json.integer("original_bytes", std::stoull(fields[3]));
        json.integer("compressed_bytes", std::stoull(fields[4]));
        json.number("ratio", std::stod(fields[5]));
        json.number("compress_ms", std::stod(fields[6]));
        json.number("compress_mb_s", std::stod(fields[7]));
        json.number("decompress_ms", std::stod(fields[8]));
        json.number("decompress_mb_s", std::stod(fields[9]));
        json.integer("exact", std::stoull(fields[10]));
        json.rawObjectEnd();
    }
    json.arrayEnd();
    json.objectStart("pager_save_scaling");
    json.out << saveScaling.str().substr(1, saveScaling.str().size() - 2);
    json.first = false;
    json.endObject();
    json.objectStart("pager_load_scaling");
    json.out << loadScaling.str().substr(1, loadScaling.str().size() - 2);
    json.first = false;
    json.endObject();
    json.objectStart("whole_tree_baseline");
    json.integer("live_nodes", wholeLiveNodes);
    json.integer("raw_bytes", wholeBytes);
    json.number("write_ms", wholeWriteMs);
    json.number("read_ms", wholeReadMs);
    json.integer("gzip9_bytes", wholeGzipBytes);
    json.number("gzip9_ms", wholeGzipMs);
    json.number("gunzip_ms", wholeGunzipMs);
    json.endObject();
    json.integer("rss_bytes_end", processRssBytes());
    json.integer("peak_rss_bytes", processPeakRssBytes());
    json.endObject();

    const std::string jsonPath = outDir + "/benchmark_raw.json";
    std::ofstream jsonOut(jsonPath, std::ios::binary | std::ios::trunc);
    jsonOut << json.str() << "\n";
    std::cout << "JSON written: " << jsonPath << "\n";
    std::filesystem::remove_all(workRoot, ec);
    return 0;
}
