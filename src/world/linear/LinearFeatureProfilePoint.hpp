#pragma once

// One arc-length sample of the distinguished road profile layers:
//   terrainElevation  original terrain height at the centreline
//   desiredElevation  smoothed/constraint-influenced target before grade and
//                     cut/fill adaptation
//   adaptedElevation  constructed road surface centreline elevation
//   cutFillMeters     adaptedElevation - terrainElevation
//   grade             longitudinal rise/run at this sample
struct LinearFeatureProfilePoint {
    float distance = 0.0f;
    float terrainElevation = 0.0f;
    float desiredElevation = 0.0f;
    float adaptedElevation = 0.0f;
    float cutFillMeters = 0.0f;
    float grade = 0.0f;
};
