#pragma once

#include "src/geometry/octree/residency/ChunkKey.hpp"

class ChunkResidencyManager;

// Move-only RAII active-user or reader-snapshot lease. A lease can only be
// acquired while the chunk is Resident (not Unloading); it prevents page-out
// and supports nested/concurrent users. Destruction releases exactly once.
class ChunkResidencyLease {
public:
    ChunkResidencyLease() = default;
    ChunkResidencyLease(ChunkResidencyManager& manager, const ChunkKey& key,
                        bool readerGuard = false);
    ~ChunkResidencyLease();

    ChunkResidencyLease(const ChunkResidencyLease&) = delete;
    ChunkResidencyLease& operator=(const ChunkResidencyLease&) = delete;
    ChunkResidencyLease(ChunkResidencyLease&& other) noexcept;
    ChunkResidencyLease& operator=(ChunkResidencyLease&& other) noexcept;

    bool valid() const { return valid_; }
    bool readerGuard() const { return readerGuard_; }
    const ChunkKey& key() const { return key_; }
    void reset();

private:
    friend class ChunkResidencyManager;
    ChunkResidencyManager* manager_ = nullptr;
    ChunkKey key_;
    bool readerGuard_ = false;
    bool valid_ = false;
};
