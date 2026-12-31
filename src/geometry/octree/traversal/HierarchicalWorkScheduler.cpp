#include "src/geometry/octree/traversal/HierarchicalWorkScheduler.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"

namespace {

std::uint64_t saturatingAdd(std::uint64_t a, std::uint64_t b) {
    if (a > std::numeric_limits<std::uint64_t>::max() - b)
        return std::numeric_limits<std::uint64_t>::max();
    return a + b;
}

std::uint32_t saturatingAdd32(std::uint32_t a, std::uint32_t b) {
    if (a > std::numeric_limits<std::uint32_t>::max() - b)
        return std::numeric_limits<std::uint32_t>::max();
    return a + b;
}

std::uint32_t saturatingToUint32(std::uint64_t value) {
    return value > std::numeric_limits<std::uint32_t>::max()
               ? std::numeric_limits<std::uint32_t>::max()
               : static_cast<std::uint32_t>(value);
}

std::uint64_t remainingBudgetFor(std::uint64_t limit,
                                 std::uint64_t consumed) {
    if (limit == FrameBudget::kUnlimited) return FrameBudget::kUnlimited;
    return consumed >= limit ? 0u : limit - consumed;
}

}  // namespace

struct HierarchicalWorkSchedulerImpl {
    struct QueueNode {
        CellPriority priority;
        WorkIdentity identity;
    };

    struct QueueNodeLess {
        bool operator()(const QueueNode& a, const QueueNode& b) const {
            const std::strong_ordering order =
                CellPriority::comparePriority(a.priority, b.priority);
            if (order != std::strong_ordering::equal)
                return order == std::strong_ordering::less;
            return a.identity < b.identity;
        }
    };

    struct Bucket {
        std::set<QueueNode, QueueNodeLess> items;
    };

    // visibilityBand -> detailDeficitBand (ascending) -> Task B ordered set.
    using DetailBands = std::map<std::uint32_t, Bucket>;
    using VisibilityBands = std::map<std::uint32_t, DetailBands>;

    struct EpochQueues {
        VisibilityBands bands;
        std::size_t count = 0u;
    };

    struct FairnessNode {
        std::uint64_t queuedStartFrame = 0u;
        CellPriority priority;
        WorkIdentity identity;
    };

    struct FairnessLess {
        bool operator()(const FairnessNode& a, const FairnessNode& b) const {
            if (a.queuedStartFrame != b.queuedStartFrame)
                return a.queuedStartFrame < b.queuedStartFrame;
            const std::strong_ordering order =
                CellPriority::comparePriority(a.priority, b.priority);
            if (order != std::strong_ordering::equal)
                return order == std::strong_ordering::less;
            return a.identity < b.identity;
        }
    };

    struct Entry {
        WorkItem item;
        bool queued = false;
        std::uint64_t queuedStartFrame = 0u;
        std::uint64_t queuedEpoch = 0u;
        CellPriority queuePriority;
        bool inExpansionSet = false;
        std::uint64_t expansionEpoch = 0u;
        CellPriority expansionPriority;
        std::uint64_t lastEvaluatedFrame = 0u;
        std::set<WorkIdentity> children;
    };

    enum class EvalSource : std::uint8_t {
        StaleRefresh = 0,
        PendingNew = 1,
        FairnessRefresh = 2
    };

    SchedulerConfig config_;
    SchedulerStatus configStatus_ = SchedulerStatus::Ok;

    std::uint64_t generation_ = 1u;
    std::uint64_t frameIndex_ = 0u;
    std::uint64_t lastCompletedFrame_ = 0u;

    bool hasEpoch_ = false;
    std::uint64_t currentEpochSnapshotId_ = 0u;

    std::map<WorkIdentity, Entry> entries_;
    std::set<WorkIdentity> pendingNew_;
    std::size_t pendingCount_ = 0u;
    std::size_t queuedValidCount_ = 0u;
    std::uint64_t invalidWorkCount_ = 0u;

    std::map<std::uint64_t, EpochQueues> queuesByEpoch_;
    std::map<std::uint64_t, std::set<WorkIdentity>> queuedIdentitiesByEpoch_;
    std::set<FairnessNode, FairnessLess> fairnessIndex_;
    std::map<std::uint64_t, std::set<QueueNode, QueueNodeLess>>
        expansionByEpoch_;

    // Deterministic round-robin refresh cursor over current-epoch queued work.
    bool refreshCursorValid_ = false;
    WorkIdentity refreshCursor_;
    int evalSourceCursor_ = 0;

    // Cross-band fairness service quota.
    bool fairnessQuotaPending_ = false;

    // Bounded scheduling hysteresis (policy only; never touches Task B).
    bool hysteresisActive_ = false;
    bool hysteresisHasIdentity_ = false;
    std::uint64_t hysteresisActivationFrame_ = 0u;
    std::uint64_t hysteresisUntilFrame_ = 0u;
    std::uint32_t hysteresisVisibilityBand_ = 0u;
    std::uint32_t hysteresisDetailBand_ = 0u;
    WorkIdentity hysteresisIdentity_;

    explicit HierarchicalWorkSchedulerImpl(const SchedulerConfig& config)
        : config_(config), configStatus_(validateSchedulerConfig(config)) {}

    std::uint32_t fairnessBucketFor(std::uint64_t deferredFrames) const {
        if (deferredFrames == 0u) return 0u;
        const std::uint64_t perFrame = config_.fairnessBucketPerDeferredFrame;
        const std::uint64_t cap = config_.fairnessBucketCap;
        if (deferredFrames > static_cast<std::uint64_t>(cap) / perFrame)
            return static_cast<std::uint32_t>(cap);
        const std::uint64_t product = deferredFrames * perFrame;
        return product > cap ? static_cast<std::uint32_t>(cap)
                             : static_cast<std::uint32_t>(product);
    }

