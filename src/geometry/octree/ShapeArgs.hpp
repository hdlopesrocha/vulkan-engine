#pragma once

#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/BrushPainter.hpp"
#include "src/core/math/TextureCoordPainter.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/SignedDistanceOperation.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/OctreeNodeData.hpp"
#include <cstdint>
#include <functional>
#include <vector>
#include <mutex>
#include <memory>

#include "src/core/math/geometry/BoundingCube.hpp"

class HeightFieldSurface;
class OctreeTransaction;
struct OctreeRefinementControl;

struct ShapeArgs {
    const SignedDistanceOperation * operation;
    const SignedDistanceFunction &function;
    const BrushPainter &painter;
    const TextureCoordPainter &coordPainter;
    const Simplifier &simplifier;
    float minSize;

    // Shape-cache lattice, set by Octree::apply after expand(). Corners and
    // centers of this apply's leaf cubes sit at cacheOrigin + n*cacheSpacing;
    // queries off that lattice (stored finer nodes from an earlier apply)
    // take the cache's float-keyed fallback. cacheSpacing == 0 disables the
    // lattice fast path; cacheGeneration is the apply's tag for recycled
    // thread contexts (0 = no apply, see ShapeSdfCache).
    glm::vec3 cacheOrigin{0.0f};
    float cacheSpacing{0.0f};
    uint32_t cacheGeneration{0};

    // Non-null when `function` exposes a per-(x,z) heightfield sample (an
    // infinite heightmap, possibly clipped by a composed intersection). The
    // octree then caches the surface column instead of the full 3D point; see
    // ShapeSdfCache.
    const HeightFieldSurface * heightField = nullptr;

    // Optional per-apply memory-budget refinement control: shared allowance
    // for new node allocations, cancellation flag and reduced-detail flag.
    OctreeRefinementControl * refinement = nullptr;
    // When true, worker thread-local shape caches release retained peak
    // capacity after this apply (pressure trimming).
    bool trimShapeCache = false;

    // Internal Octree::apply mutation collector. Invoked only for nodes whose
    // stored state/topology actually changed; Octree dispatches the collected
    // cubes after releasing treeMutex (or transaction commit).
    std::function<void(const BoundingCube&)> onNodeMutated;

    // Non-null while apply() runs inside an active OctreeTransaction. Shape
    // calls its mutation-boundary helpers before first writes/detaches.
    OctreeTransaction* transaction = nullptr;

    ShapeArgs(
        const SignedDistanceOperation &operation,
        const SignedDistanceFunction &function,
        const BrushPainter &painter,
        const TextureCoordPainter &coordPainter,
        const Simplifier &simplifier,
        float minSize
    );
};
