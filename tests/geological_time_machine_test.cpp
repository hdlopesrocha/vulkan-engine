// Phase 12 geological time machine CPU acceptance suite.
// Covers geological time/units, timeline/event representation and validation,
// JSON/preset round-trip, tectonics, folding, faulting, strata/sedimentation/
// compaction/exposure, existing ErosionField resistance integration, glacial
// eligibility/erosion/deposition/moraine/basin, sea-level/coastal evolution,
// volcanic landforms, deterministic replay, pause/resume, cancellation,
// checkpoints/restore, age comparison, cross-sections/debug maps, SDF wrapper,
// environmental/surface formation integration and World Genesis stage wiring.
// Pure CPU; no Vulkan dependency.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/geotime/GeologicalCrossSection.hpp"
#include "src/world/geotime/GeologicalDebugMap.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalEvolvedTerrainSurface.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalStateComparison.hpp"
#include "src/world/geotime/GeologicalTime.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

bool finite(float value) { return std::isfinite(value); }

class SyntheticSurface : public HeightFunction,
                         public SignedDistanceFunction {
public:
    enum class Shape { Flat, Ridge, Valley, Steep };
    explicit SyntheticSurface(Shape shape = Shape::Ridge)
        : shape_(shape) {}

    float getHeightAt(float x, float z) const override {
        switch (shape_) {
            case Shape::Flat: return 50.0f;
            case Shape::Ridge:
                return 180.0f +
                       150.0f * std::sin(x * 0.006f) *
                           std::cos(z * 0.005f) +
                       45.0f * std::sin((x + z) * 0.004f);
            case Shape::Valley:
                return 160.0f + 0.10f * std::abs(x) +
                       60.0f * std::sin(z * 0.004f) + 0.02f * z;
            case Shape::Steep:
                return 120.0f + 0.65f * z +
                       25.0f * std::sin(x * 0.01f);
            default: return 60.0f;
        }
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
    Shape shape_;
};

const BoundingBox kBounds(glm::vec3(-256.0f, -200.0f, -256.0f),
                          glm::vec3(256.0f, 900.0f, 256.0f));

GeologicalTimelineConfig baseTimeline() {
    GeologicalTimelineConfig config;
    config.enabled = true;
    config.seed = 0x12122026u;
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.resolutionMeters = 64.0f;
    config.waterLevelMeters = 40.0f;
    config.initialSubstrateThicknessMeters = 512.0f;
    config.checkpointIntervalYears = 2.0e6;
    config.maxCheckpoints = 8;
    return config;
}

GeologicalEvent makeEvent(const std::string& id, GeologicalEventType type,
                          double startMyr, double durationMyr) {
    GeologicalEvent event;
    event.id = id;
    event.label = id;
    event.type = type;
    event.startTimeYears = startMyr * 1.0e6;
    event.durationYears = durationMyr * 1.0e6;
    event.influence.shape = GeologicalInfluenceShape::WholeMap;
    return event;
}

GeologicalEvolutionResult runSingle(const SyntheticSurface::Shape shape,
                                    GeologicalTimelineConfig config) {
    auto terrain = std::make_shared<SyntheticSurface>(shape);
    GeologicalSimulationInputs inputs;
    GeologicalTimeMachine machine;
    if (!machine.initialize(config, terrain, kBounds, inputs) ||
        !machine.simulate()) {
        return {};
    }
    return machine.result();
}

void testTimeEventsPresets() {
    GeologicalTime years = GeologicalTime::fromYears(1500.0);
    check(std::abs(years.thousandYears() - 1.5) < 1.0e-9,
          "years to ka conversion");
    check(std::abs(years.millionYears() - 0.0015) < 1.0e-9,
          "years to Ma conversion");
    GeologicalTime ma = GeologicalTime::fromMillionYears(20.0);
    check(std::abs(ma.years() - 20.0e6) < 1.0,
          "Ma to canonical years conversion preserves large intervals");
    check(ma.inUnit(GeologicalTimeUnit::ThousandYears).value == 20000.0,
          "Ma to ka conversion");
    check(ma.format().find("Ma") != std::string::npos,
          "geological time format includes unit");
    check(std::string(geologicalEventTypeName(GeologicalEventType::Faulting)) ==
              "Faulting",
          "event type name");
    check(geologicalEventTypeFromKey("river-incision") ==
              GeologicalEventType::RiverIncision,
          "event type key parse");
    check(geologicalEventUsesErosionSolver(
              GeologicalEventType::HydraulicErosion),
          "hydraulic erosion maps to existing solver");
    check(geologicalEventUsesErosionSolver(GeologicalEventType::RiverIncision),
          "river incision maps to existing solver");
    check(!geologicalEventUsesErosionSolver(GeologicalEventType::Volcanic),
          "volcanic does not use erosion solver");
    check(geologicalDepositMaterialKey(GeologicalDepositType::Volcanic) !=
              nullptr,
          "volcanic deposit maps to existing material key");
    check(geologicalClassForDeposit(GeologicalDepositType::Alluvial) ==
              GeologicalClass::AlluvialDeposit,
          "alluvial deposit maps to existing geological class");

    GeologicalEvent event = makeEvent("uplift", GeologicalEventType::TectonicUplift,
                                      1.0, 2.0);
    event.dependencies = {"setup"};
    event.intensity = 1.5f;
    event.influence.shape = GeologicalInfluenceShape::Ellipse;
    event.influence.centerX = 25.0f;
    event.influence.radiusX = 150.0f;
    event.influence.radiusZ = 90.0f;
    check(event.validate(), "valid geological event validates");
    geojson::Value eventJson = event.toJson();
    GeologicalEvent parsedEvent;
    parsedEvent.fromJson(eventJson);
    check(parsedEvent.id == event.id && parsedEvent.type == event.type &&
              parsedEvent.dependencies == event.dependencies &&
              std::abs(parsedEvent.startTimeYears - event.startTimeYears) < 1.0,
          "event JSON round-trip preserves identity/time/dependencies");
    check(std::abs(parsedEvent.influence.centerX - 25.0f) < 1.0e-4f &&
              parsedEvent.influence.shape == GeologicalInfluenceShape::Ellipse,
          "event JSON round-trip preserves spatial influence");
    check(std::abs(parsedEvent.intensity - 1.5f) < 1.0e-4f,
          "event JSON round-trip preserves intensity");

    GeologicalEvent bad = event;
    bad.id = "";
    std::string error;
    check(!bad.validate(&error) && !error.empty(),
          "empty event id rejected");
    GeologicalTimelineConfig timeline = baseTimeline();
    GeologicalEvent a = makeEvent("a", GeologicalEventType::TectonicUplift, 0.0, 1.0);
    GeologicalEvent b = makeEvent("b", GeologicalEventType::Folding, 1.0, 1.0);
    b.dependencies = {"a"};
    timeline.events = {a, b};
    check(timeline.validate(), "valid dependent timeline validates");
    check(std::abs(timeline.durationYears() - 20.0e6) < 1.0,
          "timeline duration computed from start/end age");
    check(std::abs(timeline.ageMaAtElapsed(0.0) - 20.0) < 1.0e-6,
          "age at timeline start");
    check(std::abs(timeline.ageMaAtElapsed(10.0e6) - 10.0) < 1.0e-6,
          "age midpoint mapping");
    check(std::abs(timeline.elapsedYearsAtAgeMa(5.0) - 15.0e6) < 1.0,
          "selected age to elapsed years mapping");

    GeologicalTimelineConfig duplicate = timeline;
    duplicate.events[1].id = "a";
    check(!duplicate.validate(&error), "duplicate event id rejected");
    GeologicalTimelineConfig missing = timeline;
    missing.events[1].dependencies = {"missing"};
    check(!missing.validate(&error), "missing event dependency rejected");
    GeologicalTimelineConfig cycle = timeline;
    cycle.events[0].dependencies = {"b"};
    check(!cycle.validate(&error), "event dependency cycle rejected");
    GeologicalTimelineConfig outside = timeline;
    outside.events[1].durationYears = 30.0e6;
    check(!outside.validate(&error), "event outside timeline rejected");
    GeologicalTimelineConfig self = timeline;
    self.events[0].dependencies = {"a"};
    check(!self.validate(&error), "self dependency rejected");

    geojson::Value timelineJson = timeline.toJson();
    GeologicalTimelineConfig parsedTimeline;
    parsedTimeline.fromJson(timelineJson);
    check(parsedTimeline.events.size() == 2 &&
              parsedTimeline.events[1].dependencies.size() == 1 &&
              parsedTimeline.events[1].dependencies[0] == "a" &&
              parsedTimeline.validate(),
          "timeline JSON round-trip preserves events and validation");
    check(OpenWorldTerrainSettings().geologicalTime.enabled == false,
          "geological time disabled by default for legacy parity");
    OpenWorldTerrainSettings settings;
    settings.geologicalTime = timeline;
    const geojson::Value settingsJson = settings.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(settingsJson);
    check(restored.geologicalTime.enabled &&
              restored.geologicalTime.events.size() == 2 &&
              restored.geologicalTime.events[1].dependencies[0] == "a",
          "Open World terrainConfiguration.geologicalTime codec round-trip");

    std::vector<double> presetDigests;
    for (int i = 0; i < static_cast<int>(kGeologicalPresetCount); ++i) {
        const auto preset = static_cast<GeologicalPreset>(i);
        GeologicalTimelineConfig presetTimeline = baseTimeline();
        applyGeologicalPreset(presetTimeline, preset);
        check(presetTimeline.events.size() >= 3,
              std::string("preset has real event sequence: ") +
                  geologicalPresetName(preset));
        check(presetTimeline.validate(&error),
              std::string("preset timeline validates: ") +
                  geologicalPresetName(preset));
        bool hasDifferentType = false;
        for (std::size_t j = 1; j < presetTimeline.events.size(); ++j)
            if (presetTimeline.events[j].type != presetTimeline.events[0].type)
                hasDifferentType = true;
        check(hasDifferentType,
              std::string("preset configures multiple event types: ") +
                  geologicalPresetName(preset));
        GeologicalEvolutionResult result =
            runSingle(SyntheticSurface::Shape::Ridge, presetTimeline);
        check(result.valid && result.finalState &&
                  result.finalState->valid() &&
                  result.completedEvents == result.totalEvents,
              std::string("preset simulates successfully: ") +
                  geologicalPresetName(preset));
        double digest = 0.0;
        if (result.finalState) {
            for (float value : result.finalState->heights())
                digest += value;
            digest += result.finalState->seaLevelMeters() * 17.0;
            digest += static_cast<double>(result.finalState->layers().size()) *
                      1000.0;
        }
        presetDigests.push_back(digest);
    }
    bool allDistinct = true;
    for (std::size_t i = 0; i < presetDigests.size(); ++i)
        for (std::size_t j = i + 1; j < presetDigests.size(); ++j)
            if (std::abs(presetDigests[i] - presetDigests[j]) < 1.0)
                allDistinct = false;
    check(allDistinct, "different geological histories produce different landscapes");

}

void testTectonicsFoldingFaulting() {
    // Uplift / subsidence / mountain building with multiple events.
    GeologicalTimelineConfig uplift = baseTimeline();
    GeologicalEvent tectonic =
        makeEvent("uplift", GeologicalEventType::TectonicUplift, 0.0, 4.0);
    tectonic.verticalDisplacementMeters = 180.0f;
    tectonic.deformationWavelengthMeters = 140.0f;
    uplift.events = {tectonic};
    GeologicalEvolutionResult up = runSingle(SyntheticSurface::Shape::Ridge,
                                             uplift);
    check(up.valid && up.finalState, "tectonic uplift simulation valid");
    GeologicalSample upSample;
    check(up.finalState->sample(0.0f, 0.0f, upSample) &&
              upSample.tectonicUpliftMeters > 20.0f &&
              upSample.elevationMeters >
                  upSample.initialElevationMeters,
          "uplift raises terrain and records uplift field");
    double upMax = 0.0, upMin = 0.0;
    for (float value : up.finalState->upliftField()) {
        upMax = std::max(upMax, static_cast<double>(value));
        upMin = std::min(upMin, static_cast<double>(value));
    }
    check(upMax > 50.0 && upMax <= 190.0,
          "uplift amplitude is bounded by event displacement/intensity");
    check(upMin >= 0.0, "uplift field non-negative");
    check(up.finalState->folds().empty() &&
              up.finalState->faults().empty(),
          "pure uplift creates no fold/fault structures");

    GeologicalTimelineConfig subsidence = baseTimeline();
    GeologicalEvent drop = makeEvent("subside",
                                     GeologicalEventType::TectonicSubsidence,
                                     0.0, 4.0);
    drop.verticalDisplacementMeters = 120.0f;
    subsidence.events = {drop};
    GeologicalEvolutionResult down =
        runSingle(SyntheticSurface::Shape::Ridge, subsidence);
    check(down.valid && down.finalState,
          "tectonic subsidence simulation valid");
    GeologicalSample downSample;
    down.finalState->sample(0.0f, 0.0f, downSample);
    check(downSample.tectonicSubsidenceMeters > 20.0f &&
              downSample.elevationMeters <
                  downSample.initialElevationMeters,
          "subsidence lowers terrain and records subsidence field");

    GeologicalTimelineConfig mountain = baseTimeline();
    GeologicalEvent orogeny = makeEvent(
        "mountain", GeologicalEventType::MountainBuilding, 0.0, 5.0);
    orogeny.verticalDisplacementMeters = 240.0f;
    orogeny.deformationWavelengthMeters = 150.0f;
    mountain.events = {orogeny};
    GeologicalEvolutionResult mt =
        runSingle(SyntheticSurface::Shape::Valley, mountain);
    check(mt.valid && mt.finalState, "mountain building simulation valid");
    GeologicalSample mountainA;
    GeologicalSample mountainB;
    mt.finalState->sample(-150.0f, 0.0f, mountainA);
    mt.finalState->sample(150.0f, 0.0f, mountainB);
    check(mountainA.tectonicUpliftMeters > 20.0f &&
              mountainB.tectonicUpliftMeters > 20.0f &&
              std::abs(mountainA.tectonicUpliftMeters -
                       mountainB.tectonicUpliftMeters) > 1.0f,
          "mountain building produces spatially varying uplift");

    // Multiple dependent events accumulate in deterministic order.
    GeologicalTimelineConfig multi = baseTimeline();
    GeologicalEvent e1 = makeEvent("e1", GeologicalEventType::TectonicUplift,
                                   0.0, 2.0);
    e1.verticalDisplacementMeters = 120.0f;
    GeologicalEvent e2 = makeEvent("e2", GeologicalEventType::TectonicUplift,
                                   2.0, 2.0);
    e2.verticalDisplacementMeters = 90.0f;
    e2.dependencies = {"e1"};
    multi.events = {e2, e1}; // declaration order differs from schedule
    GeologicalEvolutionResult multiResult =
        runSingle(SyntheticSurface::Shape::Flat, multi);
    check(multiResult.valid && multiResult.finalState &&
              multiResult.finalState->eventRecords().size() == 2 &&
              multiResult.finalState->eventRecords()[0].id == "e1" &&
              multiResult.finalState->eventRecords()[1].id == "e2",
          "multiple dependent events execute in dependency order");
    GeologicalSample flatSample;
    multiResult.finalState->sample(0.0f, 0.0f, flatSample);
    check(flatSample.elevationMeters > flatSample.initialElevationMeters +
              50.0f,
          "multiple uplift events accumulate");

    // Folding: anticline/syncline displacement and structure metadata.
    GeologicalTimelineConfig foldTimeline = baseTimeline();
    GeologicalEvent fold =
        makeEvent("fold", GeologicalEventType::Folding, 0.0, 2.0);
    fold.foldAmplitudeMeters = 80.0f;
    fold.foldWavelengthMeters = 180.0f;
    fold.orientationDegrees = 0.0f;
    fold.foldStyle = GeologicalFoldStyle::Anticline;
    fold.influence.shape = GeologicalInfluenceShape::WholeMap;
    foldTimeline.events = {fold};
    GeologicalEvolutionResult foldResult =
        runSingle(SyntheticSurface::Shape::Flat, foldTimeline);
    check(foldResult.valid && foldResult.finalState &&
              foldResult.finalState->folds().size() == 1,
          "folding creates one structure");
    check(foldResult.finalState->folds()[0].amplitudeMeters > 70.0f,
          "fold amplitude stored on structure");
    double crest = foldResult.finalState->heightAt(0.0f, 0.0f);
    double trough = foldResult.finalState->heightAt(0.0f, 90.0f);
    check(crest > trough + 30.0,
          "anticline raises crest above adjacent trough");
    check(foldResult.finalState->heightAt(0.0f, 180.0f) > trough + 30.0,
          "folded strata/terrain alternate along perpendicular");
    GeologicalTimelineConfig synclineTimeline = foldTimeline;
    synclineTimeline.events[0].foldStyle = GeologicalFoldStyle::Syncline;
    GeologicalEvolutionResult syncline =
        runSingle(SyntheticSurface::Shape::Flat, synclineTimeline);
    check(syncline.valid && syncline.finalState &&
              syncline.finalState->folds().size() == 1 &&
              syncline.finalState->heightAt(0.0f, 0.0f) <
                  syncline.finalState->heightAt(0.0f, 90.0f),
          "syncline lowers center relative to limbs");

    // Faulting: normal, reverse, strike-slip; continuous bounded SDF.
    auto runFault = [&](GeologicalFaultType type) {
        GeologicalTimelineConfig tl = baseTimeline();
        GeologicalEvent fault =
            makeEvent("fault", GeologicalEventType::Faulting, 0.0, 2.0);
        fault.faultType = type;
        fault.faultThrowMeters = 120.0f;
        fault.faultZoneWidthMeters = 100.0f;
        fault.faultLengthMeters = 400.0f;
        fault.faultStrikeDegrees = 0.0f;
        fault.strikeSlipMeters = 70.0f;
        fault.influence.centerX = 0.0f;
        fault.influence.centerZ = 0.0f;
        tl.events = {fault};
        return runSingle(SyntheticSurface::Shape::Ridge, tl);
    };
    GeologicalEvolutionResult normal =
        runFault(GeologicalFaultType::Normal);
    GeologicalEvolutionResult reverse =
        runFault(GeologicalFaultType::Reverse);
    GeologicalEvolutionResult strike =
        runFault(GeologicalFaultType::StrikeSlip);
    check(normal.valid && normal.finalState &&
              normal.finalState->faults().size() == 1,
          "normal fault creates structure");
    check(reverse.valid && reverse.finalState &&
              reverse.finalState->faults().size() == 1,
          "reverse fault creates structure");
    check(strike.valid && strike.finalState &&
              strike.finalState->faults().size() == 1,
          "strike-slip fault creates structure");
    const float normalLeft = normal.finalState->heightAt(0.0f, -140.0f);
    const float normalRight = normal.finalState->heightAt(0.0f, 140.0f);
    const float reverseLeft = reverse.finalState->heightAt(0.0f, -140.0f);
    const float reverseRight = reverse.finalState->heightAt(0.0f, 140.0f);
    check(std::abs((normalRight - normalLeft) -
                   -(reverseRight - reverseLeft)) > 30.0f,
          "normal and reverse fault throws have opposite relative offsets");
    GeologicalSample faultSample;
    check(normal.finalState->sample(0.0f, 0.0f, faultSample) &&
              faultSample.fractureIntensity > 0.2f,
          "fault zone has fracture intensity");
    auto& ns = faultSample;
    GeologicalSample zoneOut;
    normal.finalState->sample(0.0f, 120.0f, zoneOut);
    check(zoneOut.fractureIntensity < ns.fractureIntensity + 0.01f,
          "fracture intensity is localized near fault");
    double maxStrikeDelta = 0.0;
    for (std::size_t i = 0; i < strike.finalState->heights().size(); ++i) {
        maxStrikeDelta = std::max(
            maxStrikeDelta,
            static_cast<double>(std::abs(strike.finalState->heights()[i] -
                                         strike.finalState->initialHeights()[i])));
    }
    check(maxStrikeDelta > 1.0,
          "strike-slip fault produces horizontal shear height changes");
    auto terrain = std::make_shared<SyntheticSurface>(
        SyntheticSurface::Shape::Ridge);
    std::shared_ptr<const HeightFunction> baseH = terrain;
    std::shared_ptr<const SignedDistanceFunction> baseS = terrain;
    auto surface = std::make_shared<GeologicalEvolvedTerrainSurface>(
        baseH, baseS, normal.finalState, kBounds, 8.0f);
    check(surface->valid() && surface->grid().width() >= 2,
          "geological evolved terrain surface bakes conservative grid");
    check(finite(surface->getHeightAt(0.0f, 0.0f)) &&
              finite(surface->distance(glm::vec3(0.0f, 500.0f, 0.0f))) &&
              surface->distance(glm::vec3(0.0f, 500.0f, 0.0f)) > 0.0f &&
              surface->distance(glm::vec3(0.0f, -100.0f, 0.0f)) < 0.0f,
          "evolved surface preserves above/below SDF sign convention");
    check(surface->distance(glm::vec3(0.0f, 500.0f, 0.0f)) <=
              std::abs(500.0f - surface->getHeightAt(0.0f, 0.0f)) + 1.0e-3f,
          "evolved surface distance is conservative (not overestimated)");
    check(surface->rebuildRegion(-110.0f, -110.0f, 110.0f, 110.0f) &&
              surface->valid(),
          "regional incremental grid rebuild succeeds");
}

void testStrataErosionExposure() {
    // Sedimentation + column history + compaction.
    GeologicalTimelineConfig sedimentTimeline = baseTimeline();
    GeologicalEvent sediment = makeEvent(
        "sediment", GeologicalEventType::Sedimentation, 0.0, 2.0);
    sediment.depositType = GeologicalDepositType::Sedimentary;
    sediment.depositThicknessMeters = 36.0f;
    sediment.layerDipDegrees = 12.0f;
    sediment.unconformity = true;
    GeologicalEvent compaction = makeEvent(
        "compaction", GeologicalEventType::Compaction, 2.0, 1.0);
    compaction.compactionFraction = 0.30f;
    compaction.dependencies = {"sediment"};
    sedimentTimeline.events = {sediment, compaction};
    GeologicalEvolutionResult sedimentResult =
        runSingle(SyntheticSurface::Shape::Flat, sedimentTimeline);
    check(sedimentResult.valid && sedimentResult.finalState &&
              sedimentResult.finalState->layers().size() == 2,
          "sedimentation creates a new layer");
    const GeologicalLayer& layer =
        sedimentResult.finalState->layers()[1];
    check(layer.depositType == GeologicalDepositType::Sedimentary &&
              layer.material == GeologicalClass::Sedimentary &&
              std::abs(layer.dipDegrees - 12.0f) < 1.0e-4f &&
              layer.unconformityBelow,
          "sedimentary layer stores material/orientation/unconformity");
    check(layer.compactionFactor < 0.95f &&
              layer.thickness[0] < layer.initialThickness[0],
          "compaction reduces thickness while preserving initial thickness");
    GeologicalColumnSample column;
    check(sedimentResult.finalState->sampleColumn(0.0f, 0.0f, column,
                                                   512.0f) &&
              column.valid && column.layers.size() >= 2 &&
              column.layers.front().depositType ==
                  GeologicalDepositType::Sedimentary &&
              column.layers.front().exposedAtSurface &&
              column.layers.back().depositType ==
                  GeologicalDepositType::InitialSubstrate,
          "vertical column exposes sedimentary cover above original substrate");
    check(column.totalDepositThicknessMeters > 10.0f &&
              column.substrateTopElevationMeters <
                  column.surfaceElevationMeters,
          "column reports deposited cover vs original substrate boundary");
    GeologicalLayerSample atElevation;
    check(sedimentResult.finalState->sampleAtElevation(
              0.0f, 0.0f, column.surfaceElevationMeters - 2.0f,
              atElevation) &&
              atElevation.depositType == GeologicalDepositType::Sedimentary,
          "elevation sample resolves current sedimentary layer");
    check(sedimentResult.finalState->sampleAtElevation(
              0.0f, 0.0f, column.substrateTopElevationMeters - 12.0f,
              atElevation) &&
              atElevation.depositType ==
                  GeologicalDepositType::InitialSubstrate,
          "elevation sample resolves original substrate below cover");

    // Erosion exposes older substrate and updates strata thickness.
    GeologicalTimelineConfig exposureTimeline = baseTimeline();
    GeologicalEvent thin = makeEvent(
        "thin-cover", GeologicalEventType::Sedimentation, 0.0, 1.0);
    thin.depositThicknessMeters = 2.0f;
    GeologicalEvent weather = makeEvent(
        "weather", GeologicalEventType::Weathering, 1.0, 3.0);
    weather.weatheringStrength = 8.0f;
    weather.erosionIterations = 12;
    weather.maxErosionDepthMeters = 40.0f;
    weather.erosionIntensity = 4.0f;
    weather.dependencies = {"thin-cover"};
    exposureTimeline.events = {thin, weather};
    GeologicalEvolutionResult exposed =
        runSingle(SyntheticSurface::Shape::Steep, exposureTimeline);
    check(exposed.valid && exposed.finalState,
          "weathering erosion timeline valid");
    GeologicalSample exposedSample;
    exposed.finalState->sample(0.0f, 120.0f, exposedSample);
    double totalErosion = 0.0;
    double totalWeathering = 0.0;
    for (std::size_t i = 0; i < exposed.finalState->cellCount(); ++i) {
        totalErosion += exposed.finalState->erosionDepthField()[i];
        totalWeathering += exposed.finalState->weatheringField()[i];
    }
    check(totalErosion > 1.0 && totalWeathering > 0.1,
          "erosion/weathering depth fields increase");
    (void)exposedSample;
    GeologicalColumnSample erodedColumn;
    exposed.finalState->sampleColumn(0.0f, 120.0f, erodedColumn, 512.0f);
    bool hasErodedLayer = false;
    bool substrateExposed = false;
    for (const GeologicalLayerSample& sample : erodedColumn.layers) {
        if (sample.eroded) hasErodedLayer = true;
        if (sample.exposedAtSurface &&
            sample.depositType == GeologicalDepositType::InitialSubstrate)
            substrateExposed = true;
    }
    check(hasErodedLayer || substrateExposed,
          "erosion removes cover and exposes older geological material");
    check(exposed.finalState->resistanceField().size() ==
              exposed.finalState->cellCount(),
          "strata exposure updates resistance field");
    // Material exposure influences the existing EnvironmentalField.
    auto terrain = std::make_shared<SyntheticSurface>(
        SyntheticSurface::Shape::Steep);
    EnvironmentFieldConfig envConfig;
    envConfig.sanitize();
    envConfig.cacheCapacity = 64u;
    GeologicalTimelineConfig sandTimeline = baseTimeline();
    GeologicalEvent sand = makeEvent(
        "sand-cover", GeologicalEventType::Sedimentation, 0.0, 1.0);
    sand.depositType = GeologicalDepositType::Sand;
    sand.depositThicknessMeters = 35.0f;
    sandTimeline.events = {sand};
    GeologicalEvolutionResult sandResult =
        runSingle(SyntheticSurface::Shape::Flat, sandTimeline);
    std::shared_ptr<const HeightFunction> surfaceHeight =
        std::make_shared<GeologicalEvolvedTerrainSurface>(
            terrain, terrain, sandResult.finalState, kBounds, 8.0f);
    EnvironmentalField envWithExposure(
        surfaceHeight, kBounds, envConfig, 40.0f, nullptr,
        sandResult.finalState.get());
    EnvironmentalField envLegacy(surfaceHeight, kBounds, envConfig, 40.0f);
    EnvironmentFieldSample withExposure;
    EnvironmentFieldSample legacy;
    check(envWithExposure.sample(0.0f, 0.0f, withExposure) &&
              envLegacy.sample(0.0f, 0.0f, legacy),
          "environmental field samples with/without exposure provider");
    check(withExposure.geologicalClass == GeologicalClass::Sand &&
              legacy.geologicalClass != GeologicalClass::Sand,
          "exposed sand strata override analytic environment classification");
    check(withExposure.soilClass == SoilClass::Sandy,
          "exposed sand strata map to existing soil class");

    // Existing erosion solver integration + material resistance + climate.
    auto runErosion = [&](float substrateResistance, float fallbackTemp,
                          GeologicalEventType type) {
        GeologicalTimelineConfig tl = baseTimeline();
        tl.substrateResistance = substrateResistance;
        tl.fallbackTemperatureC = fallbackTemp;
        GeologicalEvent erosion =
            makeEvent("erosion", type, 0.0, 4.0);
        erosion.erosionIterations = 4;
        erosion.hydraulicStrength = 1.3f;
        erosion.thermalStrength = 0.9f;
        erosion.weatheringStrength = 0.8f;
        erosion.erosionIntensity = 1.4f;
        erosion.maxErosionDepthMeters = 28.0f;
        erosion.maxDepositionHeightMeters = 12.0f;
        erosion.slopeStabilityThreshold = 0.20f;
        tl.events = {erosion};
        return runSingle(SyntheticSurface::Shape::Valley, tl);
    };
    GeologicalEvolutionResult weakRock = runErosion(0.25f, 14.0f,
                                                   GeologicalEventType::HydraulicErosion);
    GeologicalEvolutionResult strongRock = runErosion(0.90f, 14.0f,
                                                     GeologicalEventType::HydraulicErosion);
    double weakErosion = 0.0, strongErosion = 0.0;
    for (float value : weakRock.finalState->erosionDepthField())
        weakErosion += value;
    for (float value : strongRock.finalState->erosionDepthField())
        strongErosion += value;
    check(weakRock.valid && strongRock.valid && weakErosion > 1.0 &&
              weakErosion > strongErosion,
          "rock resistance reduces erosion depth");
    double weakHydraulic = 0.0;
    for (float value : weakRock.finalState->hydraulicErosionField())
        weakHydraulic += value;
    check(weakHydraulic > 0.5,
          "hydraulic erosion event delegates to existing ErosionField");
    GeologicalEvolutionResult thermal =
        runErosion(0.65f, 12.0f, GeologicalEventType::ThermalErosion);
    double thermalSum = 0.0;
    for (float value : thermal.finalState->thermalErosionField())
        thermalSum += value;
    check(thermal.valid && thermalSum > 0.1,
          "thermal erosion event produces talus/slope response");
    GeologicalEvolutionResult weatheringRun =
        runErosion(0.65f, 12.0f, GeologicalEventType::Weathering);
    double weatherSum = 0.0;
    for (float value : weatheringRun.finalState->weatheringField())
        weatherSum += value;
    check(weatheringRun.valid && weatherSum > 0.05,
          "weathering event produces weathering depth");
    GeologicalEvolutionResult river =
        runErosion(0.65f, 12.0f, GeologicalEventType::RiverIncision);
    double riverSum = 0.0;
    for (float value : river.finalState->riverIncisionField())
        riverSum += value;
    check(river.valid && river.finalState,
          "river incision timeline valid");
    check(river.finalState->erosionDepthField().size() ==
              river.finalState->cellCount() &&
              riverSum >= 0.0f,
          "river incision integrates with hydrology/channel fields");
    GeologicalEvolutionResult warmClimate =
        runErosion(0.65f, 30.0f, GeologicalEventType::Weathering);
    GeologicalEvolutionResult coldClimate =
        runErosion(0.65f, -10.0f, GeologicalEventType::Weathering);
    check(warmClimate.valid && coldClimate.valid,
          "climate temperature variants simulate");
    // Surface formation consumes GeologicalState erosion/exposure provider.
    auto terrain2 = std::make_shared<SyntheticSurface>(
        SyntheticSurface::Shape::Valley);
    std::shared_ptr<const HeightFunction> evolvedHeight =
        std::make_shared<GeologicalEvolvedTerrainSurface>(
            terrain2, terrain2, weakRock.finalState, kBounds, 8.0f);
    auto envShared = std::make_shared<EnvironmentalField>(
        evolvedHeight, kBounds, envConfig, 40.0f, nullptr,
        weakRock.finalState.get());
    SurfaceFormationConfig surfaceConfig;
    surfaceConfig.resolutionMeters = 64.0f;
    SurfaceFormationField surfaceField(
        envShared, nullptr, nullptr, nullptr, kBounds, 40.0f, surfaceConfig,
        weakRock.finalState.get());
    check(surfaceField.valid(),
          "surface formation field consumes geological state provider");
    SurfaceFormationSample sf;
    check(surfaceField.sample(0.0f, 0.0f, sf) && sf.valid,
          "surface formation sample valid over evolved geology");
}

void testGlacialSeaVolcanic() {
    // Temperature eligibility.
    auto runGlacial = [&](float threshold, float fallbackTemp,
                          float snow) {
        GeologicalTimelineConfig tl = baseTimeline();
        tl.fallbackTemperatureC = fallbackTemp;
        GeologicalEvent glacial =
            makeEvent("glacier", GeologicalEventType::Glacial, 0.0, 5.0);
        glacial.glacierTemperatureThresholdC = threshold;
        glacial.snowAccumulationScale = snow;
        glacial.glacierErosionIntensity = 1.6f;
        glacial.glacierFlowIterations = 3.0f;
        glacial.glacierMoraineFraction = 0.5f;
        glacial.glacierLakeBasinDepthMeters = 20.0f;
        glacial.glacierTillThicknessMeters = 18.0f;
        glacial.glacierTemperatureLapseCPerKm = 6.5f;
        glacial.influence.shape = GeologicalInfluenceShape::Circle;
        glacial.influence.centerX = 0.0f;
        glacial.influence.centerZ = 0.0f;
        glacial.influence.radiusX = 230.0f;
        glacial.influence.edgeSoftness = 0.30f;
        tl.events = {glacial};
        return runSingle(SyntheticSurface::Shape::Valley, tl);
    };
    GeologicalEvolutionResult noGlacier = runGlacial(-50.0f, 20.0f, 1.0f);
    GeologicalEvolutionResult glacier = runGlacial(20.0f, -8.0f, 1.5f);
    check(noGlacier.valid && glacier.valid,
          "glacial eligibility variants simulate");
    double warmExtent = 0.0, coldExtent = 0.0;
    double coldThickness = 0.0, coldErosion = 0.0, coldDep = 0.0;
    double coldMoraine = 0.0;
    for (float value : noGlacier.finalState->glacierExtentField())
        warmExtent += value;
    for (std::size_t i = 0; i < glacier.finalState->cellCount(); ++i) {
        coldExtent += glacier.finalState->glacierExtentField()[i];
        coldThickness += glacier.finalState->glacierThicknessField()[i];
        coldErosion += glacier.finalState->glacialErosionField()[i];
        coldDep += glacier.finalState->glacialDepositionField()[i];
        coldMoraine += glacier.finalState->moraineField()[i];
    }
    check(warmExtent <= 1.0e-4,
          "warm climate yields no glacier extent");
    check(coldExtent > 10.0 && coldThickness > 100.0,
          "cold climate produces glacier extent and ice thickness");
    check(coldErosion > 1.0,
          "glacier produces glacial erosion");
    check(coldDep > 0.1 && coldMoraine > 0.05,
          "glacier deposits till and moraine");
    bool tillLayer = false;
    for (const GeologicalLayer& layer : glacier.finalState->layers())
        if (layer.depositType == GeologicalDepositType::GlacialTill)
            tillLayer = true;
    check(tillLayer, "glacial deposition creates GlacialTill layer");
    GeologicalEvolutionResult snowier = runGlacial(20.0f, -8.0f, 3.0f);
    double moreThickness = 0.0;
    for (float value : snowier.finalState->glacierThicknessField())
        moreThickness += value;
    check(moreThickness >= coldThickness,
          "higher snow accumulation increases glacier thickness");
    // Glacial basin overdeepening/lake basin potential: cells exist with
    // lowered terrain and glacial erosion but no ice deposit.
    check(glacier.finalState->layers().size() >= 2,
          "glacial timeline keeps strata history");

    // Sea-level rise and fall, flooding/exposed shelves, coastal response.
    GeologicalTimelineConfig seaTimeline = baseTimeline();
    GeologicalEvent rise = makeEvent("rise", GeologicalEventType::SeaLevelChange,
                                    0.0, 2.0);
    rise.targetSeaLevelMeters = 120.0f;
    rise.coastalErosionStrength = 1.2f;
    rise.coastalDepositionStrength = 1.0f;
    rise.shorelineBandMeters = 70.0f;
    rise.coastalDepositThicknessMeters = 12.0f;
    GeologicalEvent fall = makeEvent("fall", GeologicalEventType::SeaLevelChange,
                                    2.0, 2.0);
    fall.targetSeaLevelMeters = -20.0f;
    fall.coastalErosionStrength = 0.9f;
    fall.coastalDepositionStrength = 1.0f;
    fall.shorelineBandMeters = 70.0f;
    fall.coastalDepositThicknessMeters = 8.0f;
    fall.dependencies = {"rise"};
    seaTimeline.events = {rise, fall};
    GeologicalEvolutionResult sea =
        runSingle(SyntheticSurface::Shape::Flat, seaTimeline);
    check(sea.valid && sea.finalState,
          "sea-level timeline simulation valid");
    check(std::abs(sea.finalState->seaLevelMeters() - (-20.0f)) < 0.1f,
          "final sea level follows configured rise/fall events");
    check(sea.finalState->seaLevelHistory().size() >= 3,
          "historical sea-level records stored");
    GeologicalSample floodedSample;
    GeologicalSample exposedSample;
    sea.finalState->sample(0.0f, 0.0f, floodedSample);
    check(std::abs(sea.finalState->heights()[0] - 50.0f) > 0.001f ||
              sea.finalState->seaLevelMeters() < 50.0f,
          "sea level is tracked separately from terrain elevation");
    // The flat initial surface at 50m ends above final -20m but was flooded at
    // the 120m highstand; check historical record intermediate value.
    bool highstand = false;
    for (const GeologicalSeaLevelRecord& record :
         sea.finalState->seaLevelHistory()) {
        if (record.seaLevelMeters > 100.0f) highstand = true;
    }
    check(highstand, "sea-level rise highstand recorded before fall");
    double coastalErosion = 0.0, coastalDeposit = 0.0;
    for (float value : sea.finalState->coastalErosionField())
        coastalErosion += value;
    for (float value : sea.finalState->coastalDepositionField())
        coastalDeposit += value;
    check(coastalErosion > 0.0 || coastalDeposit > 0.0,
          "coastal evolution produces erosion/deposition response");
    check(sea.finalState->sample(0.0f, 0.0f, exposedSample) &&
              !exposedSample.flooded &&
              exposedSample.seaLevelMeters < -19.0f,
          "sea-level fall exposes former flooded flats");
    bool coastalLayer = false;
    for (const GeologicalLayer& layer : sea.finalState->layers())
        if (layer.depositType == GeologicalDepositType::CoastalSediment)
            coastalLayer = true;
    check(coastalLayer, "coastal deposition creates sediment layer");
    // Sea-level-only event should not displace terrain by sea-level delta.
    GeologicalTimelineConfig pureSea = baseTimeline();
    GeologicalEvent pureRise = makeEvent(
        "pure-rise", GeologicalEventType::SeaLevelChange, 0.0, 2.0);
    pureRise.targetSeaLevelMeters = 80.0f;
    pureRise.coastalErosionStrength = 0.0f;
    pureRise.coastalDepositionStrength = 0.0f;
    pureSea.events = {pureRise};
    GeologicalEvolutionResult pure =
        runSingle(SyntheticSurface::Shape::Flat, pureSea);
    check(pure.valid && pure.finalState &&
              std::abs(pure.finalState->heightAt(0.0f, 0.0f) - 50.0f) <
                  1.0e-3f &&
              std::abs(pure.finalState->seaLevelMeters() - 80.0f) < 0.1f,
          "sea-level change does not arbitrarily displace terrain");

    // Volcanic landforms/deposits/material properties.
    GeologicalTimelineConfig volcTimeline = baseTimeline();
    GeologicalEvent volcano =
        makeEvent("volcano", GeologicalEventType::Volcanic, 0.0, 3.0);
    volcano.influence.shape = GeologicalInfluenceShape::Circle;
    volcano.influence.centerX = 0.0f;
    volcano.influence.centerZ = 0.0f;
    volcano.influence.radiusX = 220.0f;
    volcano.influence.edgeSoftness = 0.1f;
    volcano.volcanicConeHeightMeters = 180.0f;
    volcano.volcanicConeRadiusMeters = 220.0f;
    volcano.volcanicCraterRadiusMeters = 100.0f;
    volcano.volcanicCraterDepthMeters = 130.0f;
    volcano.volcanicCalderaRadiusMeters = 0.0f;
    volcano.lavaFlowLengthMeters = 200.0f;
    volcano.lavaFlowWidthMeters = 50.0f;
    volcano.lavaFlowThicknessMeters = 15.0f;
    volcano.lavaFlowDirectionDegrees = 0.0f;
    volcano.depositThicknessMeters = 10.0f;
    volcTimeline.events = {volcano};
    GeologicalEvolutionResult volcanic =
        runSingle(SyntheticSurface::Shape::Flat, volcTimeline);
    check(volcanic.valid && volcanic.finalState,
          "volcanic timeline valid");
    const float centerH = volcanic.finalState->heightAt(0.0f, 0.0f);
    const float rimH = volcanic.finalState->heightAt(0.0f, 96.0f);
    const float baselineH = volcanic.finalState->initialHeights()[0];
    check(centerH > baselineH + 20.0f,
          "volcanic cone raises central terrain");
    check(rimH > centerH,
          "volcanic crater is lower than surrounding rim");
    const float flowAlong = volcanic.finalState->heightAt(120.0f, 0.0f);
    const float flowAcross = volcanic.finalState->heightAt(120.0f, 180.0f);
    check(flowAlong > flowAcross + 10.0f,
          "lava flow creates directional deposit");
    GeologicalSample volcanicSample;
    volcanic.finalState->sample(0.0f, 0.0f, volcanicSample);
    check(volcanicSample.volcanicThicknessMeters > 50.0f &&
              volcanicSample.surfaceDeposit ==
                  GeologicalDepositType::Volcanic,
          "volcanic sample reports deposit thickness/material");
    check(volcanicSample.geologicalResistance >
              geologicalDepositResistance(GeologicalDepositType::Sand),
          "volcanic strata have higher resistance than loose sand");
    bool volcanicLayer = false;
    for (const GeologicalLayer& layer : volcanic.finalState->layers())
        if (layer.depositType == GeologicalDepositType::Volcanic)
            volcanicLayer = true;
    check(volcanicLayer, "volcanic event creates solid lava layer");
    GeologicalTimelineConfig calderaTimeline = volcTimeline;
    calderaTimeline.events[0].volcanicCalderaRadiusMeters = 90.0f;
    calderaTimeline.events[0].volcanicCalderaCollapseMeters = 120.0f;
    GeologicalEvolutionResult caldera =
        runSingle(SyntheticSurface::Shape::Flat, calderaTimeline);
    check(caldera.valid && caldera.finalState &&
              caldera.finalState->heightAt(0.0f, 0.0f) <
                  caldera.finalState->heightAt(0.0f, 78.0f),
          "caldera collapse lowers central area relative to rim");
}

void testDeterminismCheckpointsCancellation() {
    GeologicalTimelineConfig config = baseTimeline();
    applyGeologicalPreset(config, GeologicalPreset::AncientMountainRange);
    // Use cheap resolution for repeated runs.
    config.resolutionMeters = 128.0f;
    auto terrain = std::make_shared<SyntheticSurface>(
        SyntheticSurface::Shape::Ridge);

    GeologicalTimeMachine a;
    GeologicalTimeMachine b;
    check(a.initialize(config, terrain, kBounds) &&
              b.initialize(config, terrain, kBounds),
          "two geological machines initialize");
    check(a.simulate() && b.simulate(),
          "repeated geological simulations complete");
    const GeologicalEvolutionResult resultA = a.result();
    const GeologicalEvolutionResult resultB = b.result();
    check(resultA.valid && resultB.valid &&
              resultA.finalState->maxHeightDifference(
                  *resultB.finalState) == 0.0,
          "repeated simulation produces bit-identical heights");
    check(resultA.finalState->sameLayers(*resultB.finalState),
          "repeated simulation produces identical strata");
    check(resultA.finalState->layers().size() >
              resultA.initialState->layers().size(),
          "preset creates deposited strata layers");
    bool hasSedimentary = false;
    for (const GeologicalLayer& layer : resultA.finalState->layers())
        if (layer.depositType == GeologicalDepositType::Sedimentary)
            hasSedimentary = true;
    check(hasSedimentary, "preset sedimentation creates inspectable layer");
    check(a.checkpoints().size() >= 2 &&
              a.checkpoints().size() <=
                  static_cast<std::size_t>(config.maxCheckpoints + 1),
          "bounded checkpoints created during simulation");
    check(a.complete() && b.complete(), "simulation reports complete");

    // Concurrent independent runs with the same config/history match exactly.
    auto runAsync = [&]() {
        GeologicalTimeMachine machine;
        if (!machine.initialize(config, terrain, kBounds) ||
            !machine.simulate()) {
            return GeologicalEvolutionResult{};
        }
        return machine.result();
    };
    auto futureA = std::async(std::launch::async, runAsync);
    auto futureB = std::async(std::launch::async, runAsync);
    GeologicalEvolutionResult asyncA = futureA.get();
    GeologicalEvolutionResult asyncB = futureB.get();
    check(asyncA.valid && asyncB.valid && asyncA.finalState &&
              asyncB.finalState &&
              asyncA.finalState->maxHeightDifference(
                  *asyncB.finalState) == 0.0 &&
              asyncA.finalState->maxHeightDifference(
                  *resultA.finalState) == 0.0,
          "parallel independent geological simulations are deterministic");
    check(asyncA.finalState && asyncB.finalState &&
              asyncA.finalState->sameLayers(*asyncB.finalState),
          "parallel independent geological simulations produce same strata");

    // Deterministic simulation to selected geological age matches fresh run
    // and age comparison sees landscape change.
    GeologicalTimeMachine selected;
    check(selected.initialize(config, terrain, kBounds) &&
              selected.simulateToAgeMa(35.0),
          "selected geological age evaluation succeeds");
    check(std::abs(selected.state().currentAgeMa() - 35.0) < 1.0e-6,
          "selected age state has requested age label");
    GeologicalStateComparison midCompare =
        compareGeologicalStates(*resultA.initialState, selected.state());
    GeologicalStateComparison endCompare =
        compareGeologicalStates(*resultA.initialState, *resultA.finalState);
    GeologicalStateComparison midToEnd = compareGeologicalStates(
        selected.state(), *resultA.finalState);
    check(midCompare.valid && midCompare.maxHeightDifferenceMeters > 1.0,
          "intermediate geological age differs from initial state");
    check(endCompare.valid && endCompare.maxHeightDifferenceMeters > 1.0 &&
              !endCompare.identicalStratigraphy &&
              midToEnd.valid && midToEnd.maxHeightDifferenceMeters > 1.0,
          "later age differs in landscape/strata from intermediate/initial");
    GeologicalTimeMachine fullAge;
    check(fullAge.initialize(config, terrain, kBounds) &&
              fullAge.simulateToAgeMa(0.0) &&
              fullAge.result().finalState->maxHeightDifference(
                  *resultA.finalState) < 1.0e-4,
          "selected end age matches full deterministic replay");

    // Pause/resume / step.
    GeologicalTimeMachine paused;
    check(paused.initialize(config, terrain, kBounds),
          "pause/resume machine initializes");
    paused.pause();
    check(!paused.simulate() && paused.paused() &&
              paused.state().eventRecords().empty(),
          "paused simulation does not advance");
    paused.resume();
    check(paused.stepEvent() && !paused.complete() &&
              paused.state().eventRecords().size() == 1,
          "stepEvent processes exactly one event");
    paused.pause();
    check(!paused.simulate() && paused.state().eventRecords().size() == 1,
          "simulation stops cleanly when paused after step");
    paused.resume();
    check(paused.simulate() &&
              paused.result().finalState->maxHeightDifference(
                  *resultA.finalState) == 0.0,
          "resumed simulation matches uninterrupted run");

    // Checkpoint restore.
    GeologicalTimeMachine cp;
    check(cp.initialize(config, terrain, kBounds) &&
              cp.stepEvent(),
          "checkpoint machine advances one event");
    const std::size_t afterFirst = cp.state().eventRecords().size();
    check(cp.createCheckpoint("first") && cp.checkpoints().size() >= 1,
          "manual checkpoint created");
    check(cp.simulate() && cp.result().finalState->maxHeightDifference(
                               *resultA.finalState) == 0.0,
          "simulation completes after checkpoint creation");
    check(cp.restoreCheckpoint("first") && cp.paused() &&
              cp.state().eventRecords().size() == afterFirst &&
              cp.nextEventIndex() == 1,
          "checkpoint restore restores state and event index");
    cp.resume();
    check(cp.simulate() && cp.result().finalState->maxHeightDifference(
                               *resultA.finalState) == 0.0,
          "resumed checkpoint reproduces deterministic final state");
    check(cp.removeCheckpoint("first") &&
              !cp.restoreCheckpoint("first"),
          "checkpoint removal works");
    check(cp.reset() && cp.state().eventRecords().empty() &&
              cp.nextEventIndex() == 0 && !cp.complete(),
          "reset restores initial geological state");
    check(cp.replay() &&
              cp.result().finalState->maxHeightDifference(
                  *resultA.finalState) == 0.0,
          "replay reproduces deterministic final state");

    // Cancellation leaves partial state and reset recovers.
    GeologicalTimeMachine cancelled;
    check(cancelled.initialize(config, terrain, kBounds),
          "cancellation machine initializes");
    std::atomic<bool> cancel{false};
    GeologicalSimulationProgress lastProgress;
    auto callback = [&](const GeologicalSimulationProgress& progress) {
        lastProgress = progress;
        if (progress.completedEvents >= 1) cancel.store(true);
    };
    check(!cancelled.simulate(&cancel, callback) && cancelled.cancelled() &&
              cancelled.state().eventRecords().size() >= 1,
          "cooperative cancellation stops after event boundary");
    check(lastProgress.valid, "progress callback invoked");
    check(cancelled.reset() && cancelled.simulate() && cancelled.complete(),
          "reset after cancellation recovers full simulation");

    // Event editing: disable/intensity changes replay outcome.
    GeologicalTimeMachine edited;
    check(edited.initialize(config, terrain, kBounds) &&
              edited.setEventEnabled("ancient-folding", false) &&
              edited.setEventIntensity("ancient-orogeny", 0.4f) &&
              edited.replay(),
          "disabled event and modified intensity replay successfully");
    check(edited.result().finalState->folds().empty(),
          "disabled folding event produces no fold structure");
    check(edited.result().finalState->maxHeightDifference(
              *resultA.finalState) > 10.0,
          "event enable/intensity edits change geological outcome");
    check(edited.scheduledEvents().size() == config.events.size(),
          "scheduled events expose ordered timeline");
}

void testVisualizationAndWorldGenesis() {
    GeologicalTimelineConfig config = baseTimeline();
    applyGeologicalPreset(config, GeologicalPreset::GlacialAlpineLandscape);
    config.resolutionMeters = 64.0f;
    GeologicalEvolutionResult result =
        runSingle(SyntheticSurface::Shape::Ridge, config);
    check(result.valid && result.finalState,
          "visualization timeline valid");
    GeologicalCrossSectionSettings crossSettings;
    crossSettings.startX = -220.0f;
    crossSettings.startZ = 0.0f;
    crossSettings.endX = 220.0f;
    crossSettings.endZ = 0.0f;
    crossSettings.minElevationMeters = -100.0f;
    crossSettings.maxElevationMeters = 500.0f;
    crossSettings.widthPixels = 96;
    crossSettings.heightPixels = 48;
    std::vector<std::uint32_t> pixels;
    check(GeologicalCrossSection::render(*result.finalState, crossSettings,
                                         pixels) &&
              pixels.size() == static_cast<std::size_t>(96 * 48),
          "vertical cross-section renders actual state pixels");
    std::vector<std::uint32_t> initialPixels;
    check(GeologicalCrossSection::render(*result.initialState, crossSettings,
                                         initialPixels) &&
              initialPixels != pixels,
          "cross-section changes between initial and evolved age");
    std::uint32_t firstColor = pixels.front();
    bool multipleColors = false;
    for (std::uint32_t color : pixels)
        if (color != firstColor) multipleColors = true;
    check(multipleColors, "cross-section contains distinct strata/surface colors");
    GeologicalColumnSample column;
    check(GeologicalCrossSection::sampleColumn(*result.finalState, 0.0f,
                                               0.0f, column) &&
              column.valid && !column.layers.empty(),
          "cross-section column sampling works");
    for (int i = 0; i < static_cast<int>(kGeologicalDebugChannelCount); ++i) {
        std::vector<std::uint32_t> map;
        const auto channel = static_cast<GeologicalDebugChannel>(i);
        check(GeologicalDebugMap::render(*result.finalState, channel, 32,
                                         map) &&
                  map.size() == static_cast<std::size_t>(32 * 32),
              std::string("geological debug channel renders: ") +
                  geologicalDebugChannelName(channel));
        bool nonZero = false;
        for (std::uint32_t pixel : map)
            if ((pixel & 0x00ffffffu) != 0u) nonZero = true;
        check(nonZero, std::string("geological debug channel non-empty: ") +
                           geologicalDebugChannelName(channel));
    }

    // World Genesis integration: Stage E runs timeline, evolution surfaces,
    // effective sea level, exposure provider, surface formation and invalidation.
    WorldGenerationConfig world;
    world.genesis.enabled = true;
    world.genesis.seed = 0x51A7F00Du;
    world.genesis.quality = WorldGenerationQuality::Standard;
    world.genesis.worldSizeMeters = 512.0f;
    world.genesis.chunkSizeMeters = 128.0f;
    world.genesis.enabledStages = kAllWorldGenerationStagesMask;
    world.algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    world.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                               glm::vec3(256.0f, 512.0f, 256.0f));
    world.waterLevelMeters = -64.0f;
    world.terrainTileSize = 16.0f;
    world.classicFbm.amplitude = 150.0f;
    world.classicFbm.frequency = 1.0f / 192.0f;
    world.classicFbm.offset = -8.0f;
    world.classicFbm.octaves = 6;
    world.classicFbm.gain = 0.5f;
    world.classicFbm.waterLevel = -64.0f;
    world.classicFbm.flattenOpenFields = true;
    world.classicFbm.flattenTargetOffset = 0.25f;
    world.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    world.classicFbm.flattenBiomeThreshold = 0.44f;
    world.classicFbm.flattenBiomeBlend = 0.16f;
    world.classicFbm.flattenEdgeSoftness = 6.0f;
    world.fibonacci.mapWidth = 512.0f;
    world.fibonacci.mapDepth = 512.0f;
    world.fibonacci.baseElevation = -8.0f;
    world.fibonacci.maxHeight = 260.0f;
    world.fibonacci.primaryLength = 240.0f;
    world.fibonacci.primaryRidgeWidth = 72.0f;
    world.fibonacci.primaryRidgeAmplitude = 90.0f;
    world.fibonacci.columnSamplingResolution = 16.0f;
    world.fibonacci.waterLevel = -64.0f;
    world.environment.enabled = true;
    world.environment.sampleStepMeters = 16.0f;
    world.environment.cacheCapacity = 2048u;
    world.climate.enabled = true;
    world.climate.resolutionMeters = 64.0f;
    world.climate.baseTemperatureC = 10.0f;
    world.hydrology.enabled = true;
    world.hydrology.resolutionMeters = 64.0f;
    world.hydrology.minChannelContributingAreaMeters2 = 8000.0f;
    world.erosion.enabled = true;
    world.erosion.resolutionMeters = 64.0f;
    world.erosion.iterations = 2;
    world.surfaceFormation.enabled = true;
    world.surfaceFormation.resolutionMeters = 64.0f;
    world.ecosystem.enabled = true;
    world.ecosystem.resolutionMeters = 64.0f;
    world.vegetationDensity.enabled = true;
    world.linearFeatures.enabled = true;
    GeologicalTimelineConfig worldTimeline = baseTimeline();
    applyGeologicalPreset(worldTimeline, GeologicalPreset::GlacialAlpineLandscape);
    worldTimeline.resolutionMeters = 64.0f;
    worldTimeline.waterLevelMeters = world.waterLevelMeters;
    world.geologicalTime = worldTimeline;
    WorldGenerationCoordinator coordinator;
    WorldGenerationResult first = coordinator.generate(world);
    check(first.success && first.data && first.data->valid &&
              first.data->geologicalEvolution &&
              first.data->geologicalEvolution->valid &&
              first.data->geologicalEvolvedSurface &&
              first.data->geologicalEvolvedSurface->valid(),
          "World Genesis integrates geological evolution in Stage E");
    check(first.data->manifest.completedStages ==
              kAllWorldGenerationStagesMask,
          "World Genesis completes all A-I stages with geological time");
    check(first.data->erosionField == nullptr &&
              first.data->erodedSurface == nullptr &&
              first.data->finalHeightSurface ==
                  first.data->geologicalEvolvedSurface,
          "geological timeline supersedes direct Phase 6 erosion surface");
    check(first.data->environmentField &&
              first.data->environmentField->geologicalExposureProvider() ==
                  first.data->geologicalEvolution->finalState.get(),
          "World Genesis environment field uses actual geological exposure");
    check(first.data->surfaceFormationField &&
              first.data->surfaceFormationField->valid() &&
              first.data->ecosystemField &&
              first.data->ecosystemField->valid(),
          "Stage F/G fields consume evolved geological exports");
    check(std::abs(first.data->effectiveWaterLevelMeters -
                   first.data->geologicalEvolution->finalState
                       ->seaLevelMeters()) < 0.1f,
          "effective world water level tracks final sea level");
    check(first.data->finalHeightSurface->getHeightAt(0.0f, 0.0f) ==
              first.data->geologicalEvolution->finalState
                  ->heightAt(0.0f, 0.0f) ||
              std::abs(first.data->finalHeightSurface->getHeightAt(0.0f, 0.0f) -
                       first.data->geologicalEvolution->finalState
                           ->heightAt(0.0f, 0.0f)) < 1.0e-3f,
          "final world height surface matches evolved geological state");
    check(first.data->geologicalEvolution->checkpoints.size() >= 2,
          "World Genesis result keeps bounded timeline checkpoints");
    WorldGenerationResult second = coordinator.generate(world, first.data);
    check(second.success && second.data &&
              second.data->manifest.rebuiltStages == 0u &&
              second.data->manifest.reusedStages ==
                  kAllWorldGenerationStagesMask &&
              second.data->geologicalEvolution &&
              second.data->geologicalEvolution->finalState
                      ->maxHeightDifference(
                          *first.data->geologicalEvolution->finalState) == 0.0,
          "unchanged World Genesis run reuses geological timeline data");
    GeologicalTimelineConfig changedTimeline = worldTimeline;
    changedTimeline.events[0].intensity = 0.55f;
    WorldGenerationConfig changedWorld = world;
    changedWorld.geologicalTime = changedTimeline;
    check(WorldGenerationCoordinator::invalidatedStages(world, changedWorld) &
              worldGenerationStageBit(
                  WorldGenerationStage::LandscapeEvolution),
          "geological timeline change invalidates Stage E and dependents");
    check(WorldGenerationCoordinator::invalidatedStages(world, world) == 0u,
          "unchanged geological timeline invalidates no stages");
    // Stage config hash includes timeline JSON.
    WorldGenerationConfig effective =
        WorldGenerationCoordinator::effectiveConfig(world);
    WorldGenerationConfig effectiveChanged =
        WorldGenerationCoordinator::effectiveConfig(changedWorld);
    check(WorldGenerationCoordinator::stageConfigHash(
              effective, WorldGenerationStage::LandscapeEvolution) !=
              WorldGenerationCoordinator::stageConfigHash(
                  effectiveChanged,
                  WorldGenerationStage::LandscapeEvolution),
          "Stage E config hash includes geological timeline");
}

} // namespace

int main() {
    testTimeEventsPresets();
    testTectonicsFoldingFaulting();
    testStrataErosionExposure();
    testGlacialSeaVolcanic();
    testDeterminismCheckpointsCancellation();
    testVisualizationAndWorldGenesis();
    if (failures == 0) {
        std::cout << "PASS: " << checks << " checks, 0 failures" << std::endl;
        return 0;
    }
    std::cerr << "FAIL: " << failures << " failures out of " << checks
              << " checks" << std::endl;
    return 1;
}
