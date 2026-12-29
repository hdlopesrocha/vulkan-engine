#include "src/world/worldgen/WorldGenerationCoordinator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/erosion/ErodedTerrainSurface.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/geotime/GeologicalEvolvedTerrainSurface.hpp"
#include "src/world/hydrology/HydrologyEvolutionSimulator.hpp"
#include "src/world/hydrology/HydrologyEvolvedTerrainSurface.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"
#include "src/world/worldgen/WorldGenerationSeed.hpp"
#include "src/world/worldgen/WorldIdentity.hpp"

namespace {

using Clock = std::chrono::steady_clock;

float clampf(float value, float lo, float hi) {
    if (!std::isfinite(value)) return lo;
    return std::clamp(value, lo, hi);
}

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

std::uint64_t mixHash(std::uint64_t h, std::uint64_t value) {
    h ^= worldGenerationSplitMix64(value + 0x9E3779B97F4A7C15ULL +
                                   (h << 6u) + (h >> 2u));
    return h;
}

std::uint64_t hashString(std::uint64_t h, const std::string& text) {
    for (unsigned char c : text)
        h = mixHash(h, static_cast<std::uint64_t>(c));
    return h;
}

void setNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value number;
    number.type = geojson::Value::Type::Number;
    number.number = value;
    documentJsonSetMember(object, key, std::move(number));
}

void setBool(geojson::Value& object, const char* key, bool value) {
    geojson::Value flag;
    flag.type = geojson::Value::Type::Bool;
    flag.boolean = value;
    documentJsonSetMember(object, key, std::move(flag));
}

void setString(geojson::Value& object, const char* key, const char* value) {
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = value;
    documentJsonSetMember(object, key, std::move(text));
}

std::uint32_t floatBits(float value) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

float seededFloat(std::uint32_t seed) {
    return 1.0f + static_cast<float>(seed & 0x00FFFFFFu) / 64.0f;
}

bool stageEnabled(WorldGenerationStageMask mask, WorldGenerationStage stage) {
    return (mask & worldGenerationStageBit(stage)) != 0u;
}

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_acquire);
}

std::uint64_t stageJsonHash(const geojson::Value& value) {
    return static_cast<std::uint64_t>(documentJsonHash(value));
}

geojson::Value climateRuntimeJson(const ClimateConfig& climate) {
    geojson::Value obj;
    obj.type = geojson::Value::Type::Object;
    setNumber(obj, "season", static_cast<double>(climate.seasonPosition()));
    setNumber(obj, "temperatureOffsetC", climate.temperatureOffsetC);
    setNumber(obj, "precipitationIntensity", climate.precipitationIntensity);
    setNumber(obj, "cloudCoverage", climate.cloudCoverage);
    setNumber(obj, "windIntensity", climate.windIntensity);
    setNumber(obj, "solarExposureStrength", climate.solarExposureStrength);
    setNumber(obj, "snowAccumulation", climate.snowAccumulation);
    setNumber(obj, "snowMelt", climate.snowMelt);
    setNumber(obj, "snowlineOffsetMeters", climate.snowlineOffsetMeters);
    setNumber(obj, "weatherState", static_cast<double>(climate.weatherState));
    setNumber(obj, "weatherTransitionSeconds",
              climate.weatherTransitionSeconds);
    return obj;
}

geojson::Value stageConfigJson(const WorldGenerationConfig& config,
                               WorldGenerationStage stage) {
    geojson::Value obj;
    obj.type = geojson::Value::Type::Object;
    setString(obj, "stageAlgorithmVersion",
              worldGenerationStageAlgorithmVersion(stage));
    // World bounds affect every stage's grid/terrain extent.
    setNumber(obj, "boundsMinX", config.bounds.getMin().x);
    setNumber(obj, "boundsMinY", config.bounds.getMin().y);
    setNumber(obj, "boundsMinZ", config.bounds.getMin().z);
    setNumber(obj, "boundsMaxX", config.bounds.getMax().x);
    setNumber(obj, "boundsMaxY", config.bounds.getMax().y);
    setNumber(obj, "boundsMaxZ", config.bounds.getMax().z);
    switch (stage) {
        case WorldGenerationStage::Foundation: {
            setNumber(obj, "seed", static_cast<double>(config.genesis.seed));
            setString(obj, "algorithm",
                      config.algorithm ==
                              OpenWorldTerrainAlgorithm::FibonacciCurves
                          ? "fibonacci-curves"
                          : "classic-fbm");
            // The terrain parameter JSON is embedded through the complete
            // configuration fragment generated by WorldGenerationConfig. To
            // avoid a dependency on scenes, use a compact deterministic
            // terrain fragment from the public config snapshot.
            const geojson::Value full = config.toJson();
            if (const geojson::Value* classic = full.find("classicFbm"))
                documentJsonSetMember(obj, "classicFbm", *classic);
            if (const geojson::Value* fib = full.find("fibonacci"))
                documentJsonSetMember(obj, "fibonacci", *fib);
            break;
        }
        case WorldGenerationStage::GeologicalStructure:
            documentJsonSetMember(obj, "environmentField",
                                  config.environment.toJson());
            break;
        case WorldGenerationStage::Climate: {
            ClimateConfig bake = config.climate;
            // Runtime season/weather fields are owned by Environment
            // Preparation (Stage I) and must not invalidate hydrology/
            // erosion/ecosystems when they change.
            bake.season = ClimateSeason::Summer;
            bake.seasonTransition = 0.0f;
            bake.weatherState = ClimateWeatherState::Clear;
            bake.weatherTransitionSeconds = 2.5f;
            bake.temperatureOffsetC = 0.0f;
            documentJsonSetMember(obj, "climate", bake.toJson());
            break;
        }
        case WorldGenerationStage::Hydrology:
            documentJsonSetMember(obj, "hydrology", config.hydrology.toJson());
            break;
        case WorldGenerationStage::LandscapeEvolution:
            documentJsonSetMember(obj, "erosion", config.erosion.toJson());
            documentJsonSetMember(obj, "geologicalTime",
                                  config.geologicalTime.toJson());
            documentJsonSetMember(obj, "hydrologicalEvolution",
                                  config.hydrologicalEvolution.toJson());
            break;
        case WorldGenerationStage::SurfaceFormation: {
            SurfaceFormationConfig surface = config.surfaceFormation;
            // Presentation-only appearance hint: changing it must not
            // regenerate terrain/surface/ecosystem stages.
            surface.materialTint = SurfaceFormationConfig{}.materialTint;
            documentJsonSetMember(obj, "surfaceFormation", surface.toJson());
            break;
        }
        case WorldGenerationStage::Ecosystems:
            documentJsonSetMember(obj, "ecosystem",
                                  config.ecosystem.toJson());
            documentJsonSetMember(obj, "ecologicalEvolution",
                                  config.ecologicalEvolution.toJson());
            documentJsonSetMember(obj, "wildlife", config.wildlife.toJson());
            documentJsonSetMember(obj, "insectEcology",
                                  config.insectEcology.toJson());
            break;
        case WorldGenerationStage::LinearFeatures:
            documentJsonSetMember(obj, "linearFeatures",
                                  config.linearFeatures.toJson());
            setBool(obj, "preserveAuthoredLinearFeatures",
                    config.genesis.preserveAuthoredLinearFeatures);
            break;
        case WorldGenerationStage::EnvironmentPreparation: {
            documentJsonSetMember(obj, "climateRuntime",
                                  climateRuntimeJson(config.climate));
            documentJsonSetMember(obj, "vegetationDensity",
                                  config.vegetationDensity.toJson());
            break;
        }
        default:
            break;
    }
    return obj;
}

std::uint64_t computeOutputId(std::uint64_t worldConfigHash,
                              WorldGenerationStage stage,
                              std::uint64_t stageHash,
                              std::uint16_t prerequisiteMask,
                              const std::array<std::uint64_t,
                                               kWorldGenerationStageCount>&
                                  outputs) {
    std::uint64_t h = worldGenerationSplitMix64(
        worldConfigHash ^ static_cast<std::uint64_t>(
                              static_cast<int>(stage) + 1));
    h = hashString(h, worldGenerationStageAlgorithmVersion(stage));
    h = mixHash(h, stageHash);
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        if ((prerequisiteMask & (1u << i)) != 0u)
            h = mixHash(h, outputs[static_cast<std::size_t>(i)]);
    }
    return h;
}