    std::uint64_t deferredFramesFor(const Entry& entry) const {
        if (!entry.queued) return 0u;
        if (lastCompletedFrame_ < entry.queuedStartFrame) return 0u;
        return lastCompletedFrame_ - entry.queuedStartFrame + 1u;
    }

    bool entryValidQueued(const Entry& entry) const {
        return entry.queued && entry.item.state_ == WorkState::Ready &&
               entry.item.hasEvaluatedPriority_ &&
               entry.item.priority_.valid();
    }

    bool groupMatches(const Entry& entry, std::uint32_t visibilityBand,
                      std::uint32_t detailBand) const {
        return entryValidQueued(entry) &&
               entry.item.priority_.visibilityBand() == visibilityBand &&
               entry.item.priority_.detailDeficitBand() == detailBand;
    }

    WorkItem snapshotOf(const Entry& entry, std::uint64_t fairnessFrame,
                        std::uint64_t hysteresisFrame) const {
        WorkItem snapshot = entry.item;
        snapshot.fairness_ = entry.item.fairness_;
        if (entry.queued) {
            const std::uint64_t deferred =
                fairnessFrame < entry.queuedStartFrame
                    ? 0u
                    : fairnessFrame - entry.queuedStartFrame + 1u;
            snapshot.fairness_.deferredFrames = saturatingToUint32(deferred);
            snapshot.fairness_.bucket = fairnessBucketFor(deferred);
            if (entry.item.state_ == WorkState::Ready &&
                fairnessFrame >= entry.queuedStartFrame)
                snapshot.state_ = WorkState::Deferred;
        }
        snapshot.hysteresis_ = HysteresisState{};
        if (hysteresisActive_ && hysteresisHasIdentity_ &&
            entry.item.identity_ == hysteresisIdentity_ &&
            hysteresisFrame >= hysteresisActivationFrame_ &&
            hysteresisFrame <= hysteresisUntilFrame_) {
            snapshot.hysteresis_.retained = true;
            if (hysteresisFrame == hysteresisActivationFrame_) {
                snapshot.hysteresis_.remainingFrames =
                    config_.hysteresisRetentionFrames;
            } else {
                snapshot.hysteresis_.remainingFrames = saturatingToUint32(
                    hysteresisUntilFrame_ - hysteresisFrame + 1u);
            }
        }
        return snapshot;
    }

    WorkItem snapshotNow(const Entry& entry) const {
        return snapshotOf(entry, lastCompletedFrame_, frameIndex_);
    }

    void clearHysteresis() {
        hysteresisActive_ = false;
        hysteresisHasIdentity_ = false;
        hysteresisActivationFrame_ = 0u;
        hysteresisUntilFrame_ = 0u;
        hysteresisVisibilityBand_ = 0u;
        hysteresisDetailBand_ = 0u;
        hysteresisIdentity_ = WorkIdentity{};
    }

    bool hysteresisRetainsAt(std::uint64_t frame) const {
        return hysteresisActive_ && frame > hysteresisActivationFrame_ &&
               frame <= hysteresisUntilFrame_;
    }

    void clearStickyIdentityIf(const WorkIdentity& identity) {
        if (hysteresisActive_ && hysteresisHasIdentity_ &&
            hysteresisIdentity_ == identity)
            clearHysteresis();
    }

    void ensureEpochCleanup(std::uint64_t epoch) {
        auto queueIt = queuesByEpoch_.find(epoch);
        if (queueIt != queuesByEpoch_.end() && queueIt->second.count == 0u)
            queuesByEpoch_.erase(queueIt);
        auto identitiesIt = queuedIdentitiesByEpoch_.find(epoch);
        if (identitiesIt != queuedIdentitiesByEpoch_.end() &&
            identitiesIt->second.empty())
            queuedIdentitiesByEpoch_.erase(identitiesIt);
    }

    void removeExpansion(Entry& entry) {
        if (!entry.inExpansionSet) return;
        auto epochIt = expansionByEpoch_.find(entry.expansionEpoch);
        if (epochIt != expansionByEpoch_.end()) {
            epochIt->second.erase(
                QueueNode{entry.expansionPriority, entry.item.identity_});
            if (epochIt->second.empty())
                expansionByEpoch_.erase(epochIt);
        }
        entry.inExpansionSet = false;
        entry.expansionEpoch = 0u;
        entry.expansionPriority = CellPriority{};
    }

    void addExpansion(Entry& entry, std::uint64_t epoch,
                      const CellPriority& priority) {
        if (entry.inExpansionSet) removeExpansion(entry);
        auto& set = expansionByEpoch_[epoch];
        set.insert(QueueNode{priority, entry.item.identity_});
        entry.inExpansionSet = true;
        entry.expansionEpoch = epoch;
        entry.expansionPriority = priority;
    }

    void enqueue(Entry& entry, std::uint64_t epoch,
                 const CellPriority& priority, std::uint64_t startFrame) {
        entry.queued = true;
        entry.queuedEpoch = epoch;
        entry.queuedStartFrame = startFrame;
        entry.queuePriority = priority;
        entry.item.priority_ = priority;
        entry.item.hasEvaluatedPriority_ = true;
        EpochQueues& epochQueues = queuesByEpoch_[epoch];
        ++epochQueues.count;
        Bucket& bucket =
            epochQueues.bands[priority.visibilityBand()]
                           [priority.detailDeficitBand()];
        bucket.items.insert(QueueNode{priority, entry.item.identity_});
        queuedIdentitiesByEpoch_[epoch].insert(entry.item.identity_);
        fairnessIndex_.insert(
            FairnessNode{startFrame, priority, entry.item.identity_});
    }

