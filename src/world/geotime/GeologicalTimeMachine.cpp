#include "src/world/geotime/GeologicalTimeMachine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <queue>
#include <utility>
#include <vector>

#include "src/core/math/Perlin2D.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalRockCatalog.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kDegToRad = kPi / 180.0f;

float clamp01(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
}
float mixValue(float a, float b, float t) { return a + (b - a) * t; }
float smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0 + 1.0e-8f)) return x >= e1 ? 1.0f : 0.0f;
    const float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
double finiteOr(double value, double fallback) {
    return std::isfinite(value) ? value : fallback;
}
double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}
float seededPerlin(float x, float z, float wavelength, std::uint32_t seed,
                   std::uint32_t channel) {
    wavelength = std::max(wavelength, 1.0f);
    const float sx = static_cast<float>(seed & 0xffffu) * 0.0137f +
                     static_cast<float>(channel) * 17.31f;
    const float sz = static_cast<float>((seed >> 16) & 0xffffu) * 0.0113f -
                     static_cast<float>(channel) * 29.73f;
    return Perlin2D::sample(
        glm::vec2(x / wavelength + sx, z / wavelength + sz));
}

class StateHeightFunction : public HeightFunction {
public:
    explicit StateHeightFunction(const GeologicalState& state)
        : state_(state) {}
    float getHeightAt(float x, float z) const override {
        return state_.heightAt(x, z);
    }

private:
    const GeologicalState& state_;
};

float sampleHeightBilinear(const GeologicalState& state,
                           const std::vector<float>& heights, int cols,
                           int rows, float x, float z) {
    const glm::vec3 mn = state.bounds().getMin();
    const glm::vec3 mx = state.bounds().getMax();
    const float cx = std::clamp(x, mn.x, mx.x);
    const float cz = std::clamp(z, mn.z, mx.z);
    const float step = state.cellStepMeters();
    const float gx = (cx - mn.x) / step;
    const float gz = (cz - mn.z) / step;
    const int c0 = std::clamp(static_cast<int>(std::floor(gx)), 0, cols - 2);
    const int r0 = std::clamp(static_cast<int>(std::floor(gz)), 0, rows - 2);
    const float tx = std::clamp(gx - static_cast<float>(c0), 0.0f, 1.0f);
    const float tz = std::clamp(gz - static_cast<float>(r0), 0.0f, 1.0f);
    auto at = [&](int c, int r) -> float {
        return heights[static_cast<std::size_t>(r) *
                           static_cast<std::size_t>(cols) +
                       static_cast<std::size_t>(c)];
    };
    const float a = mixValue(at(c0, r0), at(c0 + 1, r0), tx);
    const float b = mixValue(at(c0, r0 + 1), at(c0 + 1, r0 + 1), tx);
    return mixValue(a, b, tz);
}

} // namespace

GeologicalTimeMachine::GeologicalTimeMachine() = default;

GeologicalTimeMachine::~GeologicalTimeMachine() {
    releaseAccounting();
}

void GeologicalTimeMachine::setMemoryBudgetController(
    MemoryBudgetController* controller) {
    if (memoryBudgetController_ == controller) return;
    releaseAccounting();
    memoryBudgetController_ = controller;
}

std::size_t GeologicalTimeMachine::memoryUsageBytes() const {
    return sizeof(*this) + initialState_.memoryBytes() +
           currentState_.memoryBytes() +
           [&]() {
               std::size_t bytes = 0;
               for (const GeologicalCheckpoint& checkpoint : checkpoints_)
                   bytes += checkpoint.state.memoryBytes();
               return bytes;
           }();
}

void GeologicalTimeMachine::releaseAccounting() {
    if (memoryBudgetController_ != nullptr) {
        auto release = [&](std::uint64_t bytes) {
            if (bytes == 0) return;
            memoryBudgetController_->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Geology, kMemoryRegionGlobal);
        };
        release(accountedInitialBytes_);
        release(accountedCurrentBytes_);
        for (const auto& [name, bytes] : accountedCheckpointBytes_) {
            (void)name;
            release(bytes);
        }
    }
    accountedInitialBytes_ = 0;
    accountedCurrentBytes_ = 0;
    accountedCheckpointBytes_.clear();
}

void GeologicalTimeMachine::updateCurrentAccounting() {
    if (memoryBudgetController_ == nullptr) return;
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(currentState_.memoryBytes());
    if (bytes > accountedCurrentBytes_) {
        const std::uint64_t delta = bytes - accountedCurrentBytes_;
        memoryBudgetController_->accounting().recordAllocation(
            delta, delta, delta, MemoryCategory::ReconstructibleDerived,
            MemorySubsystem::Geology, kMemoryRegionGlobal);
    } else if (accountedCurrentBytes_ > bytes) {
        const std::uint64_t delta = accountedCurrentBytes_ - bytes;
        memoryBudgetController_->accounting().recordDeallocation(
            delta, delta, delta, MemoryCategory::ReconstructibleDerived,
            MemorySubsystem::Geology, kMemoryRegionGlobal);
    }
    accountedCurrentBytes_ = bytes;
}

bool GeologicalTimeMachine::admitStateBytes(std::uint64_t bytes,
                                            bool deferrable,
                                            std::string* diagnostic) {
    if (memoryBudgetController_ == nullptr) return true;
    MemoryAllocationRequest request;
    request.bytes = bytes;
    request.category = MemoryCategory::ReconstructibleDerived;
    request.subsystem = MemorySubsystem::Geology;
    request.priority = MemoryRequestPriority::Normal;
    request.reconstructible = true;
    request.allowEvictReconstructible = false;
    request.deferrable = deferrable;
    request.description = "geological state/checkpoint";
    MemoryAdmissionResult result = memoryBudgetController_->admit(request);
    if (!result.admitted()) {
        lastBudgetDiagnostic_ = result.diagnostic;
        if (diagnostic) *diagnostic = result.diagnostic;
        return false;
    }
    result.reservation.commit(result.grantedBytes, result.grantedBytes);
    return true;
}

bool GeologicalTimeMachine::trackCheckpointBytes(const std::string& name,
                                                 std::uint64_t bytes,
                                                 bool deferrable,
                                                 std::string* diagnostic) {
    releaseCheckpointBytes(name);
    if (!admitStateBytes(bytes, deferrable, diagnostic)) return false;
    accountedCheckpointBytes_[name] = bytes;
    return true;
}

void GeologicalTimeMachine::releaseCheckpointBytes(const std::string& name) {
    auto it = accountedCheckpointBytes_.find(name);
    if (it == accountedCheckpointBytes_.end()) return;
    if (memoryBudgetController_ != nullptr && it->second > 0) {
        memoryBudgetController_->accounting().recordDeallocation(
            it->second, it->second, it->second,
            MemoryCategory::ReconstructibleDerived, MemorySubsystem::Geology,
            kMemoryRegionGlobal);
    }
    accountedCheckpointBytes_.erase(it);
}

