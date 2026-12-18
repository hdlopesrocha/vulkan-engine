#pragma once
// CPU-side SDF scene builder. It stores the CANONICAL GPU-layout structs
// (src/geometry/sdf/types/*GPU.hpp, GLSL twins in shaders/types/*GPU.glsl) directly, so
// the renderer uploads the vectors verbatim with no conversion step.
// CPU-only helpers (flame anchors/shapes, stats, config) stay separate; the
// per-container instance membership is derived from Instance::containerIdx.
// Independent from src/geometry/octree/Octree, from src/geometry/sdf/primitives/*DistanceFunction, and from
// src/render/gpu/ (no Vulkan headers here).
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/sdf/types/SdfContainer.hpp"
#include "src/geometry/sdf/types/SdfDefinition.hpp"
#include "src/geometry/sdf/types/SdfFlameAnchor.hpp"
#include "src/geometry/sdf/types/SdfFlameShape.hpp"
#include "src/geometry/sdf/types/SdfGlyphAtlas.hpp"
#include "src/geometry/sdf/types/SdfGlyphRecord.hpp"
#include "src/geometry/sdf/types/SdfGridCell.hpp"
#include "src/geometry/sdf/types/SdfInstance.hpp"
#include "src/geometry/sdf/types/SdfMaterial.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

namespace sdf_gpu {

class SdfScene {
public:
    // CPU-only scene inputs stay aliased for readability.
    using FlameAnchor = sdf_gpu::FlameAnchor;
    using FlameShape = sdf_gpu::FlameShape;

    uint32_t addDefinition(const SdfDefinition& d);
    uint32_t addMaterial(const SdfMaterial& m);
    // Per-unique-glyph atlas record. Must be added before any TextGlyph
    // instance that references it so computeInstanceBounds() sees the local
    // bounds, exactly like definitions/materials.
    uint32_t addGlyph(const SdfGlyphRecord& glyph);
    uint32_t addContainer(const glm::vec3& minp, const glm::vec3& maxp,
                          glm::uvec3 res = glm::uvec3(8u, 8u, 8u),
                          uint32_t flags = 0u);
    // Stores the instance and recomputes its world AABB immediately (the
    // definition/material/glyph must already exist for an exact bound).
    uint32_t addInstance(const SdfInstance& in);
    void clear();

    // Canonical GPU-layout vectors (uploaded verbatim).
    const std::vector<SdfDefinition>& definitions() const { return definitions_; }
    std::vector<SdfDefinition>& definitions() { return definitions_; }
    const std::vector<SdfMaterial>& materials() const { return materials_; }
    std::vector<SdfMaterial>& materials() { return materials_; }
    const std::vector<SdfGlyphRecord>& glyphs() const { return glyphs_; }
    std::vector<SdfGlyphRecord>& glyphs() { return glyphs_; }
    // Shared R16_UNORM glyph SDF atlas. A merged effect scene carries ONE
    // atlas; the text builder is the only producer, so at most one merge input
    // owns a non-null atlas (merge keeps the first one it sees).
    const std::shared_ptr<const SdfGlyphAtlas>& glyphAtlas() const { return glyphAtlas_; }
    void setGlyphAtlas(std::shared_ptr<const SdfGlyphAtlas> atlas) { glyphAtlas_ = std::move(atlas); }
    const std::vector<SdfInstance>& instances() const { return instances_; }
    std::vector<SdfInstance>& instances() { return instances_; }
    const std::vector<SdfContainer>& containers() const { return containers_; }
    std::vector<SdfContainer>& containers() { return containers_; }
    const std::vector<SdfGridCell>& cells() const { return cells_; }
    const std::vector<uint32_t>& indices() const { return indices_; }

    // Refreshes every instance AABB and rebuilds all container grids/cells
    // into the canonical vectors (also refreshes each container's cellStart).
    // Call once after mutating the scene (before upload); builders already
    // leave the scene consistent, so this is a cheap no-op for them.
    void rebuild();

    // Conservative world-space AABB for one instance (boundsMin/boundsMax are
    // recomputed by rebuild(); addInstance fills them once up front).
    BoundingBox computeInstanceBounds(const SdfInstance& in) const;

    // Merge two scenes into one (definitions/materials/containers/instances
    // concatenated with index remap). Lets independent emitters (lava fire,
    // smoke bombs, future effects) share one GPU upload and one march.
    static SdfScene merge(const SdfScene& a, const SdfScene& b);

    // Smoke-bomb scene: 1 Smoke-sphere definition (maximum radius), 1 gray
    // volumetric material, 1 static container, 1 instance. Growth, noise,
    // bullets and render tuning live in the smoke state buffer
    // (SmokeFragBullet), so this topology never rebuilds for widget tweaks.
    static SdfScene createSmokeBomb(const glm::vec3& center, float scale,
                                     float seed = 0.0f);

    // Fire scene from explicit anchors (tapered base-anchored flames,
    // container auto-fit, adaptive grid targeting ~6 m cells). Empty
    // anchors -> scene with no containers (renders nothing).
    static SdfScene createFireFromAnchors(const std::vector<FlameAnchor>& anchors,
                                          const FlameShape& shape);

    // Orientation for Y-up SDF instances (flames grow along local +Y):
    // shortest-arc rotation taking +Y to the surface normal `n`, expressed
    // as XYZ euler radians in the R = Rx * Ry * Rz convention used by
    // rotationFromEuler/sdfEulerMat. Lets flames stand perpendicular to the
    // lava surface that spawned them (overhangs included).
    static glm::vec3 eulerAlignYToNormal(const glm::vec3& n);

private:
    std::vector<SdfDefinition> definitions_;
    std::vector<SdfMaterial> materials_;
    std::vector<SdfGlyphRecord> glyphs_;
    std::shared_ptr<const SdfGlyphAtlas> glyphAtlas_;
    std::vector<SdfInstance> instances_;
    std::vector<SdfContainer> containers_;
    std::vector<SdfGridCell> cells_;
    std::vector<uint32_t> indices_;
};

} // namespace sdf_gpu