    void removeFromQueue(Entry& entry) {
        if (!entry.queued) return;
        auto epochIt = queuesByEpoch_.find(entry.queuedEpoch);
        if (epochIt != queuesByEpoch_.end()) {
            auto visibilityIt =
                epochIt->second.bands.find(entry.queuePriority.visibilityBand());
            if (visibilityIt != epochIt->second.bands.end()) {
                auto detailIt = visibilityIt->second.find(
                    entry.queuePriority.detailDeficitBand());
                if (detailIt != visibilityIt->second.end()) {
                    detailIt->second.items.erase(QueueNode{
                        entry.queuePriority, entry.item.identity_});
                    if (detailIt->second.items.empty())
                        visibilityIt->second.erase(detailIt);
                }
                if (visibilityIt->second.empty())
                    epochIt->second.bands.erase(visibilityIt);
            }
            if (epochIt->second.count > 0u) --epochIt->second.count;
        }
        auto identitiesIt = queuedIdentitiesByEpoch_.find(entry.queuedEpoch);
        if (identitiesIt != queuedIdentitiesByEpoch_.end())
            identitiesIt->second.erase(entry.item.identity_);
        fairnessIndex_.erase(FairnessNode{entry.queuedStartFrame,
                                          entry.queuePriority,
                                          entry.item.identity_});
        entry.queued = false;
        ensureEpochCleanup(entry.queuedEpoch);
    }

    bool hasStaleQueued() const {
        for (const auto& [epoch, queues] : queuesByEpoch_) {
            if (hasEpoch_ && epoch == currentEpochSnapshotId_) continue;
            if (queues.count > 0u) return true;
        }
        return false;
    }

    std::optional<WorkIdentity> pickStaleIdentity() const {
        for (const auto& [epoch, queues] : queuesByEpoch_) {
            if (hasEpoch_ && epoch == currentEpochSnapshotId_) continue;
            if (queues.count == 0u || queues.bands.empty()) continue;
            const DetailBands& details = queues.bands.begin()->second;
            if (details.empty()) continue;
            const Bucket& bucket = details.begin()->second;
            if (bucket.items.empty()) continue;
            return bucket.items.begin()->identity;
        }
        return std::nullopt;
    }

    std::optional<WorkIdentity> pickPendingIdentity() const {
        if (pendingNew_.empty()) return std::nullopt;
        return *pendingNew_.begin();
    }

    std::optional<WorkIdentity> pickFairnessRefreshIdentity(
        std::uint64_t frame) const {
        if (!hasEpoch_) return std::nullopt;
        auto identitiesIt = queuedIdentitiesByEpoch_.find(currentEpochSnapshotId_);
        if (identitiesIt == queuedIdentitiesByEpoch_.end() ||
            identitiesIt->second.empty())
            return std::nullopt;
        const auto& identities = identitiesIt->second;
        auto it = identities.begin();
        if (refreshCursorValid_) {
            auto next = identities.upper_bound(refreshCursor_);
            it = next == identities.end() ? identities.begin() : next;
        }
        const std::size_t count = identities.size();
        for (std::size_t i = 0u; i < count; ++i) {
            const WorkIdentity identity = *it;
            auto entryIt = entries_.find(identity);
            if (entryIt != entries_.end() && entryValidQueued(entryIt->second) &&
                entryIt->second.queuedEpoch == currentEpochSnapshotId_ &&
                entryIt->second.lastEvaluatedFrame != frame)
                return identity;
            ++it;
            if (it == identities.end()) it = identities.begin();
        }
        return std::nullopt;
    }

    std::optional<std::pair<WorkIdentity, EvalSource>> pickEvaluationSource(
        std::uint64_t frame, std::size_t refreshRemaining) const {
        for (int attempt = 0; attempt < 3; ++attempt) {
            const int source = (evalSourceCursor_ + attempt) % 3;
            if (source == 0) {
                if (auto identity = pickStaleIdentity())
                    return std::pair{*identity, EvalSource::StaleRefresh};
            } else if (source == 1) {
                if (auto identity = pickPendingIdentity())
                    return std::pair{*identity, EvalSource::PendingNew};
            } else if (refreshRemaining > 0u) {
                if (auto identity = pickFairnessRefreshIdentity(frame))
                    return std::pair{*identity, EvalSource::FairnessRefresh};
            }
        }
        return std::nullopt;
    }

    void removeQueuedIdentityEverywhere(const WorkIdentity& identity) {
        bool removedQueuedItem = false;
        for (auto& [epoch, identities] : queuedIdentitiesByEpoch_)
            identities.erase(identity);
        for (auto it = fairnessIndex_.begin(); it != fairnessIndex_.end();) {
            if (it->identity == identity)
                it = fairnessIndex_.erase(it);
            else
                ++it;
        }
        for (auto& [epoch, queues] : queuesByEpoch_) {
            for (auto visibilityIt = queues.bands.begin();
                 visibilityIt != queues.bands.end();) {
                auto& details = visibilityIt->second;
                for (auto detailIt = details.begin();
                     detailIt != details.end();) {
                    auto& items = detailIt->second.items;
                    for (auto it = items.begin(); it != items.end();) {
                        if (it->identity == identity) {
                            it = items.erase(it);
                            if (queues.count > 0u) --queues.count;
                            removedQueuedItem = true;
                        } else {
                            ++it;
                        }
                    }
                    if (items.empty())
                        detailIt = details.erase(detailIt);
                    else
                        ++detailIt;
                }
                if (details.empty())
                    visibilityIt = queues.bands.erase(visibilityIt);
                else
                    ++visibilityIt;
            }
        }
        if (removedQueuedItem && queuedValidCount_ > 0u) --queuedValidCount_;
    }

