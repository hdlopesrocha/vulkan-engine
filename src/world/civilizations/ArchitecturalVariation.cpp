#include "src/world/civilizations/ArchitecturalVariation.hpp"

ArchitecturalVariation::ArchitecturalVariation(uint64_t seed, uint64_t stream)
    : state_(mix(seed, stream)) {}

uint64_t ArchitecturalVariation::mix(uint64_t a, uint64_t b) {
    uint64_t z = a + 0x9E3779B97F4A7C15ull;
    z ^= b + 0xBF58476D1CE4E5B9ull + (z << 6) + (z >> 2);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
uint64_t ArchitecturalVariation::nextU64() {
    state_ += 0x9E3779B97F4A7C15ull;
    uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
float ArchitecturalVariation::unit() {
    return static_cast<float>(nextU64() >> 40) / 16777216.0f;
}
float ArchitecturalVariation::range(float lo, float hi) {
    return lo + (hi - lo) * unit();
}
int ArchitecturalVariation::rangeInt(int lo, int hiInclusive) {
    if (hiInclusive <= lo) return lo;
    return lo + static_cast<int>(nextU64() % static_cast<uint64_t>(hiInclusive - lo + 1));
}
bool ArchitecturalVariation::chance(float probability) {
    return unit() < probability;
}