std::shared_ptr<const HeightFunction> makeGeologicalTerrain(
    const WorldGenerationConfig& config,
    std::shared_ptr<const HeightFunction> height,
    std::shared_ptr<const SignedDistanceFunction> distance,
    std::shared_ptr<const GeologicalTerrainSurface>& geologicalOut,
    std::string& error) {
    const glm::vec3 mn = config.bounds.getMin();
    const glm::vec3 mx = config.bounds.getMax();
    if (!std::isfinite(mn.x) || !std::isfinite(mn.z) ||
        !std::isfinite(mx.x) || !std::isfinite(mx.z) ||
        !(mx.x > mn.x) || !(mx.z > mn.z) || !(mx.y >= mn.y)) {
        error = "invalid world bounds";
        return {};
    }
    if (config.environment.formation.enabled) {
        auto geological = std::make_shared<GeologicalTerrainSurface>(
            height, distance, config.bounds, config.terrainTileSize,
            config.environment);
        if (!geological || !geological->valid()) {
            error = "geological formation surface unavailable";
            return {};
        }
        geologicalOut = geological;
        return geological;
    }
    geologicalOut.reset();
    return height;
}

bool buildEnvironmentalField(
    const WorldGenerationConfig& config,
    const std::shared_ptr<const HeightFunction>& height,
    const std::shared_ptr<const GeologicalTerrainSurface>& geological,
    const std::shared_ptr<const ClimateField>& climate,
    const std::shared_ptr<const HydrologyField>& hydrology,
    std::shared_ptr<EnvironmentalField>& out, std::string& error,
    float waterLevelMeters, const GeologicalExposureProvider* exposure = nullptr,
    const HydrologicalLandscapeProvider* hydrologicalProvider = nullptr) {
    if (!height) {
        error = "environmental field requires terrain";
        return false;
    }
    auto field = std::make_shared<EnvironmentalField>(
        height, config.bounds, config.environment, waterLevelMeters,
        geological ? geological->formation()
                   : std::shared_ptr<const GeologicalFormation>{},
        exposure, hydrologicalProvider);
    if (!field || !field->valid()) {
        error = "environmental field unavailable";
        return false;
    }
    if (climate && climate->valid()) field->attachClimateField(climate);
    if (hydrology && hydrology->valid())
        field->attachHydrologyField(hydrology);
    out = field;
    return true;
}

bool buildHydrology(
    const WorldGenerationConfig& config,
    const std::shared_ptr<const HeightFunction>& height,
    const std::shared_ptr<EnvironmentalField>& environment,
    const std::shared_ptr<const ClimateField>& climate,
    std::shared_ptr<const HydrologyField>& out, std::string& error,
    float waterLevelMeters) {
    if (!height || !environment || !environment->valid()) {
        error = "hydrology requires terrain and environmental field";
        return false;
    }
    HydrologyRunoffInput runoff;
    const HydrologyRunoffInput* runoffPtr = nullptr;
    if (climate && climate->valid()) {
        const glm::vec3 mn = config.bounds.getMin();
        const glm::vec3 mx = config.bounds.getMax();
        const float step = config.hydrology.resolutionMeters;
        const int cols = std::max(
            2, static_cast<int>(std::ceil((mx.x - mn.x) / step)) + 1);
        const int rows = std::max(
            2, static_cast<int>(std::ceil((mx.z - mn.z) / step)) + 1);
        if (climate->buildHydrologyRunoffInput(
                cols, rows, step, glm::vec2(mn.x, mn.z),
                climate->queryFromConfig(), runoff)) {
            runoffPtr = &runoff;
        }
    }
    auto hydro = std::make_shared<HydrologyField>(
        height, environment.get(), config.bounds, waterLevelMeters,
        config.hydrology, runoffPtr);
    if (!hydro || !hydro->valid()) {
        error = "hydrology field unavailable";
        return false;
    }
    out = hydro;
    return true;
}

bool buildFoundStage(const WorldGenerationConfig& config,
                     WorldGenerationData& data, std::string& error) {
    const glm::vec3 mn = config.bounds.getMin();
    const glm::vec3 mx = config.bounds.getMax();
    if (!std::isfinite(mn.x) || !std::isfinite(mn.z) ||
        !std::isfinite(mx.x) || !std::isfinite(mx.z) ||
        !std::isfinite(mn.y) || !std::isfinite(mx.y) || !(mx.x > mn.x) ||
        !(mx.z > mn.z) || !(mx.y >= mn.y)) {
        error = "invalid world bounds";
        return false;
    }
    std::shared_ptr<const HeightFunction> height;
    std::shared_ptr<const SignedDistanceFunction> distance;
    if (config.algorithm == OpenWorldTerrainAlgorithm::FibonacciCurves) {
        auto surface = std::make_shared<FibonacciTerrainSurface>(
            config.fibonacci, config.bounds,
            config.fibonacci.columnSamplingResolution);
        if (!surface) {
            error = "Fibonacci terrain surface unavailable";
            return false;
        }
        height = surface;
        distance = surface;
    } else {
        auto surface = std::make_shared<OpenWorldSurface>(
            config.classicFbm, config.bounds, config.terrainTileSize);
        if (!surface) {
            error = "Classic fBM terrain surface unavailable";
            return false;
        }
        height = surface;
        distance = surface;
    }
    data.baseHeightSurface = height;
    data.baseDistanceSurface = distance;
    data.finalHeightSurface = height;
    data.finalDistanceSurface = distance;
    return true;
}

bool buildGeologyStage(const WorldGenerationConfig& config,
                       std::shared_ptr<const HeightFunction> height,
                       std::shared_ptr<const SignedDistanceFunction> distance,
                       WorldGenerationData& data, std::string& error) {
    std::shared_ptr<const GeologicalTerrainSurface> geological;
    auto surface = makeGeologicalTerrain(config, std::move(height),
                                         std::move(distance), geological,
                                         error);
    if (!surface) return false;
    if (geological) data.geologicalSurface = geological;
    auto env = std::make_shared<EnvironmentalField>(
        surface, config.bounds, config.environment, config.waterLevelMeters,
        geological ? geological->formation()
                   : std::shared_ptr<const GeologicalFormation>{});
    if (!env || !env->valid()) {
        error = "environmental field unavailable";
        return false;
    }
    data.environmentField = env;
    data.finalHeightSurface = surface;
    data.finalDistanceSurface = geological ? std::static_pointer_cast<
                                                 const SignedDistanceFunction>(
                                                 geological)
                                           : data.baseDistanceSurface;
    return true;
}

bool buildClimateStage(const WorldGenerationConfig& config,
                       std::shared_ptr<const HeightFunction> height,
                       WorldGenerationData& data, std::string& error) {
    if (!data.environmentField || !data.environmentField->valid()) {
        error = "climate requires environmental field";
        return false;
    }
    auto climate = std::make_shared<ClimateField>(
        height, config.bounds, config.waterLevelMeters, config.climate,
        nullptr);
    if (!climate || !climate->valid()) {
        error = "climate field unavailable";
        return false;
    }
    data.climateField = climate;
    data.environmentField->attachClimateField(climate);
    return true;
}

bool buildHydrologyStage(const WorldGenerationConfig& config,
                         std::shared_ptr<const HeightFunction> height,
                         WorldGenerationData& data, std::string& error) {
    std::shared_ptr<const HydrologyField> hydro;
    if (!buildHydrology(config, height, data.environmentField,
                        data.climateField, hydro, error,
                        data.effectiveWaterLevelMeters))
        return false;
    data.hydrologyField = hydro;
    data.preErosionHydrology = hydro;
    data.environmentField->attachHydrologyField(hydro);
    return true;
}

