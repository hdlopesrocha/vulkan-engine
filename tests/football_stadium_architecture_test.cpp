// CPU acceptance test for the geometry-backed football stadium architecture
// connectivity/accessibility/site model. It loads the real scene octree, builds
// the minimum-SDF probe from the opaque tree and validates every declared space,
// portal, corridor, stair, ramp, lift, route, sign, road, parking section and
// lighting zone against the authored geometry.
//
// Build/run: scripts/test_football_stadium_architecture.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/world/architecture/ArchitectureModel.hpp"
#include "src/world/architecture/ArchitectureValidator.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/world/scenes/program/SceneProgramScene.hpp"

namespace {

size_t countNodes(OctreeNode* node, OctreeAllocator& allocator) {
    if (!node) return 0;
    size_t total = 1;
    if (!node->isLeaf()) {
        OctreeNode* children[8] = {};
        node->getChildren(allocator, children);
        for (OctreeNode* child : children) total += countNodes(child, allocator);
    }
    return total;
}

} // namespace

int main(int argc, char** argv) {
    std::string path = "assets/scenes/football-stadium-architecture.json";
    if (argc > 1) path = argv[1];
    std::string error;
    ArchitectureModel model;
    if (!model.loadFromFile(path, &error)) {
        std::fprintf(stderr, "architecture model failed: %s\n", error.c_str());
        return 1;
    }
    std::printf("architecture model: spaces=%zu portals=%zu corridors=%zu "
                "stairs=%zu ramps=%zu lifts=%zu signs=%zu routes=%zu "
                "roads=%zu parking=%zu paths=%zu lighting=%zu\n",
                model.spaces().size(), model.portals().size(),
                model.corridors().size(), model.stairs().size(),
                model.ramps().size(), model.lifts().size(),
                model.signs().size(), model.routes().size(),
                model.site().roads.size(),
                model.site().parkingSections.size(),
                model.site().pedestrianPaths.size(),
                model.lightingZones().size());

    SceneDocumentLibrary library;
    if (!library.loadBuiltins(&error)) {
        std::fprintf(stderr, "scene library load failed: %s\n", error.c_str());
        return 1;
    }
    const SceneDocument* doc = library.findByType("football-stadium");
    if (!doc) {
        std::fprintf(stderr, "football-stadium scene document missing\n");
        return 1;
    }
    auto sceneDoc = std::make_shared<SceneDocument>(*doc);
    SceneProgramScene loader;
    loader.setSceneDocument(sceneDoc);
    loader.setSceneLayers({{0, "Opaque"}, {1, "Transparent"}, {2, "Water"},
                           {25, "Seats"}});
    std::vector<std::unique_ptr<Octree>> trees;
    for (int i = 0; i < 4; ++i) {
        trees.push_back(std::make_unique<Octree>(
            BoundingCube(glm::vec3(-760.0f), 1520.0f), 16.0f));
    }
    std::vector<Octree*> octrees;
    for (auto& tree : trees) octrees.push_back(tree.get());
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers(4);
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers(4);
    const auto t0 = std::chrono::steady_clock::now();
    loader.loadScene(octrees, updateHandlers, deleteHandlers);
    const auto t1 = std::chrono::steady_clock::now();
    if (!loader.succeeded()) {
        std::fprintf(stderr, "scene load failed: %s\n", loader.error().c_str());
        return 1;
    }
    std::printf("scene loaded in %.2fs, opaqueNodes=%zu seatNodes=%zu\n",
                std::chrono::duration<double>(t1 - t0).count(),
                countNodes(trees[0]->root, *trees[0]->allocator),
                countNodes(trees[3]->root, *trees[3]->allocator));

    Octree* opaque = trees[0].get();
    ArchitectureValidator validator;
    const ArchitectureValidator::Report report =
        validator.validate(model, [opaque](const glm::vec3& p) {
            return opaque->getSdfAt(p);
        });
    std::printf("validator: checks=%d issues=%zu validatedEdges=%d "
                "validatedRoutes=%d signs=%d lightingZones=%d "
                "legacyStairExceptions=%d\n",
                report.checks, report.issues.size(), report.validatedEdges,
                report.validatedRoutes, report.signCount,
                report.lightingZones, report.legacyStairExceptions);
    for (const ArchitectureValidator::Issue& issue : report.issues) {
        std::printf("ISSUE [%s] %s | %s | %s\n", issue.type.c_str(),
                    issue.id.c_str(), issue.attempted.c_str(),
                    issue.reason.c_str());
    }
    if (!report.passed()) {
        std::fprintf(stderr, "FAIL: %zu architecture validation issues\n",
                     report.issues.size());
        return 1;
    }
    std::printf("PASS: all architecture checks validated against scene SDF\n");
    return 0;
}
