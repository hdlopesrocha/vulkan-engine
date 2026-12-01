#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "../brushPainters/SimpleBrush.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"
#include "../textureCoordPainters/TriplanarMappingPainter.hpp"
#include "AttractorField.hpp"
#include "FoliageDistanceFunction.hpp"
#include "TreeGenerator.hpp"
#include "TreeParameters.hpp"
#include "TreeNode.hpp"

namespace tree {

// Owns one generated tree and turns its skeleton into octree geometry.
// Generation is pure CPU work; the scene loader runs it on the content build
// thread, never while the renderer is reading the tree.
class TreeHandler {
public:
    struct Segment {
        glm::vec3 start{0.0f};
        glm::vec3 end{0.0f};
        float     r1 = 0.0f;
        float     r2 = 0.0f;
        int       depth = 0;
    };

    TreeParameters params;
    TreeGenerator  generator;
    TreeGenerator::Stats stats;

    void generate() {
        generator.params = params;
        // Rebuild the crown from scratch: the seed and crown sliders must
        // produce a fresh attractor cloud on every regeneration.
        generator.field.clear();
        stats = generator.generate();
    }

    const std::vector<TreeNode>& nodes() const { return generator.nodes; }

    std::vector<Segment> segments() const {
        std::vector<Segment> out;
        out.reserve(generator.nodes.size());
        for (size_t i = 1; i < generator.nodes.size(); ++i) {
            const TreeNode& child = generator.nodes[i];
            if (child.parent < 0) continue;
            const TreeNode& parent = generator.nodes[static_cast<size_t>(child.parent)];
            out.push_back({parent.position, child.position,
                           parent.radius, child.radius, child.depth});
        }
        return out;
    }

    // Stamp every branch as a tapered capsule, then add the foliage volumes.
    // One octree apply per primitive keeps each query local to that branch's
    // bounding sphere; a single union would evaluate the whole tree at every
    // voxel.
    void applyToOctree(Octree& octree,
                       Octree::OctreeNodeDataHandler& updateHandler,
                       Octree::OctreeNodeDataHandler& deleteHandler,
                       const Transformation& model,
                       int materialIndex,
                       const Simplifier& simplifier) const {
        const float minSize = std::max(0.01f, params.meshMinSize);
        // Keep knife-thin tips representable at coarse leaf sizes: a branch
        // thinner than ~half a leaf can fall between SDF corner samples and
        // visually disconnect. This only raises radii, never lowers them.
        const float maxScale = std::max(
            {std::abs(model.scale.x), std::abs(model.scale.y),
             std::abs(model.scale.z), 1e-4f});
        const float radiusFloor = (minSize * 0.5f) / maxScale;
        for (const Segment& seg : segments()) {
            if (glm::dot(seg.end - seg.start, seg.end - seg.start) <= 1e-10f) continue;
            TaperedCapsuleDistanceFunction function(
                seg.start, seg.end, std::max(seg.r1, radiusFloor),
                std::max(seg.r2, radiusFloor), model, 0.0f);
            octree.apply(AddSignedDistanceOperation(), function,
                         SimpleBrush(materialIndex), TriplanarMappingPainter(),
                         minSize, simplifier, updateHandler, deleteHandler);
        }

        if (!params.foliage.enabled) return;
        for (const FoliageCluster& cluster : generator.foliage) {
            FoliageDistanceFunction function(
                cluster.center, cluster.axisX, cluster.axisY, cluster.axisZ,
                cluster.halfX, cluster.halfY, cluster.halfZ,
                params.foliage, model, 0.0f);
            SimpleBrush foliageBrush(
                params.foliage.materialIndex,
                foliageTint(params.foliage, cluster.tint));
            octree.apply(AddSignedDistanceOperation(), function, foliageBrush,
                         TriplanarMappingPainter(), minSize, simplifier,
                         updateHandler, deleteHandler);
        }
    }

private:
    // The engine applies a per-node HSV tint to the shaded material color
    // (hue rotation in degrees, saturation and value multipliers around
    // 0.5 = identity). Convert the requested foliage RGB into that delta
    // relative to the average color of the green grass material.
    static glm::vec3 foliageTint(const FoliageParameters& f, float noiseT) {
        // noiseT is 0..1 from the placement noise. Variation 0 must use the
        // primary color only (the editor documents it that way).
        const float blend = glm::clamp(noiseT * f.colorVariation, 0.0f, 1.0f);
        const glm::vec3 rgb = glm::mix(f.primaryColor, f.secondaryColor, blend);
        const glm::vec3 hsv = rgbToHsv(rgb);
        // Grass_001's average albedo is a yellow-green (H≈72, S≈0.59,
        // V≈0.41). Tint relative to that so a green primary becomes a
        // saturated green instead of an olive brown.
        float hueDelta = hsv.x - 72.0f;
        if (hueDelta > 180.0f) hueDelta -= 360.0f;
        if (hueDelta < -180.0f) hueDelta += 360.0f;
        const float sat = glm::clamp(0.5f * (hsv.y / 0.59f), 0.15f, 1.5f);
        const float val = glm::clamp(0.5f * (hsv.z / 0.41f), 0.15f, 1.5f);
        return glm::vec3(hueDelta, sat, val);
    }

    static glm::vec3 rgbToHsv(const glm::vec3& rgb) {
        const float cmax = std::max({rgb.r, rgb.g, rgb.b});
        const float cmin = std::min({rgb.r, rgb.g, rgb.b});
        const float delta = cmax - cmin;
        float h = 0.0f;
        if (delta > 1e-4f) {
            if (cmax == rgb.r) h = 60.0f * std::fmod((rgb.g - rgb.b) / delta, 6.0f);
            else if (cmax == rgb.g) h = 60.0f * ((rgb.b - rgb.r) / delta + 2.0f);
            else h = 60.0f * ((rgb.r - rgb.g) / delta + 4.0f);
            if (h < 0.0f) h += 360.0f;
        }
        const float s = cmax <= 0.0f ? 0.0f : delta / cmax;
        return glm::vec3(h, s, cmax);
    }
};

} // namespace tree
