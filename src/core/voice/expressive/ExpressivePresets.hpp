#pragma once

#include "src/core/voice/expressive/DeliveryStyle.hpp"
#include "src/core/voice/expressive/ExpressiveEmotion.hpp"
#include "src/core/voice/expressive/ExpressiveParams.hpp"

// Coordinated project-authored parameter tables for emotional intentions and
// delivery styles. Values are bounded engineering presets; they are not
// measurements of human emotion. `blendToNeutral` scales a preset continuously
// from neutral (strength 0) to full preset (strength 1); `combine` merges
// emotion and style without overwriting either dimension.
class ExpressivePresets {
public:
    static ExpressiveParams emotion(ExpressiveEmotion emotion);
    static ExpressiveParams delivery(DeliveryStyle style);
    static ExpressiveParams blendToNeutral(const ExpressiveParams& params,
                                           float strength);
    static ExpressiveParams combine(const ExpressiveParams& a,
                                    const ExpressiveParams& b);
};
