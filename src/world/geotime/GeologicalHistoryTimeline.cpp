#include "src/world/geotime/GeologicalHistoryTimeline.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

bool boxesOverlap(const BoundingBox& a, const BoundingBox& b) {
    const glm::vec3 amn = a.getMin();
    const glm::vec3 amx = a.getMax();
    const glm::vec3 bmn = b.getMin();
    const glm::vec3 bmx = b.getMax();
    return amn.x <= bmx.x && amx.x >= bmn.x &&
           amn.z <= bmx.z && amx.z >= bmn.z;
}

bool regionValid(const BoundingBox& box) {
    const glm::vec3 mn = box.getMin();
    const glm::vec3 mx = box.getMax();
    return std::isfinite(mn.x) && std::isfinite(mn.z) &&
           std::isfinite(mx.x) && std::isfinite(mx.z) &&
           mx.x > mn.x && mx.z > mn.z;
}

BoundingBox eventInfluenceBounds(const GeologicalEvent& event,
                                 const BoundingBox& mapBounds) {
    const GeologicalSpatialInfluence& influence = event.influence;
    if (influence.shape == GeologicalInfluenceShape::WholeMap)
        return mapBounds;
    const float radius =
        std::max({influence.radiusX, influence.radiusZ, 1.0f}) *
        (1.0f + std::clamp(influence.edgeSoftness, 0.0f, 1.0f)) + 1.0f;
    const glm::vec3 mn = mapBounds.getMin();
    const glm::vec3 mx = mapBounds.getMax();
    const float minX = std::max(mn.x, influence.centerX - radius);
    const float maxX = std::min(mx.x, influence.centerX + radius);
    const float minZ = std::max(mn.z, influence.centerZ - radius);
    const float maxZ = std::min(mx.z, influence.centerZ + radius);
    if (!(maxX > minX) || !(maxZ > minZ)) {
        // Conservative fallback for degenerate influence boxes: treat as
        // whole-map for invalidation/filtering rather than missing an event.
        return mapBounds;
    }
    return BoundingBox(glm::vec3(minX, mn.y, minZ),
                       glm::vec3(maxX, mx.y, maxZ));
}

void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void setString(geojson::Value& obj, const char* key, const std::string& value) {
    geojson::Value node;
    node.type = geojson::Value::Type::String;
    node.string = value;
    documentJsonSetMember(obj, key, std::move(node));
}

} // namespace

GeologicalHistoryTimeline::GeologicalHistoryTimeline() = default;

GeologicalHistoryTimeline::~GeologicalHistoryTimeline() = default;

void GeologicalHistoryTimeline::setMemoryBudgetController(
    MemoryBudgetController* controller) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    memoryBudgetController_ = controller;
}

bool GeologicalHistoryTimeline::initialized() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return initialized_;
}

const GeologicalTimelineConfig& GeologicalHistoryTimeline::rootConfig() const {
    return rootConfig_;
}

const BoundingBox& GeologicalHistoryTimeline::bounds() const {
    return bounds_;
}

const std::string& GeologicalHistoryTimeline::lastError() const {
    return lastError_;
}

const std::string& GeologicalHistoryTimeline::lastBudgetDiagnostic() const {
    return lastBudgetDiagnostic_;
}

GeologicalTimePoint GeologicalHistoryTimeline::duration() const {
    return GeologicalTimePoint::fromYears(rootConfig_.durationYears());
}

GeologicalTimePoint GeologicalHistoryTimeline::timeFromAgeMa(
    double ageMa) const {
    return GeologicalTimePoint::fromYears(
        rootConfig_.elapsedYearsAtAgeMa(ageMa));
}

double GeologicalHistoryTimeline::ageMaFromTime(
    GeologicalTimePoint time) const {
    return rootConfig_.ageMaAtElapsed(time.years());
}

GeologicalHistoryTimeline::Branch*
GeologicalHistoryTimeline::findBranchLocked(const std::string& branchId) {
    auto it = branches_.find(branchId);
    return it == branches_.end() ? nullptr : it->second.get();
}

const GeologicalHistoryTimeline::Branch*
GeologicalHistoryTimeline::findBranchLocked(
    const std::string& branchId) const {
    auto it = branches_.find(branchId);
    return it == branches_.end() ? nullptr : it->second.get();
}

std::shared_ptr<const GeologicalState>
GeologicalHistoryTimeline::trackState(
    std::shared_ptr<GeologicalState> state) {
    if (!state) return {};
    if (memoryBudgetController_ == nullptr) return state;
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(state->memoryBytes());
    MemoryAllocationRequest request;
    request.bytes = bytes;
    request.category = MemoryCategory::ReconstructibleDerived;
    request.subsystem = MemorySubsystem::Geology;
    request.priority = MemoryRequestPriority::Normal;
    request.reconstructible = true;
    request.allowEvictReconstructible = false;
    request.deferrable = false;
    request.description = "geological history state/checkpoint";
    MemoryAdmissionResult admission = memoryBudgetController_->admit(request);
    if (!admission.admitted()) {
        lastBudgetDiagnostic_ = admission.diagnostic;
        return {};
    }
    admission.reservation.commit(bytes, bytes);
    MemoryBudgetController* controller = memoryBudgetController_;
    std::shared_ptr<GeologicalState> owner = std::move(state);
    return std::shared_ptr<const GeologicalState>(
        owner.get(), [controller, bytes, owner](const GeologicalState*) mutable {
            controller->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Geology, kMemoryRegionGlobal);
            owner.reset();
        });
}

