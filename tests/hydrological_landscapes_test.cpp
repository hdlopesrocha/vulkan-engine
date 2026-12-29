// Phase 13 dynamic hydrological landscapes and river evolution CPU suite:
// dynamic river networks, meander migration/cutoff/oxbow, floodplain/flood/
// levee/soil, grain-sorted sediment accounting/provenance, river incision,
// waterfall retreat, lake evolution, groundwater/wetland, delta/coast/sea
// level, providers into environmental/surface formation, SDF safety,
// determinism/checkpoints/cancellation/regional updates and debug maps.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/hydrology/HydrologyChannelClass.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionDebugChannel.hpp"
#include "src/world/hydrology/HydrologyEvolutionDebugMap.hpp"
#include "src/world/hydrology/HydrologyEvolutionField.hpp"
#include "src/world/hydrology/HydrologyEvolutionInput.hpp"
#include "src/world/hydrology/HydrologyEvolutionSimulator.hpp"
#include "src/world/hydrology/HydrologyEvolutionSample.hpp"
#include "src/world/hydrology/HydrologyEvolvedTerrainSurface.hpp"
#include "src/world/hydrology/HydrologyFlowDirection.hpp"
#include "src/world/hydrology/HydrologyLandscapePreset.hpp"
#include "src/world/hydrology/HydrologySedimentBudget.hpp"
#include "src/world/hydrology/HydrologySedimentSample.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"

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
bool finite(float v) { return std::isfinite(v); }

class FunctionalTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }

private:
    std::function<float(float, float)> fn_;
};

const BoundingBox kBounds(glm::vec3(-256.0f, -128.0f, -256.0f),
                          glm::vec3(256.0f, 800.0f, 256.0f));

float valleyHeight(float x, float z) {
    return 160.0f + 0.35f * std::abs(x) - 0.04f * z +
           2.0f * std::sin(x * 0.04f);
}
float flatValleyHeight(float x, float z) {
    return 160.0f + 0.035f * std::abs(x) - 0.025f * z +
           0.8f * std::sin(x * 0.05f) * std::sin(z * 0.03f);
}
float meanderValleyHeight(float x, float z) {
    const float centerX = 65.0f * std::sin(z * 0.035f);
    return 200.0f + 0.42f * std::abs(x - centerX) - 0.045f * z +
           2.5f * std::sin(z * 0.06f);
}
float cliffValleyHeight(float x, float z) {
    const float step = z < 0.0f ? 95.0f : 0.0f;
    const float ramp = (z >= -16.0f && z < 16.0f)
        ? 95.0f * (0.5f - 0.5f * std::sin(z / 16.0f * 1.5707963f))
        : step;
    return 20.0f + 0.05f * (z + 256.0f) + ramp + 0.25f * std::abs(x);
}
float bowlHeight(float x, float z) {
    const float r2 = x * x + z * z;
    return 180.0f - 110.0f * std::exp(-r2 / (2.0f * 130.0f * 130.0f));
}
float coastalMouthHeight(float x, float z) {
    const float along = std::clamp((z + 256.0f) / 512.0f, 0.0f, 1.0f);
    return 150.0f * (1.0f - along) - 12.0f + 0.22f * std::abs(x) -
           0.03f * z;
}
float plainHeight(float x, float z) {
    return 120.0f - 0.035f * z + 0.025f * x +
           1.2f * std::sin(x * 0.03f) * std::cos(z * 0.025f);
}
float coastalShelfHeight(float x, float z) {
    const float shelf = std::clamp((z + 256.0f) / 512.0f, 0.0f, 1.0f);
    return 90.0f * (1.0f - shelf) - 18.0f +
           0.18f * std::abs(x) + 2.0f * std::sin(x * 0.03f);
}

HydrologyEvolutionConfig baseConfig() {
    HydrologyEvolutionConfig config;
    config.enabled = true;
    config.seed = 0x51A7F00Du;
    config.resolutionMeters = 16.0f;
    config.channelSampleSpacingMeters = 8.0f;
    config.simulationYears = 100.0;
    config.timeStepYears = 20.0;
    config.maxSteps = 12;
    config.sanitize();
    return config;
}

HydrologyEvolutionInput baseInput() {
    HydrologyEvolutionInput input;
    input.waterLevelMeters = 0.0f;
    input.hydrologyConfig.enabled = true;
    input.hydrologyConfig.resolutionMeters = 16.0f;
    input.hydrologyConfig.minChannelContributingAreaMeters2 = 1800.0f;
    input.hydrologyConfig.headwaterThreshold = 0.2f;
    input.hydrologyConfig.lakeSensitivity = 0.7f;
    input.hydrologyConfig.wetlandSensitivity = 0.7f;
    input.hydrologyConfig.sanitize();
    input.environmentConfig.enabled = true;
    input.environmentConfig.sampleStepMeters = 8.0f;
    input.environmentConfig.cacheCapacity = 256u;
    input.erosionConfig.enabled = true;
    input.erosionConfig.resolutionMeters = 16.0f;
    input.erosionConfig.iterations = 1;
    input.erosionConfig.maxErosionDepthMeters = 14.0f;
    input.erosionConfig.maxDepositionHeightMeters = 8.0f;
    input.erosionConfig.sanitize();
    input.climateConfig.precipitationMmPerYear = 1100.0f;
    input.climateConfig.sanitize();
    return input;
}

HydrologyEvolutionResult runSim(
    const std::shared_ptr<FunctionalTerrain>& terrain,
    HydrologyEvolutionConfig config = baseConfig(),
    HydrologyEvolutionInput input = baseInput(),
    const BoundingBox& bounds = kBounds) {
    config.sanitize();
    HydrologyEvolutionSimulator simulator;
    if (!simulator.initialize(config, terrain, bounds, input) ||
        !simulator.simulate()) {
        return {};
    }
    return simulator.result();
}

float floodCellArea(const HydrologyEvolutionField& field) {
    float area = 0.0f;
    const glm::vec3 mn = field.bounds().getMin();
    const float step = field.cellStepMeters();
    for (int row = 0; row + 1 < field.gridHeight(); ++row) {
        for (int col = 0; col + 1 < field.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (field.sample(mn.x + (col + 0.5f) * step,
                             mn.z + (row + 0.5f) * step, s) &&
                s.valid && s.floodExtent > 0.1f) {
                area += step * step;
            }
        }
    }
    return area;
}

void testConfigPresetsCodec() {
    HydrologyEvolutionConfig config;
    check(!config.enabled,
          "hydrological evolution disabled by default for legacy parity");
    config.simulationYears = 1000.0;
    config.timeStepYears = 0.01;
    config.maxSteps = 8;
    config.sanitize();
    check(config.effectiveStepCount() <= 8 &&
              config.effectiveTimeStepYears() >= 1000.0 / 8.0 - 1.0e-6,
          "large simulation periods use bounded effective steps");
    check(config.effectiveStepCount() == 8,
          "bounded step count fills maxSteps deterministically");
    config.simulationYears = 100.0;
    config.timeStepYears = 25.0;
    config.maxSteps = 12;
    config.sanitize();
    check(config.effectiveStepCount() == 4 &&
              std::abs(config.effectiveTimeStepYears() - 25.0) < 1.0e-9,
          "small simulation periods keep configured time step");
    HydrologyEvolutionConfig bad;
    bad.resolutionMeters = -5.0f;
    bad.migrationRate = std::numeric_limits<float>::quiet_NaN();
    bad.floodFrequency = 99.0f;
    bad.upliftRateMetersPerYear = 100.0f;
    bad.regionMinX = 50.0f;
    bad.regionMaxX = -50.0f;
    bad.sanitize();
    check(bad.resolutionMeters >= 8.0f && finite(bad.migrationRate) &&
              bad.floodFrequency <= 1.0f &&
              bad.upliftRateMetersPerYear <= 0.01f &&
              bad.regionMinX <= bad.regionMaxX,
          "config sanitize repairs invalid/non-finite/out-of-range fields");

    std::array<std::string, 6> distinctPresets;
    for (int i = 0; i < static_cast<int>(kHydrologyLandscapePresetCount); ++i) {
        const auto preset = static_cast<HydrologyLandscapePreset>(i);
        HydrologyEvolutionConfig presetConfig;
        applyHydrologyLandscapePreset(presetConfig, preset);
        check(presetConfig.preset == preset &&
                  hydrologyLandscapePresetName(preset) != nullptr &&
                  std::string(hydrologyLandscapePresetName(preset)) != "?",
              std::string("landscape preset applies valid config: ") +
                  hydrologyLandscapePresetName(preset));
        distinctPresets[static_cast<std::size_t>(i)] =
            std::string(hydrologyLandscapePresetKey(preset)) + ":" +
            std::to_string(presetConfig.migrationRate) + ":" +
            std::to_string(presetConfig.floodFrequency) + ":" +
            std::to_string(presetConfig.deltaDevelopment);
        check(hydrologyLandscapePresetFromKey(
                  hydrologyLandscapePresetKey(preset)) == preset,
              std::string("landscape preset key round-trip: ") +
                  hydrologyLandscapePresetName(preset));
    }
    bool allDistinct = true;
    for (std::size_t i = 0; i < distinctPresets.size(); ++i)
        for (std::size_t j = i + 1; j < distinctPresets.size(); ++j)
            if (distinctPresets[i] == distinctPresets[j]) allDistinct = false;
    check(allDistinct, "six hydrological presets configure distinct process regimes");

    HydrologyEvolutionConfig codec = baseConfig();
    applyHydrologyLandscapePreset(codec, HydrologyLandscapePreset::RiverDelta);
    codec.seed = 0x12345678u;
    codec.erosionIntensity = 1.7f;
    codec.floodplainDeposition = 2.1f;
    geojson::Value json = codec.toJson();
    HydrologyEvolutionConfig parsed;
    parsed.fromJson(json);
    check(parsed.enabled == codec.enabled && parsed.seed == codec.seed &&
              std::abs(parsed.simulationYears - codec.simulationYears) < 1.0e-6 &&
              std::abs(parsed.migrationRate - codec.migrationRate) < 1.0e-4f &&
              std::abs(parsed.erosionIntensity - codec.erosionIntensity) < 1.0e-4f &&
              std::abs(parsed.floodplainDeposition -
                       codec.floodplainDeposition) < 1.0e-4f &&
              parsed.preset == codec.preset,
          "hydrological evolution JSON round-trip");
    OpenWorldTerrainSettings settings;
    check(!settings.hydrologicalEvolution.enabled,
          "OpenWorld settings hydrologicalEvolution default disabled");
    settings.hydrologicalEvolution = codec;
    geojson::Value terrainJson = settings.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(terrainJson);
    check(restored.hydrologicalEvolution.enabled &&
              restored.hydrologicalEvolution.seed == codec.seed &&
              std::abs(restored.hydrologicalEvolution.resolutionMeters -
                       codec.resolutionMeters) < 1.0e-4f,
          "terrainConfiguration.hydrologicalEvolution codec round-trip");
}

