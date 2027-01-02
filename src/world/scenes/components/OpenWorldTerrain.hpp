#pragma once

#include <array>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <iostream>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/BrushMode.hpp"

// Terrain: the selected Open World generator (Classic IQ fBM SDF or Fibonacci
// Curves) clipped to the map box.
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/RoadDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoadSpline.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/worldgen/WorldGenerationCache.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationProgress.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/erosion/ErodedTerrainSurface.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/geotime/GeologicalEvolutionResult.hpp"
#include "src/world/geotime/GeologicalEvolvedTerrainSurface.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalHistoryDiagnostics.hpp"
#include "src/world/geotime/GeologicalState.hpp"
#include "src/world/hydrology/HydrologyEvolutionResult.hpp"
#include "src/world/hydrology/HydrologyEvolvedTerrainSurface.hpp"
#include "src/world/hydrology/HydrologyEvolutionSimulator.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/hydrology/HydrologyWaterStamp.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/linear/RoadPaintBrush.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

// Shared brushes / texture projection used by the procedural components.
#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"
#include "src/geometry/brushes/brush/LandBrush.hpp"
#include "src/geometry/brushes/brush/NormalBrush.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

// Open World scene loader.
//
// The landscape is generated directly as a signed distance field with Inigo
// Quilez's fBM SDF construction (src/core/math/OpenWorldSurface) using the real-world
// scale in OpenWorldTerrainConfig: an 8,192 m square map with 512 m nominal
// relief and 160 m ridged mountain detail, all in metres. The default
// BaseShape::CappedCylinder keeps that map top surface while filling every
// vertical column below it toward -Y; the map-box intersection below bounds
// those capped columns and keeps every offshoot attached to the main land
// volume (no detached overhangs/flyovers). Pass
// OpenWorldSurface::BaseShape::Sphere in the surface Parameters for the
// original random-sphere lattice with its overhangs.
//
//   OpenWorldSurface                         -> infinite terrain SDF
//   IntersectedDistanceFunction(surface,box) -> finite map domain (prunes clip)
//
// Water is a coarse sea slab whose top is the water plane: the opaque terrain
// rises above the plane wherever there is land and occludes the slab
// naturally, while the water shader traces the terrain SDF for the refracted
// bed/depth. A terrain-difference clip collapsed to an empty root on the
// Classic fBM map because its ocean is shallower than one 16 m lattice cell
// (all water-cell corners are >= 0: zero on the y = 0 plane and positive on
// the terrain-excluded y = -16 plane).
//
// The biome forest is scene-local (like Lisbon/Madeira): it reads the same
// installed OpenWorldSurface heightmap and map dimensions, requests one
// candidate per 32 m eligible cell with the shared memory guard, and late-binds
// its nine tree layers through SceneForestLateBinding.
class OpenWorldTerrain : public SceneContentBuilder,
                        public sceneforest::SceneForestLateBinding {
public:
    // Real-world scale (world units are metres): a 16 m tessellation frontier
    // and 512 tiles across give an 8,192 m (8.192 km) square map.
    static constexpr float kTileSize = OpenWorldTerrainConfig::kTileSize;
    static constexpr int kTiles = OpenWorldTerrainConfig::kTiles;
    static constexpr float kMapSize = OpenWorldTerrainConfig::kMapSize;
    static constexpr float kHalfExtent = OpenWorldTerrainConfig::kHalfExtent;
    static constexpr float kPeakHeight = OpenWorldTerrainConfig::kPeakHeight;
    static constexpr float kMinY = OpenWorldTerrainConfig::kMinY;
    static constexpr float kMaxY = OpenWorldTerrainConfig::kMaxY;
    static constexpr float kWaterLevel = OpenWorldTerrainConfig::kWaterLevel;
    static constexpr float kMapRootSize = OpenWorldTerrainConfig::kMapRootSize;
    static constexpr float kTextureCycleMeters =
        OpenWorldTerrainConfig::kTextureCycleMeters;
    static constexpr float kTextureUvScale = OpenWorldTerrainConfig::kTextureUvScale;

    static OpenWorldTerrainSettings defaultTerrainSettings() {
        return OpenWorldTerrainSettings();
    }

    explicit OpenWorldTerrain(
        foliage::FoliageSettings foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {},
        std::shared_ptr<WorldGenerationCache> worldCache = {})
        : forestFoliage_(foliage), forestTreeCache_(std::move(treeCache)),
          worldGenerationCache_(std::move(worldCache)) {
        forestLayerIndices_.fill(static_cast<size_t>(-1));
    }

    // Per-Open-World-tab terrain algorithm/parameter snapshot. Sanitized on
    // assignment and copied by value from the thread-safe LoadOptions snapshot
    // before the loader is created on the build thread.
    void setTerrainSettings(const OpenWorldTerrainSettings& settings) {
        terrainSettings_ = settings;
        terrainSettings_.sanitize();
    }
    const OpenWorldTerrainSettings& terrainSettings() const {
        return terrainSettings_;
    }

    // Shared read-only environmental field snapshot built for this scene's
    // selected terrain when OpenWorldTerrainSettings::environment is active
    // (field core and/or geological formation). Null otherwise. Sampling never
    // mutates the terrain or its SDF.
    std::shared_ptr<const EnvironmentalField> environmentField() const override {
        return environmentField_;
    }

    // Optional Phase 3 environmental vegetation density field built when the
    // scene-local vegetationDensity block is enabled; null otherwise.
    std::shared_ptr<const VegetationDensityField> vegetationDensityField()
        const override {
        return vegetationDensityField_;
    }

    // Optional Phase 4 terrain-aware roads/paths network. Null when disabled
    // or no evaluable feature exists.
    std::shared_ptr<const LinearFeatureNetwork> linearFeatureNetwork()
        const override {
        return linearFeatureNetwork_;
    }
    std::shared_ptr<const RoadModifiedTerrainSurface> roadSurface() const {
        return roadSurface_;
    }
    // Optional Phase 5 terrain-aware hydrology field. Null when disabled.
    std::shared_ptr<const HydrologyField> hydrologyField() const override {
        return hydrologyField_;
    }
    // Optional Phase 8 spatial climate field. Null when disabled.
    std::shared_ptr<const ClimateField> climateField() const override {
        return climateField_;
    }
    // Optional Phase 6 landscape-evolution field/evolved terrain wrapper.
    std::shared_ptr<const ErosionField> erosionField() const override {
        return erosionField_;
    }
    std::shared_ptr<const GeologicalEvolutionResult> geologicalEvolution()
        const {
        return geologicalEvolution_;
    }
    std::shared_ptr<const GeologicalState> geologicalState() const {
        return geologicalEvolution_ ? geologicalEvolution_->finalState
                                    : std::shared_ptr<const GeologicalState>{};
    }
    std::shared_ptr<const GeologicalEvolvedTerrainSurface>
    geologicalEvolvedSurface() const {
        return geologicalEvolvedSurface_;
    }
    // Optional Task 29 runtime timeline diagnostics captured when
    // VULKAN_GEOLOGY_VALIDATION_VIEW is set (null otherwise).
    std::shared_ptr<const GeologicalHistoryDiagnostics>
    geologicalHistoryDiagnostics() const {
        return geologicalHistoryDiagnostics_;
    }
    std::shared_ptr<const HydrologyEvolutionResult> hydrologicalEvolution()
        const override {
        return hydrologicalEvolution_;
    }
    std::shared_ptr<const HydrologyEvolutionField> hydrologyEvolutionField()
        const override {
        return hydrologicalEvolution_ ? hydrologicalEvolution_->field
                                      : std::shared_ptr<const HydrologyEvolutionField>{};
    }
    std::shared_ptr<const HydrologyEvolvedTerrainSurface>
    hydrologicalEvolvedSurface() const override {
        return hydrologicalEvolvedSurface_;
    }
    // Optional Phase 10 deterministic ecosystem field. Null when disabled or
    // inputs are invalid.
    std::shared_ptr<const EcosystemField> ecosystemField() const override {
        return ecosystemField_;
    }
    std::shared_ptr<EcologicalWorld> ecologicalWorld() const override {
        return ecologicalWorld_;
    }
    std::shared_ptr<const EcologicalRenderSnapshot>
    ecologicalRenderSnapshot() const override {
        return ecologicalRenderSnapshot_;
    }
    std::shared_ptr<WildlifeWorld> wildlifeWorld() const override {
        return wildlifeWorld_;
    }
    std::shared_ptr<const WildlifeRenderSnapshot>
    wildlifeRenderSnapshot() const override {
        return wildlifeRenderSnapshot_;
    }
    // Authoritative final terrain height surface (base/geological/eroded/road
    // wrapper selected during loadScene) shared with the environment field.
    std::shared_ptr<const HeightFunction> terrainHeightSurface() const override {
        return terrainHeightSurface_;
    }
    std::shared_ptr<InsectEcologyWorld> insectEcologyWorld() const override {
        return insectEcologyWorld_;
    }
    std::shared_ptr<const InsectRenderSnapshot>
    insectRenderSnapshot() const override {
        return insectRenderSnapshot_;
    }
    std::shared_ptr<const SurfaceFormationField> surfaceFormationField()
        const override {
        return surfaceFormationField_;
    }
    std::shared_ptr<const WorldGenerationManifest> worldGenerationManifest()
        const override {
        return worldGenerationManifest_;
    }
    std::shared_ptr<const WorldGenerationProgress> worldGenerationProgress()
        const override {
        return worldGenerationProgress_;
    }
    std::shared_ptr<const WorldGenerationData> worldGenerationData() const {
        return worldGenerationData_;
    }
    std::shared_ptr<const ErodedTerrainSurface> erodedSurface() const {
        return erodedSurface_;
    }

    // Builds the scene-local vegetation density field from the already-built
    // environmental field. Returns null when disabled or inputs are invalid.
    // An optional linear-feature network contributes curved road clearance to
    // the density field's spatial modifier.
    static std::shared_ptr<const VegetationDensityField>
    createVegetationDensityField(
        const VegetationDensityConfig& config,
        const std::shared_ptr<const EnvironmentalField>& field,
        std::vector<VegetationProfile> profiles =
            defaultVegetationProfiles(),
        std::shared_ptr<const LinearFeatureNetwork> linearFeatures = {}) {
        if (!config.enabled || !field || !field->valid()) return {};
        auto densityField = std::make_shared<VegetationDensityField>(
            field, config, std::move(profiles),
            std::move(linearFeatures));
        return densityField->valid() ? densityField : nullptr;
    }

    // Builds the optional Phase 10 CPU ecosystem field over the final shared
    // environmental field (including attached climate/hydrology state).
    // Returns null when disabled or inputs are invalid.
    static std::shared_ptr<const EcosystemField> createEcosystemField(
        const EcosystemConfig& config,
        const std::shared_ptr<const EnvironmentalField>& field) {
        if (!config.enabled || !field || !field->valid()) return {};
        auto ecosystem = std::make_shared<EcosystemField>(
            field, config, defaultEcosystemSpeciesProfiles());
        return ecosystem && ecosystem->valid() ? ecosystem : nullptr;
    }

    // Optional geological formation wrapper built only when the formation
    // block is enabled; null otherwise.
    std::shared_ptr<const GeologicalTerrainSurface> geologicalSurface() const {
        return geologicalSurface_;
    }

    // Builds the optional geological formation wrapper over an existing
    // selected surface. Returns null when formation is disabled or inputs are
    // invalid.
    static std::shared_ptr<const GeologicalTerrainSurface>
    createGeologicalSurface(
        const EnvironmentFieldConfig& config,
        const std::shared_ptr<const HeightFunction>& surface,
        const std::shared_ptr<const SignedDistanceFunction>& baseSdf,
        const BoundingBox& mapBox,
        float columnStepMeters) {
        if (!config.formation.enabled || !surface || !baseSdf) return {};
        return std::make_shared<GeologicalTerrainSurface>(
            surface, baseSdf, mapBox, columnStepMeters, config);
    }

    // Builds the scene-local environmental field over an existing selected
    // terrain height surface. Returns null when both the field core and
    // geological formation are disabled. Optionally shares the formation
    // evaluator owned by a GeologicalTerrainSurface so terrain and field
    // expose identical formation metadata.
    static std::shared_ptr<EnvironmentalField> createMutableEnvironmentField(
        const EnvironmentFieldConfig& config,
        const std::shared_ptr<const HeightFunction>& surface,
        const BoundingBox& mapBox,
        float waterLevelMeters,
        const std::shared_ptr<const GeologicalFormation>& geologicalFormation
            = {},
        bool forceBuild = false,
        const GeologicalExposureProvider* exposureProvider = nullptr,
        const HydrologicalLandscapeProvider* hydrologicalProvider = nullptr) {
        if ((!config.enabled && !config.formation.enabled && !forceBuild) ||
            !surface)
            return {};
        EnvironmentFieldConfig sanitized = config;
        sanitized.sanitize();
        return std::make_shared<EnvironmentalField>(
            surface, mapBox, sanitized, waterLevelMeters, geologicalFormation,
            exposureProvider, hydrologicalProvider);
    }

    static std::shared_ptr<const EnvironmentalField> createEnvironmentField(
        const EnvironmentFieldConfig& config,
        const std::shared_ptr<const HeightFunction>& surface,
        const BoundingBox& mapBox,
        float waterLevelMeters,
        const std::shared_ptr<const GeologicalFormation>& geologicalFormation
            = {},
        bool forceBuild = false,
        const GeologicalExposureProvider* exposureProvider = nullptr,
        const HydrologicalLandscapeProvider* hydrologicalProvider = nullptr) {
        return createMutableEnvironmentField(
            config, surface, mapBox, waterLevelMeters, geologicalFormation,
            forceBuild, exposureProvider, hydrologicalProvider);
    }

    static std::shared_ptr<const HydrologyField> createHydrologyField(
        const HydrologyConfig& config,
        const std::shared_ptr<const HeightFunction>& surface,
        const EnvironmentalField& environmentField, const BoundingBox& mapBox,
        float waterLevelMeters,
        const HydrologyRunoffInput* climateRunoffInput = nullptr) {
        HydrologyConfig sanitized = config;
        sanitized.sanitize();
        if (!sanitized.enabled || !surface || !environmentField.valid())
            return {};
        auto field = std::make_shared<HydrologyField>(
            surface, &environmentField, mapBox, waterLevelMeters, sanitized,
            climateRunoffInput);
        return field->valid() ? field : nullptr;
    }

    ~OpenWorldTerrain() override {
        if (forestBuild_) {
            std::cerr << "OpenWorldTerrain: scene forest build was never taken "
                         "by the scene drain; cancelling it"
                      << std::endl;
        }
    }

    // Optional explicit terrain brush/material index. Default -1 keeps the
    // Open World LandBrush sentinel classification exactly as before; the
    // Dynamic Materials scene sets a procedural material brush index here so
    // the complete Open World terrain configuration is reused unchanged while
    // its nodes reference the generated material through brushIndex.
    void setTerrainBrushIndex(int brushIndex) { terrainBrushIndex_ = brushIndex; }

    void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override {
        forestLayerIndices_.fill(static_cast<size_t>(-1));
        for (size_t i = 0; i < layers.size(); ++i) {
            for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
                for (size_t generation = 0;
                     generation < treebiome::kGenerations; ++generation) {
                    if (layers[i].name == treebiome::layerName(
                            static_cast<treebiome::Family>(family),
                            generation)) {
                        forestLayerIndices_[family * treebiome::kGenerations +
                                            generation] = i;
                    }
                }
            }
        }
    }

    std::vector<LayerImpostorBinding> layerImpostors() const override {
        std::vector<LayerImpostorBinding> out;
        for (size_t i = 0; i < forestLayerIndices_.size(); ++i) {
            if (forestLayerIndices_[i] != static_cast<size_t>(-1) &&
                forestAssets_.impostors[i]) {
                out.push_back({forestLayerIndices_[i],
                               forestAssets_.impostors[i]});
            }
        }
        return out;
    }

    std::vector<LayerFoliageBinding> layerFoliage() const override {
        std::vector<LayerFoliageBinding> out;
        for (size_t i = 0; i < forestLayerIndices_.size(); ++i) {
            if (forestLayerIndices_[i] != static_cast<size_t>(-1) &&
                forestAssets_.foliage[i]) {
                out.push_back({forestLayerIndices_[i],
                               forestAssets_.foliage[i]});
            }
        }
        return out;
    }

    // sceneforest::SceneForestLateBinding: hands the still-running build to
    // LocalScene's drain on return from loadScene().
    std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest()
        override {
        return std::move(forestBuild_);
    }

    // Stamps the sea slab into an already aligned/reset transparent layer.
    // The top face is exactly `waterLevel`; opaque terrain above it occludes
    // the water naturally and supplies the shoreline and refracted depth.
    // Water cells use four-tile (64 m) leaves: the surface is a flat plane, so
    // xz resolution does not move the waterline, and the coarser lattice
    // keeps the table small. A terrain-difference water SDF cannot represent
    // the shallow Classic fBM ocean (< 16 m deep) on the aligned 16 m grid:
    // its y = 0 corners are exactly zero and its y = -16 corners are already
    // inside the terrain, leaving no negative sample anywhere.
    static void stampWater(Octree& transparentLayer,
                           const BoundingBox& mapBox,
                           float waterLevel,
                           float tileSize,
                           Octree::OctreeNodeDataHandler& updateHandler,
                           Octree::OctreeNodeDataHandler& deleteHandler,
                           float marginTiles = 2.0f,
                           float tileMultiplier = 4.0f) {
        BoundingBox waterBox = mapBox;
        const float margin = tileSize * std::max(0.0f, marginTiles);
        waterBox.setMax(mapBox.getMax() - glm::vec3(margin));
        waterBox.setMin(mapBox.getMin() + glm::vec3(margin));
        waterBox.setMaxY(waterLevel);
        waterBox.setMinY(mapBox.getMinY() * 0.5f);

        const float waterTile =
            tileSize * std::max(0.25f, tileMultiplier);
        const Transformation waterModel(waterBox.getLength() * 0.5f,
                                         waterBox.getCenter(), 0.0f, 0.0f,
                                         0.0f);
        BoxDistanceFunction water(waterModel, waterTile);
        // NormalBrush material 0 keeps the authored water material; the
        // water renderer owns the final look per material slot.
        NormalBrush waterBrush(0, glm::vec3(0.5f, 0.5f, 0.5f));
        TriplanarMappingPainter painter{glm::vec2(kTextureUvScale)};
        Simplifier simplifier(0.05f);
        transparentLayer.apply(AddSignedDistanceOperation(), water, waterBrush,
                               painter, waterTile, simplifier, updateHandler,
                               deleteHandler);
    }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
    ) override {
        if (octrees.empty() || !octrees[0]) return;

        // Layer 0 = opaque terrain, layer 1 = transparent water (the default
        // LocalScene layout). Extra layers stay empty for brushes; the nine
        // scene-local forest layers live at ids 3..11.
        Octree& opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];

        Octree* transparentPtr = octrees.size() > 1 ? octrees[1] : nullptr;
        Octree::OctreeNodeDataHandler transparentUpdateHandler =
            opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler =
            opaqueDeleteHandler;
        if (updateHandlers.size() > 1) transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1) transparentDeleteHandler = deleteHandlers[1];

        Simplifier simplifier(0.05f);
        TriplanarMappingPainter painter{glm::vec2(kTextureUvScale)};

        const BoundingBox mapBox(
            glm::vec3(-kHalfExtent, kMinY, -kHalfExtent),
            glm::vec3(kHalfExtent, kMaxY, kHalfExtent));
        const glm::vec3 rootMin(-kHalfExtent, kMinY, -kHalfExtent);

        // Construct the selected generator before mutating the live layers:
        // parameter validation, curve-network generation and column baking
        // happen first, so a construction failure cannot leave a cleared or
        // partially replaced octree behind.
        OpenWorldTerrainSettings settings = terrainSettings_;
        settings.sanitize();
        std::shared_ptr<const HeightFunction> heightSurface;
        std::shared_ptr<const SignedDistanceFunction> distanceSurface;
        float selectedWaterLevel = 0.0f;
        const bool fibonacci = settings.algorithm ==
            OpenWorldTerrainAlgorithm::FibonacciCurves;
        geologicalSurface_.reset();
        erodedSurface_.reset();
        roadSurface_.reset();
        erosionField_.reset();
        preErosionHydrology_.reset();
        linearFeatureNetwork_.reset();
        environmentField_.reset();
        hydrologyField_.reset();
        climateField_.reset();
        vegetationDensityField_.reset();
        ecosystemField_.reset();
        ecologicalWorld_.reset();
        ecologicalRenderSnapshot_.reset();
        wildlifeWorld_.reset();
        wildlifeRenderSnapshot_.reset();
        insectEcologyWorld_.reset();
        insectRenderSnapshot_.reset();
        surfaceFormationField_.reset();
        geologicalEvolution_.reset();
        geologicalEvolvedSurface_.reset();
        hydrologicalEvolution_.reset();
        hydrologicalEvolvedSurface_.reset();
        worldGenerationData_.reset();
        worldGenerationManifest_.reset();
        worldGenerationProgress_.reset();
        terrainHeightSurface_.reset();
        bool generatedByWorldGenesis = false;
        if (settings.worldGenesis.enabled) {
            WorldGenerationConfig worldConfig =
                settings.toWorldGenerationConfig();
            const std::shared_ptr<const WorldGenerationData> previous =
                worldGenerationCache_ ? worldGenerationCache_->data() : nullptr;
            const std::atomic<bool>* cancelToken =
                worldGenerationCache_ ? worldGenerationCache_->cancelFlag()
                                      : nullptr;
            if (worldGenerationCache_)
                worldGenerationCache_->clearCancel();
            WorldGenerationCoordinator coordinator;
            WorldGenerationResult result = coordinator.generate(
                worldConfig, previous, cancelToken,
                [this](const WorldGenerationProgress& progress) {
                    worldGenerationProgress_ =
                        std::make_shared<WorldGenerationProgress>(progress);
                    if (worldGenerationCache_)
                        worldGenerationCache_->updateProgress(progress);
                });
            if (worldGenerationCache_)
                worldGenerationCache_->publishResult(result);
            worldGenerationProgress_ =
                std::make_shared<WorldGenerationProgress>(result.progress);
            if (!result.success || !result.data ||
                !result.data->finalHeightSurface ||
                !result.data->finalDistanceSurface) {
                const std::string message =
                    result.cancelled
                        ? "world generation cancelled"
                        : std::string("world generation failed: ") +
                              (result.error.empty() ? "unknown error"
                                                    : result.error);
                std::cerr << "\tOpenWorld.loadScene: " << message
                          << std::endl;
                throw std::runtime_error(message);
            }
            worldGenerationData_ = result.data;
            worldGenerationManifest_ =
                std::make_shared<WorldGenerationManifest>(
                    result.data->manifest);
            geologicalSurface_ = result.data->geologicalSurface;
            erodedSurface_ = result.data->erodedSurface;
            roadSurface_ = result.data->roadSurface;
            heightSurface = result.data->finalHeightSurface;
            distanceSurface = result.data->finalDistanceSurface;
            selectedWaterLevel = result.data->effectiveWaterLevelMeters;
            if (!(selectedWaterLevel == selectedWaterLevel))
                selectedWaterLevel = result.data->config.waterLevelMeters;
            geologicalEvolution_ = result.data->geologicalEvolution;
            geologicalEvolvedSurface_ = result.data->geologicalEvolvedSurface;
            hydrologicalEvolution_ = result.data->hydrologicalEvolution;
            hydrologicalEvolvedSurface_ =
                result.data->hydrologicalEvolvedSurface;
            environmentField_ = result.data->environmentField;
            climateField_ = result.data->climateField;
            hydrologyField_ = result.data->hydrologyField;
            preErosionHydrology_ = result.data->preErosionHydrology;
            erosionField_ = result.data->erosionField;
            surfaceFormationField_ = result.data->surfaceFormationField;
            ecosystemField_ = result.data->ecosystemField;
            ecologicalWorld_ = result.data->ecologicalWorld;
            ecologicalRenderSnapshot_ = result.data->ecologicalRenderSnapshot;
            wildlifeWorld_ = result.data->wildlifeWorld;
            wildlifeRenderSnapshot_ = result.data->wildlifeRenderSnapshot;
            insectEcologyWorld_ = result.data->insectEcologyWorld;
            insectRenderSnapshot_ = result.data->insectRenderSnapshot;
            vegetationDensityField_ = result.data->vegetationDensityField;
            linearFeatureNetwork_ = result.data->linearFeatures;
            generatedByWorldGenesis = true;
            const WorldGenerationManifest& manifest =
                result.data->manifest;
            std::cout << "\tOpenWorld.loadScene: worldGenesis (worldId="
                      << manifest.worldId << ", seed=" << manifest.seed
                      << ", configHash=0x" << std::hex << std::setw(16)
                      << std::setfill('0') << manifest.configHash << std::dec
                      << std::setfill(' ') << ", enabled="
                      << manifest.enabledStages << ", completed="
                      << manifest.completedStages << ", rebuilt="
                      << manifest.rebuiltStages << ", reused="
                      << manifest.reusedStages << ", memory="
                      << result.data->memoryBytes() << " B)"
                      << std::endl;
            for (int i = 0; i < static_cast<int>(
                                    kWorldGenerationStageCount);
                 ++i) {
                const WorldGenerationStageResult& stageResult =
                    manifest.stages[static_cast<std::size_t>(i)];
                std::cout << "\t  [WorldGen " << worldGenerationStageLetter(
                                 static_cast<WorldGenerationStage>(i))
                          << "] "
                          << worldGenerationStageName(
                                 static_cast<WorldGenerationStage>(i))
                          << ": "
                          << worldGenerationStageStatusName(
                                 stageResult.status);
                if (stageResult.durationMs > 0.0)
                    std::cout << " (" << stageResult.durationMs << " ms)";
                if (!stageResult.message.empty())
                    std::cout << " - " << stageResult.message;
                std::cout << std::endl;
            }
        }
        if (generatedByWorldGenesis && ecologicalWorld_ &&
            ecologicalWorld_->valid()) {
            const EcologicalMetrics metrics = ecologicalWorld_->computeMetrics();
            std::cout << "\tOpenWorld.loadScene: ecological evolution ("
                      << "worldId=" << ecologicalWorld_->worldId()
                      << ", regionId=" << ecologicalWorld_->regionId()
                      << ", organisms=" << ecologicalWorld_->organismCount()
                      << ", cohorts=" << ecologicalWorld_->cohortCount()
                      << ", population=" << ecologicalWorld_->totalPopulation()
                      << ", time=" << ecologicalWorld_->currentTimeYears()
                      << " yr, biomass=" << metrics.totalBiomassKg << " kg"
                      << ", canopy=" << metrics.meanCanopyDensity
                      << ", species=" << metrics.speciesRichness
                      << ", memory=" << ecologicalWorld_->memoryBytes()
                      << " B)" << std::endl;
        }
        if (generatedByWorldGenesis && insectEcologyWorld_ &&
            insectEcologyWorld_->valid()) {
            const InsectMetrics metrics = insectEcologyWorld_->computeMetrics();
            std::cout << "\tOpenWorld.loadScene: insect ecology ("
                      << "worldId=" << insectEcologyWorld_->worldId()
                      << ", regionId=" << insectEcologyWorld_->regionId()
                      << ", individuals=" << insectEcologyWorld_->individualCount()
                      << ", colonies=" << insectEcologyWorld_->colonyCount()
                      << ", populations=" << insectEcologyWorld_->populationCount()
                      << ", total=" << insectEcologyWorld_->totalInsectPopulation()
                      << ", time=" << insectEcologyWorld_->currentTimeYears()
                      << " yr, biomass=" << metrics.insectBiomassKg << " kg"
                      << ", pollination=" << metrics.pollinationSuccess
                      << ", decomposition=" << metrics.decompositionKg
                      << " kg, memory=" << insectEcologyWorld_->memoryBytes()
                      << " B)" << std::endl;
        }
        if (generatedByWorldGenesis && wildlifeWorld_ &&
            wildlifeWorld_->valid()) {
            const WildlifeMetrics metrics = wildlifeWorld_->computeMetrics();
            std::cout << "\tOpenWorld.loadScene: wildlife ecosystem ("
                      << "worldId=" << wildlifeWorld_->worldId()
                      << ", regionId=" << wildlifeWorld_->regionId()
                      << ", individuals=" << wildlifeWorld_->individualCount()
                      << ", cohorts=" << wildlifeWorld_->cohortCount()
                      << ", population=" << wildlifeWorld_->totalPopulation()
                      << ", groups=" << wildlifeWorld_->groupCount()
                      << ", carcasses=" << wildlifeWorld_->carcassCount()
                      << ", time=" << wildlifeWorld_->currentTimeYears()
                      << " yr, biomass=" << metrics.totalBiomassKg << " kg"
                      << ", richness=" << metrics.speciesRichness
                      << ", memory=" << wildlifeWorld_->memoryBytes()
                      << " B)" << std::endl;
        }
        if (geologicalEvolution_ && geologicalEvolution_->finalState) {
            const GeologicalState& gs = *geologicalEvolution_->finalState;
            std::cout << "\tOpenWorld.loadScene: geologicalTime ("
                      << "events=" << geologicalEvolution_->completedEvents
                      << "/" << geologicalEvolution_->totalEvents
                      << ", age=" << gs.currentAgeMa() << " Ma, layers="
                      << gs.layers().size() << ", seaLevel="
                      << gs.seaLevelMeters() << " m, state="
                      << gs.memoryBytes() << " B, simulation="
                      << geologicalEvolution_->simulationMs << " ms)"
                      << std::endl;
        }
        if (hydrologicalEvolution_ && hydrologicalEvolution_->field) {
            const HydrologyEvolutionField& he =
                *hydrologicalEvolution_->field;
            const HydrologySedimentBudget& b = he.sedimentBudget();
            std::cout << "\tOpenWorld.loadScene: hydrologicalEvolution ("
                      << "channels=" << he.channels().size()
                      << ", lakes=" << he.lakes().size()
                      << ", deltas=" << he.deltas().size()
                      << ", waterfalls=" << he.waterfalls().size()
                      << ", steps=" << hydrologicalEvolution_->completedSteps
                      << ", eroded=" << b.erodedVolumeMeters3
                      << " m^3, deposited=" << b.depositedVolumeMeters3
                      << " m^3, balanceError=" << b.balanceErrorMeters3
                      << ", state=" << he.memoryBytes() << " B, simulation="
                      << hydrologicalEvolution_->simulationMs << " ms)"
                      << std::endl;
        }
        if (!generatedByWorldGenesis) {
        if (fibonacci) {
            auto surface = std::make_shared<FibonacciTerrainSurface>(
                settings.fibonacci, mapBox,
                settings.fibonacci.columnSamplingResolution);
            heightSurface = surface;
            distanceSurface = surface;
        } else {
            auto surface = std::make_shared<OpenWorldSurface>(
                settings.classicFbm, mapBox, kTileSize);
            heightSurface = surface;
            distanceSurface = surface;
        }
        selectedWaterLevel = fibonacci
            ? settings.fibonacci.waterLevel
            : settings.classicFbm.waterLevel;

        // Optional Phase 2 geological formation wraps the selected surface
        // before any live-layer mutation. Disabled (default) bypasses this
        // entirely and keeps the exact existing surface objects.
        geologicalSurface_.reset();
        if (settings.environment.formation.enabled) {
            auto geologicalSurface = createGeologicalSurface(
                settings.environment, heightSurface, distanceSurface, mapBox,
                kTileSize);
            if (geologicalSurface && geologicalSurface->valid()) {
                geologicalSurface_ = geologicalSurface;
                heightSurface = geologicalSurface;
                distanceSurface = geologicalSurface;
                std::cout << "\tOpenWorld.loadScene: geological formation ("
                          << "CPU-side, deterministic, refinement="
                          << geologicalSurface->formation()
                                 ->effectiveRefinementBandCount()
                          << ", bands="
                          << geologicalSurface->grid().width() << "x"
                          << geologicalSurface->grid().height() << ", "
                          << geologicalSurface->memoryBytes() << " B)"
                          << std::endl;
            } else {
                std::cerr << "\tOpenWorld.loadScene: geological formation "
                             "unavailable; using the selected base terrain"
                          << std::endl;
            }
        }

        // Optional Phase 12 geological time machine in legacy (World Genesis
        // disabled) Open World mode. It delegates erosion/weathering/river
        // incision to the existing ErosionField via the simulated geological
        // state, then wraps the evolved heights with the conservative
        // GeologicalEvolvedTerrainSurface. Direct Phase 6 erosion is skipped
        // when geological time is enabled because erosion is part of the
        // configured timeline.
        if (settings.geologicalTime.enabled && !generatedByWorldGenesis) {
            const auto timeStart = std::chrono::steady_clock::now();
            GeologicalTimelineConfig timeline = settings.geologicalTime;
            timeline.waterLevelMeters = selectedWaterLevel;
            timeline.sanitize();
            EnvironmentFieldConfig timeEnvConfig = settings.environment;
            timeEnvConfig.sanitize();
            if (timeEnvConfig.cacheCapacity == 0u)
                timeEnvConfig.cacheCapacity = 2048u;
            auto timeEnv = createMutableEnvironmentField(
                timeEnvConfig, heightSurface, mapBox, selectedWaterLevel,
                geologicalSurface_ ? geologicalSurface_->formation() : nullptr,
                true);
            ClimateConfig timeClimateConfig = settings.climate;
            timeClimateConfig.sanitize();
            std::shared_ptr<const ClimateField> timeClimate;
            if (timeClimateConfig.enabled) {
                auto climate = std::make_shared<ClimateField>(
                    heightSurface, mapBox, selectedWaterLevel,
                    timeClimateConfig, nullptr);
                if (climate && climate->valid()) timeClimate = climate;
            }
            HydrologyConfig timeHydroConfig = settings.hydrology;
            timeHydroConfig.enabled = true;
            timeHydroConfig.resolutionMeters = timeline.resolutionMeters;
            timeHydroConfig.sanitize();
            std::shared_ptr<const HydrologyField> timeHydrology;
            if (timeEnv && timeEnv->valid()) {
                HydrologyRunoffInput timeRunoff;
                const HydrologyRunoffInput* runoffPtr = nullptr;
                if (timeClimate && timeClimate->valid()) {
                    const glm::vec3 hmin = mapBox.getMin();
                    const glm::vec3 hmax = mapBox.getMax();
                    const float hstep = timeHydroConfig.resolutionMeters;
                    const int hcols = std::max(
                        2, static_cast<int>(std::ceil((hmax.x - hmin.x) / hstep)) + 1);
                    const int hrows = std::max(
                        2, static_cast<int>(std::ceil((hmax.z - hmin.z) / hstep)) + 1);
                    if (timeClimate->buildHydrologyRunoffInput(
                            hcols, hrows, hstep, glm::vec2(hmin.x, hmin.z),
                            timeClimate->queryFromConfig(), timeRunoff)) {
                        runoffPtr = &timeRunoff;
                    }
                }
                auto hydro = std::make_shared<HydrologyField>(
                    heightSurface, timeEnv.get(), mapBox, selectedWaterLevel,
                    timeHydroConfig, runoffPtr);
                if (hydro && hydro->valid()) {
                    timeHydrology = hydro;
                    timeEnv->attachHydrologyField(hydro);
                }
            }
            GeologicalSimulationInputs timeInputs;
            timeInputs.environment = timeEnv.get();
            timeInputs.climate = timeClimate.get();
            timeInputs.hydrology = timeHydrology.get();
            timeInputs.hydrologyConfig = timeHydroConfig;
            timeInputs.environmentConfig = timeEnvConfig;
            timeInputs.erosionConfig = settings.erosion;
            // Preserve the pre-evolution surface for the optional Task 29
            // history diagnostics and share the app-wide Task 27 controller.
            const std::shared_ptr<const HeightFunction> initialTimeSurface =
                heightSurface;
            MemoryBudgetController* memoryBudget =
                !octrees.empty() && octrees[0] != nullptr
                    ? octrees[0]->memoryBudgetController()
                    : nullptr;
            GeologicalTimeMachine machine;
            machine.setMemoryBudgetController(memoryBudget);
            if (!machine.initialize(timeline, heightSurface, mapBox,
                                    timeInputs) ||
                !machine.simulate()) {
                const std::string message =
                    "geological time simulation failed: " +
                    machine.lastError();
                std::cerr << "\tOpenWorld.loadScene: " << message
                          << std::endl;
                throw std::runtime_error(message);
            }
            GeologicalEvolutionResult evolution = machine.result();
            if (!evolution.valid || !evolution.finalState) {
                throw std::runtime_error(
                    "geological time simulation produced no state");
            }
            auto evolved = std::make_shared<GeologicalEvolvedTerrainSurface>(
                heightSurface, distanceSurface, evolution.finalState, mapBox,
                kTileSize);
            if (!evolved || !evolved->valid()) {
                throw std::runtime_error(
                    "geological evolved terrain surface unavailable");
            }
            geologicalEvolution_ =
                std::make_shared<const GeologicalEvolutionResult>(
                    std::move(evolution));
            geologicalEvolvedSurface_ = evolved;
            if (std::getenv("VULKAN_GEOLOGY_VALIDATION_VIEW") != nullptr) {
                geologicalHistoryDiagnostics_ =
                    buildGeologicalHistoryDiagnostics(
                        timeline, initialTimeSurface, mapBox, timeInputs,
                        memoryBudget);
                if (geologicalHistoryDiagnostics_) {
                    std::cout << "\tOpenWorld.loadScene: Task29 timeline "
                                 "diagnostics valid="
                              << (geologicalHistoryDiagnostics_->valid ? 1 : 0)
                              << " lines="
                              << geologicalHistoryDiagnostics_->lines.size()
                              << std::endl;
                    for (const std::string& line :
                         geologicalHistoryDiagnostics_->lines) {
                        std::cout << "[geology-validation] " << line
                                  << std::endl;
                    }
                }
            }
            heightSurface = evolved;
            distanceSurface = evolved;
            selectedWaterLevel =
                geologicalEvolution_->finalState->seaLevelMeters();
            const double timeMs =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - timeStart)
                    .count();
            std::cout << "\tOpenWorld.loadScene: geologicalTime ("
                      << "events=" << geologicalEvolution_->completedEvents
                      << "/" << geologicalEvolution_->totalEvents
                      << ", age="
                      << geologicalEvolution_->finalState->currentAgeMa()
                      << " Ma, layers="
                      << geologicalEvolution_->finalState->layers().size()
                      << ", seaLevel=" << selectedWaterLevel << " m, state="
                      << geologicalEvolution_->finalState->memoryBytes()
                      << " B, simulation=" << timeMs << " ms)"
                      << std::endl;
        }

        // Optional Phase 13 dynamic hydrological landscape evolution in
        // legacy (World Genesis disabled) Open World mode. Runs over the
        // current (possibly geologically evolved) terrain before final
        // environment/hydrology/water/forest build; skips direct Phase 6
        // erosion when enabled because the dynamic system owns channel,
        // flood, delta, lake and hillslope evolution.
        if (settings.hydrologicalEvolution.enabled && !generatedByWorldGenesis) {
            const auto hydroEvoStart = std::chrono::steady_clock::now();
            HydrologyEvolutionConfig evoConfig =
                settings.hydrologicalEvolution;
            evoConfig.sanitize();
            EnvironmentFieldConfig evoEnvConfig = settings.environment;
            evoEnvConfig.sanitize();
            if (evoEnvConfig.cacheCapacity == 0u)
                evoEnvConfig.cacheCapacity = 2048u;
            const GeologicalState* legacyGeoState =
                geologicalEvolution_ && geologicalEvolution_->finalState
                    ? geologicalEvolution_->finalState.get()
                    : nullptr;
            auto evoEnv = createMutableEnvironmentField(
                evoEnvConfig, heightSurface, mapBox, selectedWaterLevel,
                geologicalSurface_ ? geologicalSurface_->formation() : nullptr,
                true, legacyGeoState);
            ClimateConfig evoClimateConfig = settings.climate;
            evoClimateConfig.sanitize();
            std::shared_ptr<const ClimateField> evoClimate;
            if (evoClimateConfig.enabled) {
                auto climate = std::make_shared<ClimateField>(
                    heightSurface, mapBox, selectedWaterLevel,
                    evoClimateConfig, nullptr);
                if (climate && climate->valid()) evoClimate = climate;
            }
            HydrologyConfig evoHydroConfig = settings.hydrology;
            evoHydroConfig.enabled = true;
            evoHydroConfig.resolutionMeters = evoConfig.resolutionMeters;
            evoHydroConfig.sanitize();
            std::shared_ptr<const HydrologyField> evoHydro;
            if (evoEnv && evoEnv->valid()) {
                HydrologyRunoffInput evoRunoff;
                const HydrologyRunoffInput* runoffPtr = nullptr;
                if (evoClimate && evoClimate->valid()) {
                    const glm::vec3 hmin = mapBox.getMin();
                    const glm::vec3 hmax = mapBox.getMax();
                    const float hstep = evoHydroConfig.resolutionMeters;
                    const int hcols = std::max(
                        2, static_cast<int>(std::ceil((hmax.x - hmin.x) / hstep)) + 1);
                    const int hrows = std::max(
                        2, static_cast<int>(std::ceil((hmax.z - hmin.z) / hstep)) + 1);
                    if (evoClimate->buildHydrologyRunoffInput(
                            hcols, hrows, hstep, glm::vec2(hmin.x, hmin.z),
                            evoClimate->queryFromConfig(), evoRunoff)) {
                        runoffPtr = &evoRunoff;
                    }
                }
                auto hydro = std::make_shared<HydrologyField>(
                    heightSurface, evoEnv.get(), mapBox, selectedWaterLevel,
                    evoHydroConfig, runoffPtr);
                if (hydro && hydro->valid()) {
                    evoHydro = hydro;
                    evoEnv->attachHydrologyField(hydro);
                }
            }
            HydrologyEvolutionInput evoInput;
            evoInput.climate = evoClimate.get();
            evoInput.environment = evoEnv.get();
            evoInput.initialHydrology = evoHydro.get();
            evoInput.geologicalState = legacyGeoState;
            evoInput.hydrologyConfig = evoHydroConfig;
            evoInput.environmentConfig = evoEnvConfig;
            evoInput.erosionConfig = settings.erosion;
            evoInput.climateConfig = evoClimateConfig;
            evoInput.waterLevelMeters = selectedWaterLevel;
            HydrologyEvolutionSimulator evoSimulator;
            if (!evoSimulator.initialize(evoConfig, heightSurface, mapBox,
                                          evoInput) ||
                !evoSimulator.simulate()) {
                const std::string message =
                    "hydrological landscape evolution failed: " +
                    evoSimulator.lastError();
                std::cerr << "\tOpenWorld.loadScene: " << message
                          << std::endl;
                throw std::runtime_error(message);
            }
            HydrologyEvolutionResult evoResult = evoSimulator.result();
            if (!evoResult.valid || !evoResult.field) {
                throw std::runtime_error(
                    "hydrological landscape evolution produced no field");
            }
            auto evoSurface = std::make_shared<HydrologyEvolvedTerrainSurface>(
                heightSurface, distanceSurface, evoResult.field, mapBox,
                kTileSize);
            if (!evoSurface || !evoSurface->valid()) {
                throw std::runtime_error(
                    "hydrological evolved terrain surface unavailable");
            }
            if (geologicalEvolution_ && geologicalEvolution_->finalState &&
                evoResult.field->heights().size() ==
                    evoResult.field->initialHeights().size()) {
                auto updatedState =
                    std::make_shared<GeologicalState>(
                        *geologicalEvolution_->finalState);
                std::vector<float> delta(evoResult.field->heights().size(),
                                         0.0f);
                for (std::size_t i = 0; i < delta.size(); ++i) {
                    delta[i] = evoResult.field->heights()[i] -
                               evoResult.field->initialHeights()[i];
                }
                if (updatedState->applySurfaceDeltaField(
                        evoResult.field->bounds(),
                        evoResult.field->gridWidth(),
                        evoResult.field->gridHeight(), delta,
                        "hydrological-landscape-evolution",
                        GeologicalDepositType::Alluvial)) {
                    auto updatedEvolution =
                        std::make_shared<GeologicalEvolutionResult>(
                            *geologicalEvolution_);
                    updatedEvolution->finalState = updatedState;
                    geologicalEvolution_ = updatedEvolution;
                }
            }
            hydrologicalEvolution_ =
                std::make_shared<const HydrologyEvolutionResult>(evoResult);
            hydrologicalEvolvedSurface_ = evoSurface;
            heightSurface = evoSurface;
            distanceSurface = evoSurface;
            selectedWaterLevel = evoResult.field->waterLevelMeters();
            const double evoMs =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - hydroEvoStart)
                    .count();
            const HydrologySedimentBudget& b =
                evoResult.field->sedimentBudget();
            std::cout << "\tOpenWorld.loadScene: hydrologicalEvolution ("
                      << "channels=" << evoResult.field->channels().size()
                      << ", lakes=" << evoResult.field->lakes().size()
                      << ", deltas=" << evoResult.field->deltas().size()
                      << ", waterfalls=" << evoResult.field->waterfalls().size()
                      << ", steps=" << evoResult.completedSteps
                      << ", eroded=" << b.erodedVolumeMeters3
                      << " m^3, deposited=" << b.depositedVolumeMeters3
                      << " m^3, balanceError=" << b.balanceErrorMeters3
                      << ", state=" << evoResult.field->memoryBytes()
                      << " B, simulation=" << evoMs << " ms)" << std::endl;
        }

        // Optional Phase 6 landscape evolution / erosion. It builds an
        // internal initial hydrology over the selected/geological terrain,
        // runs deterministic hydraulic/thermal/weathering/sediment iterations
        // and wraps the surface with ErodedTerrainSurface before roads,
        // final fields, hydrology, vegetation, water stamping and forest are
        // built on the evolved surface. Original terrain is kept separately by
        // ErosionField and is never mutated.
        erosionField_.reset();
        erodedSurface_.reset();
        preErosionHydrology_.reset();
        ErosionConfig erosionConfig = settings.erosion;
        erosionConfig.sanitize();
        if (erosionConfig.enabled && !settings.geologicalTime.enabled &&
            !settings.hydrologicalEvolution.enabled) {
            EnvironmentFieldConfig erosionEnvConfig = settings.environment;
            erosionEnvConfig.sanitize();
            if (erosionEnvConfig.cacheCapacity == 0u)
                erosionEnvConfig.cacheCapacity = 2048u;
            auto erosionEnv = createMutableEnvironmentField(
                erosionEnvConfig, heightSurface, mapBox,
                selectedWaterLevel,
                geologicalSurface_ ? geologicalSurface_->formation()
                                   : nullptr,
                true);
            HydrologyConfig erosionHydroConfig = settings.hydrology;
            erosionHydroConfig.enabled = true;
            if (!settings.hydrology.enabled)
                erosionHydroConfig.resolutionMeters =
                    erosionConfig.resolutionMeters;
            erosionHydroConfig.sanitize();
            if (erosionEnv && erosionEnv->valid()) {
                const auto hydroStart = std::chrono::steady_clock::now();
                auto erosionHydrology = createHydrologyField(
                    erosionHydroConfig, heightSurface, *erosionEnv, mapBox,
                    selectedWaterLevel);
                const double erosionHydroMs =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - hydroStart).count();
                preErosionHydrology_ = erosionHydrology;
                if (erosionHydrology) {
                    const auto erosionStart = std::chrono::steady_clock::now();
                    auto erosion = std::make_shared<ErosionField>(
                        heightSurface, erosionEnv.get(),
                        erosionHydrology.get(), mapBox, selectedWaterLevel,
                        erosionConfig);
                    const double erosionMs =
                        std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - erosionStart)
                            .count();
                    if (erosion && erosion->valid()) {
                        auto eroded = std::make_shared<ErodedTerrainSurface>(
                            heightSurface, distanceSurface, erosion, mapBox,
                            kTileSize);
                        if (eroded && eroded->valid()) {
                            erosionField_ = erosion;
                            erodedSurface_ = eroded;
                            heightSurface = eroded;
                            distanceSurface = eroded;
                            glm::vec2 changedMin, changedMax;
                            const bool hasChanged = erosion->changedBounds(
                                changedMin, changedMax);
                            std::cout << "\tOpenWorld.loadScene: erosion ("
                                      << erosion->cellCount() << " cells, "
                                      << erosion->cellStepMeters() << " m, "
                                      << erosion->iterationsCompleted()
                                      << " iterations, "
                                      << erosion->changedCellCount()
                                      << " changed cells, "
                                      << erosion->totalErodedVolumeMeters3()
                                      << " m^3 eroded / "
                                      << erosion->totalDepositedVolumeMeters3()
                                      << " m^3 deposited, exported="
                                      << erosion->exportedSedimentVolumeMeters3()
                                      << " m^3, accountingError="
                                      << erosion->sedimentAccountingError()
                                      << ", " << erosion->memoryBytes()
                                      << " field B, "
                                      << eroded->memoryBytes()
                                      << " surface B, initialHydrology="
                                      << erosionHydroMs << " ms, "
                                      << "simulation=" << erosionMs << " ms)"
                                      << std::endl;
                            if (hasChanged) {
                                std::cout << "\tOpenWorld.loadScene: erosion "
                                             "changed bounds ("
                                          << changedMin.x << ", "
                                          << changedMin.y << ") - ("
                                          << changedMax.x << ", "
                                          << changedMax.y
                                          << "); original terrain retained"
                                          << std::endl;
                            }
                            if (linearFeatureNetwork_ &&
                                linearFeatureNetwork_->valid()) {
                                std::cout << "\tOpenWorld.loadScene: erosion "
                                             "road policy: existing linear "
                                             "features preserved and "
                                             "re-evaluated on the evolved "
                                             "surface"
                                          << std::endl;
                            }
                        } else {
                            std::cerr << "\tOpenWorld.loadScene: erosion "
                                         "surface unavailable; using "
                                         "original terrain"
                                      << std::endl;
                            erosionField_.reset();
                        }
                    } else {
                        std::cerr << "\tOpenWorld.loadScene: erosion field "
                                     "unavailable; using original terrain"
                                  << std::endl;
                    }
                } else {
                    std::cerr << "\tOpenWorld.loadScene: erosion initial "
                                 "hydrology unavailable; using original "
                                 "terrain"
                              << std::endl;
                }
            } else {
                std::cerr << "\tOpenWorld.loadScene: erosion environment "
                             "field unavailable; using original terrain"
                          << std::endl;
            }
        }

        // Optional Phase 4 terrain-aware roads/paths. Route requests are
        // resolved against the pre-road environmental field; the resulting
        // network builds vertical profiles on the selected/geological surface
        // and wraps the surface with a conservative road-modified grid when
        // terrain modification is enabled. Disabled/bypassed keeps the exact
        // original surface objects and SDF paths.
        linearFeatureNetwork_.reset();
        roadSurface_.reset();
        LinearFeatureConfig linearConfig = settings.linearFeatures;
        linearConfig.sanitize();
        if (linearConfig.enabled) {
            std::vector<LinearFeature> resolvedFeatures = linearConfig.features;
            if (!linearConfig.routeRequests.empty()) {
                EnvironmentFieldConfig routeFieldConfig = settings.environment;
                routeFieldConfig.sanitize();
                if (routeFieldConfig.cacheCapacity == 0u)
                    routeFieldConfig.cacheCapacity = 2048u;
                auto routeField = createMutableEnvironmentField(
                    routeFieldConfig, heightSurface, mapBox,
                    selectedWaterLevel,
                    geologicalSurface_ ? geologicalSurface_->formation()
                                       : nullptr,
                    true);
                if (routeField && routeField->valid()) {
                    if (settings.climate.enabled) {
                        ClimateConfig routeClimateConfig = settings.climate;
                        routeClimateConfig.sanitize();
                        auto routeClimate = std::make_shared<ClimateField>(
                            heightSurface, mapBox, selectedWaterLevel,
                            routeClimateConfig, nullptr);
                        if (routeClimate && routeClimate->valid()) {
                            routeField->attachClimateField(routeClimate);
                            if (settings.hydrology.enabled) {
                                HydrologyConfig routeHydroConfig =
                                    settings.hydrology;
                                routeHydroConfig.sanitize();
                                const glm::vec3 rmin = mapBox.getMin();
                                const glm::vec3 rmax = mapBox.getMax();
                                const float rstep =
                                    routeHydroConfig.resolutionMeters;
                                const int rcols = std::max(
                                    2, static_cast<int>(std::ceil(
                                           (rmax.x - rmin.x) / rstep)) + 1);
                                const int rrows = std::max(
                                    2, static_cast<int>(std::ceil(
                                           (rmax.z - rmin.z) / rstep)) + 1);
                                HydrologyRunoffInput routeRunoff;
                                if (routeClimate->buildHydrologyRunoffInput(
                                        rcols, rrows, rstep,
                                        glm::vec2(rmin.x, rmin.z),
                                        routeClimate->queryFromConfig(),
                                        routeRunoff)) {
                                    auto routeHydrology = createHydrologyField(
                                        routeHydroConfig, heightSurface,
                                        *routeField, mapBox,
                                        selectedWaterLevel, &routeRunoff);
                                    if (routeHydrology)
                                        routeField->attachHydrologyField(
                                            routeHydrology);
                                } else {
                                    auto routeHydrology = createHydrologyField(
                                        routeHydroConfig, heightSurface,
                                        *routeField, mapBox,
                                        selectedWaterLevel);
                                    if (routeHydrology)
                                        routeField->attachHydrologyField(
                                            routeHydrology);
                                }
                            }
                        } else if (settings.hydrology.enabled) {
                            auto routeHydrology = createHydrologyField(
                                settings.hydrology, heightSurface, *routeField,
                                mapBox, selectedWaterLevel);
                            if (routeHydrology)
                                routeField->attachHydrologyField(routeHydrology);
                        }
                    } else if (settings.hydrology.enabled) {
                        auto routeHydrology = createHydrologyField(
                            settings.hydrology, heightSurface, *routeField,
                            mapBox, selectedWaterLevel);
                        if (routeHydrology)
                            routeField->attachHydrologyField(routeHydrology);
                    }
                    resolvedFeatures = LinearRoutePlanner::resolveRequests(
                        *routeField, linearConfig, resolvedFeatures);
                } else {
                    std::cerr << "\tOpenWorld.loadScene: linear feature route "
                                 "requests need a valid environmental field; "
                                 "only authored features are used"
                              << std::endl;
                }
            }
            LinearFeatureConfig buildConfig = linearConfig;
            buildConfig.features = std::move(resolvedFeatures);
            buildConfig.routeRequests.clear();
            buildConfig.sanitize();
            linearFeatureNetwork_ = LinearFeatureNetwork::build(
                buildConfig, heightSurface, mapBox, selectedWaterLevel);
            if (linearFeatureNetwork_) {
                if (buildConfig.terrainModificationEnabled) {
                    auto roadSurface =
                        std::make_shared<RoadModifiedTerrainSurface>(
                            heightSurface, distanceSurface,
                            linearFeatureNetwork_, mapBox, kTileSize);
                    if (roadSurface && roadSurface->valid()) {
                        roadSurface_ = roadSurface;
                        heightSurface = roadSurface;
                        distanceSurface = roadSurface;
                    } else {
                        std::cerr << "\tOpenWorld.loadScene: road terrain "
                                     "modification unavailable; painting "
                                     "surfaces on the original terrain"
                                  << std::endl;
                    }
                }
                std::cout << "\tOpenWorld.loadScene: linear features ("
                          << linearFeatureNetwork_->featureCount()
                          << " features, "
                          << (roadSurface_ ? "terrain modification on"
                                           : "terrain modification off")
                          << ", "
                          << (buildConfig.vegetationClearanceEnabled
                                  ? "vegetation clearance on"
                                  : "vegetation clearance off")
                          << ", "
                          << linearFeatureNetwork_->memoryBytes() << " B, "
                          << (roadSurface_
                                  ? roadSurface_->memoryBytes()
                                  : 0u)
                          << " B terrain grid)" << std::endl;
            } else {
                std::cerr << "\tOpenWorld.loadScene: linear feature network "
                             "unavailable (no valid curves)"
                          << std::endl;
            }
        }

        // Build the optional CPU environmental field before mutating live
        // octree layers. It wraps the same selected height surface used by
        // terrain, water and forest; no second terrain sampler or SDF change.
        // Environmental vegetation/linear features need the field even when
        // standalone field/formation blocks are off, so force-build it and
        // give it a small exact-point cache for repeated spatial queries.
        EnvironmentFieldConfig fieldConfig = settings.environment;
        const GeologicalState* legacyGeoState =
            geologicalEvolution_ ? geologicalEvolution_->finalState.get()
                                 : nullptr;
        const HydrologyEvolutionField* legacyHydroEvolution =
            hydrologicalEvolution_ ? hydrologicalEvolution_->field.get()
                                   : nullptr;
        if ((settings.vegetationDensity.enabled ||
             settings.linearFeatures.enabled || settings.hydrology.enabled ||
             settings.climate.enabled || settings.erosion.enabled ||
             settings.ecosystem.enabled ||
             settings.ecologicalEvolution.enabled ||
             settings.wildlife.enabled ||
             settings.insectEcology.enabled ||
             settings.geologicalTime.enabled ||
             settings.hydrologicalEvolution.enabled) &&
            fieldConfig.cacheCapacity == 0u) {
            fieldConfig.cacheCapacity = 8192u;
        }
        environmentField_.reset();
        hydrologyField_.reset();
        climateField_.reset();
        ecosystemField_.reset();
        auto mutableEnvironment = createMutableEnvironmentField(
            fieldConfig, heightSurface, mapBox, selectedWaterLevel,
            geologicalSurface_ ? geologicalSurface_->formation() : nullptr,
            settings.vegetationDensity.enabled ||
                settings.linearFeatures.enabled ||
                settings.hydrology.enabled ||
                settings.climate.enabled ||
                settings.erosion.enabled ||
                settings.ecosystem.enabled ||
                settings.ecologicalEvolution.enabled ||
                settings.wildlife.enabled ||
                settings.insectEcology.enabled ||
                settings.geologicalTime.enabled ||
                settings.hydrologicalEvolution.enabled,
            legacyGeoState, legacyHydroEvolution);
        ClimateConfig climateConfig = settings.climate;
        climateConfig.sanitize();
        double climateMs = 0.0;
        if (mutableEnvironment && mutableEnvironment->valid() &&
            climateConfig.enabled) {
            const auto climateStart = std::chrono::steady_clock::now();
            auto climate = std::make_shared<ClimateField>(
                heightSurface, mapBox, selectedWaterLevel, climateConfig,
                nullptr);
            climateMs += std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - climateStart)
                             .count();
            if (climate && climate->valid()) {
                climateField_ = climate;
                mutableEnvironment->attachClimateField(climate);
            } else {
                std::cerr << "\tOpenWorld.loadScene: climate field "
                             "unavailable; continuing without it"
                          << std::endl;
            }
        }
        if (mutableEnvironment && mutableEnvironment->valid() &&
            settings.hydrology.enabled && erosionField_ && erosionField_->valid() &&
            !erosionConfig.recalculateHydrology && preErosionHydrology_ &&
            preErosionHydrology_->valid()) {
            mutableEnvironment->attachHydrologyField(preErosionHydrology_);
            hydrologyField_ = preErosionHydrology_;
            std::cout << "\tOpenWorld.loadScene: hydrology reused from "
                         "pre-erosion terrain (recalculateHydrology=off)"
                      << std::endl;
        } else if (mutableEnvironment && mutableEnvironment->valid() &&
            settings.hydrology.enabled) {
            HydrologyConfig hydroConfig = settings.hydrology;
            hydroConfig.sanitize();
            HydrologyRunoffInput climateRunoff;
            const HydrologyRunoffInput* climateRunoffPtr = nullptr;
            if (climateField_ && climateField_->valid()) {
                const glm::vec3 hmin = mapBox.getMin();
                const glm::vec3 hmax = mapBox.getMax();
                const float hstep = hydroConfig.resolutionMeters;
                const int hcols = std::max(
                    2, static_cast<int>(std::ceil((hmax.x - hmin.x) / hstep)) +
                           1);
                const int hrows = std::max(
                    2, static_cast<int>(std::ceil((hmax.z - hmin.z) / hstep)) +
                           1);
                if (climateField_->buildHydrologyRunoffInput(
                        hcols, hrows, hstep, glm::vec2(hmin.x, hmin.z),
                        climateField_->queryFromConfig(), climateRunoff)) {
                    climateRunoffPtr = &climateRunoff;
                }
            }
            const auto hydroStart = std::chrono::steady_clock::now();
            auto hydrology = createHydrologyField(
                hydroConfig, heightSurface, *mutableEnvironment, mapBox,
                selectedWaterLevel, climateRunoffPtr);
            const double hydroMs =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - hydroStart)
                    .count();
            if (hydrology) {
                mutableEnvironment->attachHydrologyField(hydrology);
                hydrologyField_ = hydrology;
                if (climateRunoffPtr) {
                    std::cout << "\tOpenWorld.loadScene: hydrology climate "
                                 "runoff input ("
                              << climateRunoff.gridWidth << "x"
                              << climateRunoff.gridHeight << " cells, "
                              << "strength=" << climateRunoff.strength
                              << ")" << std::endl;
                }
                std::cout << "\tOpenWorld.loadScene: hydrology ("
                          << hydrology->cellCount() << " cells, "
                          << hydrology->cellStepMeters() << " m, "
                          << hydrology->channelCellCount() << " channel cells, "
                          << hydrology->rivers().size() << " river segments, "
                          << hydrology->lakes().size() << " lakes, "
                          << hydrology->closedBasinCellCount()
                          << " closed-basin cells, "
                          << hydrology->memoryBytes() << " B, " << hydroMs
                          << " ms)" << std::endl;
                if (linearFeatureNetwork_ &&
                    linearFeatureNetwork_->valid()) {
                    const HydrologyRoadImpact impact =
                        hydrology->analyzeLinearFeatures(
                            *linearFeatureNetwork_);
                    std::cout << "\tOpenWorld.loadScene: hydrology road "
                                 "interaction (channelCrossings="
                              << impact.channelCrossings
                              << ", lakeCrossings=" << impact.lakeCrossings
                              << ", floodProneLength="
                              << impact.floodProneLengthMeters
                              << " m, wetlandLength="
                              << impact.wetlandLengthMeters << " m, "
                              << impact.totalLengthMeters
                              << " m sampled)" << std::endl;
                }
            } else {
                std::cerr << "\tOpenWorld.loadScene: hydrology field "
                             "unavailable; continuing without it" << std::endl;
            }
        }
        if (mutableEnvironment && mutableEnvironment->valid() &&
            climateConfig.enabled && hydrologyField_ &&
            hydrologyField_->valid()) {
            const auto finalClimateStart = std::chrono::steady_clock::now();
            auto finalClimate = std::make_shared<ClimateField>(
                heightSurface, mapBox, selectedWaterLevel, climateConfig,
                hydrologyField_.get());
            climateMs += std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() -
                             finalClimateStart)
                             .count();
            if (finalClimate && finalClimate->valid()) {
                climateField_ = finalClimate;
                mutableEnvironment->attachClimateField(finalClimate);
            }
        }
        if (climateField_ && climateField_->valid()) {
            std::cout << "\tOpenWorld.loadScene: climate ("
                      << climateField_->cellCount() << " cells, "
                      << climateField_->cellStepMeters() << " m, "
                      << "meanTemp="
                      << climateField_->meanTemperatureC() << " C, "
                      << "meanPrecip="
                      << climateField_->meanPrecipitationMmPerYear()
                      << " mm/yr, meanRainShadow="
                      << climateField_->meanRainShadow()
                      << ", meanWindExposure="
                      << climateField_->meanWindExposure()
                      << ", meanSnowline="
                      << climateField_->meanSnowlineMeters() << " m, "
                      << climateField_->memoryBytes() << " B, " << climateMs
                      << " ms)" << std::endl;
        }
        environmentField_ = mutableEnvironment;
        if (settings.environment.enabled ||
            settings.environment.formation.enabled ||
            settings.vegetationDensity.enabled ||
            settings.linearFeatures.enabled ||
            settings.hydrology.enabled ||
            settings.climate.enabled ||
            settings.erosion.enabled ||
            settings.ecosystem.enabled ||
            settings.ecologicalEvolution.enabled ||
            settings.wildlife.enabled ||
            settings.insectEcology.enabled ||
            settings.geologicalTime.enabled ||
            settings.hydrologicalEvolution.enabled) {
            std::cout << "\tOpenWorld.loadScene: environmental field ("
                      << (environmentField_ && environmentField_->valid()
                              ? "CPU-side, deterministic, read-only"
                              : "unavailable")
                      << ", seed=" << settings.environment.seed
                      << ", step=" << settings.environment.sampleStepMeters
                      << " m"
                      << (settings.environment.formation.enabled
                              ? ", formation=on"
                              : "")
                      << (hydrologyField_ ? ", hydrology=on" : "")
                      << (climateField_ ? ", climate=on" : "")
                      << (erosionField_ ? ", erosion=on" : "")
                      << ")" << std::endl;
        }

        // Optional Phase 3 environmental vegetation density field. Disabled
        // (default) allocates nothing and leaves placement unchanged.
        vegetationDensityField_.reset();
        if (settings.vegetationDensity.enabled) {
            vegetationDensityField_ = createVegetationDensityField(
                settings.vegetationDensity, environmentField_,
                defaultVegetationProfiles(), linearFeatureNetwork_);
            if (vegetationDensityField_) {
                std::cout << "\tOpenWorld.loadScene: vegetation density field ("
                          << vegetationDensityField_->enabledProfileCount()
                          << " profiles, clustering="
                          << vegetationDensityField_->config().clustering
                          << ", patchScale="
                          << vegetationDensityField_->config()
                                 .forestPatchScaleMeters
                          << " m, " << vegetationDensityField_->memoryBytes()
                          << " B)" << std::endl;
            } else {
                std::cerr << "\tOpenWorld.loadScene: vegetation density field "
                             "unavailable; using original vegetation behavior"
                          << std::endl;
            }
        }

        // Optional Phase 10 ecosystem / emergent biome field. It reads the
        // final environmental/climate/hydrology state once and is shared
        // read-only with the tree forest and grass sampling workers. Disabled
        // allocates nothing and preserves exact legacy placement.
        ecosystemField_.reset();
        ecologicalWorld_.reset();
        ecologicalRenderSnapshot_.reset();
        if (settings.ecosystem.enabled) {
            const auto ecoStart = std::chrono::steady_clock::now();
            ecosystemField_ = createEcosystemField(settings.ecosystem,
                                                   environmentField_);
            const double ecoMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - ecoStart).count();
            if (ecosystemField_) {
                std::cout << "\tOpenWorld.loadScene: ecosystem ("
                          << ecosystemField_->cellCount() << " cells, "
                          << ecosystemField_->cellStepMeters() << " m, "
                          << ecosystemField_->enabledProfileCount()
                          << " species, preset="
                          << ecosystemPresetName(
                                 ecosystemField_->config().preset)
                          << ", steps=" << ecosystemField_->simulationSteps()
                          << ", canopy="
                          << ecosystemField_->meanCanopyCoverage()
                          << ", diversity="
                          << ecosystemField_->meanSpeciesDiversity()
                          << ", disturbed="
                          << ecosystemField_->disturbedCellCount()
                          << " cells, " << ecosystemField_->memoryBytes()
                          << " B, " << ecoMs << " ms)" << std::endl;
            } else {
                std::cerr << "\tOpenWorld.loadScene: ecosystem field "
                             "unavailable; using previous vegetation behavior"
                          << std::endl;
            }
        }


        // Optional Phase 14 persistent living worlds / long-term ecological
        // evolution. Runs after final environment/climate/hydrology/ecosystem
        // state and before forest/grass placement; immutable render snapshot is
        // consumed by existing placement/render paths without owning the sim.
        if (settings.ecologicalEvolution.enabled) {
            const auto ecoStart = std::chrono::steady_clock::now();
            auto world = std::make_shared<EcologicalWorld>();
            if (world->initialize(settings.ecologicalEvolution,
                                  environmentField_,
                                  surfaceFormationField_.get(),
                                  ecosystemField_.get())) {
                const bool completed = world->simulate();
                const double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - ecoStart).count();
                if (completed) {
                    ecologicalWorld_ = world;
                    ecologicalRenderSnapshot_ =
                        world->createRenderSnapshot();
                    const EcologicalMetrics metrics = world->computeMetrics();
                    std::cout << "\tOpenWorld.loadScene: ecological evolution ("
                              << "worldId=" << world->worldId()
                              << ", regionId=" << world->regionId()
                              << ", organisms=" << world->organismCount()
                              << ", cohorts=" << world->cohortCount()
                              << ", population=" << world->totalPopulation()
                              << ", time=" << world->currentTimeYears() << " yr"
                              << ", biomass=" << metrics.totalBiomassKg
                              << " kg, canopy=" << metrics.meanCanopyDensity
                              << ", species=" << metrics.speciesRichness
                              << ", memory=" << world->memoryBytes()
                              << " B, " << ms << " ms)" << std::endl;
                } else {
                    std::cerr << "\tOpenWorld.loadScene: ecological evolution "
                              << "failed: " << world->lastError() << std::endl;
                }
            } else {
                std::cerr << "\tOpenWorld.loadScene: ecological evolution "
                          << "unavailable: " << world->lastError()
                          << std::endl;
            }
        }

        // Optional Phase 16 persistent insect/pollinator/soil/fungal ecology.
        // Runs after the ecological world and before wildlife so wildlife can
        // consume actual insect/soil-organism biomass through the food-web
        // provider; immutable render snapshot feeds the shared dynamic-SDF
        // insect renderer without owning simulation state.
        if (settings.insectEcology.enabled) {
            const auto insectStart = std::chrono::steady_clock::now();
            auto world = std::make_shared<InsectEcologyWorld>();
            if (world->initialize(settings.insectEcology, environmentField_,
                                  surfaceFormationField_.get(),
                                  ecologicalWorld_.get())) {
                const double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - insectStart).count();
                insectEcologyWorld_ = world;
                insectRenderSnapshot_ = world->createRenderSnapshot();
                const InsectMetrics metrics = world->computeMetrics();
                std::cout << "\tOpenWorld.loadScene: insect ecology ("
                          << "worldId=" << world->worldId()
                          << ", regionId=" << world->regionId()
                          << ", individuals=" << world->individualCount()
                          << ", colonies=" << world->colonyCount()
                          << ", populations=" << world->populationCount()
                          << ", total=" << world->totalInsectPopulation()
                          << ", time=" << world->currentTimeYears()
                          << " yr, biomass=" << metrics.insectBiomassKg
                          << " kg, pollination=" << metrics.pollinationSuccess
                          << ", decomposition=" << metrics.decompositionKg
                          << " kg, memory=" << world->memoryBytes()
                          << " B, " << ms << " ms)" << std::endl;
            } else {
                std::cerr << "\tOpenWorld.loadScene: insect ecology "
                          << "unavailable: " << world->lastError()
                          << std::endl;
            }
        }

        // Optional Phase 15 persistent wildlife/animal ecosystem simulation.
        // Runs after the optional ecological world and before placement;
        // immutable render snapshot is consumed by the shared dynamic-SDF
        // wildlife renderer without owning simulation state.
        if (settings.wildlife.enabled) {
            const auto wildlifeStart = std::chrono::steady_clock::now();
            auto world = std::make_shared<WildlifeWorld>();
            if (world->initialize(settings.wildlife, environmentField_,
                                  surfaceFormationField_.get(),
                                  ecologicalWorld_.get())) {
                if (insectEcologyWorld_ && insectEcologyWorld_->valid())
                    world->setInsectFoodProvider(insectEcologyWorld_.get());
                const double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - wildlifeStart).count();
                wildlifeWorld_ = world;
                wildlifeRenderSnapshot_ = world->createRenderSnapshot();
                const WildlifeMetrics metrics = world->computeMetrics();
                std::cout << "\tOpenWorld.loadScene: wildlife ecosystem ("
                          << "worldId=" << world->worldId()
                          << ", regionId=" << world->regionId()
                          << ", individuals=" << world->individualCount()
                          << ", cohorts=" << world->cohortCount()
                          << ", population=" << world->totalPopulation()
                          << ", groups=" << world->groupCount()
                          << ", carcasses=" << world->carcassCount()
                          << ", time=" << world->currentTimeYears()
                          << " yr, biomass=" << metrics.totalBiomassKg
                          << " kg, richness=" << metrics.speciesRichness
                          << ", memory=" << world->memoryBytes()
                          << " B, " << ms << " ms)" << std::endl;
            } else {
                std::cerr << "\tOpenWorld.loadScene: wildlife ecosystem "
                          << "unavailable: " << world->lastError()
                          << std::endl;
            }
        }

        } // !generatedByWorldGenesis

        // Align terrain, water and the scene-local forest on one 8,192 m root
        // cube so the GPU rung gate and raymarch descent share a root lattice.
        opaqueLayer.setMin(rootMin);
        opaqueLayer.setLength(kMapRootSize);
        opaqueLayer.reset();

        {
            std::cout << "\tOpenWorld.loadScene: landscape ("
                      << (fibonacci
                              ? "Fibonacci Curves, 8.192 km real-world map, "
                                "Golden Angle hierarchical curve network, "
                                "capped-cylinder columns, biome-gated 0 m "
                                "flattening"
                              : "IQ fBM SDF, 8.192 km real-world map, 512 m "
                                "relief, capped-cylinder columns, biome-gated "
                                "0 m flattening, ridged erosion-mimic "
                                "mountains")
                      << ")"
                      << std::endl;
            const Transformation mapModel(mapBox.getLength() * 0.5f,
                                          mapBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction mapBoundary(mapModel, kTileSize);
            IntersectedDistanceFunction terrain(*distanceSurface, mapBoundary);

            auto stampTerrain = [&](const BrushPainter& brush) {
                opaqueLayer.apply(AddSignedDistanceOperation(), terrain, brush,
                                  painter, static_cast<float>(kTileSize),
                                  simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
            };
            std::unique_ptr<BrushPainter> terrainBrush;
            if (isValidBrush(terrainBrushIndex_)) {
                const bool procedural = isProceduralBrush(terrainBrushIndex_);
                std::cout << "\tOpenWorld.loadScene: "
                          << (procedural ? "procedural" : "explicit")
                          << " terrain brushIndex " << terrainBrushIndex_
                          << " (base " << brushBaseIndex(terrainBrushIndex_)
                          << ")" << std::endl;
                terrainBrush = std::make_unique<SimpleBrush>(
                    terrainBrushIndex_);
            } else {
                terrainBrush = std::make_unique<LandBrush>();
            }
            stampTerrain(*terrainBrush);

            // Paint road/path surfaces onto the existing opaque terrain octree
            // at a finer paint tile. PaintSignedDistanceOperation keeps every
            // stored SDF value untouched; the brush supplies existing material
            // indices and geological adaptation only.
            if (linearFeatureNetwork_ && linearFeatureNetwork_->valid() &&
                !linearFeatureNetwork_->config().features.empty()) {
                const auto paintStart = std::chrono::steady_clock::now();
                const std::size_t painted = paintLinearFeatures(
                    opaqueLayer, *terrainBrush, painter, simplifier,
                    opaqueUpdateHandler, opaqueDeleteHandler);
                const double paintMs =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - paintStart).count();
                std::cout << "\tOpenWorld.loadScene: "
                          << painted << " linear features painted into opaque "
                          << "terrain in " << paintMs << " ms ("
                          << linearFeatureNetwork_->config().paintTileMeters
                          << " m paint tile)" << std::endl;
            }

            // Paint generated drainage-derived rivers into the existing
            // opaque terrain RiverSurface marker path (SDF unchanged).
            if (hydrologyField_ && hydrologyField_->valid() &&
                hydrologyField_->config().paintRivers &&
                !hydrologyField_->rivers().empty()) {
                const auto riverStart = std::chrono::steady_clock::now();
                const std::size_t painted = paintHydrologyRivers(
                    *hydrologyField_, *terrainBrush, painter, opaqueLayer,
                    opaqueUpdateHandler, opaqueDeleteHandler,
                    static_cast<float>(kTileSize), simplifier);
                const double riverMs =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - riverStart)
                        .count();
                std::cout << "\tOpenWorld.loadScene: " << painted
                          << " hydrology river ribbons painted into opaque "
                             "terrain in "
                          << riverMs << " ms" << std::endl;
            }
        }

        bool stampWaterLayer = true;
        float waterMarginTiles = 2.0f;
        float waterTileMultiplier = 4.0f;
        if (const SceneDocument* document = sceneDocument()) {
            if (const geojson::Value* water = document->configMember("water");
                water && water->isObject()) {
                bool enabled = true;
                if (documentJsonReadBool(*water, "enabled", enabled)) {
                    stampWaterLayer = enabled;
                }
                double number = 0.0;
                if (documentJsonReadNumber(*water, "marginTiles", number) &&
                    number >= 0.0) {
                    waterMarginTiles = static_cast<float>(number);
                }
                if (documentJsonReadNumber(*water, "tileMultiplier", number) &&
                    number > 0.0) {
                    waterTileMultiplier = static_cast<float>(number);
                }
            }
        }
        if (transparentPtr != nullptr && stampWaterLayer) {
            std::cout << "\tOpenWorld.loadScene: water" << std::endl;
            Octree& transparentLayer = *transparentPtr;
            transparentLayer.setMin(rootMin);
            transparentLayer.setLength(kMapRootSize);
            transparentLayer.reset();

            stampWater(transparentLayer, mapBox, selectedWaterLevel,
                       static_cast<float>(kTileSize),
                       transparentUpdateHandler, transparentDeleteHandler,
                       waterMarginTiles, waterTileMultiplier);
            if (hydrologyField_ && hydrologyField_->valid() &&
                hydrologyField_->config().stampLakes &&
                !hydrologyField_->lakes().empty()) {
                const auto lakeStart = std::chrono::steady_clock::now();
                const std::size_t stamped = stampHydrologyLakes(
                    *hydrologyField_, transparentLayer,
                    transparentUpdateHandler, transparentDeleteHandler,
                    static_cast<float>(kTileSize), simplifier);
                const double lakeMs =
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - lakeStart)
                        .count();
                std::cout << "\tOpenWorld.loadScene: " << stamped
                          << " hydrology lakes stamped into transparent water "
                             "layer in "
                          << lakeMs << " ms" << std::endl;
            }
        }

        buildForest(heightSurface, mapBox, octrees);
        terrainHeightSurface_ = heightSurface;
    }

    SceneCameraPose cameraPose() const override {
        // Real-world ocean foreground outside the coast, looking across the
        // 8.192 km island toward the mountain range. The pose follows the
        // terrain relief and half-extent; the 40 km far plane keeps the whole
        // map visible from that distance.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(0.0f, 1.2f * kPeakHeight, 0.93f * kHalfExtent),
            0.0f, -10.0f, 0.0f);
        pose.farPlane = 40960.0f;
        return pose;
    }