    void processEvaluationCandidate(const WorkIdentity& identity,
                                    EvalSource source,
                                    const CameraPriorityEvaluator& evaluator,
                                    std::uint64_t frame,
                                    std::uint64_t& consumedEval,
                                    std::uint64_t& invalidThisFrame) {
        auto entryIt = entries_.find(identity);
        if (entryIt == entries_.end()) {
            if (source == EvalSource::PendingNew)
                pendingNew_.erase(identity);
            return;
        }
        Entry& entry = entryIt->second;

        if (source == EvalSource::PendingNew) {
            pendingNew_.erase(identity);
            if (entry.item.state_ != WorkState::Pending) return;
        } else if (source == EvalSource::StaleRefresh) {
            if (!entryValidQueued(entry) ||
                (hasEpoch_ && entry.queuedEpoch == currentEpochSnapshotId_))
                return;
        } else {
            if (!entryValidQueued(entry) ||
                entry.queuedEpoch != currentEpochSnapshotId_)
                return;
            refreshCursor_ = identity;
            refreshCursorValid_ = true;
        }

        CellPriorityInput input = entry.item.cellInput_;
        std::uint64_t deferredFrames = 0u;
        if (source == EvalSource::PendingNew) {
            deferredFrames = 0u;
        } else {
            deferredFrames = deferredFramesFor(entry);
        }
        const std::uint32_t bucket = fairnessBucketFor(deferredFrames);
        input.fairnessAgeBucket = bucket;
        entry.item.cellInput_ = input;

        const CellPriority result = evaluator.evaluate(input);
        ++consumedEval;
        entry.lastEvaluatedFrame = frame;

        const bool wasQueued = entry.queued;
        const bool wasStale =
            wasQueued && hasEpoch_ &&
            entry.queuedEpoch != currentEpochSnapshotId_;
        if (wasQueued) removeFromQueue(entry);
        if (entry.inExpansionSet) removeExpansion(entry);

        entry.item.priority_ = result;
        entry.item.hasEvaluatedPriority_ = true;
        ++entry.item.revision_;

        if (!result.valid()) {
            if (entry.item.state_ == WorkState::Pending)
                --pendingCount_;
            else if (entry.item.state_ == WorkState::Ready && wasQueued)
                --queuedValidCount_;
            entry.item.state_ = WorkState::Invalid;
            entry.item.fairness_.deferredFrames = 0u;
            entry.item.fairness_.bucket = 0u;
            entry.queued = false;
            ++invalidWorkCount_;
            ++invalidThisFrame;
            clearStickyIdentityIf(identity);
            return;
        }

        if (entry.item.state_ == WorkState::Pending) {
            --pendingCount_;
            ++queuedValidCount_;
        }
        entry.item.state_ = WorkState::Ready;
        entry.item.fairness_.deferredFrames =
            saturatingToUint32(deferredFrames);
        entry.item.fairness_.bucket = bucket;

        std::uint64_t startFrame = entry.queuedStartFrame;
        if (source == EvalSource::PendingNew || startFrame == 0u ||
            (wasStale && startFrame == 0u))
            startFrame = frame;
        if (source == EvalSource::PendingNew) startFrame = frame;
        enqueue(entry, currentEpochSnapshotId_, result, startFrame);
        if (entry.item.expandable_ && !entry.item.expansionRequested_)
            addExpansion(entry, currentEpochSnapshotId_, result);
    }

    WorkIdentity pickBestIdentityFromEpoch(
        std::uint64_t epoch) const {
        auto epochIt = queuesByEpoch_.find(epoch);
        if (epochIt == queuesByEpoch_.end() || epochIt->second.count == 0u ||
            epochIt->second.bands.empty())
            return WorkIdentity{};
        const auto& details = epochIt->second.bands.begin()->second;
        if (details.empty()) return WorkIdentity{};
        const auto& bucket = details.begin()->second;
        if (bucket.items.empty()) return WorkIdentity{};
        return bucket.items.begin()->identity;
    }

    std::optional<WorkIdentity> pickGroupIdentity(
        std::uint64_t epoch, std::uint32_t visibilityBand,
        std::uint32_t detailBand) const {
        auto epochIt = queuesByEpoch_.find(epoch);
        if (epochIt == queuesByEpoch_.end()) return std::nullopt;
        auto visibilityIt = epochIt->second.bands.find(visibilityBand);
        if (visibilityIt == epochIt->second.bands.end()) return std::nullopt;
        auto detailIt = visibilityIt->second.find(detailBand);
        if (detailIt == visibilityIt->second.end()) return std::nullopt;
        if (detailIt->second.items.empty()) return std::nullopt;
        return detailIt->second.items.begin()->identity;
    }

    std::optional<WorkIdentity> pickFairnessCandidate(
        std::uint64_t frame) const {
        for (const FairnessNode& node : fairnessIndex_) {
            auto entryIt = entries_.find(node.identity);
            if (entryIt == entries_.end()) continue;
            const Entry& entry = entryIt->second;
            if (!entryValidQueued(entry)) continue;
            if (!hasEpoch_ || entry.queuedEpoch != currentEpochSnapshotId_)
                continue;
            const std::uint64_t deferred = deferredFramesFor(entry);
            if (deferred <
                static_cast<std::uint64_t>(
                    config_.fairnessQuotaMinDeferredFrames))
                continue;
            return node.identity;
        }
        return std::nullopt;
    }

