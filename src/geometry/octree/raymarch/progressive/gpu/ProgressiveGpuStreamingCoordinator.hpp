#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuFrameSlot.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuRepresentationMetadata.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuRetiredRepresentation.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuTableMirror.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingConfig.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingResult.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadBatch.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlan.hpp"

// CPU-side Task F streaming/publication state machine. Vulkan-free and
// independently testable: it plans exact table uploads, owns immutable staging
// bytes, schedules bounded batches, reconstructs/validates the CPU mirror and
// atomically publishes representation metadata only after all uploads succeed.
// Frame-slot use tokens and bounded retirement entries model the GPU resource
// lifetime; the production renderer executes the Vulkan buffer transfers and
// descriptor rebinding from this plan.
class ProgressiveGpuStreamingCoordinator {
public:
    explicit ProgressiveGpuStreamingCoordinator(
        ProgressiveGpuStreamingConfig config = {});

    const ProgressiveGpuStreamingConfig& config() const { return config_; }

    // Submission builds the deterministic CPU table via ProgressiveTableBuilder
    // and creates a plan. A new submission supersedes an unpublished pending
    // plan (latest-wins); the published representation is never touched.
    ProgressiveGpuStreamingStatus submitNodeSet(
        const ProgressiveNodeSet& nodeSet,
        const ProgressiveSourceIdentity& authoritativeSource,
        std::uint64_t sceneBindingToken, bool freshBase,
        ProgressiveGpuStreamingResult* result = nullptr);

    // Emits bounded upload batches into result->submittedBatchIds.
    ProgressiveGpuStreamingStatus pump(
        ProgressiveGpuStreamingResult* result = nullptr);

    // Completion of one batch; success applies the batch's owned bytes to the
    // pending CPU mirror. When all operations complete the mirror is verified
    // byte-exact and semantically against the target CPU table.
    ProgressiveGpuStreamingStatus completeUpload(
        std::uint64_t batchId, bool success, std::uint64_t completionToken,
        ProgressiveGpuStreamingResult* result = nullptr);

    // Atomically swaps the ready pending representation into Published,
    // preserving the previous representation for all active frame uses/slots.
    ProgressiveGpuStreamingStatus publishReady(
        ProgressiveGpuStreamingResult* result = nullptr);

    // Frame-slot binding and actual-use tokens. Binding a slot to the current
    // published representation creates a reference that keeps an older
    // representation alive until rebinding/release; completing a use token
    // confirms submitted GPU work finished and permits bounded retirement.
    ProgressiveGpuStreamingStatus bindFrameSlot(
        std::uint32_t slot, std::uint64_t useToken,
        ProgressiveGpuStreamingResult* result = nullptr);
    ProgressiveGpuStreamingStatus completeFrameUse(
        std::uint64_t useToken,
        ProgressiveGpuStreamingResult* result = nullptr);
    ProgressiveGpuStreamingStatus releaseFrameSlot(
        std::uint32_t slot,
        ProgressiveGpuStreamingResult* result = nullptr);

    ProgressiveGpuStreamingStatus cancelPending(
        ProgressiveGpuStreamingResult* result = nullptr);

    // Source epoch/binding invalidation: cancels unpublished work, preserves
    // the published representation used by in-flight frames, and requires a
    // fresh full-base upload before another publication.
    ProgressiveGpuStreamingStatus invalidateSource(
        std::uint64_t sceneBindingToken, std::uint64_t contentEpoch,
        ProgressiveGpuStreamingResult* result = nullptr);

    // Full teardown/reset (renderer shutdown or scene clear after frames done).
    void reset();

    bool hasPublished() const { return publishedValid_; }
    const ProgressiveGpuRepresentationMetadata& publishedMetadata() const {
        return publishedMetadata_;
    }
    const OctreeRaymarchTable* publishedTable() const {
        return publishedValid_ ? &publishedTable_ : nullptr;
    }
    bool hasPending() const { return pending_.has_value(); }
    bool pendingReadyToPublish() const {
        return pending_.has_value() && pending_->ready;
    }
    const ProgressiveGpuUploadPlan* pendingPlan() const {
        return pending_.has_value() ? &pending_->plan : nullptr;
    }
    const OctreeRaymarchTable* pendingTargetTable() const {
        return pending_.has_value() ? &pending_->targetTable : nullptr;
    }
    const ProgressiveGpuRepresentationMetadata* pendingMetadata() const {
        return pending_.has_value() ? &pending_->metadata : nullptr;
    }
    std::size_t outstandingBatchCount() const {
        return pending_.has_value() ? pending_->outstanding.size() : 0u;
    }
    std::size_t retiredRepresentationCount() const { return retired_.size(); }
    const std::vector<ProgressiveGpuRetiredRepresentation>& retiredRepresentations()
        const { return retired_; }
    std::size_t activeFrameUseCount() const { return activeUses_.size(); }
    std::size_t boundFrameSlotCount() const;
    std::size_t stagingBytesUsed() const;
    std::size_t stagingBlockCount() const;
    bool freshBaseRequired() const { return freshBaseRequired_; }
    std::uint64_t publicationSequence() const {
        return publishedValid_ ? publishedMetadata_.publicationSequence : 0u;
    }
    std::uint64_t lastBindingToken() const { return lastBindingToken_; }
    const std::string& lastDiagnostic() const { return lastDiagnostic_; }

private:
    struct Pending {
        ProgressiveGpuUploadPlan plan;
        ProgressiveGpuRepresentationMetadata metadata;
        OctreeRaymarchTable targetTable;
        ProgressiveGpuTableMirror workingMirror;
        std::size_t nextOperation = 0u;
        std::size_t completedOperations = 0u;
        std::map<std::uint64_t, ProgressiveGpuUploadBatch> outstanding;
        bool ready = false;
        std::uint64_t basePublicationSequence = 0u;
    };
    struct ActiveUse {
        std::uint64_t publicationSequence = 0u;
        std::uint32_t slot = 0u;
    };

    bool hasAnyReference(std::uint64_t publicationSequence) const;
    void pruneRetired(ProgressiveGpuStreamingResult* result);
    void discardPending(ProgressiveGpuStreamingResult* result, bool cancelled);
    ProgressiveGpuStreamingStatus failPending(
        const char* reason, ProgressiveGpuStreamingResult* result);

    ProgressiveGpuStreamingConfig config_;
    std::optional<Pending> pending_;
    bool publishedValid_ = false;
    ProgressiveGpuRepresentationMetadata publishedMetadata_;
    OctreeRaymarchTable publishedTable_;
    std::vector<ProgressiveGpuRetiredRepresentation> retired_;
    std::vector<ProgressiveGpuFrameSlot> frameSlots_;
    std::map<std::uint64_t, ActiveUse> activeUses_;
    std::uint64_t nextBatchId_ = 1u;
    std::uint64_t publicationSequenceCounter_ = 0u;
    std::uint64_t lastBindingToken_ = 0u;
    std::uint64_t lastContentEpoch_ = 0u;
    bool freshBaseRequired_ = false;
    std::string lastDiagnostic_;
};
