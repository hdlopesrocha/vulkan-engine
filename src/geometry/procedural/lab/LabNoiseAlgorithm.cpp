#include "src/geometry/procedural/lab/LabNoiseAlgorithm.hpp"

const char* labNoiseAlgorithmName(LabNoiseAlgorithm algorithm) {
    switch (algorithm) {
        case LabNoiseAlgorithm::PerlinFbm: return "Perlin fBm";
        case LabNoiseAlgorithm::Voronoi: return "Voronoi Cells";
        case LabNoiseAlgorithm::Wave: return "Periodic Wave";
        default: return "Unknown";
    }
}
