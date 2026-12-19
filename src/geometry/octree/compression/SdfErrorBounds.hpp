#pragma once

// Measured error and conservative safety metadata for one representation.
// Distance/error values are in the local normalized region units unless the
// owning document explicitly states otherwise.
struct SdfErrorBounds {
    float maxSdfError = 0.0f;
    float rmsSdfError = 0.0f;
    float normalizedError = 0.0f;
    float surfaceSensitiveError = 0.0f;
    float surfaceDisplacement = 0.0f;
    float normalDeviationDegrees = 0.0f;
    float lipschitzEstimate = 1.0f;
    float conservativeError = 0.0f;
};
