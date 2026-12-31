#pragma once

#include <cstdint>

// Persistent Task 15 digestive process visualization and detail controls.
// The deterministic process animation is illustrative (not a physiological
// fluid/biochemistry simulation); stages can be paused, reset, speed-scaled
// or individually disabled and the internal mucosal/villous detail LOD is
// scaled independently.
struct DigestiveProfile {
    bool processAnimationEnabled = true;
    bool oralStageEnabled = true;
    bool esophagealStageEnabled = true;
    bool gastricStageEnabled = true;
    bool intestinalStageEnabled = true;
    bool colonicStageEnabled = true;
    bool biliaryStageEnabled = true;
    float processSpeed = 1.0f;   // 0.05..4 multiplier
    float processPhase = 0.0f;   // turns 0..1
    float detailLod = 1.0f;      // 0.25..1 mucosal/villous detail
    float distensionScale = 1.0f; // 0.5..1.5 stomach/colon distension

    void sanitize();
    bool valid() const;
    bool operator==(const DigestiveProfile& other) const;
};
