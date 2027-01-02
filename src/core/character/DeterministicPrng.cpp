#include "src/core/character/DeterministicPrng.hpp"

namespace {

uint64_t splitMix64(uint64_t& state) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30u)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27u)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31u);
}

uint64_t rotateLeft(uint64_t value, int shift) {
    return (value << shift) | (value >> (64 - shift));
}

uint64_t xoshiro256StarStar(uint64_t (&s)[4]) {
    const uint64_t result = rotateLeft(s[1] * 5ull, 7) * 9ull;
    const uint64_t t = s[1] << 17u;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotateLeft(s[3], 45);
    return result;
}

}  // namespace

DeterministicPrng::DeterministicPrng(uint64_t seed) {
    uint64_t state = seed;
    for (uint64_t& word : state_) word = splitMix64(state);
}

uint64_t DeterministicPrng::nextUInt64() {
    return xoshiro256StarStar(state_);
}

double DeterministicPrng::nextUniform() {
    constexpr double kTwoTo53 = 9007199254740992.0;  // 2^53
    return (static_cast<double>(nextUInt64() >> 11u) + 0.5) / kTwoTo53;
}

uint64_t DeterministicPrng::mixSeed(uint64_t base, uint64_t salt) {
    uint64_t state =
        base ^ (salt * 0x9e3779b97f4a7c15ull) ^ 0x243f6a8885a308d3ull;
    return splitMix64(state);
}
