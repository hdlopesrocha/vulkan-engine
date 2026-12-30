#include "src/core/character/ConnectiveTissueClass.hpp"

const char* connectiveTissueClassName(ConnectiveTissueClass type) {
    switch (type) {
        case ConnectiveTissueClass::Tendon: return "tendon";
        case ConnectiveTissueClass::Ligament: return "ligament";
        case ConnectiveTissueClass::Aponeurosis: return "aponeurosis";
        case ConnectiveTissueClass::FasciaSuperficial:
            return "superficial-fascia";
        case ConnectiveTissueClass::FasciaDeep: return "deep-fascia";
        case ConnectiveTissueClass::IntermuscularSeptum:
            return "intermuscular-septum";
        case ConnectiveTissueClass::Retinaculum: return "retinaculum";
        case ConnectiveTissueClass::JointCapsule: return "joint-capsule";
        case ConnectiveTissueClass::TendonSheath: return "tendon-sheath";
        case ConnectiveTissueClass::Count: break;
    }
    return "unknown";
}
