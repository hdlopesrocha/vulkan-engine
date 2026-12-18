// Desert plant system CPU test: Fibonacci helpers, catalogue metadata,
// deterministic cactus/agave/yucca/sunflower generation and the shared
// whole-plant capsule geometry packaging.
//
// Build/run: scripts/test_plants.sh

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/world/plants/Fibonacci.hpp"
#include "src/world/plants/PlantFamily.hpp"
#include "src/world/plants/PlantGenerator.hpp"
#include "src/world/plants/PlantInfo.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/scenes/Scene.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void near(float a, float b, float tolerance, const char* what) {
    check(std::fabs(a - b) <= tolerance, what);
}

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void testFibonacci() {
    near(plantbiome::kGoldenAngleRadians, 2.39996323f, 1.0e-6f,
         "golden angle constant matches 2*pi*(1 - 1/phi)");
    near(plantbiome::kGoldenRatio, 1.61803399f, 1.0e-6f,
         "golden ratio constant");
    near(plantbiome::phyllotaxisAngle(0), 0.0f, 1.0e-6f,
         "first phyllotaxis angle is zero");
    near(plantbiome::phyllotaxisAngle(3),
         3.0f * plantbiome::kGoldenAngleRadians, 1.0e-5f,
         "phyllotaxis angle grows by the golden angle");

    // Disc points fill the unit disc with increasing radius and distinct
    // golden-angle directions.
    constexpr size_t kCount = 21;
    float previousRadius = -1.0f;
    bool allInside = true;
    bool allDistinct = true;
    for (size_t i = 0; i < kCount; ++i) {
        const glm::vec2 p = plantbiome::fibonacciDisc(i, kCount);
        const float radius = glm::length(p);
        const float expected = std::sqrt((static_cast<float>(i) + 0.5f) /
                                         static_cast<float>(kCount));
        near(radius, expected, 1.0e-5f, "fibonacci disc radius matches sqrt((i+0.5)/N)");
        if (radius < previousRadius - 1.0e-6f) allInside = false;
        previousRadius = radius;
        if (radius > 1.0f + 1.0e-5f) allInside = false;
        const float angle = std::atan2(p.y, p.x);
        float expectedAngle = std::fmod(
            static_cast<float>(i) * plantbiome::kGoldenAngleRadians,
            plantbiome::kTwoPi);
        if (expectedAngle > 3.14159265f) expectedAngle -= plantbiome::kTwoPi;
        near(angle, expectedAngle, 1.0e-4f, "fibonacci disc angle follows the golden angle");
        for (size_t j = 0; j < i; ++j) {
            if (glm::length(p - plantbiome::fibonacciDisc(j, kCount)) <
                1.0e-3f) {
                allDistinct = false;
            }
        }
    }
    check(allInside, "fibonacci disc stays inside the unit disc and grows monotonically");
    check(allDistinct, "fibonacci disc points do not coincide");
    check(glm::length(plantbiome::fibonacciDisc(0, 0)) == 0.0f,
          "empty fibonacci disc falls back to the origin");

    bool sphereUnit = true;
    for (size_t i = 0; i < 32; ++i) {
        const glm::vec3 p = plantbiome::fibonacciSphere(i, 32);
        if (std::fabs(glm::length(p) - 1.0f) > 1.0e-5f) sphereUnit = false;
    }
    check(sphereUnit, "fibonacci sphere points lie on the unit sphere");
}

void testCatalogue() {
    check(plantbiome::kPlantFamilyCount == 4,
          "four desert plant families are catalogued");
    check(plantbiome::kPlantGenerations == 2,
          "two desert plant generations are catalogued");
    check(static_cast<size_t>(LAYER_PLANTS_LAST - Layer::Id(LAYER_PLANTS) + 1) ==
              plantbiome::kPlantFamilyCount * plantbiome::kPlantGenerations,
          "scene plant layer range matches the plant catalogue");
    check(isPlantLayer(plantLayerId(0, 0)) &&
              isPlantLayer(plantLayerId(3, 1)) &&
              !isPlantLayer(LAYER_TREES) && !isPlantLayer(LAYER_OPAQUE),
          "plant layer ids are distinct from tree/base layer ids");
    check(plantFamilyOfLayer(plantLayerId(2, 1)) == 2 &&
              plantGenerationOfLayer(plantLayerId(2, 1)) == 1,
          "plant layer id decodes back to family/generation");

    bool namesDistinct = true;
    std::vector<std::string> names;
    for (size_t family = 0; family < plantbiome::kPlantFamilyCount; ++family) {
        const auto familyId = static_cast<plantbiome::PlantFamily>(family);
        check(std::string(plantbiome::familyName(familyId)) != "?",
              "plant family has a display name");
        for (size_t generation = 0; generation < plantbiome::kPlantGenerations;
             ++generation) {
            const plantbiome::PlantInfo info =
                plantbiome::plantInfo(familyId, generation);
            check(info.patternCount > 0, "plant has a Fibonacci pattern count");
            check(info.worldHeight > 0.0f, "plant world height is positive");
            check(info.materialIndex == 82,
                  "plant uses the authored organic material");
            const char* name = plantbiome::layerName(familyId, generation);
            for (const std::string& existing : names) {
                if (existing == name) namesDistinct = false;
            }
            names.push_back(name);
            check(plantbiome::plantLayerIndexForName(name) ==
                      static_cast<int>(family * plantbiome::kPlantGenerations +
                                       generation),
                  "plant layer name resolves to its slot index");
            const std::string genName = plantbiome::generationName(familyId,
                                                                   generation);
            check(genName == (generation == 0 ? "Young" : "Mature"),
                  "plant generation display name");
        }
        const plantbiome::PlantInfo young =
            plantbiome::plantInfo(familyId, 0);
        const plantbiome::PlantInfo mature =
            plantbiome::plantInfo(familyId, 1);
        check(mature.worldHeight > young.worldHeight,
              "mature plant is taller than the young variant");
        check(mature.patternCount > young.patternCount,
              "mature plant has more Fibonacci pattern elements");
        check(young.patternName && young.patternName[0] != '\0',
              "plant has a named Fibonacci pattern");
    }
    check(namesDistinct, "plant layer names are unique");
    check(plantbiome::plantLayerIndexForName("not a plant") == -1,
          "unknown plant layer name resolves to -1");
}

