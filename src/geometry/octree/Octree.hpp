#pragma once
#include "src/geometry/octree/ThreadPool.hpp"
#include "src/geometry/octree/OctreeThreadContext.hpp"
#include "src/geometry/octree/OctreeNodeFrame.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNodePayloadPoolStats.hpp"
#include <functional>
#include "src/geometry/octree/NodeID.hpp"
#include "src/geometry/octree/ShapeArgs.hpp"
#include <shared_mutex>
#include "src/core/math/geometry/BoundingCube.hpp"
#include <cstdint>

class Ray;



class Octree: public BoundingCube {
    public:
    // Published chunk metadata lives in src/render/scene/LodMesh.hpp (struct LoDMesh).

    float chunkSize;

    OctreeNode * root;
    typedef unsigned int uint;

    using OctreeNodeDataHandler = std::function<void(const OctreeNodeData&)>;
    using IterateHandler = std::function<bool(const Octree&, OctreeNodeData&)>;
    using IterateOrderHandler = std::function<void(const Octree&, OctreeNodeData&, uint8_t[8])>;
    using IterateThreadedHandler = std::function<bool(const Octree&, OctreeNodeData&)>;

    OctreeAllocator * allocator;
    ThreadPool threadPool = ThreadPool(std::thread::hardware_concurrency());
    // Read/write guard for tree structure + node data. iterate* take a shared
    // (read) lock; apply takes a unique (write) lock so traversal threads never
    // walk nodes that a concurrent brush/mesh op is mutating.
    mutable std::shared_mutex treeMutex;

    Octree(const BoundingCube &minCube, float chunkSize);
    Octree();
    ~Octree();

    void expand(const ShapeArgs &args);
    void apply(
        const SignedDistanceOperation &operation, 
        const SignedDistanceFunction &function, 
        const BrushPainter &painter, 
        const TextureCoordPainter &coordPainter,
        float minSize, 
        const Simplifier &simplifier, 
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler
    );
    void reset();
    OctreeNodePayloadPoolStats payloadPoolStats() const {
        return allocator ? allocator->payloadPoolStats()
                         : OctreeNodePayloadPoolStats{};
    }
    void shape(
        NodeOperationResult &r,
        OctreeNodeFrame frame, 
        const ShapeArgs &args, 
        OctreeThreadContext * threadContext,
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler
    );
    bool intersect(const Ray& ray, glm::vec3& outPos) const;
    float getSdfAt(const glm::vec3 &pos) const;
    // Value + unnormalized trilinear gradient from the same node cell used by
    // getSdfAt(). Returns false outside the root cube, on missing nodes or
    // non-finite fields/degenerate gradients. Used by CPU surface-mapping
    // chart/seed preprocessing (the GPU raymarcher uses the matching
    // rmTrilinearSdf/sdfCellNormal helpers).
    bool getSdfAndGradient(const glm::vec3 &pos, float &value, glm::vec3 &gradient) const;

    // Triangle topology (the adaptive walker) no longer lives here: it moved to
    // OctreeTriangleTessellator (src/geometry/octree/OctreeTriangleTessellator.hpp) — the
    // GPU port is src/geometry/procedural/OctreeTopologyCompute + OctreeTriangles.comp, and
    // this class owns only the SDF/octree data itself.

    // HeightRootToChunk(N): how many LoD levels a chunk can hold above its
    // tessellation frontier before reaching the chunk-size boundary, i.e.
    // floor(log2(chunkSize / minSize)) - N. >= 0 means a cell at LoD N is
    // valid: its ladder (levels 0..N) fits inside its own size band.
    // Negative means the frontier sits deeper than the chunk can represent.
    int heightRootToChunk(int lod, float minSize) const;

    bool isChunkNode(float nodeLength) const;
    bool isThreadNode(float nodeLength, float minSize, int threadSize) const;
private:
    void buildShapeSDF(const ShapeArgs &args, OctreeNodeFrame &frame, NodeOperationResult &r, NodeOperationResult children[8], OctreeThreadContext * threadContext, bool leafPass) const;
    void buildResultSDF(const bool isLeaf,const ShapeArgs &args, OctreeNodeFrame &frame, NodeOperationResult &r, NodeOperationResult children[8]) const;
    float evaluateSDF(const ShapeArgs &args, OctreeThreadContext * threadContext, glm::vec3 p) const;
    // Fills the per-apply lattice fields of args (see ShapeArgs/ShapeSdfCache).
    void configureShapeCache(ShapeArgs &args) const;
    void shapeChildren(
        const OctreeNodeFrame &frame, 
        const ShapeArgs &args, 
        OctreeThreadContext * threadContext, 
        NodeOperationResult childResult[8],
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler
    );
};


// Simplifier is declared in Simplifier.hpp
