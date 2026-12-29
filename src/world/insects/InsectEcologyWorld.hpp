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
#include "src/world/insects/InsectCheckpoint.hpp"
#include "src/world/insects/InsectColony.hpp"
#include "src/world/insects/InsectDisturbanceRecord.hpp"
#include "src/world/insects/InsectEcologyConfig.hpp"
#include "src/world/insects/InsectIndividual.hpp"
#include "src/world/insects/InsectInspection.hpp"
#include "src/world/insects/InsectMetrics.hpp"
#include "src/world/insects/InsectPopulation.hpp"
#include "src/world/insects/InsectProgress.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/insects/InsectSample.hpp"
#include "src/world/insects/InvertebrateRepresentation.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"
#include "src/world/insects/MycorrhizalNetworkEdge.hpp"
#include "src/world/insects/MycorrhizalNetworkNode.hpp"
#include "src/world/insects/SoilBiotaCell.hpp"
#include "src/world/wildlife/WildlifeInsectFoodProvider.hpp"

class EnvironmentalField;
class SurfaceFormationField;
class EcologicalWorld;

// Persistent, deterministic CPU insect/pollinator/decomposer/soil-organism/
// fungal-network ecological simulation. Independent of rendering and GPU
// lifetime; exposes immutable snapshots, samples/inspection, metrics, debug
// maps, versioned serialization/checkpoints and the wildlife food-web
// provider interface. CPU-only; no GPU resources are owned here.
class InsectEcologyWorld : public WildlifeInsectFoodProvider {
public:
    InsectEcologyWorld();
    ~InsectEcologyWorld() override;
    InsectEcologyWorld(InsectEcologyWorld&&) noexcept;
    InsectEcologyWorld& operator=(InsectEcologyWorld&&) noexcept;
    InsectEcologyWorld(const InsectEcologyWorld&) = delete;
    InsectEcologyWorld& operator=(const InsectEcologyWorld&) = delete;

    bool initialize(
        const InsectEcologyConfig& config,
        std::shared_ptr<const EnvironmentalField> environment,
        const SurfaceFormationField* surfaceFormation = nullptr,
        EcologicalWorld* ecology = nullptr,
        std::vector<InvertebrateSpeciesProfile> profiles =
            defaultInvertebrateSpeciesProfiles());

    bool valid() const;
    const InsectEcologyConfig& config() const;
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
    const std::vector<InvertebrateSpeciesProfile>& profiles() const;
    const InvertebrateSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;

    double currentTimeYears() const;
    int currentStep() const;
    double effectiveTimeStepYears() const;
    std::uint64_t stateRevision() const;
    bool step();
    bool simulateYears(float years, const std::atomic<bool>* cancel = nullptr,
                       const std::function<void(const InsectProgress&)>&
                           progress = {});
    void pause();
    void resume();
    bool paused() const;
    bool cancelled() const;
    const std::string& lastError() const;
    bool reset();
    bool replay(const std::atomic<bool>* cancel = nullptr,
                const std::function<void(const InsectProgress&)>& progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;
    const std::vector<InsectCheckpoint>& checkpoints() const;

    const std::vector<InsectIndividual>& individuals() const;
    const std::vector<InsectColony>& colonies() const;
    const std::vector<InsectPopulation>& populations() const;
    const std::vector<SoilBiotaCell>& soilCells() const;
    const std::vector<MycorrhizalNetworkNode>& networkNodes() const;
    const std::vector<MycorrhizalNetworkEdge>& networkEdges() const;
    const std::vector<InsectDisturbanceRecord>& disturbanceHistory() const;
    std::size_t individualCount() const;
    std::size_t colonyCount() const;
    std::size_t populationCount() const;
    std::size_t totalInsectPopulation() const;
    float totalBiomassKg() const;
    float pollinatorActivity() const;
    float pollinationSuccess() const;
    float soilOrganismActivity() const;
    float mycorrhizalConnectivity() const;

    bool sample(float x, float z, InsectSample& out) const;
    bool inspectNearest(float x, float z, float maxDistanceMeters,
                        InsectInspection& out) const;
    bool inspectIndividual(std::uint64_t id, InsectInspection& out) const;
    bool inspectColony(std::uint64_t id, InsectInspection& out) const;
    float flowerAvailabilityAt(float x, float z) const;
    float pollinationServiceAt(float x, float z) const;
    float soilOrganicCarbonAt(float x, float z) const;

    bool applyDisturbance(const EcologicalDisturbanceEvent& event);
    void setClimateForcing(float temperatureOffsetC, float precipitationScale,
                           float moistureScale, float extraDroughtStress = 0.0f);
    float climateTemperatureOffsetC() const;
    float climatePrecipitationScale() const;
    float climateMoistureScale() const;
    float climateDroughtStress() const;

    InvertebrateRepresentation representationAt(float x, float z) const;
    InvertebrateRepresentation representationAtRegion(int regionIndex) const;
    bool setRegionRepresentation(int regionIndex,
                                 InvertebrateRepresentation representation);
    void setDetailFocus(glm::vec2 center, float detailedRadiusMeters,
                        float cohortRadiusMeters);
    bool setRegionLoaded(int regionIndex, bool loaded);

    InsectMetrics computeMetrics() const;
    void clearMetricsCache() const;
    std::size_t metricsCacheHits() const;

    std::shared_ptr<const InsectRenderSnapshot> createRenderSnapshot() const;
    std::string serialize() const;
    bool deserialize(const std::string& json,
                     std::shared_ptr<const EnvironmentalField> environment,
                     const SurfaceFormationField* surfaceFormation = nullptr,
                     EcologicalWorld* ecology = nullptr,
                     std::vector<InvertebrateSpeciesProfile> profiles = {});
    std::size_t memoryBytes() const;

    // WildlifeInsectFoodProvider: explicit food-web resource transfer to
    // wildlife (birds/amphibians/small mammals/scavengers consume bounded
    // actual insect/soil-organism biomass).
    float availableInsectBiomassKg(
        float x, float z,
        const std::string& wildlifeSpeciesId) const override;
    float consumeInsectBiomassKg(
        float x, float z, const std::string& wildlifeSpeciesId,
        float demandKg) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