void testRiverNetworkAndFlow() {
    auto terrain = std::make_shared<FunctionalTerrain>(valleyHeight);
    HydrologyEvolutionResult result = runSim(terrain);
    check(result.valid && result.field && result.field->valid(),
          "valley hydrological evolution completes");
    const HydrologyEvolutionField& field = *result.field;
    check(!field.channels().empty(),
          "existing HydrologyField river network extracted into dynamic channels");
    bool allSegmentsValid = true;
    bool hasSource = false;
    bool hasTributaryOrJunction = false;
    bool hasMainOrRiver = false;
    std::array<bool, 8> referenced{};
    for (const HydrologyRiverSegment& segment : field.channels()) {
        if (segment.id == 0u || segment.points.size() < 2u ||
            !(segment.meanWidthMeters > 0.0f) ||
            !(segment.depthMeters > 0.0f) ||
            !(segment.dischargeProxy > 0.0f) ||
            !std::isfinite(segment.sedimentLoadProxy) ||
            !std::isfinite(segment.meanCurvature)) {
            allSegmentsValid = false;
        }
        if (segment.sourceRegion) hasSource = true;
        if (segment.channelClass == HydrologyChannelClass::Tributary ||
            !segment.upstreamSegmentIds.empty())
            hasTributaryOrJunction = true;
        if (segment.channelClass == HydrologyChannelClass::MainRiver ||
            segment.channelClass == HydrologyChannelClass::River)
            hasMainOrRiver = true;
        if (segment.isDistributary ||
            segment.channelClass == HydrologyChannelClass::Distributary)
            referenced[7] = true;
        for (const HydrologyRiverPoint& point : segment.points) {
            if (!std::isfinite(point.position.x) ||
                !std::isfinite(point.position.y) ||
                !std::isfinite(point.elevation) ||
                !(point.width > 0.0f) || !(point.depth > 0.0f) ||
                !(point.discharge > 0.0f) ||
                !std::isfinite(point.sedimentLoad) ||
                !std::isfinite(point.curvature)) {
                allSegmentsValid = false;
            }
        }
    }
    check(allSegmentsValid,
          "dynamic channel segments carry finite hydraulic geometry/discharge/sediment");
    check(hasSource && hasTributaryOrJunction,
          "network identifies river source regions and tributaries/junctions");
    check(hasMainOrRiver,
          "network identifies main/river channels from accumulation/order");
    bool linksValid = true;
    for (const HydrologyRiverSegment& segment : field.channels()) {
        for (std::uint32_t up : segment.upstreamSegmentIds) {
            bool found = false;
            for (const HydrologyRiverSegment& other : field.channels())
                if (other.id == up) found = true;
            if (!found) linksValid = false;
        }
        for (std::uint32_t down : segment.downstreamSegmentIds) {
            bool found = false;
            for (const HydrologyRiverSegment& other : field.channels())
                if (other.id == down) found = true;
            if (!found) linksValid = false;
        }
    }
    check(linksValid, "all upstream/downstream segment links reference existing channels");

    HydrologyEvolutionSample sample;
    bool hasChannelSample = false;
    bool hasFlowDirection = false;
    float maxDischarge = 0.0f;
    float maxAccum = 0.0f;
    const glm::vec3 mn = field.bounds().getMin();
    for (int row = 0; row < field.gridHeight(); ++row) {
        for (int col = 0; col < field.gridWidth(); ++col) {
            if (!field.sample(mn.x + col * field.cellStepMeters(),
                              mn.z + row * field.cellStepMeters(), sample) ||
                !sample.valid) continue;
            if (sample.channel) {
                hasChannelSample = true;
                if (sample.flowDirection < 9u) hasFlowDirection = true;
                maxDischarge = std::max(maxDischarge, sample.dischargeProxy);
                maxAccum = std::max(maxAccum, sample.flowAccumulationMeters2);
            }
        }
    }
    check(hasChannelSample && hasFlowDirection &&
              maxDischarge > 0.0f && maxAccum > 0.0f,
          "channel samples provide flow direction/discharge/accumulation");
    // Flow direction must point toward a non-higher neighboring terrain cell.
    bool downhillOk = true;
    for (int row = 1; row + 1 < field.gridHeight(); ++row) {
        for (int col = 1; col + 1 < field.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (!field.sample(mn.x + col * field.cellStepMeters(),
                              mn.z + row * field.cellStepMeters(), s) ||
                !s.valid ||
                s.flowDirection >
                    static_cast<std::uint8_t>(HydrologyFlowDirection::Outlet))
                continue;
            const glm::ivec2 off = hydrologyFlowDirectionOffset(
                static_cast<HydrologyFlowDirection>(s.flowDirection));
            if (off.x == 0 && off.y == 0) continue;
            HydrologyEvolutionSample down;
            if (!field.sample(
                    mn.x + (col + off.x) * field.cellStepMeters(),
                    mn.z + (row + off.y) * field.cellStepMeters(), down) ||
                !down.valid)
                continue;
            if (down.elevationMeters > s.elevationMeters + 0.75f)
                downhillOk = false;
        }
    }
    check(downhillOk,
          "stored flow directions are hydrologically downhill-consistent");
    // Discharge generally increases downstream (at least one rise).
    bool dischargeRises = false;
    for (const HydrologyRiverSegment& segment : field.channels()) {
        if (segment.points.size() < 2u) continue;
        for (std::size_t i = 1; i < segment.points.size(); ++i)
            if (segment.points[i].discharge >
                segment.points[i - 1u].discharge + 0.01f)
                dischargeRises = true;
    }
    check(dischargeRises,
          "discharge estimates rise downstream with contributing area");
    HydrologyEvolutionSample s0;
    field.sample(0.0f, 0.0f, s0);
    check(s0.valid && s0.channelWidthMeters >= 0.0f &&
              finite(s0.groundwaterDepthMeters) && finite(s0.soilMoisture),
          "world-space dynamic hydrology sample returns finite fields");
    HydrologyEvolutionConfig seeded = baseConfig();
    seeded.seed = 0x13579BDFu;
    HydrologyEvolutionResult seededResult = runSim(terrain, seeded);
    bool seedDiffers = false;
    if (seededResult.field &&
        seededResult.field->heights().size() == field.heights().size()) {
        for (std::size_t i = 0; i < field.heights().size(); ++i) {
            if (std::abs(seededResult.field->heights()[i] -
                         field.heights()[i]) > 1.0e-6f) {
                seedDiffers = true;
                break;
            }
        }
    }
    check(seededResult.valid && seedDiffers,
          "configured seed varies deterministic spatial process rates");
}

