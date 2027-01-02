#include "src/world/civilizations/SettlementRootPartitioner.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "src/world/civilizations/BuildingMultiRootStamper.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"

namespace {

struct CellKey {
    long long x = 0;
    long long z = 0;
    bool operator<(const CellKey& other) const {
        if (x != other.x) return x < other.x;
        return z < other.z;
    }
};

std::string cellId(long long value) {
    return value < 0 ? "m" + std::to_string(-value)
                     : std::to_string(value);
}

} // namespace

bool SettlementRootPartitioner::partition(
    const std::vector<BuildingPlacement>& placements,
    const std::string& areaId,
    const SettlementLayoutConfig& config,
    const BuildingRootBudget& rootBudget,
    std::vector<BuildingRootGroup>& outGroups,
    std::vector<SettlementLayoutDiagnostic>& diagnostics,
    BuildingMultiRootStampResult* outPreflight) {
    outGroups.clear();
    if (!(std::isfinite(config.rootGroupCellSizeMeters) &&
          config.rootGroupCellSizeMeters >= 4.0)) {
        diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "root-cell-size-invalid", "config",
            "rootGroupCellSizeMeters must be finite and >= 4 m"));
        return false;
    }
    if (placements.empty()) {
        if (outPreflight)
            *outPreflight = BuildingMultiRootStamper::preflight(outGroups);
        return true;
    }

    std::map<CellKey, std::vector<BuildingPlacement>> cells;
    for (const BuildingPlacement& placement : placements) {
        BuildingWorldBounds bounds;
        std::string error;
        if (!placement.computeWorldBounds(bounds, &error)) {
            diagnostics.push_back(SettlementLayoutDiagnostic::error(
                "root-bounds-failed", placement.siteId,
                "cannot compute placement world bounds: " + error));
            return false;
        }
        const glm::dvec3 center = bounds.center();
        const double cell = config.rootGroupCellSizeMeters;
        CellKey key;
        key.x = static_cast<long long>(std::floor(center.x / cell));
        key.z = static_cast<long long>(std::floor(center.z / cell));
        cells[key].push_back(placement);
    }

    if (!config.rootLayerIds.empty() &&
        cells.size() > config.rootLayerIds.size()) {
        diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "root-layer-table-exhausted", "config",
            "spatial grouping produced " + std::to_string(cells.size()) +
                " root groups but only " +
                std::to_string(config.rootLayerIds.size()) +
                " rootLayerIds were configured"));
        return false;
    }

    std::size_t groupIndex = 0;
    for (auto& [key, cellPlacements] : cells) {
        BuildingRootGroup group;
        group.rootId = "root/" + areaId + "/" + cellId(key.x) + "_" +
                       cellId(key.z);
        if (!config.rootLayerIds.empty())
            group.layerId = config.rootLayerIds[groupIndex];
        else
            group.layerId =
                config.rootLayerPrefix + "-" + std::to_string(groupIndex + 1);
        group.budget = rootBudget;
        std::sort(cellPlacements.begin(), cellPlacements.end(),
                  [](const BuildingPlacement& a, const BuildingPlacement& b) {
                      if (a.siteId != b.siteId) return a.siteId < b.siteId;
                      if (a.seed != b.seed) return a.seed < b.seed;
                      return a.typologyId < b.typologyId;
                  });
        for (BuildingPlacement& placement : cellPlacements) {
            placement.targetRootId = group.rootId;
            placement.targetLayerId = group.layerId;
            group.placements.push_back(placement);
        }
        outGroups.push_back(std::move(group));
        ++groupIndex;
    }

    BuildingMultiRootStampResult preflight =
        BuildingMultiRootStamper::preflight(outGroups);
    for (const BuildingDiagnostic& diagnostic : preflight.diagnostics) {
        diagnostics.push_back(SettlementLayoutDiagnostic{
            diagnostic.error ? SettlementLayoutDiagnostic::Severity::Error
                             : SettlementLayoutDiagnostic::Severity::Warning,
            "root-preflight-" + diagnostic.code, diagnostic.subject,
            diagnostic.message});
    }
    if (outPreflight) *outPreflight = preflight;
    return preflight.preflightSucceeded;
}
