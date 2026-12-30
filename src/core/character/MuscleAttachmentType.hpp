#pragma once

#include <cstdint>

// Tissue architecture of a muscle attachment footprint. DirectMuscular means
// short epimysial fibres attach to bone/periosteum without a long free tendon;
// Tendon is a cord/aponeurotic band separated from the contractile belly;
// Aponeurosis is a broad flat sheet; Mixed combines a muscular footprint with
// a tendinous/aponeurotic margin.
enum class MuscleAttachmentType : uint32_t {
    DirectMuscular = 0,
    Tendon,
    Aponeurosis,
    Mixed,
    Count
};

const char* muscleAttachmentTypeName(MuscleAttachmentType type);