bool GeologicalTimeMachine::initialize(
    const GeologicalTimelineConfig& config,
    std::shared_ptr<const HeightFunction> initialTerrain,
    const BoundingBox& bounds,
    const GeologicalSimulationInputs& inputs) {
    releaseAccounting();
    initialized_ = false;
    paused_ = false;
    cancelled_ = false;
    partial_ = false;
    lastError_.clear();
    config_ = config;
    config_.sanitize();
    inputs_ = inputs;
    bounds_ = bounds;
    initialTerrain_ = std::move(initialTerrain);

    std::string validationError;
    if (!config_.validate(&validationError)) {
        lastError_ = validationError.empty()
                         ? "invalid geological timeline"
                         : validationError;
        return false;
    }
    if (!initialTerrain_) {
        lastError_ = "geological time machine requires an initial terrain";
        return false;
    }
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    if (!std::isfinite(mn.x) || !std::isfinite(mn.z) ||
        !std::isfinite(mx.x) || !std::isfinite(mx.z) ||
        !(mx.x > mn.x) || !(mx.z > mn.z) || !(mx.y > mn.y)) {
        lastError_ = "invalid geological simulation bounds";
        return false;
    }
    if (!buildSchedule(lastError_)) return false;

    const float step = config_.resolutionMeters;
    const int cols = std::max(
        2, static_cast<int>(std::ceil((mx.x - mn.x) / step)) + 1);
    const int rows = std::max(
        2, static_cast<int>(std::ceil((mx.z - mn.z) / step)) + 1);
    const std::size_t cellCount =
        static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows);
    if (cellCount > 2000000u) {
        lastError_ = "geological simulation resolution exceeds memory budget";
        return false;
    }
    const std::uint64_t estimatedBytes =
        static_cast<std::uint64_t>(cellCount) *
            (sizeof(float) * 33u + sizeof(std::uint32_t)) +
        sizeof(GeologicalState) * 4u + 4096u;
    if (memoryBudgetController_ != nullptr) {
        std::string budgetError;
        if (!admitStateBytes(estimatedBytes, false, &budgetError)) {
            lastError_ = "geological state memory budget denied: " + budgetError;
            return false;
        }
        accountedInitialBytes_ = estimatedBytes;
        accountedCurrentBytes_ = 0;
    }
    initialState_.allocate(bounds_, step, cols, rows);
    const float margin =
        std::min(1.0f, 0.25f * std::max(0.0f, mx.y - mn.y));
    const float lowerY = mn.y + margin;
    const float upperY = mx.y - margin;
    for (int row = 0; row < rows; ++row) {
        const float z = mn.z + static_cast<float>(row) * step;
        for (int col = 0; col < cols; ++col) {
            const float x = mn.x + static_cast<float>(col) * step;
            float height = initialTerrain_->getHeightAt(x, z);
            if (!std::isfinite(height)) height = config_.waterLevelMeters;
            height = std::clamp(height, lowerY, upperY);
            const std::size_t i =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(cols) +
                static_cast<std::size_t>(col);
            initialState_.initialHeights_[i] = height;
            initialState_.heights_[i] = height;
        }
    }
    initialState_.waterLevelMeters_ = config_.waterLevelMeters;
    initialState_.initialSeaLevelMeters_ = config_.waterLevelMeters;
    initialState_.seaLevelMeters_ = config_.waterLevelMeters;
    initialState_.elapsedTimeYears_ = 0.0;
    initialState_.currentAgeMa_ = config_.startAgeMa;
    GeologicalLayer substrate;
    substrate.id = 0u;
    substrate.name = "Initial Substrate";
    substrate.sourceEventId = "";
    substrate.depositType = GeologicalDepositType::InitialSubstrate;
    substrate.rockType = config_.substrateRockType;
    substrate.material = geologicalClassForDeposit(
        GeologicalDepositType::InitialSubstrate);
    substrate.depositionTimeYears = 0.0;
    substrate.depositionAgeMa = config_.startAgeMa;
    substrate.compactionFactor = 1.0f;
    substrate.resistance = config_.substrateResistance;
    substrate.unconformityBelow = false;
    substrate.thickness.assign(cellCount,
                               config_.initialSubstrateThicknessMeters);
    substrate.initialThickness.assign(cellCount,
                                      config_.initialSubstrateThicknessMeters);
    initialState_.layers_.push_back(std::move(substrate));
    initialState_.seaLevelHistory_.push_back(
        GeologicalSeaLevelRecord{0.0, config_.startAgeMa,
                                 config_.waterLevelMeters, "initial"});
    initialState_.valid_ = true;
    initialState_.refreshDerived();
    currentState_ = initialState_;
    nextEventIndex_ = 0u;
    checkpoints_.clear();
    lastError_.clear();
    lastSimulationMs_ = 0.0;
    initialized_ = true;
    if (memoryBudgetController_ != nullptr) {
        // Convert the estimated reservation into exact state accounting.
        if (accountedInitialBytes_ > 0) {
            memoryBudgetController_->accounting().recordDeallocation(
                accountedInitialBytes_, accountedInitialBytes_,
                accountedInitialBytes_, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Geology, kMemoryRegionGlobal);
            accountedInitialBytes_ = 0;
        }
        accountedInitialBytes_ =
            static_cast<std::uint64_t>(initialState_.memoryBytes());
        accountedCurrentBytes_ = 0;
        memoryBudgetController_->accounting().recordAllocation(
            accountedInitialBytes_, accountedInitialBytes_,
            accountedInitialBytes_, MemoryCategory::ReconstructibleDerived,
            MemorySubsystem::Geology, kMemoryRegionGlobal);
        updateCurrentAccounting();
    }
    return true;
}

bool GeologicalTimeMachine::buildSchedule(std::string& error) {
    order_.clear();
    const std::size_t count = config_.events.size();
    if (count == 0u) return true;
    std::vector<std::vector<std::size_t>> dependents(count);
    std::vector<int> indegree(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        for (const std::string& dep : config_.events[i].dependencies) {
            std::size_t found = count;
            for (std::size_t j = 0; j < count; ++j) {
                if (config_.events[j].id == dep) {
                    found = j;
                    break;
                }
            }
            if (found == count) {
                error = "event '" + config_.events[i].id +
                        "' depends on missing event '" + dep + "'";
                return false;
            }
            dependents[found].push_back(i);
            ++indegree[i];
        }
    }
    using QueueItem = std::pair<double, std::size_t>;
    auto greater = [](const QueueItem& a, const QueueItem& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second > b.second;
    };
    std::priority_queue<QueueItem, std::vector<QueueItem>, decltype(greater)>
        ready(greater);
    for (std::size_t i = 0; i < count; ++i) {
        if (indegree[i] == 0)
            ready.push({config_.events[i].startTimeYears, i});
    }
    while (!ready.empty()) {
        const std::size_t index = ready.top().second;
        ready.pop();
        order_.push_back(index);
        for (std::size_t dependent : dependents[index]) {
            if (--indegree[dependent] == 0)
                ready.push({config_.events[dependent].startTimeYears,
                            dependent});
        }
    }
    if (order_.size() != count) {
        error = "geological event dependency cycle";
        return false;
    }
    return true;
}

void GeologicalTimeMachine::updateStateTime(GeologicalState& state,
                                            double elapsedYears) const {
    const double clamped = std::clamp(elapsedYears, 0.0,
                                      config_.durationYears());
    state.elapsedTimeYears_ = clamped;
    state.currentAgeMa_ = config_.ageMaAtElapsed(clamped);
}

void GeologicalTimeMachine::publishProgress(
    const std::function<void(const GeologicalSimulationProgress&)>& cb,
    const GeologicalEvent* event, std::size_t completed, double elapsed,
    double ageMa, bool running, bool pausedNow, bool cancelledNow,
    bool failed, float progress, const std::string& message) {
    if (!cb) return;
    GeologicalSimulationProgress p;
    p.valid = true;
    p.running = running;
    p.paused = pausedNow;
    p.cancelled = cancelledNow;
    p.failed = failed;
    p.completedEvents = completed;
    p.totalEvents = order_.size();
    if (event) {
        p.currentEventId = event->id;
        p.currentEventType = event->type;
    }
    p.progress = std::clamp(progress, 0.0f, 1.0f);
    p.elapsedYears = elapsed;
    p.ageMa = ageMa;
    p.message = message;
    cb(p);
}

bool GeologicalTimeMachine::reset() {
    if (!initialized_) return false;
    for (const auto& [name, bytes] : accountedCheckpointBytes_) {
        (void)name; (void)bytes;
    }
    for (auto it = accountedCheckpointBytes_.begin();
         it != accountedCheckpointBytes_.end();) {
        auto next = std::next(it);
        releaseCheckpointBytes(it->first);
        it = next;
    }
    currentState_ = initialState_;
    nextEventIndex_ = 0u;
    paused_ = false;
    cancelled_ = false;
    partial_ = false;
    lastError_.clear();
    checkpoints_.clear();
    updateCurrentAccounting();
    return true;
}

void GeologicalTimeMachine::addAutomaticCheckpoint() {
    if (!initialized_ || !currentState_.valid_) return;
    double lastAutoElapsed = -1.0;
    int autoCount = 0;
    for (const GeologicalCheckpoint& checkpoint : checkpoints_) {
        if (checkpoint.automatic) {
            lastAutoElapsed = std::max(lastAutoElapsed,
                                       checkpoint.elapsedTimeYears);
            ++autoCount;
        }
    }
    if (lastAutoElapsed >= 0.0 &&
        currentState_.elapsedTimeYears_ - lastAutoElapsed <
            config_.checkpointIntervalYears - 1.0) {
        return;
    }
    GeologicalCheckpoint checkpoint;
    checkpoint.name = "auto-" + std::to_string(autoCount + 1);
    checkpoint.elapsedTimeYears = currentState_.elapsedTimeYears_;
    checkpoint.ageMa = currentState_.currentAgeMa_;
    checkpoint.nextEventIndex = nextEventIndex_;
    checkpoint.automatic = true;
    checkpoint.state = currentState_;
    std::string budgetError;
    if (!trackCheckpointBytes(checkpoint.name,
                              static_cast<std::uint64_t>(
                                  checkpoint.state.memoryBytes()),
                              true, &budgetError)) {
        if (lastBudgetDiagnostic_.empty()) lastBudgetDiagnostic_ = budgetError;
        return;
    }
    checkpoints_.push_back(std::move(checkpoint));
    // Keep bounded automatic checkpoints while retaining manual ones.
    while (autoCount + 1 > config_.maxCheckpoints) {
        bool removed = false;
        for (std::size_t i = 0; i < checkpoints_.size(); ++i) {
            if (checkpoints_[i].automatic) {
                releaseCheckpointBytes(checkpoints_[i].name);
                releaseCheckpointBytes(checkpoints_[i].name);
                checkpoints_.erase(checkpoints_.begin() +
                                   static_cast<std::ptrdiff_t>(i));
                removed = true;
                break;
            }
        }
        if (!removed) break;
        --autoCount;
    }
}

