#include "src/world/civilizations/BuildingMultiRootStamper.hpp"

#include <map>
#include <set>
#include <string>

#include "src/world/civilizations/BuildingBatchStamper.hpp"
#include "src/world/civilizations/BuildingStampBatchRequest.hpp"
#include "src/geometry/octree/Octree.hpp"

namespace {

void addDiagnostic(std::vector<BuildingDiagnostic>& diagnostics,
                   std::string code, std::string message, std::string subject,
                   bool error = true) {
    BuildingDiagnostic d;
    d.code = std::move(code);
    d.message = std::move(message);
    d.subject = std::move(subject);
    d.error = error;
    diagnostics.push_back(std::move(d));
}

BuildingRootStampResult toRootResult(const std::string& rootId,
                                     const std::string& layerId,
                                     const BuildingStampBatchResult& batch) {
    BuildingRootStampResult out;
    out.rootId = rootId;
    out.layerId = layerId;
    out.success = batch.success;
    out.preflightSucceeded = batch.preflightSucceeded;
    out.targetMutated = batch.targetMutated;
    out.aggregateBounds = batch.aggregateBounds;
    out.rootMin = batch.rootMin;
    out.rootLength = batch.rootLength;
    out.costEstimate = batch.costEstimate;
    out.stampedItemCount = batch.stampedItemCount;
    out.items = batch.items;
    out.diagnostics = batch.diagnostics;
    return out;
}

}  // namespace

BuildingMultiRootStampResult BuildingMultiRootStamper::preflight(
    const std::vector<BuildingRootGroup>& groups) {
    BuildingMultiRootStampResult result;
    result.preflightOnly = true;
    if (groups.empty()) {
        result.success = true;
        result.preflightSucceeded = true;
        return result;
    }
    bool valid = true;
    std::map<std::string, std::size_t> rootIds;
    std::map<std::string, std::size_t> layerIds;
    std::map<std::string, std::string> siteOwners;
    std::vector<std::vector<std::string>> extraErrors(groups.size());

    for (std::size_t i = 0; i < groups.size(); ++i) {
        const BuildingRootGroup& group = groups[i];
        const std::string subject =
            group.rootId.empty() ? "root[" + std::to_string(i) + "]"
                                 : group.rootId;
        if (group.rootId.empty()) {
            extraErrors[i].push_back("missing-root-id");
            addDiagnostic(result.diagnostics, "missing-root-id",
                          "root group[" + std::to_string(i) +
                              "] has an empty rootId",
                          subject);
            valid = false;
        } else if (rootIds.find(group.rootId) != rootIds.end()) {
            extraErrors[i].push_back("duplicate-root-id");
            addDiagnostic(result.diagnostics, "duplicate-root-id",
                          "duplicate rootId '" + group.rootId + "'",
                          subject);
            valid = false;
        } else {
            rootIds[group.rootId] = i;
        }
        if (group.layerId.empty()) {
            extraErrors[i].push_back("missing-layer-id");
            addDiagnostic(result.diagnostics, "missing-layer-id",
                          "root group '" + group.rootId +
                              "' has an empty layerId",
                          subject);
            valid = false;
        } else if (layerIds.find(group.layerId) != layerIds.end()) {
            extraErrors[i].push_back("duplicate-layer-id");
            addDiagnostic(result.diagnostics, "duplicate-layer-id",
                          "duplicate layerId '" + group.layerId +
                              "' across root groups",
                          subject);
            valid = false;
        } else {
            layerIds[group.layerId] = i;
        }
        for (const BuildingPlacement& placement : group.placements) {
            if (placement.siteId.empty()) continue;
            auto it = siteOwners.find(placement.siteId);
            if (it != siteOwners.end()) {
                extraErrors[i].push_back("duplicate-site-id");
                addDiagnostic(result.diagnostics, "duplicate-site-id",
                              "siteId '" + placement.siteId +
                                  "' is used by root '" + it->second +
                                  "' and root '" + group.rootId + "'",
                              subject + "/" + placement.siteId);
                valid = false;
            } else {
                siteOwners[placement.siteId] = group.rootId;
            }
        }
    }

    result.roots.reserve(groups.size());
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const BuildingRootGroup& group = groups[i];
        BuildingStampBatchRequest request;
        request.rootId = group.rootId;
        request.layerId = group.layerId;
        request.placements = group.placements;
        request.budget = group.budget;
        BuildingStampBatchResult batch = BuildingBatchStamper::preflight(request);
        BuildingRootStampResult root = toRootResult(group.rootId, group.layerId,
                                                    batch);
        for (const std::string& code : extraErrors[i]) {
            root.success = false;
            root.preflightSucceeded = false;
            const std::string subject =
                group.rootId.empty() ? std::string("root") : group.rootId;
            addDiagnostic(root.diagnostics, code,
                          "root group preflight failed: " + code, subject);
        }
        if (!root.success) valid = false;
        for (const BuildingDiagnostic& diagnostic : root.diagnostics) {
            if (!diagnostic.error) continue;
            // Batch diagnostics are already present in the root result; copy
            // the root-level errors to the overall diagnostics as well.
            bool duplicated = false;
            for (const BuildingDiagnostic& existing : result.diagnostics) {
                if (existing.code == diagnostic.code &&
                    existing.subject == diagnostic.subject &&
                    existing.message == diagnostic.message) {
                    duplicated = true;
                    break;
                }
            }
            if (!duplicated) result.diagnostics.push_back(diagnostic);
        }
        result.roots.push_back(std::move(root));
    }
    result.success = valid;
    result.preflightSucceeded = valid;
    return result;
}

