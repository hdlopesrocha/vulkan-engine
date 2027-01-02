#include "src/world/civilizations/BuildingBatchStamper.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/memory/MemoryAllocationRequest.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"

namespace {

using Handler = Octree::OctreeNodeDataHandler;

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

std::uint64_t saturatingMultiply(std::uint64_t a, std::uint64_t b) {
    if (a == 0 || b == 0) return 0;
    if (a > std::numeric_limits<std::uint64_t>::max() / b)
        return std::numeric_limits<std::uint64_t>::max();
    return a * b;
}

std::uint64_t saturatingAdd(std::uint64_t a, std::uint64_t b) {
    if (a > std::numeric_limits<std::uint64_t>::max() - b)
        return std::numeric_limits<std::uint64_t>::max();
    return a + b;
}

bool fitRootCube(const BuildingWorldBounds& bounds, glm::vec3& outMin,
                 float& outLength, std::string* error) {
    if (!bounds.valid) {
        if (error) *error = "cannot size an octree root from empty world bounds";
        return false;
    }
    const glm::dvec3 size = bounds.size();
    const double side = std::max(size.x, std::max(size.y, size.z));
    if (!std::isfinite(side) || side <= 0.0) {
        if (error) *error = "aggregate world bounds have an invalid extent";
        return false;
    }
    const glm::dvec3 center = bounds.center();
    const glm::dvec3 minD = center - 0.5 * glm::dvec3(side);
    const double maxAxis[3] = {bounds.max.x, bounds.max.y, bounds.max.z};
    const double minAxis[3] = {bounds.min.x, bounds.min.y, bounds.min.z};

    glm::vec3 minF(static_cast<float>(minD.x), static_cast<float>(minD.y),
                   static_cast<float>(minD.z));
    float lengthF = static_cast<float>(side);
    if (!std::isfinite(minF.x) || !std::isfinite(minF.y) ||
        !std::isfinite(minF.z) || !std::isfinite(lengthF) || lengthF <= 0.0f) {
        if (error) *error = "root cube is not finite in float range";
        return false;
    }
    // Compensate float rounding so the configured octree cube provably
    // contains every transformed model root corner in double precision.
    for (int axis = 0; axis < 3; ++axis) {
        if (static_cast<double>(minF[axis]) > minAxis[axis])
            minF[axis] = std::nextafter(minF[axis],
                                        -std::numeric_limits<float>::infinity());
    }
    for (int guard = 0; guard < 64; ++guard) {
        bool contained = true;
        for (int axis = 0; axis < 3; ++axis) {
            if (static_cast<double>(minF[axis]) > minAxis[axis] ||
                static_cast<double>(minF[axis]) +
                        static_cast<double>(lengthF) <
                    maxAxis[axis]) {
                contained = false;
                break;
            }
        }
        if (contained) break;
        const float next = std::nextafter(
            lengthF, std::numeric_limits<float>::infinity());
        if (!std::isfinite(next) || next <= lengthF) {
            if (error) *error = "root length overflow while containing bounds";
            return false;
        }
        lengthF = next;
    }
    for (int axis = 0; axis < 3; ++axis) {
        if (static_cast<double>(minF[axis]) > minAxis[axis] ||
            static_cast<double>(minF[axis]) + static_cast<double>(lengthF) <
                maxAxis[axis]) {
            if (error) *error = "root cube does not contain aggregate bounds";
            return false;
        }
    }
    outMin = minF;
    outLength = lengthF;
    return true;
}

float documentMinTile(const ModelDocument& doc) {
    float minimum = doc.defaultTile;
    for (const geojson::Value& operation : doc.operations) {
        double tile = doc.defaultTile;
        if (documentJsonReadNumber(operation, "tile", tile) && tile > 0.0)
            minimum = std::min(minimum, static_cast<float>(tile));
    }
    return minimum;
}

BuildingRootCostEstimate estimateRootCost(
    const BuildingStampBatchRequest& request, float rootLength) {
    BuildingRootCostEstimate estimate;
    estimate.rootLength = static_cast<double>(rootLength);
    estimate.bytesPerNode = Octree::estimatedBytesPerNode();
    float minTile = std::numeric_limits<float>::max();
    for (const BuildingPlacement& placement : request.placements) {
        if (!placement.modelDocument) continue;
        estimate.modelCount++;
        estimate.totalOperations +=
            static_cast<std::uint32_t>(placement.modelDocument->operations.size());
        minTile = std::min(minTile, documentMinTile(*placement.modelDocument));
    }
    if (estimate.modelCount == 0 || !std::isfinite(minTile) || minTile <= 0.0f)
        return estimate;
    estimate.minTile = minTile;
    const double ratio =
        static_cast<double>(rootLength) / static_cast<double>(minTile);
    std::uint32_t depth = 0;
    if (ratio > 1.0) {
        const double computed = std::ceil(std::log2(ratio));
        depth = computed >= 63.0 ? 63u : static_cast<std::uint32_t>(computed);
    }
    estimate.maxDepth = depth;
    std::uint64_t side = 1;
    for (std::uint32_t i = 0; i < depth; ++i) side = saturatingMultiply(side, 2);
    estimate.leafGridSide = side;
    estimate.leafGridCells = saturatingMultiply(side, saturatingMultiply(side, side));
    // Full 8-ary tree node count through `depth`: (8^(depth+1)-1)/7 = sum 8^i.
    std::uint64_t nodes = 1;
    std::uint64_t level = 1;
    for (std::uint32_t i = 0; i <= depth; ++i) {
        if (i > 0) {
            level = saturatingMultiply(level, 8);
            nodes = saturatingAdd(nodes, level);
        }
    }
    estimate.worstCaseNodesUpperBound = nodes;
    estimate.estimatedBytesUpperBound =
        saturatingMultiply(nodes, estimate.bytesPerNode);
    if (request.budget.memoryBudgetController != nullptr) {
        MemoryAllocationRequest admission;
        admission.bytes = 1;
        admission.category = MemoryCategory::AuthoritativeWorld;
        admission.subsystem = MemorySubsystem::Octree;
        admission.priority = MemoryRequestPriority::High;
        admission.authoritative = true;
        admission.description = "building placement root preflight";
        const std::uint64_t headroom =
            request.budget.memoryBudgetController->admissionHeadroom(admission);
        estimate.memoryBudgetHeadroomBytes = headroom;
        estimate.hasMemoryBudgetHeadroom = true;
        if (headroom == std::numeric_limits<std::uint64_t>::max()) {
            estimate.memoryBudgetNodeAllowance =
                std::numeric_limits<std::uint64_t>::max();
        } else {
            estimate.memoryBudgetNodeAllowance =
                estimate.bytesPerNode == 0 ? 0 : headroom / estimate.bytesPerNode;
        }
    }
    return estimate;
}

}  // namespace

