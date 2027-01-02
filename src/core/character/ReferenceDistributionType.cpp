#include "src/core/character/ReferenceDistributionType.hpp"

#include <cstring>

const char* referenceDistributionTypeKey(ReferenceDistributionType type) {
    switch (type) {
        case ReferenceDistributionType::Normal:
            return "normal";
        case ReferenceDistributionType::Bounded:
            return "bounded";
        case ReferenceDistributionType::EmpiricalQuantile:
            return "empiricalQuantile";
    }
    return "normal";
}

bool referenceDistributionTypeFromKey(const char* key,
                                      ReferenceDistributionType& out) {
    if (!key) return false;
    if (std::strcmp(key, "normal") == 0) {
        out = ReferenceDistributionType::Normal;
        return true;
    }
    if (std::strcmp(key, "bounded") == 0) {
        out = ReferenceDistributionType::Bounded;
        return true;
    }
    if (std::strcmp(key, "empiricalQuantile") == 0) {
        out = ReferenceDistributionType::EmpiricalQuantile;
        return true;
    }
    return false;
}
