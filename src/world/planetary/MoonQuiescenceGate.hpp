#pragma once

#include <string>

#include "src/geometry/octree/residency/ChunkExternalConsumerGate.hpp"

// CPU-side external-consumer quiescence provider for the Moon-owned residency
// manager. Lunar chunks are only consumed by CPU queries/tests/raymarch table
// builds in this phase; the gate can be switched off to keep a pinned scene
// view resident while testing refusal/coalescing paths. It never blocks and
// performs no GPU work.
class MoonQuiescenceGate final : public ChunkExternalConsumerGate {
public:
    bool acknowledgeQuiescent(const ChunkKey& key, std::uint64_t generation,
                              std::string* reason) override;

    bool residencyTransitionsBlocked(
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) const override;

    void setTransitionsAllowed(bool allowed) { allowed_ = allowed; }
    bool transitionsAllowed() const { return allowed_; }
    void setQuiescent(bool quiescent) { quiescent_ = quiescent; }
    bool quiescent() const { return quiescent_; }
    std::uint64_t acknowledgedCount() const { return acknowledged_; }

private:
    bool allowed_ = true;
    bool quiescent_ = true;
    std::uint64_t acknowledged_ = 0;
};
