#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/ecology/EcologicalDisturbanceEvent.hpp"
#include "src/world/wildlife/WildlifeAnimal.hpp"
#include "src/world/wildlife/WildlifeCarcass.hpp"
#include "src/world/wildlife/WildlifeCheckpoint.hpp"
#include "src/world/wildlife/WildlifeCohort.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/wildlife/WildlifeDisturbanceRecord.hpp"
#include "src/world/wildlife/WildlifeGroup.hpp"
#include "src/world/wildlife/WildlifeInspection.hpp"
#include "src/world/wildlife/WildlifeMetrics.hpp"
#include "src/world/wildlife/WildlifeMigrationRoute.hpp"
#include "src/world/wildlife/WildlifeProgress.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeRepresentation.hpp"
#include "src/world/wildlife/WildlifeSample.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"

class EnvironmentalField;
class SurfaceFormationField;
class EcologicalWorld;
class WildlifeInsectFoodProvider;

// Persistent, deterministic CPU wildlife simulation independent of rendering.
// Owns individual animal state (detailed regions), aggregate cohorts
// (unloaded/distant regions), persistent groups, carcasses, migration routes,
// needs/behavior/perception/predator-prey/reproduction/migration state and
// bounded ecological interactions. Exposes immutable render snapshots, metrics,
// samples, debug maps, versioned serialization and checkpoints. CPU-only; no
// GPU resources or per-frame mandatory rendering work.
class WildlifeWorld {
public:
    WildlifeWorld();
    ~WildlifeWorld();
    WildlifeWorld(WildlifeWorld&&) noexcept;
    WildlifeWorld& operator=(WildlifeWorld&&) noexcept;
    WildlifeWorld(const WildlifeWorld&) = delete;
    WildlifeWorld& operator=(const WildlifeWorld&) = delete;

    bool initialize(
        const WildlifeConfig& config,
        std::shared_ptr<const EnvironmentalField> environment,
        const SurfaceFormationField* surfaceFormation = nullptr,
        EcologicalWorld* ecology = nullptr,
        std::vector<WildlifeSpeciesProfile> profiles =
            defaultWildlifeSpeciesProfiles());

    // Optional Phase 16 food-web provider: when set, wildlife species with an
    // insect/scavenge diet consume bounded actual insect/soil-organism biomass
    // from the provider (null preserves exact Phase 15 behaviour).
    void setInsectFoodProvider(WildlifeInsectFoodProvider* provider);

    // Renderer scale derived from an animal's simulated mass relative to its
    // species adult reference mass (cube-root volume scaling). Simulation mass
    // and renderer scale stay conceptually separate: the 0.02 kg universal
    // floor and biological minimum clamps of earlier snapshots are removed;
    // kMinRenderScale/kMaxRenderScale are numerical safety bounds only. A
    // valid mass equal to the adult reference maps exactly to scale 1.0.
    static constexpr float kMinRenderScale = 1.0e-3f;
    static constexpr float kMaxRenderScale = 16.0f;
    static float renderScaleForMass(float bodyMassKg,
                                    float adultReferenceMassKg);

    bool valid() const;
    const WildlifeConfig& config() const;
    const BoundingBox& bounds() const;
    const std::string& worldId() const;
    std::string regionId() const;
    std::string regionId(int col, int row) const;
    std::string regionIdAt(float x, float z) const;
    int regionCols() const;
    int regionRows() const;
    int regionIndexAt(float x, float z) const;
    float regionSizeMeters() const;
    float waterLevelMeters() const;
    const std::vector<WildlifeSpeciesProfile>& profiles() const;
    const WildlifeSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;

    double currentTimeYears() const;
    int currentStep() const;
    double effectiveTimeStepYears() const;
    std::uint64_t stateRevision() const;
    bool step();
    bool simulateYears(float years, const std::atomic<bool>* cancel = nullptr,
                       const std::function<void(const WildlifeProgress&)>&
                           progress = {});
    void pause();
    void resume();
    bool paused() const;
    bool cancelled() const;
    const std::string& lastError() const;
    bool reset();
    bool replay(const std::atomic<bool>* cancel = nullptr,
                const std::function<void(const WildlifeProgress&)>& progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;
    const std::vector<WildlifeCheckpoint>& checkpoints() const;

    const std::vector<WildlifeAnimal>& animals() const;
    const std::vector<WildlifeCohort>& cohorts() const;
    const std::vector<WildlifeGroup>& groups() const;
    const std::vector<WildlifeCarcass>& carcasses() const;
    const std::vector<WildlifeMigrationRoute>& migrationRoutes() const;
    const std::vector<WildlifeDisturbanceRecord>& disturbanceHistory() const;
    std::size_t individualCount() const;
    std::size_t cohortCount() const;
    std::size_t groupCount() const;
    std::size_t carcassCount() const;
    std::size_t totalPopulation() const;
    float totalBiomassKg() const;
    float meanHealth() const;
    float meanEnergy() const;

    bool sample(float x, float z, WildlifeSample& out) const;
    bool nearestAnimal(float x, float z, float maxDistanceMeters,
                       WildlifeAnimal& out) const;
    bool inspectAnimal(std::uint64_t animalId, WildlifeInspection& out) const;
    bool inspectNearestAnimal(float x, float z, float maxDistanceMeters,
                              WildlifeInspection& out) const;

    bool applyDisturbance(const EcologicalDisturbanceEvent& event);
    void setClimateForcing(float temperatureOffsetC,
                           float precipitationScale, float moistureScale,
                           float extraDroughtStress = 0.0f);
    float climateTemperatureOffsetC() const;
    float climatePrecipitationScale() const;
    float climateMoistureScale() const;
    float climateDroughtStress() const;

    WildlifeRepresentation representationAt(float x, float z) const;
    WildlifeRepresentation representationAtRegion(int regionIndex) const;
    bool setRegionRepresentation(int regionIndex,
                                 WildlifeRepresentation representation);
    void setDetailFocus(glm::vec2 center, float detailedRadiusMeters,
                        float cohortRadiusMeters);
    bool setRegionLoaded(int regionIndex, bool loaded);

    WildlifeMetrics computeMetrics() const;
    WildlifeMetrics computeMetricsInRegion(float minX, float minZ, float maxX,
                                           float maxZ) const;
    void clearMetricsCache() const;
    std::size_t metricsCacheHits() const;

    std::shared_ptr<const WildlifeRenderSnapshot> createRenderSnapshot() const;
    std::string serialize() const;
    bool deserialize(const std::string& json,
                     std::shared_ptr<const EnvironmentalField> environment,
                     const SurfaceFormationField* surfaceFormation = nullptr,
                     EcologicalWorld* ecology = nullptr,
                     std::vector<WildlifeSpeciesProfile> profiles = {});
    std::size_t memoryBytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