std::shared_ptr<const GeologicalRegionProfile>
GeologicalHistoryTimeline::trackProfile(
    std::shared_ptr<GeologicalRegionProfile> profile) {
    if (!profile) return {};
    if (memoryBudgetController_ == nullptr) return profile;
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(profile->memoryBytes());
    MemoryAllocationRequest request;
    request.bytes = bytes;
    request.category = MemoryCategory::ReconstructibleDerived;
    request.subsystem = MemorySubsystem::Geology;
    request.priority = MemoryRequestPriority::Background;
    request.reconstructible = true;
    request.allowEvictReconstructible = true;
    request.deferrable = true;
    request.description = "geological region history profile";
    MemoryAdmissionResult admission = memoryBudgetController_->admit(request);
    if (!admission.admitted()) {
        lastBudgetDiagnostic_ = admission.diagnostic;
        return profile;
    }
    admission.reservation.commit(bytes, bytes);
    MemoryBudgetController* controller = memoryBudgetController_;
    std::shared_ptr<GeologicalRegionProfile> owner = std::move(profile);
    return std::shared_ptr<const GeologicalRegionProfile>(
        owner.get(), [controller, bytes, owner](const GeologicalRegionProfile*)
                         mutable {
            controller->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Geology, kMemoryRegionGlobal);
            owner.reset();
        });
}

bool GeologicalHistoryTimeline::computeBoundaryIndexLocked(
    const Branch& branch, GeologicalTimePoint time,
    std::size_t& nextEventIndex) const {
    const double target = time.years();
    // A boundary time is not strictly inside any enabled event interval.
    for (const GeologicalEvent& event : branch.config.events) {
        if (!event.enabled) continue;
        if (event.startTimeYears < target - 1.0e-6 &&
            event.endTimeYears() > target + 1.0e-6) {
            return false;
        }
    }
    // The deterministic schedule orders by start time (with dependencies).
    // Count events that would have been applied before this boundary.
    std::vector<GeologicalEvent> sorted = branch.config.events;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const GeologicalEvent& a, const GeologicalEvent& b) {
                         if (a.startTimeYears != b.startTimeYears)
                             return a.startTimeYears < b.startTimeYears;
                         return a.id < b.id;
                     });
    // Dependencies may reorder; use the real scheduler via a lightweight
    // staging machine only for schedule order when needed. The existing
    // scheduler is start-time/dependency ordered; count leading events whose
    // start is strictly before target as the conservative resume index.
    nextEventIndex = 0;
    for (const GeologicalEvent& event : sorted) {
        if (event.enabled && event.startTimeYears < target - 1.0e-6)
            ++nextEventIndex;
    }
    return true;
}

bool GeologicalHistoryTimeline::initialize(
    const GeologicalTimelineConfig& config,
    std::shared_ptr<const HeightFunction> initialTerrain,
    const BoundingBox& bounds,
    const GeologicalSimulationInputs& inputs, std::string* error) {
    if (!initialTerrain) {
        lastError_ = "history timeline requires an initial terrain";
        if (error) *error = lastError_;
        return false;
    }
    GeologicalTimelineConfig sanitized = config;
    sanitized.sanitize();
    std::string validationError;
    if (!sanitized.validate(&validationError)) {
        lastError_ = validationError;
        if (error) *error = lastError_;
        return false;
    }
    GeologicalTimeMachine initialMachine;
    if (!initialMachine.initialize(sanitized, initialTerrain, bounds, inputs)) {
        lastError_ = initialMachine.lastError();
        if (error) *error = lastError_;
        return false;
    }
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    branches_.clear();
    regionCache_.clear();
    epochMarkers_.clear();
    evaluationCount_ = 0;
    replayEventsTotal_ = 0;
    checkpointsUsedTotal_ = 0;
    lastError_.clear();
    lastBudgetDiagnostic_.clear();
    rootConfig_ = sanitized;
    initialTerrain_ = initialTerrain;
    bounds_ = bounds;

    auto initialRaw =
        std::make_shared<GeologicalState>(initialMachine.initialState());
    auto initialState = trackState(std::move(initialRaw));
    if (!initialState) {
        lastError_ = "history timeline initial state rejected by memory budget: " +
                     lastBudgetDiagnostic_;
        if (error) *error = lastError_;
        initialized_ = false;
        return false;
    }
    auto branch = std::make_unique<Branch>();
    branch->id = "main";
    branch->parentId.clear();
    branch->root = true;
    branch->forkTime = GeologicalTimePoint();
    branch->config = sanitized;
    branch->initialTerrain = initialTerrain;
    branch->bounds = bounds;
    branch->inputs = inputs;
    branch->currentTime = GeologicalTimePoint();
    branch->currentState = initialState;
    branch->evaluated = true;
    auto initialCheckpoint =
        std::make_shared<GeologicalHistoryCheckpoint>();
    initialCheckpoint->name = "initial";
    initialCheckpoint->time = GeologicalTimePoint();
    initialCheckpoint->ageMa = sanitized.startAgeMa;
    initialCheckpoint->nextEventIndex = 0u;
    initialCheckpoint->automatic = false;
    initialCheckpoint->resumable = true;
    initialCheckpoint->initial = true;
    initialCheckpoint->state = initialState;
    initialCheckpoint->generation = branch->nextGeneration++;
    branch->checkpoints.push_back(std::move(initialCheckpoint));
    branches_.emplace(branch->id, std::move(branch));

    GeologicalEpochMarker startMarker;
    startMarker.id = "origin";
    startMarker.name = "Timeline Origin";
    startMarker.time = GeologicalTimePoint();
    startMarker.description = "initial terrain state";
    epochMarkers_.push_back(std::move(startMarker));
    GeologicalEpochMarker presentMarker;
    presentMarker.id = "present";
    presentMarker.name = "Present Day";
    presentMarker.time = GeologicalTimePoint::fromYears(sanitized.durationYears());
    presentMarker.description = "end of configured geological timeline";
    epochMarkers_.push_back(std::move(presentMarker));

    initialized_ = true;
    lastError_.clear();
    return true;
}

