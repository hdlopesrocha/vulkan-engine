#pragma once

#include "src/geometry/octree/residency/ChunkKey.hpp"

class ChunkResidencyManager;

// Move-only RAII protection pin: prevents page-out while held. Acquisition
// fails safely when the chunk is missing, Unloading, or the manager is
// shutting down; destruction releases exactly once.
class ChunkResidencyPin {
public:
    ChunkResidencyPin() = default;
    ChunkResidencyPin(ChunkResidencyManager& manager, const ChunkKey& key);
    ~ChunkResidencyPin();

    ChunkResidencyPin(const ChunkResidencyPin&) = delete;
    ChunkResidencyPin& operator=(const ChunkResidencyPin&) = delete;
    ChunkResidencyPin(ChunkResidencyPin&& other) noexcept;
    ChunkResidencyPin& operator=(ChunkResidencyPin&& other) noexcept;

    bool valid() const { return valid_; }
    const ChunkKey& key() const { return key_; }
    void reset();

private:
    friend class ChunkResidencyManager;
    ChunkResidencyManager* manager_ = nullptr;
    ChunkKey key_;
    bool valid_ = false;
};