bool GeologicalTimeMachine::simulate(
    const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    if (!initialized_) {
        lastError_ = "geological time machine is not initialized";
        return false;
    }
    if (partial_) {
        if (!reset()) return false;
    }
    if (paused_) {
        lastError_ = "geological simulation is paused";
        publishProgress(progress, nullptr, nextEventIndex_,
                        currentState_.elapsedTimeYears_,
                        currentState_.currentAgeMa_, false, true, false, false,
                        static_cast<float>(nextEventIndex_) /
                            static_cast<float>(std::max<std::size_t>(
                                order_.size(), 1u)),
                        "Paused");
        return false;
    }
    cancelled_ = false;
    lastError_.clear();
    const auto startClock = Clock::now();
    publishProgress(progress, nullptr, nextEventIndex_,
                    currentState_.elapsedTimeYears_,
                    currentState_.currentAgeMa_, true, false, false, false,
                    static_cast<float>(nextEventIndex_) /
                        static_cast<float>(std::max<std::size_t>(
                            order_.size(), 1u)),
                    "Starting geological simulation");
    while (nextEventIndex_ < order_.size()) {
        if (cancel != nullptr && cancel->load(std::memory_order_acquire)) {
            cancelled_ = true;
            lastError_ = "geological simulation cancelled";
            break;
        }
        if (paused_) break;
        const GeologicalEvent& event =
            config_.events[order_[nextEventIndex_]];
        publishProgress(
            progress, &event, nextEventIndex_,
            currentState_.elapsedTimeYears_, currentState_.currentAgeMa_, true,
            false, false, false,
            static_cast<float>(nextEventIndex_) /
                static_cast<float>(std::max<std::size_t>(order_.size(), 1u)),
            std::string("Applying ") + geologicalEventTypeName(event.type));
        if (!applyEvent(currentState_, event, 1.0, config_)) {
            lastError_ = "event '" + event.id + "' failed";
            publishProgress(progress, &event, nextEventIndex_,
                            currentState_.elapsedTimeYears_,
                            currentState_.currentAgeMa_, false, false, false,
                            true, 0.0f, lastError_);
            return false;
        }
        updateStateTime(currentState_,
                        std::max(currentState_.elapsedTimeYears_,
                                 event.endTimeYears()));
        ++nextEventIndex_;
        updateCurrentAccounting();
        addAutomaticCheckpoint();
        publishProgress(
            progress, &event, nextEventIndex_,
            currentState_.elapsedTimeYears_, currentState_.currentAgeMa_, true,
            paused_, false, false,
            static_cast<float>(nextEventIndex_) /
                static_cast<float>(std::max<std::size_t>(order_.size(), 1u)),
            std::string("Completed ") + event.id);
        if (paused_) break;
    }
    if (nextEventIndex_ >= order_.size()) {
        updateStateTime(currentState_, config_.durationYears());
        // Record a final snapshot when the interval did not already capture it.
        double lastCheckpointElapsed = -1.0;
        for (const GeologicalCheckpoint& checkpoint : checkpoints_)
            lastCheckpointElapsed =
                std::max(lastCheckpointElapsed, checkpoint.elapsedTimeYears);
        if (lastCheckpointElapsed < currentState_.elapsedTimeYears_ - 1.0) {
            GeologicalCheckpoint finalCheckpoint;
            finalCheckpoint.name = "final";
            finalCheckpoint.elapsedTimeYears =
                currentState_.elapsedTimeYears_;
            finalCheckpoint.ageMa = currentState_.currentAgeMa_;
            finalCheckpoint.nextEventIndex = nextEventIndex_;
            finalCheckpoint.automatic = true;
            finalCheckpoint.state = currentState_;
            std::string budgetError;
            if (trackCheckpointBytes(finalCheckpoint.name,
                                     static_cast<std::uint64_t>(
                                         finalCheckpoint.state.memoryBytes()),
                                     false, &budgetError)) {
                checkpoints_.push_back(std::move(finalCheckpoint));
            } else if (lastBudgetDiagnostic_.empty()) {
                lastBudgetDiagnostic_ = budgetError;
            }
            int autoCount = 0;
            for (const GeologicalCheckpoint& checkpoint : checkpoints_)
                if (checkpoint.automatic) ++autoCount;
            while (autoCount > config_.maxCheckpoints) {
                bool removed = false;
                for (std::size_t i = 0; i < checkpoints_.size(); ++i) {
                    if (checkpoints_[i].automatic &&
                        checkpoints_[i].name != "final") {
                        releaseCheckpointBytes(checkpoints_[i].name);
                        checkpoints_.erase(
                            checkpoints_.begin() +
                            static_cast<std::ptrdiff_t>(i));
                        removed = true;
                        break;
                    }
                }
                if (!removed) break;
                --autoCount;
            }
        }
        lastSimulationMs_ = msSince(startClock);
        publishProgress(progress, nullptr, order_.size(),
                        currentState_.elapsedTimeYears_,
                        currentState_.currentAgeMa_, false, false, false, false,
                        1.0f, "Geological simulation complete");
        return true;
    }
    lastSimulationMs_ = msSince(startClock);
    publishProgress(progress, nullptr, nextEventIndex_,
                    currentState_.elapsedTimeYears_,
                    currentState_.currentAgeMa_, false, paused_, cancelled_,
                    false,
                    static_cast<float>(nextEventIndex_) /
                        static_cast<float>(std::max<std::size_t>(
                            order_.size(), 1u)),
                    cancelled_ ? "Cancelled" : "Paused");
    return false;
}

bool GeologicalTimeMachine::stepEvent() {
    if (!initialized_ || partial_) return false;
    if (nextEventIndex_ >= order_.size()) return false;
    const GeologicalEvent& event = config_.events[order_[nextEventIndex_]];
    const auto startClock = Clock::now();
    if (!applyEvent(currentState_, event, 1.0, config_)) {
        lastError_ = "event '" + event.id + "' failed";
        return false;
    }
    updateStateTime(currentState_,
                    std::max(currentState_.elapsedTimeYears_,
                             event.endTimeYears()));
    ++nextEventIndex_;
    updateCurrentAccounting();
    addAutomaticCheckpoint();
    lastSimulationMs_ = msSince(startClock);
    return true;
}

bool GeologicalTimeMachine::simulateToElapsedYears(
    double elapsedYears, const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    if (!initialized_) {
        lastError_ = "geological time machine is not initialized";
        return false;
    }
    const double duration = config_.durationYears();
    const double target =
        std::clamp(finiteOr(elapsedYears, 0.0), 0.0, duration);
    currentState_ = initialState_;
    nextEventIndex_ = 0u;
    paused_ = false;
    cancelled_ = false;
    partial_ = target < duration - 1.0;
    lastError_.clear();
    const auto startClock = Clock::now();
    publishProgress(progress, nullptr, 0u, 0.0, config_.startAgeMa, true,
                    false, false, false, 0.0f,
                    "Evaluating geological age");
    std::size_t processed = 0u;
    for (std::size_t k = 0; k < order_.size(); ++k) {
        if (cancel != nullptr && cancel->load(std::memory_order_acquire)) {
            cancelled_ = true;
            lastError_ = "geological simulation cancelled";
            break;
        }
        const GeologicalEvent& event = config_.events[order_[k]];
        if (!event.enabled) {
            GeologicalEventRecord record;
            record.id = event.id;
            record.label = event.label;
            record.type = event.type;
            record.startTimeYears = event.startTimeYears;
            record.durationYears = event.durationYears;
            record.enabled = false;
            record.appliedFraction = 0.0;
            record.seed = event.seed;
            record.message = "Disabled";
            currentState_.eventRecords_.push_back(std::move(record));
            ++processed;
            continue;
        }
        if (event.startTimeYears >= target) break;
        const double p = std::clamp(
            (target - event.startTimeYears) / event.durationYears, 0.0, 1.0);
        if (p <= 0.0) continue;
        if (!applyEvent(currentState_, event, p, config_)) {
            lastError_ = "event '" + event.id + "' failed";
            publishProgress(progress, &event, processed,
                            currentState_.elapsedTimeYears_,
                            config_.ageMaAtElapsed(target), false, false, false,
                            true, 0.0f, lastError_);
            return false;
        }
        updateStateTime(currentState_,
                        std::min(target, event.startTimeYears +
                                             event.durationYears * p));
        ++processed;
        publishProgress(
            progress, &event, processed,
            currentState_.elapsedTimeYears_,
            config_.ageMaAtElapsed(currentState_.elapsedTimeYears_), true,
            false, false, false,
            static_cast<float>(processed) /
                static_cast<float>(std::max<std::size_t>(order_.size(), 1u)),
            std::string("Applied ") + event.id);
    }
    updateStateTime(currentState_, target);
    updateCurrentAccounting();
    nextEventIndex_ = order_.size();
    if (partial_) nextEventIndex_ = 0u;
    lastSimulationMs_ = msSince(startClock);
    if (!cancelled_ && target >= duration - 1.0 && checkpoints_.empty()) {
        GeologicalCheckpoint finalCheckpoint;
        finalCheckpoint.name = "final";
        finalCheckpoint.elapsedTimeYears = target;
        finalCheckpoint.ageMa = config_.ageMaAtElapsed(target);
        finalCheckpoint.nextEventIndex = order_.size();
        finalCheckpoint.automatic = true;
        finalCheckpoint.state = currentState_;
        std::string budgetError;
        if (trackCheckpointBytes(finalCheckpoint.name,
                                 static_cast<std::uint64_t>(
                                     finalCheckpoint.state.memoryBytes()),
                                 false, &budgetError)) {
            checkpoints_.push_back(std::move(finalCheckpoint));
        } else if (lastBudgetDiagnostic_.empty()) {
            lastBudgetDiagnostic_ = budgetError;
        }
    }
    publishProgress(progress, nullptr, processed, target,
                    config_.ageMaAtElapsed(target), false, false, cancelled_,
                    false, 1.0f,
                    cancelled_ ? "Cancelled"
                               : "Selected geological age evaluated");
    return !cancelled_;
}