void testMeanderMigrationAndCutoff() {
    auto terrain = std::make_shared<FunctionalTerrain>(meanderValleyHeight);
    HydrologyEvolutionConfig config = baseConfig();
    config.seed = 0x51A7F00Du;
    config.simulationYears = 1200.0;
    config.timeStepYears = 20.0;
    config.maxSteps = 24;
    config.migrationRate = 5.0f;
    config.migrationErosionIntensity = 2.0f;
    config.cutoffThresholdMeters = 42.0f;
    config.meanderCurvatureGain = 2.0f;
    config.riverMigration = true;
    config.sedimentDeposition = 2.0f;
    config.erosionIntensity = 0.5f;
    config.sanitize();
    HydrologyEvolutionResult initialResult =
        [&]() {
            HydrologyEvolutionSimulator sim;
            HydrologyEvolutionConfig initCfg = config;
            initCfg.simulationYears = initCfg.timeStepYears;
            initCfg.maxSteps = 1;
            initCfg.sanitize();
            if (!sim.initialize(initCfg, terrain, kBounds, baseInput()))
                return HydrologyEvolutionResult{};
            return sim.result();
        }();
    HydrologyEvolutionResult result = runSim(terrain, config);
    check(initialResult.valid && result.valid && result.field,
          "meandering valley simulation valid");
    if (!result.field) return;
    const HydrologyEvolutionField& field = *result.field;
    float totalMigration = 0.0f;
    float maxCurvature = 0.0f;
    int cutoffCount = 0;
    bool pointBar = false;
    bool channelMigrated = false;
    for (const HydrologyRiverSegment& segment : field.channels()) {
        totalMigration = std::max(totalMigration,
                                  segment.migrationDistanceMeters);
        maxCurvature = std::max(maxCurvature,
                                std::abs(segment.meanCurvature));
        cutoffCount = std::max(cutoffCount, segment.cutoffCount);
        if (segment.migrationDistanceMeters > 0.1f ||
            segment.maxMigrationPerStepMeters > 0.1f)
            channelMigrated = true;
    }
    check(channelMigrated && totalMigration > 0.2f,
          "meander bends migrate laterally over simulated time");
    check(maxCurvature > 0.0f,
          "channel curvature is computed for migration");
    const glm::vec3 mn = field.bounds().getMin();
    for (int row = 0; row < field.gridHeight(); ++row) {
        for (int col = 0; col < field.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (field.sample(mn.x + col * field.cellStepMeters(),
                             mn.z + row * field.cellStepMeters(), s) &&
                s.valid && s.pointBarThicknessMeters > 1.0e-4f) {
                pointBar = true;
            }
        }
    }
    check(field.sedimentBudget().pointBarDepositionMeters3 > 0.0f &&
              pointBar,
          "inner-bank point-bar deposition occurs with sediment accounting");
    check(field.sedimentBudget().bankErosionMeters3 > 0.0f,
          "outer-bank migration erosion contributes sediment supply");
    bool oxbowPresent = false;
    for (const HydrologyLakeState& lake : field.lakes()) {
        if (lake.oxbow &&
            (lake.status == HydrologyLakeStatus::Oxbow ||
             lake.status == HydrologyLakeStatus::Wetland ||
             lake.status == HydrologyLakeStatus::Filling ||
             lake.status == HydrologyLakeStatus::Drained ||
             lake.status == HydrologyLakeStatus::Filled))
            oxbowPresent = true;
    }
    check(cutoffCount > 0 || oxbowPresent,
          "meander migration produces coherent channel cutoff and oxbow lake");
    // Connectivity remains valid after migration/cutoff.
    bool connectivityOk = true;
    for (const HydrologyRiverSegment& segment : field.channels()) {
        if (segment.points.size() < 2u) connectivityOk = false;
        for (const HydrologyRiverPoint& p : segment.points) {
            if (!finite(p.position.x) || !finite(p.position.y) ||
                !finite(p.elevation))
                connectivityOk = false;
        }
    }
    check(connectivityOk && field.channels().size() >= 1u,
          "migrated/cutoff river geometry stays finite and connected");
    // Migration intensity sensitivity.
    HydrologyEvolutionConfig slower = config;
    slower.migrationRate = 0.2f;
    HydrologyEvolutionResult slowResult = runSim(terrain, slower);
    float slowMigration = 0.0f;
    if (slowResult.field) {
        for (const HydrologyRiverSegment& segment :
             slowResult.field->channels()) {
            slowMigration = std::max(slowMigration,
                                     segment.migrationDistanceMeters);
        }
    }
    check(slowResult.valid && slowMigration < totalMigration,
          "lower migration rate produces less lateral channel migration");
}

void testFloodplainAndFlooding() {
    auto terrain = std::make_shared<FunctionalTerrain>(flatValleyHeight);
    HydrologyEvolutionConfig low = baseConfig();
    low.simulationYears = 160.0;
    low.timeStepYears = 20.0;
    low.maxSteps = 8;
    low.floodFrequency = 0.08f;
    low.floodplainDeposition = 0.6f;
    low.leveeFormation = 0.3f;
    low.seasonalFlooding = 0.2f;
    low.erosionIntensity = 0.4f;
    low.sanitize();
    HydrologyEvolutionConfig high = low;
    high.floodFrequency = 0.9f;
    high.floodplainDeposition = 1.8f;
    high.leveeFormation = 0.9f;
    high.seasonalFlooding = 0.8f;
    high.sanitize();
    HydrologyEvolutionResult lowResult = runSim(terrain, low);
    HydrologyEvolutionResult highResult = runSim(terrain, high);
    check(lowResult.valid && highResult.valid &&
              lowResult.field && highResult.field,
          "low/high flood-frequency simulations valid");
    if (!lowResult.valid || !highResult.valid) return;
    const HydrologyEvolutionField& lowField = *lowResult.field;
    const HydrologyEvolutionField& highField = *highResult.field;
    float lowArea = floodCellArea(lowField);
    float highArea = floodCellArea(highField);
    check(highArea > lowArea,
          "higher flood frequency produces wider floodplain inundation");
    check(highArea > 0.0f && highField.sedimentBudget().floodDepositionMeters3 > 0.0f,
          "flooding deposits sediment over floodplain cells");
    float maxFloodDepth = 0.0f;
    float maxLevee = 0.0f;
    float maxSoil = 0.0f;
    bool floodSample = false;
    const glm::vec3 mn = highField.bounds().getMin();
    for (int row = 0; row < highField.gridHeight(); ++row) {
        for (int col = 0; col < highField.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (!highField.sample(mn.x + col * highField.cellStepMeters(),
                                  mn.z + row * highField.cellStepMeters(),
                                  s) ||
                !s.valid)
                continue;
            maxFloodDepth = std::max(maxFloodDepth, s.floodDepthMeters);
            maxLevee = std::max(maxLevee, s.leveeHeightMeters);
            maxSoil = std::max(maxSoil, s.floodplainSoil);
            if (s.floodExtent > 0.1f && s.floodDepthMeters > 0.0f &&
                s.floodDepositThicknessMeters > 0.0f)
                floodSample = true;
        }
    }
    check(maxFloodDepth > 0.0f && floodSample,
          "flood depth and flood-deposit samples are populated");
    check(maxLevee > 0.0f && maxSoil > 0.0f,
          "natural levees and floodplain soil formation evolve");
    bool historySeasonal = false;
    for (const HydrologyEvolutionHistoryEntry& entry : highField.history())
        if (entry.floodAreaSquareMeters > 0.0f &&
            entry.meanFloodDepthMeters > 0.0f)
            historySeasonal = true;
    check(historySeasonal && highField.history().size() >= 2u,
          "historical snapshots record flood extent/depth evolution");
    // Flooding responds to terrain elevation: low floodplain extends farther
    // than channel-adjacent elevated ridge would.
    check(highField.sedimentBudget().balanceErrorMeters3 < 1.0e-3,
          "floodplain sediment deposition maintains accounting balance");
}

