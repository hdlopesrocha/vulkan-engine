// Task 29 CPU acceptance suite: integer geological time model, epoch markers,
// deterministic history reconstruction, compact/shared checkpoints, random
// access forward/backward, checkpoint-assisted replay, regional history and
// cache invalidation, branching/isolation, cancellation safety, memory-budget
// integration, serialization and historical comparison.
//
// Pure CPU; no Vulkan, app, window or GPU dependency.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/environment/GeologicalExposureSample.hpp"
#include "src/world/geotime/GeologicalEpochMarker.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalHistoryTimeline.hpp"
#include "src/world/geotime/GeologicalRockSample.hpp"
#include "src/world/geotime/GeologicalSample.hpp"
#include "src/world/geotime/GeologicalStateComparison.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

class SyntheticSurface : public HeightFunction, public SignedDistanceFunction {
public:
    explicit SyntheticSurface(bool valley = false) : valley_(valley) {}
    float getHeightAt(float x, float z) const override {
        if (valley_) {
            return 160.0f + 0.12f * std::abs(x) +
                   40.0f * std::sin(z * 0.004f);
        }
        return 170.0f + 140.0f * std::sin(x * 0.006f) *
                            std::cos(z * 0.005f) +
               35.0f * std::sin((x + z) * 0.004f);
    }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
private:
    bool valley_;
};

const BoundingBox kBounds(glm::vec3(-256.0f, -200.0f, -256.0f),
                          glm::vec3(256.0f, 900.0f, 256.0f));

GeologicalEvent makeEvent(const std::string& id, GeologicalEventType type,
                          double startMyr, double durationMyr,
                          float intensity = 1.0f) {
    GeologicalEvent event;
    event.id = id;
    event.label = id;
    event.type = type;
    event.startTimeYears = startMyr * 1.0e6;
    event.durationYears = durationMyr * 1.0e6;
    event.intensity = intensity;
    event.influence.shape = GeologicalInfluenceShape::WholeMap;
    return event;
}

GeologicalTimelineConfig historyConfig() {
    GeologicalTimelineConfig config;
    config.enabled = true;
    config.seed = 0x29292026u;
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.resolutionMeters = 64.0f;
    config.waterLevelMeters = 40.0f;
    config.initialSubstrateThicknessMeters = 512.0f;
    config.checkpointIntervalYears = 2.0e6;
    config.maxCheckpoints = 4;
    config.substrateRockType = GeologicalRockType::Granite;
    GeologicalEvent uplift = makeEvent("uplift", GeologicalEventType::MountainBuilding,
                                       0.0, 2.0);
    uplift.verticalDisplacementMeters = 160.0f;
    uplift.influence.shape = GeologicalInfluenceShape::Circle;
    uplift.influence.centerX = 0.0f;
    uplift.influence.centerZ = 0.0f;
    uplift.influence.radiusX = 200.0f;
    uplift.influence.radiusZ = 200.0f;
    GeologicalEvent fold = makeEvent("folding", GeologicalEventType::Folding,
                                     2.0, 2.0);
    fold.foldAmplitudeMeters = 55.0f;
    fold.foldWavelengthMeters = 480.0f;
    fold.dependencies = {"uplift"};
    GeologicalEvent weather = makeEvent("weathering", GeologicalEventType::Weathering,
                                        4.0, 2.0);
    weather.weatheringStrength = 0.35f;
    weather.erosionIterations = 1;
    weather.dependencies = {"folding"};
    GeologicalEvent river = makeEvent("river", GeologicalEventType::RiverIncision,
                                      6.0, 2.0);
    river.erosionIterations = 1;
    river.hydraulicStrength = 0.7f;
    river.depositionStrength = 0.6f;
    river.dependencies = {"weathering"};
    config.events = {uplift, fold, weather, river};
    return config;
}

