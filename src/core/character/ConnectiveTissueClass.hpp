#pragma once

#include <cstdint>

// Classification of a non-muscular connective tissue structure. Tendons
// connect muscle to bone; ligaments and joint capsules stabilise bones;
// aponeuroses are broad flat muscular tendons; fascia organizes/slides
// compartments; septa separate muscular compartments; retinacula tether and
// redirect tendons across joints; tendon sheaths provide low-friction tunnels.
enum class ConnectiveTissueClass : uint32_t {
    Tendon = 0,
    Ligament,
    Aponeurosis,
    FasciaSuperficial,
    FasciaDeep,
    IntermuscularSeptum,
    Retinaculum,
    JointCapsule,
    TendonSheath,
    Count
};

const char* connectiveTissueClassName(ConnectiveTissueClass type);
