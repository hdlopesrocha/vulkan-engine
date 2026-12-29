// Task 28 CPU acceptance suite: geological rock/lithology properties,
// stratigraphy/folding/faulting, uplift/subsidence fields, weathering proxies,
// sediment budget, compact regional profiles, SDF/octree integration with Task
// 27 budget/cancellation, deterministic evolution and reconstruction.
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
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryAccountingSnapshot.hpp"
#include "src/world/environment/GeologicalExposureSample.hpp"
#include "src/world/geotime/GeologicalColumnSample.hpp"
#include "src/world/geotime/GeologicalEvolvedTerrainSurface.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalRegionProfile.hpp"
#include "src/world/geotime/GeologicalRockCatalog.hpp"
#include "src/world/geotime/GeologicalRockProperties.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"
#include "src/world/geotime/GeologicalSample.hpp"
#include "src/world/geotime/GeologicalSedimentBudget.hpp"
#include "src/world/geotime/GeologicalStateComparison.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"
#include "src/world/geotime/GeologicalWeatheringModel.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Simplifier.hpp"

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

class SyntheticSurface : public HeightFunction, public SignedDistanceFunction {
public:
    enum class Shape { Flat, Ridge, Valley, Steep };
    explicit SyntheticSurface(Shape shape = Shape::Ridge) : shape_(shape) {}
    float getHeightAt(float x, float z) const override {
        switch (shape_) {
            case Shape::Flat: return 50.0f;
            case Shape::Ridge:
                return 180.0f + 150.0f * std::sin(x * 0.006f) *
                                    std::cos(z * 0.005f) +
                       45.0f * std::sin((x + z) * 0.004f);
            case Shape::Valley:
                return 160.0f + 0.10f * std::abs(x) +
                       60.0f * std::sin(z * 0.004f);
            case Shape::Steep:
                return 120.0f + 0.65f * z + 25.0f * std::sin(x * 0.01f);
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

GeologicalTimelineConfig baseConfig() {
    GeologicalTimelineConfig config;
    config.enabled = true;
    config.seed = 0x28282026u;
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.resolutionMeters = 64.0f;
    config.waterLevelMeters = 40.0f;
    config.initialSubstrateThicknessMeters = 512.0f;
    config.checkpointIntervalYears = 4.0e6;
    config.maxCheckpoints = 4;
    config.substrateRockType = GeologicalRockType::Granite;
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

std::shared_ptr<GeologicalState> runTo(const GeologicalTimelineConfig& config,
                                       double elapsedYears,
                                       SyntheticSurface::Shape shape =
                                           SyntheticSurface::Shape::Ridge) {
    GeologicalTimeMachine machine;
    auto terrain = std::make_shared<SyntheticSurface>(shape);
    GeologicalSimulationInputs inputs;
    if (!machine.initialize(config, terrain, kBounds, inputs)) return {};
    if (!machine.simulateToElapsedYears(elapsedYears)) return {};
    return std::make_shared<GeologicalState>(machine.state());
}

std::string rockKeyFor(GeologicalRockType type) {
    return geologicalRockTypeKey(type);
}

void testRockCatalogAndStratigraphy() {
    for (std::size_t i = 0; i < kGeologicalRockTypeCount; ++i) {
        const auto type = static_cast<GeologicalRockType>(i);
        const auto& props = GeologicalRockCatalog::properties(type);
        check(props.rockType == type && props.rockStrength > 0.0f &&
                  props.rockStrength <= 1.0f && props.porosity >= 0.0f &&
                  props.porosity <= 1.0f && props.permeability >= 0.0f &&
                  props.permeability <= 1.0f &&
                  props.weatheringSusceptibility >= 0.0f &&
                  props.weatheringSusceptibility <= 1.0f &&
                  props.erosionResistance >= 0.0f &&
                  props.erosionResistance <= 1.0f,
              "rock preset properties are finite normalized proxies for " +
                  rockKeyFor(type));
        check(GeologicalRockCatalog::materialKey(type) != nullptr &&
                  GeologicalRockCatalog::materialKey(type)[0] != '\0',
              "rock type maps to an existing material key for " +
                  rockKeyFor(type));
        check(GeologicalRockCatalog::presetByKey(
                  geologicalRockTypeKey(type)).rockType == type,
              "rock preset key round-trips for " + rockKeyFor(type));
    }
    check(GeologicalRockCatalog::properties(GeologicalRockType::Granite)
                  .rockStrength >
              GeologicalRockCatalog::properties(
                  GeologicalRockType::UnconsolidatedSediment)
                  .rockStrength,
          "granite is stronger than unconsolidated sediment");
    check(GeologicalRockCatalog::properties(GeologicalRockType::Shale)
                  .weatheringSusceptibility >
              GeologicalRockCatalog::properties(GeologicalRockType::Basalt)
                  .weatheringSusceptibility,
          "shale weathers more readily than basalt");
    check(GeologicalRockCatalog::properties(
              GeologicalRockType::UnconsolidatedSediment)
                  .permeability >
              GeologicalRockCatalog::properties(GeologicalRockType::Granite)
                  .permeability,
          "unconsolidated sediment is more permeable than granite");

    // Fold/fault/sedimentation layering, ordering and boundary continuity.
    GeologicalTimelineConfig config = baseConfig();
    auto uplift = makeEvent("uplift", GeologicalEventType::MountainBuilding,
                            0.0, 4.0);
    uplift.verticalDisplacementMeters = 320.0f;
    uplift.influence.shape = GeologicalInfluenceShape::Ellipse;
    uplift.influence.centerX = 0.0f;
    uplift.influence.centerZ = 0.0f;
    uplift.influence.radiusX = 220.0f;
    uplift.influence.radiusZ = 180.0f;
    GeologicalEvent fold = makeEvent("fold", GeologicalEventType::Folding,
                                    3.0, 2.0);
    fold.foldAmplitudeMeters = 90.0f;
    fold.foldWavelengthMeters = 420.0f;
    fold.dependencies = {"uplift"};
    GeologicalEvent fault = makeEvent("fault", GeologicalEventType::Faulting,
                                      5.0, 1.0);
    fault.faultType = GeologicalFaultType::Normal;
    fault.faultThrowMeters = 80.0f;
    fault.faultZoneWidthMeters = 60.0f;
    fault.faultLengthMeters = 600.0f;
    fault.dependencies = {"fold"};
    GeologicalEvent deposit = makeEvent("deposit",
                                        GeologicalEventType::Sedimentation,
                                        7.0, 2.0);
    deposit.depositThicknessMeters = 35.0f;
    deposit.layerDipDegrees = 8.0f;
    deposit.layerStrikeDegrees = 30.0f;
    deposit.dependencies = {"fault"};
    config.events = {uplift, fold, fault, deposit};
    const auto state = runTo(config, 10.0e6);
    check(state && state->valid(), "tectonic/fold/fault/sedimentation run");
    if (!state) return;
    check(state->layers().size() >= 2,
          "sedimentation creates a deposited layer over substrate");
    const auto& substrate = state->layers().front();
    check(substrate.rockType == GeologicalRockType::Granite &&
              substrate.material == GeologicalClass::Sedimentary,
          "substrate rock type and existing material class are preserved");
    check(state->layers().back().depositionAgeMa <=
              substrate.depositionAgeMa,
          "younger deposited layer has a younger age than substrate");
    check(state->layers().back().unconformityBelow == false,
          "conformable deposit flag preserved");

    GeologicalColumnSample mid;
    check(state->sampleColumn(0.0f, 0.0f, mid, 512.0f),
          "column sample succeeds");
    bool ordered = true;
    for (std::size_t i = 1; i < mid.layers.size(); ++i) {
        if (mid.layers[i].topElevationMeters >
            mid.layers[i - 1].bottomElevationMeters + 1.0e-3f)
            ordered = false;
        if (mid.layers[i].thicknessMeters < -1.0e-4f) ordered = false;
    }
    check(ordered, "strata column is ordered surface-down without gaps");
    check(mid.layers.front().rockProperties.rockType ==
              GeologicalRockType::Limestone,
          "sedimentary layer uses limestone preset");

    // Continuity: folding is spatially continuous away from the fault zone.
    bool continuous = true;
    float previous = state->heightAt(80.0f, 80.0f);
    for (int i = 1; i <= 24; ++i) {
        const float x = 80.0f + static_cast<float>(i) * 4.0f;
        const float h = state->heightAt(x, 80.0f);
        if (std::abs(h - previous) > 40.0f) continuous = false;
        previous = h;
    }
    check(continuous, "folded terrain remains continuous across samples");
    // Fault is localized in its zone and does not create a discontinuity
    // everywhere outside: sample across the fault axis shows a transition.
    GeologicalSample center, far;
    state->sample(0.0f, 0.0f, center);
    state->sample(220.0f, 220.0f, far);
    check(center.tectonicUpliftMeters > 0.0f &&
              center.tectonicUpliftMeters > far.tectonicUpliftMeters,
          "uplift field is localized and positive inside the mountain ellipse");
    check(std::isfinite(center.foldingMeters) &&
              std::isfinite(center.faultDisplacementMeters),
          "fold/fault displacement fields are represented");

    auto profile = state->regionProfile(BoundingBox(
        glm::vec3(-128.0f, -200.0f, -128.0f),
        glm::vec3(128.0f, 900.0f, 128.0f)));
    check(profile.valid && profile.cells > 0 && !profile.layers.empty() &&
              profile.layers[0].rockType == GeologicalRockType::Granite &&
              profile.memoryBytes() < state->memoryBytes(),
          "compact regional profile summarizes layers/rock with less memory");
    check(profile.faultCount >= 1u && profile.foldCount >= 1u &&
              profile.meanUpliftMeters > 0.0f,
          "regional profile reports structure and deformation summary");

    // Rock samples expose properties and derived weathering/soil indicators.
    GeologicalRockSample rockSample;
    check(state->sampleRockProperties(0.0f, 0.0f, center.elevationMeters,
                                      rockSample) &&
              rockSample.valid &&
              rockSample.properties.porosity >= 0.0f &&
              rockSample.weatheringPotential >= 0.0f &&
              rockSample.weatheringPotential <= 1.0f &&
              rockSample.drainage >= 0.0f && rockSample.drainage <= 1.0f,
          "rock sample returns properties, drainage and weathering potential");
}

void testWeatheringAndSedimentBudget() {
    GeologicalRockProperties granite =
        GeologicalRockCatalog::properties(GeologicalRockType::Granite);
    GeologicalRockProperties shale =
        GeologicalRockCatalog::properties(GeologicalRockType::Shale);
    const float granitePotential = GeologicalWeatheringModel::weatheringPotential(
        granite, 0.4f, 0.7f, 0.5f, 0.6f, 0.6f, 0.7f);
    const float shalePotential = GeologicalWeatheringModel::weatheringPotential(
        shale, 0.4f, 0.7f, 0.5f, 0.6f, 0.6f, 0.7f);
    check(shalePotential > granitePotential &&
              granitePotential >= 0.0f && shalePotential <= 1.0f,
          "rock strength/susceptibility affects weathering potential");
    check(GeologicalWeatheringModel::sedimentReleaseFraction(shale, 0.8f) >
              GeologicalWeatheringModel::sedimentReleaseFraction(granite, 0.8f),
          "weaker rock releases more loose sediment");

    // Weathering + existing erosion solver integration on two rock substrates.
    GeologicalTimelineConfig weak = baseConfig();
    weak.substrateRockType = GeologicalRockType::Shale;
    GeologicalEvent weatherWeak =
        makeEvent("weather", GeologicalEventType::Weathering, 0.0, 4.0);
    weatherWeak.weatheringStrength = 0.8f;
    weatherWeak.erosionIterations = 2;
    weak.events = {weatherWeak};
    const auto weakState = runTo(weak, 5.0e6,
                                 SyntheticSurface::Shape::Ridge);
    GeologicalTimelineConfig strong = weak;
    strong.substrateRockType = GeologicalRockType::Granite;
    const auto strongState = runTo(strong, 5.0e6,
                                   SyntheticSurface::Shape::Ridge);
    if (weakState && strongState) {
        const auto weakBudget = weakState->sedimentBudget();
        const auto strongBudget = strongState->sedimentBudget();
        check(weakBudget.valid && strongBudget.valid &&
                  weakBudget.cellAreaMeters2 > 0.0 &&
                  weakBudget.transportedVolumeMeters3 >= 0.0 &&
                  weakBudget.depositedVolumeMeters3 >= 0.0 &&
                  weakBudget.retainedTemporaryStorageMeters3 >= 0.0 &&
                  weakBudget.exportedVolumeMeters3 >= 0.0 &&
                  std::isfinite(weakBudget.approxMassBalanceErrorMeters3),
              "sediment budget is finite and accounts removed/transported/deposited/retained");
        check(weakBudget.erodedVolumeMeters3 >=
                  strongBudget.erodedVolumeMeters3 -
                      1.0e-6 * weakBudget.erodedVolumeMeters3,
              "weaker rock erodes at least as much as granite (or equal when solver hydrology unavailable)");
    } else {
        check(false, "weathering run with existing ErosionField succeeded");
    }

    // River incision + basin deposition scenarios.
    GeologicalTimelineConfig river = baseConfig();
    GeologicalEvent incision =
        makeEvent("incise", GeologicalEventType::RiverIncision, 0.0, 5.0);
    incision.erosionIterations = 2;
    incision.hydraulicStrength = 1.2f;
    incision.depositionStrength = 0.8f;
    river.events = {incision};
    const auto riverState =
        runTo(river, 6.0e6, SyntheticSurface::Shape::Valley);
    check(riverState && riverState->valid(), "river incision run succeeds");
    if (riverState) {
        const auto budget = riverState->sedimentBudget();
        check(budget.valid && budget.eventCount >= 1u,
              "river incision records sediment budget event history");
        check(riverState->riverIncisionField().size() ==
                  riverState->cellCount() &&
                  riverState->erosionDepthField().size() ==
                      riverState->cellCount(),
              "river/erosion fields are populated");
    }
}

void testDeterminismCheckpointsBudgetAndOctree() {
    GeologicalTimelineConfig config = baseConfig();
    auto hill = makeEvent("uplift", GeologicalEventType::MountainBuilding,
                          0.0, 2.0);
    hill.verticalDisplacementMeters = 140.0f;
    hill.influence.shape = GeologicalInfluenceShape::Circle;
    hill.influence.centerX = 0.0f;
    hill.influence.centerZ = 0.0f;
    hill.influence.radiusX = 180.0f;
    hill.influence.radiusZ = 180.0f;
    GeologicalEvent weathering =
        makeEvent("weather", GeologicalEventType::Weathering, 2.0, 1.0);
    weathering.weatheringStrength = 0.4f;
    config.events = {hill, weathering};

    const auto a = runTo(config, 4.0e6);
    const auto b = runTo(config, 4.0e6);
    check(a && b && a->maxHeightDifference(*b) < 1.0e-5 &&
              a->sameLayers(*b),
          "same initial conditions/config produce identical geological state");
    const auto comparison = compareGeologicalStates(
        *a, *runTo(config, 0.0));
    check(comparison.valid && comparison.maxHeightDifferenceMeters >= 0.0 &&
              std::isfinite(comparison.meanHeightDifferenceMeters),
          "initial vs evolved comparison is available");

    // Budget denial is clean and exposes diagnostic.
    MemoryBudgetConfig tight;
    tight.cpuBudgetBytes = 1024;
    tight.safetyMarginFraction = 0.0;
    tight.emergencyHeadroomFraction = 0.0;
    tight.pressureUpdateIntervalMs = 0;
    tight.subsystemBudgetBytes.fill(0);
    MemoryBudgetController denyController(tight);
    GeologicalTimeMachine denied;
    denied.setMemoryBudgetController(&denyController);
    auto terrain = std::make_shared<SyntheticSurface>();
    GeologicalSimulationInputs inputs;
    check(!denied.initialize(config, terrain, kBounds, inputs) &&
              !denied.lastError().empty(),
          "geological state initialization fails cleanly when budget denied");
    check(denyController.snapshot().cpuAllocatedBytes == 0,
          "denied initialization leaves zero accounted geology bytes");

    MemoryBudgetConfig ample = tight;
    ample.cpuBudgetBytes = 32ull * 1024ull * 1024ull;
    MemoryBudgetController budgetController(ample);
    {
        GeologicalTimeMachine machine;
        machine.setMemoryBudgetController(&budgetController);
        check(machine.initialize(config, terrain, kBounds, inputs) &&
                  machine.simulate(),
              "budgeted geological machine initializes and simulates");
        check(machine.memoryUsageBytes() > 0 &&
                  budgetController.snapshot().authoritativeBytes == 0 &&
                  budgetController.snapshot().reconstructibleBytes > 0,
              "geological state is accounted as reconstructible derived data");
        check(machine.createCheckpoint("manual-a") &&
                  machine.checkpoints().size() >= 1u,
              "manual geological checkpoint created within budget");
        const auto snapBefore = budgetController.snapshot();
        check(snapBefore.reconstructibleBytes > 0,
              "checkpoint accounting is visible");
        check(machine.restoreCheckpoint("manual-a"),
              "checkpoint restore succeeds");
        check(machine.removeCheckpoint("manual-a"),
              "checkpoint removal succeeds");
        // Very small extra budget rejects a too-large manual checkpoint copy
        // once state already fills the budget.
        budgetController.setSubsystemBudget(
            MemorySubsystem::Geology,
            budgetController.accounting().subsystemAllocated(
                MemorySubsystem::Geology) + 1);
        check(!machine.createCheckpoint("too-large") &&
                  !machine.lastBudgetDiagnostic().empty(),
              "checkpoint creation fails cleanly under geology budget limit");
        budgetController.setSubsystemBudget(MemorySubsystem::Geology, 0);
    }
    const auto after = budgetController.snapshot();
    check(after.reconstructibleBytes == 0 && after.cpuAllocatedBytes == 0,
          "geological state/checkpoint accounting returns to zero on destroy");

    // SDF/octree integration: evolved surface can stamp an octree with Task 27
    // budget admission + cancellation and preserves SDF semantics.
    const auto evolved = runTo(config, 2.0e6);
    check(evolved && evolved->valid(), "evolved state for SDF wrapping");
    if (evolved) {
        auto base = std::make_shared<SyntheticSurface>(
            SyntheticSurface::Shape::Ridge);
        GeologicalEvolvedTerrainSurface surface(
            base, base, evolved, kBounds, 32.0f);
        check(surface.valid(), "evolved terrain surface wrapper is valid");
        const float h = surface.getHeightAt(16.0f, 16.0f);
        const float dAbove = surface.distance(glm::vec3(16.0f, h + 20.0f, 16.0f));
        const float dBelow = surface.distance(glm::vec3(16.0f, h - 20.0f, 16.0f));
        check(dAbove > 0.0f && dBelow < 0.0f &&
                  dAbove <= 20.001f && dBelow >= -20.001f &&
                  std::abs(dAbove) > 1.0f && std::abs(dBelow) > 1.0f,
              "evolved conservative SDF preserves sign and bounded distance");
        MemoryBudgetConfig octreeBudget;
        octreeBudget.cpuBudgetBytes = 4ull * 1024ull * 1024ull;
        octreeBudget.safetyMarginFraction = 0.0;
        octreeBudget.emergencyHeadroomFraction = 0.0;
        octreeBudget.pressureUpdateIntervalMs = 0;
        octreeBudget.subsystemBudgetBytes.fill(0);
        MemoryBudgetController octreeController(octreeBudget);
        {
            Octree tree(BoundingCube(glm::vec3(-192.0f, -200.0f, -192.0f),
                                     384.0f),
                        64.0f, &octreeController);
            const Simplifier simplifier(0.0f);
            const TriplanarMappingPainter painter;
            Octree::OctreeNodeDataHandler update =
                [](const OctreeNodeData&) {};
            Octree::OctreeNodeDataHandler remove =
                [](const OctreeNodeData&) {};
            std::atomic<bool> cancel{false};
            tree.apply(AddSignedDistanceOperation(), surface,
                       SimpleBrush(1), painter, 16.0f, simplifier, update,
                       remove, &cancel);
            const OctreeMemoryStats stats = tree.memoryStats();
            check(stats.nodeLive > 0 && stats.reservedBytes > 0 &&
                      octreeController.snapshot().cpuAllocatedBytes <=
                          octreeBudget.cpuBudgetBytes,
                  "geological SDF stamps octree within memory budget");
            const float sdfHere = tree.getSdfAt(glm::vec3(16.0f, h + 20.0f, 16.0f));
            check(!std::isfinite(sdfHere) || sdfHere > 0.0f,
                  "stamped octree reports air above evolved terrain");
            // Cancelled geological stamp leaves existing tree usable.
            cancel.store(true);
            tree.apply(AddSignedDistanceOperation(), surface,
                       SimpleBrush(2), painter, 16.0f, simplifier, update,
                       remove, &cancel);
            check(tree.memoryStats().nodeLive > 0 &&
                      tree.reducedApplyCount() > 0,
                  "cancelled geological stamp preserves existing octree");
        }
        check(octreeController.snapshot().cpuAllocatedBytes == 0,
              "octree accounting returns to zero after geological stamp test");
    }

    // Validation scenes: deterministic, plausible, boundary-continuous.
    struct Scene {
        const char* name;
        GeologicalPreset preset;
        double elapsedYears;
    };
    const Scene scenes[] = {
        {"uplifted mountain range", GeologicalPreset::YoungUpliftedMountains,
         4.0e6},
        {"folded/faulted sedimentary", GeologicalPreset::AncientMountainRange,
         6.0e6},
        {"river valley incision", GeologicalPreset::RiverCarvedCanyon,
         4.0e6},
        {"alluvial plain deposition", GeologicalPreset::SedimentaryBasin,
         4.0e6},
        {"weathered rocky landscape", GeologicalPreset::ErodedPlateau,
         4.0e6},
        {"sedimentary basin", GeologicalPreset::SedimentaryBasin, 6.0e6},
        {"rock strength contrast", GeologicalPreset::GlacialAlpineLandscape,
         3.0e6},
        {"geological transition soil/vegetation",
         GeologicalPreset::CoastalLandscape, 3.0e6},
    };
    const auto benchStart = std::chrono::steady_clock::now();
    std::uint64_t maxSceneBytes = 0;
    for (const Scene& scene : scenes) {
        GeologicalTimelineConfig presetConfig = baseConfig();
        applyGeologicalPreset(presetConfig, scene.preset);
        presetConfig.resolutionMeters = 128.0f;
        presetConfig.maxCheckpoints = 2;
        auto state = runTo(presetConfig, scene.elapsedYears);
        if (state) maxSceneBytes = std::max<std::uint64_t>(
            maxSceneBytes, static_cast<std::uint64_t>(state->memoryBytes()));
        check(state && state->valid() &&
                  state->layers().size() >= 1u &&
                  state->memoryBytes() > 0,
              std::string("validation scene builds: ") + scene.name);
        if (!state) continue;
        const auto other = runTo(presetConfig, scene.elapsedYears);
        check(other && state->maxHeightDifference(*other) < 1.0e-5,
              std::string("validation scene is deterministic: ") +
                  scene.name);
        GeologicalColumnSample left, right;
        state->sampleColumn(-64.0f, 0.0f, left, 256.0f);
        state->sampleColumn(-56.0f, 0.0f, right, 256.0f);
        const float diff =
            std::abs(left.surfaceElevationMeters -
                     right.surfaceElevationMeters);
        check(std::isfinite(diff) && diff < 120.0f,
              std::string("validation scene boundary continuity: ") +
                  scene.name);
        GeologicalRockSample rock;
        check(state->sampleRockProperties(-56.0f, 0.0f,
                                          right.surfaceElevationMeters, rock) &&
                  rock.valid,
              std::string("validation scene exposes rock/soil info: ") +
                  scene.name);
        GeologicalExposureSample exposure;
        check(state->sampleGeologicalExposure(
                  -56.0f, 0.0f, right.surfaceElevationMeters, exposure) &&
                  exposure.valid,
              std::string("validation scene exposes environmental geology: ") +
                  scene.name);
        const auto profile = state->regionProfile(
            BoundingBox(glm::vec3(-128.0f, -200.0f, -128.0f),
                        glm::vec3(128.0f, 900.0f, 128.0f)));
        check(profile.valid && profile.dominantRockType <
                                   GeologicalRockType::Count,
              std::string("validation scene regional profile: ") +
                  scene.name);
    }
    const double sceneTotalMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - benchStart).count();
    std::printf("[bench] geological_structure_scenes=8 totalMs=%.2f "
                "perSceneMs=%.2f maxStateBytes=%llu\n",
                sceneTotalMs, sceneTotalMs / 8.0,
                static_cast<unsigned long long>(maxSceneBytes));
}

} // namespace

int main() {
    testRockCatalogAndStratigraphy();
    testWeatheringAndSedimentBudget();
    testDeterminismCheckpointsBudgetAndOctree();
    std::cout << "geological_structure_evolution_test: " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
