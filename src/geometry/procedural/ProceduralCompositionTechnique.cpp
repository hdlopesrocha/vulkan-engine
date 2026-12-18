#include "src/geometry/procedural/ProceduralCompositionTechnique.hpp"

const char* proceduralCompositionTechniqueName(
    ProceduralCompositionTechnique technique) {
    switch (technique) {
        case ProceduralCompositionTechnique::Union: return "Union of SDFs";
        case ProceduralCompositionTechnique::Intersection:
            return "Intersection of SDFs";
        case ProceduralCompositionTechnique::SurfaceShift:
            return "Surface Shift";
        default: return "Unknown";
    }
}
