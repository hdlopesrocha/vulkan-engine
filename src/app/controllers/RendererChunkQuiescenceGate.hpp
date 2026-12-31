#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "src/geometry/octree/residency/ChunkExternalConsumerGate.hpp"
#include "src/geometry/octree/residency/ChunkLifecycleEvent.hpp"
#include "src/geometry/octree/residency/ChunkLifecycleListener.hpp"

namespace app {

// CPU-only Phase 5 production quiescence provider owned by MyApp. It owns no
// Vulkan resources and performs no vk* calls; all renderer/application access
// is delegated to the host through callbacks that must be non-blocking.
class RendererChunkQuiescenceGate final
    : public ChunkExternalConsumerGate,
      public ChunkLifecycleListener {
public:
    struct Callbacks {
        std::function<bool()> sceneServedByServer;
        std::function<bool(const ChunkQuiescenceRequest&, std::string*)>
            isSupportedAndCoordinated;
        std::function<bool()> hasInFlightOlderEpochTableBuild;
        std::function<bool()> hasActiveLayerDispatch;
        std::function<bool()> hasWholeTreeOperation;
        std::function<bool(const ChunkQuiescenceRequest&, std::string*)>
            hasUnsupportedDerivedConsumer;
        std::function<bool()> hasUnconsumedInvalidation;
        std::function<bool(const ChunkQuiescenceRequest&, std::string*)>
            preparePreDetachInvalidation;
        std::function<void(const ChunkQuiescenceRequest&)>
            onPageOutCommitted;
        std::function<void(const ChunkLifecycleEvent&)> onLifecycleEvent;
    };

    struct Diagnostics {
        std::uint64_t ticketsCreated = 0;
        std::uint64_t pendingTickets = 0;
        std::uint64_t readyTickets = 0;
        std::uint64_t refusedTickets = 0;
        std::uint64_t cancelledTickets = 0;
        std::uint64_t committedTickets = 0;
        std::uint64_t beginCalls = 0;
        std::uint64_t pollCalls = 0;
        std::uint64_t pendingResponses = 0;
        std::uint64_t lifecycleEvents = 0;
    };

    explicit RendererChunkQuiescenceGate(Callbacks callbacks);
    ~RendererChunkQuiescenceGate() override = default;

    // ChunkExternalConsumerGate
    bool acknowledgeQuiescent(const ChunkKey& key, std::uint64_t generation,
                              std::string* reason) override;
    ChunkQuiescenceStatus beginPageOut(
        const ChunkQuiescenceRequest& request, std::uint64_t* outTicket,
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) override;
    ChunkQuiescenceStatus pollPageOut(
        std::uint64_t ticket, const ChunkQuiescenceRequest& request,
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) override;
    void cancelPageOut(std::uint64_t ticket,
                       const ChunkQuiescenceRequest& request) override;
    void onPageOutCommitted(
        std::uint64_t ticket,
        const ChunkQuiescenceRequest& request) override;
    bool residencyTransitionsBlocked(
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) const override;

    // ChunkLifecycleListener
    void onChunkLifecycleEvent(const ChunkLifecycleEvent& event) override;

    Diagnostics diagnostics() const;
    bool hasPendingTickets() const;

private:
    struct Ticket {
        ChunkQuiescenceRequest request;
        bool prepared = false;
    };

    ChunkQuiescenceStatus evaluate(const ChunkQuiescenceRequest& request,
                                   const std::shared_ptr<Ticket>& ticket,
                                   std::string* reason,
                                   ChunkPageOutRefusalReason* outRefusal);
    void recordRefusal(std::string* reason,
                       ChunkPageOutRefusalReason* outRefusal,
                       ChunkPageOutRefusalReason value,
                       const char* text);

    Callbacks callbacks_;
    mutable std::mutex mutex_;
    std::unordered_map<std::uint64_t, std::shared_ptr<Ticket>> tickets_;
    std::uint64_t nextTicket_ = 1;
    Diagnostics diagnostics_;
};

} // namespace app
