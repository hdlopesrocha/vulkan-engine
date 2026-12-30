#include "src/geometry/octree/residency/ChunkResidencyLease.hpp"

#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"

ChunkResidencyLease::ChunkResidencyLease(ChunkResidencyManager& manager,
                                         const ChunkKey& key,
                                         bool readerGuard) {
    const bool acquired =
        readerGuard ? manager.tryAcquireReaderGuard(key, *this)
                    : manager.tryAcquireLease(key, *this);
    if (acquired) {
        manager_ = &manager;
        key_ = key;
        readerGuard_ = readerGuard;
        valid_ = true;
    }
}

ChunkResidencyLease::~ChunkResidencyLease() { reset(); }

ChunkResidencyLease::ChunkResidencyLease(
    ChunkResidencyLease&& other) noexcept
    : manager_(other.manager_), key_(other.key_),
      readerGuard_(other.readerGuard_), valid_(other.valid_) {
    other.manager_ = nullptr;
    other.valid_ = false;
}

ChunkResidencyLease& ChunkResidencyLease::operator=(
    ChunkResidencyLease&& other) noexcept {
    if (this == &other) return *this;
    reset();
    manager_ = other.manager_;
    key_ = other.key_;
    readerGuard_ = other.readerGuard_;
    valid_ = other.valid_;
    other.manager_ = nullptr;
    other.valid_ = false;
    return *this;
}

void ChunkResidencyLease::reset() {
    if (valid_ && manager_ != nullptr) {
        manager_->releaseLease(key_, readerGuard_);
    }
    manager_ = nullptr;
    valid_ = false;
}
