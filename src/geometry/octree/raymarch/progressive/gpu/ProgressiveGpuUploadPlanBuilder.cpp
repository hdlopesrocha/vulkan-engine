#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlanBuilder.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>

#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"

namespace {

struct ByteRange {
    std::uint64_t offset = 0u;
    std::uint64_t size = 0u;
};

void setDiagnostic(std::string* diagnostic, const std::string& text) {
    if (diagnostic) *diagnostic = text;
}

std::shared_ptr<const std::vector<std::uint8_t>> copyBytes(
    const void* data, std::uint64_t size) {
    auto bytes = std::make_shared<std::vector<std::uint8_t>>();
    bytes->resize(static_cast<std::size_t>(size));
    if (size != 0u) std::memcpy(bytes->data(), data, bytes->size());
    return bytes;
}

void appendChangedRecord(std::vector<ByteRange>& ranges, std::uint64_t offset,
                         std::uint64_t size, std::uint64_t coalesceGap) {
    if (!ranges.empty()) {
        ByteRange& last = ranges.back();
        const std::uint64_t end = last.offset + last.size;
        if (offset <= end + coalesceGap) {
            const std::uint64_t newEnd = std::max(end, offset + size);
            last.size = newEnd - last.offset;
            return;
        }
    }
    ranges.push_back({offset, size});
}

bool validateConfig(const ProgressiveGpuStreamingConfig& config,
                    std::string* diagnostic) {
    if (config.maxNodes == 0u || config.maxRoots == 0u ||
        config.maxUploadOpsPerPump == 0u ||
        config.maxUploadBytesPerPump == 0u ||
        config.maxOutstandingBatches == 0u || config.maxStagingBytes == 0u ||
        config.maxStagingBlocks == 0u ||
        config.maxUnpublishedRepresentations == 0u) {
        setDiagnostic(diagnostic, "zero streaming budget is invalid");
        return false;
    }
    if (!std::isfinite(config.fullReplacementByteFraction) ||
        config.fullReplacementByteFraction <= 0.0 ||
        config.fullReplacementByteFraction > 1.0) {
        setDiagnostic(diagnostic, "invalid full replacement byte fraction");
        return false;
    }
    if (config.coalesceGapBytes != 0u &&
        (config.coalesceGapBytes % ProgressiveGpuAbi::kNodeAlignment) != 0u) {
        setDiagnostic(diagnostic, "coalesce gap must be record aligned");
        return false;
    }
    if (config.coalesceGapBytes != 0u &&
        (config.coalesceGapBytes % ProgressiveGpuAbi::kRootAlignment) != 0u) {
        setDiagnostic(diagnostic, "coalesce gap must be root aligned");
        return false;
    }
    return true;
}

bool rangesValid(const std::vector<ByteRange>& ranges, bool node,
                 std::uint64_t capacity, std::string* diagnostic) {
    std::uint64_t cursor = 0u;
    for (const ByteRange& range : ranges) {
        if (range.size == 0u ||
            range.offset < cursor ||
            range.offset > capacity ||
            range.size > capacity - range.offset) {
            setDiagnostic(diagnostic, "invalid range bounds/overlap");
            return false;
        }
        const std::uint64_t alignment =
            node ? ProgressiveGpuAbi::kNodeAlignment
                 : ProgressiveGpuAbi::kRootAlignment;
        if ((range.offset % alignment) != 0u ||
            (range.size % alignment) != 0u) {
            setDiagnostic(diagnostic, "unaligned range");
            return false;
        }
        cursor = range.offset + range.size;
    }
    return true;
}

std::uint64_t totalChangedBytes(const std::vector<ByteRange>& ranges) {
    std::uint64_t bytes = 0u;
    for (const ByteRange& range : ranges) {
        if (range.size > std::numeric_limits<std::uint64_t>::max() - bytes)
            return std::numeric_limits<std::uint64_t>::max();
        bytes += range.size;
    }
    return bytes;
}

void appendOperations(const std::vector<ByteRange>& nodeRanges,
                      const std::vector<ByteRange>& rootRanges,
                      const OctreeRaymarchTable& target, bool full,
                      const ProgressiveVersion& version,
                      const ProgressiveSourceIdentity& source,
                      ProgressiveGpuUploadPlan& plan) {
    const auto* nodeBase =
        reinterpret_cast<const std::uint8_t*>(target.nodes.data());
    const auto* rootBase =
        reinterpret_cast<const std::uint8_t*>(target.layerRoots.data());
    std::uint32_t index = 0u;
    if (full) {
        ProgressiveGpuUploadOperation nodes;
        nodes.kind = ProgressiveGpuUploadOperationKind::NodeFull;
        nodes.index = index++;
        nodes.offset = 0u;
        nodes.size = plan.nodeBytes;
        nodes.requiredAlignment = ProgressiveGpuAbi::kNodeAlignment;
        nodes.targetVersion = version;
        nodes.targetSourceIdentity = source;
        nodes.data = copyBytes(nodeBase, plan.nodeBytes);
        plan.operations.push_back(std::move(nodes));
        ProgressiveGpuUploadOperation roots;
        roots.kind = ProgressiveGpuUploadOperationKind::RootFull;
        roots.index = index++;
        roots.offset = 0u;
        roots.size = plan.rootBytes;
        roots.requiredAlignment = ProgressiveGpuAbi::kRootAlignment;
        roots.targetVersion = version;
        roots.targetSourceIdentity = source;
        roots.data = copyBytes(rootBase, plan.rootBytes);
        plan.operations.push_back(std::move(roots));
        plan.nodeRangeCount = 1u;
        plan.rootRangeCount = 1u;
        return;
    }
    for (const ByteRange& range : nodeRanges) {
        ProgressiveGpuUploadOperation op;
        op.kind = ProgressiveGpuUploadOperationKind::NodeRange;
        op.index = index++;
        op.offset = range.offset;
        op.size = range.size;
        op.requiredAlignment = ProgressiveGpuAbi::kNodeAlignment;
        op.targetVersion = version;
        op.targetSourceIdentity = source;
        op.data = copyBytes(nodeBase + range.offset, range.size);
        plan.operations.push_back(std::move(op));
    }
    for (const ByteRange& range : rootRanges) {
        ProgressiveGpuUploadOperation op;
        op.kind = ProgressiveGpuUploadOperationKind::RootRange;
        op.index = index++;
        op.offset = range.offset;
        op.size = range.size;
        op.requiredAlignment = ProgressiveGpuAbi::kRootAlignment;
        op.targetVersion = version;
        op.targetSourceIdentity = source;
        op.data = copyBytes(rootBase + range.offset, range.size);
        plan.operations.push_back(std::move(op));
    }
    plan.nodeRangeCount = static_cast<std::uint32_t>(nodeRanges.size());
    plan.rootRangeCount = static_cast<std::uint32_t>(rootRanges.size());
}

}  // namespace

