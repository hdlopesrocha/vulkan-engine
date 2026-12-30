#include "src/geometry/octree/residency/ChunkError.hpp"

#include <sstream>

ChunkError ChunkError::success() {
    return ChunkError();
}

ChunkError ChunkError::failure(ChunkErrorCode code, const std::string& message,
                               const ChunkKey& key, std::uint64_t revision) {
    ChunkError error;
    error.code = code;
    error.key = key;
    error.revision = revision;
    error.message = message;
    return error;
}

std::string ChunkError::toString() const {
    std::ostringstream out;
    out << chunkErrorCodeName(code);
    out << " key{world=" << key.worldIdHash << ",layer=" << key.layerId
        << ",level=" << key.chunkLevel << ",grid=" << key.gridX << ","
        << key.gridY << "," << key.gridZ << "}";
    if (revision != 0) out << " rev=" << revision;
    if (!message.empty()) out << ": " << message;
    return out.str();
}