BuildingStampBatchResult BuildingBatchStamper::preflight(
    const BuildingStampBatchRequest& request) {
    BuildingStampBatchResult result;
    result.preflightOnly = true;
    result.rootId = request.rootId;
    result.layerId = request.layerId;
    if (request.placements.empty()) {
        // Empty batch: defined success with no bounds and no target mutation.
        result.success = true;
        result.preflightSucceeded = true;
        return result;
    }

    auto failBatch = [&](const std::string& code, const std::string& message,
                         const std::string& subject) {
        addDiagnostic(result.diagnostics, code, message, subject, true);
    };
    bool valid = true;
    if (request.rootId.empty()) {
        failBatch("missing-root-id",
                  "non-empty placement batch requires request.rootId",
                  "batch");
        valid = false;
    }
    if (request.layerId.empty()) {
        failBatch("missing-layer-id",
                  "non-empty placement batch requires request.layerId",
                  request.rootId.empty() ? "batch" : request.rootId);
        valid = false;
    }
    std::string budgetError;
    if (!request.budget.validate(&budgetError)) {
        failBatch("invalid-root-budget", budgetError,
                  request.rootId.empty() ? "batch" : request.rootId);
        valid = false;
    }

    result.items.reserve(request.placements.size());
    std::map<std::string, std::size_t> seenSites;
    BuildingWorldBounds aggregate;
    for (std::size_t i = 0; i < request.placements.size(); ++i) {
        const BuildingPlacement& placement = request.placements[i];
        BuildingStampItemResult item;
        item.itemIndex = i;
        item.siteId = placement.siteId;
        item.rootId = request.rootId;
        item.layerId = request.layerId;
        const std::string subject =
            (request.rootId.empty() ? std::string("root") : request.rootId) +
            "/" + (placement.siteId.empty() ? std::string("item") +
                                                 std::to_string(i)
                                           : placement.siteId);
        auto itemFail = [&](const std::string& code,
                            const std::string& message) {
            valid = false;
            item.error = message;
            addDiagnostic(item.diagnostics, code, message, subject, true);
            addDiagnostic(result.diagnostics, code, message, subject, true);
        };

        if (!placement.siteId.empty()) {
            if (seenSites.find(placement.siteId) != seenSites.end()) {
                itemFail("duplicate-site-id",
                         "duplicate placement siteId '" + placement.siteId +
                             "' (first at item " +
                             std::to_string(seenSites[placement.siteId]) + ")");
            } else {
                seenSites[placement.siteId] = i;
            }
        }
        if (!placement.targetRootId.empty() &&
            placement.targetRootId != request.rootId) {
            itemFail("placement-root-mismatch",
                     "placement targetRootId '" + placement.targetRootId +
                         "' does not match batch rootId '" + request.rootId + "'");
        }
        if (!placement.targetLayerId.empty() &&
            placement.targetLayerId != request.layerId) {
            itemFail("placement-layer-mismatch",
                     "placement targetLayerId '" + placement.targetLayerId +
                         "' does not match batch layerId '" + request.layerId +
                         "'");
        }
        std::string placementError;
        if (!placement.validate(&placementError)) {
            itemFail("invalid-placement", placementError);
        } else {
            BuildingWorldBounds bounds;
            std::string boundsError;
            if (!placement.computeWorldBounds(bounds, &boundsError)) {
                itemFail("invalid-world-bounds", boundsError);
            } else {
                item.worldBounds = bounds;
                aggregate.expand(bounds);
            }
        }
        if (item.error.empty() && item.diagnostics.empty()) item.preflightOk = true;
        result.items.push_back(std::move(item));
    }

    result.aggregateBounds = aggregate;
    if (!valid) {
        result.success = false;
        result.preflightSucceeded = false;
        return result;
    }

    glm::vec3 rootMin(0.0f);
    float rootLength = 0.0f;
    std::string rootError;
    if (!fitRootCube(aggregate, rootMin, rootLength, &rootError)) {
        failBatch("invalid-root-bounds", rootError, request.rootId);
        result.success = false;
        result.preflightSucceeded = false;
        return result;
    }
    result.rootMin = rootMin;
    result.rootLength = rootLength;
    result.costEstimate = estimateRootCost(request, rootLength);

    const BuildingRootCostEstimate& estimate = result.costEstimate;
    if (request.budget.maxRootLengthMeters > 0.0f &&
        rootLength > request.budget.maxRootLengthMeters) {
        failBatch("root-budget-length",
                  "aggregate root length " + std::to_string(rootLength) +
                      " m exceeds configured maxRootLengthMeters " +
                      std::to_string(request.budget.maxRootLengthMeters) +
                      " m; split placements into spatial root groups",
                  request.rootId);
    }
    const std::uint64_t nodeCap =
        request.budget.maxEstimatedNodes > 0
            ? request.budget.maxEstimatedNodes
            : (estimate.hasMemoryBudgetHeadroom
                   ? estimate.memoryBudgetNodeAllowance
                   : 0);
    if (nodeCap > 0 && estimate.worstCaseNodesUpperBound > nodeCap) {
        failBatch("root-budget-nodes",
                  "conservative worst-case node upper bound " +
                      std::to_string(estimate.worstCaseNodesUpperBound) +
                      " exceeds root node budget " + std::to_string(nodeCap),
                  request.rootId);
    }
    const std::uint64_t byteCap =
        request.budget.maxEstimatedBytes > 0
            ? request.budget.maxEstimatedBytes
            : (estimate.hasMemoryBudgetHeadroom
                   ? estimate.memoryBudgetHeadroomBytes
                   : 0);
    if (byteCap > 0 && estimate.estimatedBytesUpperBound > byteCap) {
        failBatch("root-budget-bytes",
                  "conservative worst-case byte upper bound " +
                      std::to_string(estimate.estimatedBytesUpperBound) +
                      " exceeds root byte budget " + std::to_string(byteCap),
                  request.rootId);
    }
    if (!result.diagnostics.empty()) {
        result.success = false;
        result.preflightSucceeded = false;
        return result;
    }
    result.success = true;
    result.preflightSucceeded = true;
    return result;
}