    FrameScheduleResult rejectedResult(const CameraPrioritySnapshot& snapshot,
                                       const FrameBudget& budget,
                                       SchedulerStatus status) const {
        FrameScheduleResult result;
        result.status_ = status;
        result.snapshotValid_ = snapshot.valid();
        result.schedulerGeneration_ = generation_;
        result.frameIndex_ = frameIndex_;
        result.snapshotId_ = snapshot.snapshotId();
        result.initialBudget_ = budget;
        result.consumedBudget_ = FrameBudget::zero();
        result.remainingBudget_ =
            FrameBudget(remainingBudgetFor(budget.priorityEvaluation(), 0u),
                        remainingBudgetFor(budget.frontierExpansion(), 0u),
                        remainingBudgetFor(budget.workSelection(), 0u),
                        remainingBudgetFor(budget.dispatchUnits(), 0u));
        return result;
    }

    FrameScheduleResult beginFrame(const CameraPrioritySnapshot& snapshot,
                                   const FrameBudget& budget,
                                   std::uint64_t expectedGeneration) {
        if (expectedGeneration != 0u && expectedGeneration != generation_)
            return rejectedResult(snapshot, budget,
                                  SchedulerStatus::StaleGeneration);
        if (configStatus_ != SchedulerStatus::Ok)
            return rejectedResult(snapshot, budget,
                                  SchedulerStatus::InvalidConfiguration);
        if (!snapshot.valid())
            return rejectedResult(snapshot, budget,
                                  SchedulerStatus::InvalidSnapshot);

        const std::uint64_t frame = ++frameIndex_;

        if (!hasEpoch_ || snapshot.snapshotId() != currentEpochSnapshotId_) {
            hasEpoch_ = true;
            currentEpochSnapshotId_ = snapshot.snapshotId();
            refreshCursorValid_ = false;
            clearHysteresis();
        }
        if (hysteresisActive_ && frame > hysteresisUntilFrame_)
            clearHysteresis();

        if (config_.fairnessQuotaPeriodFrames == 0u) {
            fairnessQuotaPending_ = false;
        } else if (frame % config_.fairnessQuotaPeriodFrames == 0u) {
            fairnessQuotaPending_ = true;
        }

        FrameScheduleResult result;
        result.status_ = SchedulerStatus::Ok;
        result.snapshotValid_ = true;
        result.schedulerGeneration_ = generation_;
        result.frameIndex_ = frame;
        result.snapshotId_ = snapshot.snapshotId();
        result.initialBudget_ = budget;

        std::uint64_t consumedEval = 0u;
        std::uint64_t consumedExpansion = 0u;
        std::uint64_t consumedDispatch = 0u;
        std::uint64_t examined = 0u;
        std::uint64_t expansions = 0u;
        std::uint64_t invalidThisFrame = 0u;
        bool dispatchBlockedByCost = false;

        const CameraPriorityEvaluator evaluator(snapshot);

        // Stage 1: priority evaluation (stale refresh + pending new + rolling
        // fairness bucket refresh), bounded by the evaluation budget.
        const std::uint64_t evalLimit = budget.priorityEvaluation();
        bool evalUnlimited = budget.priorityEvaluationUnlimited();
        std::size_t fairnessRefreshRemaining = 0u;
        if (hasEpoch_) {
            auto identitiesIt =
                queuedIdentitiesByEpoch_.find(currentEpochSnapshotId_);
            if (identitiesIt != queuedIdentitiesByEpoch_.end())
                fairnessRefreshRemaining = identitiesIt->second.size();
        }
        while (evalUnlimited || consumedEval < evalLimit) {
            const auto picked = pickEvaluationSource(
                frame, fairnessRefreshRemaining);
            if (!picked) break;
            ++examined;
            processEvaluationCandidate(picked->first, picked->second,
                                       evaluator, frame, consumedEval,
                                       invalidThisFrame);
            if (picked->second == EvalSource::FairnessRefresh) {
                refreshCursor_ = picked->first;
                refreshCursorValid_ = true;
                if (fairnessRefreshRemaining > 0u)
                    --fairnessRefreshRemaining;
            }
            evalSourceCursor_ = (static_cast<int>(picked->second) + 1) % 3;
        }

        // Stage 2: frontier expansion requests for current-epoch expandable
        // evaluated entries. Parent entries stay queued/eligible.
        const std::uint64_t expansionLimit = budget.frontierExpansion();
        const bool expansionUnlimited = budget.frontierExpansionUnlimited();
        while (hasEpoch_ &&
               (expansionUnlimited || consumedExpansion < expansionLimit)) {
            auto epochIt = expansionByEpoch_.find(currentEpochSnapshotId_);
            if (epochIt == expansionByEpoch_.end() ||
                epochIt->second.empty())
                break;
            auto nodeIt = epochIt->second.begin();
            const QueueNode node = *nodeIt;
            epochIt->second.erase(nodeIt);
            if (epochIt->second.empty())
                expansionByEpoch_.erase(epochIt);

            auto entryIt = entries_.find(node.identity);
            if (entryIt == entries_.end()) continue;
            Entry& entry = entryIt->second;
            if (entry.inExpansionSet &&
                entry.expansionEpoch == currentEpochSnapshotId_)
                removeExpansion(entry);
            if (!entryValidQueued(entry) &&
                entry.item.state_ != WorkState::Selected)
                continue;
            if (!entry.item.expandable_ || entry.item.expansionRequested_)
                continue;
            entry.item.expansionRequested_ = true;
            ++entry.item.revision_;
            result.expansionRequests_.push_back(snapshotOf(
                entry, lastCompletedFrame_, frame));
            ++expansions;
            ++consumedExpansion;
        }

        // Stage 3: work selection and weighted dispatch.
        const std::uint64_t selectionLimit = budget.workSelection();
        const bool selectionUnlimited = budget.workSelectionUnlimited();
        const std::uint64_t dispatchLimit = budget.dispatchUnits();
        const bool dispatchUnlimited = budget.dispatchUnitsUnlimited();

        auto canSelectAnother = [&]() {
            return selectionUnlimited || result.selected_.size() < selectionLimit;
        };
        auto dispatchFits = [&](std::uint64_t cost) {
            if (dispatchUnlimited)
                return consumedDispatch <=
                       std::numeric_limits<std::uint64_t>::max() - cost;
            if (consumedDispatch >= dispatchLimit) return false;
            return cost <= dispatchLimit - consumedDispatch;
        };

        while (canSelectAnother()) {
            std::optional<WorkIdentity> candidate;
            bool fromFairness = false;

            if (fairnessQuotaPending_) {
                candidate = pickFairnessCandidate(frame);
                if (candidate)
                    fromFairness = true;
                else
                    fairnessQuotaPending_ = false;
            }

            if (!candidate) {
                bool hysteresisRetaining = hysteresisRetainsAt(frame);
                if (hysteresisActive_ && !hysteresisRetaining &&
                    frame > hysteresisUntilFrame_)
                    clearHysteresis();

                if (hysteresisRetaining) {
                    bool groupHasWork = false;
                    if (hysteresisHasIdentity_) {
                        auto stickyIt =
                            entries_.find(hysteresisIdentity_);
                        if (stickyIt != entries_.end() &&
                            stickyIt->second.queued &&
                            stickyIt->second.queuedEpoch ==
                                currentEpochSnapshotId_ &&
                            groupMatches(stickyIt->second,
                                         hysteresisVisibilityBand_,
                                         hysteresisDetailBand_)) {
                            candidate = hysteresisIdentity_;
                            groupHasWork = true;
                        }
                    }
                    if (!candidate) {
                        if (auto groupCandidate = pickGroupIdentity(
                                currentEpochSnapshotId_,
                                hysteresisVisibilityBand_,
                                hysteresisDetailBand_)) {
                            candidate = groupCandidate;
                            groupHasWork = true;
                        }
                    }
                    if (!groupHasWork) clearHysteresis();
                }

                if (!candidate) {
                    const WorkIdentity best =
                        pickBestIdentityFromEpoch(currentEpochSnapshotId_);
                    if (best.valid()) candidate = best;
                }
            }

            if (!candidate) break;

            auto entryIt = entries_.find(*candidate);
            if (entryIt == entries_.end()) {
                ignoreMissingSelectionCandidate(*candidate);
                continue;
            }
            Entry& entry = entryIt->second;
            if (!entryValidQueued(entry) ||
                entry.queuedEpoch != currentEpochSnapshotId_) {
                if (entry.queued) removeFromQueue(entry);
                continue;
            }

            const std::uint64_t cost = entry.item.estimatedCostUnits_;
            if (!dispatchFits(cost)) {
                dispatchBlockedByCost = true;
                break;
            }

            removeFromQueue(entry);
            --queuedValidCount_;
            entry.item.state_ = WorkState::Selected;
            ++entry.item.revision_;
            entry.item.fairness_.deferredFrames = 0u;
            entry.item.fairness_.bucket = 0u;
            entry.item.fairness_.serviceCount =
                saturatingAdd32(entry.item.fairness_.serviceCount, 1u);
            entry.queuedStartFrame = 0u;

            if (!fromFairness) {
                if (hysteresisRetainsAt(frame)) {
                    hysteresisIdentity_ = entry.item.identity_;
                    hysteresisHasIdentity_ = true;
                } else if (!(hysteresisActive_ &&
                             frame == hysteresisActivationFrame_)) {
                    if (config_.hysteresisRetentionFrames > 0u &&
                        entry.item.priority_.valid()) {
                        hysteresisActive_ = true;
                        hysteresisHasIdentity_ = true;
                        hysteresisActivationFrame_ = frame;
                        hysteresisUntilFrame_ =
                            saturatingAdd(
                                frame,
                                config_.hysteresisRetentionFrames);
                        hysteresisVisibilityBand_ =
                            entry.item.priority_.visibilityBand();
                        hysteresisDetailBand_ =
                            entry.item.priority_.detailDeficitBand();
                        hysteresisIdentity_ = entry.item.identity_;
                    } else {
                        clearHysteresis();
                    }
                }
            }

            if (fromFairness) fairnessQuotaPending_ = false;

            consumedDispatch = saturatingAdd(consumedDispatch, cost);
            result.selected_.push_back(
                snapshotOf(entry, lastCompletedFrame_, frame));
        }

        const std::uint64_t selectedCount =
            static_cast<std::uint64_t>(result.selected_.size());
        result.consumedBudget_ = FrameBudget(
            consumedEval, consumedExpansion, selectedCount, consumedDispatch);
        result.remainingBudget_ = FrameBudget(
            remainingBudgetFor(budget.priorityEvaluation(), consumedEval),
            remainingBudgetFor(budget.frontierExpansion(), consumedExpansion),
            remainingBudgetFor(budget.workSelection(), selectedCount),
            remainingBudgetFor(budget.dispatchUnits(), consumedDispatch));
        result.candidatesExamined_ = examined;
        result.candidatesEvaluated_ = consumedEval;
        result.frontierExpansions_ = expansions;
        result.invalidItems_ = invalidThisFrame;
        result.priorityEvaluationExhausted_ =
            !evalUnlimited && consumedEval >= evalLimit;
        result.frontierExpansionExhausted_ =
            !expansionUnlimited && consumedExpansion >= expansionLimit;
        result.workSelectionExhausted_ =
            !selectionUnlimited && selectedCount >= selectionLimit;
        result.dispatchExhausted_ =
            !dispatchUnlimited &&
            (consumedDispatch >= dispatchLimit || dispatchBlockedByCost);

        lastCompletedFrame_ = frame;
        result.deferredItems_ =
            static_cast<std::uint64_t>(pendingCount_) +
            static_cast<std::uint64_t>(queuedValidCount_);
        return result;
    }

