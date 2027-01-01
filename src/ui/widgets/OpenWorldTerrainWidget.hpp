#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/ui/widgets/Widget.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecology/EcologicalDebugMap.hpp"
#include "src/world/ecology/EcologicalDebugChannel.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"
#include "src/world/wildlife/WildlifeDebugMap.hpp"
#include "src/world/wildlife/WildlifeDebugChannel.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/insects/InsectDebugMap.hpp"
#include "src/world/insects/InsectDebugChannel.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/worldgen/WorldGenerationStage.hpp"
#include "src/world/geotime/GeologicalEvolutionResult.hpp"
#include "src/world/geotime/GeologicalHistoryDiagnostics.hpp"
#include "src/world/geotime/GeologicalCrossSectionSettings.hpp"
#include "src/world/geotime/GeologicalDebugMap.hpp"
#include "src/world/hydrology/HydrologyEvolutionResult.hpp"
#include "src/world/hydrology/HydrologyEvolutionDebugMap.hpp"
#include "src/world/hydrology/HydrologyEvolutionDebugChannel.hpp"
#include "src/world/hydrology/HydrologyLandscapePreset.hpp"
#include "src/world/worldgen/WorldGenerationManifest.hpp"
#include "src/world/worldgen/WorldGenerationProgress.hpp"

struct AtmosphereSettings;
struct CloudSettings;
struct SkySettings;
namespace weather { class WeatherSystem; struct WindSettings; }
namespace lighting { class LightCollection; }

// Open World-only terrain generation panel. Owns a local draft of the active
// tab's OpenWorldTerrainSettings; the algorithm selector is visible to the user
// only when MyApp marks the active scene type as kOpenWorldType. Applying
// snapshots the draft through the callback, which schedules the existing
// deferred SceneManager rebuild (never constructs terrain during rendering).
class OpenWorldTerrainWidget : public Widget {
public:
    using ApplyCallback =
        std::function<bool(const OpenWorldTerrainSettings&)>;

    explicit OpenWorldTerrainWidget(ApplyCallback onApply = {});

    void render() override;

    void setSceneActive(bool active) { sceneActive_ = active; }
    bool sceneActive() const { return sceneActive_; }
    void setBusy(bool busy) { busy_ = busy; }
    void setStatus(const std::string& status) { status_ = status; }

    // Loads the tab's applied settings, resetting the local draft and dirty
    // state (tab switch / reload / initial activation).
    void loadApplied(const OpenWorldTerrainSettings& applied);

    const OpenWorldTerrainSettings& draft() const { return draft_; }
    const OpenWorldTerrainSettings& applied() const { return applied_; }
    bool dirty() const { return dirty_; }

