#pragma once

#include <cstdint>

// Fixed-capacity bounds for the Task 04 procedural pose layer. Pose data lives
// on the CPU build stack only; no GPU resource or per-animal heap allocation is
// created.
inline constexpr std::uint8_t kWildlifePoseMaxJoints = 80u;
inline constexpr std::uint8_t kWildlifePoseMaxActiveModes = 2u;
inline constexpr std::uint8_t kWildlifePoseMaxEarSides = 2u;
inline constexpr std::uint8_t kWildlifePoseMaxWingSides = 2u;