bool GeologicalTimeMachine::simulateFromStateToElapsedYears(
    const GeologicalState& baseState, std::size_t startEventIndex,
    double elapsedYears, const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    if (!initialized_) {
        lastError_ = "geological time machine is not initialized";
        return false;
    }
    if (!baseState.valid() || startEventIndex > order_.size()) {
        lastError_ = "invalid checkpoint state for geological evaluation";
        return false;
    }
    const double duration = config_.durationYears();
    const double target =
        std::clamp(finiteOr(elapsedYears, 0.0), 0.0, duration);
    currentState_ = baseState;
    nextEventIndex_ = startEventIndex;
    paused_ = false;
    cancelled_ = false;
    partial_ = target < duration - 1.0;
    lastError_.clear();
    const auto startClock = Clock::now();
    publishProgress(progress, nullptr, startEventIndex,
                    currentState_.elapsedTimeYears_,
                    currentState_.currentAgeMa_, true, false, false, false,
                    static_cast<float>(startEventIndex) /
                        static_cast<float>(std::max<std::size_t>(
                            order_.size(), 1u)),
                    "Resuming geological evaluation from checkpoint");
    std::size_t processed = startEventIndex;
    for (std::size_t k = startEventIndex; k < order_.size(); ++k) {
        if (cancel != nullptr && cancel->load(std::memory_order_acquire)) {
            cancelled_ = true;
            lastError_ = "geological simulation cancelled";
            break;
        }
        const GeologicalEvent& event = config_.events[order_[k]];
        if (event.startTimeYears >= target) break;
        if (!event.enabled) {
            GeologicalEventRecord record;
            record.id = event.id;
            record.label = event.label;
            record.type = event.type;
            record.startTimeYears = event.startTimeYears;
            record.durationYears = event.durationYears;
            record.enabled = false;
            record.appliedFraction = 0.0;
            record.seed = event.seed;
            record.message = "Disabled";
            currentState_.eventRecords_.push_back(std::move(record));
            ++processed;
            ++nextEventIndex_;
            continue;
        }
        const double p =
            std::clamp((target - event.startTimeYears) / event.durationYears,
                       0.0, 1.0);
        if (p <= 0.0) continue;
        if (!applyEvent(currentState_, event, p, config_)) {
            lastError_ = "event '" + event.id + "' failed";
            return false;
        }
        updateStateTime(currentState_,
                        std::min(target, event.startTimeYears +
                                             event.durationYears * p));
        ++processed;
        ++nextEventIndex_;
        updateCurrentAccounting();
        publishProgress(
            progress, &event, processed,
            currentState_.elapsedTimeYears_,
            config_.ageMaAtElapsed(currentState_.elapsedTimeYears_), true,
            false, false, false,
            static_cast<float>(processed) /
                static_cast<float>(std::max<std::size_t>(order_.size(), 1u)),
            std::string("Applied ") + event.id);
    }
    if (!cancelled_) {
        updateStateTime(currentState_, target);
        updateCurrentAccounting();
    }
    nextEventIndex_ = std::min(order_.size(), nextEventIndex_);
    lastSimulationMs_ = msSince(startClock);
    publishProgress(progress, nullptr, processed,
                    currentState_.elapsedTimeYears_,
                    config_.ageMaAtElapsed(currentState_.elapsedTimeYears_),
                    false, false, cancelled_, false, 1.0f,
                    cancelled_ ? "Cancelled"
                               : "Selected geological age evaluated");
    return !cancelled_;
}

bool GeologicalTimeMachine::simulateToAgeMa(
    double ageMa, const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    const double elapsed = config_.elapsedYearsAtAgeMa(ageMa);
    return simulateToElapsedYears(elapsed, cancel, progress);
}

bool GeologicalTimeMachine::replay(
    const std::atomic<bool>* cancel,
    const std::function<void(const GeologicalSimulationProgress&)>& progress) {
    if (!reset()) return false;
    return simulate(cancel, progress);
}

bool GeologicalTimeMachine::createCheckpoint(const std::string& name) {
    if (!initialized_) return false;
    std::string checkpointName = name.empty() ? "manual" : name;
    std::string budgetError;
    const std::uint64_t checkpointBytes =
        static_cast<std::uint64_t>(currentState_.memoryBytes());
    const std::string requestedName = checkpointName;
    for (GeologicalCheckpoint& checkpoint : checkpoints_) {
        if (checkpoint.name == checkpointName) {
            if (!trackCheckpointBytes(checkpointName, checkpointBytes, false,
                                      &budgetError)) {
                lastError_ = "geological checkpoint memory budget denied: " +
                             budgetError;
                return false;
            }
            checkpoint.elapsedTimeYears =
                currentState_.elapsedTimeYears_;
            checkpoint.ageMa = currentState_.currentAgeMa_;
            checkpoint.nextEventIndex = nextEventIndex_;
            checkpoint.automatic = false;
            checkpoint.state = currentState_;
            return true;
        }
    }
    if (!trackCheckpointBytes(checkpointName, checkpointBytes, false,
                              &budgetError)) {
        lastError_ = "geological checkpoint memory budget denied: " +
                     budgetError;
        return false;
    }
    GeologicalCheckpoint checkpoint;
    checkpoint.name = requestedName;
    checkpoint.elapsedTimeYears = currentState_.elapsedTimeYears_;
    checkpoint.ageMa = currentState_.currentAgeMa_;
    checkpoint.nextEventIndex = nextEventIndex_;
    checkpoint.automatic = false;
    checkpoint.state = currentState_;
    checkpoints_.push_back(std::move(checkpoint));
    return true;
}

bool GeologicalTimeMachine::restoreCheckpoint(const std::string& name) {
    if (!initialized_) return false;
    for (const GeologicalCheckpoint& checkpoint : checkpoints_) {
        if (checkpoint.name != name) continue;
        currentState_ = checkpoint.state;
        nextEventIndex_ = checkpoint.nextEventIndex;
        partial_ = false;
        paused_ = true;
        cancelled_ = false;
        lastError_.clear();
        updateCurrentAccounting();
        return true;
    }
    return false;
}

