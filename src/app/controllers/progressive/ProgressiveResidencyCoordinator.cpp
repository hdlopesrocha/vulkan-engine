#include "src/app/controllers/progressive/ProgressiveResidencyCoordinator.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "src/app/controllers/progressive/ProgressiveGeometryEvidence.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyMapper.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityProvider.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"
#include "src/geometry/octree/residency/ChunkResidencyLease.hpp"

namespace {

WorkIdentity candidateIdentity(const WorkCandidateInput& candidate) {
    return WorkIdentity(candidate.cell.morton, candidate.cell.layerId,
                        candidate.cell.workId);
}

bool keyInList(const std::vector<ChunkKey>& keys, const ChunkKey& key) {
    for (const ChunkKey& value : keys) {
        if (value == key) return true;
    }
    return false;
}

std::array<WorkIdentity, 8> childIdentitiesFor(const WorkIdentity& parent) {
    std::array<WorkIdentity, 8> result{};
    for (int slot = 0; slot < 8; ++slot) {
        MortonCode childMorton;
        if (!parent.mortonCode().tryChild(static_cast<std::uint8_t>(slot),
                                          childMorton)) {
            result[static_cast<std::size_t>(slot)] = WorkIdentity{};
            continue;
        }
        const std::uint64_t workId =
            parent.workId() * 9u + static_cast<std::uint64_t>(slot + 1);
        result[static_cast<std::size_t>(slot)] =
            WorkIdentity(childMorton, parent.layerId(), workId);
    }
    return result;
}

}  // namespace

ProgressiveResidencyCoordinator::ProgressiveResidencyCoordinator(
    ChunkResidencyManager& manager, std::uint64_t sceneBindingToken,
    ContentEpochProvider contentEpochProvider,
    ProgressiveResidencyCoordinatorConfig config)
    : manager_(manager),
      sceneBindingToken_(sceneBindingToken),
      contentEpochProvider_(std::move(contentEpochProvider)),
      config_(std::move(config)),
      scheduler_(config_.schedulerConfig) {}

ProgressiveResidencyCoordinator::~ProgressiveResidencyCoordinator() {
    unbind();
}

ProgressiveStatus ProgressiveResidencyCoordinator::bind() {
    if (bound_.load(std::memory_order_acquire)) return ProgressiveStatus::Ok;
    if (!manager_.initialized()) return ProgressiveStatus::InvalidState;
    if (sceneBindingToken_ == 0u) return ProgressiveStatus::InvalidArgument;
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        eventQueue_.clear();
        eventOverflow_ = false;
        droppedEvents_ = 0u;
    }
    sourceInitialized_ = false;
    sourceSnapshotId_++;
    activeSourceState_.clear();
    activeComponents_ = ProgressiveSourceIdentityComponents{};
    activeIdentity_ = ProgressiveSourceIdentity{};
    lastContentEpoch_ = 0u;
    ++sourceSnapshotId_;
    // Each explicit bind is a new scene-binding lifetime token for source
    // identity purposes; increment the token component deterministically.
    sceneBindingToken_ += 1u;
    acceptingEvents_.store(true, std::memory_order_release);
    bound_.store(true, std::memory_order_release);
    manager_.addListener(this);
    return ProgressiveStatus::Ok;
}

void ProgressiveResidencyCoordinator::unbind() {
    if (!bound_.load(std::memory_order_acquire) &&
        !acceptingEvents_.load(std::memory_order_acquire))
        return;
    acceptingEvents_.store(false, std::memory_order_release);
    bound_.store(false, std::memory_order_release);
    manager_.removeListener(this);
    for (const auto& [key, owned] : ownedTickets_) {
        (void)key;
        (void)manager_.cancelLoadRequest(owned.ticket);
    }
    ownedTickets_.clear();
    activeSelected_.clear();
    bindings_.clear();
    allKeys_.clear();
    activeSourceState_.clear();
    activeComponents_ = ProgressiveSourceIdentityComponents{};
    activeIdentity_ = ProgressiveSourceIdentity{};
    sourceInitialized_ = false;
    (void)scheduler_.invalidateGeneration();
    progressive_ = ProgressiveRepresentationController{};
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        eventQueue_.clear();
        eventOverflow_ = false;
        droppedEvents_ = 0u;
    }
}

bool ProgressiveResidencyCoordinator::relevantKey(const ChunkKey& key) const {
    return allKeys_.find(key) != allKeys_.end();
}

