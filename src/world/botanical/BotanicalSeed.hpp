#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "src/world/botanical/BotanicalLayerType.hpp"

// Deterministic hierarchical seed derivation. Species and instance identity
// are hashed once; layer seeds are derived from the plant seed with a stable
// stream id so editing one layer never shifts another layer's sequence and
// regenerating one plant never changes its neighbours.
class BotanicalSeed {
public:
    static std::uint64_t mix(std::uint64_t value, std::uint64_t stream);
    static std::uint64_t hashText(std::string_view text);
    static std::uint64_t fromIdentity(std::string_view speciesId,
                                      std::string_view instanceId,
                                      std::uint64_t salt = 0u);
    static std::uint64_t forLayer(std::uint64_t plantSeed,
                                  BotanicalLayerType layer);
    static int toTreeSeed(std::uint64_t seed);
    static std::uint32_t toUint32(std::uint64_t seed);
};