GeologicalTimePoint GeologicalHistoryTimeline::currentTime(
    const std::string& branchId) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    return branch ? branch->currentTime : GeologicalTimePoint();
}

std::shared_ptr<const GeologicalState>
GeologicalHistoryTimeline::currentState(const std::string& branchId) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    return branch ? branch->currentState : nullptr;
}

void GeologicalHistoryTimeline::addEpochMarker(
    const GeologicalEpochMarker& marker) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (marker.id.empty()) return;
    for (GeologicalEpochMarker& existing : epochMarkers_) {
        if (existing.id == marker.id) {
            existing = marker;
            return;
        }
    }
    epochMarkers_.push_back(marker);
    std::sort(epochMarkers_.begin(), epochMarkers_.end(),
              [](const GeologicalEpochMarker& a, const GeologicalEpochMarker& b) {
                  if (a.time != b.time) return a.time < b.time;
                  return a.id < b.id;
              });
}

const std::vector<GeologicalEpochMarker>&
GeologicalHistoryTimeline::epochMarkers() const {
    return epochMarkers_;
}

const GeologicalEpochMarker* GeologicalHistoryTimeline::findEpochMarker(
    const std::string& id) const {
    for (const GeologicalEpochMarker& marker : epochMarkers_) {
        if (marker.id == id) return &marker;
    }
    return nullptr;
}

std::string GeologicalHistoryTimeline::epochNameAt(
    GeologicalTimePoint time) const {
    const GeologicalEpochMarker* best = nullptr;
    for (const GeologicalEpochMarker& marker : epochMarkers_) {
        if (marker.time <= time &&
            (!best || marker.time > best->time))
            best = &marker;
    }
    return best ? best->name : std::string();
}

std::vector<GeologicalEvent> GeologicalHistoryTimeline::events(
    const std::string& branchId) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    return branch ? branch->config.events : std::vector<GeologicalEvent>{};
}

const std::vector<GeologicalHistoryDelta>&
GeologicalHistoryTimeline::deltas(const std::string& branchId) const {
    static const std::vector<GeologicalHistoryDelta> empty;
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    return branch ? branch->deltas : empty;
}

void GeologicalHistoryTimeline::invalidateFrom(Branch& branch,
                                               GeologicalTimePoint fromTime) {
    branch.checkpoints.erase(
        std::remove_if(branch.checkpoints.begin(), branch.checkpoints.end(),
                       [&](const std::shared_ptr<const GeologicalHistoryCheckpoint>& cp) {
                           return cp && !cp->initial && cp->time > fromTime;
                       }),
        branch.checkpoints.end());
    branch.deltas.erase(
        std::remove_if(branch.deltas.begin(), branch.deltas.end(),
                       [&](const GeologicalHistoryDelta& delta) {
                           return delta.endTime > fromTime ||
                                  delta.startTime >= fromTime;
                       }),
        branch.deltas.end());
    if (branch.evaluated && branch.currentTime > fromTime) {
        branch.currentState.reset();
        branch.evaluated = false;
        branch.currentBoundary = false;
        branch.currentNextEventIndex = 0u;
        branch.currentTime = fromTime;
    }
}

bool GeologicalHistoryTimeline::setEventEnabled(const std::string& branchId,
                                                const std::string& eventId,
                                                bool enabled) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) return false;
    for (GeologicalEvent& event : branch->config.events) {
        if (event.id != eventId) continue;
        if (!branch->root && event.startTimeYears < branch->forkTime.years() - 1.0e-6)
            return false;
        event.enabled = enabled;
        const BoundingBox influence =
            eventInfluenceBounds(event, branch->bounds);
        invalidateFrom(*branch,
                       GeologicalTimePoint::fromYears(event.startTimeYears));
        for (auto it = regionCache_.begin(); it != regionCache_.end();) {
            if (it->second.region.branchId == branch->id &&
                boxesOverlap(it->second.region.bounds, influence))
                it = regionCache_.erase(it);
            else
                ++it;
        }
        return true;
    }
    return false;
}

bool GeologicalHistoryTimeline::setEventIntensity(const std::string& branchId,
                                                  const std::string& eventId,
                                                  float intensity) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) return false;
    for (GeologicalEvent& event : branch->config.events) {
        if (event.id != eventId) continue;
        if (!branch->root && event.startTimeYears < branch->forkTime.years() - 1.0e-6)
            return false;
        event.intensity = intensity;
        event.sanitize();
        const BoundingBox influence =
            eventInfluenceBounds(event, branch->bounds);
        invalidateFrom(*branch,
                       GeologicalTimePoint::fromYears(event.startTimeYears));
        for (auto it = regionCache_.begin(); it != regionCache_.end();) {
            if (it->second.region.branchId == branch->id &&
                boxesOverlap(it->second.region.bounds, influence))
                it = regionCache_.erase(it);
            else
                ++it;
        }
        return true;
    }
    return false;
}