BuildingStampBatchResult BuildingBatchStamper::stamp(
    Octree& octree, Handler& updateHandler, Handler& deleteHandler,
    const BuildingStampBatchRequest& request) {
    BuildingStampBatchResult result = preflight(request);
    result.preflightOnly = false;
    if (!result.preflightSucceeded) return result;
    if (request.placements.empty()) {
        result.success = true;
        return result;
    }
    if (!updateHandler || !deleteHandler) {
        result.success = false;
        addDiagnostic(result.diagnostics, "missing-handlers",
                      "preflight succeeded but update/delete handlers are empty; "
                      "target was not mutated",
                      request.rootId);
        return result;
    }
    octree.setMin(result.rootMin);
    octree.setLength(result.rootLength);
    octree.reset();
    result.targetMutated = true;
    result.success = true;
    for (std::size_t i = 0; i < request.placements.size(); ++i) {
        const BuildingPlacement& placement = request.placements[i];
        BuildingStampItemResult& item = result.items[i];
        item.attempted = true;
        const glm::vec3 base(
            static_cast<float>(placement.transform.translation.x),
            static_cast<float>(placement.transform.translation.y),
            static_cast<float>(placement.transform.translation.z));
        const float yaw = static_cast<float>(placement.transform.yawRadians);
        std::string stampError;
        const auto stampStart = std::chrono::steady_clock::now();
        const bool stamped = placement.modelDocument->stampInto(
            octree, updateHandler, deleteHandler, base, yaw, &stampError);
        item.stampMilliseconds = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - stampStart)
                                     .count();
        if (!stamped) {
            item.stamped = false;
            item.error = stampError.empty() ? "stampInto failed" : stampError;
            addDiagnostic(item.diagnostics, "stamp-failed", item.error,
                          request.rootId + "/" + placement.siteId, true);
            addDiagnostic(result.diagnostics, "stamp-failed", item.error,
                          request.rootId + "/" + placement.siteId, true);
            result.success = false;
            for (std::size_t j = i + 1; j < result.items.size(); ++j) {
                result.items[j].error =
                    "not stamped: batch aborted after item " +
                    std::to_string(i) + " ('" + placement.siteId + "') failed";
            }
            break;
        }
        item.stamped = true;
        item.error.clear();
        result.stampedItemCount++;
    }
    return result;
}
