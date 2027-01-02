// CPU contract test for TASK A2: world-compatible building placement,
// transforms, world-space bounds, non-resetting ModelDocument::stampInto,
// single-root batch stamping and multi-root stamping. Vulkan-free.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/civilizations/BuildingBatchStamper.hpp"
#include "src/world/civilizations/BuildingMultiRootStamper.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingPlacementTransform.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingRootGroup.hpp"
#include "src/world/civilizations/BuildingRootTarget.hpp"
#include "src/world/civilizations/BuildingSeedSubstream.hpp"
#include "src/world/civilizations/BuildingStampBatchRequest.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"
#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/ReligiousLabRecipe.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what, int line) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cerr << "FAIL line " << line << ": " << what << "\n";
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

using Handler = Octree::OctreeNodeDataHandler;

void noopHandler(const OctreeNodeData&) {}

Handler makeNoop() {
    return Handler(noopHandler);
}

void hashBytes(uint64_t& h, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        h ^= bytes[i];
        h *= 1099511628211ull;
    }
}

void hashNode(const Octree& tree, OctreeNode* node, uint64_t& hash,
              size_t& count) {
    if (!node) {
        const int32_t none = -1;
        hashBytes(hash, &none, sizeof(none));
        return;
    }
    ++count;
    const int type = static_cast<int>(node->getType());
    const int brush = node->getBrush();
    const int texture = node->getTextureType();
    const uint8_t lod = node->getLod();
    const uint8_t chunkLod = node->getChunkLod();
    const glm::vec3 hsv = node->getHSV();
    const bool leaf = node->isLeaf();
    hashBytes(hash, &type, sizeof(type));
    hashBytes(hash, &brush, sizeof(brush));
    hashBytes(hash, &texture, sizeof(texture));
    hashBytes(hash, &lod, sizeof(lod));
    hashBytes(hash, &chunkLod, sizeof(chunkLod));
    hashBytes(hash, &hsv, sizeof(hsv));
    hashBytes(hash, &leaf, sizeof(leaf));
    const float* sdf = node->sdfData();
    hashBytes(hash, sdf, sizeof(float) * 8);
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (OctreeNode* child : children) hashNode(tree, child, hash, count);
}

struct TreeDigest {
    size_t nodes = 0;
    uint64_t hash = 1469598103934665603ull;
};

TreeDigest digest(const Octree& tree) {
    TreeDigest out;
    hashNode(tree, tree.root, out.hash, out.nodes);
    return out;
}

std::string boxModelJson(const std::string& modelType,
                         const glm::vec3& center, const glm::vec3& half,
                         const glm::vec3& rootOffset, float rootLength,
                         float tile = 0.5f,
                         const glm::vec3& rotationDeg = glm::vec3(0.0f)) {
    std::ostringstream s;
    s << std::setprecision(12);
    s << "{"
      << "\"format\":\"vulkan-model\",\"version\":1,"
      << "\"metadata\":{\"name\":\"" << modelType << "\"},"
      << "\"comments\":[\"box test group\"],"
      << "\"modelType\":\"" << modelType << "\","
      << "\"dimensions\":{\"width\":1,\"height\":1,\"depth\":1},"
      << "\"bounds\":{\"rootOffset\":[" << rootOffset.x << "," << rootOffset.y
      << "," << rootOffset.z << "],\"rootLength\":" << rootLength
      << ",\"simplifier\":0.05,\"defaultPainterScale\":1.0,\"defaultTile\":"
      << tile << "},"
      << "\"materials\":{\"stone\":{\"base\":0,\"hsv\":[0.1,0.2,0.6],"
      << "\"procedural\":true}},"
      << "\"operations\":[{\"op\":\"add\",\"material\":\"stone\",\"tile\":"
      << tile << ",\"simplifier\":0.05,\"shape\":{\"type\":\"box\","
      << "\"center\":[" << center.x << "," << center.y << "," << center.z
      << "],\"half\":[" << half.x << "," << half.y << "," << half.z
      << "],\"rotationDeg\":[" << rotationDeg.x << "," << rotationDeg.y << ","
      << rotationDeg.z << "]}}],"
      << "\"impostor\":{\"seed\":1,\"height\":1.0,\"handoffDistance\":60.0,"
      << "\"solids\":[{\"type\":\"box\",\"center\":[" << center.x << ","
      << center.y << "," << center.z << "],\"half\":[" << half.x << ","
      << half.y << "," << half.z << "],\"color\":[0.5,0.5,0.5]}]}"
      << "}";
    return s.str();
}

std::shared_ptr<ModelDocument> makeBoxDocument(
    const std::string& modelType, const glm::vec3& center,
    const glm::vec3& half, const glm::vec3& rootOffset, float rootLength,
    float tile = 0.5f, const glm::vec3& rotationDeg = glm::vec3(0.0f)) {
    auto doc = std::make_shared<ModelDocument>();
    std::string error;
    const bool parsed = doc->deserialize(
        boxModelJson(modelType, center, half, rootOffset, rootLength, tile,
                     rotationDeg),
        &error);
    if (!parsed) {
        std::cerr << "internal test fixture parse failed: " << error << "\n";
        std::abort();
    }
    return doc;
}

std::shared_ptr<ModelDocument> makeUnitBox(const std::string& modelType,
                                           float rootLength = 4.0f) {
    const float halfRoot = 0.5f * rootLength;
    return makeBoxDocument(modelType, glm::vec3(0.0f),
                           glm::vec3(1.0f, 1.0f, 1.0f),
                           glm::vec3(-halfRoot), rootLength);
}

BuildingPlacement makePlacement(std::string siteId, std::string typologyId,
                                std::shared_ptr<const ModelDocument> document,
                                const glm::dvec3& position, double yawRadians) {
    BuildingPlacement placement;
    placement.siteId = std::move(siteId);
    placement.typologyId = std::move(typologyId);
    placement.modelDocument = std::move(document);
    placement.transform =
        BuildingPlacementTransform::fromTranslationYaw(position, yawRadians);
    placement.seed = 42;
    placement.sourceSeed = 42;
    placement.sourceProgramId = "test";
    return placement;
}

bool sampleInside(const Octree& tree, const glm::vec3& point, float margin = 0.25f) {
    const float value = tree.getSdfAt(point);
    return std::isfinite(value) && value < margin;
}

bool sampleOutside(const Octree& tree, const glm::vec3& point, float margin = 0.25f) {
    const float value = tree.getSdfAt(point);
    return !std::isnan(value) && value > margin;
}

void configureRoot(Octree& tree, const glm::vec3& min, float length) {
    tree.setMin(min);
    tree.setLength(length);
    tree.reset();
}

struct Sentinel {
    std::unique_ptr<Octree> tree;
    TreeDigest before;
    glm::vec3 min;
    float length = 0.0f;
};

std::unique_ptr<Sentinel> makeSentinel() {
    auto sentinel = std::make_unique<Sentinel>();
    sentinel->tree = std::make_unique<Octree>(
        BoundingCube(glm::vec3(-50.0f), 100.0f), 8.0f);
    auto doc = makeUnitBox("sentinel-box", 6.0f);
    Handler noop = makeNoop();
    std::string error;
    CHECK(doc->stamp(*sentinel->tree, noop, noop, glm::vec3(12.0f, 0.0f, -7.0f),
                     0.0f, &error));
    sentinel->before = digest(*sentinel->tree);
    sentinel->min = sentinel->tree->getMin();
    sentinel->length = sentinel->tree->getLengthX();
    return sentinel;
}

bool sentinelUnchanged(const Sentinel& sentinel) {
    const TreeDigest after = digest(*sentinel.tree);
    return after.nodes == sentinel.before.nodes &&
           after.hash == sentinel.before.hash &&
           sentinel.tree->getMin() == sentinel.min &&
           sentinel.tree->getLengthX() == sentinel.length;
}

size_t peakResidentKiB() {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            std::istringstream s(line.substr(6));
            size_t kib = 0;
            s >> kib;
            return kib;
        }
    }
    return 0;
}

double elapsedMs(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start)
        .count();
}

