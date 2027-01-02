#include "src/world/planetary/EarthQuiescenceGate.hpp"

bool EarthQuiescenceGate::acknowledgeQuiescent(const ChunkKey& key,
                                               std::uint64_t generation,
                                               std::string* reason) {
    (void)key;
    (void)generation;
    if (!allowed_) {
        if (reason != nullptr) *reason = "Earth residency transitions disabled";
        return false;
    }
    if (!quiescent_) {
        if (reason != nullptr) *reason = "Earth consumer not quiescent";
        return false;
    }
    ++acknowledged_;
    if (reason != nullptr) reason->clear();
    return true;
}

bool EarthQuiescenceGate::residencyTransitionsBlocked(
    std::string* reason, ChunkPageOutRefusalReason* outRefusal) const {
    if (allowed_) return false;
    if (reason != nullptr) *reason = "Earth residency transitions disabled";
    if (outRefusal != nullptr)
        *outRefusal = ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
    return true;
}
