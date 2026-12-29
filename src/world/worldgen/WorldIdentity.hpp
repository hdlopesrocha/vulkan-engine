#pragma once

#include <cstdint>
#include <string>

#include "src/world/worldgen/WorldGenerationConfig.hpp"

// Deterministic world identity derived from seed, normalized configuration and
// generation algorithm version. Same identity + compatible algorithm versions
// reproduce the same generated world.
struct WorldIdentity {
    bool valid = false;
    std::string id;
    std::uint32_t seed = 0u;
    std::string algorithmVersion;
    std::uint64_t configHash = 0u;
};

inline constexpr const char* kWorldGenerationAlgorithmVersion =
    "phase11-worldgen-v1";

std::uint64_t worldGenerationConfigHash(const WorldGenerationConfig& config);
WorldIdentity makeWorldIdentity(const WorldGenerationConfig& config);
