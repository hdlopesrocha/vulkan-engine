#include "src/app/controllers/RendererChunkQuiescenceGate.hpp"

#include <utility>

namespace app {

RendererChunkQuiescenceGate::RendererChunkQuiescenceGate(Callbacks callbacks)
    : callbacks_(std::move(callbacks)) {}

bool RendererChunkQuiescenceGate::acknowledgeQuiescent(
    const ChunkKey&, std::uint64_t, std::string* reason) {
    if (reason != nullptr)
        *reason = "asynchronous renderer gate requires beginPageOut/pollPageOut";
    return false;
}

void RendererChunkQuiescenceGate::recordRefusal(
    std::string* reason, ChunkPageOutRefusalReason* outRefusal,
    ChunkPageOutRefusalReason value, const char* text) {
    if (outRefusal != nullptr) *outRefusal = value;
    if (reason != nullptr) *reason = text != nullptr ? text : "";
}

ChunkQuiescenceStatus RendererChunkQuiescenceGate::evaluate(
    const ChunkQuiescenceRequest& request,
    const std::shared_ptr<Ticket>& ticket, std::string* reason,
    ChunkPageOutRefusalReason* outRefusal) {
    if (outRefusal != nullptr) *outRefusal = ChunkPageOutRefusalReason::None;
    if (reason != nullptr) reason->clear();
    if (callbacks_.sceneServedByServer &&
        callbacks_.sceneServedByServer()) {
        recordRefusal(reason, outRefusal,
                      ChunkPageOutRefusalReason::SceneServedByServer,
                      "scene is currently served by SceneServer");
        return ChunkQuiescenceStatus::Refused;
    }
    if (!callbacks_.isSupportedAndCoordinated ||
        !callbacks_.isSupportedAndCoordinated(request, reason)) {
        recordRefusal(
            reason, outRefusal,
            ChunkPageOutRefusalReason::ExternalConsumerUnavailable,
            reason != nullptr && !reason->empty()
                ? reason->c_str()
                : "chunk/layer is not part of the coordinated active LocalScene");
        return ChunkQuiescenceStatus::Refused;
    }
    if (callbacks_.hasUnsupportedDerivedConsumer) {
        std::string derivedReason;
        if (callbacks_.hasUnsupportedDerivedConsumer(request,
                                                     &derivedReason)) {
            recordRefusal(reason, outRefusal,
                          ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
                          derivedReason.empty()
                              ? "active derived consumer cannot be invalidated"
                              : derivedReason.c_str());
            return ChunkQuiescenceStatus::Refused;
        }
    }
    if (callbacks_.hasWholeTreeOperation &&
        callbacks_.hasWholeTreeOperation()) {
        if (reason != nullptr)
            *reason = "whole-tree save/export/undo operation is active";
        return ChunkQuiescenceStatus::Pending;
    }
    if (callbacks_.hasActiveLayerDispatch &&
        callbacks_.hasActiveLayerDispatch()) {
        if (reason != nullptr)
            *reason = "layer change dispatch/replay is still active";
        return ChunkQuiescenceStatus::Pending;
    }
    if (callbacks_.hasInFlightOlderEpochTableBuild &&
        callbacks_.hasInFlightOlderEpochTableBuild()) {
        if (reason != nullptr)
            *reason = "stale-epoch raymarch table build is still in flight";
        return ChunkQuiescenceStatus::Pending;
    }
    if (callbacks_.hasUnconsumedInvalidation &&
        callbacks_.hasUnconsumedInvalidation()) {
        if (reason != nullptr)
            *reason = "main-thread residency invalidation is not consumed yet";
        return ChunkQuiescenceStatus::Pending;
    }
    if (!ticket->prepared) {
        if (callbacks_.preparePreDetachInvalidation) {
            std::string invalidationReason;
            if (!callbacks_.preparePreDetachInvalidation(request,
                                                         &invalidationReason)) {
                recordRefusal(
                    reason, outRefusal,
                    ChunkPageOutRefusalReason::ExternalConsumerUnavailable,
                    invalidationReason.empty()
                        ? "pre-detach consumer invalidation failed"
                        : invalidationReason.c_str());
                return ChunkQuiescenceStatus::Refused;
            }
        }
        ticket->prepared = true;
    }
    return ChunkQuiescenceStatus::Ready;
}

ChunkQuiescenceStatus RendererChunkQuiescenceGate::beginPageOut(
    const ChunkQuiescenceRequest& request, std::uint64_t* outTicket,
    std::string* reason, ChunkPageOutRefusalReason* outRefusal) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++diagnostics_.beginCalls;
    }
    auto ticket = std::make_shared<Ticket>();
    ticket->request = request;
    const std::uint64_t ticketId = [&]() {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::uint64_t id = nextTicket_++;
        ++diagnostics_.ticketsCreated;
        return id;
    }();
    if (outTicket != nullptr) *outTicket = ticketId;
    const ChunkQuiescenceStatus status =
        evaluate(request, ticket, reason, outRefusal);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (status == ChunkQuiescenceStatus::Refused) {
            ++diagnostics_.refusedTickets;
        } else {
            tickets_[ticketId] = ticket;
            if (status == ChunkQuiescenceStatus::Ready)
                ++diagnostics_.readyTickets;
            else
                ++diagnostics_.pendingResponses;
        }
    }
    return status;
}