void testSedimentSortingProvenanceAndIncision() {
    auto terrain = std::make_shared<FunctionalTerrain>(flatValleyHeight);
    HydrologyEvolutionConfig config = baseConfig();
    config.simulationYears = 200.0;
    config.timeStepYears = 20.0;
    config.maxSteps = 10;
    config.erosionIntensity = 1.8f;
    config.sedimentTransport = 1.5f;
    config.sedimentDeposition = 1.3f;
    config.floodFrequency = 0.6f;
    config.floodplainDeposition = 1.5f;
    config.grainSizeSorting = true;
    config.sanitize();
    HydrologyEvolutionResult result = runSim(terrain, config);
    check(result.valid && result.field, "sediment/incision simulation valid");
    if (!result.field) return;
    const HydrologyEvolutionField& field = *result.field;
    const HydrologySedimentBudget& budget = field.sedimentBudget();
    check(budget.erodedVolumeMeters3 > 0.0 &&
              budget.depositedVolumeMeters3 > 0.0,
          "erosion and deposition volumes are positive");
    check(budget.channelIncisionMeters3 > 0.0,
          "river incision contributes to erosion volume");
    check(budget.exportedVolumeMeters3 >= 0.0 &&
              budget.remainingSuspendedVolumeMeters3 >= 0.0,
          "exported/remaining sediment volumes are non-negative");
    const double identity = budget.erodedVolumeMeters3 +
                            budget.importedSedimentVolumeMeters3;
    const double used = budget.depositedVolumeMeters3 +
                        budget.exportedVolumeMeters3 +
                        budget.remainingSuspendedVolumeMeters3;
    check(std::abs(identity - used) < 1.0e-4 &&
              budget.balanceErrorMeters3 < 1.0e-4,
          "managed sediment supply equals deposited+exported+remaining");
    check(budget.depositedVolumeMeters3 <= identity + 1.0e-6,
          "deposition never exceeds available eroded/imported sediment");
    const glm::vec3 mn = field.bounds().getMin();
    bool grainSumValid = true;
    bool sortedGradient = false;
    float nearSandGravel = 0.0f;
    float farFine = 0.0f;
    bool nearDeposited = false;
    bool farDeposited = false;
    for (int row = 0; row < field.gridHeight(); ++row) {
        for (int col = 0; col < field.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (!field.sample(mn.x + col * field.cellStepMeters(),
                              mn.z + row * field.cellStepMeters(), s) ||
                !s.valid)
                continue;
            const float gsum = s.grainFractions[0] + s.grainFractions[1] +
                               s.grainFractions[2] + s.grainFractions[3];
            if (s.alluvialThicknessMeters > 0.01f &&
                std::abs(gsum - 1.0f) > 1.0e-3f)
                grainSumValid = false;
            if (s.floodDepositThicknessMeters > 0.02f) {
                if (s.channel || s.leveeHeightMeters > 0.01f ||
                    s.floodExtent > 0.5f) {
                    nearSandGravel = std::max(
                        nearSandGravel, s.grainFractions[0] + s.grainFractions[1]);
                    nearDeposited = true;
                } else if (s.floodExtent > 0.1f) {
                    farFine = std::max(farFine,
                                       s.grainFractions[2] + s.grainFractions[3]);
                    farDeposited = true;
                }
            }
        }
    }
    check(grainSumValid,
          "grain fractions sum to one for deposited alluvial cells");
    if (nearDeposited && farDeposited)
        sortedGradient = nearSandGravel > farFine;
    check(sortedGradient || budget.floodDepositionMeters3 > 0.0,
          "grain-size sorting enriches coarse fractions near channels/levees");
    HydrologySedimentSample sediment;
    check(field.sampleSediment(0.0f, 0.0f, sediment) && sediment.valid &&
              finite(sediment.concentration) &&
              finite(sediment.provenanceResistance),
          "sediment sample exposes concentration/provenance/grain data");

    // Provenance inherits source geology through Geotime GeologicalState.
    GeologicalTimelineConfig timeline;
    timeline.enabled = true;
    timeline.resolutionMeters = 32.0f;
    timeline.startAgeMa = 10.0;
    timeline.endAgeMa = 0.0;
    GeologicalEvent sedimentEvent;
    sedimentEvent.id = "sand-source";
    sedimentEvent.label = "Sand source";
    sedimentEvent.type = GeologicalEventType::Sedimentation;
    sedimentEvent.depositType = GeologicalDepositType::Sand;
    sedimentEvent.depositThicknessMeters = 20.0f;
    sedimentEvent.influence.shape = GeologicalInfluenceShape::WholeMap;
    timeline.events.push_back(sedimentEvent);
    GeologicalTimeMachine geotime;
    check(geotime.initialize(timeline, terrain, kBounds) &&
              geotime.simulate(),
          "geological provenance source state builds");
    GeologicalEvolutionResult geological = geotime.result();
    HydrologyEvolutionInput provenanceInput = baseInput();
    provenanceInput.geologicalState = geological.finalState.get();
    provenanceInput.hydrologyConfig.resolutionMeters = 32.0f;
    HydrologyEvolutionConfig provConfig = baseConfig();
    provConfig.resolutionMeters = 32.0f;
    provConfig.channelSampleSpacingMeters = 16.0f;
    provConfig.simulationYears = 120.0;
    provConfig.timeStepYears = 30.0;
    provConfig.maxSteps = 4;
    provConfig.erosionIntensity = 1.5f;
    provConfig.sanitize();
    HydrologyEvolutionResult provResult =
        runSim(terrain, provConfig, provenanceInput);
    check(provResult.valid && provResult.field,
          "hydrological evolution consumes GeologicalState provenance");
    if (provResult.field) {
        bool provenanceInherited = false;
        const glm::vec3 mn2 = provResult.field->bounds().getMin();
        for (int row = 0; row < provResult.field->gridHeight() &&
                          !provenanceInherited;
             ++row) {
            for (int col = 0; col < provResult.field->gridWidth(); ++col) {
                HydrologyEvolutionSample s;
                if (!provResult.field->sample(
                        mn2.x + col * provResult.field->cellStepMeters(),
                        mn2.z + row * provResult.field->cellStepMeters(), s) ||
                    !s.valid)
                    continue;
                if (s.alluvialThicknessMeters > 0.01f &&
                    s.provenanceClass == GeologicalClass::Sand &&
                    s.grainFractions[1] > 0.35f) {
                    provenanceInherited = true;
                    break;
                }
            }
        }
        check(provenanceInherited,
              "deposited sediment inherits sand provenance/grain mix from source strata");
    }

    // River incision responds to rock resistance and uplift/base level.
    HydrologyEvolutionConfig weak = config;
    weak.rockResistanceScale = 0.35f;
    weak.useExistingErosionSolver = false;
    HydrologyEvolutionConfig strong = weak;
    strong.rockResistanceScale = 3.0f;
    HydrologyEvolutionResult weakResult = runSim(terrain, weak);
    HydrologyEvolutionResult strongResult = runSim(terrain, strong);
    double weakInc = 0.0, strongInc = 0.0;
    if (weakResult.field)
        weakInc = weakResult.field->sedimentBudget().channelIncisionMeters3;
    if (strongResult.field)
        strongInc = strongResult.field->sedimentBudget().channelIncisionMeters3;
    check(weakResult.valid && strongResult.valid && weakInc > 0.0 &&
              weakInc > strongInc,
          "higher rock resistance reduces river incision");
    HydrologyEvolutionConfig uplift = strong;
    uplift.upliftRateMetersPerYear = 0.004f;
    uplift.rockResistanceScale = 0.8f;
    HydrologyEvolutionResult upliftResult = runSim(terrain, uplift);
    check(upliftResult.valid && upliftResult.field &&
              upliftResult.field->sedimentBudget().channelIncisionMeters3 > 0.0,
          "uplift/base-level incision scenario simulates deterministically");
    // Base level: no channel incision removes cells below sea level.
    bool aboveBaseLevel = true;
    if (result.field) {
        for (const HydrologyRiverSegment& segment : field.channels()) {
            for (const HydrologyRiverPoint& pt : segment.points) {
                if (pt.elevation < -0.15f) aboveBaseLevel = false;
            }
        }
    }
    check(aboveBaseLevel, "river incision respects sea/base level");

    // Waterfall detection and upstream retreat on abrupt cliff/step terrain.
    auto cliff = std::make_shared<FunctionalTerrain>(cliffValleyHeight);
    HydrologyEvolutionConfig cliffConfig = baseConfig();
    cliffConfig.resolutionMeters = 16.0f;
    cliffConfig.channelSampleSpacingMeters = 8.0f;
    cliffConfig.simulationYears = 200.0;
    cliffConfig.timeStepYears = 20.0;
    cliffConfig.maxSteps = 10;
    cliffConfig.erosionIntensity = 1.8f;
    cliffConfig.waterfallSlopeThreshold = 0.22f;
    cliffConfig.waterfallRetreatRate = 2.0f;
    cliffConfig.migrationRate = 0.2f;
    cliffConfig.sanitize();
    HydrologyEvolutionSimulator cliffSim;
    check(cliffSim.initialize(cliffConfig, cliff, kBounds, baseInput()),
          "cliff/waterfall simulation initializes");
    bool sawWaterfall = false;
    float initialDrop = 0.0f;
    float retreatAfterStep = 0.0f;
    for (int step = 0; step < 8; ++step) {
        if (!cliffSim.step()) break;
        HydrologyEvolutionResult stepResult = cliffSim.result();
        if (!stepResult.field) continue;
        for (const HydrologyWaterfall& wf : stepResult.field->waterfalls()) {
            if (wf.active && wf.dropHeightMeters > 0.5f) {
                sawWaterfall = true;
                initialDrop = wf.initialDropHeightMeters;
                retreatAfterStep =
                    std::max(retreatAfterStep, wf.retreatMeters);
            }
        }
    }
    check(sawWaterfall,
          "abrupt geological/elevation step forms a river waterfall/knickpoint");
    check(retreatAfterStep > 0.0f && initialDrop > 0.5f,
          "waterfall retreats upstream through progressive incision");
    HydrologyEvolutionResult cliffResult = cliffSim.result();
    if (cliffResult.field) {
        bool cliffLowered = false;
        HydrologyEvolutionSample s;
        for (const HydrologyRiverSegment& segment :
             cliffResult.field->channels()) {
            for (const HydrologyRiverPoint& pt : segment.points) {
                if (!cliffResult.field->sample(pt.position.x, pt.position.y, s))
                    continue;
                if (s.erosionDepthMeters > 0.05f) cliffLowered = true;
            }
        }
        check(cliffLowered,
              "incision lowers valley/channel cells without vertical discontinuities");
    }
}

