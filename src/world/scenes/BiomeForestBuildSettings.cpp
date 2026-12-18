#include "src/world/scenes/BiomeForestBuildSettings.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "src/world/trees/TreeBiomeFamily.hpp"

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace sceneforest {
namespace {

constexpr std::uint64_t kKiB = 1024ull;
constexpr std::uint64_t kMiB = 1024ull * kKiB;
// The measured shared-card forest peak grows by about 0.53 MiB per tree
// (9.32 GiB for 18,000 trees; docs/handbook/chapters/world/21-vegetation-trees-foliage.tex). 768 KiB keeps
// the guard conservative: octree, staging, cards and the raymarch table are
// all accounted for, with headroom for the transient upload copy.
constexpr std::uint64_t kBytesPerTree = 768ull * kKiB;
// Largest density measured as a complete render on the 8.6 GiB device-local
// budget. Above it the forest is bounded by host memory and the raymarch table,
// not by the card stream, so the authored defaults do not need to go higher.
constexpr size_t kMaxTotalTrees = 15'000;

struct HostMemory {
    std::uint64_t total = 0;
    std::uint64_t available = 0;
};

HostMemory readHostMemory() {
    HostMemory memory;
#if defined(__linux__)
    std::ifstream in("/proc/meminfo");
    std::string key;
    std::uint64_t value = 0;
    std::string unit;
    while (in >> key >> value >> unit) {
        if (key == "MemTotal:") memory.total = value * kKiB;
        else if (key == "MemAvailable:") memory.available = value * kKiB;
        if (memory.total != 0 && memory.available != 0) break;
    }
#endif
#if defined(__unix__) || defined(__APPLE__)
    if (memory.total == 0) {
        const long pages = sysconf(_SC_PHYS_PAGES);
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (pages > 0 && pageSize > 0)
            memory.total = static_cast<std::uint64_t>(pages) *
                           static_cast<std::uint64_t>(pageSize);
    }
    if (memory.available == 0) {
        const long pages = sysconf(_SC_AVPHYS_PAGES);
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (pages > 0 && pageSize > 0)
            memory.available = static_cast<std::uint64_t>(pages) *
                               static_cast<std::uint64_t>(pageSize);
    }
#endif
    if (memory.available == 0) memory.available = memory.total;
    return memory;
}

} // namespace

BuildSettings makeBuildSettings(const foliage::FoliageSettings& foliage) {
    BuildSettings settings;
    settings.foliage = foliage;
    settings.treesPerFamily = 36;

    if (std::getenv("VULKAN_NO_TREES") != nullptr) {
        settings.treesPerFamily = 0;
    } else if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY")) {
        const long value = std::atol(env);
        if (value >= 0)
            settings.treesPerFamily = static_cast<size_t>(value);
    }
    if (const char* env = std::getenv("VULKAN_TREE_MIN_SIZE")) {
        const float value = static_cast<float>(std::atof(env));
        if (value > 0.0f) settings.treeLeafSize = value;
    }
    if (const char* env = std::getenv("VULKAN_TREE_NODES")) {
        const long value = std::atol(env);
        if (value > 0) settings.treeNodeCap = static_cast<int>(value);
    }
    if (const char* env = std::getenv("VULKAN_TREE_CLUSTERS")) {
        const long value = std::atol(env);
        if (value > 0) settings.treeClusterCap = static_cast<int>(value);
    }
    if (const char* env = std::getenv("VULKAN_TREE_FOLIAGE_SIZE")) {
        const float value = static_cast<float>(std::atof(env));
        if (value > 0.0f) settings.treeFoliageSize = value;
    }
    return settings;
}

size_t memorySafeTreesPerFamily(size_t requested) {
    if (requested == 0) return 0;
    if (const char* guard = std::getenv("VULKAN_TREE_MEMORY_GUARD")) {
        if (guard[0] == '0') return requested;
    }

    std::uint64_t budget = 0;
    if (const char* env = std::getenv("VULKAN_TREE_MEMORY_BUDGET_MB")) {
        const long long value = std::atoll(env);
        if (value > 0)
            budget = static_cast<std::uint64_t>(value) * kMiB;
    }

    const HostMemory memory = readHostMemory();
    if (budget == 0 && memory.total != 0) {
        // Keep at most a quarter of physical RAM and half of what is currently
        // available for the forest. The available half matters when the app
        // starts after other large tools are already resident; the total
        // quarter keeps the guard stable when the kernel reports a lot of
        // reclaimable page cache as available.
        budget = std::min(memory.total / 4ull, memory.available / 2ull);
    }
    if (budget == 0) return requested;

    size_t maxTotalTrees = static_cast<size_t>(
        std::min<std::uint64_t>(kMaxTotalTrees, budget / kBytesPerTree));
    // Never round a tiny budget down to "no forest": three instances are still
    // bounded and preserve the nine-layer asset contract.
    maxTotalTrees = std::max(maxTotalTrees, treebiome::kFamilyCount);
    const size_t perFamily = maxTotalTrees / treebiome::kFamilyCount;
    if (perFamily >= requested) return requested;

    std::cout << "[forest] memory guard: requested " << requested
              << " trees/family, capped to " << perFamily
              << " (host total "
              << (memory.total ? memory.total / kMiB : 0)
              << " MiB, available "
              << (memory.available ? memory.available / kMiB : 0)
              << " MiB, budget " << budget / kMiB
              << " MiB at " << (kBytesPerTree / kKiB) << " KiB/tree)"
              << std::endl;
    return perFamily;
}

} // namespace sceneforest