bool GeologicalHistoryTimeline::addEvent(const std::string& branchId,
                                         const GeologicalEvent& event,
                                         std::string* error) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) {
        if (error) *error = "branch not found";
        return false;
    }
    if (!branch->root &&
        event.startTimeYears < branch->forkTime.years() - 1.0e-6) {
        if (error) *error = "cannot modify event history before branch fork time";
        return false;
    }
    GeologicalTimelineConfig candidate = branch->config;
    candidate.events.push_back(event);
    candidate.sanitize();
    std::string validationError;
    if (!candidate.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    branch->config = std::move(candidate);
    const GeologicalEvent& stored = branch->config.events.back();
    const BoundingBox influence =
        eventInfluenceBounds(stored, branch->bounds);
    invalidateFrom(*branch,
                   GeologicalTimePoint::fromYears(stored.startTimeYears));
    for (auto it = regionCache_.begin(); it != regionCache_.end();) {
        if (it->second.region.branchId == branch->id &&
            boxesOverlap(it->second.region.bounds, influence))
            it = regionCache_.erase(it);
        else
            ++it;
    }
    return true;
}

bool GeologicalHistoryTimeline::removeEvent(const std::string& branchId,
                                            const std::string& eventId) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) return false;
    for (std::size_t i = 0; i < branch->config.events.size(); ++i) {
        if (branch->config.events[i].id != eventId) continue;
        const double start = branch->config.events[i].startTimeYears;
        const GeologicalEvent removedEvent = branch->config.events[i];
        if (!branch->root &&
            start < branch->forkTime.years() - 1.0e-6)
            return false;
        branch->config.events.erase(branch->config.events.begin() +
                                    static_cast<std::ptrdiff_t>(i));
        for (GeologicalEvent& event : branch->config.events) {
            event.dependencies.erase(
                std::remove(event.dependencies.begin(),
                            event.dependencies.end(), eventId),
                event.dependencies.end());
        }
        const BoundingBox influence =
            eventInfluenceBounds(removedEvent, branch->bounds);
        invalidateFrom(*branch, GeologicalTimePoint::fromYears(start));
        for (auto it = regionCache_.begin(); it != regionCache_.end();) {
            if (it->second.region.branchId == branch->id &&
                boxesOverlap(it->second.region.bounds, influence))
                it = regionCache_.erase(it);
            else
                ++it;
        }
        return true;
    }
    return false;
}

bool GeologicalHistoryTimeline::createBranch(
    const std::string& branchId, const std::string& parentBranchId,
    GeologicalTimePoint forkTime, std::string* error) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!initialized_) {
        if (error) *error = "history timeline not initialized";
        return false;
    }
    if (branchId.empty() || branches_.count(branchId) != 0u) {
        if (error) *error = "branch id is empty or already exists";
        return false;
    }
    Branch* parent = findBranchLocked(parentBranchId);
    if (!parent) {
        if (error) *error = "parent branch not found";
        return false;
    }
    if (forkTime < GeologicalTimePoint() || forkTime > duration()) {
        if (error) *error = "branch fork time outside timeline";
        return false;
    }
    auto branch = std::make_unique<Branch>();
    branch->id = branchId;
    branch->parentId = parentBranchId;
    branch->root = false;
    branch->forkTime = forkTime;
    branch->config = parent->config;
    branch->initialTerrain = parent->initialTerrain;
    branch->bounds = parent->bounds;
    branch->inputs = parent->inputs;
    // Share immutable checkpoints up to the fork point; no GeologicalState
    // copies are made on branch creation.
    for (const auto& checkpoint : parent->checkpoints) {
        if (checkpoint && checkpoint->time <= forkTime)
            branch->checkpoints.push_back(checkpoint);
    }
    for (const GeologicalHistoryDelta& delta : parent->deltas) {
        if (delta.endTime <= forkTime) branch->deltas.push_back(delta);
    }
    if (!branch->checkpoints.empty() &&
        branch->checkpoints.back()->resumable &&
        branch->checkpoints.back()->time == forkTime) {
        branch->currentTime = forkTime;
        branch->currentState = branch->checkpoints.back()->state;
        branch->evaluated = true;
        branch->currentBoundary = true;
        branch->currentNextEventIndex =
            branch->checkpoints.back()->nextEventIndex;
    } else {
        branch->currentTime = forkTime;
    }
    branches_.emplace(branch->id, std::move(branch));
    return true;
}

bool GeologicalHistoryTimeline::deleteBranch(const std::string& branchId,
                                             std::string* error) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (branchId == "main") {
        if (error) *error = "cannot delete root branch";
        return false;
    }
    Branch* branch = findBranchLocked(branchId);
    if (!branch) {
        if (error) *error = "branch not found";
        return false;
    }
    for (auto it = regionCache_.begin(); it != regionCache_.end();) {
        if (it->second.region.branchId == branchId)
            it = regionCache_.erase(it);
        else
            ++it;
    }
    branches_.erase(branchId);
    return true;
}

bool GeologicalHistoryTimeline::hasBranch(const std::string& branchId) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return findBranchLocked(branchId) != nullptr;
}

std::vector<GeologicalHistoryTimeline::BranchInfo>
GeologicalHistoryTimeline::branches() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::vector<BranchInfo> out;
    out.reserve(branches_.size());
    for (const auto& [id, branch] : branches_) {
        BranchInfo info;
        info.id = id;
        info.parentId = branch->parentId;
        info.forkTime = branch->forkTime;
        info.eventCount = branch->config.events.size();
        info.checkpointCount = branch->checkpoints.size();
        info.root = branch->root;
        info.memoryBytes = sizeof(Branch) + id.capacity() +
                           branch->parentId.capacity() +
                           branch->deltas.size() *
                               sizeof(GeologicalHistoryDelta);
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(),
              [](const BranchInfo& a, const BranchInfo& b) {
                  if (a.root != b.root) return a.root > b.root;
                  return a.id < b.id;
              });
    return out;
}

