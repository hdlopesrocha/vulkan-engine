#include "src/world/vehicles/VehicleOctreeStamper.hpp"

#include <algorithm>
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
#include "src/world/vehicles/VehicleAdaptiveDetail.hpp"
#include "src/world/vehicles/VehicleStampCache.hpp"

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

uint64_t hashFloat(uint64_t hash, float value) {
    uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    return mixHash(hash, bits);
}

} // namespace

bool VehicleOctreeStamper::stamp(const VehicleAssembly& assembly, Octree& octree,
                                 const glm::vec3& rootMin, float rootLength,
                                 float scenePainterScale, float simplifierValue,
                                 const glm::mat4& placement, bool resetRoot,
                                 Stats* statsOut, std::string* error,
                                 const Options* optionsPtr) {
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

    const Options options = optionsPtr ? *optionsPtr : Options{};
    const size_t materialCount = assembly.materials().size();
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
        const float tile = options.adaptive
            ? options.adaptive->effectiveTile(*component,
                                               &localStats.adaptiveAdjusted)
            : component->tile;
        const float bias = tile * 0.5f;
        std::shared_ptr<const SignedDistanceFunction> cachedField;
        std::unique_ptr<SignedDistanceFunction> ownedField;
        if (options.cache) {
            cachedField = options.cache->acquire(component->geometry, bias, error);
            if (!cachedField) return false;
        } else {
            ownedField = component->geometry.buildSdf(bias, error);
            if (!ownedField) return false;
        }
        const glm::mat4 world = placement * assembly.worldMatrix(index);
        auto placed = cachedField
            ? VehicleGeometry::wrapMatrixRef(*cachedField, world)
            : VehicleGeometry::wrapMatrix(std::move(ownedField), world);

        int brush = material->brushIndex();
        glm::vec3 brushHsv = material->hsv;
        if (options.materialSlotBase >= 0) {
            size_t materialIndex = 0;
            bool found = false;
            for (size_t m = 0; m < materialCount; ++m) {
                if (assembly.materials()[m].name == material->name) {
                    materialIndex = m;
                    found = true;
                    break;
                }
            }
            if (!found)
                return fail("material '" + material->name +
                            "' index missing in assembly");
            if (options.materialSlots &&
                materialIndex < options.materialSlots->size()) {
                brush = (*options.materialSlots)[materialIndex];
            } else {
                brush = options.materialSlotBase +
                        static_cast<int>(materialIndex);
            }
            brushHsv = glm::vec3(0.0f, 0.5f, 0.5f);
        }
        SimpleBrush painter(brush, brushHsv);
        const float uvScale =
            scenePainterScale * std::max(material->painterScale, 0.001f);
        TriplanarMappingPainter coordPainter{glm::vec2(uvScale)};
        octree.apply(addOperation, *placed, painter, coordPainter, tile,
                     simplifier, updateHandler, deleteHandler);
        ++localStats.stamped;
        hash = hashString(hash, component->id);
        hash = hashString(hash, component->material);
        hash = hashFloat(hash, tile);
    }
    // Mix the material appearance values and effective world transforms into
    // the deterministic hash so material edits invalidate cached derivations.
    for (const VehicleMaterial& material : assembly.materials()) {
        hash = hashString(hash, material.name);
        hash = hashFloat(hash, material.albedo.x);
        hash = hashFloat(hash, material.albedo.y);
        hash = hashFloat(hash, material.albedo.z);
        hash = hashFloat(hash, material.roughness);
        hash = hashFloat(hash, material.metallic);
        hash = hashFloat(hash, material.clearcoat);
        hash = hashFloat(hash, material.clearcoatRoughness);
        hash = hashFloat(hash, material.ior);
        hash = hashFloat(hash, material.transmission);
        hash = hashFloat(hash, material.thickness);
        hash = hashFloat(hash, material.microVariation);
        hash = hashFloat(hash, material.emissionIntensity);
    }
    for (size_t index = 0; index < assembly.componentCount(); ++index) {
        if (!assembly.effectiveVisible(index)) continue;
        const glm::mat4 world = placement * assembly.worldMatrix(index);
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 3; ++row) {
                const float value = world[column][row];
                hash = hashFloat(hash, value);
            }
        }
    }
    localStats.hash = hash;
    if (statsOut) *statsOut = localStats;
    return true;
}
