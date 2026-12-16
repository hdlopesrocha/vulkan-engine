#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

// Deterministic hashing and canonical little-endian serialization helpers for
// pipeline descriptions. Never hash raw Vulkan structures: they contain
// pointers, padding and driver-populated fields.
struct PipelineHash {
    static uint64_t fnv1a64(const void* data, size_t size,
                            uint64_t seed = 14695981039346656037ull);
    static uint64_t fnv1a64(const std::vector<uint8_t>& bytes,
                            uint64_t seed = 14695981039346656037ull);
    static uint64_t combine(uint64_t a, uint64_t b);
    static std::string hex64(uint64_t value);

    static void appendU8(std::vector<uint8_t>& out, uint8_t value);
    static void appendU16(std::vector<uint8_t>& out, uint16_t value);
    static void appendU32(std::vector<uint8_t>& out, uint32_t value);
    static void appendU64(std::vector<uint8_t>& out, uint64_t value);
    static void appendI32(std::vector<uint8_t>& out, int32_t value);
    static void appendF32(std::vector<uint8_t>& out, float value);
    static void appendBool(std::vector<uint8_t>& out, bool value);
    static void appendBytes(std::vector<uint8_t>& out, const void* data,
                            size_t size);
    static void appendString(std::vector<uint8_t>& out,
                             const std::string& value);

    template <typename Enum>
    static void appendEnum(std::vector<uint8_t>& out, Enum value) {
        static_assert(std::is_enum_v<Enum>);
        appendU32(out, static_cast<uint32_t>(value));
    }
};