bool GeologicalHistoryTimeline::createCheckpoint(
    const std::string& branchId, const std::string& name, bool automatic,
    std::string* error) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) {
        if (error) *error = "branch not found";
        return false;
    }
    if (!branch->currentState) {
        if (error) *error = "branch has no evaluated current state";
        return false;
    }
    const std::string checkpointName =
        name.empty() ? ("checkpoint-" + std::to_string(branch->nextGeneration))
                     : name;
    std::shared_ptr<const GeologicalState> state = branch->currentState;
    const bool resumable = branch->currentBoundary;
    const std::size_t nextEventIndex = branch->currentNextEventIndex;
    for (auto& existing : branch->checkpoints) {
        if (!existing || existing->name != checkpointName) continue;
        if (!resumable && !existing->resumable) {
            // Keep non-resumable inspection checkpoint replaced in place.
        }
        auto updated = std::make_shared<GeologicalHistoryCheckpoint>(*existing);
        updated->time = branch->currentTime;
        updated->ageMa = branch->config.ageMaAtElapsed(
            branch->currentTime.years());
        updated->nextEventIndex = nextEventIndex;
        updated->automatic = automatic;
        updated->resumable = resumable;
        updated->state = state;
        updated->generation = branch->nextGeneration++;
        existing = std::move(updated);
        return true;
    }
    auto checkpoint = std::make_shared<GeologicalHistoryCheckpoint>();
    checkpoint->name = checkpointName;
    checkpoint->time = branch->currentTime;
    checkpoint->ageMa =
        branch->config.ageMaAtElapsed(branch->currentTime.years());
    checkpoint->nextEventIndex = nextEventIndex;
    checkpoint->automatic = automatic;
    checkpoint->resumable = resumable;
    checkpoint->state = std::move(state);
    checkpoint->generation = branch->nextGeneration++;
    branch->checkpoints.push_back(std::move(checkpoint));
    // Bounded automatic retention; manual/initial checkpoints are kept.
    const std::size_t maxAutomatic = static_cast<std::size_t>(
        std::max(1, branch->config.maxCheckpoints));
    std::size_t automaticCount = 0u;
    for (const auto& cp : branch->checkpoints)
        if (cp && cp->automatic) ++automaticCount;
    while (automaticCount > maxAutomatic) {
        bool removed = false;
        for (std::size_t i = 0; i < branch->checkpoints.size(); ++i) {
            const auto& cp = branch->checkpoints[i];
            if (cp && cp->automatic && !cp->initial &&
                cp->time != branch->currentTime) {
                branch->checkpoints.erase(
                    branch->checkpoints.begin() +
                    static_cast<std::ptrdiff_t>(i));
                removed = true;
                --automaticCount;
                break;
            }
        }
        if (!removed) break;
    }
    return true;
}

