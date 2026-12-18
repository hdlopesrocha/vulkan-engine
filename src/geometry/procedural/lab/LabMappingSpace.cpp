#include "src/geometry/procedural/lab/LabMappingSpace.hpp"

const char* labMappingSpaceName(LabMappingSpace space) {
    switch (space) {
        case LabMappingSpace::World: return "World Space";
        case LabMappingSpace::Object: return "Object Space";
        default: return "Unknown";
    }
}
