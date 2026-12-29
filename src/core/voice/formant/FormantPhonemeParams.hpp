#pragma once

// Data-driven acoustic target for one phoneme. Values are project-authored
// initial estimates for General American English, intended for listening
// calibration; they are not copied from a third-party synthesizer or dataset.
// Frequencies are in Hz for an unscaled neutral vocal tract; endpoints > 0
// mark a diphthong glide.
struct FormantPhonemeParams {
    float f1 = 500.0f;
    float f2 = 1500.0f;
    float f3 = 2500.0f;
    float f4 = 3500.0f;
    float f1End = 0.0f;
    float f2End = 0.0f;
    float f3End = 0.0f;
    float bw1 = 80.0f;
    float bw2 = 100.0f;
    float bw3 = 140.0f;
    float bw4 = 200.0f;
    float voiced = 1.0f;       // voiced source level
    float noise = 0.0f;        // frication/aspiration noise level
    float noiseCenter = 2500.0f;
    float noiseBandwidth = 1200.0f;
    float amplitude = 1.0f;    // segment envelope scale
    float closure = 0.0f;      // closure fraction of segment for stops
    float burst = 0.0f;        // release burst noise level
    float nasal = 0.0f;        // nasal approximation weight (0..1)
    float durationSeconds = 0.08f;  // initial duration hint (phase 4 replaces)
};
