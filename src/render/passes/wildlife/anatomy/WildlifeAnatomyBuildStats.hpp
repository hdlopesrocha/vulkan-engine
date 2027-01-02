#pragma once

#include <array>
#include <cstdint>

// Per-build primitive accounting used by automated anatomy tests and Task 03
// budget/evidence measurements. Counts are primitives (192 B dynamic-SDF body
// records) emitted for the requested LOD after sanitization.
struct WildlifeAnatomyBuildStats {
    std::uint32_t totalPrimitives = 0u;
    std::uint32_t ellipsoids = 0u;
    std::uint32_t capsules = 0u;
    std::uint32_t torso = 0u;
    std::uint32_t neck = 0u;
    std::uint32_t head = 0u;
    std::uint32_t muzzle = 0u;
    std::uint32_t beak = 0u;
    std::uint32_t jaw = 0u;
    std::uint32_t eyes = 0u;
    std::uint32_t ears = 0u;
    std::uint32_t antennae = 0u;
    std::uint32_t tusks = 0u;
    std::uint32_t antlers = 0u;
    std::uint32_t horns = 0u;
    std::uint32_t limbSegments = 0u;
    std::uint32_t feet = 0u;
    std::uint32_t wings = 0u;
    std::uint32_t wingFeathers = 0u;
    std::uint32_t tail = 0u;
    std::uint32_t tailFeathers = 0u;
    std::uint32_t spines = 0u;
    std::uint32_t insect = 0u;
    std::uint32_t skippedInvalid = 0u;
    std::array<std::uint32_t, 3> paletteSlots{{0u, 0u, 0u}};
};
