#include "src/geometry/procedural/ProceduralCoordinateSpace.hpp"

const char* proceduralCoordinateSpaceName(ProceduralCoordinateSpace space) {
    switch (space) {
        case ProceduralCoordinateSpace::World: return "World (continuous 3D)";
        case ProceduralCoordinateSpace::Local: return "Local (material frame)";
        default: return "Unknown";
    }
}
