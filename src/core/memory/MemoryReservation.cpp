#include "src/core/memory/MemoryReservation.hpp"

#include "src/core/memory/MemoryBudgetController.hpp"

MemoryReservation::~MemoryReservation() {
    cancel();
}

MemoryReservation::MemoryReservation(MemoryReservation&& other) noexcept
    : controller_(other.controller_),
      id_(other.id_),
      reservedBytes_(other.reservedBytes_) {
    other.detach();
}

MemoryReservation& MemoryReservation::operator=(
    MemoryReservation&& other) noexcept {
    if (this == &other) return *this;
    cancel();
    controller_ = other.controller_;
    id_ = other.id_;
    reservedBytes_ = other.reservedBytes_;
    other.detach();
    return *this;
}

void MemoryReservation::detach() {
    controller_ = nullptr;
    id_ = 0;
    reservedBytes_ = 0;
}

void MemoryReservation::commit(std::uint64_t allocatedBytes,
                              std::uint64_t usedBytes) {
    if (!active()) return;
    MemoryBudgetController* controller = controller_;
    const std::uint64_t id = id_;
    detach();
    controller->commitReservation(id, allocatedBytes, usedBytes);
}

void MemoryReservation::cancel() {
    if (!active()) return;
    MemoryBudgetController* controller = controller_;
    const std::uint64_t id = id_;
    detach();
    controller->cancelReservation(id);
}
