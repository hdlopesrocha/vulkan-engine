#include "src/world/geotime/GeologicalHistoryDiagnostics.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>

#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/world/environment/GeologicalExposureSample.hpp"
#include "src/world/geotime/GeologicalEpochMarker.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalHistoryTimeline.hpp"
#include "src/world/geotime/GeologicalRegionProfile.hpp"
#include "src/world/geotime/GeologicalRockProperties.hpp"
#include "src/world/geotime/GeologicalRockSample.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"
#include "src/world/geotime/GeologicalSample.hpp"
#include "src/world/geotime/GeologicalStateComparison.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

std::string fixed(double value, int precision = 2) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(precision) << value;
    return out.str();
}

std::size_t mb(std::size_t bytes) { return bytes / (1024ull * 1024ull); }

} // namespace

std::string GeologicalHistoryDiagnostics::text() const {
    std::ostringstream out;
    for (const std::string& line : lines) out << line << "\n";
    return out.str();
}

std::shared_ptr<const GeologicalHistoryDiagnostics>
buildGeologicalHistoryDiagnostics(
    const GeologicalTimelineConfig& config,
    const std::shared_ptr<const HeightFunction>& initialTerrain,
    const BoundingBox& bounds,
    const GeologicalSimulationInputs& inputs,
    MemoryBudgetController* budget) {
    auto diag = std::make_shared<GeologicalHistoryDiagnostics>();
    if (!initialTerrain) {
        diag->error = "no initial terrain";
        diag->lines.push_back("Task 29 timeline diagnostics: unavailable (" +
                              diag->error + ")");
        return diag;
    }
    try {
        GeologicalHistoryTimeline timeline;
        timeline.setMemoryBudgetController(budget);
        std::string error;
        if (!timeline.initialize(config, initialTerrain, bounds, inputs,
                                 &error)) {
            diag->error = error.empty() ? timeline.lastError() : error;
            diag->budgetDenied =
                diag->error.find("memory budget") != std::string::npos;
            diag->lines.push_back("Task 29 timeline diagnostics: init failed: " +
                                  diag->error);
            if (!timeline.lastBudgetDiagnostic().empty())
                diag->lines.push_back("  budget: " +
                                      timeline.lastBudgetDiagnostic());
            return diag;
        }
        diag->valid = true;
        const GeologicalTimelineConfig& root = timeline.rootConfig();
        const GeologicalTimePoint duration = timeline.duration();
        const auto atFraction = [&](double fraction) {
            return GeologicalTimePoint::fromYears(
                duration.years() * std::clamp(fraction, 0.0, 1.0));
        };
        const GeologicalTimePoint t0 = GeologicalTimePoint();
        const GeologicalTimePoint t25 = atFraction(0.25);
        const GeologicalTimePoint t50 = atFraction(0.50);
        const GeologicalTimePoint t75 = atFraction(0.75);
        const GeologicalTimePoint tEnd = duration;

        // Epoch markers (origin/present injected by initialize plus one custom).
        GeologicalEpochMarker midEpoch;
        midEpoch.id = "validation-mid";
        midEpoch.name = "Validation Midpoint";
        midEpoch.time = t50;
        midEpoch.description = "half-duration diagnostics marker";
        timeline.addEpochMarker(midEpoch);
        std::ostringstream epochLine;
        epochLine << "Epochs (" << timeline.epochMarkers().size() << "): ";
        for (std::size_t i = 0; i < timeline.epochMarkers().size(); ++i) {
            if (i) epochLine << ", ";
            epochLine << timeline.epochMarkers()[i].name << "@"
                      << timeline.epochMarkers()[i].time.format();
        }
        diag->lines.push_back(epochLine.str());
        diag->lines.push_back(
            "Time model: duration=" + duration.format() + " (" +
            std::to_string(duration.ticks()) + " ticks), start=" +
            fixed(root.startAgeMa) + " Ma, end=" + fixed(root.endAgeMa) +
            " Ma, epochAtHalf='" + timeline.epochNameAt(t50) + "'");

        // Initial state and forward/backward random access.
        auto initial = timeline.evaluateAt("main", t0);
        diag->lines.push_back(
            "Initial evaluation: valid=" + std::string(initial.valid ? "yes" : "no") +
            " age=" + fixed(initial.ageMa) + " Ma layers=" +
            std::to_string(initial.state ? initial.state->layers().size() : 0) +
            " state=" + std::to_string(initial.state ? initial.state->memoryBytes() : 0) + " B");
        auto fwd25 = timeline.evaluateAt("main", t25);
        auto fwd75 = timeline.evaluateAt("main", t75);
        const double forwardTime = fwd75.elapsedMs;
        auto back25 = timeline.evaluateAt("main", t25);
        const double randomDiff =
            (fwd25.state && back25.state)
                ? fwd25.state->maxHeightDifference(*back25.state)
                : -1.0;
        diag->lines.push_back(
            "Random access: forward25/75 valid=" +
            std::string(fwd25.valid && fwd75.valid ? "yes" : "no") +
            " backward25 maxHeightDiff=" + fixed(randomDiff, 6) +
            " m elapsedMs(fwd75/back25)=" + fixed(forwardTime, 3) + "/" +
            fixed(back25.elapsedMs, 3));

        // Repeated timestamp determinism and timing.
        const auto repeatStart = Clock::now();
        auto repeatA = timeline.evaluateAt("main", t75);
        auto repeatB = timeline.evaluateAt("main", t75);
        const double repeatMs = msSince(repeatStart);
        const double repeatDiff =
            (repeatA.state && repeatB.state)
                ? repeatA.state->maxHeightDifference(*repeatB.state)
                : -1.0;
        diag->lines.push_back(
            "Repeated timestamp t75: valid=" +
            std::string(repeatA.valid && repeatB.valid ? "yes" : "no") +
            " maxHeightDiff=" + fixed(repeatDiff, 6) +
            " m totalMs=" + fixed(repeatMs, 3));

        // Checkpoint-assisted reconstruction vs from-scratch replay. Pick an
        // event-boundary timestamp that is not strictly inside any event so
        // the manual checkpoint is resumable.
        std::vector<double> endCandidates;
        for (const GeologicalEvent& event : timeline.events("main")) {
            if (!event.enabled) continue;
            const double end = event.endTimeYears();
            if (end > 1.0 && end < tEnd.years() - 1.0)
                endCandidates.push_back(end);
        }
        std::sort(endCandidates.begin(), endCandidates.end());
        GeologicalTimePoint boundaryTime = t25;
        bool foundBoundary = false;
        for (double candidate : endCandidates) {
            bool inside = false;
            for (const GeologicalEvent& event : timeline.events("main")) {
                if (!event.enabled) continue;
                if (event.startTimeYears < candidate - 1.0e-6 &&
                    event.endTimeYears() > candidate + 1.0e-6) {
                    inside = true;
                    break;
                }
            }
            if (!inside) {
                boundaryTime = GeologicalTimePoint::fromYears(candidate);
                foundBoundary = true;
                break;
            }
        }
        (void)foundBoundary;
        timeline.evaluateAt("main", boundaryTime);
        const std::string checkpointName = "validation-checkpoint";
        const bool checkpointCreated =
            timeline.createCheckpoint("main", checkpointName);
        const auto checkpointStart = Clock::now();
        auto checkpointEval = timeline.evaluateAt("main", tEnd);
        const double checkpointMs = msSince(checkpointStart);
        GeologicalHistoryTimeline scratchTimeline;
        scratchTimeline.setMemoryBudgetController(budget);
        bool scratchOk = scratchTimeline.initialize(config, initialTerrain,
                                                    bounds, inputs, &error);
        const auto scratchStart = Clock::now();
        auto scratchEval =
            scratchOk ? scratchTimeline.evaluateAt("main", tEnd)
                      : GeologicalHistoryTimeline::EvaluationResult{};
        const double scratchMs = msSince(scratchStart);
        const double reconstructDiff =
            (checkpointEval.state && scratchEval.state)
                ? checkpointEval.state->maxHeightDifference(*scratchEval.state)
                : -1.0;
        diag->lines.push_back(
            "Checkpoint-assisted vs scratch: created=" +
            std::string(checkpointCreated ? "yes" : "no") + " fromCheckpoint=" +
            std::string(checkpointEval.fromCheckpoint ? "yes" : "no") +
            " cp='" + checkpointEval.checkpointName + "' replayed=" +
            std::to_string(checkpointEval.replayedEvents) + "/" +
            std::to_string(checkpointEval.totalEvents) +
            " scratchEvents=" + std::to_string(scratchEval.replayedEvents) +
            " maxHeightDiff=" + fixed(reconstructDiff, 6) +
            " m elapsedMs(cp/scratch)=" + fixed(checkpointMs, 3) + "/" +
            fixed(scratchMs, 3));

        // Branching: fork at an event start, edit a post-fork intensity,
        // evaluate independently, verify parent unchanged, then delete.
        GeologicalTimePoint forkTime = GeologicalTimePoint();
        std::string editableEventId;
        for (const GeologicalEvent& event : timeline.events("main")) {
            if (!event.enabled) continue;
            const GeologicalTimePoint start =
                GeologicalTimePoint::fromYears(event.startTimeYears);
            if (start >= GeologicalTimePoint()) {
                forkTime = start;
                editableEventId = event.id;
                break;
            }
        }
        const std::size_t mainBytesBefore = timeline.memoryUsageBytes();
        std::string branchError;
        const bool branchCreated = timeline.createBranch(
            "validation-branch", "main", forkTime, &branchError);
        const std::size_t mainBytesAfter = timeline.memoryUsageBytes();
        bool branchEdited = false;
        if (branchCreated && !editableEventId.empty()) {
            branchEdited = timeline.setEventIntensity(
                "validation-branch", editableEventId, 0.35f);
        }
        auto mainEnd = timeline.evaluateAt("main", tEnd);
        auto altEnd = timeline.evaluateAt("validation-branch", tEnd);
        const double branchDiff =
            (mainEnd.state && altEnd.state)
                ? mainEnd.state->maxHeightDifference(*altEnd.state)
                : -1.0;
        // Re-evaluate main to confirm branch edits did not alter the parent.
        auto mainCheck = timeline.evaluateAt("main", tEnd);
        const double mainStability =
            (mainEnd.state && mainCheck.state)
                ? mainEnd.state->maxHeightDifference(*mainCheck.state)
                : -1.0;
        const bool branchDeleted =
            timeline.deleteBranch("validation-branch", &branchError);
        diag->lines.push_back(
            "Branch: created=" + std::string(branchCreated ? "yes" : "no") +
            " edited=" + std::string(branchEdited ? "yes" : "no") + " event=" +
            editableEventId + " fork=" + forkTime.format() +
            " mainVsAltMaxHeightDiff=" + fixed(branchDiff, 3) +
            " m mainStability=" + fixed(mainStability, 6) +
            " m sharedPrefixMemoryBefore/After=" +
            std::to_string(mainBytesBefore) + "/" +
            std::to_string(mainBytesAfter) + " B deleted=" +
            std::string(branchDeleted ? "yes" : "no") + " branches=" +
            std::to_string(timeline.branches().size()));

        // Regional history, compact profile cache and chunk-boundary continuity.
        const glm::vec3 mn = bounds.getMin();
        const glm::vec3 mx = bounds.getMax();
        const glm::vec3 center = bounds.getCenter();
        const float half = std::min(mx.x - mn.x, mx.z - mn.z) * 0.0625f;
        const BoundingBox region(
            glm::vec3(center.x - half, mn.y, center.z - half),
            glm::vec3(center.x + half, mx.y, center.z + half));
        const auto affecting = timeline.eventsAffectingRegion("main", region);
        auto profileA = timeline.regionProfileAt("main", t50, region);
        const std::size_t cacheAfterFirst = timeline.regionHistoryCount();
        auto profileB = timeline.regionProfileAt("main", t50, region);
        const std::size_t cacheAfterSecond = timeline.regionHistoryCount();
        double boundaryJump = 0.0;
        if (mainEnd.state && mainEnd.state->valid()) {
            const float boundarySize = 512.0f;
            for (int i = -2; i <= 2; ++i) {
                const float z = static_cast<float>(i) * 640.0f;
                const float x0 = std::floor(center.x / boundarySize) *
                                 boundarySize;
                boundaryJump = std::max(
                    boundaryJump,
                    static_cast<double>(std::abs(
                        mainEnd.state->heightAt(x0 - 1.0f, z) -
                        mainEnd.state->heightAt(x0 + 1.0f, z))));
                boundaryJump = std::max(
                    boundaryJump,
                    static_cast<double>(std::abs(
                        mainEnd.state->heightAt(center.x,
                                                x0 - 1.0f) -
                        mainEnd.state->heightAt(center.x, x0 + 1.0f))));
            }
        }
        diag->lines.push_back(
            "Region/chunk: eventsAffecting=" +
            std::to_string(affecting.size()) +
            " profileValid=" +
            std::string(profileA && profileA->valid ? "yes" : "no") +
            " dominantRock=" +
            (profileA && profileA->valid
                 ? geologicalRockTypeName(profileA->dominantRockType)
                 : "?") +
            " cacheEntries=" + std::to_string(cacheAfterFirst) + "->" +
            std::to_string(cacheAfterSecond) +
            " reused=" +
            std::string(profileA && profileB ? "same-profile" : "rebuild") +
            " chunkBoundaryMaxJump=" + fixed(boundaryJump, 3) + " m");

        // Initial vs final terrain/elevation/river/soil differences and
        // environmental/rock response samples.
        GeologicalStateComparison comparison;
        if (initial.state && mainCheck.state)
            comparison = compareGeologicalStates(*initial.state, *mainCheck.state);
        diag->lines.push_back(
            "Initial-vs-final: valid=" +
            std::string(comparison.valid ? "yes" : "no") +
            " maxHeightDelta=" + fixed(comparison.maxHeightDifferenceMeters) +
            " m meanAbs=" + fixed(comparison.meanHeightDifferenceMeters) +
            " m meanSigned=" +
            fixed(comparison.signedMeanHeightDifferenceMeters) +
            " m maxRiverIncisionDelta=" +
            fixed(comparison.maxRiverIncisionDifferenceMeters) +
            " m maxSoilDepthDelta=" +
            fixed(comparison.maxSoilDepthDifferenceMeters) +
            " m maxErosionDelta=" +
            fixed(comparison.maxErosionDifferenceMeters) +
            " m seaLevelDelta=" +
            fixed(comparison.seaLevelDifferenceMeters) +
            " m meanResistanceDelta=" +
            fixed(comparison.meanResistanceDifference, 3) +
            " strataIdentical=" +
            std::string(comparison.identicalStratigraphy ? "yes" : "no"));
        if (initial.state && mainCheck.state) {
            const glm::vec2 points[] = {
                {center.x, center.z},
                {center.x - (mx.x - mn.x) * 0.22f,
                 center.z + (mx.z - mn.z) * 0.18f}};
            for (const glm::vec2& p : points) {
                GeologicalSample finalSample;
                GeologicalColumnSample column;
                GeologicalRockSample rock;
                GeologicalExposureSample exposure;
                const bool sampleOk =
                    mainCheck.state->sample(p.x, p.y, finalSample) &&
                    finalSample.valid;
                mainCheck.state->sampleColumn(p.x, p.y, column, 256.0f);
                mainCheck.state->sampleRockProperties(
                    p.x, p.y, finalSample.elevationMeters, rock);
                mainCheck.state->sampleGeologicalExposure(
                    p.x, p.y, finalSample.elevationMeters, exposure);
                diag->lines.push_back(
                    "Response @(" + fixed(p.x, 0) + "," + fixed(p.y, 0) +
                    "): sample=" + std::string(sampleOk ? "ok" : "none") +
                    " surface=" + fixed(finalSample.elevationMeters, 1) +
                    " m river=" + fixed(finalSample.riverIncisionMeters, 2) +
                    " soil=" + fixed(finalSample.soilDepthMeters, 2) +
                    " m deposit=" + fixed(finalSample.depositionHeightMeters, 2) +
                    " m rock=" +
                    (rock.valid ? geologicalRockTypeName(rock.properties.rockType)
                                : "?") +
                    " strength=" +
                    fixed(rock.valid ? rock.properties.rockStrength : 0.0f, 2) +
                    " drainage=" +
                    fixed(rock.valid ? rock.properties.drainage : 0.0f, 2) +
                    " exposure=" +
                    std::string(exposure.valid ? "ok" : "none") +
                    " columnSurface=" +
                    geologicalDepositTypeName(column.currentSurfaceDeposit) +
                    " layers=" + std::to_string(column.layers.size()));
            }
        }

        // Transactional cancellation: a cancelled evaluation must not change
        // committed current time or state.
        const GeologicalTimePoint beforeCancelTime =
            timeline.currentTime("main");
        std::atomic<bool> cancel{true};
        auto cancelledEval = timeline.evaluateAt("main", t25, &cancel);
        const GeologicalTimePoint afterCancelTime = timeline.currentTime("main");
        diag->lines.push_back(
            "Cancellation: cancelled=" +
            std::string(cancelledEval.cancelled ? "yes" : "no") +
            " committedTimeUnchanged=" +
            std::string(beforeCancelTime == afterCancelTime ? "yes" : "no"));

        // Serialization/restoration round-trip.
        const geojson::Value document = timeline.serializeHistory();
        GeologicalHistoryTimeline restored;
        restored.setMemoryBudgetController(budget);
        bool restoredOk = restored.restoreHistory(document, initialTerrain,
                                                  bounds, inputs, &error);
        auto restoredEval =
            restoredOk ? restored.evaluateAt("main", tEnd)
                       : GeologicalHistoryTimeline::EvaluationResult{};
        const double restoreDiff =
            (mainCheck.state && restoredEval.state)
                ? mainCheck.state->maxHeightDifference(*restoredEval.state)
                : -1.0;
        diag->lines.push_back(
            "Serialization round-trip: restored=" +
            std::string(restoredOk ? "yes" : "no") + " evalValid=" +
            std::string(restoredEval.valid ? "yes" : "no") +
            " maxHeightDiff=" + fixed(restoreDiff, 6) + " m");

        // Task 27 memory accounting of history storage/states.
        diag->lines.push_back(
            "History memory: usage=" +
            std::to_string(timeline.memoryUsageBytes()) +
            " B checkpoints=" +
            std::to_string(timeline.checkpointMemoryBytes()) +
            " B regionCache=" +
            std::to_string(timeline.regionCacheMemoryBytes()) +
            " B storage=" +
            std::to_string(timeline.historyStorageBytes()) +
            " B checkpointsUsed=" +
            std::to_string(timeline.checkpointsUsedTotal()) +
            " evals=" + std::to_string(timeline.evaluationCount()) +
            " replayEvents=" +
            std::to_string(timeline.replayEventsTotal()) + " " +
            std::to_string(mb(timeline.memoryUsageBytes())) + " MiB state");
    } catch (const std::exception& ex) {
        diag->valid = false;
        diag->error = ex.what();
        diag->lines.push_back("Task 29 timeline diagnostics exception: " +
                              diag->error);
    }
    return diag;
}
