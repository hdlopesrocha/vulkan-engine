#pragma once

#include <cstddef>
#include <cstdint>

#include <zlib.h>

// Single CRC32 implementation shared by container header, payload and manifest
// validation. CRC32 detects accidental corruption; it is not a security digest.
class ChunkChecksum {
public:
    static std::uint32_t crc32(const void* data, std::size_t size) {
        if (data == nullptr || size == 0) return 0u;
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        uLong crc = ::crc32(0L, Z_NULL, 0);
        std::size_t offset = 0;
        while (offset < size) {
            const std::size_t remaining = size - offset;
            const uInt chunk = static_cast<uInt>(
                remaining > 0x7FFFFFFFu ? 0x7FFFFFFFu : remaining);
            crc = ::crc32(crc, bytes + offset, chunk);
            offset += chunk;
        }
        return static_cast<std::uint32_t>(crc);
    }
};
