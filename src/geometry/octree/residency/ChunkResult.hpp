#pragma once

#include <string>

#include "src/geometry/octree/residency/ChunkError.hpp"

// Result wrapper used by synchronous storage/codec entry points. `success`
// and `error.ok()` always agree for values produced by the factories.
struct ChunkResult {
    bool success = false;
    ChunkError error;

    explicit operator bool() const { return success; }

    static ChunkResult ok() {
        ChunkResult result;
        result.success = true;
        result.error = ChunkError::success();
        return result;
    }

    static ChunkResult fail(const ChunkError& error) {
        ChunkResult result;
        result.success = false;
        result.error = error;
        return result;
    }

    static ChunkResult fail(ChunkErrorCode code, const std::string& message,
                            const ChunkKey& key = {},
                            std::uint64_t revision = 0) {
        return fail(ChunkError::failure(code, message, key, revision));
    }
};
