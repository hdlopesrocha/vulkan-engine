#include "src/world/history/EvidenceLevel.hpp"

const char* evidenceLevelName(EvidenceLevel level) {
    switch (level) {
        case EvidenceLevel::Documented: return "documented";
        case EvidenceLevel::Archaeological: return "archaeological";
        case EvidenceLevel::Comparative: return "comparative";
        case EvidenceLevel::Plausible: return "plausible";
        case EvidenceLevel::Speculative: return "speculative";
        default: return "unspecified";
    }
}

EvidenceLevel evidenceLevelFromName(const std::string& name) {
    if (name == "documented") return EvidenceLevel::Documented;
    if (name == "archaeological" || name == "archaeology")
        return EvidenceLevel::Archaeological;
    if (name == "comparative") return EvidenceLevel::Comparative;
    if (name == "plausible") return EvidenceLevel::Plausible;
    if (name == "speculative") return EvidenceLevel::Speculative;
    return EvidenceLevel::Unspecified;
}