bool runDynamicHydrologyEvolution(
    const WorldGenerationConfig& config,
    std::shared_ptr<const HeightFunction>& height,
    std::shared_ptr<const SignedDistanceFunction>& distance,
    WorldGenerationData& data, std::string& error,
    const std::atomic<bool>* cancel = nullptr) {
    if (!config.hydrologicalEvolution.enabled) return true;
    if (!height) {
        error = "hydrological evolution requires terrain";
        return false;
    }
    HydrologyEvolutionInput inputs;
    inputs.climate = data.climateField.get();
    inputs.environment = data.environmentField.get();
    inputs.initialHydrology = data.preErosionHydrology
        ? data.preErosionHydrology.get() : data.hydrologyField.get();
    inputs.geologicalState =
        data.geologicalEvolution && data.geologicalEvolution->finalState
            ? data.geologicalEvolution->finalState.get()
            : nullptr;
    inputs.hydrologyConfig = config.hydrology;
    inputs.environmentConfig = config.environment;
    inputs.erosionConfig = config.erosion;
    inputs.climateConfig = config.climate;
    inputs.waterLevelMeters = data.effectiveWaterLevelMeters;
    HydrologyEvolutionSimulator simulator;
    if (!simulator.initialize(config.hydrologicalEvolution, height,
                              config.bounds, inputs)) {
        error = "hydrological landscape initialization failed: " +
                simulator.lastError();
        return false;
    }
    if (!simulator.simulate(cancel)) {
        error = (simulator.cancelled()
                     ? "hydrological landscape simulation cancelled: "
                     : "hydrological landscape simulation failed: ") +
                simulator.lastError();
        return false;
    }
    HydrologyEvolutionResult result = simulator.result();
    if (!result.valid || !result.field) {
        error = "hydrological landscape produced no field";
        return false;
    }
    auto evolved = std::make_shared<HydrologyEvolvedTerrainSurface>(
        height, distance, result.field, config.bounds,
        config.terrainTileSize);
    if (!evolved || !evolved->valid()) {
        error = "hydrological evolved terrain surface unavailable";
        return false;
    }
    // Propagate real hydrological erosion/deposition into the existing
    // Phase 12 geological strata history when present (exposed layers and
    // alluvial/flood/delta layers stay consistent with the evolved terrain).
    if (data.geologicalEvolution && data.geologicalEvolution->finalState &&
        result.field->initialHeights().size() == result.field->heights().size()) {
        auto updatedState =
            std::make_shared<GeologicalState>(
                *data.geologicalEvolution->finalState);
        std::vector<float> delta(result.field->heights().size(), 0.0f);
        for (std::size_t i = 0; i < delta.size(); ++i) {
            delta[i] = result.field->heights()[i] -
                       result.field->initialHeights()[i];
        }
        if (updatedState->applySurfaceDeltaField(
                result.field->bounds(), result.field->gridWidth(),
                result.field->gridHeight(), delta,
                "hydrological-landscape-evolution",
                GeologicalDepositType::Alluvial)) {
            auto updatedEvolution = std::make_shared<
                GeologicalEvolutionResult>(*data.geologicalEvolution);
            updatedEvolution->finalState = updatedState;
            data.geologicalEvolution = updatedEvolution;
        }
    }
    data.hydrologicalEvolution =
        std::make_shared<const HydrologyEvolutionResult>(result);
    data.hydrologicalEvolvedSurface = evolved;
    height = evolved;
    distance = evolved;
    data.finalHeightSurface = height;
    data.finalDistanceSurface = distance;
    data.effectiveWaterLevelMeters = result.field->waterLevelMeters();
    const GeologicalState* geoState =
        data.geologicalEvolution && data.geologicalEvolution->finalState
            ? data.geologicalEvolution->finalState.get()
            : nullptr;
    std::shared_ptr<EnvironmentalField> evolvedEnv;
    if (!buildEnvironmentalField(config, height, data.geologicalSurface,
                                 data.climateField, data.hydrologyField,
                                 evolvedEnv, error,
                                 data.effectiveWaterLevelMeters, geoState,
                                 result.field.get()))
        return false;
    data.environmentField = evolvedEnv;
    std::shared_ptr<const HydrologyField> rebuiltHydrology;
    if (!buildHydrology(config, height, data.environmentField,
                        data.climateField, rebuiltHydrology, error,
                        data.effectiveWaterLevelMeters))
        return false;
    data.hydrologyField = rebuiltHydrology;
    data.environmentField->attachHydrologyField(rebuiltHydrology);
    return true;
}

bool buildErosionStage(const WorldGenerationConfig& config,
                       std::shared_ptr<const HeightFunction>& height,
                       std::shared_ptr<const SignedDistanceFunction>& distance,
                       WorldGenerationData& data, std::string& error,
                       const std::atomic<bool>* cancel = nullptr) {
    if (!height || !data.environmentField || !data.hydrologyField) {
        error = "landscape evolution requires terrain/environment/hydrology";
        return false;
    }
    if (config.geologicalTime.enabled) {
        GeologicalSimulationInputs inputs;
        inputs.environment = data.environmentField.get();
        inputs.climate = data.climateField.get();
        inputs.hydrology = data.preErosionHydrology
            ? data.preErosionHydrology.get() : data.hydrologyField.get();
        inputs.hydrologyConfig = config.hydrology;
        inputs.environmentConfig = config.environment;
        inputs.erosionConfig = config.erosion;
        GeologicalTimeMachine machine;
        if (!machine.initialize(config.geologicalTime, height, config.bounds,
                                inputs)) {
            error = "geological time initialization failed: " +
                    machine.lastError();
            return false;
        }
        if (!machine.simulate()) {
            error = "geological time simulation failed: " +
                    machine.lastError();
            return false;
        }
        GeologicalEvolutionResult evolution = machine.result();
        if (!evolution.valid || !evolution.finalState) {
            error = "geological time simulation produced no state";
            return false;
        }
        auto evolvedState = evolution.finalState;
        auto evolvedSurface = std::make_shared<GeologicalEvolvedTerrainSurface>(
            height, distance, evolvedState, config.bounds,
            config.terrainTileSize);
        if (!evolvedSurface || !evolvedSurface->valid()) {
            error = "geological evolved terrain surface unavailable";
            return false;
        }
        data.geologicalEvolution =
            std::make_shared<const GeologicalEvolutionResult>(
                std::move(evolution));
        data.geologicalEvolvedSurface = evolvedSurface;
        height = evolvedSurface;
        distance = evolvedSurface;
        data.finalHeightSurface = height;
        data.finalDistanceSurface = distance;
        data.erodedSurface.reset();
        data.erosionField.reset();
        data.effectiveWaterLevelMeters = evolvedState->seaLevelMeters();
        if (config.hydrologicalEvolution.enabled) {
            return runDynamicHydrologyEvolution(config, height, distance,
                                                 data, error, cancel);
        }
        // Explicit policy: after geological evolution rebuild the existing
        // environmental field and terrain-aware hydrology over the evolved
        // surface and final sea level, passing the actual strata exposure
        // provider so older units affect surface/soil/ecosystem fields.
        std::shared_ptr<EnvironmentalField> evolvedEnv;
        if (!buildEnvironmentalField(config, height, data.geologicalSurface,
                                     data.climateField, data.hydrologyField,
                                     evolvedEnv, error,
                                     data.effectiveWaterLevelMeters,
                                     evolvedState.get()))
            return false;
        data.environmentField = evolvedEnv;
        std::shared_ptr<const HydrologyField> rebuiltHydrology;
        if (!buildHydrology(config, height, data.environmentField,
                            data.climateField, rebuiltHydrology, error,
                            data.effectiveWaterLevelMeters))
            return false;
        data.hydrologyField = rebuiltHydrology;
        data.environmentField->attachHydrologyField(rebuiltHydrology);
        return true;
    }
    if (config.hydrologicalEvolution.enabled) {
        if (!runDynamicHydrologyEvolution(config, height, distance, data,
                                          error, cancel)) {
            return false;
        }
        return true;
    }
    auto erosion = std::make_shared<ErosionField>(
        height, data.environmentField.get(), data.hydrologyField.get(),
        config.bounds, config.waterLevelMeters, config.erosion);
    if (!erosion || !erosion->valid()) {
        error = "erosion field unavailable";
        return false;
    }
    auto eroded = std::make_shared<ErodedTerrainSurface>(
        height, distance, erosion, config.bounds, config.terrainTileSize);
    if (!eroded || !eroded->valid()) {
        error = "eroded terrain surface unavailable";
        return false;
    }
    data.erosionField = erosion;
    data.erodedSurface = eroded;
    height = eroded;
    distance = eroded;
    data.finalHeightSurface = height;
    data.finalDistanceSurface = distance;
    if (config.erosion.recalculateHydrology) {
        // Policy: explicit erosion -> hydrology recalculation boundary.
        auto oldHydrology = data.hydrologyField;
        if (oldHydrology && !data.preErosionHydrology)
            data.preErosionHydrology = oldHydrology;
        std::shared_ptr<EnvironmentalField> evolvedEnv;
        if (!buildEnvironmentalField(config, height, data.geologicalSurface,
                                     data.climateField,
                                     data.preErosionHydrology, evolvedEnv,
                                     error, config.waterLevelMeters))
            return false;
        data.environmentField = evolvedEnv;
        std::shared_ptr<const HydrologyField> rebuilt;
        if (!buildHydrology(config, height, data.environmentField,
                            data.climateField, rebuilt, error,
                            config.waterLevelMeters))
            return false;
        data.hydrologyField = rebuilt;
        data.environmentField->attachHydrologyField(rebuilt);
    }
    return true;
}