ProgressiveGpuStreamingStatus ProgressiveGpuUploadPlanBuilder::build(
    const OctreeRaymarchTable* baseTable,
    const ProgressiveGpuRepresentationMetadata* baseMetadata,
    const OctreeRaymarchTable& targetTable,
    const ProgressiveVersion& targetVersion,
    const ProgressiveSourceIdentity& targetSourceIdentity,
    const ProgressiveGpuStreamingConfig& config, bool freshBase,
    ProgressiveGpuUploadPlan& out, std::string* diagnostic) {
    out = ProgressiveGpuUploadPlan{};
    out.targetVersion = targetVersion;
    out.targetSourceIdentity = targetSourceIdentity;
    out.abiVersion = ProgressiveGpuAbi::kAbiVersion;

    if (!validateConfig(config, diagnostic))
        return ProgressiveGpuStreamingStatus::InvalidPlan;
    if (targetVersion.isZero()) {
        setDiagnostic(diagnostic, "target version is zero");
        return ProgressiveGpuStreamingStatus::InvalidArgument;
    }
    if (!ProgressiveGpuAbi::validateTable(targetTable, config.maxNodes,
                                          config.maxRoots, diagnostic)) {
        out.fallbackReason = ProgressiveGpuPlanFallbackReason::InvalidTarget;
        return ProgressiveGpuStreamingStatus::InvalidPlan;
    }
    std::size_t nodeBytes = 0u;
    std::size_t rootBytes = 0u;
    if (!ProgressiveGpuAbi::checkedBytes(targetTable.nodes.size(),
                                         ProgressiveGpuAbi::kNodeBytes,
                                         &nodeBytes) ||
        !ProgressiveGpuAbi::checkedBytes(targetTable.layerRoots.size(),
                                         ProgressiveGpuAbi::kRootBytes,
                                         &rootBytes)) {
        setDiagnostic(diagnostic, "target byte size overflow");
        return ProgressiveGpuStreamingStatus::InvalidPlan;
    }
    out.nodeCount =
        static_cast<std::uint32_t>(targetTable.nodes.size());
    out.rootCount =
        static_cast<std::uint32_t>(targetTable.layerRoots.size());
    out.nodeBytes = static_cast<std::uint64_t>(nodeBytes);
    out.rootBytes = static_cast<std::uint64_t>(rootBytes);

    bool full = false;
    ProgressiveGpuPlanFallbackReason reason =
        ProgressiveGpuPlanFallbackReason::None;
    bool baseUsable = baseTable != nullptr &&
                      ProgressiveGpuAbi::validateTable(
                          *baseTable, config.maxNodes, config.maxRoots,
                          nullptr);
    if (baseUsable) {
        std::size_t baseNodeBytes = 0u;
        std::size_t baseRootBytes = 0u;
        baseUsable =
            ProgressiveGpuAbi::checkedBytes(baseTable->nodes.size(),
                                            ProgressiveGpuAbi::kNodeBytes,
                                            &baseNodeBytes) &&
            ProgressiveGpuAbi::checkedBytes(baseTable->layerRoots.size(),
                                            ProgressiveGpuAbi::kRootBytes,
                                            &baseRootBytes);
        if (baseUsable) {
            out.baseNodeCount =
                static_cast<std::uint32_t>(baseTable->nodes.size());
            out.baseRootCount =
                static_cast<std::uint32_t>(baseTable->layerRoots.size());
            out.baseNodeBytes = static_cast<std::uint64_t>(baseNodeBytes);
            out.baseRootBytes = static_cast<std::uint64_t>(baseRootBytes);
        }
    }

    if (freshBase) {
        full = true;
        reason = ProgressiveGpuPlanFallbackReason::FreshBase;
    } else if (!baseUsable) {
        full = true;
        reason = ProgressiveGpuPlanFallbackReason::InitialUpload;
    } else if (baseMetadata &&
               baseMetadata->abiVersion != ProgressiveGpuAbi::kAbiVersion) {
        full = true;
        reason = ProgressiveGpuPlanFallbackReason::StructuralChange;
    } else if (targetTable.nodes.size() < baseTable->nodes.size()) {
        // Logical truncation changes table length; byte-range operations alone
        // cannot publish a shorter representation atomically, so fall back to
        // a full replacement (old representation stays live until publish).
        full = true;
        reason = ProgressiveGpuPlanFallbackReason::NodeCountChanged;
    } else if (targetTable.layerRoots.size() <
               baseTable->layerRoots.size()) {
        full = true;
        reason = ProgressiveGpuPlanFallbackReason::RootCountChanged;
    }

    std::vector<ByteRange> nodeRanges;
    std::vector<ByteRange> rootRanges;
    if (!full) {
        const auto* baseNodes =
            reinterpret_cast<const std::uint8_t*>(baseTable->nodes.data());
        const auto* targetNodes =
            reinterpret_cast<const std::uint8_t*>(targetTable.nodes.data());
        for (std::size_t i = 0; i < targetTable.nodes.size(); ++i) {
            const std::uint64_t offset =
                static_cast<std::uint64_t>(i) * ProgressiveGpuAbi::kNodeBytes;
            const bool changed =
                i >= baseTable->nodes.size() ||
                std::memcmp(baseNodes + offset, targetNodes + offset,
                            ProgressiveGpuAbi::kNodeBytes) != 0;
            if (changed) {
                appendChangedRecord(nodeRanges, offset,
                                    ProgressiveGpuAbi::kNodeBytes,
                                    config.coalesceGapBytes);
            }
        }
        const auto* baseRoots =
            reinterpret_cast<const std::uint8_t*>(baseTable->layerRoots.data());
        const auto* targetRoots =
            reinterpret_cast<const std::uint8_t*>(
                targetTable.layerRoots.data());
        for (std::size_t i = 0; i < targetTable.layerRoots.size(); ++i) {
            const std::uint64_t offset =
                static_cast<std::uint64_t>(i) * ProgressiveGpuAbi::kRootBytes;
            const bool changed =
                i >= baseTable->layerRoots.size() ||
                std::memcmp(baseRoots + offset, targetRoots + offset,
                            ProgressiveGpuAbi::kRootBytes) != 0;
            if (changed) {
                appendChangedRecord(rootRanges, offset,
                                    ProgressiveGpuAbi::kRootBytes,
                                    config.coalesceGapBytes);
            }
        }
        if (!rangesValid(nodeRanges, true, out.nodeBytes, diagnostic) ||
            !rangesValid(rootRanges, false, out.rootBytes, diagnostic))
            return ProgressiveGpuStreamingStatus::InvalidPlan;
        const std::uint64_t changed =
            totalChangedBytes(nodeRanges) + totalChangedBytes(rootRanges);
        const std::uint64_t totalBytes = out.nodeBytes + out.rootBytes;
        if (nodeRanges.size() + rootRanges.size() >
            config.maxIncrementalRanges) {
            full = true;
            reason = ProgressiveGpuPlanFallbackReason::TooManyIncrementalRanges;
        } else if (totalBytes != 0u &&
                   static_cast<double>(changed) >=
                       static_cast<double>(totalBytes) *
                           config.fullReplacementByteFraction) {
            full = true;
            reason =
                ProgressiveGpuPlanFallbackReason::ChangedByteFractionThreshold;
        } else if (nodeRanges.empty() && rootRanges.empty()) {
            out.noOp = true;
            out.changedBytes = 0u;
            out.avoidedBytes = totalBytes;
            out.fallbackReason = ProgressiveGpuPlanFallbackReason::None;
            setDiagnostic(diagnostic, "table bytes unchanged");
            return ProgressiveGpuStreamingStatus::NoOp;
        }
    }

    if (full) {
        nodeRanges.clear();
        rootRanges.clear();
        out.fullReplacement = true;
        out.fallbackReason = reason;
        out.changedBytes = out.nodeBytes + out.rootBytes;
        out.avoidedBytes = 0u;
        out.nodeRangeCount = 1u;
        out.rootRangeCount = 1u;
        appendOperations({}, {}, targetTable, true, targetVersion,
                         targetSourceIdentity, out);
    } else {
        const std::uint64_t changed =
            totalChangedBytes(nodeRanges) + totalChangedBytes(rootRanges);
        out.changedBytes = changed;
        const std::uint64_t totalBytes = out.nodeBytes + out.rootBytes;
        out.avoidedBytes = totalBytes >= changed ? totalBytes - changed : 0u;
        appendOperations(nodeRanges, rootRanges, targetTable, false,
                         targetVersion, targetSourceIdentity, out);
    }
    if (!validatePlan(out, diagnostic)) return ProgressiveGpuStreamingStatus::InvalidPlan;
    return ProgressiveGpuStreamingStatus::Ok;
}

