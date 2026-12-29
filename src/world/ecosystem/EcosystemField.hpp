#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemSample.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/ecosystem/EcosystemSpeciesProfile.hpp"
#include "src/world/ecosystem/EcosystemSpeciesSample.hpp"

class EnvironmentalField;
class ClimateField;
class SurfaceFormationField;

// Deterministic, scene-local CPU ecosystem field. It samples the existing
// EnvironmentalField (with attached climate/hydrology when present) once over
// a world-space hierarchical grid, evaluates continuous ecological niches,
// deterministic succession/competition/disturbance steps, forest structure,
// forest-floor cover, root/soil effects and continuous biome composition.
// It owns no GPU resources and never mutates the terrain, climate, hydrology or
// erosion fields. Runtime seasonal queries are analytic and require no rebake.
class EcosystemField {
public:
    EcosystemField();
    EcosystemField(std::shared_ptr<const EnvironmentalField> field,
                   const EcosystemConfig& config,
                   std::vector<EcosystemSpeciesProfile> profiles =
                       defaultEcosystemSpeciesProfiles(),
                   const SurfaceFormationField* surfaceFormation = nullptr);

    bool valid() const { return valid_; }
    const EcosystemConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const {
        return static_cast<std::size_t>(cols_) *
               static_cast<std::size_t>(rows_);
    }
    std::size_t simulationSteps() const { return simulationSteps_; }
    std::size_t disturbedCellCount() const { return disturbedCells_; }

    const std::vector<EcosystemSpeciesProfile>& profiles() const {
        return profiles_;
    }
    const EcosystemSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;
    const ClimateQueryState& baseQuery() const { return baseQuery_; }

    // Interpolated community sample. The query overload applies seasonal/
    // weather modifiers analytically without rebaking the field.
    bool sample(float x, float z, EcosystemSample& out) const;
    bool sample(float x, float z, const ClimateQueryState& query,
                EcosystemSample& out) const;

    // One profile at a world point. sampleTreeFamily combines all enabled
    // Tree/SmallTree profiles assigned to `treeFamily` (0..2) and returns the
    // strongest local species for placement generation/scale guidance.
    bool sampleSpecies(float x, float z, std::size_t speciesIndex,
                       EcosystemSpeciesSample& out) const;
    bool sampleSpecies(float x, float z, std::size_t speciesIndex,
                       const ClimateQueryState& query,
                       EcosystemSpeciesSample& out) const;
    bool sampleTreeFamily(float x, float z, int treeFamily,
                          EcosystemSpeciesSample& out) const;
    bool sampleTreeFamily(float x, float z, int treeFamily,
                          const ClimateQueryState& query,
                          EcosystemSpeciesSample& out) const;
    // Best ground-layer profile (Grass/GroundCover/Shrub) for existing SDF
    // grass/ground-cover placement.
    bool sampleGroundCover(float x, float z, EcosystemSpeciesSample& out) const;
    bool sampleGroundCover(float x, float z, const ClimateQueryState& query,
                           EcosystemSpeciesSample& out) const;

    // Re-evaluates all final per-cell derived fields in an inclusive world XZ
    // rectangle from the existing final species densities. Deterministic and
    // bit-identical to a full build in that region (incremental consistency).
    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);

    // Summary readouts.
    float meanCanopyCoverage() const { return meanCanopyCoverage_; }
    float meanSpeciesDiversity() const { return meanSpeciesDiversity_; }
    float meanCompetitionPressure() const { return meanCompetitionPressure_; }
    float meanSuccessionProgress() const { return meanSuccessionProgress_; }
    std::array<float, kEcosystemBiomeCount> biomeCoverage() const;
    std::size_t memoryBytes() const;