bool buildSurfaceStage(const WorldGenerationConfig& config,
                       const std::shared_ptr<const HeightFunction>& height,
                       const std::shared_ptr<const GeologicalTerrainSurface>&
                           geological,
                       WorldGenerationData& data, std::string& error) {
    if (!height) {
        error = "surface formation requires terrain";
        return false;
    }
    const GeologicalState* geoState = nullptr;
    if (data.geologicalEvolution && data.geologicalEvolution->finalState)
        geoState = data.geologicalEvolution->finalState.get();
    const HydrologyEvolutionField* hydroEvolution =
        data.hydrologicalEvolution && data.hydrologicalEvolution->field
            ? data.hydrologicalEvolution->field.get()
            : nullptr;
    std::shared_ptr<EnvironmentalField> finalEnv;
    if (!buildEnvironmentalField(config, height, geological, data.climateField,
                                 data.hydrologyField, finalEnv, error,
                                 data.effectiveWaterLevelMeters, geoState,
                                 hydroEvolution))
        return false;
    data.environmentField = finalEnv;
    const ErosionSampleProvider* erosionProvider = geoState
        ? static_cast<const ErosionSampleProvider*>(geoState)
        : (hydroEvolution
               ? static_cast<const ErosionSampleProvider*>(hydroEvolution)
               : nullptr);
    auto surface = std::make_shared<SurfaceFormationField>(
        finalEnv, data.hydrologyField, data.erosionField, data.climateField,
        config.bounds, data.effectiveWaterLevelMeters,
        config.surfaceFormation, erosionProvider, hydroEvolution);
    if (!surface || !surface->valid()) {
        error = "surface formation field unavailable";
        return false;
    }
    data.surfaceFormationField = surface;
    data.finalHeightSurface = height;
    return true;
}

bool buildEcosystemStage(const WorldGenerationConfig& config,
                         WorldGenerationData& data, std::string& error,
                         const std::atomic<bool>* cancel = nullptr) {
    if (!data.environmentField || !data.environmentField->valid()) {
        error = "ecosystem requires environmental field";
        return false;
    }
    if (config.ecosystem.enabled) {
        auto ecosystem = std::make_shared<EcosystemField>(
            data.environmentField, config.ecosystem,
            defaultEcosystemSpeciesProfiles(), data.surfaceFormationField.get());
        if (!ecosystem || !ecosystem->valid()) {
            error = "ecosystem field unavailable";
            return false;
        }
        data.ecosystemField = ecosystem;
    }
    if (config.ecologicalEvolution.enabled) {
        auto world = std::make_shared<EcologicalWorld>();
        if (!world->initialize(config.ecologicalEvolution,
                               data.environmentField,
                               data.surfaceFormationField.get(),
                               data.ecosystemField.get())) {
            error = "ecological evolution initialization failed: " +
                    world->lastError();
            return false;
        }
        if (!world->simulate(cancel)) {
            error = (world->cancelled()
                         ? "ecological evolution cancelled: "
                         : "ecological evolution failed: ") +
                    world->lastError();
            return false;
        }
        data.ecologicalWorld = world;
        data.ecologicalRenderSnapshot = world->createRenderSnapshot();
    }
    if (config.insectEcology.enabled) {
        auto insects = std::make_shared<InsectEcologyWorld>();
        InsectEcologyConfig insectConfig = config.insectEcology;
        const float warmupYears = insectConfig.initialSimulationYears;
        insectConfig.initialSimulationYears = 0.0f;
        if (!insects->initialize(insectConfig, data.environmentField,
                                 data.surfaceFormationField.get(),
                                 data.ecologicalWorld.get())) {
            error = "insect ecology initialization failed: " +
                    insects->lastError();
            return false;
        }
        if (warmupYears > 0.0f &&
            !insects->simulateYears(warmupYears, cancel)) {
            error = (insects->cancelled()
                         ? "insect ecology cancelled: "
                         : "insect ecology failed: ") +
                    insects->lastError();
            return false;
        }
        data.insectEcologyWorld = insects;
        data.insectRenderSnapshot = insects->createRenderSnapshot();
    }
    if (config.wildlife.enabled) {
        auto wildlife = std::make_shared<WildlifeWorld>();
        WildlifeConfig wildlifeConfig = config.wildlife;
        const float warmupYears = wildlifeConfig.initialSimulationYears;
        wildlifeConfig.initialSimulationYears = 0.0f;
        if (!wildlife->initialize(wildlifeConfig, data.environmentField,
                                  data.surfaceFormationField.get(),
                                  data.ecologicalWorld.get())) {
            error = "wildlife ecosystem initialization failed: " +
                    wildlife->lastError();
            return false;
        }
        if (data.insectEcologyWorld)
            wildlife->setInsectFoodProvider(data.insectEcologyWorld.get());
        if (warmupYears > 0.0f &&
            !wildlife->simulateYears(warmupYears, cancel)) {
            error = (wildlife->cancelled()
                         ? "wildlife ecosystem cancelled: "
                         : "wildlife ecosystem failed: ") +
                    wildlife->lastError();
            return false;
        }
        data.wildlifeWorld = wildlife;
        data.wildlifeRenderSnapshot = wildlife->createRenderSnapshot();
    }
    return true;
}

bool buildLinearStage(const WorldGenerationConfig& config,
                      std::shared_ptr<const HeightFunction>& height,
                      std::shared_ptr<const SignedDistanceFunction>& distance,
                      WorldGenerationData& data, std::string& error) {
    if (config.linearFeatures.features.empty() &&
        config.linearFeatures.routeRequests.empty()) {
        return true;
    }
    if (!height || !data.environmentField || !data.environmentField->valid()) {
        error = "linear features require terrain and environmental field";
        return false;
    }
    LinearFeatureConfig linear = config.linearFeatures;
    linear.sanitize();
    std::vector<LinearFeature> resolvedFeatures = linear.features;
    if (!linear.routeRequests.empty()) {
        resolvedFeatures = LinearRoutePlanner::resolveRequests(
            *data.environmentField, linear, resolvedFeatures);
    }
    linear.features = std::move(resolvedFeatures);
    linear.routeRequests.clear();
    linear.sanitize();
    auto network = LinearFeatureNetwork::build(
        linear, height, config.bounds, config.waterLevelMeters);
    if (!network || !network->valid()) {
        error = "linear feature network unavailable";
        return false;
    }
    data.linearFeatures = network;
    if (linear.terrainModificationEnabled) {
        auto roadSurface = std::make_shared<RoadModifiedTerrainSurface>(
            height, distance, network, config.bounds, config.terrainTileSize);
        if (!roadSurface || !roadSurface->valid()) {
            error = "road-modified terrain surface unavailable";
            return false;
        }
        data.roadSurface = roadSurface;
        height = roadSurface;
        distance = roadSurface;
        data.finalHeightSurface = height;
        data.finalDistanceSurface = distance;
    }
    return true;
}

bool buildEnvironmentPrepStage(
    const WorldGenerationConfig& config,
    std::shared_ptr<const HeightFunction> height,
    WorldGenerationData& data, std::string& error) {
    if (!height) {
        error = "environment preparation requires terrain";
        return false;
    }
    // Final runtime climate is rebuilt over the final (eroded/road) terrain
    // and current hydrology, matching the existing Open World final climate
    // refresh without creating a climate->erosion feedback cycle.
    if (config.climate.enabled) {
        auto finalClimate = std::make_shared<ClimateField>(
            height, config.bounds, data.effectiveWaterLevelMeters,
            config.climate, data.hydrologyField.get());
        if (!finalClimate || !finalClimate->valid()) {
            error = "final climate field unavailable";
            return false;
        }
        data.climateField = finalClimate;
    }
    const GeologicalState* geoState = nullptr;
    if (data.geologicalEvolution && data.geologicalEvolution->finalState)
        geoState = data.geologicalEvolution->finalState.get();
    const HydrologyEvolutionField* hydroEvolution =
        data.hydrologicalEvolution && data.hydrologicalEvolution->field
            ? data.hydrologicalEvolution->field.get()
            : nullptr;
    std::shared_ptr<EnvironmentalField> finalEnv;
    if (!buildEnvironmentalField(config, height, data.geologicalSurface,
                                 data.climateField, data.hydrologyField,
                                 finalEnv, error,
                                 data.effectiveWaterLevelMeters, geoState,
                                 hydroEvolution))
        return false;
    data.environmentField = finalEnv;
    auto vegetation = std::make_shared<VegetationDensityField>(
        finalEnv, config.vegetationDensity, defaultVegetationProfiles(),
        data.linearFeatures);
    if (!vegetation || !vegetation->valid()) {
        error = "vegetation density field unavailable";
        return false;
    }
    data.vegetationDensityField = vegetation;
    WorldEnvironmentPreparation prep;
    prep.valid = true;
    prep.seasonPosition = config.climate.seasonPosition();
    prep.weatherState = config.climate.weatherState;
    prep.temperatureOffsetC = config.climate.temperatureOffsetC;
    prep.precipitationIntensity = config.climate.precipitationIntensity;
    prep.cloudCoverage = config.climate.cloudCoverage;
    prep.windIntensity = config.climate.windIntensity;
    prep.solarExposureStrength = config.climate.solarExposureStrength;
    prep.snowAccumulation = config.climate.snowAccumulation;
    prep.snowMelt = config.climate.snowMelt;
    prep.snowlineOffsetMeters = config.climate.snowlineOffsetMeters;
    prep.materialTint = config.surfaceFormation.materialTint;
    data.environmentPreparation = prep;
    data.finalHeightSurface = height;
    return true;
}

