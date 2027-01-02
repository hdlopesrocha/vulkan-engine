#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <glm/glm.hpp>
#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeAntennaSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeAntlerSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeBeakSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeEarSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeEllipsoidPart.hpp"
#include "src/world/wildlife/anatomy/WildlifeEyeSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeHornSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeInsectBodySpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeJawSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeLimbPairSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeMuzzleSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpineSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeTailSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeGaitProfile.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedChain.hpp"
#include "src/world/wildlife/anatomy/WildlifeTuskSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeWingSpec.hpp"

// Complete data-driven species anatomical definition. The schema is purely
// declarative (normalized L,H,L anatomical coordinates, palette slots and LOD
// masks) and is completely separate from GPU primitive emission: the reusable
// WildlifeAnatomyBuilder consumes it to emit existing 192 B DynamicSdfBodyGpu
// capsule/ellipsoid records. No simulation fields live here.
struct WildlifeSpeciesAnatomy {
    std::string id;
    std::uint32_t revision = 1u;

    // Body plan and head anatomy.
    std::array<WildlifeEllipsoidPart, kWildlifeMaxTorsoParts> torsoParts{};
    std::uint8_t torsoPartCount = 0u;
    WildlifeTaperedChain neck;
    std::array<WildlifeEllipsoidPart, kWildlifeMaxHeadParts> headParts{};
    std::uint8_t headPartCount = 0u;
    WildlifeMuzzleSpec muzzle;
    WildlifeBeakSpec beak;
    WildlifeJawSpec jaw;
    WildlifeEyeSpec eyes;
    WildlifeEarSpec ears;
    WildlifeAntennaSpec antennae;
    WildlifeTuskSpec tusks;
    WildlifeAntlerSpec antlers;
    WildlifeHornSpec horns;

    // Explicit limb topology (each entry is one mirrored pair).
    std::array<WildlifeLimbPairSpec, kWildlifeMaxLimbPairs> limbs{};
    std::uint8_t limbPairCount = 0u;

    // Flight anatomy (folded/extended wing pairs) and tail/appendages.
    std::array<WildlifeWingSpec, kWildlifeMaxWingPairs> wings{};
    std::uint8_t wingPairCount = 0u;
    WildlifeTailSpec tail;
    WildlifeSpineSpec spines;
    WildlifeInsectBodySpec insect;

    // Explicit species gait profile (Task 04). Rest-pose anatomy descriptors
    // above remain unmodified; the procedural pose solver consumes this profile
    // to articulate the schema safely on the CPU.
    WildlifeGaitProfile gait;

    // Approximate static-pose centre of mass in normalized (L,H,L) coordinates
    // (metadata/validation; does not drive simulation).
    glm::vec3 centerOfMass{0.0f, 0.55f, 0.0f};

    // Repair/clamp invalid dimensions, counts, palette slots and LOD masks into
    // a safe bounded definition. Invalid chains/features are disabled rather
    // than emitted malformed.
    void sanitize();

    // Deterministic explicit-field hash of every geometry/material/LOD input.
    // Used by the renderer pose cache so anatomy edits invalidate cached
    // animals without hashing padding bytes or relying on species id alone.
    std::uint64_t contentHash() const;
};
