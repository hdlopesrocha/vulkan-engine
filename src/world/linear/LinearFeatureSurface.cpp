#include "src/world/linear/LinearFeatureSurface.hpp"

const char* linearFeatureSurfaceName(LinearFeatureSurface surface) {
    switch (surface) {
        case LinearFeatureSurface::Asphalt: return "Asphalt";
        case LinearFeatureSurface::Gravel: return "Gravel";
        case LinearFeatureSurface::CompactedEarth: return "Compacted Earth";
        case LinearFeatureSurface::Dirt: return "Dirt";
        case LinearFeatureSurface::Stone: return "Stone";
        case LinearFeatureSurface::NaturalTrail: return "Natural Trail";
        case LinearFeatureSurface::Count: return "Count";
        default: return "Unknown";
    }
}
