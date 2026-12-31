#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingCoordinator.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <string>
#include <utility>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlanBuilder.hpp"

namespace {

void setResultStatus(ProgressiveGpuStreamingResult* result,
                     ProgressiveGpuStreamingStatus status) {
    if (result) result->status = status;
}

bool configValid(const ProgressiveGpuStreamingConfig& c) {
    return c.maxNodes != 0u && c.maxRoots != 0u &&
           c.maxUploadOpsPerPump != 0u &&
           c.maxUploadBytesPerPump != 0u &&
           c.maxOutstandingBatches != 0u &&
           c.maxStagingBytes != 0u && c.maxStagingBlocks != 0u &&
           c.maxUnpublishedRepresentations != 0u &&
           c.fullReplacementByteFraction > 0.0 &&
           c.fullReplacementByteFraction <= 1.0 &&
           c.coalesceGapBytes % ProgressiveGpuAbi::kNodeAlignment == 0u &&
           c.coalesceGapBytes % ProgressiveGpuAbi::kRootAlignment == 0u;
}

}  // namespace

ProgressiveGpuStreamingCoordinator::ProgressiveGpuStreamingCoordinator(
    ProgressiveGpuStreamingConfig config)
    : config_(std::move(config)) {}

bool ProgressiveGpuStreamingCoordinator::hasAnyReference(
    std::uint64_t publicationSequence) const {
    for (const auto& [token, use] : activeUses_) {
        (void)token;
        if (use.publicationSequence == publicationSequence) return true;
    }
    for (const ProgressiveGpuFrameSlot& slot : frameSlots_) {
        if (slot.bound && slot.publicationSequence == publicationSequence)
            return true;
    }
    return false;
}

void ProgressiveGpuStreamingCoordinator::pruneRetired(
    ProgressiveGpuStreamingResult* result) {
    for (auto it = retired_.begin(); it != retired_.end();) {
        std::uint64_t uses = 0u;
        for (const auto& [token, use] : activeUses_) {
            (void)token;
            if (use.publicationSequence == it->metadata.publicationSequence)
                ++uses;
        }
        it->remainingFrameUses = uses;
        if (!hasAnyReference(it->metadata.publicationSequence)) {
            if (result) ++result->retiredFinalized;
            it = retired_.erase(it);
        } else {
            ++it;
        }
    }
}

