#pragma once

// Per-digit hand parameters. Order in HandParameters::fingers is
// 0=thumb, 1=index, 2=middle, 3=ring, 4=little. Curl values are radians;
// positive curl flexes toward the palm.
struct FingerParameters {
    float lengthScale = 1.0f;
    float thickness = 1.0f;
    float proximalCurl = 0.12f;
    float middleCurl = 0.18f;
    float distalCurl = 0.10f;
    float spreadDeg = 0.0f;

    void sanitize();
};
