#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// Explicit little-endian byte IO for the durable chunk container and manifest.
// No raw host structs are ever written or read from files.
class ChunkByteIo {
public:
    static void encodeU16(std::uint16_t value, std::uint8_t* out) {
        out[0] = static_cast<std::uint8_t>(value & 0xFFu);
        out[1] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
    }

    static void encodeU32(std::uint32_t value, std::uint8_t* out) {
        out[0] = static_cast<std::uint8_t>(value & 0xFFu);
        out[1] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
        out[2] = static_cast<std::uint8_t>((value >> 16u) & 0xFFu);
        out[3] = static_cast<std::uint8_t>((value >> 24u) & 0xFFu);
    }

    static void encodeU64(std::uint64_t value, std::uint8_t* out) {
        for (int i = 0; i < 8; ++i)
            out[i] = static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu);
    }

    static std::uint32_t decodeU16(const std::uint8_t* data) {
        return static_cast<std::uint32_t>(data[0]) |
               (static_cast<std::uint32_t>(data[1]) << 8u);
    }

    static std::uint32_t decodeU32(const std::uint8_t* data) {
        return static_cast<std::uint32_t>(data[0]) |
               (static_cast<std::uint32_t>(data[1]) << 8u) |
               (static_cast<std::uint32_t>(data[2]) << 16u) |
               (static_cast<std::uint32_t>(data[3]) << 24u);
    }

    static std::uint64_t decodeU64(const std::uint8_t* data) {
        std::uint64_t value = 0;
        for (int i = 0; i < 8; ++i)
            value |= static_cast<std::uint64_t>(data[i]) << (8 * i);
        return value;
    }

    static void putU8(std::vector<std::uint8_t>& out, std::uint8_t value) {
        out.push_back(value);
    }

    static void putU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
        std::uint8_t bytes[2] = {};
        encodeU16(value, bytes);
        out.insert(out.end(), bytes, bytes + 2);
    }

    static void putU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
        std::uint8_t bytes[4] = {};
        encodeU32(value, bytes);
        out.insert(out.end(), bytes, bytes + 4);
    }

    static void putI32(std::vector<std::uint8_t>& out, std::int32_t value) {
        putU32(out, static_cast<std::uint32_t>(value));
    }

    static void putU64(std::vector<std::uint8_t>& out, std::uint64_t value) {
        std::uint8_t bytes[8] = {};
        encodeU64(value, bytes);
        out.insert(out.end(), bytes, bytes + 8);
    }

    static void putF32Bits(std::vector<std::uint8_t>& out, std::uint32_t bits) {
        putU32(out, bits);
    }

    static void putBytes(std::vector<std::uint8_t>& out, const void* data,
                         std::size_t size) {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        out.insert(out.end(), bytes, bytes + size);
    }

    static bool take(const std::uint8_t* data, std::size_t size,
                     std::size_t& offset, void* out, std::size_t bytes) {
        if (offset > size || bytes > size - offset) return false;
        if (bytes > 0 && out != nullptr)
            std::memcpy(out, data + offset, bytes);
        offset += bytes;
        return true;
    }

    static bool getU8(const std::uint8_t* data, std::size_t size,
                      std::size_t& offset, std::uint8_t& value) {
        if (offset > size || size - offset < 1) return false;
        value = data[offset];
        ++offset;
        return true;
    }

    static bool getU16(const std::uint8_t* data, std::size_t size,
                       std::size_t& offset, std::uint16_t& value) {
        if (offset > size || size - offset < 2) return false;
        value = static_cast<std::uint16_t>(decodeU16(data + offset));
        offset += 2;
        return true;
    }

    static bool getU32(const std::uint8_t* data, std::size_t size,
                       std::size_t& offset, std::uint32_t& value) {
        if (offset > size || size - offset < 4) return false;
        value = decodeU32(data + offset);
        offset += 4;
        return true;
    }

    static bool getI32(const std::uint8_t* data, std::size_t size,
                       std::size_t& offset, std::int32_t& value) {
        std::uint32_t raw = 0;
        if (!getU32(data, size, offset, raw)) return false;
        value = static_cast<std::int32_t>(raw);
        return true;
    }

    static bool getU64(const std::uint8_t* data, std::size_t size,
                       std::size_t& offset, std::uint64_t& value) {
        if (offset > size || size - offset < 8) return false;
        value = decodeU64(data + offset);
        offset += 8;
        return true;
    }
};
