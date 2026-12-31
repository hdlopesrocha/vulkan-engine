// CPU-only benchmark for Phase 6B Task A Morton spatial indexing.
// Measures encode/decode/interval/mapping cost and traversal locality for the
// canonical order and the optional fixed cyclic orders on an identical dense
// 64^3 leaf lattice. Writes raw JSON to <logDir>/morton_benchmark.json.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/morton/ChunkMortonMapping.hpp"
#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/morton/MortonInterval.hpp"
#include "src/geometry/octree/morton/MortonLattice.hpp"
#include "src/geometry/octree/morton/MortonOrder.hpp"
#include "src/geometry/octree/morton/MortonTraversalOrder.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

namespace {

using Clock = std::chrono::steady_clock;

volatile std::uint64_t gSink = 0;

template <typename Fn>
double medianNsPerCall(Fn&& fn, std::uint64_t iterations, int repetitions) {
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(repetitions));
    for (int rep = 0; rep < repetitions; ++rep) {
        const auto start = Clock::now();
        fn();
        const auto end = Clock::now();
        const double ns =
            std::chrono::duration<double, std::nano>(end - start).count();
        if (iterations != 0u) samples.push_back(ns / static_cast<double>(iterations));
    }
    std::sort(samples.begin(), samples.end());
    if (samples.empty()) return 0.0;
    return samples[samples.size() / 2u];
}

struct LocalityStats {
    double meanManhattan = 0.0;
    int maxManhattan = 0;
    double fractionManhattanGt1 = 0.0;
    double meanIndexJump = 0.0;
    std::uint64_t maxIndexJump = 0;
    double fractionIndexJumpGt4096 = 0.0;
    std::uint64_t lineSwitches = 0;
    double fractionLineSwitches = 0.0;
    std::uint64_t pageSwitches = 0;
    double fractionPageSwitches = 0.0;
};

LocalityStats measureLocality(const std::vector<std::uint32_t>& order,
                              const std::vector<glm::i64vec3>& cellsByCanonical,
                              std::uint64_t recordBytes) {
    LocalityStats stats;
    if (order.size() < 2u) return stats;
    std::uint64_t manhattanSum = 0;
    std::uint64_t indexJumpSum = 0;
    std::uint64_t manhattanGt1 = 0;
    std::uint64_t indexGt4096 = 0;
    std::uint64_t prevIndex = order[0];
    glm::i64vec3 prevCell = cellsByCanonical[prevIndex];
    std::uint64_t prevLine = (prevIndex * recordBytes) / 64u;
    std::uint64_t prevPage = (prevIndex * recordBytes) / 4096u;
    for (std::size_t i = 1; i < order.size(); ++i) {
        const std::uint64_t index = order[i];
        const glm::i64vec3 cell = cellsByCanonical[index];
        const std::uint64_t manhattan =
            static_cast<std::uint64_t>(std::llabs(cell.x - prevCell.x) +
                                       std::llabs(cell.y - prevCell.y) +
                                       std::llabs(cell.z - prevCell.z));
        manhattanSum += manhattan;
        if (manhattan > 1u) ++manhattanGt1;
        if (manhattan > static_cast<std::uint64_t>(stats.maxManhattan))
            stats.maxManhattan = static_cast<int>(manhattan);
        const std::uint64_t indexJump =
            index > prevIndex ? index - prevIndex : prevIndex - index;
        indexJumpSum += indexJump;
        if (indexJump > 4096u) ++indexGt4096;
        stats.maxIndexJump = std::max(stats.maxIndexJump, indexJump);
        const std::uint64_t line = (index * recordBytes) / 64u;
        if (line != prevLine) ++stats.lineSwitches;
        const std::uint64_t page = (index * recordBytes) / 4096u;
        if (page != prevPage) ++stats.pageSwitches;
        prevIndex = index;
        prevCell = cell;
        prevLine = line;
        prevPage = page;
    }
    const double count = static_cast<double>(order.size() - 1u);
    stats.meanManhattan = static_cast<double>(manhattanSum) / count;
    stats.fractionManhattanGt1 = static_cast<double>(manhattanGt1) / count;
    stats.meanIndexJump = static_cast<double>(indexJumpSum) / count;
    stats.fractionIndexJumpGt4096 = static_cast<double>(indexGt4096) / count;
    stats.fractionLineSwitches =
        static_cast<double>(stats.lineSwitches) / count;
    stats.fractionPageSwitches =
        static_cast<double>(stats.pageSwitches) / count;
    return stats;
}