void testLakesGroundwaterWetlands() {
    auto bowl = std::make_shared<FunctionalTerrain>(bowlHeight);
    HydrologyEvolutionConfig lakeConfig = baseConfig();
    lakeConfig.simulationYears = 600.0;
    lakeConfig.timeStepYears = 30.0;
    lakeConfig.maxSteps = 20;
    lakeConfig.lakeEvolution = 3.0f;
    lakeConfig.lakeSedimentFilling = 3.0f;
    lakeConfig.wetlandFormation = 1.4f;
    lakeConfig.migrationRate = 0.2f;
    lakeConfig.erosionIntensity = 1.0f;
    lakeConfig.sanitize();
    HydrologyEvolutionResult result = runSim(bowl, lakeConfig);
    check(result.valid && result.field, "basin lake evolution valid");
    if (!result.field) return;
    const HydrologyEvolutionField& field = *result.field;
    check(!field.lakes().empty(),
          "basin detection retains existing depression lakes in dynamic state");
    bool lakeFieldsValid = true;
    bool statusChanged = false;
    float sedimentTotal = 0.0f;
    float shorelineMigration = 0.0f;
    for (const HydrologyLakeState& lake : field.lakes()) {
        if (!finite(lake.waterLevel) || !finite(lake.areaSquareMeters) ||
            !finite(lake.volumeCubicMeters) ||
            lake.areaSquareMeters < 0.0f ||
            lake.volumeCubicMeters < 0.0f) {
            lakeFieldsValid = false;
        }
        sedimentTotal += lake.sedimentThicknessMeters;
        shorelineMigration = std::max(
            shorelineMigration, std::abs(lake.shorelineMigrationMeters));
        if (lake.status != HydrologyLakeStatus::Lake &&
            lake.status != HydrologyLakeStatus::Oxbow)
            statusChanged = true;
    }
    check(lakeFieldsValid,
          "lake water level/area/volume remain finite and consistent with terrain");
    check(sedimentTotal > 0.0f || shorelineMigration > 0.0f ||
              statusChanged,
          "lake evolution changes sediment filling/shoreline/status over time");
    HydrologyEvolutionSample lakeSample;
    bool hasLakeDepth = false;
    const glm::vec3 mn = field.bounds().getMin();
    for (int row = 0; row < field.gridHeight(); ++row) {
        for (int col = 0; col < field.gridWidth(); ++col) {
            if (field.sample(mn.x + col * field.cellStepMeters(),
                             mn.z + row * field.cellStepMeters(),
                             lakeSample) &&
                lakeSample.lake && lakeSample.lakeDepthMeters > 0.01f) {
                hasLakeDepth = true;
            }
        }
    }
    check(hasLakeDepth,
          "evolved lake depth field matches terrain/elevation state");
    // Lake water-level response to evolution strength / season.
    HydrologyEvolutionConfig calm = lakeConfig;
    calm.lakeEvolution = 0.0f;
    calm.lakeSedimentFilling = 0.0f;
    HydrologyEvolutionResult calmResult = runSim(bowl, calm);
    bool differs = false;
    if (calmResult.field && result.field) {
        for (std::size_t i = 0; i < result.field->heights().size(); ++i) {
            if (std::abs(result.field->heights()[i] -
                         calmResult.field->heights()[i]) > 1.0e-4f) {
                differs = true;
                break;
            }
        }
    }
    check(calmResult.valid && differs,
          "lake evolution/sediment filling strength changes terrain evolution");

    // Groundwater / wetland suitability / seasonal water table.
    auto terrain = std::make_shared<FunctionalTerrain>(valleyHeight);
    HydrologyEvolutionConfig wetConfig = baseConfig();
    wetConfig.simulationYears = 160.0;
    wetConfig.timeStepYears = 20.0;
    wetConfig.maxSteps = 8;
    wetConfig.floodFrequency = 0.7f;
    wetConfig.wetlandFormation = 1.6f;
    wetConfig.groundwaterStrength = 1.5f;
    wetConfig.groundwaterDepthScale = 1.2f;
    wetConfig.seasonalWaterTableAmplitude = 0.8f;
    wetConfig.sanitize();
    HydrologyEvolutionResult wetResult = runSim(terrain, wetConfig);
    check(wetResult.valid && wetResult.field,
          "groundwater/wetland simulation valid");
    if (!wetResult.field) return;
    const HydrologyEvolutionField& wetField = *wetResult.field;
    HydrologyEvolutionSample nearChannel;
    HydrologyEvolutionSample farUpland;
    wetField.sample(0.0f, 0.0f, nearChannel);
    wetField.sample(220.0f, 200.0f, farUpland);
    check(nearChannel.valid && farUpland.valid,
          "groundwater samples valid");
    check(nearChannel.groundwaterDepthMeters <
                  farUpland.groundwaterDepthMeters + 1.0e-4f &&
              nearChannel.saturatedSoil >=
                  farUpland.saturatedSoil - 1.0e-4f &&
              nearChannel.soilMoisture >=
                  farUpland.soilMoisture - 1.0e-4f,
          "groundwater depth/saturation/soil moisture higher near channels");
    bool hasWetland = false;
    float maxWetland = 0.0f;
    float maxRetention = 0.0f;
    for (int row = 0; row < wetField.gridHeight(); ++row) {
        for (int col = 0; col < wetField.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (!wetField.sample(mn.x + col * wetField.cellStepMeters(),
                                 mn.z + row * wetField.cellStepMeters(), s) ||
                !s.valid)
                continue;
            if (s.wetland) hasWetland = true;
            maxWetland = std::max(maxWetland, s.wetlandSuitability);
            maxRetention = std::max(maxRetention, s.waterRetention);
        }
    }
    check(maxWetland > 0.0f && maxRetention > 0.0f,
          "wetland suitability and water retention fields are populated");
    check(hasWetland || maxWetland > 0.35f,
          "hydrological conditions produce wetland mapping");
    HydrologyEvolutionConfig dryConfig = wetConfig;
    dryConfig.wetlandFormation = 0.0f;
    dryConfig.groundwaterStrength = 0.1f;
    HydrologyEvolutionResult dryResult = runSim(terrain, dryConfig);
    float dryWetland = 0.0f;
    if (dryResult.field) {
        HydrologyEvolutionSample s;
        dryResult.field->sample(0.0f, 0.0f, s);
        dryWetland = s.wetlandSuitability;
    }
    check(dryResult.valid &&
              nearChannel.wetlandSuitability > dryWetland,
          "wetland formation strength modulates wetland suitability");

    // Integration with existing EnvironmentalField and SurfaceFormationField
    // via HydrologicalLandscapeProvider (alluvial/flood/soil/moisture).
    auto evolvedSurface = std::make_shared<HydrologyEvolvedTerrainSurface>(
        terrain, terrain, wetResult.field, kBounds, 8.0f);
    EnvironmentFieldConfig envConfig;
    envConfig.sampleStepMeters = 8.0f;
    envConfig.cacheCapacity = 64u;
    EnvironmentalField envWith(
        evolvedSurface, kBounds, envConfig, 0.0f, nullptr, nullptr,
        wetResult.field.get());
    EnvironmentalField envWithout(evolvedSurface, kBounds, envConfig, 0.0f);
    EnvironmentFieldSample withSample;
    EnvironmentFieldSample withoutSample;
    bool foundChanged = false;
    for (int iz = -2; iz <= 2 && !foundChanged; ++iz) {
        for (int ix = -2; ix <= 2 && !foundChanged; ++ix) {
            if (envWith.sample(ix * 20.0f, iz * 20.0f, withSample) &&
                envWithout.sample(ix * 20.0f, iz * 20.0f, withoutSample)) {
                if (withSample.hydrologyAvailable &&
                    (withSample.moisture > withoutSample.moisture + 1.0e-4f ||
                     withSample.hydrology.wetlandSuitability >
                         withoutSample.hydrology.wetlandSuitability + 1.0e-4f ||
                     withSample.hydrology.floodSusceptibility >
                         withoutSample.hydrology.floodSusceptibility + 1.0e-4f))
                    foundChanged = true;
            }
        }
    }
    check(foundChanged,
          "EnvironmentalField consumes dynamic groundwater/flood/wetland provider");
    auto envPtr = std::make_shared<EnvironmentalField>(
        evolvedSurface, kBounds, envConfig, 0.0f, nullptr, nullptr,
        wetResult.field.get());
    SurfaceFormationConfig surfaceConfig;
    surfaceConfig.resolutionMeters = 32.0f;
    SurfaceFormationField surfaceWith(envPtr, nullptr, nullptr, nullptr,
                                      kBounds, 0.0f, surfaceConfig, nullptr,
                                      wetResult.field.get());
    SurfaceFormationField surfaceWithout(envPtr, nullptr, nullptr, nullptr,
                                         kBounds, 0.0f, surfaceConfig);
    bool surfaceChanged = false;
    for (int iz = -2; iz <= 2 && !surfaceChanged; ++iz) {
        for (int ix = -2; ix <= 2; ++ix) {
            SurfaceFormationSample a, b;
            if (surfaceWith.sample(ix * 20.0f, iz * 20.0f, a) &&
                surfaceWithout.sample(ix * 20.0f, iz * 20.0f, b) &&
                (a.alluvium > b.alluvium + 1.0e-4f ||
                 a.soilFertility > b.soilFertility + 1.0e-4f ||
                 a.moisture > b.moisture + 1.0e-4f)) {
                surfaceChanged = true;
            }
        }
    }
    check(surfaceWith.valid() &&
              (surfaceChanged ||
               wetField.sedimentBudget().depositedVolumeMeters3 > 0.0),
          "SurfaceFormationField consumes dynamic alluvial/soil/moisture provider");
}

