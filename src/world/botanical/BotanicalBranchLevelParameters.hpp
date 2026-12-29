#pragma once

// Per-level branch rules. All lengths/radii are normalized tree-space metrics.
struct BotanicalBranchLevelParameters {
    float length = 0.5f;             // base segment length
    float radiusRatio = 0.45f;       // radius relative to parent
    float taper = 0.9f;              // end/start radius ratio
    float curvature = 0.15f;         // path bend amplitude
    float angleDeg = 45.0f;          // divergence from parent direction
    float angleVariationDeg = 12.0f; // deterministic species/individual spread
    float azimuthJitterDeg = 28.0f;  // angular jitter around axis
    float droop = 0.0f;              // downward bias 0..1
    float attachmentMin = 0.20f;     // attachment fraction along parent
    float attachmentMax = 0.95f;
    float upwardBias = 0.35f;        // gravitropic/orthotropic upward bias
    int children = 2;                // typical children per parent
    float emergenceAge = 0.0f;       // normalized development threshold 0..1
};
