#include "src/world/hydrology/HydrologyFlowAlgorithm.hpp"

#include <cstring>

const char* hydrologyFlowAlgorithmName(HydrologyFlowAlgorithm value) {
    switch (value) {
        case HydrologyFlowAlgorithm::D8: return "d8";
        case HydrologyFlowAlgorithm::Mfd: return "mfd";
        case HydrologyFlowAlgorithm::Count:
        default: return "d8";
    }
}

bool hydrologyFlowAlgorithmFromName(const char* name,
                                    HydrologyFlowAlgorithm& out) {
    if (name == nullptr) return false;
    if (std::strcmp(name, "d8") == 0 ||
        std::strcmp(name, "D8") == 0) {
        out = HydrologyFlowAlgorithm::D8;
        return true;
    }
    if (std::strcmp(name, "mfd") == 0 ||
        std::strcmp(name, "MFD") == 0 ||
        std::strcmp(name, "multiple-flow-direction") == 0) {
        out = HydrologyFlowAlgorithm::Mfd;
        return true;
    }
    return false;
}
