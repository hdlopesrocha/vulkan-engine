#pragma once

#include <algorithm>

#include "src/core/settings/FoliageLeafType.hpp"

// Optional builder-side leaf-card density tier, used by the card-overdraw
// experiment (T13). The vertex shader already drops the upper card ranks by
// projected size (16/8/4, see shaders/renderer/foliage/Foliage.vert); this
// policy is the complementary CPU-side cap: it never emits the cards above the
// selected rank limit, so they cost no instance buffer bytes and no vertex
// work at any distance.
//
// The default (nearRanks = farRanks = kCardRankCount, distance <= 0) keeps every
// card. That is the pre-LOD output: same card vector, same order, same packed
// atlasCell. An enabled cap drops whole ranks after the card's deterministic
// RNG draws, so the surviving cards are exactly the cards the uncapped build
// would have emitted.
//
// T13 decision: the default stays OFF. The measured win on the default path is
// 0.2-0.3 ms today and the p99 overdraw tail lives in the near crowns, which
// only a build-time rank reduction can thin - that changes the emitted cards,
// so it needs the overdraw CSV + close-crown screenshot gate described in
// README.md ("Runtime card LOD (default) and the T13 decision").
namespace foliage {

struct FoliageCardLod {
    // Ranks kept per cluster at each tier: 16 = every card, 8 = half, 4 =
    // a quarter. Clamped to 1..kCardRankCount by rankLimit().
    int nearRanks = kCardRankCount;
    int farRanks = kCardRankCount;
    // Trunk distance from the build view centre beyond which farRanks applies,
    // in metres. <= 0 disables the distance tier (nearRanks applies everywhere).
    float distance = 0.0f;

    // True when the policy can drop at least one card; the default is off.
    bool enabled() const {
        return std::clamp(nearRanks, 1, kCardRankCount) < kCardRankCount ||
               (distance > 0.0f &&
                std::clamp(farRanks, 1, kCardRankCount) < kCardRankCount);
    }

    // Rank limit for one tree: cards with rank >= the result are not emitted.
    // `distanceFromView` is measured from the centre the LOD was chosen for;
    // an unknown/zero distance keeps the near tier.
    int rankLimit(float distanceFromView) const {
        const bool far = distance > 0.0f && distanceFromView >= distance;
        return std::clamp(far ? farRanks : nearRanks, 1, kCardRankCount);
    }

    bool operator==(const FoliageCardLod&) const = default;
};

} // namespace foliage
