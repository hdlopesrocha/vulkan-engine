#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"

// Deterministic versioned binary codec for SdfCompressedOctree. Template ids
// and shared references are preserved; corrupted, cyclic or out-of-range data
// is rejected on load.
class SdfCompressedSerializer {
public:
    static constexpr uint32_t kVersion = 2u;
    static const char* magic() { return "SDFCMP01"; }

    static bool serialize(const SdfCompressedOctree& document,
                          std::vector<uint8_t>& out,
                          std::string* error = nullptr);
    static bool deserialize(const uint8_t* data, size_t size,
                            SdfCompressedOctree& out,
                            std::string* error = nullptr);
    static bool save(const SdfCompressedOctree& document,
                     const std::string& path, std::string* error = nullptr);
    static bool load(SdfCompressedOctree& out, const std::string& path,
                     std::string* error = nullptr);
};
