#include "PipelineHash.hpp"

#include <bit>
#include <cstdio>

uint64_t PipelineHash::fnv1a64(const void* data, size_t size, uint64_t seed) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint64_t hash = seed;
    for (size_t i = 0; i < size; ++i) {
        hash ^= static_cast<uint64_t>(bytes[i]);
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t PipelineHash::fnv1a64(const std::vector<uint8_t>& bytes,
                               uint64_t seed) {
    return fnv1a64(bytes.data(), bytes.size(), seed);
}

uint64_t PipelineHash::combine(uint64_t a, uint64_t b) {
    a ^= b + 0x9e3779b97f4a7c15ull + (a << 6) + (a >> 2);
    return a;
}

std::string PipelineHash::hex64(uint64_t value) {
    char buffer[17]{};
    std::snprintf(buffer, sizeof(buffer), "%016llx",
                  static_cast<unsigned long long>(value));
    return std::string(buffer);
}

void PipelineHash::appendU8(std::vector<uint8_t>& out, uint8_t value) {
    out.push_back(value);
}

void PipelineHash::appendU16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xffu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xffu));
}

void PipelineHash::appendU32(std::vector<uint8_t>& out, uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<uint8_t>((value >> shift) & 0xffu));
}

void PipelineHash::appendU64(std::vector<uint8_t>& out, uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8)
        out.push_back(static_cast<uint8_t>((value >> shift) & 0xffu));
}

void PipelineHash::appendI32(std::vector<uint8_t>& out, int32_t value) {
    appendU32(out, static_cast<uint32_t>(value));
}

void PipelineHash::appendF32(std::vector<uint8_t>& out, float value) {
    appendU32(out, std::bit_cast<uint32_t>(value));
}

void PipelineHash::appendBool(std::vector<uint8_t>& out, bool value) {
    appendU8(out, value ? 1u : 0u);
}

void PipelineHash::appendBytes(std::vector<uint8_t>& out, const void* data,
                               size_t size) {
    if (size == 0) return;
    const auto* bytes = static_cast<const uint8_t*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

void PipelineHash::appendString(std::vector<uint8_t>& out,
                                const std::string& value) {
    appendU32(out, static_cast<uint32_t>(value.size()));
    appendBytes(out, value.data(), value.size());
}