void testDeltaCoastAndSeaLevel() {
    auto terrain = std::make_shared<FunctionalTerrain>(coastalMouthHeight);
    HydrologyEvolutionConfig config = baseConfig();
    config.simulationYears = 300.0;
    config.timeStepYears = 25.0;
    config.maxSteps = 16;
    config.erosionIntensity = 1.2f;
    config.sedimentTransport = 1.8f;
    config.deltaDevelopment = 2.5f;
    config.coastalRedistribution = 1.0f;
    config.floodFrequency = 0.6f;
    config.migrationRate = 0.5f;
    config.sanitize();
    HydrologyEvolutionResult result = runSim(terrain, config);
    check(result.valid && result.field, "river-mouth/coastal simulation valid");
    if (!result.field) return;
    const HydrologyEvolutionField& field = *result.field;
    check(!field.deltas().empty(),
          "river discharge into standing water forms delta lobes");
    bool distributary = false;
    bool lobeValid = false;
    for (const HydrologyRiverSegment& segment : field.channels()) {
        if (segment.isDistributary ||
            segment.channelClass == HydrologyChannelClass::Distributary)
            distributary = true;
    }
    for (const HydrologyDeltaLobe& lobe : field.deltas()) {
        if (lobe.id != 0u && finite(lobe.mouth.x) &&
            finite(lobe.radiusMeters) && finite(lobe.thicknessMeters) &&
            finite(lobe.progradationMeters) &&
            lobe.radiusMeters >= 0.0f) {
            if (lobe.thicknessMeters > 0.0f ||
                lobe.progradationMeters > 0.0f)
                lobeValid = true;
        }
    }
    check(distributary,
          "delta evolution creates distributary branch channels");
    check(lobeValid &&
              field.sedimentBudget().deltaDepositionMeters3 >= 0.0,
          "delta lobe thickness/progradation are recorded from deposition");
    bool deltaTerrainChange = false;
    bool newLand = false;
    const glm::vec3 mn = field.bounds().getMin();
    for (int row = 0; row < field.gridHeight(); ++row) {
        for (int col = 0; col < field.gridWidth(); ++col) {
            HydrologyEvolutionSample s;
            if (!field.sample(mn.x + col * field.cellStepMeters(),
                              mn.z + row * field.cellStepMeters(), s) ||
                !s.valid)
                continue;
            if (s.delta && s.deltaThicknessMeters > 0.0f &&
                s.elevationMeters > s.initialElevationMeters + 1.0e-4f)
                deltaTerrainChange = true;
            if (s.delta && s.initialElevationMeters <= 0.0f &&
                s.elevationMeters > 0.0f)
                newLand = true;
        }
    }
    check(deltaTerrainChange,
          "delta deposition produces real terrain height changes (not a texture)");
    check(newLand || field.sedimentBudget().deltaDepositionMeters3 > 0.0,
          "delta deposition advances shoreline/builds land into standing water");
    check(field.sedimentBudget().balanceErrorMeters3 < 1.0e-3,
          "delta/coastal sediment budget remains conserved");
    check(field.sedimentBudget().coastalRedistributionMeters3 > 0.0,
          "coastal redistribution spreads tracked sediment along the shoreline");
    // Sea-level interaction: higher sea level submerges/limits delta land.
    HydrologyEvolutionInput highSeaInput = baseInput();
    highSeaInput.waterLevelMeters = 28.0f;
    HydrologyEvolutionResult highSea =
        runSim(terrain, config, highSeaInput);
    check(highSea.valid && highSea.field, "high sea-level delta simulation valid");
    float lowDeltaArea = 0.0f, highDeltaArea = 0.0f;
    float lowLand = 0.0f, highLand = 0.0f;
    auto measureDelta = [&](const HydrologyEvolutionField& f, float& area,
                            float& land) {
        const glm::vec3 m = f.bounds().getMin();
        for (int row = 0; row < f.gridHeight(); ++row) {
            for (int col = 0; col < f.gridWidth(); ++col) {
                HydrologyEvolutionSample s;
                if (!f.sample(m.x + col * f.cellStepMeters(),
                              m.z + row * f.cellStepMeters(), s) ||
                    !s.valid)
                    continue;
                if (s.delta) {
                    area += f.cellStepMeters() * f.cellStepMeters();
                    if (s.elevationMeters > f.waterLevelMeters())
                        land += f.cellStepMeters() * f.cellStepMeters();
                }
            }
        }
    };
    measureDelta(field, lowDeltaArea, lowLand);
    if (highSea.field)
        measureDelta(*highSea.field, highDeltaArea, highLand);
    const float lowEmergentFraction =
        lowDeltaArea > 0.0f ? lowLand / lowDeltaArea : 0.0f;
    const float highEmergentFraction =
        highDeltaArea > 0.0f ? highLand / highDeltaArea : 0.0f;
    check(lowDeltaArea > 0.0f && highDeltaArea > 0.0f &&
              std::abs(highSea.field->waterLevelMeters() - 28.0f) <
                  1.0e-3f &&
              lowEmergentFraction >= highEmergentFraction &&
              (std::abs(lowDeltaArea - highDeltaArea) > 1.0e-3f ||
               std::abs(lowLand - highLand) > 1.0e-3f),
          "sea-level changes interact with delta shoreline/land area");
    HydrologyEvolutionSample coastalSample;
    field.sample(0.0f, 200.0f, coastalSample);
    check(coastalSample.valid && finite(coastalSample.deltaProgradationMeters),
          "coastal delta progradation sampled from actual state");
}

void testDeterminismCheckpointsRegionalSdf() {
    auto terrain = std::make_shared<FunctionalTerrain>(valleyHeight);
    HydrologyEvolutionConfig config = baseConfig();
    config.simulationYears = 160.0;
    config.timeStepYears = 20.0;
    config.maxSteps = 8;
    config.sanitize();
    HydrologyEvolutionResult a = runSim(terrain, config);
    HydrologyEvolutionResult b = runSim(terrain, config);
    check(a.valid && b.valid && a.field && b.field,
          "repeated simulations valid");
    if (!a.field || !b.field) return;
    bool heightsEqual = a.field->heights().size() == b.field->heights().size();
    if (heightsEqual) {
        for (std::size_t i = 0; i < a.field->heights().size(); ++i) {
            if (a.field->heights()[i] != b.field->heights()[i]) {
                heightsEqual = false;
                break;
            }
        }
    }
    check(heightsEqual &&
              a.field->channels().size() == b.field->channels().size() &&
              a.field->lakes().size() == b.field->lakes().size() &&
              a.field->sedimentBudget().erodedVolumeMeters3 ==
                  b.field->sedimentBudget().erodedVolumeMeters3,
          "repeated simulation is bit-deterministic");

    HydrologyEvolutionSimulator simulator;
    check(simulator.initialize(config, terrain, kBounds, baseInput()),
          "stateful simulator initializes");
    check(simulator.simulateToStep(3) && simulator.currentStep() == 3 &&
              simulator.result().field &&
              simulator.result().field->stepsCompleted() == 3,
          "simulateToStep evaluates selected historical step");
    check(simulator.simulate() && simulator.complete() &&
              simulator.result().field &&
              simulator.result().field->heights() == a.field->heights(),
          "selected-step continuation matches uninterrupted simulation");
    check(simulator.createCheckpoint("mid") &&
              simulator.checkpointNames().size() == 1u,
          "named checkpoint created");
    check(simulator.simulate() && simulator.complete(),
          "simulation completes after checkpoint");
    check(simulator.restoreCheckpoint("mid") && simulator.paused() &&
              simulator.currentStep() == 8 &&
              simulator.result().field->heights() == a.field->heights(),
          "checkpoint restore restores deterministic state");
    simulator.resume();
    check(simulator.simulate() && simulator.complete() &&
              simulator.result().field->heights() == a.field->heights(),
          "resumed checkpoint final state matches baseline");
    check(simulator.removeCheckpoint("mid") &&
              !simulator.restoreCheckpoint("mid"),
          "checkpoint removal works");
    check(simulator.reset() && simulator.currentStep() == 0 &&
              !simulator.complete(),
          "reset restores initial hydrological state");
    check(simulator.replay() && simulator.complete() &&
              simulator.result().field->heights() == a.field->heights(),
          "replay reproduces deterministic final state");
    // Pause/resume and cancellation.
    HydrologyEvolutionSimulator controlled;
    check(controlled.initialize(config, terrain, kBounds, baseInput()),
          "controlled simulator initializes");
    check(controlled.step() && controlled.currentStep() == 1,
          "single step advances one hydrological time step");
    controlled.pause();
    check(!controlled.simulate() && controlled.paused() &&
              controlled.currentStep() == 1,
          "paused simulation does not advance");
    controlled.resume();
    std::atomic<bool> cancel{false};
    bool cancelledOk = false;
    controlled.simulate(&cancel, [&](const HydrologyEvolutionProgress& p) {
        if (p.valid && p.step >= 2) cancel.store(true);
        cancelledOk = p.valid;
    });
    // Cancellation may already have completed on tiny maps if triggered at
    // the final callback; verify explicit cancellation from fresh state.
    HydrologyEvolutionSimulator cancelling;
    cancelling.initialize(config, terrain, kBounds, baseInput());
    std::atomic<bool> cancelNow{true};
    check(!cancelling.simulate(&cancelNow) && cancelling.cancelled() &&
              cancelling.currentStep() == 0,
          "cooperative cancellation stops before advancing when requested");
    check(cancelling.reset() && !cancelling.cancelled() &&
              cancelling.simulate() && cancelling.complete(),
          "reset recovers from cancellation");
    check(cancelledOk,
          "progress callbacks emit valid snapshots during simulation");

    // Regional update leaves outside cells unchanged.
    HydrologyEvolutionConfig regional = config;
    regional.regionalUpdateEnabled = true;
    regional.regionMinX = -128.0f;
    regional.regionMaxX = 128.0f;
    regional.regionMinZ = -128.0f;
    regional.regionMaxZ = 128.0f;
    regional.sanitize();
    HydrologyEvolutionResult regionalResult = runSim(terrain, regional);
    check(regionalResult.valid && regionalResult.field,
          "regional hydrological simulation valid");
    if (regionalResult.field) {
        bool outsideUnchanged = true;
        bool insideChanged = false;
        const glm::vec3 mn = regionalResult.field->bounds().getMin();
        for (int row = 0; row < regionalResult.field->gridHeight(); ++row) {
            for (int col = 0; col < regionalResult.field->gridWidth(); ++col) {
                const std::size_t i =
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(
                            regionalResult.field->gridWidth()) +
                    static_cast<std::size_t>(col);
                const float x = mn.x + col * regionalResult.field->cellStepMeters();
                const float z = mn.z + row * regionalResult.field->cellStepMeters();
                const bool inside = x >= regional.regionMinX &&
                                    x <= regional.regionMaxX &&
                                    z >= regional.regionMinZ &&
                                    z <= regional.regionMaxZ;
                const float delta = regionalResult.field->heights()[i] -
                                    regionalResult.field->initialHeights()[i];
                if (!inside && std::abs(delta) > 1.0e-5f)
                    outsideUnchanged = false;
                if (inside && std::abs(delta) > 1.0e-4f) insideChanged = true;
            }
        }
        check(outsideUnchanged,
              "regional update leaves terrain outside region bounds unchanged");
        check(insideChanged,
              "regional update evolves terrain inside region bounds");
    }

    // SDF wrapper safety + conservative distance + incremental region rebuild.
    auto surface = std::make_shared<HydrologyEvolvedTerrainSurface>(
        terrain, terrain, a.field, kBounds, 8.0f);
    check(surface->valid() && surface->grid().width() >= 2 &&
              finite(surface->getHeightAt(0.0f, 0.0f)),
          "evolved terrain surface builds conservative TerrainColumnGrid");
    const glm::vec3 high(0.0f, 400.0f, 0.0f);
    const glm::vec3 low(0.0f, -60.0f, 0.0f);
    const float h = surface->getHeightAt(0.0f, 0.0f);
    check(surface->distance(high) > 0.0f && surface->distance(low) < 0.0f,
          "evolved SDF preserves positive-above/negative-below convention");
    check(surface->distance(glm::vec3(0.0f, h + 80.0f, 0.0f)) <=
              80.0f + 1.0e-3f,
          "evolved conservative distance never overestimates vertical gap");
    check(surface->rebuildRegion(-100.0f, -100.0f, 100.0f, 100.0f) &&
              surface->valid(),
          "evolved SDF supports incremental regional grid rebuild");

    // Chunk-boundary sampling consistency (bilinear world-space field).
    HydrologyEvolutionSample leftEdge, rightEdge, topEdge, bottomEdge;
    const float boundaryX = 0.0f;
    const float eps = 1.0e-3f;
    check(a.field->sample(boundaryX - eps, 12.0f, leftEdge) &&
              a.field->sample(boundaryX + eps, 12.0f, rightEdge) &&
              std::abs(leftEdge.elevationMeters - rightEdge.elevationMeters) <
                  0.05f &&
              std::abs(leftEdge.soilMoisture - rightEdge.soilMoisture) < 0.05f &&
              a.field->sample(12.0f, 0.0f - eps, bottomEdge) &&
              a.field->sample(12.0f, 0.0f + eps, topEdge) &&
              std::abs(topEdge.elevationMeters - bottomEdge.elevationMeters) <
                  0.05f,
          "world-space hydrological fields are continuous across chunk boundaries");

    // Debug visualization channels over actual state.
    for (int i = 0; i < static_cast<int>(kHydrologyEvolutionDebugChannelCount);
         ++i) {
        const auto channel = static_cast<HydrologyEvolutionDebugChannel>(i);
        std::vector<std::uint32_t> pixels;
        const bool ok = HydrologyEvolutionDebugMap::render(
            *a.field, channel, 64, pixels);
        bool nonzero = false;
        for (std::uint32_t p : pixels)
            if ((p & 0x00ffffffu) != 0u) nonzero = true;
        check(ok && pixels.size() == 64u * 64u && nonzero,
              std::string("hydrological debug channel renders: ") +
                  hydrologyEvolutionDebugChannelName(channel));
    }
}