void copyReusedStageOutput(WorldGenerationStage stage,
                           const WorldGenerationData& previous,
                           WorldGenerationData& data) {
    data.effectiveWaterLevelMeters = previous.effectiveWaterLevelMeters;
    switch (stage) {
        case WorldGenerationStage::Foundation:
            data.baseHeightSurface = previous.baseHeightSurface;
            data.baseDistanceSurface = previous.baseDistanceSurface;
            data.finalHeightSurface = previous.baseHeightSurface;
            data.finalDistanceSurface = previous.baseDistanceSurface;
            break;
        case WorldGenerationStage::GeologicalStructure:
            data.geologicalSurface = previous.geologicalSurface;
            data.environmentField = previous.environmentField;
            data.finalHeightSurface = data.geologicalSurface
                ? std::static_pointer_cast<const HeightFunction>(
                      data.geologicalSurface)
                : data.baseHeightSurface;
            data.finalDistanceSurface = data.geologicalSurface
                ? std::static_pointer_cast<const SignedDistanceFunction>(
                      data.geologicalSurface)
                : data.baseDistanceSurface;
            break;
        case WorldGenerationStage::Climate:
            data.climateField = previous.climateField;
            break;
        case WorldGenerationStage::Hydrology:
            data.hydrologyField = previous.preErosionHydrology
                ? previous.preErosionHydrology
                : previous.hydrologyField;
            data.preErosionHydrology = data.hydrologyField;
            break;
        case WorldGenerationStage::LandscapeEvolution:
            data.erosionField = previous.erosionField;
            data.erodedSurface = previous.erodedSurface;
            data.geologicalEvolution = previous.geologicalEvolution;
            data.geologicalEvolvedSurface = previous.geologicalEvolvedSurface;
            data.hydrologicalEvolution = previous.hydrologicalEvolution;
            data.hydrologicalEvolvedSurface =
                previous.hydrologicalEvolvedSurface;
            data.effectiveWaterLevelMeters =
                previous.effectiveWaterLevelMeters;
            data.hydrologyField = previous.hydrologyField;
            data.finalHeightSurface = previous.finalHeightSurface;
            data.finalDistanceSurface = previous.finalDistanceSurface;
            break;
        case WorldGenerationStage::SurfaceFormation:
            data.environmentField = previous.environmentField;
            data.surfaceFormationField = previous.surfaceFormationField;
            break;
        case WorldGenerationStage::Ecosystems:
            data.ecosystemField = previous.ecosystemField;
            data.ecologicalWorld = previous.ecologicalWorld;
            data.ecologicalRenderSnapshot = previous.ecologicalRenderSnapshot;
            break;
        case WorldGenerationStage::LinearFeatures:
            data.linearFeatures = previous.linearFeatures;
            data.roadSurface = previous.roadSurface;
            data.finalHeightSurface = previous.finalHeightSurface;
            data.finalDistanceSurface = previous.finalDistanceSurface;
            break;
        case WorldGenerationStage::EnvironmentPreparation:
            data.environmentField = previous.environmentField;
            data.climateField = previous.climateField;
            data.vegetationDensityField = previous.vegetationDensityField;
            data.environmentPreparation = previous.environmentPreparation;
            break;
        default:
            break;
    }
}

bool runStage(WorldGenerationStage stage, const WorldGenerationConfig& config,
              WorldGenerationData& data,
              std::shared_ptr<const HeightFunction>& height,
              std::shared_ptr<const SignedDistanceFunction>& distance,
              std::string& error, const std::atomic<bool>* cancel = nullptr) {
    switch (stage) {
        case WorldGenerationStage::Foundation:
            return buildFoundStage(config, data, error);
        case WorldGenerationStage::GeologicalStructure:
            return buildGeologyStage(config, height, distance, data, error);
        case WorldGenerationStage::Climate:
            return buildClimateStage(config, height, data, error);
        case WorldGenerationStage::Hydrology:
            return buildHydrologyStage(config, height, data, error);
        case WorldGenerationStage::LandscapeEvolution:
            return buildErosionStage(config, height, distance, data, error,
                                     cancel);
        case WorldGenerationStage::SurfaceFormation:
            return buildSurfaceStage(config, height, data.geologicalSurface,
                                     data, error);
        case WorldGenerationStage::Ecosystems:
            return buildEcosystemStage(config, data, error, cancel);
        case WorldGenerationStage::LinearFeatures:
            return buildLinearStage(config, height, distance, data, error);
        case WorldGenerationStage::EnvironmentPreparation:
            return buildEnvironmentPrepStage(config, height, data, error);
        default:
            error = "unknown generation stage";
            return false;
    }
}

} // namespace

WorldGenerationCoordinator::WorldGenerationCoordinator(
    WorldGenerationDependencyGraph graph)
    : graph_(std::move(graph)) {}

