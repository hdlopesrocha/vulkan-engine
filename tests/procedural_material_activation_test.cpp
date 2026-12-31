// Vulkan-free contract tests for procedural tree-brush activation queue,
// generation tokens, base pinning/eviction protection and slot exhaustion.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "src/core/types/BrushIndex.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialActivation.hpp"

namespace {
int g_checks = 0;
int g_failures = 0;
void check(bool condition, const std::string& label,
           const std::string& detail = {}) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s%s%s\n", label.c_str(),
                     detail.empty() ? "" : ": ", detail.c_str());
    }
}
} // namespace

int main() {
    ProceduralMaterialActivation activation(3);
    check(activation.slotCapacity() == 3, "slot capacity configured");
    check(activation.currentGeneration() == 0, "initial generation is zero");

    // Generation queue, dedup, obsolete rejection and ordering.
    activation.beginGeneration(10);
    check(activation.currentGeneration() == 10, "generation begins");
    check(!activation.requestBrush(9, makeProceduralBrush(30)),
          "obsolete generation request rejected");
    check(!activation.requestBrush(0, makeProceduralBrush(30)),
          "zero generation request rejected");
    check(!activation.requestBrush(10, DISCARD_BRUSH_INDEX),
          "invalid brush request rejected");
    const int b30 = makeProceduralBrush(30);
    const int b32 = makeProceduralBrush(32);
    check(activation.requestBrush(10, b30) &&
              activation.requestBrush(10, b30) &&
              activation.requestBrush(10, b32),
          "current generation requests accepted and duplicated safely");
    std::vector<int> out;
    std::string error;
    check(activation.takeRequests(10, out, &error) && out.size() == 2 &&
              out[0] == std::min(b30, b32) &&
              out[1] == std::max(b30, b32),
          "takeRequests returns sorted unique brushes", error);
    check(activation.takeRequests(10, out, &error) && out.empty(),
          "takeRequests drains queued brushes");
    check(activation.requestCurrentBrush(b32), "requestCurrentBrush enqueues");
    activation.beginGeneration(11);
    check(!activation.requestBrush(10, b30),
          "old generation request rejected after scene replacement");
    check(!activation.takeRequests(10, out, &error) && !error.empty(),
          "obsolete generation takeRequests rejected");
    check(activation.takeRequests(11, out, &error) && out.empty(),
          "scene replacement discards previous pending requests");

    // Pin capacity, pin protection against LRU eviction and unpin.
    activation.configureSlots(2);
    activation.beginGeneration(12);
    check(activation.pinBase(26, 12, &error), "pin base 26 succeeds");
    check(activation.pinBase(27, 12, &error), "pin base 27 succeeds");
    check(activation.pinBase(26, 12, &error),
          "duplicate pin for same generation idempotent");
    check(!activation.pinBase(28, 12, &error) && !error.empty(),
          "pin capacity exhaustion reported");
    check(activation.pinnedBaseCount() == 2,
          "failed pin does not exceed pin capacity");
    check(activation.isBasePinned(26) && activation.isBasePinnedBy(26, 12) &&
              !activation.isBasePinned(28),
          "pin ownership queries accurate");
    uint32_t evicted = 0;
    const int slot26 = activation.assignBase(26, &evicted);
    check(slot26 >= 0 && evicted == UINT32_MAX, "assign pinned base 26");
    const int slot27 = activation.assignBase(27, &evicted);
    check(slot27 >= 0 && slot27 != slot26 && evicted == UINT32_MAX,
          "assign pinned base 27 to separate slot");
    evicted = UINT32_MAX;
    check(activation.assignBase(28, &evicted) == -1 &&
              evicted == UINT32_MAX,
          "all-pinned slots reject new base without evicting");
    check(activation.slotForBase(26) == slot26 &&
              activation.slotForBase(27) == slot27 &&
              activation.slotForBase(28) == -1,
          "capacity failure preserves existing pinned mappings");
    activation.unpinGeneration(12);
    check(activation.pinnedBaseCount() == 0, "unpin releases generation pins");
    activation.touchBase(27);
    evicted = UINT32_MAX;
    const int slot28 = activation.assignBase(28, &evicted);
    check(slot28 >= 0, "assign after unpin succeeds");
    check(activation.slotForBase(28) == slot28 &&
              activation.slotForBase(27) == slot27,
          "LRU evicts unpinned base 26 and keeps touched 27");
    check(activation.slotForBase(26) == -1,
          "evicted base mapping cleared");

    // Generation replacement releases pins; obsolete pins rejected.
    activation.beginGeneration(13);
    check(activation.pinnedBaseCount() == 0,
          "scene replacement releases previous generation pins");
    check(!activation.pinBase(26, 12, &error) && !error.empty(),
          "pin for obsolete generation rejected");
    check(activation.pinBase(26, 13, &error), "pin current generation works");
    activation.endGeneration(13);
    check(activation.currentGeneration() == 0 &&
              activation.pinnedBaseCount() == 0,
          "end generation releases pins and clears current token");
    check(!activation.requestCurrentBrush(b30) &&
              !activation.requestBrush(13, b30),
          "requests rejected after generation end");

    // Concurrent worker requests deduplicate safely under mutex queue.
    activation.beginGeneration(14);
    constexpr int kThreads = 4;
    constexpr int kBrushCount = 16;
    std::atomic<int> successful{0};
    std::vector<std::thread> workers;
    for (int t = 0; t < kThreads; ++t) {
        workers.emplace_back([&, t]() {
            for (int i = 0; i < kBrushCount; ++i) {
                const int brush = makeProceduralBrush((t * 7 + i) % 32);
                if (activation.requestBrush(14, brush)) ++successful;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    check(successful.load() == kThreads * kBrushCount,
          "concurrent generation-token requests accepted");
    check(activation.takeRequests(14, out, &error) && !out.empty(),
          "concurrent requests drain deterministically");
    check(std::adjacent_find(out.begin(), out.end()) == out.end(),
          "concurrent requests are deduplicated");
    // Repeated activation reuses a slot; logical recreation preserves pinned
    // ownership for pinned bases.
    activation.configureSlots(3);
    activation.beginGeneration(15);
    check(activation.pinBase(30, 15, &error), "pin base 30 for reuse test");
    const int reuseSlot = activation.assignBase(30);
    check(reuseSlot >= 0 && activation.assignBase(30) == reuseSlot &&
              activation.slotForBase(30) == reuseSlot,
          "repeated activation reuses assigned slot");
    activation.configureSlots(3); // simulate slot-table recreation
    check(activation.isBasePinned(30) &&
              activation.isBasePinnedBy(30, 15),
          "pinned ownership survives logical slot recreation");
    check(activation.assignBase(30) >= 0,
          "pinned base re-establishes a slot after recreation");
    activation.endGeneration(15);

    activation.endGeneration(14);
    activation.clearAll();
    check(activation.currentGeneration() == 0 && activation.slotCapacity() == 0,
          "clearAll resets activation state");

    std::printf("procedural material activation test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