    void ignoreMissingSelectionCandidate(const WorkIdentity& identity) {
        removeQueuedIdentityEverywhere(identity);
        ensureEpochCleanup(currentEpochSnapshotId_);
        (void)identity;
    }
};

HierarchicalWorkScheduler::HierarchicalWorkScheduler(
    const SchedulerConfig& config)
    : impl_(std::make_unique<HierarchicalWorkSchedulerImpl>(config)) {}

HierarchicalWorkScheduler::~HierarchicalWorkScheduler() = default;

SchedulerStatus HierarchicalWorkScheduler::configStatus() const {
    return impl_->configStatus_;
}

const SchedulerConfig& HierarchicalWorkScheduler::config() const {
    return impl_->config_;
}

std::uint64_t HierarchicalWorkScheduler::generation() const {
    return impl_->generation_;
}

std::uint64_t HierarchicalWorkScheduler::frameIndex() const {
    return impl_->frameIndex_;
}

SchedulerStatus HierarchicalWorkScheduler::insertCandidate(
    const WorkCandidateInput& candidate, std::uint64_t expectedGeneration) {
    if (expectedGeneration != 0u &&
        expectedGeneration != impl_->generation_)
        return SchedulerStatus::StaleGeneration;
    if (impl_->configStatus_ != SchedulerStatus::Ok)
        return SchedulerStatus::InvalidConfiguration;

    const CellPriorityInput& cell = candidate.cell;
    if (cell.layerId == CellPriorityInput::kInvalidLayerId ||
        cell.workId == CellPriorityInput::kInvalidWorkId)
        return SchedulerStatus::InvalidIdentity;
    const WorkIdentity identity(cell.morton, cell.layerId, cell.workId);
    if (!identity.valid()) return SchedulerStatus::InvalidIdentity;

    const auto workClassValue = static_cast<std::uint8_t>(candidate.workClass);
    if (workClassValue >
        static_cast<std::uint8_t>(WorkClass::Auxiliary))
        return SchedulerStatus::InvalidWorkClass;
    if (candidate.estimatedCostUnits == 0u)
        return SchedulerStatus::InvalidCost;

    if (candidate.hasParent) {
        auto parentIt = impl_->entries_.find(candidate.parent);
        if (parentIt == impl_->entries_.end() ||
            candidate.parent == identity ||
            candidate.parent.layerId() != cell.layerId ||
            !candidate.parent.mortonCode().isAncestorOf(cell.morton))
            return SchedulerStatus::InvalidParent;
    }

    if (impl_->entries_.find(identity) != impl_->entries_.end())
        return SchedulerStatus::DuplicateWork;

    HierarchicalWorkSchedulerImpl::Entry entry;
    entry.item.identity_ = identity;
    if (candidate.hasParent) entry.item.parent_ = candidate.parent;
    entry.item.state_ = WorkState::Pending;
    entry.item.workClass_ = candidate.workClass;
    entry.item.estimatedCostUnits_ = candidate.estimatedCostUnits;
    entry.item.cellInput_ = cell;
    entry.item.cellInput_.fairnessAgeBucket = 0u;
    entry.item.hasEvaluatedPriority_ = false;
    entry.item.fairness_ = FairnessState{};
    entry.item.hysteresis_ = HysteresisState{};
    entry.item.generation_ = impl_->generation_;
    entry.item.revision_ = 1u;
    entry.item.expandable_ = candidate.expandable;
    entry.item.expansionRequested_ = false;

    auto [insertedIt, inserted] =
        impl_->entries_.emplace(identity, std::move(entry));
    (void)inserted;
    if (candidate.hasParent) {
        auto parentIt = impl_->entries_.find(candidate.parent);
        if (parentIt != impl_->entries_.end()) {
            ++parentIt->second.item.childCount_;
            parentIt->second.children.insert(identity);
        }
    }
    impl_->pendingNew_.insert(identity);
    ++impl_->pendingCount_;
    return SchedulerStatus::Ok;
}

