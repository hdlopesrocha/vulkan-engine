#include "src/world/civilizations/BuildingSeedSubstream.hpp"

uint64_t BuildingSeedSubstream::nameHash(const std::string& name) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : name) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ull;
    }
    h ^= 0xffull;
    h *= 1099511628211ull;
    return h;
}

uint64_t BuildingSeedSubstream::combine(uint64_t rootSeed, uint64_t substreamId) {
    return ArchitecturalVariation::mix(rootSeed, substreamId);
}

uint64_t BuildingSeedSubstream::derive(uint64_t rootSeed,
                                       const std::string& substream) {
    return combine(rootSeed, nameHash(substream));
}

ArchitecturalVariation BuildingSeedSubstream::variation(uint64_t rootSeed,
                                                        const std::string& substream) {
    return ArchitecturalVariation(derive(rootSeed, substream), 0ull);
}

uint64_t BuildingSeedSubstream::contentHash(const void* data, size_t size,
                                            uint64_t seed) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    uint64_t h = seed;
    for (size_t i = 0; i < size; ++i) {
        h ^= static_cast<uint64_t>(bytes[i]);
        h *= 1099511628211ull;
    }
    return h;
}
