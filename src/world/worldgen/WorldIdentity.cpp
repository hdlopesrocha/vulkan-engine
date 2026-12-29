#include "src/world/worldgen/WorldIdentity.hpp"

#include <iomanip>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/worldgen/WorldGenerationSeed.hpp"

std::uint64_t worldGenerationConfigHash(const WorldGenerationConfig& config) {
    return static_cast<std::uint64_t>(
        documentJsonHash(config.toJson()));
}

WorldIdentity makeWorldIdentity(const WorldGenerationConfig& config) {
    WorldIdentity identity;
    identity.seed = config.genesis.seed;
    identity.algorithmVersion = kWorldGenerationAlgorithmVersion;
    identity.configHash = worldGenerationConfigHash(config);
    std::ostringstream id;
    id << "wg1-" << std::hex << std::setfill('0') << std::setw(16)
       << identity.configHash << "-" << std::setw(8)
       << static_cast<std::uint64_t>(identity.seed);
    identity.id = id.str();
    identity.valid = true;
    return identity;
}