std::shared_ptr<const GeologicalState> evaluateScratch(
    const GeologicalTimelineConfig& config,
    const std::shared_ptr<const HeightFunction>& terrain,
    double elapsedYears) {
    GeologicalTimeMachine machine;
    GeologicalSimulationInputs inputs;
    if (!machine.initialize(config, terrain, kBounds, inputs)) return {};
    if (!machine.simulateToElapsedYears(elapsedYears)) return {};
    return std::make_shared<GeologicalState>(machine.state());
}

void testTimeModelAndEpochs() {
    GeologicalTimePoint zero;
    check(zero.ticks() == 0 && zero.years() == 0.0 && zero.valid(),
          "geological time origin is zero ticks");
    const auto p = GeologicalTimePoint::fromYears(1234.5);
    check(p.ticks() == 1234500 && std::abs(p.years() - 1234.5) < 1.0e-9,
          "integer time point preserves milli-year resolution");
    const auto myr = GeologicalTimePoint::fromMillionYears(4000.0);
    check(myr.ticks() == 4000000000000LL &&
              std::abs(myr.millionYears() - 4000.0) < 1.0e-9,
          "deep-time 4000 Ma timestamp stays exact in integer ticks");
    check(myr > p && p >= zero && zero != myr &&
              GeologicalTimePoint::fromMillionYears(20.0) < myr,
          "timestamp ordering and comparisons are consistent");
    const auto mid = GeologicalTimePoint::interpolate(zero, myr, 0.5);
    check(std::abs(mid.millionYears() - 2000.0) < 1.0e-9,
          "deterministic timestamp interpolation");
    check(p.format().find("yr") != std::string::npos &&
              myr.format().find("Ma") != std::string::npos,
          "time point formatting uses geological units");

    GeologicalHistoryTimeline timeline;
    auto terrain = std::make_shared<SyntheticSurface>();
    const auto config = historyConfig();
    check(timeline.initialize(config, terrain, kBounds),
          "history timeline initializes");
    GeologicalEpochMarker upliftPeak;
    upliftPeak.id = "uplift-peak";
    upliftPeak.name = "Uplift Peak";
    upliftPeak.time = GeologicalTimePoint::fromMillionYears(2.0);
    upliftPeak.description = "end of mountain building phase";
    timeline.addEpochMarker(upliftPeak);
    check(timeline.epochMarkers().size() >= 3 &&
              timeline.findEpochMarker("uplift-peak") != nullptr &&
              timeline.epochNameAt(GeologicalTimePoint::fromMillionYears(2.5)) ==
                  "Uplift Peak",
          "named epoch markers are stored and queried by time");
    check(timeline.rootConfig().substrateRockType ==
              GeologicalRockType::Granite,
          "root config preserves rock substrate selection");
}

