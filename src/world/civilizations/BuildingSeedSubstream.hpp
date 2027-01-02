#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "src/world/civilizations/ArchitecturalVariation.hpp"

// Deterministic named substream derivation for building programs. Derivation
// is pure (no global state) and order-independent: the same root seed and
// substream name always produce the same stream seed, independent of which
// other substreams were requested. Existing generators keep their exact seed
// behaviour because adapters pass the request seed unchanged.
class BuildingSeedSubstream {
public:
    static uint64_t nameHash(const std::string& name);
    static uint64_t derive(uint64_t rootSeed, const std::string& substream);
    static uint64_t combine(uint64_t rootSeed, uint64_t substreamId);
    static ArchitecturalVariation variation(uint64_t rootSeed,
                                            const std::string& substream);
    static uint64_t contentHash(const void* data, size_t size,
                                uint64_t seed = 1469598103934665603ull);
};
