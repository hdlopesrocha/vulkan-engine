#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// Vulkan-free activation and logical cache-slot policy for procedural tree
// brushes. Workers may enqueue plain raw-brush requests for the current scene
// generation through a small mutex; all lifecycle, pin and slot mutations are
// owned by the render/main thread. The class deliberately performs no Vulkan
// calls and is used by ProceduralMaterialGenerator as the shared activation
// queue, active-base pin table and LRU victim policy.
class ProceduralMaterialActivation {
public:
    explicit ProceduralMaterialActivation(std::uint32_t slotCapacity = 0);

    void configureSlots(std::uint32_t slotCapacity);
    void clearAll();

    // Render/main-thread scene generation lifecycle.
    void beginGeneration(std::uint64_t generation);
    void endGeneration(std::uint64_t generation);
    [[nodiscard]] std::uint64_t currentGeneration() const;

    // Thread-safe plain request publication. Requests for obsolete/zero
    // generations are rejected; duplicates for one generation are merged.
    bool requestBrush(std::uint64_t generation, int rawBrush);
    bool requestCurrentBrush(int rawBrush);
    bool takeRequests(std::uint64_t generation, std::vector<int>& out,
                      std::string* error = nullptr);

    // Active procedural-base pins owned by one generation.
    bool pinBase(std::uint32_t base, std::uint64_t generation,
                 std::string* error = nullptr);
    [[nodiscard]] bool isBasePinned(std::uint32_t base) const;
    [[nodiscard]] bool isBasePinnedBy(std::uint32_t base,
                                      std::uint64_t generation) const;
    void unpinGeneration(std::uint64_t generation);
    [[nodiscard]] std::uint32_t pinnedBaseCount() const;
    // Sorted snapshot of bases pinned by one generation (empty if none or
    // obsolete). Used by generator readiness validation.
    [[nodiscard]] std::vector<std::uint32_t> pinnedBasesForGeneration(
        std::uint64_t generation) const;

    // Logical slot table used by ProceduralMaterialGenerator and pure CPU
    // tests. Pinned bases are never selected as LRU eviction victims; when
    // every slot holds a pinned base, assignBase returns -1.
    [[nodiscard]] int slotForBase(std::uint32_t base) const;
    void touchBase(std::uint32_t base);
    int assignBase(std::uint32_t base,
                   std::uint32_t* outEvictedBase = nullptr);
    [[nodiscard]] std::uint32_t slotCapacity() const;

private:
    mutable std::mutex mutex_;
    std::uint64_t currentGeneration_ = 0;
    std::uint64_t nextUse_ = 0;
    std::uint32_t slotCapacity_ = 0;
    std::vector<int> slotBase_;
    std::vector<std::uint64_t> slotLastUse_;
    std::unordered_map<std::uint32_t, int> baseToSlot_;
    std::unordered_map<std::uint32_t, std::uint64_t> pinnedBases_;
    std::set<int> pendingBrushes_;
};