bool GeologicalHistoryTimeline::removeCheckpoint(
    const std::string& branchId, const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) return false;
    for (std::size_t i = 0; i < branch->checkpoints.size(); ++i) {
        const auto& cp = branch->checkpoints[i];
        if (!cp || cp->name != name || cp->initial) continue;
        branch->checkpoints.erase(
            branch->checkpoints.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

std::vector<std::shared_ptr<const GeologicalHistoryCheckpoint>>
GeologicalHistoryTimeline::checkpoints(const std::string& branchId) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    return branch ? branch->checkpoints
                  : std::vector<
                        std::shared_ptr<const GeologicalHistoryCheckpoint>>{};
}

void GeologicalHistoryTimeline::collectDeltasLocked(
    Branch& branch, const GeologicalState& state, GeologicalTimePoint asOf) {
    branch.deltas.clear();
    const double asOfYears = asOf.years();
    for (const GeologicalEventRecord& record : state.eventRecords()) {
        GeologicalHistoryDelta delta;
        delta.eventId = record.id;
        delta.label = record.label;
        delta.type = record.type;
        delta.startTime = GeologicalTimePoint::fromYears(record.startTimeYears);
        delta.endTime =
            GeologicalTimePoint::fromYears(record.startTimeYears +
                                           record.durationYears);
        delta.recordedAt = asOf;
        delta.impactedCells = record.impactedCells;
        delta.minHeightDeltaMeters = record.minHeightDeltaMeters;
        delta.maxHeightDeltaMeters = record.maxHeightDeltaMeters;
        delta.upliftVolumeMeters3 = record.upliftVolumeMeters3;
        delta.subsidenceVolumeMeters3 = record.subsidenceVolumeMeters3;
        delta.erodedVolumeMeters3 = record.erodedVolumeMeters3;
        delta.depositedVolumeMeters3 = record.depositedVolumeMeters3;
        delta.createdLayerId = record.createdLayerId;
        delta.createdStructureId = record.createdStructureId;
        for (const GeologicalEvent& event : branch.config.events) {
            if (event.id != record.id) continue;
            delta.region = eventInfluenceBounds(event, branch.bounds);
            delta.hasRegion = true;
            break;
        }
        if (delta.endTime > asOf || delta.startTime > asOf) continue;
        (void)asOfYears;
        branch.deltas.push_back(std::move(delta));
    }
}

GeologicalHistoryTimeline::EvaluationResult
GeologicalHistoryTimeline::evaluateAt(
    const std::string& branchId, GeologicalTimePoint time,
    const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    EvaluationResult result;
    result.time = time;
    Branch snapshot;
    std::shared_ptr<const GeologicalHistoryCheckpoint> selectedCheckpoint;
    {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        if (!initialized_) {
            result.error = "history timeline not initialized";
            return result;
        }
        Branch* branch = findBranchLocked(branchId);
        if (!branch) {
            result.error = "branch not found";
            return result;
        }
        if (time < GeologicalTimePoint() || time > duration()) {
            result.error = "time outside geological timeline";
            return result;
        }
        snapshot.config = branch->config;
        snapshot.initialTerrain = branch->initialTerrain;
        snapshot.bounds = branch->bounds;
        snapshot.inputs = branch->inputs;
        snapshot.parentId = branch->parentId;
        snapshot.id = branch->id;
        snapshot.root = branch->root;
        snapshot.forkTime = branch->forkTime;
        for (const auto& cp : branch->checkpoints) {
            if (!cp || !cp->state || !cp->resumable || cp->time > time)
                continue;
            if (!selectedCheckpoint ||
                cp->time > selectedCheckpoint->time ||
                (cp->time == selectedCheckpoint->time &&
                 cp->generation > selectedCheckpoint->generation))
                selectedCheckpoint = cp;
        }
        result.totalEvents = snapshot.config.events.size();
    }
    if (!snapshot.initialTerrain) {
        result.error = "branch has no initial terrain";
        return result;
    }
    const auto startClock = Clock::now();
    GeologicalTimeMachine staging;
    if (memoryBudgetController_ != nullptr)
        staging.setMemoryBudgetController(memoryBudgetController_);
    if (!staging.initialize(snapshot.config, snapshot.initialTerrain,
                            snapshot.bounds, snapshot.inputs)) {
        result.error = staging.lastError();
        return result;
    }
    bool ok = false;
    std::size_t replayed = 0;
    if (selectedCheckpoint && selectedCheckpoint->state) {
        result.fromCheckpoint = true;
        result.checkpointName = selectedCheckpoint->name;
        const std::size_t startIndex = selectedCheckpoint->nextEventIndex;
        ok = staging.simulateFromStateToElapsedYears(
            *selectedCheckpoint->state, startIndex, time.years(), cancel,
            progress);
        replayed = staging.nextEventIndex() > startIndex
                       ? staging.nextEventIndex() - startIndex
                       : 0u;
    } else {
        ok = staging.simulateToElapsedYears(time.years(), cancel, progress);
        replayed = staging.eventCount();
    }
    if (staging.cancelled()) {
        result.cancelled = true;
        result.error = "geological history evaluation cancelled";
        return result;
    }
    if (!ok) {
        result.error = staging.lastError();
        return result;
    }
    auto finalRaw =
        std::make_shared<GeologicalState>(staging.state());
    auto trackedState = trackState(std::move(finalRaw));
    if (!trackedState) {
        result.error = "geological history state memory budget denied: " +
                       lastBudgetDiagnostic_;
        return result;
    }
    const auto scheduled = staging.scheduledEvents();
    const double targetYears = time.years();
    bool boundary = true;
    std::size_t nextIndex = 0;
    for (const GeologicalEvent& event : snapshot.config.events) {
        if (!event.enabled) continue;
        if (event.startTimeYears < targetYears - 1.0e-6 &&
            event.endTimeYears() > targetYears + 1.0e-6) {
            boundary = false;
            break;
        }
    }
    for (const GeologicalEvent& event : scheduled) {
        if (event.startTimeYears < targetYears - 1.0e-6) ++nextIndex;
    }
    result.valid = true;
    result.state = trackedState;
    result.time = time;
    result.ageMa = snapshot.config.ageMaAtElapsed(targetYears);
    result.replayedEvents = replayed;
    result.elapsedMs = msSince(startClock);

    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Branch* branch = findBranchLocked(branchId);
    if (!branch) {
        result.valid = false;
        result.error = "branch was deleted during evaluation";
        return result;
    }
    // A concurrent event edit may have invalidated this branch after the
    // snapshot was taken; do not commit stale state.
    if (branch->config.events.size() != snapshot.config.events.size()) {
        result.valid = false;
        result.error = "branch history changed during evaluation";
        return result;
    }
    branch->currentTime = time;
    branch->currentState = trackedState;
    branch->evaluated = true;
    branch->currentBoundary = boundary;
    branch->currentNextEventIndex = nextIndex;
    ++evaluationCount_;
    replayEventsTotal_ += replayed;
    if (result.fromCheckpoint) ++checkpointsUsedTotal_;
    collectDeltasLocked(*branch, *trackedState, time);
    if (boundary && time > GeologicalTimePoint()) {
        bool haveSameTime = false;
        for (const auto& cp : branch->checkpoints)
            if (cp && cp->time == time && cp->resumable) haveSameTime = true;
        if (!haveSameTime) {
            auto checkpoint = std::make_shared<GeologicalHistoryCheckpoint>();
            checkpoint->name = "auto-" + std::to_string(branch->nextGeneration);
            checkpoint->time = time;
            checkpoint->ageMa = result.ageMa;
            checkpoint->nextEventIndex = nextIndex;
            checkpoint->automatic = true;
            checkpoint->resumable = true;
            checkpoint->state = trackedState;
            checkpoint->generation = branch->nextGeneration++;
            branch->checkpoints.push_back(std::move(checkpoint));
            const std::size_t maxAutomatic = static_cast<std::size_t>(
                std::max(1, branch->config.maxCheckpoints));
            std::size_t automaticCount = 0;
            for (const auto& cp : branch->checkpoints)
                if (cp && cp->automatic) ++automaticCount;
            while (automaticCount > maxAutomatic) {
                bool removed = false;
                for (std::size_t i = 0; i < branch->checkpoints.size(); ++i) {
                    const auto& cp = branch->checkpoints[i];
                    if (cp && cp->automatic && !cp->initial &&
                        cp->time != branch->currentTime) {
                        branch->checkpoints.erase(
                            branch->checkpoints.begin() +
                            static_cast<std::ptrdiff_t>(i));
                        removed = true;
                        --automaticCount;
                        break;
                    }
                }
                if (!removed) break;
            }
        }
    }
    return result;
}

GeologicalHistoryTimeline::EvaluationResult
GeologicalHistoryTimeline::evaluateAtAgeMa(
    const std::string& branchId, double ageMa,
    const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    return evaluateAt(branchId, timeFromAgeMa(ageMa), cancel, progress);
}

std::vector<std::string>
GeologicalHistoryTimeline::eventsAffectingRegion(
    const std::string& branchId, const BoundingBox& region) const {
    std::vector<std::string> ids;
    if (!regionValid(region)) return ids;
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    if (!branch) return ids;
    for (const GeologicalEvent& event : branch->config.events) {
        const BoundingBox influence =
            eventInfluenceBounds(event, branch->bounds);
        if (boxesOverlap(influence, region)) ids.push_back(event.id);
    }
    return ids;
}

std::string GeologicalHistoryTimeline::regionCacheKey(
    const std::string& branchId, GeologicalTimePoint time,
    const BoundingBox& region) const {
    const glm::vec3 mn = region.getMin();
    const glm::vec3 mx = region.getMax();
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "%s|%lld|%.3f,%.3f,%.3f,%.3f",
                  branchId.c_str(), static_cast<long long>(time.ticks()),
                  static_cast<double>(mn.x), static_cast<double>(mn.z),
                  static_cast<double>(mx.x), static_cast<double>(mx.z));
    return std::string(buffer);
}

