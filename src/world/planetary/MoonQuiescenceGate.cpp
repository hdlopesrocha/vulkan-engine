#include "src/world/planetary/MoonQuiescenceGate.hpp"

bool MoonQuiescenceGate::acknowledgeQuiescent(const ChunkKey& key,
                                              std::uint64_t generation,
                                              std::string* reason) {
    (void)key;
    (void)generation;
    if (!allowed_) {
        if (reason != nullptr) *reason = "lunar residency transitions disabled";
        return false;
    }
    if (!quiescent_) {
        if (reason != nullptr) *reason = "lunar consumer not quiescent";
        return false;
    }
    ++acknowledged_;
    if (reason != nullptr) reason->clear();
    return true;
}

bool MoonQuiescenceGate::residencyTransitionsBlocked(
    std::string* reason, ChunkPageOutRefusalReason* outRefusal) const {
    if (allowed_) return false;
    if (reason != nullptr) *reason = "lunar residency transitions disabled";
    if (outRefusal != nullptr)
        *outRefusal = ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
    return true;
}