bool GeologicalTimeMachine::removeCheckpoint(const std::string& name) {
    for (std::size_t i = 0; i < checkpoints_.size(); ++i) {
        if (checkpoints_[i].name == name) {
            releaseCheckpointBytes(name);
            checkpoints_.erase(checkpoints_.begin() +
                               static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

bool GeologicalTimeMachine::setEventEnabled(const std::string& id,
                                            bool enabled) {
    for (GeologicalEvent& event : config_.events) {
        if (event.id == id) {
            event.enabled = enabled;
            return true;
        }
    }
    return false;
}

bool GeologicalTimeMachine::setEventIntensity(const std::string& id,
                                              float intensity) {
    for (GeologicalEvent& event : config_.events) {
        if (event.id == id) {
            event.intensity = intensity;
            event.sanitize();
            return true;
        }
    }
    return false;
}

GeologicalEvolutionResult GeologicalTimeMachine::result() const {
    GeologicalEvolutionResult out;
    if (!initialized_ || !currentState_.valid_) {
        out.error = lastError_.empty() ? "geological simulation unavailable"
                                       : lastError_;
        return out;
    }
    out.valid = true;
    out.initialState = std::make_shared<const GeologicalState>(initialState_);
    out.finalState = std::make_shared<const GeologicalState>(currentState_);
    out.checkpoints = checkpoints_;
    out.totalEvents = order_.size();
    std::size_t completed = 0u;
    for (const GeologicalEventRecord& record : currentState_.eventRecords_) {
        if (record.appliedFraction > 0.0) ++completed;
    }
    out.completedEvents = completed;
    out.simulationMs = lastSimulationMs_;
    out.initialStateMemoryBytes =
        static_cast<double>(initialState_.memoryBytes());
    out.error = lastError_;
    return out;
}

std::vector<GeologicalEvent> GeologicalTimeMachine::scheduledEvents() const {
    std::vector<GeologicalEvent> events;
    events.reserve(order_.size());
    for (std::size_t index : order_) events.push_back(config_.events[index]);
    return events;
}

bool GeologicalTimeMachine::applyEvent(GeologicalState& state,
                                       const GeologicalEvent& event,
                                       double progress,
                                       const GeologicalTimelineConfig& config) {
    if (!state.valid_ || state.layers_.empty()) return false;
    progress = std::clamp(progress, 0.0, 1.0);
    if (!event.enabled) {
        GeologicalEventRecord record;
        record.id = event.id;
        record.label = event.label;
        record.type = event.type;
        record.startTimeYears = event.startTimeYears;
        record.durationYears = event.durationYears;
        record.enabled = false;
        record.appliedFraction = 0.0;
        record.seed = event.seed;
        record.message = "Disabled";
        state.eventRecords_.push_back(std::move(record));
        return true;
    }
    if (progress <= 0.0) return true;
    const std::size_t n = state.cellCount();
    const int cols = state.cols_;
    const int rows = state.rows_;
    const float step = state.cellStepMeters_;
    const float cellArea = step * step;
    const std::vector<float> before = state.heights_;
    const float eventScale = event.intensity * static_cast<float>(progress);
    const glm::vec3 mn = state.bounds_.getMin();

    GeologicalEventRecord record;
    record.id = event.id;
    record.label = event.label;
    record.type = event.type;
    record.startTimeYears = event.startTimeYears;
    record.durationYears = event.durationYears;
    record.enabled = true;
    record.appliedFraction = progress;
    record.seed = event.seed;
    record.finalSeaLevelMeters = state.seaLevelMeters_;

    auto erodeCell = [&](std::size_t cell, float amount) -> float {
        float remaining = std::max(0.0f, amount);
        const float requested = remaining;
        for (std::size_t li = state.layers_.size(); li-- > 0;) {
            if (!(remaining > 1.0e-6f)) break;
            GeologicalLayer& layer = state.layers_[li];
            if (cell >= layer.thickness.size()) continue;
            float& thickness = layer.thickness[cell];
            if (!(thickness > 0.0f)) continue;
            const float take = std::min(thickness, remaining);
            thickness -= take;
            remaining -= take;
        }
        return requested - remaining;
    };
    auto createLayer = [&](GeologicalDepositType depositType,
                           const std::string& name) -> std::size_t {
        GeologicalLayer layer;
        layer.id = static_cast<std::uint32_t>(state.layers_.size());
        layer.name = name;
        layer.sourceEventId = event.id;
        layer.depositType = depositType;
        layer.rockType = GeologicalRockCatalog::rockTypeForDeposit(depositType);
        layer.material = geologicalClassForDeposit(depositType);
        layer.depositionTimeYears =
            event.startTimeYears + event.durationYears * progress;
        layer.depositionAgeMa =
            config.ageMaAtElapsed(layer.depositionTimeYears);
        layer.dipDegrees = event.layerDipDegrees;
        layer.strikeDegrees = event.layerStrikeDegrees;
        layer.compactionFactor = 1.0f;
        layer.resistance = geologicalDepositResistance(depositType);
        layer.unconformityBelow = event.unconformity;
        layer.thickness.assign(n, 0.0f);
        layer.initialThickness.assign(n, 0.0f);
        state.layers_.push_back(std::move(layer));
        return state.layers_.size() - 1;
    };

    auto cellX = [&](int col) {
        return mn.x + static_cast<float>(col) * step;
    };
    auto cellZ = [&](int row) {
        return mn.z + static_cast<float>(row) * step;
    };
    auto indexOf = [&](int col, int row) {
        return static_cast<std::size_t>(row) * static_cast<std::size_t>(cols) +
               static_cast<std::size_t>(col);
    };

    switch (event.type) {
        case GeologicalEventType::TectonicUplift:
        case GeologicalEventType::TectonicSubsidence:
        case GeologicalEventType::MountainBuilding: {
            const float sign =
                event.type == GeologicalEventType::TectonicSubsidence ? -1.0f
                                                                      : 1.0f;
            const float amplitude =
                sign * std::abs(event.verticalDisplacementMeters);
            const float wavelength =
                std::max(event.deformationWavelengthMeters, 64.0f);
            const float angle = event.orientationDegrees * kDegToRad;
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    const float noise = seededPerlin(
                        x, z, wavelength, event.seed, 0x11u);
                    float pattern = 0.70f + 0.30f * clamp01(0.5f + 0.5f * noise);
                    if (event.type ==
                        GeologicalEventType::MountainBuilding) {
                        const float d = x * std::sin(angle) -
                                        z * std::cos(angle);
                        const float ridgeNoise = seededPerlin(
                            x, z, wavelength * 0.55f, event.seed, 0x23u);
                        const float ridge =
                            std::pow(clamp01(1.0f -
                                             std::abs(ridgeNoise) * 1.6f),
                                     1.7f);
                        const float wave =
                            0.5f + 0.5f * std::cos(kTwoPi * d /
                                                   std::max(wavelength * 0.45f,
                                                            64.0f));
                        pattern = 0.34f + 0.40f * ridge + 0.26f * wave;
                    }
                    const float delta =
                        amplitude * eventScale * w * pattern;
                    state.heights_[i] += delta;
                    if (event.type ==
                        GeologicalEventType::TectonicSubsidence) {
                        state.subsidence_[i] += -delta;
                    } else if (event.type ==
                               GeologicalEventType::TectonicUplift) {
                        if (delta >= 0.0f)
                            state.uplift_[i] += delta;
                        else
                            state.subsidence_[i] += -delta;
                    } else {
                        if (delta >= 0.0f)
                            state.uplift_[i] += delta;
                        else
                            state.subsidence_[i] += -delta;
                    }
                }
            }
            record.message =
                "Broad regional deformation applied";
            break;
        }
        case GeologicalEventType::Folding: {
            GeologicalFold fold;
            fold.id = "fold-" + event.id;
            fold.sourceEventId = event.id;
            fold.style = event.foldStyle;
            fold.centerX = event.influence.centerX;
            fold.centerZ = event.influence.centerZ;
            fold.wavelengthMeters = event.foldWavelengthMeters;
            fold.amplitudeMeters =
                event.foldAmplitudeMeters * eventScale;
            fold.orientationDegrees = event.orientationDegrees;
            fold.phaseRadians = event.foldPhaseRadians;
            fold.sharpness = event.foldSharpness;
            if (event.influence.shape == GeologicalInfluenceShape::Circle)
                fold.extentMeters = event.influence.radiusX;
            else if (event.influence.shape == GeologicalInfluenceShape::Ellipse)
                fold.extentMeters =
                    std::max(event.influence.radiusX, event.influence.radiusZ);
            fold.sanitize();
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    const float delta = fold.displacementAt(x, z) * w;
                    state.heights_[i] += delta;
                    state.folding_[i] += delta;
                }
            }
            record.createdStructureId = fold.id;
            state.folds_.push_back(std::move(fold));
            record.message = "Sinusoidal fold structure created";
            break;
        }
        case GeologicalEventType::Faulting: {
            GeologicalFault fault;
            fault.id = "fault-" + event.id;
            fault.sourceEventId = event.id;
            fault.type = event.faultType;
            fault.originX = event.influence.centerX;
            fault.originZ = event.influence.centerZ;
            fault.strikeDegrees = event.faultStrikeDegrees;
            fault.lengthMeters = event.faultLengthMeters;
            fault.throwMeters =
                event.faultThrowMeters * eventScale;
            fault.zoneWidthMeters = event.faultZoneWidthMeters;
            fault.strikeSlipMeters =
                event.strikeSlipMeters * eventScale;
            fault.dipDegrees = event.faultDipDegrees;
            fault.sanitize();
            const std::vector<float> preFaultHeights = state.heights_;
            const float slipMagnitude =
                std::abs(fault.strikeSlipMeters);
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    float delta = fault.verticalDisplacementAt(x, z) * w;
                    const glm::vec2 shear =
                        fault.horizontalShearAt(x, z) * w;
                    const float shearLen = glm::length(shear);
                    if (slipMagnitude > 1.0e-4f && shearLen > 1.0e-5f) {
                        const float shifted = sampleHeightBilinear(
                            state, preFaultHeights, cols, rows,
                            x - shear.x, z - shear.y);
                        const float blend = clamp01(
                            shearLen / (0.5f * slipMagnitude + 1.0e-4f));
                        delta += (shifted - preFaultHeights[i]) * blend;
                    }
                    state.heights_[i] += delta;
                    state.faultDisplacement_[i] += delta;
                }
            }
            record.createdStructureId = fault.id;
            state.faults_.push_back(std::move(fault));
            record.message =
                "Fault throw/zone applied as a continuous ramp";
            break;
        }
        case GeologicalEventType::Sedimentation: {
            const GeologicalDepositType depositType =
                event.depositType == GeologicalDepositType::InitialSubstrate
                    ? GeologicalDepositType::Sedimentary
                    : event.depositType;
            const std::size_t layerIndex =
                createLayer(depositType, event.label);
            GeologicalLayer& layer = state.layers_[layerIndex];
            double depositedVolume = 0.0;
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    const float variation =
                        0.82f +
                        0.18f * clamp01(0.5f + 0.5f * seededPerlin(
                                                  x, z, 900.0f, event.seed,
                                                  0x31u));
                    const float thickness =
                        event.depositThicknessMeters * eventScale * w *
                        variation;
                    if (!(thickness > 1.0e-5f)) continue;
                    layer.thickness[i] += thickness;
                    layer.initialThickness[i] += thickness;
                    state.heights_[i] += thickness;
                    state.depositionHeight_[i] += thickness;
                    depositedVolume +=
                        static_cast<double>(thickness) * cellArea;
                }
            }
            record.createdLayerId = layer.id;
            record.depositedVolumeMeters3 = depositedVolume;
            record.message =
                std::string("Deposited ") + geologicalDepositTypeName(depositType);
            // Keep reference valid until after state usage (no vector growth).
            break;
        }
        case GeologicalEventType::Compaction: {
            const float fraction = std::clamp(
                event.compactionFraction * eventScale, 0.0f, 0.85f);
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    const float localFraction =
                        std::clamp(fraction * w, 0.0f, 0.85f);
                    if (!(localFraction > 1.0e-6f)) continue;
                    float removedTotal = 0.0f;
                    for (std::size_t li = 1; li < state.layers_.size();
                         ++li) {
                        GeologicalLayer& layer = state.layers_[li];
                        const float removed =
                            layer.thickness[i] * localFraction;
                        if (!(removed > 0.0f)) continue;
                        layer.thickness[i] -= removed;
                        layer.compactionFactor *=
                            (1.0f - localFraction);
                        removedTotal += removed;
                    }
                    state.heights_[i] -= removedTotal;
                }
            }
            record.message = "Overburden compaction approximation";
            break;
        }
        case GeologicalEventType::Volcanic: {
            const std::size_t layerIndex =
                createLayer(GeologicalDepositType::Volcanic, event.label);
            GeologicalLayer& layer = state.layers_[layerIndex];
            const float angle =
                event.lavaFlowDirectionDegrees * kDegToRad;
            const float dirX = std::cos(angle);
            const float dirZ = std::sin(angle);
            double depositedVolume = 0.0;
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    const float dx = x - event.influence.centerX;
                    const float dz = z - event.influence.centerZ;
                    const float r = std::sqrt(dx * dx + dz * dz);
                    float shape = 0.0f;
                    if (r < event.volcanicConeRadiusMeters) {
                        const float t =
                            1.0f - r / event.volcanicConeRadiusMeters;
                        shape += event.volcanicConeHeightMeters *
                                 std::pow(clamp01(t), 1.35f);
                    }
                    if (r < event.volcanicCraterRadiusMeters &&
                        event.volcanicCraterRadiusMeters > 0.0f) {
                        const float t =
                            1.0f - r / event.volcanicCraterRadiusMeters;
                        shape -= event.volcanicCraterDepthMeters *
                                 t * t * (3.0f - 2.0f * t);
                    }
                    if (r < event.volcanicCalderaRadiusMeters &&
                        event.volcanicCalderaRadiusMeters > 0.0f) {
                        const float collapse = event.volcanicCalderaCollapseMeters *
                            (1.0f - smoothstep(
                                        0.55f * event.volcanicCalderaRadiusMeters,
                                        event.volcanicCalderaRadiusMeters, r));
                        shape -= collapse;
                    }
                    if (event.lavaFlowLengthMeters > 0.0f &&
                        event.lavaFlowWidthMeters > 0.0f) {
                        const float along = dx * dirX + dz * dirZ;
                        const float across =
                            std::abs(-dx * dirZ + dz * dirX);
                        if (along >= 0.0f &&
                            along <= event.lavaFlowLengthMeters) {
                            const float tAlong =
                                along / event.lavaFlowLengthMeters;
                            const float halfWidth =
                                0.5f * event.lavaFlowWidthMeters *
                                (1.0f - 0.35f * tAlong);
                            const float acrossW =
                                1.0f - smoothstep(0.55f * halfWidth,
                                                  halfWidth, across);
                            const float alongW =
                                smoothstep(0.0f, 0.08f, tAlong) *
                                (1.0f - smoothstep(0.86f, 1.0f, tAlong));
                            shape += event.lavaFlowThicknessMeters *
                                     acrossW * alongW;
                        }
                    }
                    const float plateau =
                        event.depositThicknessMeters * 0.35f;
                    const float delta =
                        (shape + plateau) * eventScale * w;
                    state.heights_[i] += delta;
                    const float deposited = std::max(0.0f, delta);
                    if (deposited > 1.0e-5f) {
                        layer.thickness[i] += deposited;
                        layer.initialThickness[i] += deposited;
                        state.volcanicDeposit_[i] += deposited;
                        state.depositionHeight_[i] += deposited;
                        depositedVolume +=
                            static_cast<double>(deposited) * cellArea;
                    }
                }
            }
            record.createdLayerId = layer.id;
            record.depositedVolumeMeters3 = depositedVolume;
            record.message =
                "Volcanic cone/crater/caldera/lava-flow approximation";
            break;
        }
        case GeologicalEventType::Glacial: {
            std::vector<float> ice(n, 0.0f);
            std::vector<std::uint8_t> eligible(n, 0u);
            std::vector<float> maskWeight(n, 0.0f);
            bool climateValid = inputs_.climate && inputs_.climate->valid();
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 0.02f)) continue;
                    float temperatureC = config_.fallbackTemperatureC -
                        event.glacierTemperatureLapseCPerKm *
                            std::max(0.0f, state.heights_[i] -
                                               state.waterLevelMeters_) /
                            1000.0f;
                    float snow = 1.0f;
                    if (climateValid) {
                        ClimateSample sample;
                        if (inputs_.climate->sample(x, z, sample) &&
                            sample.valid) {
                            temperatureC = sample.temperatureC;
                            snow = clamp01(0.5f +
                                           0.6f * sample.snowProbability) *
                                   0.8f +
                                   0.4f;
                            snow = std::clamp(
                                snow *
                                    (0.8f +
                                     0.25f *
                                         std::min(sample.snowAccumulationMeters,
                                                  4.0f)),
                                0.25f, 2.5f);
                        }
                    }
                    if (temperatureC > event.glacierTemperatureThresholdC)
                        continue;
                    const float cold = std::clamp(
                        (event.glacierTemperatureThresholdC - temperatureC) /
                                5.0f +
                            0.25f,
                        0.15f, 1.5f);
                    const float thickness = std::clamp(
                        92.0f * cold * snow * event.snowAccumulationScale *
                            w * eventScale,
                        0.0f, 380.0f);
                    ice[i] = thickness;
                    eligible[i] = thickness > 0.5f ? 1u : 0u;
                    maskWeight[i] = w;
                }
            }
            const int flowIters = std::clamp(
                static_cast<int>(std::lround(event.glacierFlowIterations)),
                1, 12);
            const float biasAngle =
                event.glacierFlowDirectionDegrees * kDegToRad;
            const float biasX = 0.18f * std::cos(biasAngle);
            const float biasZ = 0.18f * std::sin(biasAngle);
            const int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
            const int dz[8] = {0, 1, 1, 1, 0, -1, -1, -1};
            for (int iter = 0; iter < flowIters; ++iter) {
                std::vector<float> next = ice;
                for (int row = 0; row < rows; ++row) {
                    for (int col = 0; col < cols; ++col) {
                        const std::size_t i = indexOf(col, row);
                        if (!eligible[i] || !(ice[i] > 2.0f)) continue;
                        const float surfaceI =
                            state.heights_[i] + ice[i];
                        float bestScore = 0.0f;
                        std::size_t bestNeighbor = i;
                        for (int k = 0; k < 8; ++k) {
                            const int nc = col + dx[k];
                            const int nr = row + dz[k];
                            if (nc < 0 || nr < 0 || nc >= cols ||
                                nr >= rows)
                                continue;
                            const std::size_t ni = indexOf(nc, nr);
                            if (!eligible[ni]) continue;
                            const float d = (dx[k] != 0 && dz[k] != 0)
                                                ? 1.4142f
                                                : 1.0f;
                            const float surfaceN =
                                state.heights_[ni] + next[ni];
                            const float drop = (surfaceI - surfaceN) /
                                               (d * step);
                            const float directional =
                                (static_cast<float>(dx[k]) * biasX +
                                 static_cast<float>(dz[k]) * biasZ) /
                                d;
                            const float score = drop + directional * 0.08f;
                            if (score > bestScore) {
                                bestScore = score;
                                bestNeighbor = ni;
                            }
                        }
                        if (bestNeighbor == i) continue;
                        const float velocity =
                            clamp01(bestScore / (bestScore + 0.18f));
                        const float transfer =
                            std::min(ice[i] * 0.30f * velocity,
                                     ice[i] * 0.35f);
                        if (!(transfer > 1.0e-4f)) continue;
                        next[i] -= transfer;
                        next[bestNeighbor] += transfer;
                    }
                }
                ice.swap(next);
            }
            std::vector<float> till(n, 0.0f);
            std::vector<float> moraine(n, 0.0f);
            double erodedVolume = 0.0;
            double depositedVolume = 0.0;
            float extentArea = 0.0f;
            for (int row = 0; row < rows; ++row) {
                for (int col = 0; col < cols; ++col) {
                    const std::size_t i = indexOf(col, row);
                    if (!eligible[i] || !(ice[i] > 0.5f)) continue;
                    const float extent = clamp01(ice[i] / 14.0f);
                    state.glacierThickness_[i] =
                        std::max(state.glacierThickness_[i], ice[i]);
                    state.glacierExtent_[i] =
                        std::max(state.glacierExtent_[i], extent);
                    if (extent > 0.05f)
                        extentArea += extent * cellArea;
                    const int cl = std::max(0, col - 1);
                    const int cr = std::min(cols - 1, col + 1);
                    const int ru = std::max(0, row - 1);
                    const int rd = std::min(rows - 1, row + 1);
                    const float dxm =
                        static_cast<float>(cr - cl) * step;
                    const float dzm =
                        static_cast<float>(rd - ru) * step;
                    const float gx =
                        (state.heights_[indexOf(cr, row)] -
                         state.heights_[indexOf(cl, row)]) /
                        std::max(dxm, 1.0e-4f);
                    const float gz =
                        (state.heights_[indexOf(col, rd)] -
                         state.heights_[indexOf(col, ru)]) /
                        std::max(dzm, 1.0e-4f);
                    const float slope = std::sqrt(gx * gx + gz * gz);
                    const float erosion = std::clamp(
                        (ice[i] / 95.0f) * (0.55f + 0.85f * slope) *
                            3.1f * event.glacierErosionIntensity *
                            eventScale,
                        0.0f, 42.0f);
                    if (erosion > 1.0e-5f) {
                        const float removed = erodeCell(i, erosion);
                        state.heights_[i] -= removed;
                        state.glacialErosion_[i] += removed;
                        state.erosionDepth_[i] += removed;
                        erodedVolume +=
                            static_cast<double>(removed) * cellArea;
                    }
                    // U-shaped valley approximation: erode valley shoulders
                    // slightly less and deepen thick-ice cores.
                    if (ice[i] > 55.0f) {
                        const float core = std::min(
                            2.5f * event.glacierErosionIntensity * eventScale,
                            std::max(0.0f, state.heights_[i] -
                                               state.bounds_.getMin().y -
                                               1.0f));
                        if (core > 1.0e-5f) {
                            const float removed = erodeCell(i, core);
                            state.heights_[i] -= removed;
                            state.glacialErosion_[i] += removed;
                            state.erosionDepth_[i] += removed;
                            erodedVolume +=
                                static_cast<double>(removed) * cellArea;
                        }
                    }
                    // Terminal margin detection + moraine + proglacial lake.
                    int lowestNeighbor = -1;
                    float lowestHeight = state.heights_[i];
                    bool isMargin = false;
                    for (int k = 0; k < 8; ++k) {
                        const int nc = col + dx[k];
                        const int nr = row + dz[k];
                        if (nc < 0 || nr < 0 || nc >= cols ||
                            nr >= rows)
                            continue;
                        const std::size_t ni = indexOf(nc, nr);
                        if (!eligible[ni] || ice[ni] <= 1.0f) {
                            isMargin = true;
                            if (state.heights_[ni] < lowestHeight) {
                                lowestHeight = state.heights_[ni];
                                lowestNeighbor = static_cast<int>(ni);
                            }
                        }
                    }
                    if (isMargin) {
                        const float tillThickness =
                            event.glacierTillThicknessMeters *
                            (0.75f +
                             1.35f * event.glacierMoraineFraction) *
                            eventScale * maskWeight[i];
                        till[i] = std::max(till[i], tillThickness);
                        moraine[i] = std::max(
                            moraine[i],
                            tillThickness * event.glacierMoraineFraction);
                        if (lowestNeighbor >= 0) {
                            const std::size_t ni =
                                static_cast<std::size_t>(lowestNeighbor);
                            const float basin =
                                event.glacierLakeBasinDepthMeters *
                                eventScale * maskWeight[i] *
                                clamp01(ice[i] / 70.0f);
                            if (basin > 1.0e-4f) {
                                const float removed = erodeCell(ni, basin);
                                state.heights_[ni] -= removed;
                                state.glacialErosion_[ni] += removed;
                                state.erosionDepth_[ni] += removed;
                                erodedVolume +=
                                    static_cast<double>(removed) * cellArea;
                            }
                            const float ridge =
                                tillThickness *
                                (0.55f + 0.9f *
                                             event.glacierMoraineFraction);
                            till[ni] = std::max(till[ni], ridge);
                            moraine[ni] = std::max(
                                moraine[ni],
                                ridge * event.glacierMoraineFraction);
                        }
                    }
                }
            }
            bool hasTill = false;
            for (float value : till)
                if (value > 1.0e-5f) {
                    hasTill = true;
                    break;
                }
            if (hasTill) {
                const std::size_t layerIndex =
                    createLayer(GeologicalDepositType::GlacialTill,
                                event.label);
                GeologicalLayer& layer = state.layers_[layerIndex];
                for (std::size_t i = 0; i < n; ++i) {
                    if (!(till[i] > 1.0e-5f)) continue;
                    layer.thickness[i] += till[i];
                    layer.initialThickness[i] += till[i];
                    state.heights_[i] += till[i];
                    state.glacialDeposition_[i] += till[i];
                    state.moraine_[i] += moraine[i];
                    state.depositionHeight_[i] += till[i];
                    depositedVolume +=
                        static_cast<double>(till[i]) * cellArea;
                }
                record.createdLayerId = layer.id;
            }
            record.erodedVolumeMeters3 = erodedVolume;
            record.depositedVolumeMeters3 = depositedVolume;
            record.glacierExtentAreaMeters2 = extentArea;
            record.message =
                "Glacier extent/flow/erosion/till/moraine approximation";
            break;
        }
        case GeologicalEventType::SeaLevelChange: {
            const float oldSea = state.seaLevelMeters_;
            const float fraction =
                clamp01(event.intensity * static_cast<float>(progress));
            const float newSea =
                oldSea + (event.targetSeaLevelMeters - oldSea) * fraction;
            state.seaLevelMeters_ = newSea;
            state.seaLevelHistory_.push_back(GeologicalSeaLevelRecord{
                event.startTimeYears + event.durationYears * progress,
                config.ageMaAtElapsed(event.startTimeYears +
                                      event.durationYears * progress),
                newSea, event.id});
            record.finalSeaLevelMeters = newSea;
            std::vector<float> coastalDeposit(n, 0.0f);
            double erodedVolume = 0.0;
            double depositedVolume = 0.0;
            const float band = std::max(event.shorelineBandMeters, 10.0f);
            const float deltaSea = std::abs(newSea - oldSea);
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    const float w = event.influence.weightAt(x, z,
                                                             state.bounds_);
                    if (!(w > 1.0e-5f)) continue;
                    const float h = state.heights_[i];
                    const float newShore =
                        1.0f - smoothstep(0.0f, band, std::abs(h - newSea));
                    const float oldShore =
                        1.0f - smoothstep(0.0f, band, std::abs(h - oldSea));
                    const float coast = std::max(newShore, oldShore);
                    if (!(coast > 1.0e-4f)) continue;
                    const float response =
                        0.35f + 0.65f * clamp01(deltaSea / 80.0f);
                    if (h > newSea && h <= newSea + band) {
                        const float erosion =
                            std::clamp(8.0f * event.coastalErosionStrength *
                                           eventScale * w * coast * response,
                                       0.0f, 30.0f);
                        if (erosion > 1.0e-5f) {
                            const float removed = erodeCell(i, erosion);
                            state.heights_[i] -= removed;
                            state.coastalErosion_[i] += removed;
                            state.erosionDepth_[i] += removed;
                            erodedVolume +=
                                static_cast<double>(removed) * cellArea;
                        }
                    } else if (h >= newSea - band &&
                               h < newSea + 0.35f * band) {
                        const float deposition =
                            std::clamp(event.coastalDepositThicknessMeters *
                                           event.coastalDepositionStrength *
                                           eventScale * w * coast * response,
                                       0.0f, 24.0f);
                        if (deposition > 1.0e-5f) {
                            coastalDeposit[i] += deposition;
                            state.heights_[i] += deposition;
                            state.coastalDeposition_[i] += deposition;
                            state.depositionHeight_[i] += deposition;
                            depositedVolume +=
                                static_cast<double>(deposition) * cellArea;
                        }
                    }
                }
            }
            bool hasDeposit = false;
            for (float value : coastalDeposit)
                if (value > 1.0e-5f) {
                    hasDeposit = true;
                    break;
                }
            if (hasDeposit) {
                const std::size_t layerIndex =
                    createLayer(GeologicalDepositType::CoastalSediment,
                                event.label);
                GeologicalLayer& layer = state.layers_[layerIndex];
                for (std::size_t i = 0; i < n; ++i) {
                    if (!(coastalDeposit[i] > 1.0e-5f)) continue;
                    layer.thickness[i] += coastalDeposit[i];
                    layer.initialThickness[i] += coastalDeposit[i];
                }
                record.createdLayerId = layer.id;
            }
            record.erodedVolumeMeters3 = erodedVolume;
            record.depositedVolumeMeters3 = depositedVolume;
            record.message =
                "Sea level updated; shoreline erosion/deposition response";
            break;
        }
        case GeologicalEventType::HydraulicErosion:
        case GeologicalEventType::ThermalErosion:
        case GeologicalEventType::Weathering:
        case GeologicalEventType::RiverIncision: {
            auto adapter = std::make_shared<StateHeightFunction>(state);
            EnvironmentFieldConfig envConfig = inputs_.environmentConfig;
            envConfig.sanitize();
            envConfig.formation.enabled = false;
            if (envConfig.cacheCapacity == 0u)
                envConfig.cacheCapacity = 1024u;
            EnvironmentalField environment(adapter, state.bounds_, envConfig,
                                           state.seaLevelMeters_, nullptr,
                                           &state);
            if (!environment.valid()) {
                lastError_ = "geological erosion environment unavailable";
                return false;
            }
            HydrologyConfig hydroConfig = inputs_.hydrologyConfig;
            hydroConfig.enabled = true;
            hydroConfig.resolutionMeters = state.cellStepMeters_;
            hydroConfig.sanitize();
            HydrologyRunoffInput runoff;
            const HydrologyRunoffInput* runoffPtr = nullptr;
            if (inputs_.climate && inputs_.climate->valid()) {
                if (inputs_.climate->buildHydrologyRunoffInput(
                        cols, rows, state.cellStepMeters_,
                        glm::vec2(mn.x, mn.z),
                        inputs_.climate->queryFromConfig(), runoff)) {
                    runoffPtr = &runoff;
                }
            }
            auto hydrology = std::make_shared<HydrologyField>(
                adapter, &environment, state.bounds_, state.seaLevelMeters_,
                hydroConfig, runoffPtr);
            if (!hydrology || !hydrology->valid()) {
                if (inputs_.hydrology && inputs_.hydrology->valid()) {
                    // Fall back to existing external hydrology if available.
                } else {
                    lastError_ = "geological erosion hydrology unavailable";
                    return false;
                }
            }
            if (hydrology && hydrology->valid())
                environment.attachHydrologyField(hydrology);
            // Climate/vegetation heuristic factors for erosion rates.
            const bool climateValid =
                inputs_.climate && inputs_.climate->valid();
            for (int row = 0; row < rows; ++row) {
                const float z = cellZ(row);
                for (int col = 0; col < cols; ++col) {
                    const float x = cellX(col);
                    const std::size_t i = indexOf(col, row);
                    float temperatureC =
                        config_.fallbackTemperatureC -
                        event.glacierTemperatureLapseCPerKm *
                            std::max(0.0f, state.heights_[i] -
                                               state.waterLevelMeters_) /
                            1000.0f;
                    float precipitation = 900.0f;
                    if (climateValid) {
                        ClimateSample sample;
                        if (inputs_.climate->sample(x, z, sample) &&
                            sample.valid) {
                            temperatureC = sample.temperatureC;
                            precipitation = sample.precipitationMmPerYear;
                        }
                    }
                    const float precipFactor =
                        clamp01(precipitation / 1200.0f);
                    const float tempFactor = std::clamp(
                        0.5f + temperatureC / 32.0f, 0.10f, 1.0f);
                    const float vegetationFactor = clamp01(
                        (0.62f * precipFactor + 0.38f * tempFactor) * 1.15f);
                    state.precipitationFactor_[i] = precipFactor;
                    state.temperatureFactor_[i] = tempFactor;
                    state.vegetationFactor_[i] = vegetationFactor;
                }
            }
            ErosionConfig erosionConfig = inputs_.erosionConfig;
            erosionConfig.enabled = true;
            erosionConfig.resolutionMeters = state.cellStepMeters_;
            erosionConfig.iterations = std::clamp(
                static_cast<int>(std::lround(
                    event.erosionIterations *
                    std::clamp(event.intensity, 0.1f, 4.0f))),
                1, 32);
            erosionConfig.hydraulicErosion =
                event.type == GeologicalEventType::HydraulicErosion ||
                event.type == GeologicalEventType::RiverIncision;
            erosionConfig.thermalErosion =
                event.type == GeologicalEventType::ThermalErosion;
            erosionConfig.geologicalWeathering =
                event.type == GeologicalEventType::Weathering ||
                ((event.type == GeologicalEventType::HydraulicErosion ||
                  event.type == GeologicalEventType::ThermalErosion) &&
                 event.weatheringStrength > 0.0f);
            erosionConfig.multiScale = true;
            erosionConfig.erosionIntensity = event.erosionIntensity;
            erosionConfig.simulationScale = 1.0f;
            erosionConfig.hydraulicStrength = event.hydraulicStrength *
                (event.type == GeologicalEventType::RiverIncision ? 1.25f
                                                                  : 1.0f);
            erosionConfig.thermalStrength = event.thermalStrength;
            erosionConfig.weatheringStrength = event.weatheringStrength;
            erosionConfig.sedimentTransportCapacity =
                event.sedimentTransportCapacity;
            erosionConfig.depositionStrength = event.depositionStrength;
            erosionConfig.maxErosionDepthMeters =
                event.maxErosionDepthMeters;
            erosionConfig.maxDepositionHeightMeters =
                event.maxDepositionHeightMeters;
            erosionConfig.slopeStabilityThreshold =
                event.slopeStabilityThreshold;
            erosionConfig.geologicalResistance =
                std::clamp(inputs_.erosionConfig.geologicalResistance,
                           0.0f, 1.0f);
            if (erosionConfig.geologicalResistance <= 0.0f)
                erosionConfig.geologicalResistance = 0.65f;
            erosionConfig.sanitize();
            state.eventResistanceScale_ = event.rockResistanceScale;
            state.eventErosionRateScale_ = event.erosionRateScale;
            state.refreshDerived();
            const HydrologyField* hydroPtr =
                hydrology && hydrology->valid() ? hydrology.get()
                                                : inputs_.hydrology;
            if (!hydroPtr || !hydroPtr->valid()) {
                state.eventResistanceScale_ = 1.0f;
                state.eventErosionRateScale_ = 1.0f;
                lastError_ = "geological erosion requires valid hydrology";
                return false;
            }
            ErosionField erosion(adapter, &environment, hydroPtr,
                                 state.bounds_, state.seaLevelMeters_,
                                 erosionConfig, &state);
            state.eventResistanceScale_ = 1.0f;
            state.eventErosionRateScale_ = 1.0f;
            if (!erosion.valid()) {
                lastError_ = "existing ErosionField solver failed";
                return false;
            }
            const float partialScale = static_cast<float>(progress);
            std::size_t layerIndex = std::numeric_limits<std::size_t>::max();
            double erodedVolume = 0.0;
            double depositedVolume = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                ErosionSample es;
                if (!erosion.sampleCell(i, es) || !es.valid) continue;
                const float delta =
                    (es.finalHeightMeters - state.heights_[i]) * partialScale;
                if (!std::isfinite(delta)) continue;
                if (delta < -1.0e-5f) {
                    const float removed = erodeCell(i, -delta);
                    state.heights_[i] -= removed;
                    state.erosionDepth_[i] += removed;
                    state.hydraulicErosion_[i] +=
                        std::max(0.0f, es.hydraulicErosionMeters) * partialScale;
                    state.thermalErosion_[i] +=
                        std::max(0.0f, es.thermalErosionMeters) * partialScale;
                    state.weathering_[i] +=
                        std::max(0.0f, es.weatheringMeters) * partialScale;
                    state.riverIncision_[i] +=
                        std::max(0.0f, es.riverIncisionMeters) * partialScale;
                    erodedVolume += static_cast<double>(removed) * cellArea;
                } else if (delta > 1.0e-5f) {
                    if (layerIndex == std::numeric_limits<std::size_t>::max()) {
                        layerIndex = createLayer(
                            GeologicalDepositType::Alluvial,
                            event.label + " Deposits");
                    }
                    GeologicalLayer& layer = state.layers_[layerIndex];
                    layer.thickness[i] += delta;
                    layer.initialThickness[i] += delta;
                    state.heights_[i] += delta;
                    state.depositionHeight_[i] += delta;
                    depositedVolume += static_cast<double>(delta) * cellArea;
                }
            }
            if (layerIndex != std::numeric_limits<std::size_t>::max())
                record.createdLayerId = state.layers_[layerIndex].id;
            record.erodedVolumeMeters3 = erodedVolume;
            record.depositedVolumeMeters3 = depositedVolume;
            record.message =
                "Existing ErosionField solver (hydraulic/thermal/weathering)";
            break;
        }
        default:
            lastError_ = "unsupported geological event type";
            return false;
    }

    state.refreshDerived();
    // Generic deltas/volumes and structure metrics for the event record.
    float minDelta = 0.0f;
    float maxDelta = 0.0f;
    std::size_t impacted = 0u;
    double positiveVolume = 0.0;
    double negativeVolume = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const float delta = state.heights_[i] - before[i];
        if (std::abs(delta) > 1.0e-4f) {
            ++impacted;
            minDelta = std::min(minDelta, delta);
            maxDelta = std::max(maxDelta, delta);
        }
        if (delta > 0.0f)
            positiveVolume += static_cast<double>(delta) * cellArea;
        else
            negativeVolume += static_cast<double>(-delta) * cellArea;
    }
    record.impactedCells = impacted;
    record.minHeightDeltaMeters = minDelta;
    record.maxHeightDeltaMeters = maxDelta;
    if (record.type == GeologicalEventType::TectonicUplift ||
        record.type == GeologicalEventType::MountainBuilding ||
        record.type == GeologicalEventType::Folding) {
        record.upliftVolumeMeters3 = positiveVolume;
    }
    if (record.type == GeologicalEventType::TectonicSubsidence)
        record.subsidenceVolumeMeters3 = negativeVolume;
    if (record.type == GeologicalEventType::Compaction)
        record.subsidenceVolumeMeters3 = negativeVolume;
    if (record.erodedVolumeMeters3 == 0.0 &&
        (record.type == GeologicalEventType::HydraulicErosion ||
         record.type == GeologicalEventType::ThermalErosion ||
         record.type == GeologicalEventType::Weathering ||
         record.type == GeologicalEventType::RiverIncision ||
         record.type == GeologicalEventType::Glacial ||
         record.type == GeologicalEventType::SeaLevelChange)) {
        record.erodedVolumeMeters3 = negativeVolume;
    }
    if (record.depositedVolumeMeters3 == 0.0 &&
        (record.type == GeologicalEventType::Sedimentation ||
         record.type == GeologicalEventType::Volcanic ||
         record.type == GeologicalEventType::Glacial ||
         record.type == GeologicalEventType::SeaLevelChange ||
         record.type == GeologicalEventType::HydraulicErosion ||
         record.type == GeologicalEventType::ThermalErosion ||
         record.type == GeologicalEventType::Weathering ||
         record.type == GeologicalEventType::RiverIncision)) {
        record.depositedVolumeMeters3 = positiveVolume;
    }
    record.finalSeaLevelMeters = state.seaLevelMeters_;
    state.eventRecords_.push_back(std::move(record));
    state.eventResistanceScale_ = 1.0f;
    state.eventErosionRateScale_ = 1.0f;
    return true;
}