void ProgressiveResidencyCoordinator::onChunkLifecycleEvent(
    const ChunkLifecycleEvent& event) {
    if (!acceptingEvents_.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(eventMutex_);
    if (eventQueue_.size() >= config_.maxLifecycleQueueEvents) {
        eventOverflow_ = true;
        ++droppedEvents_;
        return;
    }
    eventQueue_.push_back(event);
}

std::vector<ProgressiveResidencyCoordinator::RelevantState>
ProgressiveResidencyCoordinator::collectRelevantState() const {
    std::vector<RelevantState> result;
    result.reserve(allKeys_.size());
    for (const ChunkKey& key : allKeys_) {
        RelevantState state;
        state.key = key;
        ChunkResidencyRecord record;
        if (manager_.record(key, record)) {
            state.present = true;
            state.treeGeneration =
                record.tree ? record.tree->structureGeneration() : 0u;
            state.currentRevision = record.currentRevision;
            state.recordGeneration = record.generation;
            state.residency = record.residency;
            state.pendingDetach =
                record.pendingDetach ||
                record.pendingPageOutPhase != ChunkPageOutPhase::None ||
                record.pendingPageOutRequestId != 0u;
            state.pendingPageOutRequestId = record.pendingPageOutRequestId;
            state.loadInFlight =
                record.loadInFlight || record.pendingAttach ||
                record.residency == ChunkResidencyState::Loading;
            state.pendingAttach = record.pendingAttach;
        }
        result.push_back(state);
    }
    return result;
}

ProgressiveSourceIdentityResult
ProgressiveResidencyCoordinator::buildIdentity(
    const std::vector<RelevantState>& states,
    std::uint64_t contentEpoch) const {
    ProgressiveSourceIdentityRequest request;
    request.sceneBindingToken = sceneBindingToken_;
    request.contentEpoch = contentEpoch;
    request.sourceSnapshotId = sourceSnapshotId_;
    request.components.reserve(states.size());
    for (const RelevantState& state : states) {
        ProgressiveSourceComponent component;
        component.key = state.key;
        component.treeGeneration = state.treeGeneration;
        component.revision = state.currentRevision;
        request.components.push_back(component);
    }
    return ProgressiveSourceIdentityProvider::build(request);
}

bool ProgressiveResidencyCoordinator::ensureOrRefreshSource(
    ProgressiveResidencyPumpResult& result, bool forceInvalidation) {
    if (allKeys_.empty()) return false;
    const std::uint64_t contentEpoch =
        contentEpochProvider_ ? contentEpochProvider_() : 0u;
    const std::vector<RelevantState> states = collectRelevantState();
    if (!sourceInitialized_) {
        sourceInitialized_ = true;
        sourceSnapshotId_++;
        ProgressiveSourceIdentityResult built =
            buildIdentity(states, contentEpoch);
        if (!built.ok) {
            lastDiagnostic_ = built.error;
            return false;
        }
        activeSourceState_ = states;
        activeIdentity_ = built.identity;
        activeComponents_ = built.components;
        lastContentEpoch_ = contentEpoch;
        (void)progressive_.setSourceIdentity(activeIdentity_);
        result.sourceContentEpoch = contentEpoch;
        return false;
    }
    if (states != activeSourceState_ || forceInvalidation) {
        invalidateSource(states, contentEpoch, result);
        return true;
    }
    lastContentEpoch_ = contentEpoch;
    result.sourceContentEpoch = contentEpoch;
    return false;
}

void ProgressiveResidencyCoordinator::invalidateSource(
    const std::vector<RelevantState>& newState, std::uint64_t contentEpoch,
    ProgressiveResidencyPumpResult& result) {
    sourceSnapshotId_++;
    ProgressiveSourceIdentityResult built = buildIdentity(newState, contentEpoch);
    if (!built.ok) {
        lastDiagnostic_ = built.error;
        return;
    }
    activeSourceState_ = newState;
    activeIdentity_ = built.identity;
    activeComponents_ = built.components;
    lastContentEpoch_ = contentEpoch;
    ++result.sourceInvalidations;
    result.sourceContentEpoch = contentEpoch;
    (void)progressive_.setSourceIdentity(activeIdentity_);
    (void)scheduler_.invalidateGeneration();
    ++result.schedulerGenerationInvalidations;
    activeSelected_.clear();
    // Keep only owned tickets whose chunk is still Loading; consumed tickets
    // are removed by manager completion events and cannot be cancelled again.
    for (auto it = ownedTickets_.begin(); it != ownedTickets_.end();) {
        const RelevantState* state = nullptr;
        for (const RelevantState& candidate : activeSourceState_) {
            if (candidate.key == it->first) {
                state = &candidate;
                break;
            }
        }
        if (state == nullptr || !state->present ||
            state->residency != ChunkResidencyState::Loading ||
            !state->loadInFlight) {
            it = ownedTickets_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto& [identity, binding] : bindings_) {
        (void)identity;
        if (binding.cancelled) continue;
        binding.registered = false;
        if (binding.terminal) continue;
        binding.representationDone = false;
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Registered;
        binding.diagnostic.schedulerSelected = false;
        binding.diagnostic.ownedTicket = 0u;
    }
}

bool ProgressiveResidencyCoordinator::processEvents(
    ProgressiveResidencyPumpResult& result, bool& needResync) {
    needResync = false;
    bool forceInvalidation = false;
    std::vector<ChunkLifecycleEvent> events;
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        if (eventOverflow_) {
            result.lifecycleEventsDropped += droppedEvents_;
            droppedEvents_ = 0u;
            eventOverflow_ = false;
            eventQueue_.clear();
            needResync = true;
            ++result.overflowResyncs;
        }
        const std::size_t take =
            std::min(config_.maxLifecycleEventsPerPump, eventQueue_.size());
        events.reserve(take);
        for (std::size_t i = 0; i < take; ++i) {
            events.push_back(std::move(eventQueue_.front()));
            eventQueue_.pop_front();
        }
    }
    result.lifecycleEventsProcessed += events.size();
    for (const ChunkLifecycleEvent& event : events) {
        if (!relevantKey(event.key)) continue;
        ++result.relevantLifecycleEvents;
        if (event.kind == ChunkLifecycleEvent::Kind::PageInFailed) {
            ++result.loadFailuresObserved;
            for (auto& [identity, binding] : bindings_) {
                (void)identity;
                if (binding.cancelled || binding.terminal) continue;
                if (!keyInList(binding.request.requiredChunks, event.key))
                    continue;
                ++binding.retryCount;
                binding.diagnostic.retryCount = binding.retryCount;
            }
        }
        switch (event.kind) {
            case ChunkLifecycleEvent::Kind::Registered:
            case ChunkLifecycleEvent::Kind::Dirty:
            case ChunkLifecycleEvent::Kind::PageOutRequested:
            case ChunkLifecycleEvent::Kind::PageOutCompleted:
            case ChunkLifecycleEvent::Kind::PageOutAborted:
            case ChunkLifecycleEvent::Kind::PageInRequested:
            case ChunkLifecycleEvent::Kind::PageInCompleted:
            case ChunkLifecycleEvent::Kind::PageInFailed:
            case ChunkLifecycleEvent::Kind::Unregistered:
                forceInvalidation = true;
                break;
            case ChunkLifecycleEvent::Kind::SaveRequested:
            case ChunkLifecycleEvent::Kind::Saved:
            case ChunkLifecycleEvent::Kind::SaveFailed:
                break;
        }
    }
    return forceInvalidation;
}

void ProgressiveResidencyCoordinator::autoReRegisterBindings(
    ProgressiveResidencyPumpResult& result) {
    const bool freshBaseValid =
        progressive_.hasValidRepresentation() &&
        progressive_.current().initialized() &&
        progressive_.sourceIdentity() == activeIdentity_ &&
        progressive_.current().sourceIdentity() == activeIdentity_;
    for (auto& [identity, binding] : bindings_) {
        (void)identity;
        if (binding.cancelled || binding.terminal || binding.registered)
            continue;
        const bool canRegister = binding.request.baseCapture || freshBaseValid;
        if (!canRegister) continue;
        const SchedulerStatus status = scheduler_.insertCandidate(
            binding.candidate, scheduler_.generation());
        if (status == SchedulerStatus::Ok ||
            status == SchedulerStatus::DuplicateWork) {
            binding.registered = true;
            binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Scheduled;
            if (status == SchedulerStatus::Ok) ++result.workRegistered;
        } else {
            binding.diagnostic.message = schedulerStatusName(status);
            lastDiagnostic_ = binding.diagnostic.message;
        }
    }
}

SchedulerStatus ProgressiveResidencyCoordinator::registerWork(
    const WorkCandidateInput& candidate,
    const ProgressiveResidencyWorkRequest& request,
    std::uint64_t expectedSchedulerGeneration) {
    if (!bound()) return SchedulerStatus::InvalidState;
    if (expectedSchedulerGeneration != 0u &&
        expectedSchedulerGeneration != scheduler_.generation())
        return SchedulerStatus::StaleGeneration;
    const WorkIdentity identity = candidateIdentity(candidate);
    if (!identity.valid() || !(identity == request.workIdentity) ||
        request.requiredChunks.empty() || !request.parentIdentity.valid() ||
        request.parentIdentity.layerId() != identity.layerId())
        return SchedulerStatus::InvalidArgument;
    for (const ChunkKey& key : request.requiredChunks) {
        if (key.layerId != identity.layerId()) return SchedulerStatus::InvalidArgument;
    }
    if (request.baseCapture) {
        if (!request.parentIdentity.mortonCode().isRoot() ||
            !request.parentPath.empty())
            return SchedulerStatus::InvalidArgument;
    } else {
        if (request.parentIdentity.mortonCode().depth() != request.parentPath.size())
            return SchedulerStatus::InvalidArgument;
        std::array<std::uint8_t, MortonCode::kMaxDepth> path{};
        std::uint32_t count = 0u;
        path = request.parentIdentity.mortonCode().octantPath(count);
        for (std::size_t i = 0; i < request.parentPath.size(); ++i) {
            if (request.parentPath[i] > 7u || request.parentPath[i] != path[i])
                return SchedulerStatus::InvalidArgument;
        }
    }
    if (bindings_.find(identity) != bindings_.end())
        return SchedulerStatus::DuplicateWork;
    if (bindings_.size() >= config_.maxPendingWorkBindings) {
        lastDiagnostic_ = "pending work binding capacity reached";
        return SchedulerStatus::InvalidState;
    }
    std::vector<ChunkKey> keys = request.requiredChunks;
    std::sort(keys.begin(), keys.end());
    if (std::adjacent_find(keys.begin(), keys.end()) != keys.end())
        return SchedulerStatus::InvalidArgument;

    const bool freshBaseValid =
        progressive_.hasValidRepresentation() &&
        progressive_.current().initialized() &&
        progressive_.sourceIdentity() == activeIdentity_ &&
        progressive_.current().sourceIdentity() == activeIdentity_;
    bool insertNow = request.baseCapture || freshBaseValid;
    if (insertNow) {
        const SchedulerStatus status = scheduler_.insertCandidate(
            candidate, expectedSchedulerGeneration);
        if (status != SchedulerStatus::Ok) return status;
    }
    Binding binding;
    binding.request = request;
    binding.candidate = candidate;
    binding.registered = insertNow;
    binding.diagnostic.phase = insertNow
                                   ? ProgressiveResidencyWorkPhase::Scheduled
                                   : ProgressiveResidencyWorkPhase::Registered;
    bindings_.emplace(identity, std::move(binding));
    for (const ChunkKey& key : keys) allKeys_.insert(key);
    return SchedulerStatus::Ok;
}

SchedulerStatus ProgressiveResidencyCoordinator::completeWork(
    const WorkIdentity& identity, std::uint64_t expectedSchedulerGeneration) {
    const SchedulerStatus status =
        scheduler_.completeWork(identity, expectedSchedulerGeneration);
    if (status != SchedulerStatus::Ok) return status;
    auto it = bindings_.find(identity);
    if (it != bindings_.end()) {
        it->second.representationDone = true;
        it->second.diagnostic.phase = ProgressiveResidencyWorkPhase::Completed;
        it->second.diagnostic.schedulerSelected = false;
    }
    activeSelected_.erase(identity);
    return SchedulerStatus::Ok;
}

void ProgressiveResidencyCoordinator::cancelOwnedTicket(const ChunkKey& key,
                                                        bool countCancellation,
                                                        ProgressiveResidencyPumpResult* result) {
    auto it = ownedTickets_.find(key);
    if (it == ownedTickets_.end()) return;
    const std::uint64_t ticket = it->second.ticket;
    ownedTickets_.erase(it);
    const ChunkResult status = manager_.cancelLoadRequest(ticket);
    if (status.success && countCancellation && result != nullptr)
        ++result->pageInTicketsCancelled;
}

void ProgressiveResidencyCoordinator::releaseUnusedOwnedTicketFor(
    const ChunkKey& key, ProgressiveResidencyPumpResult* result) {
    // A ticket may be cancelled only when no non-cancelled/non-terminal
    // binding still requires that chunk and the chunk is still Loading. Other
    // subsystems' manager waiters are unaffected by cancelLoadRequest.
    for (const auto& [identity, binding] : bindings_) {
        (void)identity;
        if (binding.cancelled || binding.terminal) continue;
        if (keyInList(binding.request.requiredChunks, key)) return;
    }
    ChunkResidencyRecord record;
    if (!manager_.record(key, record) ||
        record.residency != ChunkResidencyState::Loading) {
        auto it = ownedTickets_.find(key);
        if (it != ownedTickets_.end()) ownedTickets_.erase(it);
        return;
    }
    cancelOwnedTicket(key, true, result);
}

SchedulerStatus ProgressiveResidencyCoordinator::cancelWork(
    const WorkIdentity& identity, std::uint64_t expectedSchedulerGeneration) {
    const SchedulerStatus status =
        scheduler_.cancelWork(identity, expectedSchedulerGeneration);
    if (status != SchedulerStatus::Ok) return status;
    auto it = bindings_.find(identity);
    if (it != bindings_.end()) {
        it->second.cancelled = true;
        it->second.diagnostic.phase = ProgressiveResidencyWorkPhase::Cancelled;
        it->second.diagnostic.schedulerSelected = false;
    }
    activeSelected_.erase(identity);
    for (const ChunkKey& key : it != bindings_.end()
                                   ? it->second.request.requiredChunks
                                   : std::vector<ChunkKey>{})
        releaseUnusedOwnedTicketFor(key, nullptr);
    return SchedulerStatus::Ok;
}

SchedulerStatus ProgressiveResidencyCoordinator::resumeWork(
    const WorkIdentity& identity, std::uint64_t expectedSchedulerGeneration) {
    const SchedulerStatus status =
        scheduler_.resumeWork(identity, expectedSchedulerGeneration);
    if (status != SchedulerStatus::Ok) return status;
    auto it = bindings_.find(identity);
    if (it != bindings_.end()) {
        it->second.cancelled = false;
        it->second.terminal = false;
        it->second.registered = true;
        it->second.representationDone = false;
        it->second.retryCount = 0u;
        it->second.diagnostic.phase = ProgressiveResidencyWorkPhase::Scheduled;
        it->second.diagnostic.retryCount = 0u;
        it->second.diagnostic.chunkError = ChunkErrorCode::Ok;
        it->second.diagnostic.message.clear();
    }
    return SchedulerStatus::Ok;
}

void ProgressiveResidencyCoordinator::processActiveSelected(
    ProgressiveResidencyPumpResult& result) {
    const std::vector<WorkIdentity> selected(activeSelected_.begin(),
                                             activeSelected_.end());
    for (const WorkIdentity& identity : selected) {
        if (!bound()) break;
        processWorkIdentity(identity, true, result);
    }
}

void ProgressiveResidencyCoordinator::processWorkIdentity(
    const WorkIdentity& identity, bool selected,
    ProgressiveResidencyPumpResult& result) {
    auto it = bindings_.find(identity);
    if (it == bindings_.end()) {
        if (selected) activeSelected_.erase(identity);
        return;
    }
    Binding& binding = it->second;
    if (binding.cancelled || binding.terminal) {
        if (selected) activeSelected_.erase(identity);
        return;
    }
    if (binding.representationDone) {
        if (selected) {
            const SchedulerStatus status = scheduler_.completeWork(identity);
            if (status == SchedulerStatus::Ok) {
                binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Completed;
                binding.diagnostic.schedulerSelected = false;
                ++result.workCompleted;
            }
            activeSelected_.erase(identity);
        }
        return;
    }
    const bool freshBaseValid =
        progressive_.hasValidRepresentation() &&
        progressive_.current().initialized() &&
        progressive_.sourceIdentity() == activeIdentity_ &&
        progressive_.current().sourceIdentity() == activeIdentity_;
    if (!binding.request.baseCapture && !freshBaseValid) {
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::DeferredBudget;
        binding.diagnostic.message = "waiting for fresh validated base representation";
        binding.diagnostic.progressiveStatus = ProgressiveStatus::NoCurrentRepresentation;
        ++result.workDeferred;
        return;
    }

    std::vector<ChunkKey> keys = binding.request.requiredChunks;
    std::sort(keys.begin(), keys.end());
    bool anyPageInDemand = false;
    bool anyLoading = false;
    bool anyUnloading = false;
    bool terminal = false;
    bool budgetDeferred = false;
    ProgressiveResidencyMapping blocking;
    ChunkResidencyRecord blockingRecord;
    bool haveBlockingRecord = false;

    for (const ChunkKey& key : keys) {
        const ProgressiveResidencyMapping mapping =
            ProgressiveResidencyMapper::mapFromManager(manager_, key);
        ChunkResidencyRecord record;
        const bool haveRecord = manager_.record(key, record);
        switch (mapping.availability) {
            case ProgressiveResidencyAvailability::ResidentExact:
                break;
            case ProgressiveResidencyAvailability::PagedOutExact:
            case ProgressiveResidencyAvailability::FailedRetryable: {
                anyPageInDemand = true;
                blocking = mapping;
                blockingRecord = record;
                haveBlockingRecord = haveRecord;
                if (mapping.availability ==
                        ProgressiveResidencyAvailability::FailedRetryable ||
                    mapping.availability ==
                        ProgressiveResidencyAvailability::PagedOutExact) {
                    if (binding.retryCount > config_.maxLoadRetryAttempts) {
                        binding.diagnostic.availability = mapping.availability;
                        if (record.lastLoadError.code ==
                                ChunkErrorCode::ChunkNotFound ||
                            record.lastLoadError.code ==
                                ChunkErrorCode::IoOpenFailed)
                            binding.diagnostic.availability =
                                ProgressiveResidencyAvailability::
                                    MissingPersisted;
                        else if (record.lastLoadError.code ==
                                     ChunkErrorCode::PayloadChecksumMismatch ||
                                 record.lastLoadError.code ==
                                     ChunkErrorCode::PayloadCorrupt ||
                                 record.lastLoadError.code ==
                                     ChunkErrorCode::DecompressionError ||
                                 record.lastLoadError.code ==
                                     ChunkErrorCode::InvalidSnapshot)
                            binding.diagnostic.availability =
                                ProgressiveResidencyAvailability::
                                    CorruptPersisted;
                        binding.diagnostic.readiness = mapping.readiness;
                        binding.diagnostic.chunkError =
                            record.lastLoadError.code;
                        binding.diagnostic.message =
                            "page-in retry limit reached";
                        lastDiagnostic_ = binding.diagnostic.message;
                        terminal = true;
                    }
                }
                break;
            }
            case ProgressiveResidencyAvailability::PageInRequested:
            case ProgressiveResidencyAvailability::PageInLoading: {
                anyLoading = true;
                blocking = mapping;
                blockingRecord = record;
                haveBlockingRecord = haveRecord;
                ++result.pageInRequestsCoalesced;
                break;
            }
            case ProgressiveResidencyAvailability::Unloading: {
                anyUnloading = true;
                blocking = mapping;
                blockingRecord = record;
                haveBlockingRecord = haveRecord;
                break;
            }
            default: {
                binding.diagnostic.availability = mapping.availability;
                binding.diagnostic.readiness = mapping.readiness;
                binding.diagnostic.blockingChunk = key;
                binding.diagnostic.message = mapping.diagnostic;
                binding.diagnostic.progressiveStatus =
                    ProgressiveStatus::InvalidRecord;
                lastDiagnostic_ = mapping.diagnostic;
                terminal = true;
                break;
            }
        }
        if (terminal) {
            binding.diagnostic.blockingChunk = key;
            break;
        }
    }
    if (terminal) {
        binding.terminal = true;
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::TerminalFailed;
        binding.diagnostic.schedulerSelected = false;
        ++result.workRejected;
        if (selected) {
            (void)scheduler_.cancelWork(identity);
            activeSelected_.erase(identity);
        }
        return;
    }
    if (anyPageInDemand && !terminal) {
        for (const ChunkKey& key : keys) {
            const ProgressiveResidencyMapping mapping =
                ProgressiveResidencyMapper::mapFromManager(manager_, key);
            if (mapping.availability !=
                    ProgressiveResidencyAvailability::PagedOutExact &&
                mapping.availability !=
                    ProgressiveResidencyAvailability::FailedRetryable)
                continue;
            if (ownedTickets_.find(key) != ownedTickets_.end()) {
                ++result.pageInRequestsCoalesced;
                anyLoading = true;
                continue;
            }
            ChunkResidencyRecord record;
            if (!manager_.record(key, record)) continue;
            if (record.residency == ChunkResidencyState::Loading) {
                // Another subsystem already has an in-flight load: coalesce
                // without creating a coordinator-owned ticket.
                ++result.pageInRequestsCoalesced;
                anyLoading = true;
                continue;
            }
            if (result.pageInRequestsIssued >= config_.maxPageInRequestsPerPump) {
                budgetDeferred = true;
                ++result.pageInRequestsDeferredBudget;
                break;
            }
            if (ownedTickets_.size() >= config_.maxPendingPageInTickets) {
                budgetDeferred = true;
                ++result.pageInRequestsDeferredCap;
                break;
            }
            if ((mapping.availability ==
                     ProgressiveResidencyAvailability::FailedRetryable ||
                 mapping.availability ==
                     ProgressiveResidencyAvailability::PagedOutExact) &&
                binding.retryCount > config_.maxLoadRetryAttempts) {
                terminal = true;
                binding.diagnostic.availability = mapping.availability;
                if (record.lastLoadError.code ==
                        ChunkErrorCode::ChunkNotFound ||
                    record.lastLoadError.code == ChunkErrorCode::IoOpenFailed)
                    binding.diagnostic.availability =
                        ProgressiveResidencyAvailability::MissingPersisted;
                else if (record.lastLoadError.code ==
                             ChunkErrorCode::PayloadChecksumMismatch ||
                         record.lastLoadError.code ==
                             ChunkErrorCode::PayloadCorrupt ||
                         record.lastLoadError.code ==
                             ChunkErrorCode::DecompressionError ||
                         record.lastLoadError.code ==
                             ChunkErrorCode::InvalidSnapshot)
                    binding.diagnostic.availability =
                        ProgressiveResidencyAvailability::CorruptPersisted;
                binding.diagnostic.readiness = mapping.readiness;
                binding.diagnostic.chunkError = record.lastLoadError.code;
                binding.diagnostic.message = "page-in retry limit reached";
                lastDiagnostic_ = binding.diagnostic.message;
                break;
            }
            std::uint64_t ticket = 0u;
            const ChunkResult request = manager_.requestPageIn(
                key, config_.pageInPriority, &ticket);
            if (!request.success) {
                binding.diagnostic.chunkError = request.error.code;
                binding.diagnostic.message = request.error.message;
                if (request.error.code == ChunkErrorCode::QueueFull ||
                    request.error.code == ChunkErrorCode::MemoryBudgetUnavailable ||
                    request.error.code == ChunkErrorCode::Deferred ||
                    request.error.code == ChunkErrorCode::UnsupportedOperation) {
                    budgetDeferred = true;
                    ++result.pageInRequestsDeferredBudget;
                    break;
                }
                terminal = true;
                binding.diagnostic.availability =
                    request.error.code == ChunkErrorCode::ChunkNotFound ||
                            request.error.code == ChunkErrorCode::IoOpenFailed
                        ? ProgressiveResidencyAvailability::MissingPersisted
                        : ProgressiveResidencyAvailability::CorruptPersisted;
                binding.diagnostic.readiness = RefinementReadiness::Unknown;
                binding.diagnostic.progressiveStatus =
                    ProgressiveStatus::InvalidRecord;
                lastDiagnostic_ = request.error.message;
                break;
            }
            if (ticket != 0u) {
                ownedTickets_.emplace(key, OwnedTicket{ticket, key});
                ++result.pageInRequestsIssued;
                result.pageInRequestedKeys.push_back(key);
                binding.diagnostic.ownedTicket = ticket;
            }
            anyLoading = true;
        }
    }
    if (terminal) {
        binding.terminal = true;
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::TerminalFailed;
        binding.diagnostic.schedulerSelected = false;
        ++result.workRejected;
        if (selected) {
            (void)scheduler_.cancelWork(identity);
            activeSelected_.erase(identity);
        }
        return;
    }
    if (anyPageInDemand || anyLoading || anyUnloading) {
        if (haveBlockingRecord) {
            const ProgressiveResidencyMapping current =
                ProgressiveResidencyMapper::mapFromManager(manager_,
                                                           blocking.key);
            binding.diagnostic.availability = current.availability;
            binding.diagnostic.readiness = current.readiness;
            binding.diagnostic.blockingChunk = blocking.key;
            binding.diagnostic.message = current.diagnostic;
            binding.diagnostic.chunkError =
                current.availability ==
                        ProgressiveResidencyAvailability::FailedRetryable
                    ? blockingRecord.lastLoadError.code
                    : ChunkErrorCode::Ok;
        }
        binding.diagnostic.phase =
            budgetDeferred ? ProgressiveResidencyWorkPhase::DeferredBudget
                           : ProgressiveResidencyWorkPhase::AwaitingPageIn;
        binding.diagnostic.retryCount = binding.retryCount;
        binding.diagnostic.schedulerSelected = selected;
        ++result.workDeferred;
        return;
    }

    if (result.sourceCapturesAttempted >= config_.maxSourceCapturesPerPump) {
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::DeferredCapture;
        binding.diagnostic.message = "source capture budget exhausted";
        binding.diagnostic.schedulerSelected = selected;
        ++result.workDeferred;
        return;
    }
    ++result.sourceCapturesAttempted;
    const ProgressiveStatus captureStatus =
        attemptCapture(binding, result);
    binding.diagnostic.progressiveStatus = captureStatus;
    if (captureStatus == ProgressiveStatus::Ok &&
        binding.representationDone) {
        ++result.sourceCapturesSucceeded;
        if (selected) {
            const SchedulerStatus complete = scheduler_.completeWork(identity);
            if (complete == SchedulerStatus::Ok) {
                binding.diagnostic.phase =
                    ProgressiveResidencyWorkPhase::Completed;
                binding.diagnostic.schedulerSelected = false;
                ++result.workCompleted;
            }
            activeSelected_.erase(identity);
        } else {
            binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Captured;
        }
        return;
    }
    if (captureStatus == ProgressiveStatus::Ok) {
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Captured;
        return;
    }
    ++result.sourceCapturesFailed;
    if (captureStatus == ProgressiveStatus::StaleSource ||
        captureStatus == ProgressiveStatus::SourceMismatch) {
        ++result.staleCompletionsRejected;
        // Authoritative resync will detect any changed state and invalidate
        // incompatible staged work/generation; stale work is never committed.
        (void)ensureOrRefreshSource(result, false);
        return;
    }
    if (captureStatus == ProgressiveStatus::InvalidState) {
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::DeferredCapture;
        binding.diagnostic.schedulerSelected = selected;
        ++result.workDeferred;
        return;
    }
    // Structural/data rejection: preserve current valid representation and
    // reject this work item terminally.
    binding.terminal = true;
    binding.diagnostic.phase = ProgressiveResidencyWorkPhase::TerminalFailed;
    binding.diagnostic.message =
        progressiveStatusName(captureStatus);
    binding.diagnostic.schedulerSelected = false;
    lastDiagnostic_ = binding.diagnostic.message;
    ++result.workRejected;
    if (selected) {
        (void)scheduler_.cancelWork(identity);
        activeSelected_.erase(identity);
    }
}

ProgressiveStatus ProgressiveResidencyCoordinator::attemptCapture(
    Binding& binding, ProgressiveResidencyPumpResult& result) {
    std::vector<ChunkKey> keys = binding.request.requiredChunks;
    std::sort(keys.begin(), keys.end());
    if (keys.empty()) return ProgressiveStatus::InvalidArgument;

    ProtectedCaptureScratch scratch;
    bool captureOk = false;
    ProgressiveStatus captureStatus = ProgressiveStatus::Ok;
    std::shared_ptr<Octree> captureTree;

    {
        std::vector<ChunkResidencyLease> leases;
        leases.reserve(keys.size());
        for (const ChunkKey& key : keys) {
            ChunkResidencyLease lease;
            if (!manager_.tryAcquireReaderGuard(key, lease)) {
                ++result.guardAcquireFailures;
                binding.diagnostic.phase =
                    ProgressiveResidencyWorkPhase::DeferredCapture;
                binding.diagnostic.message =
                    "reader guard acquisition failed";
                binding.diagnostic.progressiveStatus =
                    ProgressiveStatus::InvalidState;
                return ProgressiveStatus::InvalidState;
            }
            leases.push_back(std::move(lease));
        }
        // Revalidate authoritative resident state/revision/tree generation
        // while protection is held. No manager metadata lock is held here.
        bool stateMatches =
            collectRelevantState() == activeSourceState_;
        for (const ChunkKey& key : keys) {
            ChunkResidencyRecord record;
            if (!manager_.record(key, record) ||
                record.residency != ChunkResidencyState::Resident ||
                record.pendingDetach || !record.tree ||
                record.representation ==
                    ChunkRepresentationKind::NativeCompressed) {
                stateMatches = false;
                break;
            }
            if (!captureTree) {
                captureTree = record.tree;
            } else if (record.tree.get() != captureTree.get()) {
                binding.diagnostic.message =
                    "multi-tree source capture is unsupported";
                binding.diagnostic.progressiveStatus =
                    ProgressiveStatus::InvalidRecord;
                return ProgressiveStatus::InvalidRecord;
            }
        }
        if (!stateMatches || !captureTree) {
            return ProgressiveStatus::StaleSource;
        }
        ProgressiveDiagnostic diag;
        if (binding.request.baseCapture) {
            captureStatus = ProgressiveOctreeCapture::captureInitialNodeSet(
                *captureTree, static_cast<std::int32_t>(keys.front().layerId),
                binding.request.rendererKind, binding.request.parentIdentity,
                activeIdentity_, scratch.base, &diag);
            if (captureStatus == ProgressiveStatus::Ok) {
                captureStatus = scratch.base.validate(&diag);
                if (captureStatus == ProgressiveStatus::Ok &&
                    !scratch.base.verifyVersion())
                    captureStatus = ProgressiveStatus::StaleSource;
            }
        } else {
            const std::array<WorkIdentity, 8> childIds =
                childIdentitiesFor(binding.request.parentIdentity);
            captureStatus =
                ProgressiveOctreeCapture::captureDirectChildrenAtPath(
                    *captureTree, binding.request.parentPath,
                    binding.request.parentIdentity, childIds, activeIdentity_,
                    scratch.group, scratch.childNodes, &diag);
        }
        if (captureStatus != ProgressiveStatus::Ok) {
            binding.diagnostic.message = diag.status != ProgressiveStatus::Ok
                                             ? progressiveStatusName(diag.status)
                                             : progressiveStatusName(captureStatus);
            binding.diagnostic.blockingChunk = keys.front();
            lastDiagnostic_ = binding.diagnostic.message;
        }
        captureOk = captureStatus == ProgressiveStatus::Ok;
        // leases intentionally release at the end of this scope, before Task D
        // immutable staging/commit and before returning to the pump.
    }
    if (!captureOk) return captureStatus;

    // Revalidate source identity after protection release and before any Task
    // D state transition; immutable captured values no longer require resident
    // source chunks, but a commit/stage must belong to the current source.
    const std::uint64_t contentEpoch =
        contentEpochProvider_ ? contentEpochProvider_() : 0u;
    const std::vector<RelevantState> currentState = collectRelevantState();
    if (currentState != activeSourceState_ ||
        contentEpoch != lastContentEpoch_)
        return ProgressiveStatus::StaleSource;

    if (binding.request.baseCapture) {
        if (!scratch.base.initialized() ||
            scratch.base.sourceIdentity() != activeIdentity_ ||
            scratch.base.validate() != ProgressiveStatus::Ok ||
            !scratch.base.verifyVersion())
            return ProgressiveStatus::StaleSource;
        const ProgressiveStatus installed =
            progressive_.installFreshBase(scratch.base, activeIdentity_);
        if (installed != ProgressiveStatus::Ok) return installed;
        ++result.freshBasesInstalled;
        binding.representationDone = true;
        binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Captured;
        binding.diagnostic.message.clear();
        return ProgressiveStatus::Ok;
    }

    if (!progressive_.hasValidRepresentation() ||
        progressive_.sourceIdentity() != activeIdentity_ ||
        progressive_.current().sourceIdentity() != activeIdentity_)
        return ProgressiveStatus::StaleSource;
    ++result.stagingAttempts;
    binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Capturing;
    ProgressiveStatus status = progressive_.stageRefinement(
        binding.request.parentIdentity, scratch.group, scratch.childNodes,
        activeIdentity_);
    if (status != ProgressiveStatus::Ok) {
        binding.diagnostic.message = progressiveStatusName(status);
        if (status == ProgressiveStatus::StaleSource) return status;
        return status;
    }
    status = progressive_.evaluateEligibility(activeIdentity_);
    if (status != ProgressiveStatus::Ok) {
        (void)progressive_.cancelStaged();
        binding.diagnostic.message = progressiveStatusName(status);
        return status;
    }
    status = progressive_.commit(activeIdentity_);
    if (status != ProgressiveStatus::Ok) {
        (void)progressive_.cancelStaged();
        binding.diagnostic.message = progressiveStatusName(status);
        return status;
    }
    ++result.representationCommits;
    binding.representationDone = true;
    binding.diagnostic.phase = ProgressiveResidencyWorkPhase::Captured;
    binding.diagnostic.message.clear();
    return ProgressiveStatus::Ok;
}

ProgressiveResidencyPumpResult ProgressiveResidencyCoordinator::pump(
    const CameraPrioritySnapshot* snapshot, const FrameBudget* budget) {
    ProgressiveResidencyPumpResult result;
    result.bound = bound();
    result.schedulerGeneration = scheduler_.generation();
    result.sourceContentEpoch = lastContentEpoch_;
    result.progressiveVersionPrimary = progressive_.current().version().primary;
    result.progressiveVersionSecondary =
        progressive_.current().version().secondary;
    if (!bound()) {
        result.schedulerStatus = SchedulerStatus::InvalidState;
        return result;
    }

    if (config_.pollManagerCompletions) {
        (void)manager_.processCompletions(config_.maxCompletionsPerPump);
    }
    bool needResync = false;
    const bool forceInvalidation = processEvents(result, needResync);
    (void)ensureOrRefreshSource(result, needResync || forceInvalidation);
    autoReRegisterBindings(result);
    processActiveSelected(result);

    if (snapshot != nullptr && budget != nullptr) {
        const FrameScheduleResult frame = scheduler_.beginFrame(
            *snapshot, *budget, scheduler_.generation());
        result.schedulerStatus = frame.status();
        result.schedulerSelected = frame.selectedItemCount();
        result.schedulerExpansionRequests = frame.expansionRequests().size();
        std::set<WorkIdentity> triggered;
        for (const WorkItem& item : frame.selected()) {
            if (bindings_.find(item.identity()) == bindings_.end()) continue;
            activeSelected_.insert(item.identity());
            triggered.insert(item.identity());
        }
        for (const WorkItem& item : frame.expansionRequests()) {
            if (bindings_.find(item.identity()) == bindings_.end()) continue;
            triggered.insert(item.identity());
        }
        for (const WorkIdentity& identity : triggered) {
            const bool isSelected =
                activeSelected_.find(identity) != activeSelected_.end();
            processWorkIdentity(identity, isSelected, result);
        }
        // Fresh base installation may enable previously deferred non-base
        // bindings for the next frame; registration remains deterministic.
        autoReRegisterBindings(result);
    }

    result.activeSelectedPending = activeSelected_.size();
    result.ownedPendingTickets = ownedTickets_.size();
    result.pendingWorkBindings = bindings_.size();
    result.schedulerGeneration = scheduler_.generation();
    result.sourceContentEpoch = lastContentEpoch_;
    result.progressiveVersionPrimary = progressive_.current().version().primary;
    result.progressiveVersionSecondary =
        progressive_.current().version().secondary;
    return result;
}

std::optional<ProgressiveResidencyWorkDiagnostic>
ProgressiveResidencyCoordinator::workDiagnostic(
    const WorkIdentity& identity) const {
    auto it = bindings_.find(identity);
    if (it == bindings_.end()) return std::nullopt;
    ProgressiveResidencyWorkDiagnostic diag = it->second.diagnostic;
    diag.retryCount = it->second.retryCount;
    diag.representationDone = it->second.representationDone;
    diag.schedulerSelected = it->second.diagnostic.schedulerSelected;
    return diag;
}