WorldGenerationConfig WorldGenerationCoordinator::effectiveConfig(
    const WorldGenerationConfig& raw) {
    WorldGenerationConfig config = raw;
    config.sanitize();
    config.genesis.regenerateStageMask = 0u;
    const WorldGenerationStageMask mask =
        config.genesis.enabledStages & kAllWorldGenerationStagesMask;
    config.genesis.enabledStages = mask;
    const float scale = std::clamp(
        worldGenerationQualityResolutionScale(config.genesis.quality) *
            config.genesis.resolutionScale,
        0.25f, 8.0f);
    const std::uint32_t worldSeed = config.genesis.seed;
    // Independent deterministic streams per stage: changing one block seed
    // only changes that stage's stream (and its dependents via the DAG).
    config.environment.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::GeologicalStructure,
        config.environment.seed, 0u);
    config.climate.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Climate, config.climate.seed, 0u);
    config.hydrology.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Hydrology, config.hydrology.seed, 0u);
    config.erosion.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::LandscapeEvolution,
        config.erosion.seed, 0u);
    config.geologicalTime.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::LandscapeEvolution,
        config.geologicalTime.seed, 2u);
    config.hydrologicalEvolution.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::LandscapeEvolution,
        config.hydrologicalEvolution.seed, 3u);
    config.linearFeatures.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::LinearFeatures,
        config.linearFeatures.seed, 0u);
    config.ecosystem.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Ecosystems, config.ecosystem.seed, 0u);
    config.ecologicalEvolution.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Ecosystems,
        config.ecologicalEvolution.seed, 1u);
    config.wildlife.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Ecosystems,
        config.wildlife.seed, 2u);
    config.insectEcology.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Ecosystems,
        config.insectEcology.seed, 3u);
    config.vegetationDensity.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::EnvironmentPreparation,
        config.vegetationDensity.seed, 1u);
    config.fibonacci.seed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Foundation, config.fibonacci.seed, 0u);
    const std::uint32_t flattenSeed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Foundation,
        floatBits(config.classicFbm.flattenBiomeSeed), 1u);
    const std::uint32_t ridgeSeed = worldGenerationStageSeed(
        worldSeed, WorldGenerationStage::Foundation,
        floatBits(config.classicFbm.ridgeSeed), 2u);
    config.classicFbm.flattenBiomeSeed = seededFloat(flattenSeed);
    config.classicFbm.ridgeSeed = seededFloat(ridgeSeed);

    // Stage mask is authoritative while World Genesis is enabled.
    config.environment.enabled =
        stageEnabled(mask, WorldGenerationStage::GeologicalStructure);
    config.environment.formation.enabled = config.environment.enabled &&
        raw.environment.formation.enabled;
    config.climate.enabled = stageEnabled(mask, WorldGenerationStage::Climate);
    config.hydrology.enabled =
        stageEnabled(mask, WorldGenerationStage::Hydrology);
    config.erosion.enabled =
        stageEnabled(mask, WorldGenerationStage::LandscapeEvolution);
    config.geologicalTime.enabled =
        stageEnabled(mask, WorldGenerationStage::LandscapeEvolution) &&
        raw.geologicalTime.enabled;
    config.hydrologicalEvolution.enabled =
        stageEnabled(mask, WorldGenerationStage::LandscapeEvolution) &&
        raw.hydrologicalEvolution.enabled;
    config.surfaceFormation.enabled =
        stageEnabled(mask, WorldGenerationStage::SurfaceFormation);
    config.ecosystem.enabled =
        stageEnabled(mask, WorldGenerationStage::Ecosystems);
    config.ecologicalEvolution.enabled =
        stageEnabled(mask, WorldGenerationStage::Ecosystems) &&
        raw.ecologicalEvolution.enabled;
    config.wildlife.enabled =
        stageEnabled(mask, WorldGenerationStage::Ecosystems) &&
        raw.wildlife.enabled;
    config.insectEcology.enabled =
        stageEnabled(mask, WorldGenerationStage::Ecosystems) &&
        raw.insectEcology.enabled;
    config.linearFeatures.enabled =
        stageEnabled(mask, WorldGenerationStage::LinearFeatures);
    config.vegetationDensity.enabled =
        stageEnabled(mask, WorldGenerationStage::EnvironmentPreparation);

    config.environment.sampleStepMeters = clampf(
        raw.environment.sampleStepMeters * scale, 1.0f, 64.0f);
    config.climate.resolutionMeters = clampf(
        raw.climate.resolutionMeters * scale, 8.0f, 512.0f);
    config.hydrology.resolutionMeters = clampf(
        raw.hydrology.resolutionMeters * scale, 8.0f, 512.0f);
    config.erosion.resolutionMeters = clampf(
        raw.erosion.resolutionMeters * scale, 8.0f, 512.0f);
    config.geologicalTime.resolutionMeters = clampf(
        raw.geologicalTime.resolutionMeters * scale, 32.0f, 1024.0f);
    config.geologicalTime.waterLevelMeters = config.waterLevelMeters;
    config.hydrologicalEvolution.resolutionMeters = clampf(
        raw.hydrologicalEvolution.resolutionMeters * scale, 8.0f, 128.0f);
    config.hydrologicalEvolution.channelSampleSpacingMeters = clampf(
        raw.hydrologicalEvolution.channelSampleSpacingMeters, 2.0f,
        config.hydrologicalEvolution.resolutionMeters);
    config.surfaceFormation.resolutionMeters = clampf(
        raw.surfaceFormation.resolutionMeters * scale, 8.0f, 512.0f);
    config.ecosystem.resolutionMeters = clampf(
        raw.ecosystem.resolutionMeters * scale, 8.0f, 512.0f);
    config.ecologicalEvolution.resolutionMeters = clampf(
        raw.ecologicalEvolution.resolutionMeters * scale, 8.0f, 256.0f);
    config.wildlife.resolutionMeters = clampf(
        raw.wildlife.resolutionMeters * scale, 8.0f, 256.0f);
    config.wildlife.regionSizeMeters = std::max(
        config.wildlife.regionSizeMeters, config.wildlife.resolutionMeters);
    config.insectEcology.resolutionMeters = clampf(
        raw.insectEcology.resolutionMeters * scale, 8.0f, 256.0f);
    config.insectEcology.regionSizeMeters = std::max(
        config.insectEcology.regionSizeMeters,
        config.insectEcology.resolutionMeters);
    if (config.environment.enabled && config.environment.cacheCapacity == 0u)
        config.environment.cacheCapacity = 8192u;
    config.sanitize();
    config.genesis.regenerateStageMask = 0u;
    return config;
}

std::uint64_t WorldGenerationCoordinator::stageConfigHash(
    const WorldGenerationConfig& effectiveConfig, WorldGenerationStage stage) {
    const geojson::Value json = stageConfigJson(effectiveConfig, stage);
    std::uint64_t h = stageJsonHash(json);
    h = hashString(h, worldGenerationStageAlgorithmVersion(stage));
    return h;
}

WorldGenerationStageMask WorldGenerationCoordinator::invalidatedStages(
    const WorldGenerationConfig& previous,
    const WorldGenerationConfig& next,
    const WorldGenerationDependencyGraph& graph) {
    const WorldGenerationConfig a = effectiveConfig(previous);
    const WorldGenerationConfig b = effectiveConfig(next);
    const WorldGenerationStageMask maskA =
        a.genesis.enabledStages & kAllWorldGenerationStagesMask;
    const WorldGenerationStageMask maskB =
        b.genesis.enabledStages & kAllWorldGenerationStagesMask;
    WorldGenerationStageMask changed = 0u;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        const WorldGenerationStageMask bit = worldGenerationStageBit(stage);
        if ((maskB & bit) == 0u) continue;
        if ((maskA & bit) == 0u ||
            stageConfigHash(a, stage) != stageConfigHash(b, stage)) {
            changed |= bit;
        }
    }
    return graph.invalidatedStages(changed, maskB);
}

WorldGenerationResult WorldGenerationCoordinator::generate(
    const WorldGenerationConfig& config,
    std::shared_ptr<const WorldGenerationData> previous,
    const std::atomic<bool>* cancel,
    const std::function<void(const WorldGenerationProgress&)>& progress) const {
    return regenerateStages(config, config.genesis.regenerateStageMask,
                            std::move(previous), cancel, progress);
}

