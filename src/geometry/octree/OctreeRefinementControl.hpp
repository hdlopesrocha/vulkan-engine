#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

class MemoryBudgetController;

// Per-apply octree refinement admission control shared by the recursive
// worker tasks. Tracks max new node allocations allowed for this apply and
// cooperative cancellation; when the allowance is exhausted or cancellation is
// requested, cells stop descending and keep existing subtrees untouched.
struct OctreeRefinementControl {
    MemoryBudgetController* controller = nullptr;
    std::atomic<std::uint64_t> remainingNewNodes{
        std::numeric_limits<std::uint64_t>::max()};
    std::atomic<bool> reduced{false};
    std::atomic<bool> budgetStopped{false};
    const std::atomic<bool>* cancelFlag = nullptr;
    double detailScale = 1.0;

    bool cancelled() const {
        return cancelFlag != nullptr &&
               cancelFlag->load(std::memory_order_acquire);
    }

    bool tryAcquireNode() {
        if (cancelled()) return false;
        std::uint64_t current =
            remainingNewNodes.load(std::memory_order_relaxed);
        for (;;) {
            if (current == 0) {
                budgetStopped.store(true, std::memory_order_release);
                reduced.store(true, std::memory_order_release);
                return false;
            }
            const std::uint64_t next =
                current == std::numeric_limits<std::uint64_t>::max()
                    ? current
                    : current - 1;
            if (remainingNewNodes.compare_exchange_weak(
                    current, next, std::memory_order_relaxed)) {
                return true;
            }
        }
    }

    void noteReduced() { reduced.store(true, std::memory_order_release); }
};