void ProgressiveGpuStreamingCoordinator::discardPending(
    ProgressiveGpuStreamingResult* result, bool cancelled) {
    if (!pending_) return;
    pending_.reset();
    if (result && cancelled) ++result->cancelledPending;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::failPending(
    const char* reason, ProgressiveGpuStreamingResult* result) {
    lastDiagnostic_ = reason ? reason : "progressive GPU upload failed";
    discardPending(result, false);
    if (result) {
        ++result->failureCount;
        result->status = ProgressiveGpuStreamingStatus::UploadFailed;
    }
    return ProgressiveGpuStreamingStatus::UploadFailed;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::submitNodeSet(
    const ProgressiveNodeSet& nodeSet,
    const ProgressiveSourceIdentity& authoritativeSource,
    std::uint64_t sceneBindingToken, bool freshBase,
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (!configValid(config_) || sceneBindingToken == 0u) {
        lastDiagnostic_ = "invalid coordinator config or binding token";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidArgument);
        return ProgressiveGpuStreamingStatus::InvalidArgument;
    }

    if (lastBindingToken_ != 0u && lastBindingToken_ != sceneBindingToken) {
        // A new scene binding is a new source lifetime: unpublished work from
        // the old binding is cancelled and a fresh base is required.
        if (pending_) {
            discardPending(result, true);
            if (result) ++result->supersededPending;
        }
        freshBaseRequired_ = true;
        if (result) ++result->sourceInvalidations;
    }
    lastBindingToken_ = sceneBindingToken;
    if (pending_ && authoritativeSource != pending_->metadata.sourceIdentity) {
        discardPending(result, true);
        if (result) ++result->supersededPending;
    }

    if (!nodeSet.initialized() || nodeSet.version().isZero()) {
        lastDiagnostic_ = "progressive node set is invalid or unversioned";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidNodeSet);
        return ProgressiveGpuStreamingStatus::InvalidNodeSet;
    }
    ProgressiveDiagnostic nodeDiag;
    if (nodeSet.validate(&nodeDiag) != ProgressiveStatus::Ok) {
        lastDiagnostic_ = progressiveStatusName(nodeDiag.status);
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidNodeSet);
        return ProgressiveGpuStreamingStatus::InvalidNodeSet;
    }
    if (nodeSet.sourceIdentity() != authoritativeSource) {
        lastDiagnostic_ = "node set source identity does not match authoritative source";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidSource);
        return ProgressiveGpuStreamingStatus::InvalidSource;
    }
    if (freshBaseRequired_ && !freshBase) {
        lastDiagnostic_ = "fresh base upload required after source invalidation";
        setResultStatus(result, ProgressiveGpuStreamingStatus::FreshBaseRequired);
        return ProgressiveGpuStreamingStatus::FreshBaseRequired;
    }
    if (lastContentEpoch_ != 0u &&
        authoritativeSource.contentEpoch < lastContentEpoch_) {
        lastDiagnostic_ = "stale content epoch";
        setResultStatus(result, ProgressiveGpuStreamingStatus::StaleSource);
        return ProgressiveGpuStreamingStatus::StaleSource;
    }
    if (publishedValid_ && !freshBase &&
        authoritativeSource != publishedMetadata_.sourceIdentity) {
        lastDiagnostic_ = "source changed without fresh base upload";
        setResultStatus(result, ProgressiveGpuStreamingStatus::FreshBaseRequired);
        return ProgressiveGpuStreamingStatus::FreshBaseRequired;
    }
    if (freshBase && publishedValid_ &&
        authoritativeSource == publishedMetadata_.sourceIdentity) {
        // A fresh upload of the same source is allowed (explicit recovery).
    }

    OctreeRaymarchTable target;
    ProgressiveDiagnostic buildDiag;
    const ProgressiveStatus buildStatus = ProgressiveTableBuilder::build(
        nodeSet, config_.maxNodes, config_.maxRoots, target, &buildDiag);
    if (buildStatus != ProgressiveStatus::Ok) {
        lastDiagnostic_ = progressiveStatusName(buildStatus);
        setResultStatus(result, ProgressiveGpuStreamingStatus::TableBuildFailed);
        return ProgressiveGpuStreamingStatus::TableBuildFailed;
    }
    target.version = nodeSet.version().secondary ^
                     static_cast<std::uint64_t>(octreeRaymarchTableHash(target));

    ProgressiveGpuRepresentationMetadata metadata;
    metadata.version = nodeSet.version();
    metadata.sourceIdentity = authoritativeSource;
    metadata.sceneBindingToken = sceneBindingToken;
    metadata.abiVersion = ProgressiveGpuAbi::kAbiVersion;
    metadata.nodeCount = static_cast<std::uint32_t>(target.nodes.size());
    metadata.rootCount =
        static_cast<std::uint32_t>(target.layerRoots.size());
    metadata.nodeCapacityBytes =
        static_cast<std::uint64_t>(target.nodes.size()) *
        ProgressiveGpuAbi::kNodeBytes;
    metadata.rootCapacityBytes =
        static_cast<std::uint64_t>(target.layerRoots.size()) *
        ProgressiveGpuAbi::kRootBytes;
    metadata.tableHash = octreeRaymarchTableHash(target);
    metadata.freshBase = freshBase;
    metadata.state = ProgressiveGpuRepresentationState::Uploading;

    const OctreeRaymarchTable* baseTable =
        publishedValid_ && !freshBase ? &publishedTable_ : nullptr;
    const ProgressiveGpuRepresentationMetadata* baseMetadata =
        publishedValid_ && !freshBase ? &publishedMetadata_ : nullptr;
    ProgressiveGpuUploadPlan plan;
    std::string planDiagnostic;
    const ProgressiveGpuStreamingStatus planStatus =
        ProgressiveGpuUploadPlanBuilder::build(
            baseTable, baseMetadata, target, nodeSet.version(),
            authoritativeSource, config_, freshBase, plan, &planDiagnostic);
    if (planStatus == ProgressiveGpuStreamingStatus::NoOp) {
        if (!publishedValid_) {
            lastDiagnostic_ = "no-op plan without published representation";
            setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidState);
            return ProgressiveGpuStreamingStatus::InvalidState;
        }
        ++publicationSequenceCounter_;
        publishedMetadata_.version = metadata.version;
        publishedMetadata_.sourceIdentity = metadata.sourceIdentity;
        publishedMetadata_.sceneBindingToken = sceneBindingToken;
        publishedMetadata_.abiVersion = metadata.abiVersion;
        publishedMetadata_.tableHash = metadata.tableHash;
        publishedMetadata_.nodeCount = metadata.nodeCount;
        publishedMetadata_.rootCount = metadata.rootCount;
        publishedMetadata_.nodeCapacityBytes = metadata.nodeCapacityBytes;
        publishedMetadata_.rootCapacityBytes = metadata.rootCapacityBytes;
        publishedMetadata_.publicationSequence = publicationSequenceCounter_;
        publishedMetadata_.state = ProgressiveGpuRepresentationState::Published;
        publishedMetadata_.incremental = true;
        publishedTable_ = std::move(target);
        lastContentEpoch_ = authoritativeSource.contentEpoch;
        if (result) {
            result->noOpPublications++;
            result->publications++;
            result->publicationSequence = publicationSequenceCounter_;
            result->planAvoidedBytes = plan.avoidedBytes;
            result->status = ProgressiveGpuStreamingStatus::NoOp;
        }
        lastDiagnostic_ = "table bytes unchanged; metadata adopted without transfer";
        return ProgressiveGpuStreamingStatus::NoOp;
    }
    if (planStatus != ProgressiveGpuStreamingStatus::Ok ||
        !ProgressiveGpuUploadPlanBuilder::validatePlan(plan, &planDiagnostic)) {
        lastDiagnostic_ = planDiagnostic;
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidPlan);
        return ProgressiveGpuStreamingStatus::InvalidPlan;
    }
    if (plan.operations.size() > config_.maxStagingBlocks ||
        plan.changedBytes > config_.maxStagingBytes ||
        plan.operations.size() > config_.maxUploadOpsPerPump * 1024u) {
        lastDiagnostic_ = "staging budget exceeded";
        setResultStatus(result, ProgressiveGpuStreamingStatus::StagingCapExceeded);
        return ProgressiveGpuStreamingStatus::StagingCapExceeded;
    }
    for (const ProgressiveGpuUploadOperation& op : plan.operations) {
        if (op.size > config_.maxUploadBytesPerPump) {
            lastDiagnostic_ = "single upload operation exceeds per-pump byte budget";
            setResultStatus(result, ProgressiveGpuStreamingStatus::UploadTooLarge);
            return ProgressiveGpuStreamingStatus::UploadTooLarge;
        }
    }

    if (pending_) {
        discardPending(result, true);
        if (result) ++result->supersededPending;
    }
    if (config_.maxUnpublishedRepresentations == 0u) {
        lastDiagnostic_ = "no unpublished representation capacity";
        setResultStatus(result, ProgressiveGpuStreamingStatus::PendingLimitReached);
        return ProgressiveGpuStreamingStatus::PendingLimitReached;
    }

    Pending next;
    next.plan = std::move(plan);
    next.metadata = metadata;
    next.metadata.incremental = !next.plan.fullReplacement;
    next.targetTable = std::move(target);
    next.basePublicationSequence =
        publishedValid_ ? publishedMetadata_.publicationSequence : 0u;
    std::string mirrorDiagnostic;
    if (!next.workingMirror.initialize(baseTable, next.plan, next.targetTable,
                                        &mirrorDiagnostic)) {
        lastDiagnostic_ = mirrorDiagnostic;
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidPlan);
        return ProgressiveGpuStreamingStatus::InvalidPlan;
    }
    pending_.emplace(std::move(next));
    lastContentEpoch_ = authoritativeSource.contentEpoch;
    if (result) {
        result->operationsPlanned = pending_->plan.operations.size();
        result->planChangedBytes = pending_->plan.changedBytes;
        result->planAvoidedBytes = pending_->plan.avoidedBytes;
        result->stagingBytesUsed = stagingBytesUsed();
        result->status = ProgressiveGpuStreamingStatus::Ok;
    }
    lastDiagnostic_.clear();
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::pump(
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (!configValid(config_)) {
        lastDiagnostic_ = "invalid coordinator config";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidArgument);
        return ProgressiveGpuStreamingStatus::InvalidArgument;
    }
    if (!pending_) {
        setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
        return ProgressiveGpuStreamingStatus::Ok;
    }
    Pending& pending = *pending_;
    if (pending.ready) {
        setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
        return ProgressiveGpuStreamingStatus::Ok;
    }
    if (pending.outstanding.size() >= config_.maxOutstandingBatches) {
        if (result) ++result->deferredByOutstandingCap;
        setResultStatus(result, ProgressiveGpuStreamingStatus::BudgetBlocked);
        return ProgressiveGpuStreamingStatus::BudgetBlocked;
    }
    if (pending.nextOperation >= pending.plan.operations.size()) {
        setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
        return ProgressiveGpuStreamingStatus::Ok;
    }

    const std::size_t startOp = pending.nextOperation;
    std::size_t opsThisBatch = 0u;
    std::uint64_t bytesThisBatch = 0u;
    while (pending.nextOperation < pending.plan.operations.size() &&
           opsThisBatch < config_.maxUploadOpsPerPump &&
           bytesThisBatch < config_.maxUploadBytesPerPump) {
        const ProgressiveGpuUploadOperation& op =
            pending.plan.operations[pending.nextOperation];
        if (op.size > config_.maxUploadBytesPerPump - bytesThisBatch) {
            if (opsThisBatch == 0u) {
                if (result) ++result->deferredByBudget;
                setResultStatus(result, ProgressiveGpuStreamingStatus::BudgetBlocked);
                return ProgressiveGpuStreamingStatus::BudgetBlocked;
            }
            break;
        }
        bytesThisBatch += op.size;
        ++opsThisBatch;
        ++pending.nextOperation;
    }
    if (opsThisBatch == 0u) {
        if (result) ++result->deferredByBudget;
        setResultStatus(result, ProgressiveGpuStreamingStatus::BudgetBlocked);
        return ProgressiveGpuStreamingStatus::BudgetBlocked;
    }
    ProgressiveGpuUploadBatch batch;
    batch.id = nextBatchId_++;
    batch.targetVersion = pending.plan.targetVersion;
    batch.targetSourceIdentity = pending.plan.targetSourceIdentity;
    batch.bytes = bytesThisBatch;
    batch.operations.reserve(opsThisBatch);
    for (std::size_t i = startOp; i < startOp + opsThisBatch; ++i)
        batch.operations.push_back(pending.plan.operations[i]);
    const std::uint64_t batchId = batch.id;
    pending.outstanding.emplace(batchId, std::move(batch));
    if (result) {
        result->operationsSubmitted = opsThisBatch;
        result->uploadBytesSubmitted =
            static_cast<std::size_t>(bytesThisBatch);
        result->batchesSubmitted = 1u;
        result->stagingBytesUsed = stagingBytesUsed();
        result->submittedBatchIds.push_back(batchId);
        result->status = ProgressiveGpuStreamingStatus::Ok;
    }
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    lastDiagnostic_.clear();
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::completeUpload(
    std::uint64_t batchId, bool success, std::uint64_t completionToken,
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (!pending_) {
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidState);
        return ProgressiveGpuStreamingStatus::InvalidState;
    }
    Pending& pending = *pending_;
    auto it = pending.outstanding.find(batchId);
    if (it == pending.outstanding.end()) {
        lastDiagnostic_ = "unknown or completed upload batch";
        setResultStatus(result, ProgressiveGpuStreamingStatus::UnknownBatch);
        return ProgressiveGpuStreamingStatus::UnknownBatch;
    }
    ProgressiveGpuUploadBatch batch = std::move(it->second);
    pending.outstanding.erase(it);
    if (!success) {
        return failPending("GPU upload batch failed or was cancelled", result);
    }
    batch.completionToken = completionToken;
    std::string applyDiagnostic;
    if (!pending.workingMirror.applyOperations(batch.operations,
                                               &applyDiagnostic)) {
        lastDiagnostic_ = applyDiagnostic;
        return failPending("uploaded bytes failed CPU mirror validation", result);
    }
    pending.completedOperations += batch.operations.size();
    if (result) {
        result->batchesCompleted = 1u;
        result->uploadBytesSubmitted =
            static_cast<std::size_t>(batch.bytes);
        result->operationsSubmitted = batch.operations.size();
        result->stagingBytesUsed = stagingBytesUsed();
    }
    if (pending.outstanding.empty() &&
        pending.completedOperations == pending.plan.operations.size()) {
        const bool exact = pending.workingMirror.exactMatches(pending.targetTable);
        const ProgressiveTableParityResult parity =
            exact ? ProgressiveTableParity::compare(
                        pending.workingMirror.table(), pending.targetTable)
                  : ProgressiveTableParityResult{};
        if (!exact || !parity.equal) {
            std::string reason = !exact
                ? "CPU mirror exact byte mismatch after uploads"
                : "CPU mirror semantic parity mismatch after uploads";
            if (!exact) {
                reason += " (mirrorNodes=" +
                    std::to_string(pending.workingMirror.nodeCount()) +
                    " targetNodes=" +
                    std::to_string(pending.targetTable.nodes.size()) +
                    " mirrorRoots=" +
                    std::to_string(pending.workingMirror.rootCount()) +
                    " targetRoots=" +
                    std::to_string(pending.targetTable.layerRoots.size()) +
                    ")";
            } else {
                reason += " (structureValid=" +
                    std::to_string(parity.structureValid ? 1 : 0) +
                    " mismatchedNodes=" +
                    std::to_string(parity.mismatchedNodes) +
                    " mismatchedRoots=" +
                    std::to_string(parity.mismatchedRoots) +
                    " brushMetadataEqual=" +
                    std::to_string(parity.brushMetadataEqual ? 1 : 0) + ")";
            }
            return failPending(reason.c_str(), result);
        }
        pending.ready = true;
        pending.metadata.state =
            ProgressiveGpuRepresentationState::UploadComplete;
    }
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    lastDiagnostic_.clear();
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::publishReady(
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (!pending_ || !pending_->ready) {
        lastDiagnostic_ = "no complete representation ready to publish";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidState);
        return ProgressiveGpuStreamingStatus::InvalidState;
    }
    Pending& pending = *pending_;
    const bool hasOld = publishedValid_;
    const std::uint64_t oldSequence =
        hasOld ? publishedMetadata_.publicationSequence : 0u;
    const bool oldReferenced = hasOld && hasAnyReference(oldSequence);
    if (hasOld && oldReferenced &&
        retired_.size() >= config_.maxRetiredRepresentations) {
        if (result) {
            ++result->deferredByOutstandingCap;
            ++result->publicationsDeferredByRetiredCap;
        }
        lastDiagnostic_ = "GPU retired representation cap reached";
        setResultStatus(result, ProgressiveGpuStreamingStatus::RetiredCapReached);
        return ProgressiveGpuStreamingStatus::RetiredCapReached;
    }

    ++publicationSequenceCounter_;
    ProgressiveGpuRepresentationMetadata newMetadata = pending.metadata;
    newMetadata.publicationSequence = publicationSequenceCounter_;
    newMetadata.state = ProgressiveGpuRepresentationState::Published;
    newMetadata.incremental = !pending.plan.fullReplacement;
    if (hasOld) {
        ProgressiveGpuRepresentationMetadata retiredMetadata =
            publishedMetadata_;
        retiredMetadata.state = ProgressiveGpuRepresentationState::Retired;
        if (result) ++result->retiredCreated;
        if (oldReferenced) {
            ProgressiveGpuRetiredRepresentation entry;
            entry.metadata = retiredMetadata;
            entry.retiredSequence = publicationSequenceCounter_;
            entry.remainingFrameUses = 0u;
            for (const auto& [token, use] : activeUses_) {
                (void)token;
                if (use.publicationSequence == oldSequence)
                    ++entry.remainingFrameUses;
            }
            retired_.push_back(std::move(entry));
        } else if (result) {
            ++result->retiredFinalized;
        }
    }

    publishedTable_ = std::move(pending.targetTable);
    publishedMetadata_ = std::move(newMetadata);
    publishedValid_ = true;
    freshBaseRequired_ = false;
    pending_.reset();
    if (result) {
        result->publications = 1u;
        result->publicationSequence = publicationSequenceCounter_;
        result->retiredFinalized += 0u;
        result->status = ProgressiveGpuStreamingStatus::Ok;
    }
    lastDiagnostic_.clear();
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::bindFrameSlot(
    std::uint32_t slot, std::uint64_t useToken,
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (!publishedValid_ || useToken == 0u || slot >= 64u ||
        activeUses_.find(useToken) != activeUses_.end()) {
        lastDiagnostic_ = "invalid frame-slot binding";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidArgument);
        return ProgressiveGpuStreamingStatus::InvalidArgument;
    }
    if (frameSlots_.size() <= slot) frameSlots_.resize(slot + 1u);
    ProgressiveGpuFrameSlot& frameSlot = frameSlots_[slot];
    if (frameSlot.bound && frameSlot.useToken != 0u &&
        activeUses_.find(frameSlot.useToken) != activeUses_.end()) {
        lastDiagnostic_ = "previous frame-slot use is still active";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidState);
        return ProgressiveGpuStreamingStatus::InvalidState;
    }
    const std::uint64_t newSequence = publishedMetadata_.publicationSequence;
    frameSlot.slot = slot;
    frameSlot.bound = true;
    frameSlot.publicationSequence = newSequence;
    frameSlot.useToken = useToken;
    frameSlot.version = publishedMetadata_.version;
    activeUses_.emplace(useToken, ActiveUse{newSequence, slot});
    pruneRetired(result);
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::completeFrameUse(
    std::uint64_t useToken, ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    auto it = activeUses_.find(useToken);
    if (useToken == 0u || it == activeUses_.end()) {
        lastDiagnostic_ = "unknown frame use token";
        setResultStatus(result, ProgressiveGpuStreamingStatus::InvalidArgument);
        return ProgressiveGpuStreamingStatus::InvalidArgument;
    }
    activeUses_.erase(it);
    pruneRetired(result);
    if (result) result->activeFrameUses = activeUses_.size();
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::releaseFrameSlot(
    std::uint32_t slot, ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (slot < frameSlots_.size() && frameSlots_[slot].bound) {
        const std::uint64_t token = frameSlots_[slot].useToken;
        if (token != 0u) activeUses_.erase(token);
        frameSlots_[slot] = ProgressiveGpuFrameSlot{};
    }
    pruneRetired(result);
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::cancelPending(
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (pending_) {
        discardPending(result, true);
    }
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    return ProgressiveGpuStreamingStatus::Ok;
}

ProgressiveGpuStreamingStatus ProgressiveGpuStreamingCoordinator::invalidateSource(
    std::uint64_t sceneBindingToken, std::uint64_t contentEpoch,
    ProgressiveGpuStreamingResult* result) {
    if (result) *result = ProgressiveGpuStreamingResult{};
    if (pending_) {
        discardPending(result, true);
        if (result) ++result->supersededPending;
    }
    freshBaseRequired_ = true;
    if (sceneBindingToken != 0u) lastBindingToken_ = sceneBindingToken;
    lastContentEpoch_ = contentEpoch;
    if (result) {
        ++result->sourceInvalidations;
        result->status = ProgressiveGpuStreamingStatus::Ok;
    }
    pruneRetired(result);
    lastDiagnostic_ = "source invalidated; fresh base upload required";
    setResultStatus(result, ProgressiveGpuStreamingStatus::Ok);
    return ProgressiveGpuStreamingStatus::Ok;
}

void ProgressiveGpuStreamingCoordinator::reset() {
    pending_.reset();
    publishedValid_ = false;
    publishedMetadata_ = ProgressiveGpuRepresentationMetadata{};
    publishedTable_.clear();
    publishedTable_.version = 0u;
    retired_.clear();
    frameSlots_.clear();
    activeUses_.clear();
    nextBatchId_ = 1u;
    publicationSequenceCounter_ = 0u;
    lastBindingToken_ = 0u;
    lastContentEpoch_ = 0u;
    freshBaseRequired_ = false;
    lastDiagnostic_.clear();
}

std::size_t ProgressiveGpuStreamingCoordinator::boundFrameSlotCount() const {
    std::size_t count = 0u;
    for (const ProgressiveGpuFrameSlot& slot : frameSlots_) {
        if (slot.bound) ++count;
    }
    return count;
}

std::size_t ProgressiveGpuStreamingCoordinator::stagingBytesUsed() const {
    if (!pending_) return 0u;
    return static_cast<std::size_t>(pending_->plan.changedBytes);
}

std::size_t ProgressiveGpuStreamingCoordinator::stagingBlockCount() const {
    return pending_ ? pending_->plan.operations.size() : 0u;
}
