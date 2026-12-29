#pragma once

#include <cstdint>

class MemoryBudgetController;

// Move-only RAII admission reservation. Byte admission is recorded as pending
// at admit() time so concurrent requests observe it; commit() converts it to
// an accounted allocation and cancel() (also the destructor fallback) releases
// the pending reservation without accounting an allocation.
class MemoryReservation {
public:
    MemoryReservation() = default;
    ~MemoryReservation();
    MemoryReservation(const MemoryReservation&) = delete;
    MemoryReservation& operator=(const MemoryReservation&) = delete;
    MemoryReservation(MemoryReservation&& other) noexcept;
    MemoryReservation& operator=(MemoryReservation&& other) noexcept;

    bool active() const { return controller_ != nullptr && id_ != 0; }
    std::uint64_t reservedBytes() const { return reservedBytes_; }
    std::uint64_t id() const { return id_; }

    // Commit the actual allocated/used bytes. `allocatedBytes` may be lower
    // than the reservation (unused slack is released); values above the
    // reservation are clamped to the admitted amount by the controller.
    void commit(std::uint64_t allocatedBytes, std::uint64_t usedBytes = 0);
    void cancel();

private:
    friend class MemoryBudgetController;
    MemoryBudgetController* controller_ = nullptr;
    std::uint64_t id_ = 0;
    std::uint64_t reservedBytes_ = 0;

    void detach();
};
