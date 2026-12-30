#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/octree/residency/ChunkErrorCode.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"

// Typed failure record carrying key, revision and reason. `Ok` represents
// success; helper factories keep error construction uniform across the
// manifest, store, codec and pager.
struct ChunkError {
    ChunkErrorCode code = ChunkErrorCode::Ok;
    ChunkKey key;
    std::uint64_t revision = 0;
    std::string message;

    bool ok() const { return code == ChunkErrorCode::Ok; }
    explicit operator bool() const { return ok(); }

    static ChunkError success();
    static ChunkError failure(ChunkErrorCode code, const std::string& message,
                              const ChunkKey& key = {},
                              std::uint64_t revision = 0);
    std::string toString() const;
};
