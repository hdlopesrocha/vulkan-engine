#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyLake.hpp"
#include "src/world/hydrology/HydrologyRiverSegment.hpp"
#include "src/world/hydrology/HydrologyRoadImpact.hpp"
#include "src/world/hydrology/HydrologySample.hpp"

class EnvironmentalField;
class LinearFeatureNetwork;
struct HydrologyRunoffInput;

// Deterministic, scene-local, CPU-baked terrain-derived hydrology field.
// It samples terrain and geological/environmental properties once into a
// regular world-space grid, performs priority-flood depression routing (or raw
// sink routing), D8/MFD flow routing, contributing-area accumulation,
// deterministic watershed labeling, channel initiation, river-network
// extraction, lake/depression identification, water distance, moisture,
// wetland/flood suitability and erosion/sediment influence fields.
//
// It does not mutate terrain, replace the water renderer, simulate fluid flow
// or perform hydraulic erosion; water-body rendering/placement consumes the
// explicit river/lake representations through the existing octree/material
// water seams. Queries are O(1) world-space lookups independent of chunk/LOD.
class HydrologyField {
public:
    static constexpr std::uint32_t kInvalidCell = 0xffffffffu;

    HydrologyField();
    HydrologyField(std::shared_ptr<const HeightFunction> terrain,
                   const EnvironmentalField* environmentField,
                   const BoundingBox& bounds, float waterLevelMeters,
                   const HydrologyConfig& config,
                   const HydrologyRunoffInput* climateRunoffInput = nullptr);

    bool valid() const { return valid_; }
    const HydrologyConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const { return heights_.size(); }

    // World-space O(1) sample. Bilinear for continuous quantities, nearest
    // cell for discrete direction/class/id/flag fields; coordinates outside the
    // map are clamped to the map boundary (deterministic finite result).
    bool sample(float x, float z, HydrologySample& out) const;
    // Direct grid-node sample (row-major index) for diagnostics/fixtures.
    bool sampleCell(std::size_t cellIndex, HydrologySample& out) const;

    // Follows the dominant downstream direction from the nearest cell to an
    // outlet/sink/boundary. Returns false only for an invalid field/input.
    bool traceDownstream(float x, float z, std::size_t maxSteps,
                         std::vector<glm::vec2>& outPath,
                         bool* outReachedBoundary = nullptr) const;
    // Collects cells that drain into the nearest cell through the dominant
    // downstream graph (deterministic BFS, capped at maxCells).
    bool traceUpstream(float x, float z, std::size_t maxCells,
                       std::vector<glm::vec2>& outPath) const;

    const std::vector<HydrologyRiverSegment>& rivers() const {
        return rivers_;
    }
    const std::vector<HydrologyLake>& lakes() const { return lakes_; }
    const HydrologyRiverSegment* riverSegmentById(std::uint32_t id) const;
    const HydrologyLake* lakeById(std::uint32_t id) const;

    // Diagnostic road/path interaction using existing LinearFeatureNetwork
    // centerlines and world-space hydrology samples (implemented in
    // HydrologyRoadInteraction.cpp).
    HydrologyRoadImpact analyzeLinearFeatures(
        const LinearFeatureNetwork& network) const;

    std::size_t channelCellCount() const { return channelCellCount_; }
    std::size_t lakeCellCount() const { return lakeCellCount_; }
    std::size_t closedBasinCellCount() const { return closedBasinCellCount_; }
    std::size_t oceanCellCount() const { return oceanCellCount_; }
    std::size_t memoryBytes() const;

private:
    void build(std::shared_ptr<const HeightFunction> terrain,
               const EnvironmentalField* environmentField,
               float waterLevelMeters,
               const HydrologyRunoffInput* climateRunoffInput = nullptr);

    HydrologyConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 32.0f;
    int cols_ = 0;
    int rows_ = 0;
    bool valid_ = false;

    std::vector<float> heights_;
    std::vector<float> slope_;
    std::vector<float> accumulation_;
    std::vector<float> channelPotential_;
    std::vector<float> relativeFlow_;
    std::vector<float> runoff_;
    std::vector<float> waterDistance_;
    std::vector<float> waterProximity_;
    std::vector<float> hydrologyMoisture_;
    std::vector<float> wetland_;
    std::vector<float> flood_;
    std::vector<float> drainageDensity_;
    std::vector<float> erosion_;
    std::vector<float> sediment_;
    std::vector<float> width_;

    std::vector<std::uint8_t> flowDirection_;
    std::vector<std::uint8_t> channelMember_;
    std::vector<std::uint8_t> lakeCell_;
    std::vector<std::uint8_t> ocean_;
    std::vector<std::uint8_t> closedBasin_;
    std::vector<std::uint8_t> strahler_;
    std::vector<std::uint8_t> channelClass_;
    std::vector<std::uint8_t> wetnessClass_;

    std::vector<std::uint32_t> downstream_;
    std::vector<std::uint32_t> watershedId_;
    std::vector<std::uint32_t> drainageBasinId_;
    std::vector<std::uint32_t> lakeId_;
    std::vector<std::uint32_t> channelSegmentId_;
    std::vector<std::uint32_t> riverId_;
    std::vector<std::uint32_t> receivingRiverId_;

    std::vector<HydrologyRiverSegment> rivers_;
    std::vector<HydrologyLake> lakes_;
    std::unordered_map<std::uint32_t, std::size_t> riverById_;
    std::unordered_map<std::uint32_t, std::size_t> lakeById_;

    std::size_t channelCellCount_ = 0;
    std::size_t lakeCellCount_ = 0;
    std::size_t closedBasinCellCount_ = 0;
    std::size_t oceanCellCount_ = 0;
};