std::vector<std::uint32_t> buildOrderTraversal(
    const MortonTraversalOrder& order, std::uint32_t depth,
    const std::vector<glm::i64vec3>& cellsByCanonical) {
    const std::uint64_t count = std::uint64_t{1} << (3u * depth);
    std::vector<std::uint32_t> byOrder(static_cast<std::size_t>(count),
                                       std::numeric_limits<std::uint32_t>::max());
    for (std::uint64_t canonical = 0; canonical < count; ++canonical) {
        MortonCode code;
        if (!MortonCode::tryFromLocal(
                cellsByCanonical[static_cast<std::size_t>(canonical)], depth,
                code))
            return {};
        std::uint64_t ordered = 0;
        if (!order.tryOrderedCode(code, depth, ordered) || ordered >= count)
            return {};
        byOrder[static_cast<std::size_t>(ordered)] =
            static_cast<std::uint32_t>(canonical);
    }
    for (std::uint64_t value : byOrder)
        if (value == std::numeric_limits<std::uint32_t>::max()) return {};
    return byOrder;
}

void writeLocality(std::ostream& out, const LocalityStats& stats) {
    out << "{\n";
    out << "      \"mean_spatial_manhattan\": " << stats.meanManhattan << ",\n";
    out << "      \"max_spatial_manhattan\": " << stats.maxManhattan << ",\n";
    out << "      \"fraction_spatial_jump_gt1\": "
        << stats.fractionManhattanGt1 << ",\n";
    out << "      \"mean_canonical_index_jump\": " << stats.meanIndexJump
        << ",\n";
    out << "      \"max_canonical_index_jump\": " << stats.maxIndexJump
        << ",\n";
    out << "      \"fraction_index_jump_gt4096\": "
        << stats.fractionIndexJumpGt4096 << ",\n";
    out << "      \"cache_line_switches\": " << stats.lineSwitches << ",\n";
    out << "      \"fraction_cache_line_switches\": "
        << stats.fractionLineSwitches << ",\n";
    out << "      \"page_switches\": " << stats.pageSwitches << ",\n";
    out << "      \"fraction_page_switches\": " << stats.fractionPageSwitches
        << "\n";
    out << "    }";
}

} // namespace

