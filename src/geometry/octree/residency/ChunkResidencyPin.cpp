#include "src/geometry/octree/residency/ChunkResidencyPin.hpp"

#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"

ChunkResidencyPin::ChunkResidencyPin(ChunkResidencyManager& manager,
                                     const ChunkKey& key) {
    if (manager.tryAcquirePin(key, *this)) {
        manager_ = &manager;
        key_ = key;
        valid_ = true;
    }
}

ChunkResidencyPin::~ChunkResidencyPin() { reset(); }

ChunkResidencyPin::ChunkResidencyPin(ChunkResidencyPin&& other) noexcept
    : manager_(other.manager_), key_(other.key_), valid_(other.valid_) {
    other.manager_ = nullptr;
    other.valid_ = false;
}

ChunkResidencyPin& ChunkResidencyPin::operator=(
    ChunkResidencyPin&& other) noexcept {
    if (this == &other) return *this;
    reset();
    manager_ = other.manager_;
    key_ = other.key_;
    valid_ = other.valid_;
    other.manager_ = nullptr;
    other.valid_ = false;
    return *this;
}

void ChunkResidencyPin::reset() {
    if (valid_ && manager_ != nullptr) {
        manager_->releasePin(key_);
    }
    manager_ = nullptr;
    valid_ = false;
}