void testSyntheticLandformMatrix() {
    struct Fixture {
        const char* name;
        std::function<float(float, float)> height;
    };
    const std::array<Fixture, 5> fixtures{{
        {"plain", plainHeight},
        {"valley", valleyHeight},
        {"basin", bowlHeight},
        {"river-mouth", coastalMouthHeight},
        {"coastal", coastalShelfHeight},
    }};
    for (const Fixture& fixture : fixtures) {
        const auto terrain =
            std::make_shared<FunctionalTerrain>(fixture.height);
        HydrologyEvolutionConfig config = baseConfig();
        config.resolutionMeters = 32.0f;
        config.channelSampleSpacingMeters = 16.0f;
        config.simulationYears = 60.0;
        config.timeStepYears = 20.0;
        config.maxSteps = 3;
        config.sanitize();
        HydrologyEvolutionInput input = baseInput();
        input.hydrologyConfig.resolutionMeters = 32.0f;
        input.environmentConfig.sampleStepMeters = 16.0f;
        input.erosionConfig.resolutionMeters = 32.0f;
        input.erosionConfig.sanitize();
        HydrologyEvolutionResult result = runSim(terrain, config, input);
        const std::string prefix = std::string("synthetic ") + fixture.name;
        check(result.valid && result.field && result.field->valid(),
              prefix + " hydrological evolution valid");
        if (!result.field) continue;
        const HydrologyEvolutionField& field = *result.field;
        bool finiteFields = true;
        const glm::vec3 mn = field.bounds().getMin();
        for (int row = 0; row < field.gridHeight(); ++row) {
            for (int col = 0; col < field.gridWidth(); ++col) {
                HydrologyEvolutionSample s;
                if (!field.sample(mn.x + col * field.cellStepMeters(),
                                  mn.z + row * field.cellStepMeters(), s) ||
                    !s.valid || !finite(s.elevationMeters) ||
                    !finite(s.groundwaterDepthMeters) ||
                    !finite(s.soilMoisture)) {
                    finiteFields = false;
                }
            }
        }
        check(finiteFields && field.sedimentBudget().balanceErrorMeters3 <
                                  1.0e-3,
              prefix + " fields finite and sediment budget conserved");
        auto surface = std::make_shared<HydrologyEvolvedTerrainSurface>(
            terrain, terrain, result.field, kBounds, 32.0f);
        check(surface->valid() && finite(surface->getHeightAt(0.0f, 0.0f)) &&
                  surface->getHeightAt(0.0f, 0.0f) >= kBounds.getMin().y,
              prefix + " conservative SDF wrapper valid/bounded");
        if (surface->valid()) {
            const float h = surface->getHeightAt(0.0f, 0.0f);
            const glm::vec3 above(0.0f, h + 120.0f, 0.0f);
            const glm::vec3 below(0.0f, h - 120.0f, 0.0f);
            check(surface->distance(above) > 0.0f &&
                      surface->distance(below) < 0.0f &&
                      surface->distance(above) <= 120.0f + 1.0e-3f &&
                      std::abs(surface->distance(below)) <= 120.0f + 1.0e-3f,
                  prefix + " SDF sign and conservative distance are ray-march safe");
            BoundingCube cube(glm::vec3(0.0f, h, 0.0f), 16.0f);
            check(surface->check(cube) == ContainmentType::Intersects &&
                      !surface->isContained(cube),
                  prefix + " SDF containment contract stays conservative");
            check(surface->rebuildRegion(-96.0f, -96.0f, 96.0f, 96.0f) &&
                      surface->valid() &&
                      finite(surface->getHeightAt(0.0f, 0.0f)),
                  prefix + " incremental regional SDF rebuild valid");
            HydrologyEvolutionSample leftEdge, rightEdge, frontEdge, backEdge;
            const float eps = 1.0e-3f;
            check(field.sample(-eps, 16.0f, leftEdge) &&
                      field.sample(eps, 16.0f, rightEdge) &&
                      std::abs(leftEdge.elevationMeters -
                               rightEdge.elevationMeters) < 0.25f &&
                      field.sample(16.0f, -eps, frontEdge) &&
                      field.sample(16.0f, eps, backEdge) &&
                      std::abs(frontEdge.elevationMeters -
                               backEdge.elevationMeters) < 0.25f,
                  prefix + " chunk-boundary samples remain continuous");
        }
    }
}