int main(int argc, char** argv) {
    const std::string logDir = argc > 1 ? argv[1] : ".";
    constexpr std::uint32_t kDepth = 6;
    constexpr std::uint64_t kSide = std::uint64_t{1} << kDepth;
    constexpr std::uint64_t kCells = std::uint64_t{1} << (3u * kDepth);
    constexpr std::uint64_t kRecordBytes = 96u;
    constexpr int kRepetitions = 5;

    std::vector<glm::i64vec3> cellsByCanonical(
        static_cast<std::size_t>(kCells));
    std::vector<MortonCode> codes(static_cast<std::size_t>(kCells));
    for (std::int64_t x = 0; x < static_cast<std::int64_t>(kSide); ++x)
        for (std::int64_t y = 0; y < static_cast<std::int64_t>(kSide); ++y)
            for (std::int64_t z = 0; z < static_cast<std::int64_t>(kSide); ++z) {
                MortonCode code;
                if (!MortonCode::tryFromLocal(glm::i64vec3(x, y, z), kDepth,
                                              code)) {
                    std::cerr << "encode failed\n";
                    return 1;
                }
                const std::uint64_t canonical = code.canonicalCode();
                if (canonical >= kCells) {
                    std::cerr << "canonical code out of range\n";
                    return 1;
                }
                cellsByCanonical[static_cast<std::size_t>(canonical)] =
                    glm::i64vec3(x, y, z);
                codes[static_cast<std::size_t>(canonical)] = code;
            }

    const MortonTraversalOrder canonical = MortonTraversalOrder::canonical();
    const MortonTraversalOrder cyclic = MortonTraversalOrder::cyclicDepth();
    const MortonTraversalOrder gray = MortonTraversalOrder::cyclicGrayCode();
    const std::vector<std::uint32_t> canonicalOrder =
        buildOrderTraversal(canonical, kDepth, cellsByCanonical);
    const std::vector<std::uint32_t> cyclicOrder =
        buildOrderTraversal(cyclic, kDepth, cellsByCanonical);
    const std::vector<std::uint32_t> grayOrder =
        buildOrderTraversal(gray, kDepth, cellsByCanonical);
    if (canonicalOrder.empty() || cyclicOrder.empty() || grayOrder.empty()) {
        std::cerr << "traversal order construction failed\n";
        return 1;
    }

    const LocalityStats canonicalLocality =
        measureLocality(canonicalOrder, cellsByCanonical, kRecordBytes);
    const LocalityStats cyclicLocality =
        measureLocality(cyclicOrder, cellsByCanonical, kRecordBytes);
    const LocalityStats grayLocality =
        measureLocality(grayOrder, cellsByCanonical, kRecordBytes);

    // Encode/decode benchmarks on the 64^3 dense lattice.
    const double encodeNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < cellsByCanonical.size(); ++i) {
                MortonCode code;
                if (MortonCode::tryFromLocal(
                        cellsByCanonical[i], kDepth, code))
                    sink += code.canonicalCode();
            }
            gSink = sink;
        },
        kCells, kRepetitions);
    const double decodeNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (const MortonCode& code : codes) {
                glm::i64vec3 local(0);
                if (code.tryLocal(local))
                    sink += static_cast<std::uint64_t>(
                        local.x + local.y + local.z);
            }
            gSink = sink;
        },
        kCells, kRepetitions);

    constexpr std::size_t kOrderedSamples = 65536u;
    const double orderedCanonicalNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < kOrderedSamples; ++i) {
                std::uint64_t ordered = 0;
                if (canonical.tryOrderedCode(codes[i], kDepth, ordered))
                    sink += ordered;
            }
            gSink = sink;
        },
        kOrderedSamples, kRepetitions);
    const double orderedCyclicNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < kOrderedSamples; ++i) {
                std::uint64_t ordered = 0;
                if (cyclic.tryOrderedCode(codes[i], kDepth, ordered))
                    sink += ordered;
            }
            gSink = sink;
        },
        kOrderedSamples, kRepetitions);
    const double orderedGrayNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < kOrderedSamples; ++i) {
                std::uint64_t ordered = 0;
                if (gray.tryOrderedCode(codes[i], kDepth, ordered))
                    sink += ordered;
            }
            gSink = sink;
        },
        kOrderedSamples, kRepetitions);

    MortonInterval intervalSink;
    const double intervalCanonicalNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < kOrderedSamples; ++i) {
                MortonInterval interval;
                if (canonical.tryInterval(codes[i], kDepth, interval))
                    sink += interval.count();
            }
            gSink = sink;
        },
        kOrderedSamples, kRepetitions);
    const double intervalCyclicNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < kOrderedSamples; ++i) {
                MortonInterval interval;
                if (cyclic.tryInterval(codes[i], kDepth, interval))
                    sink += interval.count();
            }
            gSink = sink;
        },
        kOrderedSamples, kRepetitions);
    const double intervalGrayNs = medianNsPerCall(
        [&]() {
            std::uint64_t sink = 0;
            for (std::size_t i = 0; i < kOrderedSamples; ++i) {
                MortonInterval interval;
                if (gray.tryInterval(codes[i], kDepth, interval))
                    sink += interval.count();
            }
            gSink = sink;
        },
        kOrderedSamples, kRepetitions);
    intervalSink = MortonInterval::fromInclusive(1u, 2u);
    (void)intervalSink;

    // World lattice cube encode cost on 4096 aligned leaf cells.
    constexpr std::size_t kLatticeSamples = 4096u;
    std::optional<MortonLattice> lattice =
        MortonLattice::create(glm::vec3(-8.0f), 16.0f, 29u);
    double latticeEncodeNs = 0.0;
    // Build within the supported 21-level lattice limit.
    lattice = MortonLattice::create(glm::vec3(-8.0f), 16.0f, 9u);
    if (lattice.has_value()) {
        std::vector<glm::vec3> cubeMins;
        cubeMins.reserve(kLatticeSamples);
        const float edge = 16.0f / 512.0f;
        for (std::size_t i = 0; i < kLatticeSamples; ++i) {
            const std::size_t gx = i % 16u;
            const std::size_t gy = (i / 16u) % 16u;
            const std::size_t gz = (i / 256u) % 16u;
            cubeMins.push_back(glm::vec3(
                -8.0f + static_cast<float>(gx) * edge,
                -8.0f + static_cast<float>(gy) * edge,
                -8.0f + static_cast<float>(gz) * edge));
        }
        latticeEncodeNs = medianNsPerCall(
            [&]() {
                std::uint64_t sink = 0;
                for (const glm::vec3& min : cubeMins) {
                    MortonCode code;
                    if (lattice->tryEncodeCube(min, edge, code))
                        sink += code.canonicalCode();
                }
                gSink = sink;
            },
            kLatticeSamples, kRepetitions);
    }

    // ChunkKey/manifest mapping encode/decode cost.
    ChunkStoreManifest::Spec spec;
    spec.worldId = "morton-benchmark-world";
    spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
    spec.latticeOrigin = glm::vec3(0.0f);
    spec.chunkSize = 8.0f;
    spec.hierarchyPolicy =
        ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
    spec.rootMin = glm::vec3(-16384.0f);
    spec.rootLength = 32768.0f;
    spec.layers = {{1u, "Terrain", 0u}};
    const ChunkStoreManifest manifest = ChunkStoreManifest::create(spec);
    const std::optional<ChunkMortonMapping> mapping =
        ChunkMortonMapping::create(manifest);
    double mappingEncodeNs = 0.0;
    double mappingDecodeNs = 0.0;
    if (mapping.has_value()) {
        std::vector<ChunkKey> keys;
        std::vector<MortonCode> keyCodes;
        keys.reserve(4096);
        keyCodes.reserve(4096);
        for (int i = 0; i < 4096; ++i) {
            ChunkKey key;
            key.worldIdHash = manifest.worldIdHash();
            key.layerId = 1u;
            key.gridX = (i % 16) - 8;
            key.gridY = ((i / 16) % 16) - 8;
            key.gridZ = ((i / 256) % 16) - 8;
            key.chunkLevel = static_cast<std::uint32_t>(i % 13);
            keys.push_back(key);
            MortonCode code;
            if (mapping->tryEncodeKey(key, code)) keyCodes.push_back(code);
        }
        mappingEncodeNs = medianNsPerCall(
            [&]() {
                std::uint64_t sink = 0;
                for (const ChunkKey& key : keys) {
                    MortonCode code;
                    if (mapping->tryEncodeKey(key, code))
                        sink += code.canonicalCode();
                }
                gSink = sink;
            },
            keys.size(), kRepetitions);
        mappingDecodeNs = medianNsPerCall(
            [&]() {
                std::uint64_t sink = 0;
                for (const MortonCode& code : keyCodes) {
                    ChunkKey key;
                    if (mapping->tryDecodeKey(code, 1u, key))
                        sink += key.stableHash();
                }
                gSink = sink;
            },
            keyCodes.size(), kRepetitions);
    }

    const std::string jsonPath = logDir + "/morton_benchmark.json";
    std::ofstream out(jsonPath);
    if (!out) {
        std::cerr << "cannot write " << jsonPath << "\n";
        return 1;
    }
    out << std::setprecision(9);
    out << "{\n";
    out << "  \"benchmark\": \"morton_spatial_index_task_a\",\n";
    out << "  \"depth\": " << kDepth << ",\n";
    out << "  \"cells\": " << kCells << ",\n";
    out << "  \"record_bytes_model\": " << kRecordBytes << ",\n";
    out << "  \"timing_repetitions\": " << kRepetitions << ",\n";
    out << "  \"encode_depth6_ns_per_op\": " << encodeNs << ",\n";
    out << "  \"decode_depth6_ns_per_op\": " << decodeNs << ",\n";
    out << "  \"ordered_code_canonical_ns_per_op\": " << orderedCanonicalNs
        << ",\n";
    out << "  \"ordered_code_cyclic_depth_ns_per_op\": " << orderedCyclicNs
        << ",\n";
    out << "  \"ordered_code_cyclic_gray_ns_per_op\": " << orderedGrayNs
        << ",\n";
    out << "  \"interval_canonical_ns_per_op\": " << intervalCanonicalNs
        << ",\n";
    out << "  \"interval_cyclic_depth_ns_per_op\": " << intervalCyclicNs
        << ",\n";
    out << "  \"interval_cyclic_gray_ns_per_op\": " << intervalGrayNs << ",\n";
    out << "  \"lattice_encode_cube_ns_per_op\": " << latticeEncodeNs << ",\n";
    out << "  \"mapping_encode_key_ns_per_op\": " << mappingEncodeNs << ",\n";
    out << "  \"mapping_decode_key_ns_per_op\": " << mappingDecodeNs << ",\n";
    out << "  \"locality\": {\n";
    out << "    \"canonical\": ";
    writeLocality(out, canonicalLocality);
    out << ",\n    \"cyclic_depth\": ";
    writeLocality(out, cyclicLocality);
    out << ",\n    \"cyclic_gray\": ";
    writeLocality(out, grayLocality);
    out << "\n  }\n";
    out << "}\n";
    out.close();

    std::cout << std::setprecision(6);
    std::cout << "cells=" << kCells << " depth=" << kDepth << "\n";
    std::cout << "encode_ns=" << encodeNs << " decode_ns=" << decodeNs
              << "\n";
    std::cout << "ordered_code_ns canonical=" << orderedCanonicalNs
              << " cyclic_depth=" << orderedCyclicNs
              << " cyclic_gray=" << orderedGrayNs << "\n";
    std::cout << "interval_ns canonical=" << intervalCanonicalNs
              << " cyclic_depth=" << intervalCyclicNs
              << " cyclic_gray=" << intervalGrayNs << "\n";
    std::cout << "lattice_encode_cube_ns=" << latticeEncodeNs
              << " mapping_encode_key_ns=" << mappingEncodeNs
              << " mapping_decode_key_ns=" << mappingDecodeNs << "\n";
    const auto printLoc = [](const char* name, const LocalityStats& s) {
        std::cout << "locality " << name
                  << " mean_manhattan=" << s.meanManhattan
                  << " max_manhattan=" << s.maxManhattan
                  << " frac_gt1=" << s.fractionManhattanGt1
                  << " mean_index_jump=" << s.meanIndexJump
                  << " max_index_jump=" << s.maxIndexJump
                  << " line_switches=" << s.lineSwitches
                  << " page_switches=" << s.pageSwitches << "\n";
    };
    printLoc("canonical", canonicalLocality);
    printLoc("cyclic_depth", cyclicLocality);
    printLoc("cyclic_gray", grayLocality);
    std::cout << "json=" << jsonPath << "\n";
    return 0;
}
