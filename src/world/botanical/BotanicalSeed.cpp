#include "src/world/botanical/BotanicalSeed.hpp"

namespace {

std::uint64_t splitMix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

} // namespace

std::uint64_t BotanicalSeed::mix(std::uint64_t value, std::uint64_t stream) {
    return splitMix64(value ^ splitMix64(stream + 0x9e3779b97f4a7c15ull));
}

std::uint64_t BotanicalSeed::hashText(std::string_view text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (const unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ull;
    }
    return hash;
}

std::uint64_t BotanicalSeed::fromIdentity(std::string_view speciesId,
                                          std::string_view instanceId,
                                          std::uint64_t salt) {
    const std::uint64_t a = hashText(speciesId);
    const std::uint64_t b = hashText(instanceId);
    std::uint64_t seed = splitMix64(a ^ (b * 0x9e3779b97f4a7c15ull) ^ salt);
    if (seed == 0u) seed = 0x6a09e667f3bcc909ull;
    return seed;
}

std::uint64_t BotanicalSeed::forLayer(std::uint64_t plantSeed,
                                      BotanicalLayerType layer) {
    const std::uint64_t stream =
        static_cast<std::uint64_t>(layer) + 0x1001ull;
    std::uint64_t seed = mix(plantSeed, stream);
    if (seed == 0u) seed = 0xbb67ae8584caa73bull;
    return seed;
}

int BotanicalSeed::toTreeSeed(std::uint64_t seed) {
    // Existing tree::TreeParameters::seed is a positive 31-bit deterministic
    // stream selector. Folding here keeps the bridge stable across platforms.
    return static_cast<int>(seed & 0x7fffffffull);
}

std::uint32_t BotanicalSeed::toUint32(std::uint64_t seed) {
    const std::uint64_t h = splitMix64(seed);
    return static_cast<std::uint32_t>(h ^ (h >> 32));
}
