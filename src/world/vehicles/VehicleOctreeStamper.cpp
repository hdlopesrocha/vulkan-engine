#include "src/world/vehicles/VehicleOctreeStamper.hpp"

#include <cmath>
#include <cstring>

#include <glm/gtc/matrix_transform.hpp>

#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"

namespace {

uint64_t mixHash(uint64_t hash, uint64_t value) {
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
    return hash;
}

uint64_t hashString(uint64_t hash, const std::string& text) {
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return mixHash(hash, 0xffu);
}

} // namespace

bool VehicleOctreeStamper::stamp(const VehicleAssembly& assembly, Octree& octree,
                                 const glm::vec3& rootMin, float rootLength,
                                 float scenePainterScale, float simplifierValue,
                                 const glm::mat4& placement, bool resetRoot,
                                 Stats* statsOut, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(rootLength) || rootLength <= 0.0f)
        return fail("vehicle octree root length must be positive");
    if (!std::isfinite(scenePainterScale) || scenePainterScale <= 0.0f)
        return fail("scene painter scale must be positive");

    Stats localStats;
    uint64_t hash = 1469598103934665603ull;
    hash = mixHash(hash, assembly.revision());

    if (resetRoot) {
        octree.setMin(rootMin);
        octree.setLength(rootLength);
        octree.reset();
        if (octree.root) {
            octree.root->setType(SpaceType::Empty);
            octree.root->setBrush(DISCARD_BRUSH_INDEX);
        }
    }

    Octree::OctreeNodeDataHandler updateHandler =
        [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler deleteHandler =
        [](const OctreeNodeData&) {};
    const Simplifier simplifier(simplifierValue);
    const AddSignedDistanceOperation addOperation;

    for (size_t index = 0; index < assembly.componentCount(); ++index) {
        const VehicleComponent* component = assembly.component(index);
        if (!component) continue;
        if (component->isGroup()) {
            ++localStats.skippedGroups;
            continue;
        }
        if (!assembly.effectiveVisible(index)) {
            ++localStats.skippedHidden;
            continue;
        }
        const VehicleMaterial* material =
            assembly.material(component->material);
        if (!material) {
            return fail("component '" + component->id +
                        "' references missing material '" +
                        component->material + "'");
        }
        const float tile = component->tile;
        auto sdf = component->geometry.buildSdf(tile * 0.5f, error);
        if (!sdf) return false;
        const glm::mat4 world = placement * assembly.worldMatrix(index);
        auto placed = VehicleGeometry::wrapMatrix(std::move(sdf), world);

        SimpleBrush painter(material->brushIndex(), material->hsv);
        const float uvScale =
            scenePainterScale * std::max(material->painterScale, 0.001f);
        TriplanarMappingPainter coordPainter{glm::vec2(uvScale)};
        octree.apply(addOperation, *placed, painter, coordPainter, tile,
                     simplifier, updateHandler, deleteHandler);
        ++localStats.stamped;
        hash = hashString(hash, component->id);
        hash = hashString(hash, component->material);
    }
    // Mix the effective world transforms into the hash deterministically.
    for (size_t index = 0; index < assembly.componentCount(); ++index) {
        if (!assembly.effectiveVisible(index)) continue;
        const glm::mat4 world = placement * assembly.worldMatrix(index);
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 3; ++row) {
                const float value = world[column][row];
                uint32_t bits = 0;
                static_assert(sizeof(bits) == sizeof(value));
                std::memcpy(&bits, &value, sizeof(bits));
                hash = mixHash(hash, bits);
            }
        }
    }
    localStats.hash = hash;
    if (statsOut) *statsOut = localStats;
    return true;
}