private:
    struct CellEnvironment {
        float elevation = 0.0f;
        float heightAboveWater = 0.0f;
        float slope = 0.0f;
        float aspectRadians = 0.0f;
        float temperatureC = 12.0f;
        float precipitationMm = 800.0f;
        float moisture = 0.5f;
        float windExposure = 0.4f;
        float solarExposure = 0.5f;
        float waterProximity = 0.2f;
        float wetland = 0.0f;
        float flood = 0.0f;
        float channelExposure = 0.0f;
        float rockExposure = 0.1f;
        float rockHardness = 0.5f;
        float soilDepth = 1.5f;
        float baseSoilFertility = 0.5f;
        float snowCoverage = 0.0f;
        float seasonalClimateFactor = 1.0f;
        std::uint8_t geologicalClass = 0;
        std::uint8_t soilClass = 0;
        std::uint8_t formationClass = 0;
        bool climateAvailable = false;
        bool hydrologyAvailable = false;
        bool waterBody = false;
    };

    void build(std::shared_ptr<const EnvironmentalField> field,
               const SurfaceFormationField* surfaceFormation = nullptr);
    void initializeEnvironment(const EnvironmentalField& field,
                               const SurfaceFormationField* surfaceFormation = nullptr);
    void computeNicheAndSimulate();
    void computeAggregateArrays(
        const std::vector<float>& densities, std::vector<float>& canopy,
        std::vector<float>& light, std::vector<float>& crowd,
        std::vector<float>& root, std::vector<float>& neighborCrowd,
        std::vector<float>& neighborRoot) const;
    void finalizeCell(std::size_t cellIndex, float canopy, float light,
                      float crowd, float neighborCrowd, float neighborRoot);
    void computeFinalSummaries();
    CellEnvironment interpolateEnvironment(float x, float z) const;
    float bilinearArray(const std::vector<float>& values, std::size_t offset,
                        int col, int row, float tx, float tz) const;
    bool cellCoords(float x, float z, int& col, int& row,
                    float& tx, float& tz) const;
    std::size_t cellIndex(int col, int row) const {
        return static_cast<std::size_t>(row) * static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    }
    float sampleField(const std::vector<float>& values, float x, float z,
                      float fallback = 0.0f) const;
    std::size_t speciesSlot(std::size_t species, std::size_t cell) const {
        return species * cellCount() + cell;
    }
    float presetSpeciesWeight(const EcosystemSpeciesProfile& profile) const;
    float evaluateNiche(const CellEnvironment& env,
                        const EcosystemSpeciesProfile& profile,
                        float understoryLight, bool applyLight,
                        float moistureOverride, float temperatureOverride,
                        float precipitationOverride,
                        float snowOverride) const;
    float speciesSeasonalSuitability(
        const CellEnvironment& env, const EcosystemSpeciesProfile& profile,
        const ClimateQueryState* query) const;
    glm::vec3 speciesSeasonalTint(
        const EcosystemSpeciesProfile& profile, float seasonPosition,
        float seasonalResponse) const;

    EcosystemConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    bool valid_ = false;
    std::size_t simulationSteps_ = 0;
    std::size_t disturbedCells_ = 0;
    ClimateQueryState baseQuery_;
    std::shared_ptr<const ClimateField> climateField_;
    std::vector<EcosystemSpeciesProfile> profiles_;

    std::vector<CellEnvironment> cells_;
    // Per-species arrays: species-major [species * cellCount + cell].
    std::vector<float> baseSuitability_;
    std::vector<float> speciesDensity_;
    // Per-cell final state.
    std::vector<float> canopyCoverage_;
    std::vector<float> canopyHeight_;
    std::vector<float> understoryLight_;
    std::vector<float> competitionPressure_;
    std::vector<float> soilMoistureEffective_;
    std::vector<float> soilFertilityEffective_;
    std::vector<float> successionProgress_;
    std::vector<float> disturbanceHistory_;
    std::vector<float> disturbanceAge_;
    std::vector<float> recoveryFactor_;
    std::vector<float> leafLitter_;
    std::vector<float> deadwood_;
    std::vector<float> moss_;
    std::vector<float> fern_;
    std::vector<float> shrubCoverage_;
    std::vector<float> grassCoverage_;
    std::vector<float> groundCoverage_;
    std::vector<float> exposedSoil_;
    std::vector<float> rockCoverage_;
    std::vector<float> clearingFraction_;
    std::vector<float> rootCohesion_;
    std::vector<float> runoffReduction_;
    std::vector<float> organicSoil_;
    std::vector<float> canopyShade_;
    std::vector<float> soilMoistureRetention_;
    std::vector<float> erosionResistance_;
    std::vector<float> seasonalFactor_;
    std::vector<float> seasonalGroundFactor_;
    std::vector<float> droughtStress_;
    std::vector<float> deciduousLeafLoss_;
    std::vector<glm::vec3> seasonalTint_;
    std::vector<float> structuralCoverage_; // layer-major [layer * cells + cell]
    std::vector<float> biomeWeights_;       // biome-major [biome * cells + cell]

    float meanCanopyCoverage_ = 0.0f;
    float meanSpeciesDiversity_ = 0.0f;
    float meanCompetitionPressure_ = 0.0f;
    float meanSuccessionProgress_ = 0.0f;
    std::array<float, kEcosystemBiomeCount> biomeCoverage_{};
};