BuildingMultiRootStampResult BuildingMultiRootStamper::stamp(
    const std::vector<BuildingRootGroup>& groups,
    const std::vector<BuildingRootTarget>& targets) {
    BuildingMultiRootStampResult result = preflight(groups);
    result.preflightOnly = false;
    if (groups.empty()) {
        result.success = true;
        result.preflightSucceeded = true;
        return result;
    }
    if (!result.preflightSucceeded) return result;

    // Validate every target binding before mutating any octree.
    bool targetsValid = true;
    std::map<std::string, std::size_t> targetRootIds;
    std::set<const Octree*> octreeOwners;
    const std::size_t originalRootCount = result.roots.size();
    for (std::size_t t = 0; t < targets.size(); ++t) {
        const BuildingRootTarget& target = targets[t];
        if (target.rootId.empty()) {
            addDiagnostic(result.diagnostics, "invalid-root-target",
                          "target[" + std::to_string(t) + "] has an empty rootId",
                          "target[" + std::to_string(t) + "]");
            targetsValid = false;
            continue;
        }
        if (targetRootIds.find(target.rootId) != targetRootIds.end()) {
            addDiagnostic(result.diagnostics, "duplicate-root-target",
                          "duplicate target for rootId '" + target.rootId + "'",
                          target.rootId);
            targetsValid = false;
            continue;
        }
        targetRootIds[target.rootId] = t;
        if (!target.octree) {
            addDiagnostic(result.diagnostics, "null-root-target",
                          "target octree for rootId '" + target.rootId +
                              "' is null",
                          target.rootId);
            targetsValid = false;
        } else if (!octreeOwners.insert(target.octree).second) {
            addDiagnostic(result.diagnostics, "shared-root-target",
                          "two root groups bind the same Octree instance; each "
                          "root group requires an isolated octree",
                          target.rootId);
            targetsValid = false;
        }
    }
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const BuildingRootGroup& group = groups[i];
        const auto found = targetRootIds.find(group.rootId);
        if (found == targetRootIds.end()) {
            addDiagnostic(result.diagnostics, "missing-root-target",
                          "no target binding for rootId '" + group.rootId + "'",
                          group.rootId);
            targetsValid = false;
            result.roots[i].success = false;
            result.roots[i].preflightSucceeded = false;
            continue;
        }
        const BuildingRootTarget& target = targets[found->second];
        if (target.layerId != group.layerId) {
            addDiagnostic(result.diagnostics, "root-target-layer-mismatch",
                          "target layerId '" + target.layerId +
                              "' does not match group layerId '" +
                              group.layerId + "'",
                          group.rootId);
            targetsValid = false;
        }
        if (!group.placements.empty() &&
            (!target.updateHandler || !target.deleteHandler)) {
            addDiagnostic(result.diagnostics, "missing-root-handlers",
                          "root group '" + group.rootId +
                              "' has placements but empty update/delete handlers",
                          group.rootId);
            targetsValid = false;
        }
        if (!targetsValid) {
            result.roots[i].success = false;
            result.roots[i].preflightSucceeded = false;
        }
    }
    if (!targetsValid) {
        result.success = false;
        result.preflightSucceeded = false;
        return result;
    }

    // Execute each root independently in deterministic input order. Every root
    // uses its own caller-owned octree; no other root's octree is touched.
    result.success = true;
    result.anyTargetMutated = false;
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const BuildingRootGroup& group = groups[i];
        const BuildingRootTarget& target = targets[targetRootIds[group.rootId]];
        BuildingStampBatchRequest request;
        request.rootId = group.rootId;
        request.layerId = group.layerId;
        request.placements = group.placements;
        request.budget = group.budget;
        Octree::OctreeNodeDataHandler updateHandler = target.updateHandler;
        Octree::OctreeNodeDataHandler deleteHandler = target.deleteHandler;
        BuildingStampBatchResult batch = BuildingBatchStamper::stamp(
            *target.octree, updateHandler, deleteHandler, request);
        result.roots[i] = toRootResult(group.rootId, group.layerId, batch);
        if (batch.targetMutated) result.anyTargetMutated = true;
        if (!batch.success) {
            result.success = false;
            for (const BuildingDiagnostic& diagnostic : batch.diagnostics) {
                if (!diagnostic.error) continue;
                addDiagnostic(result.diagnostics, diagnostic.code,
                              diagnostic.message, diagnostic.subject, true);
            }
            // Stop at the first runtime root failure; remaining roots are not
            // touched and are explicitly marked as not stamped.
            for (std::size_t j = i + 1; j < result.roots.size(); ++j) {
                result.roots[j].success = false;
                const std::string reason =
                    "not stamped: multi-root batch aborted after root '" +
                    group.rootId + "' failed";
                for (auto& item : result.roots[j].items) {
                    if (!item.error.empty()) continue;
                    item.error = reason;
                    item.attempted = false;
                    item.stamped = false;
                }
                addDiagnostic(result.roots[j].diagnostics, "root-not-stamped",
                              reason, result.roots[j].rootId);
                addDiagnostic(result.diagnostics, "root-not-stamped", reason,
                              result.roots[j].rootId);
            }
            break;
        }
    }
    if (result.roots.size() != originalRootCount) result.success = false;
    return result;
}