// ── Placement / transform tests ─────────────────────────────────────────────
void testTransformsAndBounds() {
    auto doc = makeBoxDocument("asym-root", glm::vec3(0.0f),
                               glm::vec3(1.0f), glm::vec3(-7.0f, -2.0f, -1.0f),
                               12.0f);
    // Translation only keeps exact local root offset.
    {
        BuildingPlacement p = makePlacement(
            "translation-only", "house", doc, glm::dvec3(5.0, 3.0, -4.0), 0.0);
        std::string error;
        CHECK(p.validate(&error));
        BuildingWorldBounds bounds;
        CHECK(p.computeWorldBounds(bounds, &error));
        CHECK(bounds.valid);
        CHECK(std::fabs(bounds.min.x - (-2.0)) < 1e-6);
        CHECK(std::fabs(bounds.min.y - 1.0) < 1e-6);
        CHECK(std::fabs(bounds.min.z - (-5.0)) < 1e-6);
        CHECK(std::fabs(bounds.max.x - 10.0) < 1e-6);
        CHECK(std::fabs(bounds.max.y - 13.0) < 1e-6);
        CHECK(std::fabs(bounds.max.z - 7.0) < 1e-6);
    }
    // Cardinal and non-cardinal yaws: all 8 local root corners transform and
    // are enclosed by the world AABB (including negative local offsets and
    // positive/negative world coordinates).
    const double yaws[] = {0.0, glm::radians(90.0), glm::radians(180.0),
                           glm::radians(270.0), glm::radians(37.0),
                           glm::radians(-123.0)};
    const glm::dvec3 positions[] = {glm::dvec3(0.0), glm::dvec3(-45.0, -12.0, 33.0),
                                    glm::dvec3(120.0, 8.0, -90.0)};
    for (double yaw : yaws) {
        for (const glm::dvec3& position : positions) {
            BuildingPlacement p =
                makePlacement("rot", "house", doc, position, yaw);
            BuildingWorldBounds bounds;
            std::string error;
            CHECK(p.computeWorldBounds(bounds, &error));
            CHECK(bounds.valid);
            const glm::dvec3 localMin(-7.0, -2.0, -1.0);
            const glm::dvec3 localMax(5.0, 10.0, 11.0);
            BuildingWorldBounds expected;
            for (int i = 0; i < 8; ++i) {
                const glm::dvec3 corner(
                    (i & 1) ? localMax.x : localMin.x,
                    (i & 2) ? localMax.y : localMin.y,
                    (i & 4) ? localMax.z : localMin.z);
                const glm::dvec3 world = p.transform.apply(corner);
                expected.expand(world);
                CHECK(bounds.contains(world));
            }
            CHECK(std::fabs(bounds.min.x - expected.min.x) < 1e-9);
            CHECK(std::fabs(bounds.min.y - expected.min.y) < 1e-9);
            CHECK(std::fabs(bounds.min.z - expected.min.z) < 1e-9);
            CHECK(std::fabs(bounds.max.x - expected.max.x) < 1e-9);
            CHECK(std::fabs(bounds.max.y - expected.max.y) < 1e-9);
            CHECK(std::fabs(bounds.max.z - expected.max.z) < 1e-9);
        }
    }
    // Yaw 90 rotates local +X -> world -Z about the placement origin, and the
    // translation vector itself is not rotated.
    {
        BuildingPlacement p = makePlacement(
            "yaw90", "house", doc, glm::dvec3(10.0, 0.0, 20.0),
            glm::radians(90.0));
        const glm::dvec3 world = p.transform.apply(glm::dvec3(3.0, 1.0, 0.0));
        CHECK(std::fabs(world.x - 10.0) < 1e-5);
        CHECK(std::fabs(world.y - 1.0) < 1e-6);
        CHECK(std::fabs(world.z - 17.0) < 1e-5);
        const glm::dvec3 origin = p.transform.apply(glm::dvec3(0.0));
        CHECK(glm::length(origin - glm::dvec3(10.0, 0.0, 20.0)) < 1e-12);
    }
    // Invalid / non-finite transforms and bounds.
    {
        auto bad = std::make_shared<ModelDocument>(*doc);
        bad->rootOffset.x = std::numeric_limits<float>::quiet_NaN();
        BuildingPlacement p = makePlacement(
            "nan-root", "house", bad, glm::dvec3(0.0), 0.0);
        std::string error;
        BuildingWorldBounds bounds;
        CHECK(!p.computeWorldBounds(bounds, &error));
        CHECK(!error.empty());
    }
    {
        auto bad = std::make_shared<ModelDocument>(*doc);
        bad->rootLength = 0.0f;
        BuildingPlacement p = makePlacement(
            "zero-root", "house", bad, glm::dvec3(0.0), 0.0);
        std::string error;
        BuildingWorldBounds bounds;
        CHECK(!p.computeWorldBounds(bounds, &error));
        CHECK(error.find("root") != std::string::npos ||
              error.find("validation") != std::string::npos);
    }
    {
        BuildingPlacement p = makePlacement(
            "nan-pos", "house", doc,
            glm::dvec3(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0),
            0.0);
        std::string error;
        BuildingWorldBounds bounds;
        CHECK(!p.computeWorldBounds(bounds, &error));
        CHECK(error.find("translation") != std::string::npos);
    }
    // Unsupported pitch/roll/scale/affine are rejected, never ignored.
    {
        BuildingPlacement p = makePlacement("pitch", "house", doc,
                                            glm::dvec3(0.0), 0.0);
        p.transform.pitchRadians = 0.1;
        std::string error;
        CHECK(!p.validate(&error));
        CHECK(error.find("pitch/roll") != std::string::npos);
        p.transform.pitchRadians = 0.0;
        p.transform.rollRadians = -0.2;
        error.clear();
        CHECK(!p.validate(&error));
        CHECK(error.find("pitch/roll") != std::string::npos);
        p.transform.rollRadians = 0.0;
        p.transform.scale = glm::dvec3(2.0, 1.0, 1.0);
        error.clear();
        CHECK(!p.validate(&error));
        CHECK(error.find("scale") != std::string::npos);
        p.transform.scale = glm::dvec3(2.0, 2.0, 2.0);
        error.clear();
        CHECK(!p.validate(&error));
        CHECK(error.find("scale") != std::string::npos);
        p.transform.scale = glm::dvec3(1.0);
        p.transform.affineSpecified = true;
        error.clear();
        CHECK(!p.validate(&error));
        CHECK(error.find("affine") != std::string::npos);
        p.transform.affineSpecified = false;
        p.transform.yawRadians = std::numeric_limits<double>::infinity();
        error.clear();
        CHECK(!p.validate(&error));
    }
    // Placement yaw and local shape rotation combine without double yaw or
    // rotating the placement translation.
    {
        auto narrow = makeBoxDocument("narrow", glm::vec3(0.0f),
                                      glm::vec3(2.0f, 0.5f, 0.5f),
                                      glm::vec3(-6.0f), 12.0f, 0.5f);
        auto rotatedLocal = makeBoxDocument(
            "narrow-rotated", glm::vec3(0.0f), glm::vec3(2.0f, 0.5f, 0.5f),
            glm::vec3(-6.0f), 12.0f, 0.5f, glm::vec3(90.0f, 0.0f, 0.0f));
        Octree configured(BoundingCube(glm::vec3(-12.0f), 24.0f), 8.0f);
        configureRoot(configured, glm::vec3(-12.0f), 24.0f);
        Handler noop = makeNoop();
        std::string error;
        const glm::vec3 base(10.0f, 0.0f, 0.0f);
        // No local shape rotation + placement yaw 90: long axis along Z.
        CHECK(narrow->stampInto(configured, noop, noop, base,
                                glm::radians(90.0f), &error));
        CHECK(sampleInside(configured, glm::vec3(10.0f, 0.0f, 1.5f), 0.4f));
        CHECK(sampleInside(configured, glm::vec3(10.0f, 0.0f, -1.5f), 0.4f));
        // Local rotation 0 cannot extend along world X under yaw 90.
        CHECK(sampleOutside(configured, glm::vec3(11.5f, 0.0f, 0.0f), 0.25f));
        configureRoot(configured, glm::vec3(-12.0f), 24.0f);
        // Local shape yaw 90 + placement yaw 90 = 180: long axis along X.
        CHECK(rotatedLocal->stampInto(configured, noop, noop, base,
                                      glm::radians(90.0f), &error));
        CHECK(sampleInside(configured, glm::vec3(11.5f, 0.0f, 0.0f), 0.4f));
        CHECK(sampleInside(configured, glm::vec3(8.5f, 0.0f, 0.0f), 0.4f));
        CHECK(sampleOutside(configured, glm::vec3(10.0f, 0.0f, 1.5f), 0.25f));
    }
    // Rotated translation applied exactly once (local center at +X with yaw
    // 90 lands at world -Z; not at +X or double-rotated).
    {
        auto offsetDoc = makeBoxDocument("offset", glm::vec3(10.0f, 0.0f, 0.0f),
                                         glm::vec3(0.7f), glm::vec3(-12.0f),
                                         24.0f);
        Octree tree(BoundingCube(glm::vec3(-15.0f), 30.0f), 8.0f);
        configureRoot(tree, glm::vec3(-15.0f), 30.0f);
        Handler noop = makeNoop();
        std::string error;
        CHECK(offsetDoc->stampInto(tree, noop, noop, glm::vec3(0.0f),
                                   glm::radians(90.0f), &error));
        CHECK(sampleInside(tree, glm::vec3(0.0f, 0.0f, -10.0f), 0.2f));
        CHECK(sampleOutside(tree, glm::vec3(10.0f, 0.0f, 0.0f), 0.5f));
        CHECK(sampleOutside(tree, glm::vec3(-10.0f, 0.0f, 0.0f), 0.5f));
    }
}

