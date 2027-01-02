#include "src/core/character/ReferenceCoverageStatus.hpp"

#include <cstring>

const char* referenceCoverageStatusKey(ReferenceCoverageStatus status) {
    switch (status) {
        case ReferenceCoverageStatus::Measured:
            return "measured";
        case ReferenceCoverageStatus::Derived:
            return "derived";
        case ReferenceCoverageStatus::Fallback:
            return "fallback";
        case ReferenceCoverageStatus::Unsupported:
            return "unsupported";
    }
    return "unsupported";
}

bool referenceCoverageStatusFromKey(const char* key,
                                    ReferenceCoverageStatus& out) {
    if (!key) return false;
    if (std::strcmp(key, "measured") == 0) {
        out = ReferenceCoverageStatus::Measured;
        return true;
    }
    if (std::strcmp(key, "derived") == 0) {
        out = ReferenceCoverageStatus::Derived;
        return true;
    }
    if (std::strcmp(key, "fallback") == 0) {
        out = ReferenceCoverageStatus::Fallback;
        return true;
    }
    if (std::strcmp(key, "unsupported") == 0) {
        out = ReferenceCoverageStatus::Unsupported;
        return true;
    }
    return false;
}