std::shared_ptr<const GeologicalRegionProfile>
GeologicalHistoryTimeline::regionProfileAt(
    const std::string& branchId, GeologicalTimePoint time,
    const BoundingBox& region, const std::atomic<bool>* cancel) {
    if (!regionValid(region)) return {};
    const std::string key = regionCacheKey(branchId, time, region);
    {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        auto it = regionCache_.find(key);
        if (it != regionCache_.end()) {
            return it->second.region.profile;
        }
    }
    EvaluationResult evaluated = evaluateAt(branchId, time, cancel, {});
    if (!evaluated.valid || !evaluated.state) return {};
    auto profile = std::make_shared<GeologicalRegionProfile>(
        evaluated.state->regionProfile(region));
    if (!profile->valid) return {};
    auto tracked = trackProfile(std::move(profile));
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (regionCache_.size() >= 64u) {
        // Bounded compact region cache: remove oldest arbitrary entry not
        // pinned; callers keep shared profiles alive if still referenced.
        regionCache_.erase(regionCache_.begin());
    }
    RegionCacheEntry entry;
    entry.key = key;
    entry.region.id = memoryRegionIdFromKey(key.c_str());
    entry.region.bounds = region;
    entry.region.branchId = branchId;
    entry.region.time = time;
    entry.region.profile = tracked;
    entry.region.generation = regionCache_.size() + 1u;
    regionCache_.emplace(key, std::move(entry));
    return tracked;
}

std::size_t GeologicalHistoryTimeline::regionHistoryCount() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return regionCache_.size();
}

std::size_t GeologicalHistoryTimeline::regionCacheMemoryBytes() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::size_t bytes = 0;
    for (const auto& [key, entry] : regionCache_) {
        bytes += key.capacity() + entry.region.memoryBytes();
    }
    return bytes;
}

std::size_t GeologicalHistoryTimeline::checkpointMemoryBytes(
    const std::string& branchId) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const Branch* branch = findBranchLocked(branchId);
    if (!branch) return 0;
    std::set<const GeologicalState*> unique;
    for (const auto& cp : branch->checkpoints)
        if (cp && cp->state) unique.insert(cp->state.get());
    std::size_t bytes = 0;
    for (const GeologicalState* state : unique)
        bytes += state->memoryBytes();
    for (const auto& cp : branch->checkpoints) {
        if (cp) bytes += sizeof(GeologicalHistoryCheckpoint) +
                         cp->name.capacity();
    }
    return bytes;
}

std::size_t GeologicalHistoryTimeline::historyStorageBytes() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::size_t bytes = sizeof(*this);
    for (const GeologicalEpochMarker& marker : epochMarkers_)
        bytes += sizeof(marker) + marker.id.capacity() +
                 marker.name.capacity() + marker.description.capacity();
    for (const auto& [id, branch] : branches_) {
        bytes += sizeof(Branch) + id.capacity() + branch->parentId.capacity() +
                 branch->config.events.capacity() * sizeof(GeologicalEvent);
        for (const GeologicalEvent& event : branch->config.events)
            bytes += event.id.capacity() + event.label.capacity();
        for (const GeologicalHistoryDelta& delta : branch->deltas)
            bytes += delta.memoryBytes();
        for (const auto& cp : branch->checkpoints)
            if (cp) bytes += sizeof(GeologicalHistoryCheckpoint) +
                             cp->name.capacity();
    }
    return bytes;
}