// ── Non-resetting stamping tests ────────────────────────────────────────────
void testNonResettingStamp() {
    auto firstDoc = makeUnitBox("first-box", 6.0f);
    auto secondDoc = makeUnitBox("second-box", 6.0f);
    Handler noop = makeNoop();
    Octree tree(BoundingCube(glm::vec3(-30.0f), 60.0f), 8.0f);
    configureRoot(tree, glm::vec3(-30.0f), 60.0f);
    const glm::vec3 rootMin = tree.getMin();
    const float rootLength = tree.getLengthX();
    std::string error;
    CHECK(firstDoc->stampInto(tree, noop, noop, glm::vec3(-10.0f, 0.0f, 0.0f),
                              0.0f, &error));
    const TreeDigest afterFirst = digest(tree);
    CHECK(tree.getMin() == rootMin);
    CHECK(tree.getLengthX() == rootLength);
    CHECK(afterFirst.nodes > 1);
    CHECK(sampleInside(tree, glm::vec3(-10.0f, 0.0f, 0.0f)));
    CHECK(secondDoc->stampInto(tree, noop, noop, glm::vec3(10.0f, 0.0f, 0.0f),
                               0.0f, &error));
    const TreeDigest afterSecond = digest(tree);
    CHECK(afterSecond.nodes > afterFirst.nodes);
    CHECK(tree.getMin() == rootMin);
    CHECK(tree.getLengthX() == rootLength);
    CHECK(sampleInside(tree, glm::vec3(-10.0f, 0.0f, 0.0f)));
    CHECK(sampleInside(tree, glm::vec3(10.0f, 0.0f, 0.0f)));

    // Invalid document is rejected before mutating the initialized root.
    auto invalid = std::make_shared<ModelDocument>(*secondDoc);
    invalid->rootLength = -1.0f;
    error.clear();
    CHECK(!invalid->stampInto(tree, noop, noop, glm::vec3(0.0f), 0.0f, &error));
    CHECK(error.find("validation") != std::string::npos);
    const TreeDigest afterInvalid = digest(tree);
    CHECK(afterInvalid.nodes == afterSecond.nodes &&
          afterInvalid.hash == afterSecond.hash);
    CHECK(tree.getMin() == rootMin && tree.getLengthX() == rootLength);

    // Program-bearing document rejected by stampInto (no second evaluator).
    auto programDoc = std::make_shared<ModelDocument>(*secondDoc);
    geojson::Value program;
    program.type = geojson::Value::Type::Object;
    documentJsonSetMember(program, "materials", geojson::Value{});
    programDoc->program = program;
    error.clear();
    CHECK(!programDoc->stampInto(tree, noop, noop, glm::vec3(0.0f), 0.0f,
                                 &error));
    CHECK(error.find("Program") != std::string::npos ||
          error.find("program") != std::string::npos);

    // Legacy stamp() still resets and destroys prior geometry.
    Octree legacy(BoundingCube(glm::vec3(0.0f), 10.0f), 8.0f);
    error.clear();
    CHECK(firstDoc->stamp(legacy, noop, noop, glm::vec3(-10.0f, 0.0f, 0.0f),
                          0.0f, &error));
    CHECK(sampleInside(legacy, glm::vec3(-10.0f, 0.0f, 0.0f)));
    CHECK(secondDoc->stamp(legacy, noop, noop, glm::vec3(10.0f, 0.0f, 0.0f),
                           0.0f, &error));
    CHECK(sampleInside(legacy, glm::vec3(10.0f, 0.0f, 0.0f)));
    CHECK(sampleOutside(legacy, glm::vec3(-10.0f, 0.0f, 0.0f), 0.2f));
    CHECK(std::fabs(legacy.getMin().x - 7.0f) < 1e-4f);
    CHECK(std::fabs(legacy.getLengthX() - 6.0f) < 1e-4f);

    // Legacy stamp(base, 0) == configure root + stampInto for the same doc.
    Octree legacyEquivalent(BoundingCube(glm::vec3(0.0f), 10.0f), 8.0f);
    CHECK(firstDoc->stamp(legacyEquivalent, noop, noop,
                          glm::vec3(4.0f, 1.0f, -2.0f), 0.0f, &error));
    Octree manual(BoundingCube(glm::vec3(0.0f), 10.0f), 8.0f);
    configureRoot(manual, glm::vec3(4.0f, 1.0f, -2.0f) + firstDoc->rootOffset,
                  firstDoc->rootLength);
    CHECK(firstDoc->stampInto(manual, noop, noop,
                              glm::vec3(4.0f, 1.0f, -2.0f), 0.0f, &error));
    CHECK(digest(legacyEquivalent).hash == digest(manual).hash);
}

