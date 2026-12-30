#include "src/core/character/MuscleAttachmentType.hpp"

const char* muscleAttachmentTypeName(MuscleAttachmentType type) {
    switch (type) {
        case MuscleAttachmentType::DirectMuscular: return "direct-muscular";
        case MuscleAttachmentType::Tendon: return "tendon";
        case MuscleAttachmentType::Aponeurosis: return "aponeurosis";
        case MuscleAttachmentType::Mixed: return "mixed";
        case MuscleAttachmentType::Count: break;
    }
    return "unknown";
}