WorldGenerationResult WorldGenerationCoordinator::regenerateStages(
    const WorldGenerationConfig& rawConfig, WorldGenerationStageMask forceStages,
    std::shared_ptr<const WorldGenerationData> previous,
    const std::atomic<bool>* cancel,
    const std::function<void(const WorldGenerationProgress&)>& progress) const {
    WorldGenerationResult result;
    const WorldGenerationConfig config = effectiveConfig(rawConfig);
    result.progress.valid = true;
    result.progress.running = true;
    result.progress.enabledStages = config.genesis.enabledStages;
    result.progress.message = "Validating world generation dependencies";

    const auto publishProgress = [&]() {
        if (progress) progress(result.progress);
    };
    publishProgress();
    if (cancelled(cancel)) {
        result.cancelled = true;
        result.error = "world generation cancelled";
        result.progress.running = false;
        result.progress.cancelled = true;
        result.progress.message = result.error;
        publishProgress();
        return result;
    }

    std::string validationError;
    std::vector<WorldGenerationStage> cycle;
    if (!graph_.validate(config.genesis.enabledStages, &validationError,
                         &cycle)) {
        result.error = validationError.empty()
                           ? "invalid world generation dependency graph"
                           : validationError;
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        publishProgress();
        return result;
    }
    if (config.genesis.enabledStages == 0u) {
        result.error = "no world generation stages enabled";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        publishProgress();
        return result;
    }
    std::vector<WorldGenerationStage> order;
    if (!graph_.topologicalOrder(config.genesis.enabledStages, order)) {
        result.error = "world generation dependency graph has a cycle";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        publishProgress();
        return result;
    }

    const WorldIdentity identity = makeWorldIdentity(config);
    const std::array<WorldGenerationStageMask, kWorldGenerationStageCount>&
        prerequisites = graph_.prerequisiteMasks();
    std::array<std::uint64_t, kWorldGenerationStageCount> stageHashes{};
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i)
        stageHashes[static_cast<std::size_t>(i)] =
            stageConfigHash(config, static_cast<WorldGenerationStage>(i));

    WorldGenerationStageMask changed = 0u;
    if (!previous || !previous->valid ||
        !previous->manifest.compatible(identity.algorithmVersion) ||
        previous->manifest.formatVersion != WorldGenerationManifest::kFormatVersion) {
        changed = config.genesis.enabledStages;
    } else {
        // previous->config is already the effective config stored by the
        // coordinator (derived seeds/effective resolutions); comparing it
        // again through effectiveConfig would derive seeds twice and falsely
        // invalidate every stage.
        const WorldGenerationConfig& prevConfig = previous->config;
        const WorldGenerationStageMask prevMask =
            prevConfig.genesis.enabledStages & kAllWorldGenerationStagesMask;
        const WorldGenerationStageMask mask =
            config.genesis.enabledStages & kAllWorldGenerationStagesMask;
        for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
            const auto stage = static_cast<WorldGenerationStage>(i);
            const auto bit = worldGenerationStageBit(stage);
            if ((mask & bit) == 0u) continue;
            const bool wasEnabled = (prevMask & bit) != 0u;
            const WorldGenerationStageResult* prevStage =
                previous->manifest.stageResult(stage);
            const bool prevComplete = prevStage != nullptr &&
                (prevStage->status == WorldGenerationStageStatus::Completed ||
                 prevStage->status == WorldGenerationStageStatus::Reused);
            if (!wasEnabled || !prevComplete ||
                stageHashes[static_cast<std::size_t>(i)] !=
                    stageConfigHash(prevConfig, stage)) {
                changed |= bit;
            }
        }
    }
    changed |= forceStages & config.genesis.enabledStages;
    const WorldGenerationStageMask rebuildMask =
        graph_.invalidatedStages(changed, config.genesis.enabledStages);

    WorldGenerationData data;
    data.config = config;
    data.effectiveWaterLevelMeters = config.waterLevelMeters;
    WorldGenerationManifest& manifest = data.manifest;
    manifest.valid = true;
    manifest.formatVersion = WorldGenerationManifest::kFormatVersion;
    manifest.worldId = identity.id;
    manifest.algorithmVersion = identity.algorithmVersion;
    manifest.seed = identity.seed;
    manifest.configHash = identity.configHash;
    manifest.enabledStages = config.genesis.enabledStages;
    manifest.prerequisiteMasks = prerequisites;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        WorldGenerationStageResult& entry =
            manifest.stages[static_cast<std::size_t>(i)];
        entry = WorldGenerationStageResult{};
        entry.stage = stage;
        entry.configHash = stageHashes[static_cast<std::size_t>(i)];
        if (!stageEnabled(config.genesis.enabledStages, stage)) {
            entry.status = WorldGenerationStageStatus::Skipped;
            manifest.skippedStages |= worldGenerationStageBit(stage);
        }
    }

    std::shared_ptr<const HeightFunction> currentHeight;
    std::shared_ptr<const SignedDistanceFunction> currentDistance;
    std::array<std::uint64_t, kWorldGenerationStageCount> outputIds{};
    const std::size_t totalStages = order.size();
    std::size_t processed = 0;

    for (WorldGenerationStage stage : order) {
        if (cancelled(cancel)) {
            result.cancelled = true;
            result.error = "world generation cancelled";
            result.progress.running = false;
            result.progress.cancelled = true;
            result.progress.cancelled = true;
            result.progress.message = result.error;
            if (progress) progress(result.progress);
            return result;
        }
        const std::size_t index = static_cast<std::size_t>(stage);
        WorldGenerationStageResult& entry = manifest.stages[index];
        result.progress.currentStage = stage;
        result.progress.stageProgress = 0.0f;
        result.progress.overallProgress =
            totalStages > 0 ? static_cast<float>(processed) /
                                  static_cast<float>(totalStages)
                            : 1.0f;
        result.progress.message = std::string("Generating ") +
                                  worldGenerationStageName(stage);
        if (progress) progress(result.progress);

        const WorldGenerationStageMask stageBit =
            worldGenerationStageBit(stage);
        const bool canReuse = !(rebuildMask & stageBit) && previous &&
                              previous->valid &&
                              previous->manifest.compatible(
                                  identity.algorithmVersion) &&
                              previous->manifest.stageResult(stage) != nullptr &&
                              (previous->manifest.stageResult(stage)->status ==
                                   WorldGenerationStageStatus::Completed ||
                               previous->manifest.stageResult(stage)->status ==
                                   WorldGenerationStageStatus::Reused);
        if (canReuse) {
            copyReusedStageOutput(stage, *previous, data);
            entry.status = WorldGenerationStageStatus::Reused;
            entry.outputId = previous->manifest.outputId(stage);
            entry.message = "Reused compatible cached stage output";
            entry.durationMs = 0.0;
            outputIds[index] = entry.outputId;
            manifest.reusedStages |= stageBit;
            manifest.completedStages |= stageBit;
            if (stage == WorldGenerationStage::Foundation) {
                currentHeight = data.baseHeightSurface;
                currentDistance = data.baseDistanceSurface;
            } else if (stage == WorldGenerationStage::GeologicalStructure) {
                currentHeight = data.geologicalSurface
                    ? std::static_pointer_cast<const HeightFunction>(
                          data.geologicalSurface)
                    : data.baseHeightSurface;
                currentDistance = data.geologicalSurface
                    ? std::static_pointer_cast<const SignedDistanceFunction>(
                          data.geologicalSurface)
                    : data.baseDistanceSurface;
            } else if (stage == WorldGenerationStage::LandscapeEvolution) {
                currentHeight = data.hydrologicalEvolvedSurface
                    ? std::static_pointer_cast<const HeightFunction>(
                          data.hydrologicalEvolvedSurface)
                    : (data.geologicalEvolvedSurface
                           ? std::static_pointer_cast<const HeightFunction>(
                                 data.geologicalEvolvedSurface)
                           : (data.erodedSurface
                                  ? std::static_pointer_cast<
                                        const HeightFunction>(
                                        data.erodedSurface)
                                  : currentHeight));
                currentDistance = data.hydrologicalEvolvedSurface
                    ? std::static_pointer_cast<const SignedDistanceFunction>(
                          data.hydrologicalEvolvedSurface)
                    : (data.geologicalEvolvedSurface
                           ? std::static_pointer_cast<
                                 const SignedDistanceFunction>(
                                 data.geologicalEvolvedSurface)
                           : (data.erodedSurface
                                  ? std::static_pointer_cast<
                                        const SignedDistanceFunction>(
                                        data.erodedSurface)
                                  : currentDistance));
            } else if (stage == WorldGenerationStage::LinearFeatures) {
                currentHeight = data.roadSurface
                    ? std::static_pointer_cast<const HeightFunction>(
                          data.roadSurface)
                    : currentHeight;
                currentDistance = data.roadSurface
                    ? std::static_pointer_cast<const SignedDistanceFunction>(
                          data.roadSurface)
                    : currentDistance;
            } else if (stage ==
                       WorldGenerationStage::EnvironmentPreparation) {
                data.environmentPreparation.materialTint =
                    config.surfaceFormation.materialTint;
            }
            // Keep stage output ID deterministic relative to the current
            // world identity/config even for reused stages (matches a fresh
            // build with the same effective config).
            outputIds[index] = computeOutputId(
                identity.configHash, stage, stageHashes[index],
                prerequisites[index], outputIds);
            entry.outputId = outputIds[index];
        } else {
            entry.status = WorldGenerationStageStatus::Running;
            const auto stageStart = Clock::now();
            std::string stageError;
            const bool ok = runStage(stage, config, data, currentHeight,
                                     currentDistance, stageError, cancel);
            entry.durationMs = msSince(stageStart);
            if (!ok) {
                if (cancelled(cancel)) {
                    entry.status = WorldGenerationStageStatus::Failed;
                    entry.message = "cancelled";
                    manifest.rebuiltStages |= stageBit;
                    result.cancelled = true;
                    result.error = "world generation cancelled";
                    result.progress.running = false;
                    result.progress.cancelled = true;
                    result.progress.failedStages |= stageBit;
                    result.progress.error = result.error;
                    result.progress.message = result.error;
                    if (progress) progress(result.progress);
                    return result;
                }
                entry.status = WorldGenerationStageStatus::Failed;
                entry.message = stageError.empty()
                                    ? "stage build failed"
                                    : stageError;
                manifest.rebuiltStages |= stageBit;
                result.error = std::string("stage '") +
                               worldGenerationStageName(stage) + "' failed: " +
                               entry.message;
                result.progress.running = false;
                result.progress.failed = true;
                result.progress.failedStages |= stageBit;
                result.progress.error = result.error;
                result.progress.message = result.error;
                if (progress) progress(result.progress);
                return result;
            }
            if (cancelled(cancel)) {
                result.cancelled = true;
                result.error = "world generation cancelled";
                result.progress.running = false;
                result.progress.cancelled = true;
                result.progress.message = result.error;
                if (progress) progress(result.progress);
                return result;
            }
            entry.status = WorldGenerationStageStatus::Completed;
            entry.message = stage ==
                                    WorldGenerationStage::LinearFeatures &&
                                !data.linearFeatures
                                ? "No linear features configured"
                                : "Generated";
            outputIds[index] = computeOutputId(
                identity.configHash, stage, stageHashes[index],
                prerequisites[index], outputIds);
            entry.outputId = outputIds[index];
            manifest.rebuiltStages |= stageBit;
            manifest.completedStages |= stageBit;
            if (stage == WorldGenerationStage::Foundation) {
                currentHeight = data.baseHeightSurface;
                currentDistance = data.baseDistanceSurface;
            } else if (stage == WorldGenerationStage::GeologicalStructure) {
                currentHeight = data.geologicalSurface
                    ? std::static_pointer_cast<const HeightFunction>(
                          data.geologicalSurface)
                    : data.baseHeightSurface;
                currentDistance = data.geologicalSurface
                    ? std::static_pointer_cast<const SignedDistanceFunction>(
                          data.geologicalSurface)
                    : data.baseDistanceSurface;
            } else if (stage == WorldGenerationStage::LandscapeEvolution) {
                currentHeight = data.hydrologicalEvolvedSurface
                    ? std::static_pointer_cast<const HeightFunction>(
                          data.hydrologicalEvolvedSurface)
                    : (data.geologicalEvolvedSurface
                           ? std::static_pointer_cast<const HeightFunction>(
                                 data.geologicalEvolvedSurface)
                           : (data.erodedSurface
                                  ? std::static_pointer_cast<
                                        const HeightFunction>(
                                        data.erodedSurface)
                                  : currentHeight));
                currentDistance = data.hydrologicalEvolvedSurface
                    ? std::static_pointer_cast<const SignedDistanceFunction>(
                          data.hydrologicalEvolvedSurface)
                    : (data.geologicalEvolvedSurface
                           ? std::static_pointer_cast<
                                 const SignedDistanceFunction>(
                                 data.geologicalEvolvedSurface)
                           : (data.erodedSurface
                                  ? std::static_pointer_cast<
                                        const SignedDistanceFunction>(
                                        data.erodedSurface)
                                  : currentDistance));
            } else if (stage == WorldGenerationStage::LinearFeatures) {
                currentHeight = data.roadSurface
                    ? std::static_pointer_cast<const HeightFunction>(
                          data.roadSurface)
                    : currentHeight;
                currentDistance = data.roadSurface
                    ? std::static_pointer_cast<const SignedDistanceFunction>(
                          data.roadSurface)
                    : currentDistance;
            }
        }
        ++processed;
        result.progress.completedStages |= stageBit;
        result.progress.stageProgress = 1.0f;
        result.progress.overallProgress =
            totalStages > 0 ? static_cast<float>(processed) /
                                  static_cast<float>(totalStages)
                            : 1.0f;
        if (stage == WorldGenerationStage::EnvironmentPreparation) {
            data.environmentPreparation.materialTint =
                config.surfaceFormation.materialTint;
        }
    }

    data.valid = true;
    const WorldGenerationStageMask finalCompleted = manifest.completedStages;
    const WorldGenerationStageMask finalRebuilt = manifest.rebuiltStages;
    const WorldGenerationStageMask finalReused = manifest.reusedStages;
    result.success = true;
    result.data = std::make_shared<const WorldGenerationData>(std::move(data));
    result.progress.running = false;
    result.progress.valid = true;
    result.progress.currentStage = WorldGenerationStage::EnvironmentPreparation;
    result.progress.stageProgress = 1.0f;
    result.progress.overallProgress = 1.0f;
    result.progress.completedStages = finalCompleted;
    result.progress.rebuiltStages = finalRebuilt;
    result.progress.reusedStages = finalReused;
    result.progress.message = "World generation complete";
    if (progress) progress(result.progress);
    return result;
}