std::size_t GeologicalHistoryTimeline::memoryUsageBytes() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::set<const GeologicalState*> uniqueStates;
    std::set<const GeologicalRegionProfile*> uniqueProfiles;
    std::size_t bytes = historyStorageBytes();
    for (const auto& [id, branch] : branches_) {
        for (const auto& cp : branch->checkpoints)
            if (cp && cp->state) uniqueStates.insert(cp->state.get());
        if (branch->currentState)
            uniqueStates.insert(branch->currentState.get());
    }
    for (const GeologicalState* state : uniqueStates)
        bytes += state->memoryBytes();
    for (const auto& [key, entry] : regionCache_) {
        bytes += key.capacity() + entry.region.memoryBytes();
        if (entry.region.profile)
            uniqueProfiles.insert(entry.region.profile.get());
    }
    for (const GeologicalRegionProfile* profile : uniqueProfiles)
        bytes += profile->memoryBytes();
    return bytes;
}

std::size_t GeologicalHistoryTimeline::evaluationCount() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return evaluationCount_;
}

std::size_t GeologicalHistoryTimeline::replayEventsTotal() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return replayEventsTotal_;
}

std::size_t GeologicalHistoryTimeline::checkpointsUsedTotal() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return checkpointsUsedTotal_;
}

geojson::Value GeologicalHistoryTimeline::serializeHistory() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setNumber(root, "formatVersion", 1.0);
    documentJsonSetMember(root, "config", rootConfig_.toJson());
    geojson::Value epochs;
    epochs.type = geojson::Value::Type::Array;
    for (const GeologicalEpochMarker& marker : epochMarkers_) {
        geojson::Value node;
        node.type = geojson::Value::Type::Object;
        setString(node, "id", marker.id);
        setString(node, "name", marker.name);
        setNumber(node, "timeTicks", static_cast<double>(marker.time.ticks()));
        setString(node, "description", marker.description);
        epochs.array.push_back(std::move(node));
    }
    documentJsonSetMember(root, "epochMarkers", std::move(epochs));
    geojson::Value branchArray;
    branchArray.type = geojson::Value::Type::Array;
    std::vector<BranchInfo> infos = branches();
    for (const BranchInfo& info : infos) {
        const Branch* branch = findBranchLocked(info.id);
        if (!branch) continue;
        geojson::Value node;
        node.type = geojson::Value::Type::Object;
        setString(node, "id", branch->id);
        setString(node, "parentId", branch->parentId);
        setNumber(node, "forkTicks",
                  static_cast<double>(branch->forkTime.ticks()));
        documentJsonSetMember(node, "config", branch->config.toJson());
        branchArray.array.push_back(std::move(node));
    }
    documentJsonSetMember(root, "branches", std::move(branchArray));
    return root;
}

bool GeologicalHistoryTimeline::restoreHistory(
    const geojson::Value& document,
    std::shared_ptr<const HeightFunction> initialTerrain,
    const BoundingBox& bounds, const GeologicalSimulationInputs& inputs,
    std::string* error) {
    if (!document.isObject()) {
        if (error) *error = "history document is not an object";
        return false;
    }
    double version = 0.0;
    if (!documentJsonReadNumber(document, "formatVersion", version) ||
        version != 1.0) {
        if (error) *error = "unsupported geological history format version";
        return false;
    }
    const geojson::Value* configNode = document.find("config");
    if (!configNode || !configNode->isObject()) {
        if (error) *error = "history document has no config";
        return false;
    }
    GeologicalTimelineConfig rootConfig;
    rootConfig.fromJson(*configNode);
    if (!initialize(rootConfig, initialTerrain, bounds, inputs, error))
        return false;
    if (const geojson::Value* epochs = document.find("epochMarkers");
        epochs && epochs->isArray()) {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        epochMarkers_.clear();
        for (const geojson::Value& node : epochs->array) {
            if (!node.isObject()) continue;
            GeologicalEpochMarker marker;
            documentJsonReadString(node, "id", marker.id);
            documentJsonReadString(node, "name", marker.name);
            double ticks = 0.0;
            if (documentJsonReadNumber(node, "timeTicks", ticks))
                marker.time = GeologicalTimePoint::fromTicks(
                    static_cast<GeologicalTimeTicks>(std::llround(ticks)));
            documentJsonReadString(node, "description", marker.description);
            if (!marker.id.empty()) epochMarkers_.push_back(std::move(marker));
        }
    }
    if (const geojson::Value* branchArray = document.find("branches");
        branchArray && branchArray->isArray()) {
        for (const geojson::Value& node : branchArray->array) {
            if (!node.isObject()) continue;
            std::string id;
            documentJsonReadString(node, "id", id);
            if (id.empty() || id == "main") continue;
            std::string parentId;
            documentJsonReadString(node, "parentId", parentId);
            double forkTicks = 0.0;
            documentJsonReadNumber(node, "forkTicks", forkTicks);
            const auto forkTime = GeologicalTimePoint::fromTicks(
                static_cast<GeologicalTimeTicks>(std::llround(forkTicks)));
            std::string branchError;
            if (!createBranch(id, parentId.empty() ? "main" : parentId,
                              forkTime, &branchError)) {
                if (error) *error = branchError;
                return false;
            }
            const geojson::Value* branchConfig = node.find("config");
            if (branchConfig && branchConfig->isObject()) {
                GeologicalTimelineConfig parsed;
                parsed.fromJson(*branchConfig);
                std::lock_guard<std::recursive_mutex> lock(mutex_);
                Branch* branch = findBranchLocked(id);
                if (branch) branch->config = parsed;
            }
        }
    }
    lastError_.clear();
    return true;
}
