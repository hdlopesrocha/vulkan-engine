#pragma once

#include <cstdint>

// Fixed-capacity bounds for the data-driven wildlife anatomy schema. The
// schema uses fixed arrays so building a species anatomy performs no
// per-primitive heap allocation and every repeated feature (feathers, spines,
// tines, antennae, tail fan, insect stripes) has a hard upper bound.
inline constexpr std::uint8_t kWildlifeLodNearBit = 1u;
inline constexpr std::uint8_t kWildlifeLodMidBit = 2u;
inline constexpr std::uint8_t kWildlifeLodFarBit = 4u;
inline constexpr std::uint8_t kWildlifeLodAll = 7u;

inline constexpr std::uint8_t kWildlifeMaxTorsoParts = 8u;
inline constexpr std::uint8_t kWildlifeMaxHeadParts = 6u;
inline constexpr std::uint8_t kWildlifeMaxChainNodes = 8u;
inline constexpr std::uint8_t kWildlifeMaxLimbPairs = 4u;
inline constexpr std::uint8_t kWildlifeMaxLimbNodes = 5u;
inline constexpr std::uint8_t kWildlifeMaxWingPairs = 2u;
inline constexpr std::uint8_t kWildlifeMaxWingFeathers = 8u;
inline constexpr std::uint8_t kWildlifeMaxAntlerTines = 5u;
inline constexpr std::uint8_t kWildlifeMaxTailFeathers = 9u;
inline constexpr std::uint8_t kWildlifeMaxTailBushyLobes = 3u;
inline constexpr std::uint8_t kWildlifeMaxSpinesNear = 64u;
inline constexpr std::uint8_t kWildlifeMaxSpinesMid = 24u;
inline constexpr std::uint8_t kWildlifeMaxSpinesFar = 8u;
inline constexpr std::uint8_t kWildlifeMaxAntennaSegments = 3u;
inline constexpr std::uint8_t kWildlifeMaxTuskNodes = 3u;
inline constexpr std::uint8_t kWildlifeMaxInsectStripes = 8u;
inline constexpr std::uint8_t kWildlifeMaxFootToes = 5u;