ChunkQuiescenceStatus RendererChunkQuiescenceGate::pollPageOut(
    std::uint64_t ticketId, const ChunkQuiescenceRequest& request,
    std::string* reason, ChunkPageOutRefusalReason* outRefusal) {
    std::shared_ptr<Ticket> ticket;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++diagnostics_.pollCalls;
        auto it = tickets_.find(ticketId);
        if (it == tickets_.end()) {
            recordRefusal(reason, outRefusal,
                          ChunkPageOutRefusalReason::PageOutCancelled,
                          "page-out provider ticket is not active");
            return ChunkQuiescenceStatus::Refused;
        }
        ticket = it->second;
    }
    const ChunkQuiescenceStatus status =
        evaluate(request, ticket, reason, outRefusal);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (status == ChunkQuiescenceStatus::Ready) {
            ++diagnostics_.readyTickets;
        } else if (status == ChunkQuiescenceStatus::Pending) {
            ++diagnostics_.pendingResponses;
        } else {
            ++diagnostics_.refusedTickets;
        }
    }
    return status;
}

void RendererChunkQuiescenceGate::cancelPageOut(
    std::uint64_t ticketId, const ChunkQuiescenceRequest&) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (tickets_.erase(ticketId) > 0u) ++diagnostics_.cancelledTickets;
}

void RendererChunkQuiescenceGate::onPageOutCommitted(
    std::uint64_t ticketId, const ChunkQuiescenceRequest& request) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tickets_.erase(ticketId);
        ++diagnostics_.committedTickets;
    }
    if (callbacks_.onPageOutCommitted)
        callbacks_.onPageOutCommitted(request);
}

bool RendererChunkQuiescenceGate::residencyTransitionsBlocked(
    std::string* reason, ChunkPageOutRefusalReason* outRefusal) const {
    if (!callbacks_.sceneServedByServer ||
        !callbacks_.sceneServedByServer())
        return false;
    if (outRefusal != nullptr)
        *outRefusal = ChunkPageOutRefusalReason::SceneServedByServer;
    if (reason != nullptr)
        *reason = "scene is currently served by SceneServer";
    return true;
}

void RendererChunkQuiescenceGate::onChunkLifecycleEvent(
    const ChunkLifecycleEvent& event) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++diagnostics_.lifecycleEvents;
    }
    if (event.kind == ChunkLifecycleEvent::Kind::PageOutCompleted)
        return; // handled by onPageOutCommitted
    if (callbacks_.onLifecycleEvent) callbacks_.onLifecycleEvent(event);
}

RendererChunkQuiescenceGate::Diagnostics
RendererChunkQuiescenceGate::diagnostics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Diagnostics out = diagnostics_;
    out.pendingTickets = tickets_.size();
    return out;
}

bool RendererChunkQuiescenceGate::hasPendingTickets() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !tickets_.empty();
}

} // namespace app
