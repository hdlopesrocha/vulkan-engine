#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/octree/residency/ChunkPageOutRefusalReason.hpp"
#include "src/geometry/octree/residency/ChunkQuiescenceRequest.hpp"
#include "src/geometry/octree/residency/ChunkQuiescenceStatus.hpp"

// Explicit external-consumer quiescence boundary. Phase 5 extends the Phase 4
// synchronous acknowledgement with a non-blocking prepare/poll/cancel protocol.
// All methods are invoked without manager metadata locks or Octree::treeMutex
// held. A provider must never synchronously wait for a frame fence, GPU queue,
// worker future or disk operation.
//
// Backward compatibility: the default asynchronous methods delegate to the
// existing acknowledgeQuiescent() implementation, so immediate CPU test gates
// keep working unchanged.
class ChunkExternalConsumerGate {
public:
    virtual ~ChunkExternalConsumerGate() = default;

    // Legacy immediate gate used by controlled CPU tests. A production
    // provider should override beginPageOut/pollPageOut/cancelPageOut below.
    virtual bool acknowledgeQuiescent(const ChunkKey& key,
                                      std::uint64_t generation,
                                      std::string* reason) = 0;

    // Prepare a page-out for request.key. Return Ready/Pending/Refused without
    // blocking. `outTicket` is provider-defined and passed back to poll/cancel.
    // `outRefusal` is optional and lets a provider report a typed refusal such
    // as SceneServedByServer; the manager falls back to
    // ExternalConsumerNotQuiescent when left None.
    virtual ChunkQuiescenceStatus beginPageOut(
        const ChunkQuiescenceRequest& request, std::uint64_t* outTicket,
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) {
        if (outTicket != nullptr) *outTicket = request.requestId;
        const bool ok = acknowledgeQuiescent(request.key, request.generation,
                                             reason);
        if (!ok && outRefusal != nullptr)
            *outRefusal = ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
        return ok ? ChunkQuiescenceStatus::Ready
                  : ChunkQuiescenceStatus::Refused;
    }

    // Poll an outstanding ticket. Default returns Ready immediately for a gate
    // whose beginPageOut() already approved synchronously.
    virtual ChunkQuiescenceStatus pollPageOut(
        std::uint64_t, const ChunkQuiescenceRequest&, std::string*,
        ChunkPageOutRefusalReason* = nullptr) {
        return ChunkQuiescenceStatus::Ready;
    }

    // Cancel an outstanding provider ticket. Must be idempotent and non-blocking.
    virtual void cancelPageOut(std::uint64_t,
                               const ChunkQuiescenceRequest&) {}

    // Notification that the manager successfully detached and finalized the
    // chunk. Non-blocking; use for post-detach invalidation bookkeeping only.
    virtual void onPageOutCommitted(std::uint64_t,
                                    const ChunkQuiescenceRequest&) {}

    // Policy hook for served-scene protection: while true, the manager rejects
    // new page-in requests, page-out processing and maintenance without
    // touching chunks. Default is false (existing CPU tests unaffected).
    virtual bool residencyTransitionsBlocked(
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) const {
        (void)reason;
        (void)outRefusal;
        return false;
    }
};
