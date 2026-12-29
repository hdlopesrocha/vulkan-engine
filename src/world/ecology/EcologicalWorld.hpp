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
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/ecosystem/EcosystemSpeciesProfile.hpp"
#include "src/world/ecology/EcologicalAnimalImpact.hpp"
#include "src/world/ecology/EcologicalInvertebrateImpact.hpp"
#include "src/world/ecology/EcologicalCheckpoint.hpp"
#include "src/world/ecology/EcologicalCohort.hpp"
#include "src/world/ecology/EcologicalDisturbanceEvent.hpp"
#include "src/world/ecology/EcologicalDisturbanceRecord.hpp"
#include "src/world/ecology/EcologicalEnvironmentSample.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalMetrics.hpp"
#include "src/world/ecology/EcologicalOrganism.hpp"
#include "src/world/ecology/EcologicalProgress.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/ecology/EcologicalRepresentation.hpp"
#include "src/world/ecology/EcologicalSample.hpp"

class EnvironmentalField;
class SurfaceFormationField;
class EcosystemField;

// Deterministic persistent ecological simulation independent of rendering.
// Tracks individual organisms (trees/shrubs) and aggregate cohorts (ground
// cover and distant cells), environmental growth/competition/reproduction/
// mortality/decomposition pools, disturbances, metrics, hierarchical
// representation transitions, versioned serialization/checkpoints and immutable
// renderer snapshots. CPU-only preprocessing; no GPU handles or renderer state.
class EcologicalWorld {
public:
    EcologicalWorld();
    ~EcologicalWorld();
    EcologicalWorld(EcologicalWorld&&) noexcept;
    EcologicalWorld& operator=(EcologicalWorld&&) noexcept;
    EcologicalWorld(const EcologicalWorld&) = delete;
    EcologicalWorld& operator=(const EcologicalWorld&) = delete;

    bool initialize(
        const EcologicalEvolutionConfig& config,
        std::shared_ptr<const EnvironmentalField> environment,
        const SurfaceFormationField* surfaceFormation = nullptr,
        const EcosystemField* ecosystem = nullptr,
        std::vector<EcosystemSpeciesProfile> profiles =
            defaultEcosystemSpeciesProfiles());

    bool valid() const;
    const EcologicalEvolutionConfig& config() const;
    const BoundingBox& bounds() const;
    // Stable deterministic identity derived from seed, bounds and resolution;
    // region IDs identify the whole grid or a single world-space grid cell and
    // are persisted/validated with versioned serialization.
    const std::string& worldId() const;
    std::string regionId() const;
    std::string regionId(int col, int row) const;
    std::string regionIdAt(float x, float z) const;
    float waterLevelMeters() const;
    float cellStepMeters() const;
    int gridWidth() const;
    int gridHeight() const;
    std::size_t cellCount() const;
    const std::vector<EcosystemSpeciesProfile>& profiles() const;
    const EcosystemSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;

    double currentTimeYears() const;
    int currentStep() const;
    int totalSteps() const;
    double effectiveTimeStepYears() const;
    std::uint64_t stateRevision() const;

    bool simulate(
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const EcologicalProgress&)>& progress = {});
    bool step();
    bool simulateToStep(
        int stepIndex, const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const EcologicalProgress&)>& progress = {});
    void pause();
    void resume();
    bool paused() const;
    bool complete() const;
    bool cancelled() const;
    const std::string& lastError() const;

    bool reset();
    bool replay(
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const EcologicalProgress&)>& progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;
    const std::vector<EcologicalCheckpoint>& checkpoints() const;

    const std::vector<EcologicalOrganism>& organisms() const;
    const std::vector<EcologicalCohort>& cohorts() const;
    std::size_t organismCount() const;
    std::size_t cohortCount() const;
    std::size_t totalPopulation() const;

    bool sample(float x, float z, EcologicalSample& out) const;
    bool nearestOrganism(float x, float z, float maxDistanceMeters,
                         EcologicalOrganism& out) const;

    bool applyDisturbance(const EcologicalDisturbanceEvent& event);
    // Phase 15 bounded animal interaction at one world position: removes up
    // to the requested graze/browse biomass from living local organisms/
    // cohorts, deposits seeds/litter/nutrients, applies bounded soil
    // disturbance/pollination and returns the biomass actually consumed (kg).
    float applyAnimalImpact(float x, float z,
                            const EcologicalAnimalImpact& impact);
    // Phase 16 bounded invertebrate/soil-biota impact: leaf/flower/fruit/root
    // herbivory, litter/deadwood decomposition, nutrient mineralization,
    // organic carbon accumulation, soil disturbance and mycorrhizal host
    // benefit in one ecological cell; returns consumed/decomposed kg.
    float applyInvertebrateImpact(
        float x, float z, const EcologicalInvertebrateImpact& impact);
    // Phase 16 flowering/pollination queries and services. pollinationRequired
    // gates seed production by species strategy (self/wind/insect/mixed).
    bool pollinationRequired() const;
    void setPollinationRequired(bool required);
    float speciesBiomassAt(float x, float z, std::size_t speciesIndex) const;
    float pollinationServiceAt(float x, float z,
                               std::size_t speciesIndex) const;
    float applyPollinationService(float x, float z, std::size_t speciesIndex,
                                  float amount);
    float soilOrganicCarbonAt(float x, float z) const;
    const std::vector<EcologicalDisturbanceRecord>& disturbanceHistory() const;
    const EcologicalEnvironmentSample* environmentAt(float x, float z) const;

    void setClimateForcing(float temperatureOffsetC,
                           float precipitationScale, float moistureScale,
                           float extraDroughtStress = 0.0f);
    float climateTemperatureOffsetC() const;
    float climatePrecipitationScale() const;
    float climateMoistureScale() const;
    float climateDroughtStress() const;

    void setDetailFocus(glm::vec2 center, float detailedRadiusMeters,
                        float cohortRadiusMeters);
    EcologicalRepresentation representationAt(float x, float z) const;
    bool convertCellRepresentation(int col, int row,
                                   EcologicalRepresentation representation);
    // Deterministic incremental regional refresh: resamples the immutable
    // environmental cache and derived aggregate arrays for a bounded world XZ
    // region while preserving persistent organism/cohort/pool state and chunk
    // seams; results are identical to a full rebuild in that region.
    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);

    EcologicalMetrics computeMetrics(float regionSizeMeters = 0.0f) const;
    EcologicalMetrics computeMetricsInRegion(float minX, float minZ,
                                             float maxX, float maxZ) const;
    void clearMetricsCache() const;
    std::size_t metricsCacheHits() const;

    std::shared_ptr<const EcologicalRenderSnapshot> createRenderSnapshot() const;
    std::string serialize() const;
    bool deserialize(
        const std::string& json,
        std::shared_ptr<const EnvironmentalField> environment,
        const SurfaceFormationField* surfaceFormation = nullptr,
        const EcosystemField* ecosystem = nullptr,
        std::vector<EcosystemSpeciesProfile> profiles = {});

    float peakBiomassKgPerCell() const;
    float peakDeadwoodKgPerCell() const;
    float peakSeedBankPerCell() const;
    float totalBiomassKg() const;
    float totalCarbonKg() const;
    float meanCanopyCoverage() const;
    float meanHealth() const;
    float meanStress() const;
    std::size_t memoryBytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
