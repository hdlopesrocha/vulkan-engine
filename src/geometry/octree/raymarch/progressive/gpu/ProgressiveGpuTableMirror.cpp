#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuTableMirror.hpp"

#include <cstring>
#include <limits>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"

namespace {

void setDiagnostic(std::string* diagnostic, const char* message) {
    if (diagnostic) *diagnostic = message ? message : "";
}

bool checkedRange(std::uint64_t offset, std::uint64_t size,
                  std::uint64_t capacity, std::uint64_t alignment,
                  std::string* diagnostic) {
    if (alignment == 0u || (offset % alignment) != 0u ||
        (size % alignment) != 0u) {
        setDiagnostic(diagnostic, "unaligned upload range");
        return false;
    }
    if (size == 0u) {
        setDiagnostic(diagnostic, "empty upload range");
        return false;
    }
    if (offset > capacity || size > capacity - offset) {
        setDiagnostic(diagnostic, "upload range outside target buffer");
        return false;
    }
    return true;
}

}  // namespace

void ProgressiveGpuTableMirror::clear() {
    table_.clear();
    table_.version = 0u;
    initialized_ = false;
}

bool ProgressiveGpuTableMirror::initialize(
    const OctreeRaymarchTable* baseTable, const ProgressiveGpuUploadPlan& plan,
    const OctreeRaymarchTable& targetTable, std::string* diagnostic) {
    clear();
    if (plan.noOp) {
        if (!baseTable) {
            setDiagnostic(diagnostic, "no-op plan without base table");
            return false;
        }
        table_ = *baseTable;
    } else if (plan.fullReplacement) {
        table_.nodes.assign(plan.nodeCount, OctreeRaymarchNode{});
        table_.layerRoots.assign(plan.rootCount, OctreeRaymarchRoot{});
    } else {
        if (!baseTable || baseTable->nodes.size() != plan.baseNodeCount ||
            baseTable->layerRoots.size() != plan.baseRootCount) {
            setDiagnostic(diagnostic, "incremental mirror base shape mismatch");
            return false;
        }
        table_ = *baseTable;
        // Capacity growth/truncation still transfers only changed ranges: new
        // tail records are all covered by plan operations, removed tail
        // records are simply dropped from the logical mirror.
        table_.nodes.resize(plan.nodeCount);
        table_.layerRoots.resize(plan.rootCount);
    }
    // Host-only provenance metadata is not part of the GPU payload; copy it
    // from the authoritative target so parity checks cover the complete table
    // contract after node/root bytes reconstruct through operations.
    table_.layerProceduralBrushes = targetTable.layerProceduralBrushes;
    table_.layerBrushIndices = targetTable.layerBrushIndices;
    table_.activeProceduralBrushes = targetTable.activeProceduralBrushes;
    table_.activeBrushIndices = targetTable.activeBrushIndices;
    table_.incrementalSafe = targetTable.incrementalSafe;
    table_.layerSignature = targetTable.layerSignature;
    table_.version = targetTable.version;
    initialized_ = true;

    std::size_t nodeBytes = 0;
    std::size_t rootBytes = 0;
    if (!ProgressiveGpuAbi::checkedBytes(table_.nodes.size(),
                                         ProgressiveGpuAbi::kNodeBytes,
                                         &nodeBytes) ||
        !ProgressiveGpuAbi::checkedBytes(table_.layerRoots.size(),
                                          ProgressiveGpuAbi::kRootBytes,
                                          &rootBytes) ||
        nodeBytes != plan.nodeBytes || rootBytes != plan.rootBytes) {
        clear();
        setDiagnostic(diagnostic, "mirror shape does not match plan ABI bytes");
        return false;
    }
    return true;
}

bool ProgressiveGpuTableMirror::applyByteRange(
    bool nodeBuffer, std::uint64_t offset, std::uint64_t size,
    const std::vector<std::uint8_t>& bytes, std::string* diagnostic) {
    if (!initialized_) {
        setDiagnostic(diagnostic, "mirror not initialized");
        return false;
    }
    if (bytes.size() != size) {
        setDiagnostic(diagnostic, "upload operation payload size mismatch");
        return false;
    }
    const std::uint64_t capacity =
        nodeBuffer
            ? static_cast<std::uint64_t>(table_.nodes.size()) *
                  ProgressiveGpuAbi::kNodeBytes
            : static_cast<std::uint64_t>(table_.layerRoots.size()) *
                  ProgressiveGpuAbi::kRootBytes;
    if (!checkedRange(offset, size, capacity,
                      nodeBuffer ? ProgressiveGpuAbi::kNodeAlignment
                                 : ProgressiveGpuAbi::kRootAlignment,
                      diagnostic))
        return false;
    if (nodeBuffer) {
        auto* destination =
            reinterpret_cast<std::uint8_t*>(table_.nodes.data()) + offset;
        std::memcpy(destination, bytes.data(), static_cast<std::size_t>(size));
    } else {
        auto* destination = reinterpret_cast<std::uint8_t*>(
                                table_.layerRoots.data()) +
                            offset;
        std::memcpy(destination, bytes.data(), static_cast<std::size_t>(size));
    }
    return true;
}

bool ProgressiveGpuTableMirror::applyOperations(
    const std::vector<ProgressiveGpuUploadOperation>& operations,
    std::string* diagnostic) {
    if (!initialized_) {
        setDiagnostic(diagnostic, "mirror not initialized");
        return false;
    }
    OctreeRaymarchTable backup = table_;
    for (const ProgressiveGpuUploadOperation& op : operations) {
        if (!op.validData()) {
            table_ = std::move(backup);
            setDiagnostic(diagnostic, "upload operation lacks owned payload");
            return false;
        }
        if (op.requiredAlignment !=
            (op.isNode() ? ProgressiveGpuAbi::kNodeAlignment
                         : ProgressiveGpuAbi::kRootAlignment)) {
            table_ = std::move(backup);
            setDiagnostic(diagnostic, "upload operation alignment mismatch");
            return false;
        }
        if (!op.isNode() && !op.isRoot()) {
            table_ = std::move(backup);
            setDiagnostic(diagnostic, "unknown upload operation kind");
            return false;
        }
        if (!applyByteRange(op.isNode(), op.offset, op.size, *op.data,
                            diagnostic)) {
            table_ = std::move(backup);
            return false;
        }
    }
    return true;
}

bool ProgressiveGpuTableMirror::exactMatches(
    const OctreeRaymarchTable& target) const {
    if (!initialized_) return false;
    if (table_.nodes.size() != target.nodes.size() ||
        table_.layerRoots.size() != target.layerRoots.size())
        return false;
    if (!table_.nodes.empty() &&
        std::memcmp(table_.nodes.data(), target.nodes.data(),
                    table_.nodes.size() * ProgressiveGpuAbi::kNodeBytes) != 0)
        return false;
    if (!table_.layerRoots.empty() &&
        std::memcmp(table_.layerRoots.data(), target.layerRoots.data(),
                    table_.layerRoots.size() *
                        ProgressiveGpuAbi::kRootBytes) != 0)
        return false;
    return true;
}

bool ProgressiveGpuTableMirror::semanticMatches(
    const OctreeRaymarchTable& target) const {
    if (!exactMatches(target)) return false;
    const ProgressiveTableParityResult parity =
        ProgressiveTableParity::compare(table_, target);
    return parity.equal;
}