SchedulerStatus HierarchicalWorkScheduler::cancelWork(
    const WorkIdentity& identity, std::uint64_t expectedGeneration) {
    if (expectedGeneration != 0u &&
        expectedGeneration != impl_->generation_)
        return SchedulerStatus::StaleGeneration;
    if (impl_->configStatus_ != SchedulerStatus::Ok)
        return SchedulerStatus::InvalidConfiguration;
    auto entryIt = impl_->entries_.find(identity);
    if (entryIt == impl_->entries_.end())
        return SchedulerStatus::UnknownWork;
    HierarchicalWorkSchedulerImpl::Entry& entry = entryIt->second;
    switch (entry.item.state_) {
        case WorkState::Pending:
            impl_->pendingNew_.erase(identity);
            --impl_->pendingCount_;
            break;
        case WorkState::Ready:
            impl_->removeFromQueue(entry);
            --impl_->queuedValidCount_;
            break;
        case WorkState::Selected:
            break;
        case WorkState::Cancelled:
            return SchedulerStatus::Ok;
        case WorkState::Completed:
        case WorkState::Invalid:
        case WorkState::Deferred:
            return SchedulerStatus::InvalidState;
    }
    impl_->removeExpansion(entry);
    entry.item.state_ = WorkState::Cancelled;
    entry.item.fairness_.deferredFrames = 0u;
    entry.item.fairness_.bucket = 0u;
    entry.queuedStartFrame = 0u;
    ++entry.item.revision_;
    impl_->clearStickyIdentityIf(identity);
    return SchedulerStatus::Ok;
}