    // Read-only environmental field built by the active Open World scene, if
    // enabled. Used for the compact diagnostic readout; never mutated by UI.
    void setEnvironmentField(
        std::shared_ptr<const EnvironmentalField> field) {
        if (environmentField_.get() != field.get()) {
            environmentField_ = std::move(field);
            geologicalDebugMapDirty_ = true;
            worldGenesisDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const EnvironmentalField>& environmentField() const {
        return environmentField_;
    }

    // Read-only environmental vegetation density field built by the active Open
    // World scene, if enabled. Used for diagnostics/debug-map preview only.
    void setVegetationDensityField(
        std::shared_ptr<const VegetationDensityField> field) {
        if (vegetationDensityField_.get() != field.get()) {
            vegetationDensityField_ = std::move(field);
            vegetationDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const VegetationDensityField>&
    vegetationDensityField() const {
        return vegetationDensityField_;
    }

    // Read-only applied linear-feature network used by the road/path debug
    // preview and profile comparison. Null when disabled.
    void setLinearFeatureNetwork(
        std::shared_ptr<const LinearFeatureNetwork> network) {
        if (linearFeatureNetwork_.get() != network.get()) {
            linearFeatureNetwork_ = std::move(network);
            linearDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const LinearFeatureNetwork>&
    linearFeatureNetwork() const {
        return linearFeatureNetwork_;
    }

    // Read-only applied hydrology field for diagnostics/debug-map preview.
    void setHydrologyField(std::shared_ptr<const HydrologyField> field) {
        if (hydrologyField_.get() != field.get()) {
            hydrologyField_ = std::move(field);
            hydrologyDebugMapDirty_ = true;
            worldGenesisDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const HydrologyField>& hydrologyField() const {
        return hydrologyField_;
    }

    // Read-only applied climate field for diagnostics/debug-map preview.
    void setClimateField(std::shared_ptr<const ClimateField> field) {
        if (climateField_.get() != field.get()) {
            climateField_ = std::move(field);
            climateDebugMapDirty_ = true;
            worldGenesisDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const ClimateField>& climateField() const {
        return climateField_;
    }

    // Read-only applied landscape-evolution field for diagnostics/debug preview.
    void setErosionField(std::shared_ptr<const ErosionField> field) {
        if (erosionField_.get() != field.get()) {
            erosionField_ = std::move(field);
            erosionDebugMapDirty_ = true;
            worldGenesisDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const ErosionField>& erosionField() const {
        return erosionField_;
    }

    // Read-only applied Phase 10 ecosystem field for diagnostics/preview.
    void setEcosystemField(std::shared_ptr<const EcosystemField> field) {
        if (ecosystemField_.get() != field.get()) {
            ecosystemField_ = std::move(field);
            ecosystemDebugMapDirty_ = true;
            worldGenesisDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const EcosystemField>& ecosystemField() const {
        return ecosystemField_;
    }

    // Phase 14 persistent ecological simulation owner for inspection and
    // runtime pause/resume/step diagnostics. The renderer consumes the
    // immutable render snapshot published by the active scene.
    void setEcologicalWorld(std::shared_ptr<EcologicalWorld> world) {
        if (ecologicalWorld_.get() != world.get()) {
            ecologicalWorld_ = std::move(world);
            ecologicalDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<EcologicalWorld>& ecologicalWorld() const {
        return ecologicalWorld_;
    }

    // Phase 15 persistent wildlife simulation owner for controls, inspection,
    // accelerated observation and CPU debug maps. Renderers consume only the
    // immutable snapshot published by the active scene.
    void setWildlifeWorld(std::shared_ptr<WildlifeWorld> world) {
        if (wildlifeWorld_.get() != world.get()) {
            wildlifeWorld_ = std::move(world);
            wildlifeDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<WildlifeWorld>& wildlifeWorld() const {
        return wildlifeWorld_;
    }

    // Phase 16 persistent insect/pollinator/soil/fungal ecology simulation
    // owner for controls, inspection, accelerated observation and CPU debug
    // maps. Renderers consume only the immutable snapshot published by the
    // active scene.
    void setInsectEcologyWorld(std::shared_ptr<InsectEcologyWorld> world) {
        if (insectEcologyWorld_.get() != world.get()) {
            insectEcologyWorld_ = std::move(world);
            insectDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<InsectEcologyWorld>& insectEcologyWorld() const {
        return insectEcologyWorld_;
    }

    // Read-only Phase 11 surface formation field/debug and manifest/progress.
    void setSurfaceFormationField(
        std::shared_ptr<const SurfaceFormationField> field) {
        if (surfaceFormationField_.get() != field.get()) {
            surfaceFormationField_ = std::move(field);
            worldGenesisDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const SurfaceFormationField>&
    surfaceFormationField() const {
        return surfaceFormationField_;
    }
    void setWorldGenerationState(
        std::shared_ptr<const WorldGenerationManifest> manifest,
        std::shared_ptr<const WorldGenerationProgress> progress) {
        worldGenerationManifest_ = std::move(manifest);
        worldGenerationProgress_ = std::move(progress);
    }
    void setWorldGenerationCancelCallback(std::function<void()> callback) {
        onCancelGeneration_ = std::move(callback);
    }

    // Read-only Phase 12 geological time machine result for timeline/history
    // inspection, cross-sections and debug previews.
    void setGeologicalEvolution(
        std::shared_ptr<const GeologicalEvolutionResult> evolution) {
        if (geologicalEvolution_.get() != evolution.get()) {
            geologicalEvolution_ = std::move(evolution);
            geologicalPreviewIndex_ = 0;
            geologicalTimelinePlaying_ = false;
            geologicalValidationApplied_ = false;
            geotimeDebugMapDirty_ = true;
            geologicalCrossSectionDirty_ = true;
        }
    }
    const std::shared_ptr<const GeologicalEvolutionResult>&
    geologicalEvolution() const {
        return geologicalEvolution_;
    }
    void setGeologicalHistoryDiagnostics(
        std::shared_ptr<const GeologicalHistoryDiagnostics> diagnostics) {
        if (geologicalHistoryDiagnostics_.get() != diagnostics.get()) {
            geologicalHistoryDiagnostics_ = std::move(diagnostics);
            geologicalValidationApplied_ = false;
        }
    }
    const std::shared_ptr<const GeologicalHistoryDiagnostics>&
    geologicalHistoryDiagnostics() const {
        return geologicalHistoryDiagnostics_;
    }

    // Read-only Phase 13 dynamic hydrological landscape result.
    void setHydrologicalEvolution(
        std::shared_ptr<const HydrologyEvolutionResult> evolution) {
        if (hydroEvolution_.get() != evolution.get()) {
            hydroEvolution_ = std::move(evolution);
            hydroEvoDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const HydrologyEvolutionResult>&
    hydrologicalEvolution() const {
        return hydroEvolution_;
    }

    // Phase 9 live Open World atmosphere/sky/weather controls. These pointers
    // borrow the active scene's live renderer/weather blocks; null disables
    // the corresponding section gracefully.
    void setAtmosphereWeatherLive(
        AtmosphereSettings* atmosphere, CloudSettings* clouds,
        SkySettings* sky, weather::WeatherSystem* weather,
        weather::WindSettings* wind, lighting::LightCollection* lights,
        int* debugMode, std::function<float()> getObserverAltitude = {},
        std::function<void(float)> setObserverAltitude = {}) {
        liveAtmosphere_ = atmosphere;
        liveClouds_ = clouds;
        liveSky_ = sky;
        liveWeather_ = weather;
        liveWind_ = wind;
        liveLights_ = lights;
        liveDebugMode_ = debugMode;
        getObserverAltitude_ = std::move(getObserverAltitude);
        setObserverAltitude_ = std::move(setObserverAltitude);
    }

private:
    void drawClassicFbmControls(bool& changed);
    void drawFibonacciControls(bool& changed);
    void drawGeologicalFormationControls(bool& changed);
    void drawEnvironmentFieldControls(bool& changed);
    void drawVegetationDensityControls(bool& changed);
    void drawLinearFeatureControls(bool& changed);
    void drawHydrologyControls(bool& changed);
    void drawHydrologicalEvolutionControls(bool& changed);
    void drawClimateControls(bool& changed);
    void drawErosionControls(bool& changed);
    void drawGeologicalTimeControls(bool& changed);
    void drawEcosystemControls(bool& changed);
    void drawEcologicalControls(bool& changed);
    void drawWildlifeControls(bool& changed);
    void drawInsectEcologyControls(bool& changed);
    void drawWorldGenesisControls(bool& changed);
    void drawPhase9AtmosphereControls();
    void refreshGeologicalDebugMap();
    void refreshVegetationDebugMap();
    void refreshLinearDebugMap();
    void refreshHydrologyDebugMap();
    void refreshClimateDebugMap();
    void refreshErosionDebugMap();
    void refreshEcosystemDebugMap();
    void refreshEcologicalDebugMap();
    void refreshWildlifeDebugMap();
    void refreshInsectDebugMap();
    void refreshWorldGenesisDebugMap();
    void refreshGeotimeDebugMap();
    void refreshHydroEvoDebugMap();
    void refreshGeologicalCrossSection();
    const GeologicalState* geologicalInspectionState() const;
    int geologicalSnapshotIndexForAge(double ageMa) const;

    ApplyCallback onApply_;
    OpenWorldTerrainSettings draft_;
    OpenWorldTerrainSettings applied_;
    std::shared_ptr<const EnvironmentalField> environmentField_;
    float debugSampleXZ_[2] = {0.0f, 0.0f};
    int geologicalDebugChannel_ = 0;
    int geologicalDebugResolution_ = 48;
    std::vector<std::uint32_t> geologicalDebugMap_;
    const EnvironmentalField* geologicalDebugField_ = nullptr;
    int geologicalDebugChannelLast_ = -1;
    bool geologicalDebugMapDirty_ = true;

    std::shared_ptr<const VegetationDensityField> vegetationDensityField_;

    std::shared_ptr<const LinearFeatureNetwork> linearFeatureNetwork_;
    int linearSelectedFeature_ = 0;
    int linearSelectedPoint_ = 0;
    int linearDebugChannel_ = 0;
    int linearDebugResolution_ = 48;
    std::vector<std::uint32_t> linearDebugMap_;
    const LinearFeatureNetwork* linearDebugNetwork_ = nullptr;
    const EnvironmentalField* linearDebugField_ = nullptr;
    int linearDebugChannelLast_ = -1;
    bool linearDebugMapDirty_ = true;
    float routeStartXZ_[2] = {-512.0f, -512.0f};
    float routeEndXZ_[2] = {512.0f, 512.0f};
    float routeGridStep_ = 64.0f;
    float routeHardMaxSlope_ = 0.45f;
    std::string routeStatus_;

    std::shared_ptr<const HydrologyField> hydrologyField_;
    int hydrologyDebugChannel_ = 0;
    int hydrologyDebugResolution_ = 48;
    std::vector<std::uint32_t> hydrologyDebugMap_;
    const HydrologyField* hydrologyDebugField_ = nullptr;
    int hydrologyDebugChannelLast_ = -1;
    bool hydrologyDebugMapDirty_ = true;
    std::string hydrologyTraceStatus_;

    std::shared_ptr<const ClimateField> climateField_;
    int climateDebugChannel_ = 0;
    int climateDebugResolution_ = 48;
    std::vector<std::uint32_t> climateDebugMap_;
    const ClimateField* climateDebugField_ = nullptr;
    int climateDebugChannelLast_ = -1;
    bool climateDebugMapDirty_ = true;

    std::shared_ptr<const ErosionField> erosionField_;
    int erosionDebugChannel_ = 0;
    int erosionDebugResolution_ = 48;
    std::vector<std::uint32_t> erosionDebugMap_;
    const ErosionField* erosionDebugField_ = nullptr;
    int erosionDebugChannelLast_ = -1;
    bool erosionDebugMapDirty_ = true;

    std::shared_ptr<const EcosystemField> ecosystemField_;
    std::shared_ptr<EcologicalWorld> ecologicalWorld_;
    int ecologicalDebugChannel_ = 0;
    int ecologicalDebugResolution_ = 48;
    std::vector<std::uint32_t> ecologicalDebugMap_;
    const EcologicalWorld* ecologicalDebugWorld_ = nullptr;
    int ecologicalDebugChannelLast_ = -1;
    int ecologicalDebugResolutionLast_ = -1;
    bool ecologicalDebugMapDirty_ = true;
    float ecologicalSampleXZ_[2] = {0.0f, 0.0f};
    std::shared_ptr<WildlifeWorld> wildlifeWorld_;
    int wildlifeDebugChannel_ = 0;
    int wildlifeDebugResolution_ = 48;
    std::vector<std::uint32_t> wildlifeDebugMap_;
    const WildlifeWorld* wildlifeDebugWorld_ = nullptr;
    int wildlifeDebugChannelLast_ = -1;
    int wildlifeDebugResolutionLast_ = -1;
    bool wildlifeDebugMapDirty_ = true;
    float wildlifeSampleXZ_[2] = {0.0f, 0.0f};
    std::shared_ptr<InsectEcologyWorld> insectEcologyWorld_;
    int insectDebugChannel_ = 0;
    int insectDebugResolution_ = 48;
    std::vector<std::uint32_t> insectDebugMap_;
    const InsectEcologyWorld* insectDebugWorld_ = nullptr;
    int insectDebugChannelLast_ = -1;
    int insectDebugResolutionLast_ = -1;
    bool insectDebugMapDirty_ = true;
    float insectSampleXZ_[2] = {0.0f, 0.0f};
    std::shared_ptr<const SurfaceFormationField> surfaceFormationField_;
    std::shared_ptr<const WorldGenerationManifest> worldGenerationManifest_;
    std::shared_ptr<const WorldGenerationProgress> worldGenerationProgress_;
    std::function<void()> onCancelGeneration_;
    WorldGenerationStageMask worldGenesisRegenSelection_ =
        kAllWorldGenerationStagesMask;
    int worldGenesisDebugChannel_ = 0;
    int worldGenesisDebugResolution_ = 48;
    std::vector<std::uint32_t> worldGenesisDebugMap_;
    const EnvironmentalField* worldGenesisDebugField_ = nullptr;
    int worldGenesisDebugChannelLast_ = -1;
    bool worldGenesisDebugMapDirty_ = true;

    std::shared_ptr<const GeologicalEvolutionResult> geologicalEvolution_;
    std::shared_ptr<const GeologicalHistoryDiagnostics>
        geologicalHistoryDiagnostics_;
    bool geologicalValidationApplied_ = false;
    void drawGeologicalValidationOverlay();
    int geologicalSelectedEvent_ = 0;
    int geologicalPreviewIndex_ = 0;
    bool geologicalTimelinePlaying_ = false;
    double geologicalPreviewAgeMa_ = 0.0;
    std::vector<std::string> geologicalManualCheckpointNames_;
    std::vector<double> geologicalManualCheckpointAges_;
    int geologicalManualCheckpointSelection_ = 0;
    int geotimeDebugChannel_ = 0;
    int geotimeDebugResolution_ = 48;
    std::vector<std::uint32_t> geotimeDebugMap_;
    const GeologicalState* geotimeDebugState_ = nullptr;
    int geotimeDebugChannelLast_ = -1;
    int geotimeDebugResolutionLast_ = -1;
    bool geotimeDebugMapDirty_ = true;
    GeologicalCrossSectionSettings geologicalCrossSectionSettings_;
    std::vector<std::uint32_t> geologicalCrossSectionPixels_;
    const GeologicalState* geologicalCrossSectionState_ = nullptr;
    bool geologicalCrossSectionDirty_ = true;
    float geologicalSampleXZ_[2] = {0.0f, 0.0f};
    std::shared_ptr<const HydrologyEvolutionResult> hydroEvolution_;
    int hydroEvoDebugChannel_ = 0;
    int hydroEvoDebugResolution_ = 48;
    std::vector<std::uint32_t> hydroEvoDebugMap_;
    const HydrologyEvolutionField* hydroEvoDebugField_ = nullptr;
    int hydroEvoDebugChannelLast_ = -1;
    int hydroEvoDebugResolutionLast_ = -1;
    bool hydroEvoDebugMapDirty_ = true;
    float hydroEvoSampleXZ_[2] = {0.0f, 0.0f};

    int ecosystemDebugChannel_ = 0;
    int ecosystemDebugResolution_ = 48;
    int ecosystemDebugProfile_ = 0;
    std::vector<std::uint32_t> ecosystemDebugMap_;
    const EcosystemField* ecosystemDebugField_ = nullptr;
    int ecosystemDebugChannelLast_ = -1;
    int ecosystemDebugProfileLast_ = -1;
    bool ecosystemDebugMapDirty_ = true;

    int vegetationDebugChannel_ = 0;
    int vegetationDebugProfile_ = 0;
    int vegetationDebugResolution_ = 48;
    std::vector<std::uint32_t> vegetationDebugMap_;
    const VegetationDensityField* vegetationDebugField_ = nullptr;
    int vegetationDebugChannelLast_ = -1;
    int vegetationDebugProfileLast_ = -1;
    bool vegetationDebugMapDirty_ = true;

    // Phase 9 live Open World atmosphere/sky/weather controls (borrowed).
    AtmosphereSettings* liveAtmosphere_ = nullptr;
    CloudSettings* liveClouds_ = nullptr;
    SkySettings* liveSky_ = nullptr;
    weather::WeatherSystem* liveWeather_ = nullptr;
    weather::WindSettings* liveWind_ = nullptr;
    lighting::LightCollection* liveLights_ = nullptr;
    int* liveDebugMode_ = nullptr;
    std::function<float()> getObserverAltitude_;
    std::function<void(float)> setObserverAltitude_;
    int phase9DebugChoice_ = 0;

    bool sceneActive_ = false;
    bool busy_ = false;
    bool dirty_ = false;
    std::string status_ =
        "Classic fBM is the default Open World terrain. Press Apply / Regenerate "
        "Terrain after changing the algorithm or parameters.";
};