WorldGenerationResult WorldGenerationCoordinator::regenerateRegion(
    const WorldGenerationConfig& rawConfig,
    const WorldGenerationRegion& region,
    std::shared_ptr<const WorldGenerationData> previous,
    const std::atomic<bool>* cancel,
    const std::function<void(const WorldGenerationProgress&)>& progress) const {
    WorldGenerationResult result;
    result.progress.valid = true;
    result.progress.running = true;
    result.progress.message = "Regional regeneration";
    if (cancelled(cancel)) {
        result.cancelled = true;
        result.error = "world generation cancelled";
        result.progress.running = false;
        result.progress.cancelled = true;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    const WorldGenerationConfig config = effectiveConfig(rawConfig);
    if (!previous || !previous->valid || !previous->manifest.complete() ||
        !region.valid() || !previous->surfaceFormationField ||
        !previous->ecosystemField) {
        result.error =
            "regional regeneration requires complete previous data and a valid region";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    const WorldIdentity identity = makeWorldIdentity(config);
    if (previous->manifest.configHash != identity.configHash ||
        !previous->manifest.compatible(identity.algorithmVersion)) {
        result.error =
            "regional regeneration requires compatible unchanged configuration";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    const glm::vec3 mn = config.bounds.getMin();
    const glm::vec3 mx = config.bounds.getMax();
    if (region.maxX < mn.x || region.minX > mx.x || region.maxZ < mn.z ||
        region.minZ > mx.z) {
        result.error = "region outside world bounds";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    SurfaceFormationField surfaceCopy = *previous->surfaceFormationField;
    if (!surfaceCopy.rebuildRegion(region.minX, region.minZ, region.maxX,
                                   region.maxZ)) {
        result.error = "surface regional rebuild failed";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    EcosystemField ecosystemCopy = *previous->ecosystemField;
    if (!ecosystemCopy.rebuildRegion(region.minX, region.minZ, region.maxX,
                                     region.maxZ)) {
        result.error = "ecosystem regional rebuild failed";
        result.progress.running = false;
        result.progress.failed = true;
        result.progress.error = result.error;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    if (cancelled(cancel)) {
        result.cancelled = true;
        result.error = "world generation cancelled";
        result.progress.running = false;
        result.progress.cancelled = true;
        result.progress.message = result.error;
        if (progress) progress(result.progress);
        return result;
    }
    auto data = std::make_shared<WorldGenerationData>(*previous);
    data->surfaceFormationField =
        std::make_shared<const SurfaceFormationField>(std::move(surfaceCopy));
    data->ecosystemField =
        std::make_shared<const EcosystemField>(std::move(ecosystemCopy));
    data->config = config;
    WorldGenerationManifest& manifest = data->manifest;
    manifest.worldId = identity.id;
    manifest.configHash = identity.configHash;
    manifest.seed = identity.seed;
    manifest.algorithmVersion = identity.algorithmVersion;
    std::ostringstream regionText;
    regionText << std::fixed << std::setprecision(2) << region.minX << ","
               << region.minZ << "," << region.maxX << "," << region.maxZ;
    manifest.lastRegion = regionText.str();
    manifest.rebuiltStages = 0u;
    manifest.reusedStages = 0u;
    std::uint64_t regionHash = hashString(
        0x9E3779B97F4A7C15ULL, manifest.lastRegion);
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        WorldGenerationStageResult& entry = manifest.stages[i];
        const auto bit = worldGenerationStageBit(stage);
        if (!stageEnabled(config.genesis.enabledStages, stage)) {
            entry.status = WorldGenerationStageStatus::Skipped;
            entry.regional = false;
            continue;
        }
        if (stage == WorldGenerationStage::SurfaceFormation ||
            stage == WorldGenerationStage::Ecosystems) {
            entry.status = WorldGenerationStageStatus::Completed;
            entry.regional = true;
            entry.outputId = mixHash(
                previous->manifest.outputId(stage), regionHash);
            entry.message = "Rebuilt derived cell outputs in region";
            manifest.rebuiltStages |= bit;
        } else {
            entry.status = WorldGenerationStageStatus::Reused;
            entry.regional = false;
            manifest.reusedStages |= bit;
        }
        entry.configHash =
            stageConfigHash(config, stage);
    }
    manifest.completedStages = config.genesis.enabledStages;
    data->valid = true;
    result.success = true;
    result.data = data;
    result.progress.running = false;
    result.progress.valid = true;
    result.progress.enabledStages = config.genesis.enabledStages;
    result.progress.completedStages = manifest.completedStages;
    result.progress.rebuiltStages = manifest.rebuiltStages;
    result.progress.reusedStages = manifest.reusedStages;
    result.progress.currentStage = WorldGenerationStage::Ecosystems;
    result.progress.overallProgress = 1.0f;
    result.progress.stageProgress = 1.0f;
    result.progress.message = "Regional derived fields regenerated";
    if (progress) progress(result.progress);
    return result;
}
