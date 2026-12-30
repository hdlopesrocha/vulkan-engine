#pragma once

#include "src/core/character/BodyTypePreset.hpp"
#include "src/core/character/CharacterRegion.hpp"

// Independent regional fat distribution controls. Fat is layered on top of
// bones/muscles (never a whole-body scale) and modifies the skin silhouette
// through regional thickness helpers. All values are artistic procedural
// approximations for a ~1.75 m adult, not clinical body-fat measurements.
struct FatDistribution {
    float overallBodyFat = 0.16f;   // 0..1 overall adiposity control
    float subcutaneous = 1.0f;      // 0..1 subcutaneous layer multiplier
    float visceral = 0.25f;         // 0..1 intra-abdominal fat
    float facialBuccal = 0.30f;     // cheek/buccal fat pad
    float facialMalar = 0.30f;      // malar/cheekbone pad
    float neck = 0.28f;
    float chest = 0.30f;
    float back = 0.28f;
    float abdominal = 0.40f;
    float flank = 0.30f;
    float hip = 0.30f;
    float gluteal = 0.38f;
    float thigh = 0.30f;
    float arm = 0.24f;
    float calf = 0.24f;
    float aroundJoints = 0.12f;
    float asymmetry = 0.0f;         // -1..1 left/right/upper variation
    // Task 13 superficial/deep adipose distribution and septa controls.
    float deepSubcutaneous = 0.45f;  // fraction of regional fat in deep layer
    float superficialFraction = 0.65f;  // 0..1 superficial-to-deep split
    float septaDensity = 0.50f;      // fibrous septa density 0..1

    void sanitize();
    bool valid() const;
    void applyPreset(BodyTypePreset preset);

    // Regional subcutaneous fat thickness in metres at the skin envelope.
    // Preserves underlying bones/muscles; used by builder/deformer.
    float regionFactor(CharacterRegion region) const;
    float regionThickness(CharacterRegion region) const;
    float sideThickness(CharacterRegion region, bool left) const;
    float superficialThickness(CharacterRegion region, bool left) const;
    float deepThickness(CharacterRegion region, bool left) const;
    float septaDensityFor(CharacterRegion region) const;
    float jointPadThickness() const;
    // Outward radial/box offset applied to fat/skin primitives (metres).
    float silhouetteOffset(CharacterRegion region, bool left) const;
    // Outward abdominal expansion from visceral (and subcutaneous) fat.
    float visceralExpansion() const;

    static const char* fieldDisplayName(const char* fieldKey);
};