SchedulerStatus HierarchicalWorkScheduler::completeWork(
    const WorkIdentity& identity, std::uint64_t expectedGeneration) {
    if (expectedGeneration != 0u &&
        expectedGeneration != impl_->generation_)
        return SchedulerStatus::StaleGeneration;
    if (impl_->configStatus_ != SchedulerStatus::Ok)
        return SchedulerStatus::InvalidConfiguration;
    auto entryIt = impl_->entries_.find(identity);
    if (entryIt == impl_->entries_.end())
        return SchedulerStatus::UnknownWork;
    HierarchicalWorkSchedulerImpl::Entry& entry = entryIt->second;
    if (entry.item.state_ != WorkState::Selected)
        return SchedulerStatus::InvalidState;
    entry.item.state_ = WorkState::Completed;
    entry.item.fairness_.deferredFrames = 0u;
    entry.item.fairness_.bucket = 0u;
    entry.queuedStartFrame = 0u;
    ++entry.item.revision_;
    impl_->removeExpansion(entry);
    impl_->clearStickyIdentityIf(identity);
    return SchedulerStatus::Ok;
}

SchedulerStatus HierarchicalWorkScheduler::resumeWork(
    const WorkIdentity& identity, std::uint64_t expectedGeneration) {
    if (expectedGeneration != 0u &&
        expectedGeneration != impl_->generation_)
        return SchedulerStatus::StaleGeneration;
    if (impl_->configStatus_ != SchedulerStatus::Ok)
        return SchedulerStatus::InvalidConfiguration;
    auto entryIt = impl_->entries_.find(identity);
    if (entryIt == impl_->entries_.end())
        return SchedulerStatus::UnknownWork;
    HierarchicalWorkSchedulerImpl::Entry& entry = entryIt->second;
    if (entry.item.state_ != WorkState::Selected &&
        entry.item.state_ != WorkState::Cancelled)
        return SchedulerStatus::InvalidState;
    impl_->removeExpansion(entry);
    entry.item.state_ = WorkState::Pending;
    entry.item.fairness_.deferredFrames = 0u;
    entry.item.fairness_.bucket = 0u;
    entry.item.cellInput_.fairnessAgeBucket = 0u;
    entry.queuedStartFrame = 0u;
    entry.queued = false;
    entry.lastEvaluatedFrame = 0u;
    ++entry.item.revision_;
    impl_->pendingNew_.insert(identity);
    ++impl_->pendingCount_;
    return SchedulerStatus::Ok;
}

FrameScheduleResult HierarchicalWorkScheduler::beginFrame(
    const CameraPrioritySnapshot& snapshot, const FrameBudget& budget,
    std::uint64_t expectedGeneration) {
    return impl_->beginFrame(snapshot, budget, expectedGeneration);
}

std::optional<WorkItem> HierarchicalWorkScheduler::findWork(
    const WorkIdentity& identity) const {
    auto entryIt = impl_->entries_.find(identity);
    if (entryIt == impl_->entries_.end()) return std::nullopt;
    return impl_->snapshotNow(entryIt->second);
}

std::vector<WorkIdentity> HierarchicalWorkScheduler::childrenOf(
    const WorkIdentity& identity) const {
    auto entryIt = impl_->entries_.find(identity);
    if (entryIt == impl_->entries_.end()) return {};
    return std::vector<WorkIdentity>(entryIt->second.children.begin(),
                                     entryIt->second.children.end());
}

std::size_t HierarchicalWorkScheduler::workCount() const {
    return impl_->entries_.size();
}

std::size_t HierarchicalWorkScheduler::pendingCount() const {
    return impl_->pendingCount_;
}

std::size_t HierarchicalWorkScheduler::queuedValidCount() const {
    return impl_->queuedValidCount_;
}

std::uint64_t HierarchicalWorkScheduler::invalidWorkCount() const {
    return impl_->invalidWorkCount_;
}

void HierarchicalWorkScheduler::clear() {
    impl_->entries_.clear();
    impl_->pendingNew_.clear();
    impl_->pendingCount_ = 0u;
    impl_->queuedValidCount_ = 0u;
    impl_->invalidWorkCount_ = 0u;
    impl_->queuesByEpoch_.clear();
    impl_->queuedIdentitiesByEpoch_.clear();
    impl_->fairnessIndex_.clear();
    impl_->expansionByEpoch_.clear();
    impl_->hasEpoch_ = false;
    impl_->currentEpochSnapshotId_ = 0u;
    impl_->refreshCursorValid_ = false;
    impl_->evalSourceCursor_ = 0;
    impl_->fairnessQuotaPending_ = false;
    impl_->lastCompletedFrame_ = impl_->frameIndex_;
    impl_->clearHysteresis();
}

void HierarchicalWorkScheduler::invalidateGeneration() {
    if (impl_->generation_ != std::numeric_limits<std::uint64_t>::max())
        ++impl_->generation_;
    impl_->entries_.clear();
    impl_->pendingNew_.clear();
    impl_->pendingCount_ = 0u;
    impl_->queuedValidCount_ = 0u;
    impl_->invalidWorkCount_ = 0u;
    impl_->queuesByEpoch_.clear();
    impl_->queuedIdentitiesByEpoch_.clear();
    impl_->fairnessIndex_.clear();
    impl_->expansionByEpoch_.clear();
    impl_->hasEpoch_ = false;
    impl_->currentEpochSnapshotId_ = 0u;
    impl_->refreshCursorValid_ = false;
    impl_->evalSourceCursor_ = 0;
    impl_->fairnessQuotaPending_ = false;
    impl_->lastCompletedFrame_ = impl_->frameIndex_;
    impl_->clearHysteresis();
}
