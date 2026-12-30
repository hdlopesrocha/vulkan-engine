#pragma once

#include <cstdint>

// Persistent Task 14 cardiac/respiratory/circulation animation controls.
// Rates reuse CharacterAnatomyProfile::heartbeatRateHz and breathingRateHz so
// existing animation/UI controls remain authoritative; this block adds phase
// offsets, amplitude scales, flow speed/pulse controls and LOD/detail.
struct CardiopulmonaryProfile {
    bool cardiacAnimationEnabled = true;
    bool respiratoryAnimationEnabled = true;
    bool circulationFlowEnabled = true;
    float cardiacPhaseOffset = 0.0f;      // turns 0..1
    float respiratoryPhaseOffset = 0.0f;  // turns 0..1
    float cardiacContractionScale = 1.0f; // 0..1.5
    float respiratoryExpansionScale = 1.0f; // 0..1.5
    float valveExcursionScale = 1.0f;     // 0..1.5
    float flowSpeed = 1.0f;               // 0.05..4 cycles/s multiplier
    float flowPulseDensity = 0.65f;       // 0..1 marker density
    float alveolarLod = 1.0f;             // 0.25..1 detail scale

    void sanitize();
    bool valid() const;
    bool operator==(const CardiopulmonaryProfile& other) const;
};
