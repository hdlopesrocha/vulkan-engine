#include "src/world/linear/LinearFeatureType.hpp"

const char* linearFeatureTypeName(LinearFeatureType type) {
    switch (type) {
        case LinearFeatureType::MainRoad: return "Main Road";
        case LinearFeatureType::SecondaryRoad: return "Secondary Road";
        case LinearFeatureType::RuralRoad: return "Narrow Rural Road";
        case LinearFeatureType::WalkingPath: return "Walking Path";
        case LinearFeatureType::HikingTrail: return "Hiking Trail";
        case LinearFeatureType::DirtTrack: return "Narrow Dirt Track";
        case LinearFeatureType::Count: return "Count";
        default: return "Unknown";
    }
}

bool linearFeatureTypeIsRoad(LinearFeatureType type) {
    return type == LinearFeatureType::MainRoad ||
           type == LinearFeatureType::SecondaryRoad ||
           type == LinearFeatureType::RuralRoad ||
           type == LinearFeatureType::DirtTrack;
}
