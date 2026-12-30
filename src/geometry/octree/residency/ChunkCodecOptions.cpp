#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"

#include <string>

ChunkError ChunkCodecOptions::validate() const {
    if (gzipLevel < 1 || gzipLevel > 9)
        return ChunkError::failure(ChunkErrorCode::InvalidArgument,
                                   "gzip level must be in 1..9");
    if (gzipBufferBytes < 1024u || gzipBufferBytes > 1024u * 1024u)
        return ChunkError::failure(ChunkErrorCode::InvalidArgument,
                                   "gzip buffer size must be in 1 KiB..1 MiB");
    if (maxNodeCount == 0u || maxNodeCount > 0x7FFFFFFFull)
        return ChunkError::failure(ChunkErrorCode::InvalidArgument,
                                   "maxNodeCount is out of range");
    if (maxSnapshotBytes < 48u)
        return ChunkError::failure(ChunkErrorCode::InvalidArgument,
                                   "maxSnapshotBytes is too small");
    if (maxUncompressedBytes < 48u)
        return ChunkError::failure(ChunkErrorCode::InvalidArgument,
                                   "maxUncompressedBytes is too small");
    if (maxStoredBytes < 16u)
        return ChunkError::failure(ChunkErrorCode::InvalidArgument,
                                   "maxStoredBytes is too small");
    return ChunkError::success();
}