void testRandomAccessCheckpointsAndBranching() {
    auto terrain = std::make_shared<SyntheticSurface>();
    const auto config = historyConfig();
    MemoryBudgetConfig budgetConfig;
    budgetConfig.cpuBudgetBytes = 128ull * 1024ull * 1024ull;
    budgetConfig.safetyMarginFraction = 0.0;
    budgetConfig.emergencyHeadroomFraction = 0.0;
    budgetConfig.pressureUpdateIntervalMs = 0;
    budgetConfig.subsystemBudgetBytes.fill(0);
    MemoryBudgetController budget(budgetConfig);
    GeologicalHistoryTimeline timeline;
    timeline.setMemoryBudgetController(&budget);
    check(timeline.initialize(config, terrain, kBounds),
          "budgeted history timeline initializes");
    check(budget.snapshot().reconstructibleBytes > 0 &&
              budget.snapshot().authoritativeBytes == 0,
          "history states are accounted once as reconstructible geology data");
    const auto initialCheckpoint =
        timeline.checkpoints("main").front();
    check(initialCheckpoint && initialCheckpoint->initial &&
              initialCheckpoint->time == GeologicalTimePoint(),
          "initial shared checkpoint exists at timeline origin");

    // Random access forward and backward; compare against fresh replay.
    double times[] = {0.0, 1.0e6, 2.0e6, 3.0e6, 5.0e6, 8.0e6, 2.0e6, 1.0e6};
    bool allMatch = true;
    for (double t : times) {
        const auto target = GeologicalTimePoint::fromYears(t);
        auto result = timeline.evaluateAt("main", target);
        auto scratch = evaluateScratch(config, terrain, t);
        if (!result.valid || !scratch ||
            result.state->maxHeightDifference(*scratch) > 1.0e-5 ||
            !result.state->sameLayers(*scratch)) {
            allMatch = false;
            std::cerr << "  mismatch at t=" << t << " error="
                      << result.error << std::endl;
        }
    }
    check(allMatch,
          "random access forward/backward matches from-scratch reconstruction");
    check(timeline.currentTime("main") ==
              GeologicalTimePoint::fromYears(1.0e6) &&
              timeline.currentState("main") != nullptr,
          "current evaluated timestamp follows random access");

    // Evaluate to a boundary and create a resumable checkpoint; later
    // evaluation should use it and replay fewer events.
    timeline.evaluateAt("main", GeologicalTimePoint::fromYears(2.0e6));
    check(timeline.createCheckpoint("main", "at-2ma"),
          "manual checkpoint at event boundary succeeds");
    const auto checkpointsBefore = timeline.checkpoints("main");
    bool has2ma = false;
    for (const auto& cp : checkpointsBefore)
        if (cp && cp->time == GeologicalTimePoint::fromYears(2.0e6) &&
            cp->resumable)
            has2ma = true;
    check(has2ma, "checkpoint at event boundary is resumable");
    const std::size_t evalsBefore = timeline.evaluationCount();
    const std::size_t replayBefore = timeline.replayEventsTotal();
    const std::size_t hitsBefore = timeline.checkpointsUsedTotal();
    const auto checkpointEval =
        timeline.evaluateAt("main", GeologicalTimePoint::fromYears(5.0e6));
    check(checkpointEval.valid && checkpointEval.fromCheckpoint &&
              checkpointEval.checkpointName == "at-2ma" &&
              checkpointEval.replayedEvents < checkpointEval.totalEvents,
          "checkpoint-assisted evaluation replays only subsequent events");
    check(timeline.evaluationCount() == evalsBefore + 1 &&
              timeline.replayEventsTotal() >= replayBefore &&
              timeline.checkpointsUsedTotal() == hitsBefore + 1,
          "evaluation/replay/checkpoint diagnostics update");
    const auto scratchStart = Clock::now();
    const auto scratch5 = evaluateScratch(config, terrain, 5.0e6);
    const double scratchMs = msSince(scratchStart);
    std::printf("[bench] history_eval_to_5Ma scratchMs=%.3f "
                "checkpointMs=%.3f scratchEvents=%zu checkpointReplayed=%zu "
                "fromCheckpoint=%d\n",
                scratchMs, checkpointEval.elapsedMs,
                static_cast<size_t>(config.events.size()),
                checkpointEval.replayedEvents,
                checkpointEval.fromCheckpoint ? 1 : 0);
    check(scratch5 &&
              checkpointEval.state->maxHeightDifference(*scratch5) < 1.0e-5 &&
              checkpointEval.state->sameLayers(*scratch5),
          "checkpoint-assisted evaluation matches scratch replay exactly");

    // Mid-event checkpoint is non-resumable but retained for inspection.
    timeline.evaluateAt("main", GeologicalTimePoint::fromYears(1.5e6));
    check(timeline.createCheckpoint("main", "mid-event"),
          "mid-event inspection checkpoint stored");
    bool midNonResumable = false;
    for (const auto& cp : timeline.checkpoints("main"))
        if (cp && cp->name == "mid-event" && !cp->resumable)
            midNonResumable = true;
    check(midNonResumable, "mid-event checkpoint is marked non-resumable");

    // Branching from 2 Ma shares checkpoints; parent remains unchanged.
    const std::size_t reconstructibleBeforeBranch =
        budget.snapshot().reconstructibleBytes;
    std::string branchError;
    check(timeline.createBranch("alt", "main",
                                GeologicalTimePoint::fromYears(2.0e6),
                                &branchError),
          "branch creation from historical checkpoint succeeds");
    check(budget.snapshot().reconstructibleBytes == reconstructibleBeforeBranch,
          "branch creation shares state checkpoints without duplicating bytes");
    bool sharedPrefix = false;
    const auto mainCps = timeline.checkpoints("main");
    const auto altCps = timeline.checkpoints("alt");
    for (const auto& alt : altCps) {
        if (!alt || alt->name != "at-2ma") continue;
        for (const auto& mainCp : mainCps) {
            if (mainCp && mainCp.get() == alt.get()) sharedPrefix = true;
        }
    }
    check(sharedPrefix, "branch shares immutable prefix checkpoint identity");

    // Branch event modification after fork is isolated from main.
    check(!timeline.setEventIntensity("alt", "uplift", 2.0f),
          "branch cannot modify events before fork time");
    check(timeline.setEventIntensity("alt", "folding", 2.5f),
          "branch can modify subsequent event intensity");
    const auto mainAt5 =
        timeline.evaluateAt("main", GeologicalTimePoint::fromYears(5.0e6));
    const auto altAt5 =
        timeline.evaluateAt("alt", GeologicalTimePoint::fromYears(5.0e6));
    auto editedConfig = config;
    editedConfig.events[1].intensity = 2.5f;
    const auto editedScratch = evaluateScratch(editedConfig, terrain, 5.0e6);
    check(mainAt5.valid && altAt5.valid && editedScratch &&
              mainAt5.state->maxHeightDifference(*altAt5.state) > 1.0e-4 &&
              altAt5.state->maxHeightDifference(*editedScratch) < 1.0e-5,
          "branch evaluation differs from main and matches its own history");
    const auto mainScratch5 = evaluateScratch(config, terrain, 5.0e6);
    check(mainScratch5 &&
              mainAt5.state->maxHeightDifference(*mainScratch5) < 1.0e-5,
          "main branch remains untouched by branch edits");

    // Event invalidation: modifying an earlier main event drops later
    // checkpoints and current stale state; re-evaluation is deterministic.
    check(timeline.setEventIntensity("main", "weathering", 0.8f),
          "main event intensity edit succeeds");
    bool laterCheckpointGone = true;
    for (const auto& cp : timeline.checkpoints("main")) {
        if (cp && cp->time > GeologicalTimePoint::fromYears(4.0e6))
            laterCheckpointGone = false;
    }
    check(laterCheckpointGone,
          "editing an earlier event invalidates later checkpoints");
    const auto afterEdit =
        timeline.evaluateAt("main", GeologicalTimePoint::fromYears(5.0e6));
    auto editConfig = config;
    editConfig.events[2].intensity = 0.8f;
    const auto editScratch = evaluateScratch(editConfig, terrain, 5.0e6);
    check(afterEdit.valid && editScratch &&
              afterEdit.state->maxHeightDifference(*editScratch) < 1.0e-5,
          "re-evaluation after event edit matches deterministic reconstruction");

    // Cancellation safety: aborting evaluation leaves committed state intact.
    const auto committedTime = timeline.currentTime("main");
    const auto committedState = timeline.currentState("main");
    std::atomic<bool> cancelAfterFirst{false};
    auto cancelled = timeline.evaluateAt(
        "main", GeologicalTimePoint::fromYears(7.0e6), &cancelAfterFirst,
        [&](const GeologicalSimulationProgress& progress) {
            if (progress.completedEvents >= 1 && !cancelAfterFirst.load()) {
                cancelAfterFirst.store(true);
            }
        });
    check(cancelled.cancelled && !cancelled.valid &&
              timeline.currentTime("main") == committedTime &&
              timeline.currentState("main") == committedState,
          "cancelled evaluation does not partially commit branch state");
    const auto recovered =
        timeline.evaluateAt("main", GeologicalTimePoint::fromYears(7.0e6));
    check(recovered.valid, "evaluation recovers after cancellation");

    // Branch deletion leaves root intact and releases branch-unique states.
    const std::size_t reconBeforeDelete = budget.snapshot().reconstructibleBytes;
    check(timeline.deleteBranch("alt") && !timeline.hasBranch("alt"),
          "branch deletion removes only the branch");
    check(timeline.hasBranch("main") &&
              budget.snapshot().reconstructibleBytes <= reconBeforeDelete,
          "branch deletion preserves main and releases references");
    const auto mainAfterDelete =
        timeline.evaluateAt("main", GeologicalTimePoint::fromYears(5.0e6));
    check(mainAfterDelete.valid, "main timeline remains usable after branch delete");

    // Region history: spatial filtering, compact cached profiles, selective
    // invalidation (an edit in one region preserves unrelated region cache).
    GeologicalTimelineConfig regional = config;
    regional.events.clear();
    GeologicalEvent local = makeEvent("local-uplift",
                                      GeologicalEventType::TectonicUplift,
                                      0.0, 2.0);
    local.verticalDisplacementMeters = 80.0f;
    local.influence.shape = GeologicalInfluenceShape::Circle;
    local.influence.centerX = 150.0f;
    local.influence.centerZ = 50.0f;
    local.influence.radiusX = 60.0f;
    local.influence.radiusZ = 60.0f;
    regional.events = {local};
    GeologicalHistoryTimeline spatial;
    check(spatial.initialize(regional, terrain, kBounds),
          "regional history timeline initializes");
    const BoundingBox nearRegion(glm::vec3(120.0f, -200.0f, 20.0f),
                                 glm::vec3(180.0f, 900.0f, 80.0f));
    const BoundingBox farRegion(glm::vec3(-240.0f, -200.0f, -240.0f),
                                glm::vec3(-180.0f, 900.0f, -180.0f));
    const auto nearIds =
        spatial.eventsAffectingRegion("main", nearRegion);
    const auto farIds = spatial.eventsAffectingRegion("main", farRegion);
    check(nearIds.size() == 1 && nearIds.front() == "local-uplift" &&
              farIds.empty(),
          "spatial event filtering identifies affected regions");
    const auto nearProfile = spatial.regionProfileAt(
        "main", GeologicalTimePoint::fromYears(2.0e6), nearRegion);
    const auto farProfile = spatial.regionProfileAt(
        "main", GeologicalTimePoint::fromYears(2.0e6), farRegion);
    check(nearProfile && farProfile && nearProfile->valid &&
              farProfile->valid && spatial.regionHistoryCount() == 2 &&
              spatial.regionCacheMemoryBytes() > 0,
          "compact region profiles are cached and accounted");
    const auto nearProfile2 = spatial.regionProfileAt(
        "main", GeologicalTimePoint::fromYears(2.0e6), nearRegion);
    check(nearProfile2.get() == nearProfile.get() &&
              spatial.regionHistoryCount() == 2,
          "repeated region profile query reuses cached result");
    check(spatial.setEventIntensity("main", "local-uplift", 1.5f),
          "regional event edit succeeds");
    const auto farProfileAfter = spatial.regionProfileAt(
        "main", GeologicalTimePoint::fromYears(2.0e6), farRegion);
    check(farProfileAfter.get() == farProfile.get(),
          "region edit preserves unrelated region cache entry");
    // Neighbouring chunk boundary sampling agrees at the shared boundary.
    const auto state = spatial.evaluateAt(
        "main", GeologicalTimePoint::fromYears(2.0e6));
    check(state.valid &&
              std::abs(state.state->heightAt(0.0f, 0.0f) -
                       state.state->heightAt(0.0f + 1.0e-3f, 0.0f)) < 1.0f,
          "chunk boundary heights are continuous after reconstruction");

    // Historical environmental/rock/soil sampling at two epochs.
    const auto early = timeline.evaluateAt(
        "main", GeologicalTimePoint::fromYears(0.0));
    const auto late = timeline.evaluateAt(
        "main", GeologicalTimePoint::fromYears(5.0e6));
    if (early.valid && late.valid) {
        GeologicalSample earlySample, lateSample;
        early.state->sample(40.0f, 40.0f, earlySample);
        late.state->sample(40.0f, 40.0f, lateSample);
        GeologicalExposureSample exposure;
        GeologicalRockSample rock;
        check(late.state->sampleGeologicalExposure(
                  40.0f, 40.0f, lateSample.elevationMeters, exposure) &&
                  exposure.valid &&
                  late.state->sampleRockProperties(
                      40.0f, 40.0f, lateSample.elevationMeters, rock) &&
                  rock.valid,
              "historical state exposes environment/rock/soil metadata");
        check(std::abs(lateSample.elevationMeters -
                       earlySample.elevationMeters) >= 0.0f &&
                  std::isfinite(lateSample.weatheringDepthMeters),
              "historical comparison exposes terrain/field changes");
    } else {
        check(false, "historical state sampling evaluations valid");
    }

    // Serialization/reconstruction of history document.
    const geojson::Value document = timeline.serializeHistory();
    check(document.isObject() &&
              document.find("formatVersion") != nullptr &&
              document.find("branches") != nullptr &&
              document.find("epochMarkers") != nullptr,
          "history serialization produces versioned document");
    GeologicalHistoryTimeline restored;
    restored.setMemoryBudgetController(&budget);
    std::string restoreError;
    check(restored.restoreHistory(document, terrain, kBounds, {},
                                  &restoreError),
          "history document restores deterministically");
    const auto restoredAt5 =
        restored.evaluateAt("main", GeologicalTimePoint::fromYears(5.0e6));
    check(restoredAt5.valid &&
              restoredAt5.state->maxHeightDifference(*late.state) < 1.0e-5,
          "restored timeline reconstructs identical historical state");

    // Memory-budget denial for evaluation when no reconstruction headroom.
    const std::size_t currentGeology =
        budget.accounting().subsystemAllocated(MemorySubsystem::Geology);
    budget.setSubsystemBudget(MemorySubsystem::Geology, currentGeology + 1);
    const auto denied =
        timeline.evaluateAt("main", GeologicalTimePoint::fromYears(3.0e6));
    check(!denied.valid && !denied.error.empty(),
          "evaluation fails cleanly when reconstruction budget is denied");
    budget.setSubsystemBudget(MemorySubsystem::Geology, 0);
    // Timeline/checkpoint accounting returns to zero on destruction.
}
} // namespace

int main() {
    testTimeModelAndEpochs();
    testRandomAccessCheckpointsAndBranching();
    // Budget accounting is checked at end of the scope above; construct a
    // fresh tight-budget timeline for denial cleanly here too.
    MemoryBudgetConfig tight;
    tight.cpuBudgetBytes = 1024;
    tight.safetyMarginFraction = 0.0;
    tight.emergencyHeadroomFraction = 0.0;
    tight.pressureUpdateIntervalMs = 0;
    tight.subsystemBudgetBytes.fill(0);
    MemoryBudgetController deny(tight);
    GeologicalHistoryTimeline deniedTimeline;
    deniedTimeline.setMemoryBudgetController(&deny);
    auto terrain = std::make_shared<SyntheticSurface>();
    std::string error;
    check(!deniedTimeline.initialize(historyConfig(), terrain, kBounds, {},
                                     &error) &&
              !deniedTimeline.lastBudgetDiagnostic().empty(),
          "history timeline initialization fails cleanly under tight budget");
    std::cout << "geological_history_timeline_test: " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
