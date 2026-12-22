#include "src/core/character/JointType.hpp"

const char* jointTypeName(JointType type) {
    switch (type) {
        case JointType::BallAndSocket: return "ball-and-socket";
        case JointType::Hinge: return "hinge";
        case JointType::Pivot: return "pivot";
        case JointType::Condyloid: return "condyloid";
        case JointType::Saddle: return "saddle";
        case JointType::Gliding: return "gliding";
        case JointType::Vertebral: return "vertebral";
        case JointType::Count: break;
    }
    return "unknown";
}