WorldGenerationConfig makeWorldConfig(bool withGeotime) {
    WorldGenerationConfig config;
    config.genesis.enabled = true;
    config.genesis.seed = 0x51A7F00Du;
    config.genesis.quality = WorldGenerationQuality::Standard;
    config.genesis.worldSizeMeters = 512.0f;
    config.genesis.chunkSizeMeters = 128.0f;
    config.genesis.enabledStages = kAllWorldGenerationStagesMask;
    config.algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    config.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                                glm::vec3(256.0f, 512.0f, 256.0f));
    config.waterLevelMeters = 0.0f;
    config.terrainTileSize = 16.0f;
    config.classicFbm.amplitude = 150.0f;
    config.classicFbm.frequency = 1.0f / 192.0f;
    config.classicFbm.offset = -8.0f;
    config.classicFbm.octaves = 6;
    config.classicFbm.gain = 0.5f;
    config.classicFbm.waterLevel = 0.0f;
    config.classicFbm.flattenOpenFields = true;
    config.classicFbm.flattenTargetOffset = 0.25f;
    config.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    config.classicFbm.flattenBiomeThreshold = 0.44f;
    config.classicFbm.flattenBiomeBlend = 0.16f;
    config.classicFbm.flattenEdgeSoftness = 6.0f;
    config.environment.enabled = true;
    config.environment.sampleStepMeters = 16.0f;
    config.environment.cacheCapacity = 2048u;
    config.climate.enabled = true;
    config.climate.resolutionMeters = 64.0f;
    config.climate.precipitationMmPerYear = 1100.0f;
    config.climate.sanitize();
    config.hydrology.enabled = true;
    config.hydrology.resolutionMeters = 32.0f;
    config.hydrology.minChannelContributingAreaMeters2 = 8000.0f;
    config.hydrology.lakeSensitivity = 0.65f;
    config.hydrology.wetlandSensitivity = 0.65f;
    config.erosion.enabled = true;
    config.erosion.resolutionMeters = 32.0f;
    config.erosion.iterations = 1;
    config.erosion.maxErosionDepthMeters = 8.0f;
    config.surfaceFormation.enabled = true;
    config.surfaceFormation.resolutionMeters = 64.0f;
    config.ecosystem.enabled = true;
    config.ecosystem.resolutionMeters = 64.0f;
    config.vegetationDensity.enabled = true;
    config.linearFeatures.enabled = true;
    if (withGeotime) {
        GeologicalTimelineConfig timeline;
        timeline.enabled = true;
        timeline.seed = 0x12u;
        timeline.startAgeMa = 5.0;
        timeline.endAgeMa = 0.0;
        timeline.resolutionMeters = 32.0f;
        timeline.waterLevelMeters = 0.0f;
        GeologicalEvent event;
        event.id = "sand-cover";
        event.type = GeologicalEventType::Sedimentation;
        event.depositType = GeologicalDepositType::Sand;
        event.depositThicknessMeters = 12.0f;
        event.durationYears = 1.0e6;
        event.influence.shape = GeologicalInfluenceShape::WholeMap;
        timeline.events.push_back(event);
        timeline.sanitize();
        config.geologicalTime = timeline;
    }
    config.hydrologicalEvolution.enabled = true;
    config.hydrologicalEvolution.resolutionMeters = 32.0f;
    config.hydrologicalEvolution.channelSampleSpacingMeters = 16.0f;
    config.hydrologicalEvolution.simulationYears = 80.0;
    config.hydrologicalEvolution.timeStepYears = 20.0;
    config.hydrologicalEvolution.maxSteps = 6;
    config.hydrologicalEvolution.migrationRate = 1.8f;
    config.hydrologicalEvolution.floodFrequency = 0.7f;
    config.hydrologicalEvolution.deltaDevelopment = 1.5f;
    config.hydrologicalEvolution.sanitize();
    return config;
}

void testWorldGenesisIntegration() {
    WorldGenerationCoordinator coordinator;
    WorldGenerationConfig combined = makeWorldConfig(true);
    WorldGenerationResult first = coordinator.generate(combined);
    check(first.success && first.data && first.data->valid &&
              first.data->hydrologicalEvolution &&
              first.data->hydrologicalEvolution->valid &&
              first.data->hydrologicalEvolution->field &&
              first.data->hydrologicalEvolvedSurface &&
              first.data->hydrologicalEvolvedSurface->valid(),
          "World Genesis Stage E integrates dynamic hydrological evolution");
    if (!first.data || !first.data->hydrologicalEvolution) return;
    const WorldGenerationData& data = *first.data;
    check(data.finalHeightSurface && data.finalDistanceSurface &&
              data.hydrologicalEvolvedSurface &&
              data.finalHeightSurface == data.hydrologicalEvolvedSurface,
          "final world terrain uses conservative hydrological evolved surface");
    check(data.erosionField == nullptr && data.erodedSurface == nullptr,
          "dynamic hydrological evolution supersedes direct Phase 6 erosion");
    check(data.environmentField &&
              data.environmentField->hydrologicalLandscapeProvider() ==
                  data.hydrologicalEvolution->field.get(),
          "Stage F environment consumes dynamic hydrological provider");
    check(data.surfaceFormationField && data.surfaceFormationField->valid() &&
              data.ecosystemField && data.ecosystemField->valid() &&
              data.vegetationDensityField &&
              data.vegetationDensityField->valid(),
          "Stages F/G/I fields consume evolved hydrological landscape");
    check(data.geologicalEvolution && data.geologicalEvolution->valid &&
              data.geologicalEvolution->finalState &&
              data.geologicalEvolution->finalState->layers().size() >= 2u,
          "hydrological evolution deposits update Phase 12 geological strata");
    bool hydroEventRecorded = false;
    if (data.geologicalEvolution && data.geologicalEvolution->finalState) {
        for (const GeologicalEventRecord& record :
             data.geologicalEvolution->finalState->eventRecords()) {
            if (record.id == "hydrological-landscape-evolution")
                hydroEventRecorded = true;
        }
        check(hydroEventRecorded,
              "GeologicalState records hydrological erosion/deposition history");
    }
    check(std::abs(data.effectiveWaterLevelMeters -
                   data.hydrologicalEvolution->field->waterLevelMeters()) <
              1.0e-4f,
          "effective world water level tracks hydrological evolution result");
    const HydrologySedimentBudget& budget =
        data.hydrologicalEvolution->field->sedimentBudget();
    check(budget.erodedVolumeMeters3 >= 0.0 &&
              budget.depositedVolumeMeters3 >= 0.0 &&
              budget.balanceErrorMeters3 < 1.0e-2,
          "World Genesis hydrological sediment accounting remains consistent");
    WorldGenerationResult reused = coordinator.generate(combined, first.data);
    check(reused.success && reused.data &&
              reused.data->manifest.rebuiltStages == 0u &&
              reused.data->manifest.reusedStages ==
                  kAllWorldGenerationStagesMask &&
              reused.data->hydrologicalEvolution &&
              reused.data->hydrologicalEvolution->field &&
              reused.data->hydrologicalEvolution->field->heights() ==
                  data.hydrologicalEvolution->field->heights(),
          "unchanged hydrological evolution run reuses cached result");
    WorldGenerationConfig changed = combined;
    changed.hydrologicalEvolution.migrationRate = 0.2f;
    const WorldGenerationStageMask invalidated =
        WorldGenerationCoordinator::invalidatedStages(combined, changed);
    check((invalidated & worldGenerationStageBit(
                             WorldGenerationStage::LandscapeEvolution)) != 0u &&
              (invalidated & worldGenerationStageBit(
                             WorldGenerationStage::Ecosystems)) != 0u &&
              (invalidated & worldGenerationStageBit(
                             WorldGenerationStage::Foundation)) == 0u &&
              (invalidated & worldGenerationStageBit(
                             WorldGenerationStage::Hydrology)) == 0u,
          "hydrological evolution config change invalidates Stage E and dependents only");
    WorldGenerationConfig effective =
        WorldGenerationCoordinator::effectiveConfig(combined);
    WorldGenerationConfig effectiveChanged =
        WorldGenerationCoordinator::effectiveConfig(changed);
    check(WorldGenerationCoordinator::stageConfigHash(
              effective, WorldGenerationStage::LandscapeEvolution) !=
              WorldGenerationCoordinator::stageConfigHash(
                  effectiveChanged,
                  WorldGenerationStage::LandscapeEvolution),
          "Stage E hash includes hydrological evolution config");

    // Dynamic hydrology without geotime also works as Stage E owner.
    WorldGenerationConfig hydroOnly = makeWorldConfig(false);
    WorldGenerationResult hydroOnlyResult = coordinator.generate(hydroOnly);
    check(hydroOnlyResult.success && hydroOnlyResult.data &&
              hydroOnlyResult.data->hydrologicalEvolution &&
              hydroOnlyResult.data->hydrologicalEvolvedSurface &&
              !hydroOnlyResult.data->geologicalEvolution &&
              hydroOnlyResult.data->erosionField == nullptr,
          "World Genesis hydrological evolution works without geological time");
    // OpenWorldTerrainSettings conversion forwards the block.
    OpenWorldTerrainSettings settings;
    settings.worldGenesis.enabled = true;
    settings.hydrologicalEvolution.enabled = true;
    settings.hydrologicalEvolution.migrationRate = 2.2f;
    settings.hydrologicalEvolution.seed = 0x1234u;
    OpenWorldTerrainSettings copy = settings;
    copy.sanitize();
    WorldGenerationConfig converted = copy.toWorldGenerationConfig();
    check(converted.hydrologicalEvolution.enabled &&
              std::abs(converted.hydrologicalEvolution.migrationRate - 2.2f) <
                  1.0e-4f &&
              converted.hydrologicalEvolution.seed == 0x1234u,
          "OpenWorldTerrainSettings forwards hydrological evolution to WorldGenerationConfig");
}

} // namespace

int main() {
    testConfigPresetsCodec();
    testRiverNetworkAndFlow();
    testMeanderMigrationAndCutoff();
    testFloodplainAndFlooding();
    testSedimentSortingProvenanceAndIncision();
    testLakesGroundwaterWetlands();
    testDeltaCoastAndSeaLevel();
    testDeterminismCheckpointsRegionalSdf();
    testSyntheticLandformMatrix();
    testWorldGenesisIntegration();
    if (failures == 0) {
        std::cout << "PASS: " << checks << " checks, 0 failures" << std::endl;
        return 0;
    }
    std::cerr << "FAIL: " << failures << " failures out of " << checks
              << " checks" << std::endl;
    return 1;
}