bool ProgressiveGpuUploadPlanBuilder::validatePlan(
    const ProgressiveGpuUploadPlan& plan, std::string* diagnostic) {
    if (plan.abiVersion != ProgressiveGpuAbi::kAbiVersion) {
        setDiagnostic(diagnostic, "plan ABI version mismatch");
        return false;
    }
    if (plan.targetVersion.isZero()) {
        setDiagnostic(diagnostic, "plan target version is zero");
        return false;
    }
    if (plan.noOp) {
        if (!plan.operations.empty() || plan.fullReplacement ||
            plan.changedBytes != 0u || plan.nodeCount == 0u ||
            plan.rootCount == 0u) {
            setDiagnostic(diagnostic, "invalid no-op plan shape");
            return false;
        }
        return true;
    }
    if (plan.operations.empty()) {
        setDiagnostic(diagnostic, "non-no-op plan has no operations");
        return false;
    }
    std::uint64_t nodeCursor = 0u;
    std::uint64_t rootCursor = 0u;
    std::uint32_t expectedIndex = 0u;
    std::uint64_t changed = 0u;
    std::uint32_t nodeRanges = 0u;
    std::uint32_t rootRanges = 0u;
    for (const ProgressiveGpuUploadOperation& op : plan.operations) {
        if (op.index != expectedIndex++) {
            setDiagnostic(diagnostic, "non-sequential plan operation index");
            return false;
        }
        if (op.targetVersion != plan.targetVersion ||
            op.targetSourceIdentity != plan.targetSourceIdentity) {
            setDiagnostic(diagnostic, "operation target identity mismatch");
            return false;
        }
        if (!op.validData() || op.size == 0u) {
            setDiagnostic(diagnostic, "operation data/size mismatch");
            return false;
        }
        const bool node = op.isNode();
        if (!node && !op.isRoot()) {
            setDiagnostic(diagnostic, "unknown operation kind");
            return false;
        }
        const std::uint64_t capacity = node ? plan.nodeBytes : plan.rootBytes;
        const std::uint64_t alignment =
            node ? ProgressiveGpuAbi::kNodeAlignment
                 : ProgressiveGpuAbi::kRootAlignment;
        if (op.requiredAlignment != alignment ||
            (op.offset % alignment) != 0u || (op.size % alignment) != 0u ||
            op.offset > capacity || op.size > capacity - op.offset) {
            setDiagnostic(diagnostic, "operation range/alignment invalid");
            return false;
        }
        std::uint64_t& cursor = node ? nodeCursor : rootCursor;
        if (op.offset < cursor) {
            setDiagnostic(diagnostic, "overlapping or unordered operations");
            return false;
        }
        cursor = op.offset + op.size;
        if (op.size > std::numeric_limits<std::uint64_t>::max() - changed) {
            setDiagnostic(diagnostic, "changed byte overflow");
            return false;
        }
        changed += op.size;
        if (node) ++nodeRanges;
        else ++rootRanges;
        if (plan.fullReplacement) {
            const auto expectedKind =
                node ? ProgressiveGpuUploadOperationKind::NodeFull
                     : ProgressiveGpuUploadOperationKind::RootFull;
            if (op.kind != expectedKind || op.offset != 0u ||
                op.size != capacity) {
                setDiagnostic(diagnostic, "invalid full replacement operation");
                return false;
            }
        } else {
            const auto expectedKind =
                node ? ProgressiveGpuUploadOperationKind::NodeRange
                     : ProgressiveGpuUploadOperationKind::RootRange;
            if (op.kind != expectedKind) {
                setDiagnostic(diagnostic, "invalid incremental operation kind");
                return false;
            }
        }
    }
    if (plan.fullReplacement) {
        if (plan.nodeRangeCount != 1u || plan.rootRangeCount != 1u ||
            plan.changedBytes != plan.nodeBytes + plan.rootBytes) {
            setDiagnostic(diagnostic, "full plan counters mismatch");
            return false;
        }
    } else if (changed != plan.changedBytes ||
               nodeRanges != plan.nodeRangeCount ||
               rootRanges != plan.rootRangeCount) {
        setDiagnostic(diagnostic, "incremental plan counters mismatch");
        return false;
    }
    return true;
}