private:
    std::size_t paintLinearFeatures(
        Octree& opaqueLayer, const BrushPainter& terrainBrush,
        const TextureCoordPainter& painter, const Simplifier& simplifier,
        Octree::OctreeNodeDataHandler& updateHandler,
        Octree::OctreeNodeDataHandler& deleteHandler) const {
        if (!linearFeatureNetwork_ || !linearFeatureNetwork_->valid())
            return 0;
        const LinearFeatureConfig& config = linearFeatureNetwork_->config();
        const float paintTile = std::max(
            1.0f, std::min(config.paintTileMeters,
                           static_cast<float>(kTileSize)));
        const float bias = std::max(1.0f, paintTile * 0.25f);
        const PaintSignedDistanceOperation paint;
        const RoadPaintBrush roadBrush(
            terrainBrush, *linearFeatureNetwork_, environmentField_.get());
        std::size_t painted = 0;
        for (std::size_t featureIndex = 0;
             featureIndex < linearFeatureNetwork_->featureCount();
             ++featureIndex) {
            const LinearFeature* feature =
                linearFeatureNetwork_->featureAt(featureIndex);
            const LinearFeatureCurve* curve =
                linearFeatureNetwork_->curveAt(featureIndex);
            if (!feature || !curve || !curve->valid()) continue;
            const float length = curve->lengthMeters();
            const float spacing = 8.0f;
            const int count = std::clamp(
                static_cast<int>(std::ceil(length / spacing)) + 1, 2, 1024);
            std::vector<RoadSpline::ControlPoint> controls;
            controls.reserve(static_cast<std::size_t>(count));
            glm::vec3 aabbMin(std::numeric_limits<float>::max());
            glm::vec3 aabbMax(std::numeric_limits<float>::lowest());
            float maxHalfPaint = 0.0f;
            for (int i = 0; i < count; ++i) {
                const float s = length *
                    static_cast<float>(i) /
                    static_cast<float>(count - 1);
                LinearFeatureSample sample;
                if (!linearFeatureNetwork_->sampleFeature(
                        featureIndex, s, sample)) {
                    continue;
                }
                controls.emplace_back(sample.position, sample.up);
                aabbMin = glm::min(aabbMin, sample.position);
                aabbMax = glm::max(aabbMax, sample.position);
                maxHalfPaint = std::max(
                    maxHalfPaint,
                    sample.width * 0.5f + sample.shoulderWidth +
                        feature->style.paintMarginMeters);
            }
            if (controls.size() < 2 || !(maxHalfPaint > 0.0f)) continue;
            RoadSpline spline(controls);
            const float maxCutFill = std::max(
                feature->style.maxCutDepth, feature->style.maxFillHeight);
            const float verticalHalf = std::max(
                2.0f, maxHalfPaint * 1.5f +
                          static_cast<float>(kTileSize) + 2.0f +
                          maxCutFill);
            const float horizontalMargin =
                maxHalfPaint + spacing + bias;
            aabbMin.x -= horizontalMargin;
            aabbMax.x += horizontalMargin;
            aabbMin.z -= horizontalMargin;
            aabbMax.z += horizontalMargin;
            aabbMin.y -= verticalHalf;
            aabbMax.y += verticalHalf;
            const glm::vec3 sphereCenter = 0.5f * (aabbMin + aabbMax);
            const float sphereRadius =
                glm::distance(sphereCenter, aabbMax) + bias;
            RoadDistanceFunction ribbon(
                &spline, 2.0f * maxHalfPaint, 2.0f * verticalHalf,
                0.0f, 1.0f, true, true, sphereCenter, sphereRadius,
                Transformation(), bias);
            opaqueLayer.apply(paint, ribbon, roadBrush, painter, paintTile,
                              simplifier, updateHandler, deleteHandler);
            ++painted;
        }
        return painted;
    }

    void buildForest(const std::shared_ptr<const HeightFunction>& surface,
                     const BoundingBox& mapBox,
                     std::vector<Octree*>& octrees) {
        if (std::getenv("VULKAN_NO_TREES") != nullptr) return;
        if (!surface || !forestTreeCache_) return;
        int authoredTreesPerFamily = 5000;
        bool fullDensityForest = true;
        if (const SceneDocument* document = sceneDocument()) {
            if (const geojson::Value* forest = document->configMember("forest");
                forest && forest->isObject()) {
                bool enabled = true;
                if (documentJsonReadBool(*forest, "enabled", enabled) && !enabled)
                    return;
                bool fullDensity = fullDensityForest;
                if (documentJsonReadBool(*forest, "fullDensity", fullDensity))
                    fullDensityForest = fullDensity;
                double number = 0.0;
                if (documentJsonReadNumber(*forest, "treesPerFamily", number)) {
                    authoredTreesPerFamily = std::max(
                        0, static_cast<int>(std::llround(number)));
                }
            }
        }
        std::array<Octree*, sceneforest::kLayerCount> targets{};
        for (size_t i = 0; i < forestLayerIndices_.size(); ++i) {
            const size_t index = forestLayerIndices_[i];
            if (index == static_cast<size_t>(-1) || index >= octrees.size() ||
                octrees[index] == nullptr) {
                std::cerr << "OpenWorldTerrain: forest layer '"
                          << treebiome::layerName(
                                 static_cast<treebiome::Family>(
                                     i / treebiome::kGenerations),
                                 i % treebiome::kGenerations)
                          << "' missing; skipping the scene forest" << std::endl;
                return;
            }
            targets[i] = octrees[index];
        }

        // One candidate per eligible 32 m cell on the OpenWorldSurface
        // heightmap, spread across the three family passes. The four-layer
        // memory guard bounds the total to the host budget/15,000-tree ceiling.
        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(forestFoliage_);
        settings.fullDensity = fullDensityForest;
        settings.vegetationDensity = vegetationDensityField_;
        settings.linearFeatures = linearFeatureNetwork_;
        settings.ecosystem = ecosystemField_;
        settings.ecologicalSnapshot = ecologicalRenderSnapshot_;
        if (ecosystemField_) {
            settings.useSpeciesProfiles = true;
            for (int family = 0; family < 3; ++family) {
                const int speciesId = ecosystemPresetTreeSpeciesId(
                    ecosystemField_->config().preset, family);
                if (speciesId >= 0) {
                    settings.familySpecies[static_cast<std::size_t>(family)] =
                        static_cast<tree::TreeSpeciesId>(speciesId);
                }
            }
        }
        settings.treeUvScale = glm::vec2(kTextureUvScale);
        if (std::getenv("VULKAN_TREES_PER_FAMILY") == nullptr &&
            std::getenv("VULKAN_NO_TREES") == nullptr) {
            settings.treesPerFamily =
                sceneforest::memorySafeTreesPerFamily(authoredTreesPerFamily);
        }
        if (settings.treesPerFamily == 0) return;

        // Near-first from the loader camera, matching Lisbon/Madeira.
        settings.prioritizeView = true;
        settings.preferredCenter = cameraPose().position;

        const BoundingSphere mapVolume(glm::vec3(0.0f), kHalfExtent);
        sceneforest::SceneForestBuild::Request request;
        request.heightFunction = surface;
        request.heightBounds = mapBox;
        request.heightStep = kTileSize;
        request.mapVolume = mapVolume;
        request.targets = targets;
        request.treeCache = forestTreeCache_;
        request.settings = settings;
        request.logName = "OpenWorldForest";
        request.phaseName = "OpenWorld forest";
        request.rootMin = glm::vec3(-kHalfExtent, kMinY, -kHalfExtent);
        request.rootSize = kMapRootSize;

        forestAssets_ = sceneforest::Assets{};
        forestBuild_ =
            sceneforest::SceneForestBuild::launch(std::move(request));
        if (!forestBuild_) return;
        if (std::getenv("VULKAN_TREE_SYNC_FOREST") != nullptr ||
            forestBuild_->complete()) {
            forestAssets_ = forestBuild_->finish();
            forestBuild_.reset();
            std::cout << "\t[OpenWorldForest] synchronous forest build ("
                      << forestAssets_.instances << " instances)" << std::endl;
        }
    }

    int terrainBrushIndex_ = -1;
    OpenWorldTerrainSettings terrainSettings_;
    std::shared_ptr<const HeightFunction> terrainHeightSurface_;
    std::shared_ptr<const EnvironmentalField> environmentField_;
    std::shared_ptr<const VegetationDensityField> vegetationDensityField_;
    std::shared_ptr<const LinearFeatureNetwork> linearFeatureNetwork_;
    std::shared_ptr<const HydrologyField> hydrologyField_;
    std::shared_ptr<const ClimateField> climateField_;
    std::shared_ptr<const ErosionField> erosionField_;
    std::shared_ptr<const EcosystemField> ecosystemField_;
    std::shared_ptr<EcologicalWorld> ecologicalWorld_;
    std::shared_ptr<const EcologicalRenderSnapshot> ecologicalRenderSnapshot_;
    std::shared_ptr<WildlifeWorld> wildlifeWorld_;
    std::shared_ptr<const WildlifeRenderSnapshot> wildlifeRenderSnapshot_;
    std::shared_ptr<InsectEcologyWorld> insectEcologyWorld_;
    std::shared_ptr<const InsectRenderSnapshot> insectRenderSnapshot_;
    std::shared_ptr<const SurfaceFormationField> surfaceFormationField_;
    std::shared_ptr<const GeologicalEvolutionResult> geologicalEvolution_;
    std::shared_ptr<const GeologicalEvolvedTerrainSurface>
        geologicalEvolvedSurface_;
    std::shared_ptr<const GeologicalHistoryDiagnostics>
        geologicalHistoryDiagnostics_;
    std::shared_ptr<const HydrologyEvolutionResult> hydrologicalEvolution_;
    std::shared_ptr<const HydrologyEvolvedTerrainSurface>
        hydrologicalEvolvedSurface_;
    std::shared_ptr<const WorldGenerationData> worldGenerationData_;
    std::shared_ptr<const WorldGenerationManifest> worldGenerationManifest_;
    std::shared_ptr<const WorldGenerationProgress> worldGenerationProgress_;
    std::shared_ptr<const ErodedTerrainSurface> erodedSurface_;
    std::shared_ptr<const HydrologyField> preErosionHydrology_;
    std::shared_ptr<const RoadModifiedTerrainSurface> roadSurface_;
    std::shared_ptr<const GeologicalTerrainSurface> geologicalSurface_;
    std::array<size_t, sceneforest::kLayerCount> forestLayerIndices_{};
    sceneforest::Assets forestAssets_;
    std::shared_ptr<sceneforest::SceneForestBuild> forestBuild_;
    foliage::FoliageSettings forestFoliage_;
    std::shared_ptr<sceneforest::BiomeTreeCache> forestTreeCache_;
    std::shared_ptr<WorldGenerationCache> worldGenerationCache_;
};
