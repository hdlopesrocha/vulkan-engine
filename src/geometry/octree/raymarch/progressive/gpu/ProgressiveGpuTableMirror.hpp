#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadOperation.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlan.hpp"

// CPU mirror of the bytes a GPU table representation holds. Initialized from
// the published CPU table for incremental plans or as an empty target-shaped
// table for full plans. Operations are applied through bounds/alignment checks;
// only exact target bytes plus Task D semantic parity permit publication.
class ProgressiveGpuTableMirror {
public:
    void clear();
    bool initialized() const { return initialized_; }

    bool initialize(const OctreeRaymarchTable* baseTable,
                    const ProgressiveGpuUploadPlan& plan,
                    const OctreeRaymarchTable& targetTable,
                    std::string* diagnostic = nullptr);

    bool applyOperations(
        const std::vector<ProgressiveGpuUploadOperation>& operations,
        std::string* diagnostic = nullptr);

    bool exactMatches(const OctreeRaymarchTable& target) const;
    bool semanticMatches(const OctreeRaymarchTable& target) const;

    std::uint32_t nodeCount() const {
        return static_cast<std::uint32_t>(table_.nodes.size());
    }
    std::uint32_t rootCount() const {
        return static_cast<std::uint32_t>(table_.layerRoots.size());
    }
    const OctreeRaymarchTable& table() const { return table_; }

private:
    bool applyByteRange(bool nodeBuffer, std::uint64_t offset,
                        std::uint64_t size,
                        const std::vector<std::uint8_t>& bytes,
                        std::string* diagnostic);
    OctreeRaymarchTable table_;
    bool initialized_ = false;
};
