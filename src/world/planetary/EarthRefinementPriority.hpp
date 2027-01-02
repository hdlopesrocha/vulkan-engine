#pragma once

// Deterministic camera-driven Earth refinement priorities, in strict order:
// 1 current camera vicinity, 2 predicted camera trajectory, 3 visible regions
// needing detail, 4 nearby regions for seamless transitions.
enum class EarthRefinementPriority {
    CurrentVicinity = 0,
    PredictedTrajectory = 1,
    VisibleRegion = 2,
    SeamNeighborhood = 3
};

inline const char* earthRefinementPriorityName(EarthRefinementPriority priority) {
    switch (priority) {
        case EarthRefinementPriority::CurrentVicinity: return "current-vicinity";
        case EarthRefinementPriority::PredictedTrajectory: return "predicted-trajectory";
        case EarthRefinementPriority::VisibleRegion: return "visible-region";
        case EarthRefinementPriority::SeamNeighborhood: return "seam-neighborhood";
    }
    return "current-vicinity";
}