void testGeneration(plantbiome::PlantFamily family) {
    for (size_t generation = 0; generation < plantbiome::kPlantGenerations;
         ++generation) {
        const plantbiome::PlantInfo info =
            plantbiome::plantInfo(family, generation);
        const uint32_t seed = 1234u + static_cast<uint32_t>(family) * 97u +
                              static_cast<uint32_t>(generation) * 13u;
        tree::TreeHandler first;
        plantbiome::generatePlant(family, generation, seed, first);
        tree::TreeHandler second;
        plantbiome::generatePlant(family, generation, seed, second);
        check(first.generator.nodes.size() > 1,
              "plant generates skeleton nodes");
        check(first.stats.segments > 0, "plant reports capsule segments");
        check(first.stats.nodes ==
                  static_cast<int>(first.generator.nodes.size()),
              "plant node stat matches the node count");
        check(first.generator.nodes.size() == second.generator.nodes.size() &&
                  first.generator.foliage.size() ==
                      second.generator.foliage.size(),
              "plant generation is deterministic in size");
        bool sameNodes = true;
        for (size_t i = 0; i < first.generator.nodes.size() &&
                           i < second.generator.nodes.size();
             ++i) {
            if (first.generator.nodes[i].position !=
                    second.generator.nodes[i].position ||
                first.generator.nodes[i].radius !=
                    second.generator.nodes[i].radius ||
                first.generator.nodes[i].parent !=
                    second.generator.nodes[i].parent) {
                sameNodes = false;
            }
        }
        check(sameNodes, "plant skeleton is bit-deterministic for a seed");

        bool finite = true;
        int roots = 0;
        int segments = 0;
        for (const tree::TreeNode& node : first.generator.nodes) {
            if (!finiteVec(node.position) || !std::isfinite(node.radius)) {
                finite = false;
            }
            if (node.parent < 0) ++roots;
            else ++segments;
        }
        check(finite, "plant node positions/radii are finite");
        check(roots > 0, "plant capsules have standalone root nodes");
        const std::vector<tree::TreeSegment> flat = first.segments();
        check(static_cast<int>(flat.size()) == segments &&
                  segments == first.stats.segments,
              "TreeHandler::segments emits every plant capsule");

        bool segmentsValid = true;
        for (const tree::TreeSegment& segment : flat) {
            const glm::vec3 span = segment.end - segment.start;
            if (!finiteVec(segment.start) || !finiteVec(segment.end) ||
                glm::dot(span, span) <= 1.0e-10f || segment.r1 <= 0.0f ||
                segment.r2 <= 0.0f) {
                segmentsValid = false;
            }
        }
        check(segmentsValid, "plant capsule segments are non-degenerate and finite");

        const bool hasCards = family == plantbiome::PlantFamily::Yucca ||
                              family == plantbiome::PlantFamily::Sunflower;
        check(first.params.foliage.enabled == hasCards,
              "plant foliage card flag matches the family");
        if (hasCards) {
            check(!first.generator.foliage.empty(),
                  "flowering plant places leaf-card clusters");
        } else {
            check(first.generator.foliage.empty(),
                  "solid cactus/agave has no leaf-card clusters");
        }

        // Whole-plant capsule union packaging (the same TreeGeometry the
        // octree stamp consumes) owns one capsule per segment and encloses the
        // normalized model.
        const Transformation model(glm::vec3(info.worldHeight),
                                   glm::vec3(0.0f), 0.0f, 0.0f, 0.0f);
        const tree::TreeGeometry geometry = first.buildGeometry(model);
        check(geometry.shapeCount() == static_cast<size_t>(segments),
              "plant geometry owns one capsule per segment");
        const BoundingBox& bounds = geometry.bounds();
        check(bounds.getLengthY() > 0.2f * info.worldHeight &&
                  bounds.getLengthX() > 0.0f &&
                  bounds.getLengthZ() > 0.0f,
              "plant geometry bounds are non-empty in every axis");
        check(finiteVec(bounds.getMin()) && finiteVec(bounds.getMax()),
              "plant geometry bounds are finite");

        switch (family) {
            case plantbiome::PlantFamily::Cactus: {
                check(first.stats.segments == first.stats.nodes / 2,
                      "cactus nodes pair into capsules");
                const int expectedRibs = info.patternCount;
                check(expectedRibs == (generation == 0 ? 8 : 13),
                      "cactus Fibonacci rib counts are 8/13");
                (void)expectedRibs;
                break;
            }
            case plantbiome::PlantFamily::Agave: {
                // 13/21 leaves x 2 capsules x 2 nodes per capsule.
                check(first.stats.nodes == 4 * info.patternCount,
                      "agave builds one curved capsule chain per golden-angle leaf");
                break;
            }
            case plantbiome::PlantFamily::Yucca: {
                const int expectedClusters = generation == 0 ? 13 : 21;
                check(static_cast<int>(first.generator.foliage.size()) ==
                          expectedClusters,
                      "yucca places 13/21 flower clusters");
                bool angleOrder = true;
                for (size_t i = 0;
                     i < first.generator.foliage.size();
                     ++i) {
                    const glm::vec3 center =
                        first.generator.foliage[i].center;
                    float angle = std::atan2(center.z, center.x);
                    if (angle < 0.0f) angle += plantbiome::kTwoPi;
                    float expected = std::fmod(
                        static_cast<float>(i) * plantbiome::kGoldenAngleRadians,
                        plantbiome::kTwoPi);
                    if (expected < 0.0f) expected += plantbiome::kTwoPi;
                    float diff = std::fabs(angle - expected);
                    diff = std::min(diff, plantbiome::kTwoPi - diff);
                    if (diff > 1.0e-3f) angleOrder = false;
                }
                check(angleOrder,
                      "yucca flower clusters follow golden-angle phyllotaxis");
                break;
            }
            case plantbiome::PlantFamily::Sunflower: {
                const int expectedClusters = generation == 0 ? 13 : 21;
                check(static_cast<int>(first.generator.foliage.size()) ==
                          expectedClusters,
                      "sunflower disc has 13/21 Fibonacci clusters");
                bool distinctCenters = true;
                for (size_t i = 0; i < first.generator.foliage.size(); ++i) {
                    for (size_t j = 0; j < i; ++j) {
                        if (glm::length(first.generator.foliage[i].center -
                                        first.generator.foliage[j].center) <
                            1.0e-3f) {
                            distinctCenters = false;
                        }
                    }
                }
                check(distinctCenters,
                      "sunflower Fibonacci disc clusters are distinct");
                break;
            }
            default:
                break;
        }
    }

    // Shapes differ between families (not one generic plant).
    tree::TreeHandler cactus;
    tree::TreeHandler agave;
    plantbiome::generatePlant(plantbiome::PlantFamily::Cactus, 1, 7, cactus);
    plantbiome::generatePlant(plantbiome::PlantFamily::Agave, 1, 7, agave);
    check(cactus.stats.segments != agave.stats.segments ||
              cactus.generator.nodes.size() != agave.generator.nodes.size(),
          "different plant families produce different skeletons");
}

