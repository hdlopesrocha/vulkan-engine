#pragma once

#include <cstdint>

#include "src/render/scene/ChunkMeshProfileStatus.hpp"

struct ChunkMeshProfile {
    uint32_t chunkId = 0;
    int32_t layer = 0;
    uint8_t lod = 0;
    ChunkMeshProfileStatus status = ChunkMeshProfileStatus::Failed;
    uint32_t crossEdgeCount = 0;
    uint32_t maxSegmentsPerCrossEdge = 1;
    uint32_t vertexCapacity = 0; // dense surface-node slot span reserved
    uint32_t indexCapacity = 0;  // cross-edge topology bound reserved
    uint32_t vertexCount = 0;    // distinct vertex payloads actually written
    uint32_t vertexExtent = 0;   // highest referenced slot + 1 (published span)
    uint32_t indexCount = 0;     // indices actually written
    uint32_t indexOverflow = 0;  // triangles rejected by the index span
    uint32_t vertexOverflow = 0; // triangles rejected by the vertex span
    uint32_t invalidSlots = 0;   // corners with no host-assigned slot
    uint32_t attempts = 1;       // geometry dispatches submitted
    bool grew = false;           // span released and re-reserved larger

    static constexpr uint32_t kVertexStrideBytes = 64; // src/core/math/geometry/Vertex
    static constexpr uint32_t kIndexStrideBytes = 4;

    static const char* statusName(ChunkMeshProfileStatus value) {
        switch (value) {
            case ChunkMeshProfileStatus::Built: return "built";
            case ChunkMeshProfileStatus::Empty: return "empty";
            case ChunkMeshProfileStatus::Failed: return "failed";
        }
        return "failed";
    }
    const char* statusName() const { return statusName(status); }

    bool hasGeometry() const {
        return status == ChunkMeshProfileStatus::Built && vertexCount > 0 && indexCount > 0;
    }
    bool overflowed() const {
        return grew || indexOverflow != 0 || vertexOverflow != 0 || invalidSlots != 0;
    }

    static double percent(uint64_t used, uint64_t capacity) {
        return capacity != 0 ? 100.0 * static_cast<double>(used) /
                                   static_cast<double>(capacity)
                             : 0.0;
    }

    // Byte-weighted combined utilization: one reserved vertex slot is 64 B,
    // one reserved index is 4 B. Using the byte ratio (not the average of the
    // two percentages) keeps the metric comparable to the pool footprint.
    static double combinedUtilization(uint64_t vertices, uint64_t indices,
                                      uint64_t vertexCapacity, uint64_t indexCapacity) {
        const uint64_t used = vertices * kVertexStrideBytes + indices * kIndexStrideBytes;
        const uint64_t capacity = vertexCapacity * kVertexStrideBytes +
                                  indexCapacity * kIndexStrideBytes;
        return percent(used, capacity);
    }

    // Independent vertex/index utilization.
    double vertexUtilization() const { return percent(vertexCount, vertexCapacity); }
    double indexUtilization() const { return percent(indexCount, indexCapacity); }
    double combinedUtilization() const {
        return combinedUtilization(vertexCount, indexCount, vertexCapacity, indexCapacity);
    }
};
