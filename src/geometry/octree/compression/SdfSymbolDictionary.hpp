#pragma once

#include <map>
#include <vector>

#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"
#include "src/geometry/octree/compression/SdfSymbolDictionaryStats.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Geometry symbol database: buckets normalized regions by descriptor and
// verifies candidates with actual multi-location SDF comparison. Materials
// and world placement are never part of the geometry match.
class SdfSymbolDictionary {
public:
    void clear();
    uint32_t addSymbol(const SdfVolume& canonical);
    int findBest(const SdfVolume& candidate, float tolerance,
                 float* outMaxError = nullptr, float* outRmsError = nullptr);
    void recordUse(uint32_t symbolId, float maxError);
    void invalidateStats();
    const SdfSymbolDictionaryStats& stats() const { return stats_; }
    size_t symbolCount() const { return symbols_.size(); }
    const std::vector<SdfVolume>& symbols() const { return symbols_; }
    const std::vector<SdfGeometryDescriptor>& descriptors() const { return descriptors_; }
    uint32_t instancesFor(uint32_t symbolId) const;

    static bool geometriesMatch(const SdfVolume& a, const SdfVolume& b,
                                float tolerance, float* outMaxError = nullptr,
                                float* outRmsError = nullptr);

private:
    std::vector<SdfVolume> symbols_;
    std::vector<SdfGeometryDescriptor> descriptors_;
    std::map<uint64_t, std::vector<uint32_t>> buckets_;
    std::vector<uint32_t> instances_;
    std::vector<double> errorSums_;
    SdfSymbolDictionaryStats stats_;
};