void testOctreeStamp() {
    tree::TreeHandler handler;
    plantbiome::generatePlant(plantbiome::PlantFamily::Cactus, 1, 42, handler);
    Octree tree(BoundingCube(glm::vec3(0.0f), 1.0f), 512.0f);
    tree.setMin(glm::vec3(-1024.0f, -512.0f, -1024.0f));
    tree.setLength(2048.0f);
    tree.reset();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Transformation model(glm::vec3(5.0f), glm::vec3(20.0f, 28.0f, 10.0f),
                               0.0f, 0.0f, 0.0f);
    handler.applyToOctree(tree, noop, noop, model, 82, Simplifier(0.05f));
    check(tree.root != nullptr, "plant octree stamp keeps a root");
    check(!tree.root->isLeaf(), "plant octree stamp subdivides the root cube");
    OctreeNode* children[8] = {};
    int surfaceChildren = 0;
    if (tree.root && !tree.root->isLeaf()) {
        tree.root->getChildren(*tree.allocator, children);
        for (OctreeNode* child : children) {
            if (child && child->getType() == SpaceType::Surface) {
                ++surfaceChildren;
            }
        }
    }
    check(surfaceChildren > 0,
          "plant octree stamp leaves at least one surface child");
}

} // namespace

int main() {
    testFibonacci();
    testCatalogue();
    for (size_t family = 0; family < plantbiome::kPlantFamilyCount; ++family) {
        testGeneration(static_cast<plantbiome::PlantFamily>(family));
    }
    testOctreeStamp();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
