#include "src/world/linear/LinearFeatureMaterialResolver.hpp"

#include <algorithm>
#include <cstdint>

namespace {

constexpr int kGroundDirt007 = 1;
constexpr int kRoughRock021 = 7;
constexpr int kSand007 = 8;
constexpr int kSand002 = 10;
constexpr int kAsphalt001 = 13;
constexpr int kCanyonRock = 15;
constexpr int kRoughRock006 = 17;
constexpr int kGroundDirt008 = 21;
constexpr int kRoughRock018 = 24;
constexpr int kRoughRock001 = 25;
constexpr int kPebbles005 = 49;
constexpr int kPebbles006 = 50;
constexpr int kDirt006 = 66;
constexpr int kStonePath001 = 75;

std::uint32_t hash32(std::uint64_t value) {
    value ^= value >> 33;
    value *= 0xff51afd7ed558ccdull;
    value ^= value >> 33;
    value *= 0xc4ceb9fe1a85ec53ull;
    value ^= value >> 33;
    return static_cast<std::uint32_t>(value);
}

bool exposedRock(const EnvironmentFieldSample* env) {
    return env != nullptr &&
           (env->geologicalClass == GeologicalClass::ExposedRock ||
            env->rockExposure >= 0.62f);
}

bool sedimentaryOrRock(const EnvironmentFieldSample* env) {
    return env != nullptr &&
           (env->geologicalClass == GeologicalClass::Sedimentary ||
            env->geologicalClass == GeologicalClass::ExposedRock ||
            env->rockExposure >= 0.42f);
}

bool alluvial(const EnvironmentFieldSample* env) {
    return env != nullptr &&
           (env->geologicalClass == GeologicalClass::AlluvialDeposit ||
            env->soilClass == SoilClass::Alluvial);
}

bool sandy(const EnvironmentFieldSample* env) {
    return env != nullptr &&
           (env->geologicalClass == GeologicalClass::Sand ||
            env->soilClass == SoilClass::Sandy);
}

bool gravelly(const EnvironmentFieldSample* env) {
    return env != nullptr &&
           (env->geologicalClass == GeologicalClass::Gravel ||
            env->soilClass == SoilClass::Gravelly);
}

int rockChoice(std::uint64_t seed) {
    const std::uint32_t pick = hash32(seed) % 4u;
    return pick == 0u ? kRoughRock021 : pick == 1u ? kRoughRock006
         : pick == 2u ? kRoughRock018 : kRoughRock001;
}

int stoneChoice(std::uint64_t seed) {
    return kStonePath001 + static_cast<int>(hash32(seed) % 3u);
}

} // namespace

int LinearFeatureMaterialResolver::resolveSurface(
    LinearFeatureSurface surface, const EnvironmentFieldSample* environment,
    std::uint64_t seed) {
    const std::uint32_t pick = hash32(seed) & 1u;
    switch (surface) {
        case LinearFeatureSurface::Asphalt:
            return kAsphalt001;
        case LinearFeatureSurface::Stone:
            return stoneChoice(seed);
        case LinearFeatureSurface::Gravel:
            if (exposedRock(environment)) return kCanyonRock;
            if (sedimentaryOrRock(environment)) return kPebbles005;
            if (gravelly(environment) || alluvial(environment))
                return kPebbles006;
            return pick == 0u ? kPebbles005 : kPebbles006;
        case LinearFeatureSurface::CompactedEarth:
            if (exposedRock(environment)) return rockChoice(seed);
            if (alluvial(environment)) return kGroundDirt007;
            if (sandy(environment)) return kSand002;
            if (gravelly(environment)) return kPebbles006;
            return pick == 0u ? kGroundDirt007 : kDirt006;
        case LinearFeatureSurface::Dirt:
            if (exposedRock(environment)) return rockChoice(seed);
            if (alluvial(environment)) return kGroundDirt007;
            if (sandy(environment)) return kSand007;
            if (gravelly(environment)) return kPebbles005;
            if (sedimentaryOrRock(environment)) return kDirt006;
            return pick == 0u ? kGroundDirt008 : kDirt006;
        case LinearFeatureSurface::NaturalTrail:
            if (exposedRock(environment)) return rockChoice(seed);
            if (alluvial(environment)) return kGroundDirt007;
            if (sandy(environment)) return kSand002;
            if (gravelly(environment)) return kPebbles005;
            if (sedimentaryOrRock(environment)) return kGroundDirt008;
            return pick == 0u ? kGroundDirt008 : kDirt006;
        case LinearFeatureSurface::Count:
        default:
            return kGroundDirt007;
    }
}

int LinearFeatureMaterialResolver::resolveShoulder(
    LinearFeatureSurface surface, const EnvironmentFieldSample* environment,
    std::uint64_t seed) {
    switch (surface) {
        case LinearFeatureSurface::Asphalt:
        case LinearFeatureSurface::Stone:
            return resolveSurface(LinearFeatureSurface::Gravel, environment,
                                  seed);
        case LinearFeatureSurface::Gravel:
            return resolveSurface(LinearFeatureSurface::CompactedEarth,
                                  environment, seed);
        case LinearFeatureSurface::CompactedEarth:
        case LinearFeatureSurface::Dirt:
        case LinearFeatureSurface::NaturalTrail:
        default:
            return resolveSurface(LinearFeatureSurface::Dirt, environment,
                                  seed);
    }
}