// ── Batch stamping tests ────────────────────────────────────────────────────
void testBatchStamp() {
    Handler noop = makeNoop();
    auto docA = makeUnitBox("box-a", 6.0f);
    auto docB = makeBoxDocument("box-b", glm::vec3(0.0f),
                                glm::vec3(1.5f, 0.5f, 1.0f),
                                glm::vec3(-5.0f), 10.0f, 0.5f);
    // Empty batch: success, no bounds, no target mutation.
    {
        auto sentinel = makeSentinel();
        BuildingStampBatchRequest request;
        request.rootId = "empty-root";
        request.layerId = "Opaque";
        const BuildingStampBatchResult pre = BuildingBatchStamper::preflight(request);
        CHECK(pre.success && pre.preflightSucceeded && pre.preflightOnly);
        CHECK(!pre.targetMutated);
        CHECK(pre.items.empty());
        CHECK(!pre.aggregateBounds.valid);
        CHECK(pre.diagnostics.empty());
        const BuildingStampBatchResult stamped =
            BuildingBatchStamper::stamp(*sentinel->tree, noop, noop, request);
        CHECK(stamped.success && !stamped.targetMutated);
        CHECK(stamped.stampedItemCount == 0);
        CHECK(sentinelUnchanged(*sentinel));
    }
    // Single-item batch configures the root to exactly fit that item and
    // stamps it.
    {
        BuildingStampBatchRequest request;
        request.rootId = "single-root";
        request.layerId = "Opaque";
        request.placements.push_back(makePlacement(
            "single", "house", docA, glm::dvec3(2.0, 0.0, -3.0),
            glm::radians(30.0)));
        const BuildingStampBatchResult pre =
            BuildingBatchStamper::preflight(request);
        CHECK(pre.success && pre.items.size() == 1);
        const BuildingWorldBounds& b = pre.items[0].worldBounds;
        const double side = std::max(b.size().x, std::max(b.size().y, b.size().z));
        CHECK(std::fabs(pre.rootLength - side) < 1e-4);
        Octree tree(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const BuildingStampBatchResult stamped =
            BuildingBatchStamper::stamp(tree, noop, noop, request);
        CHECK(stamped.success && stamped.stampedItemCount == 1);
        CHECK(sampleInside(tree, glm::vec3(2.0, 0.0, -3.0), 0.6f));
    }
    // Multiple distinct models with rotated instances and repeated
    // deterministic output.
    {
        BuildingStampBatchRequest request;
        request.rootId = "root-a";
        request.layerId = "Opaque";
        request.placements.push_back(makePlacement(
            "site-a", "house", docA, glm::dvec3(-8.0, 0.0, 0.0), 0.0));
        request.placements.push_back(makePlacement(
            "site-b", "house", docB, glm::dvec3(8.0, 1.0, 2.0),
            glm::radians(45.0)));
        request.placements.push_back(makePlacement(
            "site-a2", "house", docA, glm::dvec3(-8.0, 0.0, 9.0),
            glm::radians(90.0)));
        const BuildingStampBatchResult pre =
            BuildingBatchStamper::preflight(request);
        CHECK(pre.success && pre.preflightSucceeded && pre.preflightOnly);
        CHECK(pre.items.size() == 3);
        CHECK(pre.aggregateBounds.valid);
        for (const BuildingStampItemResult& item : pre.items) {
            CHECK(item.preflightOk);
            CHECK(pre.aggregateBounds.contains(item.worldBounds));
        }
        CHECK(pre.costEstimate.modelCount == 3);
        CHECK(pre.costEstimate.totalOperations == 3);
        CHECK(pre.costEstimate.bytesPerNode == Octree::estimatedBytesPerNode());
        CHECK(pre.costEstimate.worstCaseNodesUpperBound > 0);
        CHECK(pre.rootLength > 0.0f);

        Octree treeFirst(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const BuildingStampBatchResult first =
            BuildingBatchStamper::stamp(treeFirst, noop, noop, request);
        CHECK(first.success && first.targetMutated);
        CHECK(first.stampedItemCount == 3);
        for (const BuildingStampItemResult& item : first.items) {
            CHECK(item.stamped && item.attempted);
            CHECK(item.stampMilliseconds >= 0.0);
        }
        CHECK(std::fabs(treeFirst.getMin().x - first.rootMin.x) < 1e-6f);
        CHECK(std::fabs(treeFirst.getLengthX() - first.rootLength) < 1e-6f);
        // Root cube contains every item's world bounds.
        const glm::dvec3 cubeMin(treeFirst.getMin());
        const glm::dvec3 cubeMax = cubeMin + glm::dvec3(treeFirst.getLengthX());
        for (const BuildingStampItemResult& item : first.items) {
            CHECK(item.worldBounds.min.x >= cubeMin.x - 1e-4 &&
                  item.worldBounds.min.y >= cubeMin.y - 1e-4 &&
                  item.worldBounds.min.z >= cubeMin.z - 1e-4 &&
                  item.worldBounds.max.x <= cubeMax.x + 1e-4 &&
                  item.worldBounds.max.y <= cubeMax.y + 1e-4 &&
                  item.worldBounds.max.z <= cubeMax.z + 1e-4);
        }
        CHECK(sampleInside(treeFirst, glm::vec3(-8.0f, 0.0f, 0.0f)));
        CHECK(sampleInside(treeFirst, glm::vec3(-8.0f, 0.0f, 9.0f)));
        CHECK(sampleInside(treeFirst,
                           glm::vec3(8.0f + 0.0f, 1.0f, 2.0f), 0.6f));
        Octree treeSecond(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const BuildingStampBatchResult second =
            BuildingBatchStamper::stamp(treeSecond, noop, noop, request);
        CHECK(second.success);
        const TreeDigest d1 = digest(treeFirst);
        const TreeDigest d2 = digest(treeSecond);
        CHECK(d1.nodes == d2.nodes && d1.hash == d2.hash);
        CHECK(first.items[0].siteId == "site-a" &&
              first.items[1].siteId == "site-b" &&
              first.items[2].siteId == "site-a2");
    }
    // Invalid placement rejected before mutation; per-item diagnostics and
    // aggregate bounds of valid items are still reported.
    {
        auto sentinel = makeSentinel();
        BuildingStampBatchRequest request;
        request.rootId = "root-invalid";
        request.layerId = "Opaque";
        request.placements.push_back(makePlacement(
            "valid", "house", docA, glm::dvec3(-5.0), 0.0));
        BuildingPlacement badPitch = makePlacement(
            "bad-pitch", "house", docA, glm::dvec3(5.0), 0.0);
        badPitch.transform.pitchRadians = 0.2;
        request.placements.push_back(badPitch);
        request.placements.push_back(makePlacement(
            "valid2", "house", docB, glm::dvec3(0.0, 0.0, 6.0), 0.0));
        BuildingPlacement badRoot = makePlacement(
            "bad-root", "house", docA, glm::dvec3(0.0), 0.0);
        badRoot.targetRootId = "other-root";
        request.placements.push_back(badRoot);
        const BuildingStampBatchResult result =
            BuildingBatchStamper::stamp(*sentinel->tree, noop, noop, request);
        CHECK(!result.success && !result.preflightSucceeded);
        CHECK(!result.targetMutated);
        CHECK(result.stampedItemCount == 0);
        CHECK(result.items.size() == 4);
        CHECK(result.items[0].preflightOk && result.items[2].preflightOk);
        CHECK(!result.items[1].preflightOk);
        CHECK(result.items[1].error.find("pitch/roll") != std::string::npos);
        CHECK(!result.items[3].preflightOk);
        CHECK(result.aggregateBounds.valid);
        CHECK(result.aggregateBounds.contains(result.items[0].worldBounds));
        CHECK(result.aggregateBounds.contains(result.items[2].worldBounds));
        bool foundPitch = false, foundRoot = false;
        for (const BuildingDiagnostic& d : result.diagnostics) {
            if (d.code == "invalid-placement" &&
                d.subject.find("bad-pitch") != std::string::npos)
                foundPitch = true;
            if (d.code == "placement-root-mismatch" &&
                d.subject.find("bad-root") != std::string::npos)
                foundRoot = true;
        }
        CHECK(foundPitch && foundRoot);
        CHECK(sentinelUnchanged(*sentinel));
    }
    // Duplicate site id and duplicate root/layer mismatch diagnostics.
    {
        BuildingStampBatchRequest request;
        request.rootId = "dup-root";
        request.layerId = "Opaque";
        request.placements.push_back(makePlacement(
            "same-site", "house", docA, glm::dvec3(0.0), 0.0));
        request.placements.push_back(makePlacement(
            "same-site", "house", docA, glm::dvec3(2.0), 0.0));
        const BuildingStampBatchResult result =
            BuildingBatchStamper::preflight(request);
        CHECK(!result.success);
        CHECK(!result.items[1].preflightOk);
        bool dupDiagnostic = false;
        for (const BuildingDiagnostic& d : result.diagnostics)
            if (d.code == "duplicate-site-id") dupDiagnostic = true;
        CHECK(dupDiagnostic);
    }
    // Budget diagnostics: root length cap, conservative node cap and existing
    // MemoryBudgetController headroom reuse.
    {
        BuildingStampBatchRequest request;
        request.rootId = "budget-root";
        request.layerId = "Opaque";
        request.placements.push_back(makePlacement(
            "far-a", "house", docA, glm::dvec3(-50.0, 0.0, 0.0), 0.0));
        request.placements.push_back(makePlacement(
            "far-b", "house", docA, glm::dvec3(50.0, 0.0, 0.0), 0.0));
        const BuildingStampBatchResult noCap =
            BuildingBatchStamper::preflight(request);
        CHECK(noCap.success);
        CHECK(noCap.aggregateBounds.valid);
        CHECK(noCap.aggregateBounds.min.x < -50.0);
        CHECK(noCap.aggregateBounds.max.x > 50.0);
        CHECK(std::fabs(noCap.aggregateBounds.center().x) < 1e-6);
        request.budget.maxRootLengthMeters = 40.0f;
        const BuildingStampBatchResult lengthFail =
            BuildingBatchStamper::preflight(request);
        CHECK(!lengthFail.success);
        bool lengthDiag = false;
        for (const BuildingDiagnostic& d : lengthFail.diagnostics)
            if (d.code == "root-budget-length") lengthDiag = true;
        CHECK(lengthDiag);
        request.budget.maxRootLengthMeters = 0.0f;
        request.budget.maxEstimatedNodes = 1;
        const BuildingStampBatchResult nodeFail =
            BuildingBatchStamper::preflight(request);
        CHECK(!nodeFail.success);
        bool nodeDiag = false;
        for (const BuildingDiagnostic& d : nodeFail.diagnostics)
            if (d.code == "root-budget-nodes") nodeDiag = true;
        CHECK(nodeDiag);
        MemoryBudgetController controller;
        MemoryBudgetConfig config;
        config.cpuBudgetBytes = 64ull * 1024ull * 1024ull;
        controller.configure(config);
        request.budget.maxEstimatedNodes = 0;
        request.budget.maxEstimatedBytes = 0;
        request.budget.memoryBudgetController = &controller;
        const BuildingStampBatchResult withController =
            BuildingBatchStamper::preflight(request);
        CHECK(withController.costEstimate.hasMemoryBudgetHeadroom);
        CHECK(withController.costEstimate.bytesPerNode ==
              Octree::estimatedBytesPerNode());
        CHECK(withController.costEstimate.memoryBudgetNodeAllowance ==
              withController.costEstimate.memoryBudgetHeadroomBytes /
                  withController.costEstimate.bytesPerNode);
        // Small explicit byte cap rejects before mutation.
        request.budget.memoryBudgetController = nullptr;
        request.budget.maxEstimatedBytes = 1;
        CHECK(!BuildingBatchStamper::preflight(request).success);
    }
    // Multiple legacy resetting stamp calls destroy the previous building,
    // unlike the batch path (diagnostic reset problem).
    {
        Octree legacy(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        std::string error;
        CHECK(docA->stamp(legacy, noop, noop, glm::vec3(-8.0f, 0.0f, 0.0f),
                          0.0f, &error));
        CHECK(docB->stamp(legacy, noop, noop, glm::vec3(8.0f, 0.0f, 0.0f),
                          0.0f, &error));
        CHECK(sampleOutside(legacy, glm::vec3(-8.0f, 0.0f, 0.0f), 0.2f));
        CHECK(sampleInside(legacy, glm::vec3(8.0f, 0.0f, 0.0f)));
    }
    // Post-preflight execution failure is reported honestly as partial
    // mutation (not possible with validated docs; empty handlers are caught
    // before mutation).
    {
        auto sentinel = makeSentinel();
        BuildingStampBatchRequest request;
        request.rootId = "handlers";
        request.layerId = "Opaque";
        request.placements.push_back(makePlacement(
            "one", "house", docA, glm::dvec3(0.0), 0.0));
        Handler empty;
        const BuildingStampBatchResult result = BuildingBatchStamper::stamp(
            *sentinel->tree, empty, empty, request);
        CHECK(!result.success);
        CHECK(!result.targetMutated);
        CHECK(sentinelUnchanged(*sentinel));
    }
}

// ── Multi-root tests ────────────────────────────────────────────────────────
void testMultiRoot() {
    Handler noop = makeNoop();
    auto docA = makeUnitBox("multi-a", 6.0f);
    auto docB = makeBoxDocument("multi-b", glm::vec3(0.0f),
                                glm::vec3(1.2f, 0.6f, 0.9f),
                                glm::vec3(-4.0f), 8.0f, 0.5f);
    auto buildGroups = [&]() {
        std::vector<BuildingRootGroup> groups(2);
        groups[0].rootId = "root-residential";
        groups[0].layerId = "RootResidential";
        groups[0].placements.push_back(makePlacement(
            "res-1", "house", docA, glm::dvec3(-6.0, 0.0, 0.0), 0.0));
        groups[0].placements.push_back(makePlacement(
            "res-2", "house", docB, glm::dvec3(6.0, 0.0, 1.0),
            glm::radians(120.0)));
        groups[1].rootId = "root-religious";
        groups[1].layerId = "RootReligious";
        groups[1].placements.push_back(makePlacement(
            "rel-1", "parish-church", docA, glm::dvec3(0.0, 0.0, -40.0),
            glm::radians(20.0)));
        groups[1].placements.push_back(makePlacement(
            "rel-2", "parish-church", docB, glm::dvec3(4.0, 0.0, 32.0),
            glm::radians(250.0)));
        return groups;
    };
    std::vector<BuildingRootGroup> groups = buildGroups();
    Octree rootA(BoundingCube(glm::vec3(0.0f), 2.0f), 8.0f);
    Octree rootB(BoundingCube(glm::vec3(0.0f), 2.0f), 8.0f);
    std::vector<BuildingRootTarget> targets(2);
    targets[0].rootId = groups[0].rootId;
    targets[0].layerId = groups[0].layerId;
    targets[0].octree = &rootA;
    targets[0].updateHandler = noop;
    targets[0].deleteHandler = noop;
    targets[1].rootId = groups[1].rootId;
    targets[1].layerId = groups[1].layerId;
    targets[1].octree = &rootB;
    targets[1].updateHandler = noop;
    targets[1].deleteHandler = noop;

    const BuildingMultiRootStampResult pre =
        BuildingMultiRootStamper::preflight(groups);
    CHECK(pre.success && pre.preflightSucceeded && pre.preflightOnly);
    CHECK(pre.roots.size() == 2);
    CHECK(pre.roots[0].rootId == "root-residential" &&
          pre.roots[1].rootId == "root-religious");
    CHECK(pre.roots[0].aggregateBounds.valid &&
          pre.roots[1].aggregateBounds.valid);
    CHECK(std::fabs(pre.roots[0].rootLength - pre.roots[1].rootLength) > 1.0f);
    CHECK(!pre.anyTargetMutated);

    const BuildingMultiRootStampResult result =
        BuildingMultiRootStamper::stamp(groups, targets);
    CHECK(result.success && result.preflightSucceeded);
    CHECK(result.anyTargetMutated);
    CHECK(result.roots.size() == 2);
    CHECK(result.roots[0].targetMutated && result.roots[1].targetMutated);
    CHECK(result.roots[0].stampedItemCount == 2 &&
          result.roots[1].stampedItemCount == 2);
    for (const BuildingRootStampResult& root : result.roots) {
        CHECK(root.items.size() == 2);
        for (const BuildingStampItemResult& item : root.items) {
            CHECK(item.stamped);
            CHECK(item.rootId == root.rootId);
            CHECK(item.layerId == root.layerId);
        }
    }
    CHECK(sampleInside(rootA, glm::vec3(-6.0f, 0.0f, 0.0f)));
    CHECK(sampleInside(rootA, glm::vec3(6.0f, 0.0f, 1.0f), 0.6f));
    CHECK(sampleInside(rootB, glm::vec3(0.0f, 0.0f, -40.0f), 0.6f));
    CHECK(sampleInside(rootB, glm::vec3(4.0f, 0.0f, 32.0f), 0.6f));
    CHECK(sampleOutside(rootA, glm::vec3(0.0f, 0.0f, -40.0f), 0.5f));
    CHECK(sampleOutside(rootB, glm::vec3(-6.0f, 0.0f, 0.0f), 0.5f));
    const glm::vec3 rootBMin = rootB.getMin();
    const float rootBLength = rootB.getLengthX();
    const TreeDigest rootBDigest = digest(rootB);

    // Rebuilding only root A leaves root B octree untouched.
    {
        std::vector<BuildingRootGroup> onlyA{groups[0]};
        onlyA[0].placements[0].transform.translation =
            glm::dvec3(-15.0, 0.0, 0.0);
        std::vector<BuildingRootTarget> onlyTargets{targets[0]};
        const BuildingMultiRootStampResult rebuilt =
            BuildingMultiRootStamper::stamp(onlyA, onlyTargets);
        CHECK(rebuilt.success && rebuilt.roots.size() == 1);
        CHECK(rebuilt.roots[0].targetMutated);
        const TreeDigest rootBDigestAfter = digest(rootB);
        CHECK(rootBDigestAfter.hash == rootBDigest.hash &&
              rootBDigestAfter.nodes == rootBDigest.nodes);
        CHECK(rootB.getMin() == rootBMin &&
              rootB.getLengthX() == rootBLength);
        CHECK(sampleInside(rootA, glm::vec3(-15.0f, 0.0f, 0.0f)));
        CHECK(sampleInside(rootB, glm::vec3(0.0f, 0.0f, -40.0f), 0.6f));
    }
    // Deterministic repeat on fresh roots yields identical ids/assignments,
    // node counts, content hashes and bounds.
    {
        groups = buildGroups();
        Octree repeatA(BoundingCube(glm::vec3(0.0f), 2.0f), 8.0f);
        Octree repeatB(BoundingCube(glm::vec3(0.0f), 2.0f), 8.0f);
        std::vector<BuildingRootTarget> repeatTargets(2);
        repeatTargets[0].rootId = groups[0].rootId;
        repeatTargets[0].layerId = groups[0].layerId;
        repeatTargets[0].octree = &repeatA;
        repeatTargets[0].updateHandler = noop;
        repeatTargets[0].deleteHandler = noop;
        repeatTargets[1].rootId = groups[1].rootId;
        repeatTargets[1].layerId = groups[1].layerId;
        repeatTargets[1].octree = &repeatB;
        repeatTargets[1].updateHandler = noop;
        repeatTargets[1].deleteHandler = noop;
        const BuildingMultiRootStampResult repeat =
            BuildingMultiRootStamper::stamp(groups, repeatTargets);
        CHECK(repeat.success && repeat.roots.size() == 2);
        CHECK(repeat.roots[0].rootId == result.roots[0].rootId &&
              repeat.roots[1].rootId == result.roots[1].rootId);
        CHECK(repeat.roots[0].rootLength == result.roots[0].rootLength &&
              repeat.roots[1].rootLength == result.roots[1].rootLength);
        CHECK(repeat.roots[0].rootMin == result.roots[0].rootMin &&
              repeat.roots[1].rootMin == result.roots[1].rootMin);
        CHECK(repeat.roots[0].items[0].siteId ==
              result.roots[0].items[0].siteId);
        // rootB was untouched by the single-root rebuild above, so the fresh
        // multi-root repeat reproduces its exact content.
        CHECK(digest(repeatB).hash == rootBDigest.hash);
        CHECK(digest(repeatB).nodes == rootBDigest.nodes);
    }
    // Empty groups vector succeeds without roots or mutation.
    {
        const BuildingMultiRootStampResult empty =
            BuildingMultiRootStamper::preflight({});
        CHECK(empty.success && empty.roots.empty());
        const BuildingMultiRootStampResult emptyStamp =
            BuildingMultiRootStamper::stamp({}, {});
        CHECK(emptyStamp.success && !emptyStamp.anyTargetMutated);
    }
    // Empty root group is a no-op on its octree.
    {
        auto sentinel = makeSentinel();
        std::vector<BuildingRootGroup> group(1);
        group[0].rootId = "empty-group";
        group[0].layerId = "Layer";
        std::vector<BuildingRootTarget> t(1);
        t[0].rootId = "empty-group";
        t[0].layerId = "Layer";
        t[0].octree = sentinel->tree.get();
        t[0].updateHandler = noop;
        t[0].deleteHandler = noop;
        const BuildingMultiRootStampResult emptyResult =
            BuildingMultiRootStamper::stamp(group, t);
        CHECK(emptyResult.success);
        CHECK(!emptyResult.roots[0].targetMutated);
        CHECK(sentinelUnchanged(*sentinel));
    }
    // Invalid group diagnostics: duplicate root/layer/site, missing target,
    // null/shared octree, layer mismatch; failed groups never mutate targets.
    {
        auto sentinelA = makeSentinel();
        auto sentinelB = makeSentinel();
        std::vector<BuildingRootGroup> badGroups = buildGroups();
        badGroups[1].placements[0].targetLayerId = "WrongLayer";
        std::vector<BuildingRootTarget> badTargets(2);
        badTargets[0].rootId = badGroups[0].rootId;
        badTargets[0].layerId = badGroups[0].layerId;
        badTargets[0].octree = sentinelA->tree.get();
        badTargets[0].updateHandler = noop;
        badTargets[0].deleteHandler = noop;
        badTargets[1].rootId = badGroups[1].rootId;
        badTargets[1].layerId = badGroups[1].layerId;
        badTargets[1].octree = sentinelB->tree.get();
        badTargets[1].updateHandler = noop;
        badTargets[1].deleteHandler = noop;
        const BuildingMultiRootStampResult bad =
            BuildingMultiRootStamper::stamp(badGroups, badTargets);
        CHECK(!bad.success && !bad.preflightSucceeded);
        CHECK(!bad.anyTargetMutated);
        bool layerDiagnostic = false;
        for (const BuildingDiagnostic& d : bad.diagnostics) {
            if (d.code == "placement-layer-mismatch" &&
                d.subject.find("rel-1") != std::string::npos)
                layerDiagnostic = true;
        }
        CHECK(layerDiagnostic);
        CHECK(sentinelUnchanged(*sentinelA) && sentinelUnchanged(*sentinelB));

        // Duplicate group ids/layers and cross-group duplicate site ids.
        std::vector<BuildingRootGroup> dupGroups = buildGroups();
        dupGroups[1].rootId = dupGroups[0].rootId;
        dupGroups[1].layerId = dupGroups[0].layerId;
        dupGroups[1].placements[0].siteId = "res-1";
        const BuildingMultiRootStampResult dup =
            BuildingMultiRootStamper::preflight(dupGroups);
        CHECK(!dup.success);
        bool dupRoot = false, dupLayer = false, dupSite = false;
        for (const BuildingDiagnostic& d : dup.diagnostics) {
            if (d.code == "duplicate-root-id") dupRoot = true;
            if (d.code == "duplicate-layer-id") dupLayer = true;
            if (d.code == "duplicate-site-id") dupSite = true;
        }
        CHECK(dupRoot && dupLayer && dupSite);

        // Missing target, null target and shared octree target.
        std::vector<BuildingRootTarget> missing{targets[0]};
        const BuildingMultiRootStampResult missingResult =
            BuildingMultiRootStamper::stamp(groups, missing);
        CHECK(!missingResult.success && !missingResult.anyTargetMutated);
        std::vector<BuildingRootTarget> nullTargets = targets;
        nullTargets[1].octree = nullptr;
        CHECK(!BuildingMultiRootStamper::stamp(groups, nullTargets).success);
        std::vector<BuildingRootTarget> sharedTargets = targets;
        sharedTargets[1].octree = &rootA;
        const BuildingMultiRootStampResult shared =
            BuildingMultiRootStamper::stamp(groups, sharedTargets);
        CHECK(!shared.success);
        bool sharedDiagnostic = false;
        for (const BuildingDiagnostic& d : shared.diagnostics)
            if (d.code == "shared-root-target") sharedDiagnostic = true;
        CHECK(sharedDiagnostic);
    }
    // Per-root budget failure rejects the whole preflight before mutation.
    {
        auto sentinelA = makeSentinel();
        auto sentinelB = makeSentinel();
        groups = buildGroups();
        groups[1].budget.maxRootLengthMeters = 10.0f;
        std::vector<BuildingRootTarget> t(2);
        t[0].rootId = groups[0].rootId;
        t[0].layerId = groups[0].layerId;
        t[0].octree = sentinelA->tree.get();
        t[0].updateHandler = noop;
        t[0].deleteHandler = noop;
        t[1].rootId = groups[1].rootId;
        t[1].layerId = groups[1].layerId;
        t[1].octree = sentinelB->tree.get();
        t[1].updateHandler = noop;
        t[1].deleteHandler = noop;
        const BuildingMultiRootStampResult budget =
            BuildingMultiRootStamper::stamp(groups, t);
        CHECK(!budget.success && !budget.anyTargetMutated);
        CHECK(!budget.roots[1].success);
        bool budgetDiag = false;
        for (const BuildingDiagnostic& d : budget.roots[1].diagnostics)
            if (d.code == "root-budget-length") budgetDiag = true;
        CHECK(budgetDiag);
        CHECK(sentinelUnchanged(*sentinelA) && sentinelUnchanged(*sentinelB));
    }
}

// ── A1 integration tests ────────────────────────────────────────────────────
void testA1IntegrationAndBenchmark() {
    HistoricalDatabase db;
    std::string error;
    CHECK(HistoricalDatabase::loadBuiltin(db, &error));
    BuildingTypologyRegistry registry = BuildingTypologyRegistry::fromDatabase(db);
    CHECK(registry.validate(db, &error));
    BuildingTypologyResolver resolver(db, registry);
    Handler noop = makeNoop();

    BuildingRequest residential;
    residential.typologyId = "house";
    residential.styleId = "portuguese-vernacular";
    residential.regionId = "portugal-minho";
    residential.periodId = "portuguese-19c";
    residential.seed = 101;
    const BuildingGenerationResult resResult = resolver.resolve(residential);
    CHECK(resResult.succeeded());
    CHECK(resResult.programId == "residential");
    BuildingPlacement resPlacement;
    const BuildingPlacementTransform resTransform =
        BuildingPlacementTransform::fromTranslationYaw(glm::dvec3(-8.0, 0.0, 0.0),
                                                       glm::radians(15.0));
    CHECK(BuildingPlacement::fromGenerationResult(
        resResult, "minho-house", resTransform, resPlacement, &error));
    CHECK(resPlacement.typologyId == "house");
    CHECK(resPlacement.modelDocument != nullptr);
    CHECK(resPlacement.sourceProgramId == "residential");
    CHECK(resPlacement.sourceGeneratorId == "ResidentialBuildingGenerator");
    CHECK(resPlacement.seed == 101);
    CHECK(BuildingSeedSubstream::derive(101, "placement/minho-house") != 0);
    CHECK(!resPlacement.provenance.empty());

    BuildingRequest religious;
    religious.typologyId = "rural-chapel";
    religious.styleId = "portuguese-romanesque";
    religious.regionId = "portugal-minho";
    religious.periodId = "portuguese-romanesque";
    religious.year = 1150;
    religious.seed = 201;
    const BuildingGenerationResult relResult = resolver.resolve(religious);
    CHECK(relResult.succeeded());
    CHECK(relResult.programId == "religious");
    BuildingPlacement relPlacement;
    const BuildingPlacementTransform relTransform =
        BuildingPlacementTransform::fromTranslationYaw(glm::dvec3(8.0, 0.0, 2.0),
                                                       glm::radians(200.0));
    CHECK(BuildingPlacement::fromGenerationResult(
        relResult, "romanesque-chapel", relTransform, relPlacement, &error));
    CHECK(relPlacement.typologyId == "rural-chapel");
    CHECK(relPlacement.modelDocument != nullptr);
    CHECK(relPlacement.modelDocument->operations.size() ==
          relResult.plan.primitives.size());

    // Resolver rejects unsupported and landscape-only typologies before
    // placement.
    BuildingRequest unsupported = residential;
    unsupported.typologyId = "insula";
    const BuildingGenerationResult unsupportedResult =
        resolver.resolve(unsupported);
    CHECK(!unsupportedResult.succeeded());
    CHECK(unsupportedResult.status ==
          BuildingGenerationStatus::UnsupportedTypology);
    BuildingPlacement rejectedPlacement;
    CHECK(!BuildingPlacement::fromGenerationResult(
        unsupportedResult, "bad-insula", resTransform, rejectedPlacement,
        &error));
    CHECK(!error.empty());

    BuildingRequest barn = residential;
    barn.typologyId = "barn";
    const BuildingGenerationResult barnResult = resolver.resolve(barn);
    CHECK(!barnResult.succeeded());
    CHECK(!BuildingPlacement::fromGenerationResult(
        barnResult, "bad-barn", resTransform, rejectedPlacement, &error));

    // Complete agricultural landscape resolves as Partial quinta but must not
    // be falsely classified as a standalone building placement.
    BuildingRequest landscape = residential;
    landscape.typologyId = "quinta";
    landscape.regionId = "portugal-douro";
    landscape.seed = 301;
    const BuildingGenerationResult landscapeResult = resolver.resolve(landscape);
    CHECK(landscapeResult.succeeded());
    CHECK(landscapeResult.programId == "agricultural-landscape");
    CHECK(landscapeResult.capabilityState == BuildingCapabilityState::Partial);
    error.clear();
    CHECK(!BuildingPlacement::fromGenerationResult(
        landscapeResult, "quinta-landscape", resTransform, rejectedPlacement,
        &error));
    CHECK(error.find("landscape") != std::string::npos);

    // Resolve -> plan -> .vkmodel -> placement -> batch stamp into one root.
    BuildingStampBatchRequest batch;
    batch.rootId = "integration-root";
    batch.layerId = "Opaque";
    batch.placements.push_back(resPlacement);
    batch.placements.push_back(relPlacement);
    const BuildingStampBatchResult pre = BuildingBatchStamper::preflight(batch);
    CHECK(pre.success);
    CHECK(pre.aggregateBounds.valid);
    for (const BuildingStampItemResult& item : pre.items)
        CHECK(pre.aggregateBounds.contains(item.worldBounds));
    CHECK(pre.costEstimate.totalOperations ==
          resPlacement.modelDocument->operations.size() +
              relPlacement.modelDocument->operations.size());

    std::cout << "[A2][bench] integration models=" << batch.placements.size()
              << " operations=" << pre.costEstimate.totalOperations
              << " rootLength=" << pre.rootLength
              << " worstCaseNodesUpperBound="
              << pre.costEstimate.worstCaseNodesUpperBound << "\n";

    {
        Octree tree(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const auto start = std::chrono::steady_clock::now();
        const BuildingStampBatchResult stamped =
            BuildingBatchStamper::stamp(tree, noop, noop, batch);
        const double totalMs = elapsedMs(start);
        CHECK(stamped.success && stamped.targetMutated);
        CHECK(stamped.stampedItemCount == 2);
        const TreeDigest d = digest(tree);
        const OctreeMemoryStats stats = tree.memoryStats();
        CHECK(d.nodes > 100);
        CHECK(sampleInside(tree, glm::vec3(-8.0f, 1.0f, 0.0f), 5.0f));
        std::cout << "[A2][bench] integration batchMs=" << totalMs
                  << " item0Ms=" << stamped.items[0].stampMilliseconds
                  << " item1Ms=" << stamped.items[1].stampMilliseconds
                  << " rootMin=(" << tree.getMin().x << "," << tree.getMin().y
                  << "," << tree.getMin().z << ")"
                  << " rootLength=" << tree.getLengthX()
                  << " nodes=" << stats.nodeLive
                  << " reservedBytes=" << stats.reservedBytes
                  << " usedBytes=" << stats.usedBytes
                  << " peakRssKiB=" << peakResidentKiB() << "\n";
    }

    // Representative performance comparison: legacy single stamp, legacy
    // multiple resetting stamps (diagnostic reset problem) and new batch path.
    auto timingDocA = makeUnitBox("bench-a", 10.0f);
    auto timingDocB = makeBoxDocument("bench-b", glm::vec3(0.0f),
                                      glm::vec3(1.5f, 0.8f, 1.0f),
                                      glm::vec3(-6.0f), 12.0f, 0.5f);
    BuildingStampBatchRequest timingBatch;
    timingBatch.rootId = "bench-root";
    timingBatch.layerId = "Opaque";
    timingBatch.placements.push_back(makePlacement(
        "bench-a", "house", timingDocA, glm::dvec3(-10.0, 0.0, 0.0),
        glm::radians(25.0)));
    timingBatch.placements.push_back(makePlacement(
        "bench-b", "house", timingDocB, glm::dvec3(10.0, 0.0, 3.0),
        glm::radians(-40.0)));
    // Legacy single stamp.
    {
        Octree tree(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const auto start = std::chrono::steady_clock::now();
        std::string stampError;
        CHECK(timingDocA->stamp(tree, noop, noop, glm::vec3(0.0f), 0.0f,
                                &stampError));
        const double ms = elapsedMs(start);
        const OctreeMemoryStats stats = tree.memoryStats();
        std::cout << "[A2][bench] legacySingle doc=bench-a ms=" << ms
                  << " nodes=" << stats.nodeLive
                  << " reservedBytes=" << stats.reservedBytes << "\n";
    }
    // Legacy multiple resetting stamps (diagnostic only; not a production
    // strategy because the second call erases the first building).
    {
        Octree tree(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const auto start = std::chrono::steady_clock::now();
        std::string stampError;
        CHECK(timingDocA->stamp(tree, noop, noop, glm::vec3(-10.0f, 0.0f, 0.0f),
                                0.0f, &stampError));
        const double firstMs = elapsedMs(start);
        const auto secondStart = std::chrono::steady_clock::now();
        CHECK(timingDocB->stamp(tree, noop, noop, glm::vec3(10.0f, 0.0f, 0.0f),
                                0.0f, &stampError));
        const double secondMs = elapsedMs(secondStart);
        const OctreeMemoryStats stats = tree.memoryStats();
        CHECK(sampleOutside(tree, glm::vec3(-10.0f, 0.0f, 0.0f), 0.2f));
        std::cout << "[A2][bench] legacyMultipleStamps doc0Ms=" << firstMs
                  << " doc1Ms=" << secondMs << " retainedBuildings=1"
                  << " nodes=" << stats.nodeLive
                  << " reservedBytes=" << stats.reservedBytes << "\n";
    }
    // New batch path (preflight + one configure/reset + non-resetting stamps).
    {
        const auto preflightStart = std::chrono::steady_clock::now();
        const BuildingStampBatchResult preflight =
            BuildingBatchStamper::preflight(timingBatch);
        const double preflightMs = elapsedMs(preflightStart);
        CHECK(preflight.success);
        Octree tree(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
        const auto start = std::chrono::steady_clock::now();
        const BuildingStampBatchResult stamped =
            BuildingBatchStamper::stamp(tree, noop, noop, timingBatch);
        const double totalMs = elapsedMs(start);
        CHECK(stamped.success && stamped.stampedItemCount == 2);
        CHECK(sampleInside(tree, glm::vec3(-10.0f, 0.0f, 0.0f)));
        CHECK(sampleInside(tree, glm::vec3(10.0f, 0.0f, 3.0f), 0.6f));
        const OctreeMemoryStats stats = tree.memoryStats();
        std::cout << "[A2][bench] batchPreflightMs=" << preflightMs
                  << " batchTotalMs=" << totalMs
                  << " item0Ms=" << stamped.items[0].stampMilliseconds
                  << " item1Ms=" << stamped.items[1].stampMilliseconds
                  << " retainedBuildings=2"
                  << " nodes=" << stats.nodeLive
                  << " reservedBytes=" << stats.reservedBytes
                  << " usedBytes=" << stats.usedBytes
                  << " rootLength=" << tree.getLengthX()
                  << " peakRssKiB=" << peakResidentKiB() << "\n";
    }
    std::cout << "[A2][bench] peakRssKiB=" << peakResidentKiB() << "\n";
}

// ── Legacy regression tests ─────────────────────────────────────────────────
void testLegacyRegressions() {
    Handler noop = makeNoop();
    std::string error;
    // RoundedBox .vkmodel validation/serialization/stamping (legacy stamp and
    // non-resetting stampInto).
    const std::string roundedJson =
        "{"
        "\"format\":\"vulkan-model\",\"version\":1,"
        "\"metadata\":{\"name\":\"Rounded\"},"
        "\"comments\":[\"rounded box group\"],"
        "\"modelType\":\"rounded-legacy\","
        "\"dimensions\":{\"width\":2,\"height\":2,\"depth\":2},"
        "\"bounds\":{\"rootOffset\":[-3,-3,-3],\"rootLength\":6,"
        "\"simplifier\":0.05,\"defaultPainterScale\":1.0,\"defaultTile\":0.5},"
        "\"materials\":{\"stone\":{\"base\":0,\"hsv\":[0.1,0.2,0.6],"
        "\"procedural\":true}},"
        "\"operations\":[{\"op\":\"add\",\"material\":\"stone\",\"tile\":0.5,"
        "\"shape\":{\"type\":\"roundedBox\",\"center\":[0,0,0],"
        "\"half\":[1,1,1],\"radius\":0.25}}],"
        "\"impostor\":{\"seed\":1,\"height\":2,\"handoffDistance\":60,"
        "\"solids\":[{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1],"
        "\"color\":[0.5,0.5,0.5]}]}"
        "}";
    ModelDocument rounded;
    CHECK(rounded.deserialize(roundedJson, &error));
    CHECK(rounded.validate(&error));
    const std::string roundedSerialized = rounded.serialize();
    ModelDocument roundedRound;
    CHECK(roundedRound.deserialize(roundedSerialized, &error));
    CHECK(roundedRound.serialize() == roundedSerialized);
    CHECK(roundedRound.contentHash() == rounded.contentHash());
    Octree roundedTree(BoundingCube(glm::vec3(0.0f), 10.0f), 8.0f);
    CHECK(rounded.stamp(roundedTree, noop, noop, glm::vec3(0.0f), 0.0f,
                        &error));
    const TreeDigest roundedLegacy = digest(roundedTree);
    CHECK(roundedLegacy.nodes > 1);
    CHECK(sampleInside(roundedTree, glm::vec3(0.0f), 0.5f));
    configureRoot(roundedTree, glm::vec3(-3.0f), 6.0f);
    CHECK(rounded.stampInto(roundedTree, noop, noop, glm::vec3(0.0f), 0.0f,
                            &error));
    CHECK(sampleInside(roundedTree, glm::vec3(0.0f), 0.5f));
    // Model library loading + landmark asset validation.
    ModelDocumentLibrary library;
    CHECK(library.loadBuiltins(&error));
    CHECK(library.documents().size() == 173);
    const ModelDocument* landmark = library.findByType("cristo-rei");
    CHECK(landmark != nullptr);
    if (landmark) {
        CHECK(landmark->validate(&error));
        CHECK(!landmark->operations.empty());
    }
    // Built-in civilization lab scenes/recipes still parse with their names.
    for (const char* path : {"assets/scenes/architecture-lab.vkscene",
                             "assets/scenes/religious-architecture-lab.vkscene"}) {
        SceneDocument scene;
        CHECK(scene.loadFromFile(path, &error));
        std::string kind;
        documentJsonReadString(scene.sceneConfiguration, "sceneKind", kind);
        if (kind == "architecture-lab") {
            const geojson::Value* cfg = scene.configObject("architectureLab");
            CHECK(cfg != nullptr);
            ArchitectureLabRecipe recipe;
            if (cfg) CHECK(recipe.fromJson(*cfg));
            CHECK(!recipe.entries.empty());
        } else if (kind == "religious-architecture-lab") {
            const geojson::Value* cfg = scene.configObject("religiousLab");
            CHECK(cfg != nullptr);
            ReligiousLabRecipe recipe;
            if (cfg) CHECK(recipe.fromJson(*cfg));
            CHECK(!recipe.entries.empty());
        }
    }
}

}  // namespace

int main() {
    testTransformsAndBounds();
    std::cout << "[A2] transforms/bounds section checks=" << gChecks
              << " failures=" << gFailures << "\n";
    testNonResettingStamp();
    std::cout << "[A2] non-resetting section checks=" << gChecks
              << " failures=" << gFailures << "\n";
    testBatchStamp();
    std::cout << "[A2] batch section checks=" << gChecks
              << " failures=" << gFailures << "\n";
    testMultiRoot();
    std::cout << "[A2] multi-root section checks=" << gChecks
              << " failures=" << gFailures << "\n";
    testA1IntegrationAndBenchmark();
    std::cout << "[A2] A1 integration section checks=" << gChecks
              << " failures=" << gFailures << "\n";
    testLegacyRegressions();
    std::cout << "[A2] legacy regression section checks=" << gChecks
              << " failures=" << gFailures << "\n";
    if (gFailures == 0) {
        std::printf("ok: building placement test (%d checks, 0 failures)\n",
                    gChecks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", gFailures, gChecks);
    return 1;
}
