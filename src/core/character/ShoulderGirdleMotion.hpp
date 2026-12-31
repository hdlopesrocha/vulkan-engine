#pragma once

// Task 04 shoulder-girdle motion parameters (degrees). Positive values are
// elevation, protraction, upward scapular rotation, flexion, abduction and
// internal rotation; negative values give the opposite directions.
struct ShoulderGirdleMotion {
    float elevationDeg = 0.0f;
    float protractionDeg = 0.0f;
    float upwardRotationDeg = 0.0f;
    float flexionDeg = 0.0f;
    float abductionDeg = 0.0f;
    float internalRotationDeg = 0.0f;

    bool neutral() const {
        return elevationDeg == 0.0f && protractionDeg == 0.0f &&
               upwardRotationDeg == 0.0f && flexionDeg == 0.0f &&
               abductionDeg == 0.0f && internalRotationDeg == 0.0f;
    }
};
