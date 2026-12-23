#pragma once

#include "src/core/character/BodyTypePreset.hpp"

// Body morphology and proportions for a ~1.75 m reference human (metres).
// Trunk widths/depths and limb scales are consumed by the anatomy builder;
// muscleVolumeScale/Asymmetry change muscle bellies without scaling bones.
struct BodyProportions {
    float height = 1.75f;            // metres
    float shoulderWidth = 0.41f;     // biacromial breadth
    float chestWidth = 0.30f;        // transverse chest breadth
    float chestDepth = 0.21f;
    float waistWidth = 0.27f;
    float waistDepth = 0.19f;
    float hipWidth = 0.32f;
    float hipDepth = 0.22f;
    float armLengthScale = 1.0f;     // overall arm length multiplier
    float legLengthScale = 1.0f;     // overall leg length multiplier
    float upperArmScale = 1.0f;
    float forearmScale = 1.0f;
    float thighScale = 1.0f;
    float calfScale = 1.0f;
    float muscleVolumeScale = 1.0f;
    float shoulderHeightAsymmetry = 0.0f;  // -1..1, left/right shoulder drop
    float armLengthAsymmetry = 0.0f;       // -1..1, left vs right arm scale
    float legLengthAsymmetry = 0.0f;       // -1..1, left vs right leg scale
    float muscleVolumeAsymmetry = 0.0f;    // -1..1, left vs right muscle scale
    float facialAsymmetry = 0.0f;          // -1..1
    float naturalAsymmetry = 0.0f;         // -1..1 diffuse organic asymmetry
    bool symmetryEditing = false;          // mirror edits when enabled
    BodyTypePreset bodyType = BodyTypePreset::Average;

    void sanitize();
    bool valid() const;
    void applyBodyType(BodyTypePreset preset);

    float legLengthForSide(bool left) const;
    float armLengthForSide(bool left) const;
    float muscleVolumeForSide(bool left) const;
    float shoulderHeightOffsetForSide(bool left) const;
    float heightScaleRelativeToReference() const { return height / 1.75f; }
};
