#pragma once

#include <string>

// Bounded coupling controls for the articulatory-to-acoustic mapping and nasal
// tract branch. Defaults 1.0 enable the full model; values are dimensionless.
struct VocalTractConfig {
    bool enabled = true;
    float tongueCoupling = 1.0f;        // [0, 1.5]
    float lipRoundingCoupling = 1.0f;   // [0, 1.5]
    float nasalCoupling = 1.0f;         // [0, 1.5]
    float noiseCenterCoupling = 1.0f;   // [0, 1.5]
    float bandwidthCoupling = 1.0f;     // [0, 1.5]

    void sanitize();
    bool valid(std::string* error = nullptr) const;
};
