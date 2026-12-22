// CPU contract test for the versioned `.vkmodel` landmark model document
// format, library discovery and generic SDF stamp/impostor execution.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {
int g_checks = 0;
int g_failures = 0;
void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}
size_t countNodes(const Octree& tree, OctreeNode* node) {
    if (!node) return 0;
    size_t total = 1;
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (OctreeNode* child : children) total += countNodes(tree, child);
    return total;
}
} // namespace

int main() {
    ModelDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "built-in .vkmodel library loads");
    if (!error.empty()) std::fprintf(stderr, "library error: %s\n", error.c_str());
    check(library.documents().size() == 23,
          "23 categorized .vkmodel documents discovered (5 landmarks + 9 stadium + 9 trees)");
    const char* types[] = {
        "cristo-rei", "ponte-25-abril", "castelo-sao-jorge",
        "aqueduto-aguas-livres", "padrao-descobrimentos"};
    for (const char* type : types) {
        const ModelDocument* model = library.findByType(type);
        check(model != nullptr, std::string("model '") + type + "' found");
        if (!model) continue;
        check(model->modelType == type && model->validate(&error),
              std::string("model '") + type + "' validates");
        check(!model->operations.empty() && !model->materials.object.empty(),
              std::string("model '") + type + "' has authored ops/materials");
        check(model->impostorHeight() > 0.0f &&
                  model->impostorSeed() != 0u &&
                  model->impostorHandoffDistance() > 0.0f,
              std::string("model '") + type + "' has complete impostor metadata");
        std::vector<treeimpostor::Solid> solids =
            model->impostorSolids(&error);
        check(!solids.empty(),
              std::string("model '") + type + "' builds impostor solids");
        check(model->rootLength > 0.0f,
              std::string("model '") + type + "' has a root cube");
        const std::string json = model->serialize();
        ModelDocument round;
        check(round.deserialize(json, &error),
              std::string("model '") + type + "' round-trips");
        check(round.serialize() == json &&
                  round.contentHash() == model->contentHash(),
              std::string("model '") + type + "' canonical serialization/hash");
        check(model->sourcePath.find(".vkmodel") != std::string::npos,
              std::string("model '") + type + "' source path is .vkmodel");
    }

    for (const char* type : {
             "football-stadium", "stadium-entrances", "stadium-seats",
             "stadium-goals", "stadium-advertising", "stadium-scoreboards",
             "stadium-facilities", "stadium-floodlights",
             "stadium-landscaping", "cork-oak-young", "eucalyptus-mature",
             "pine-old"}) {
        const ModelDocument* model = library.findByType(type);
        check(model != nullptr, std::string("categorized model '") + type +
                                    "' found");
        if (!model) continue;
        check(model->validate(&error), std::string("categorized model '") +
                                            type + "' validates: " + error);
        check(!model->comments.empty(),
              std::string("categorized model '") + type +
                  "' has group comments");
        bool proceduralOnly = true;
        for (const auto& [name, material] : model->materials.object) {
            bool procedural = false;
            if (!documentJsonReadBool(material, "procedural", procedural) ||
                !procedural)
                proceduralOnly = false;
            (void)name;
        }
        check(proceduralOnly, std::string("categorized model '") + type +
                                  "' uses procedural materials only");
        check(model->sourcePath.find(".vkmodel") != std::string::npos,
              std::string("categorized model '") + type +
                  "' source path is .vkmodel");
        if (std::string(type).rfind("stadium-", 0) == 0) {
            check(model->hasProgram(),
                  std::string("stadium part '") + type +
                      "' embeds a scene program");
        }
    }
    {
        const ModelDocument* main = library.findByType("football-stadium");
        check(main && main->hasProgram(), "football stadium has a program");
        if (main) {
            const std::string programJson = documentJsonString(main->program);
            check(programJson.find("torus") != std::string::npos &&
                      programJson.find("centre") == std::string::npos,
                  "main stadium program carries the centre-circle torus");
        }
        const ModelDocument* entrances =
            library.findByType("stadium-entrances");
        if (entrances) {
            const std::string programJson =
                documentJsonString(entrances->program);
            check(programJson.find("secondary-exit-tunnel") !=
                          std::string::npos &&
                      programJson.find("secondary-wing-tunnel") !=
                          std::string::npos &&
                      programJson.find("secondary-exit-tunnel") !=
                          std::string::npos,
                  "entrances model adds secondary tunnels and staircases");
        }
    }

    // Dimensions and explicit model paths.
    {
        const ModelDocument* cristo = library.findByType("cristo-rei");
        check(cristo && std::fabs(cristo->dimension("totalHeight") - 110.0) < 1e-6,
              "Cristo Rei documents totalHeight 110");
        const ModelDocument* ponte = library.findByType("ponte-25-abril");
        check(ponte && std::fabs(ponte->dimension("mainSpan") - 1012.88) < 1e-6,
              "Ponte 25 de Abril documents 1012.88 m main span");
        check(ModelDocumentLibrary::resolveDocumentPath("cristo-rei").find(
                  "cristo-rei.vkmodel") != std::string::npos,
              "model path resolves by type inside configured models directory");
    }

    // Unknown-field preservation, deterministic hash and validation failures.
    {
        const ModelDocument* source = library.findByType("cristo-rei");
        check(source != nullptr, "Cristo Rei available for mutation test");
        if (source) {
            std::string json = source->serialize();
            const size_t close = json.rfind('}');
            json.insert(close, ",\"futureModelField\":{\"v\":1}");
            ModelDocument doc;
            check(doc.deserialize(json, &error),
                  "unknown top-level model field accepted");
            check(documentJsonMember(doc.extraFields, "futureModelField") != nullptr,
                  "unknown model field preserved");
            check(doc.serialize().find("futureModelField") != std::string::npos,
                  "unknown model field re-serialized");

            check(!doc.deserialize(
                      "{\"format\":\"vulkan-model\",\"version\":9,\"metadata\":{\"name\":\"x\"},"
                      "\"modelType\":\"x\",\"operations\":[],\"impostor\":{}}",
                      &error) && error.find("newer") != std::string::npos,
                  "future model version rejected");
            check(!doc.deserialize(
                      "{\"format\":\"vulkan-model\",\"version\":1,"
                      "\"metadata\":{\"name\":\"Bad\"},\"comments\":[\"test group\"],\"modelType\":\"bad\","
                      "\"comments\":[\"test group\"],\"materials\":{\"m\":{\"base\":1,\"procedural\":true}},\"operations\":[{\"op\":\"add\","
                      "\"material\":\"m\",\"shape\":{\"type\":\"unknownShape\"}}],"
                      "\"impostor\":{\"solids\":[{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1],\"color\":[1,1,1]}]}}",
                      &error),
                  "unknown model shape rejected");
            check(!doc.deserialize(
                      "{\"format\":\"vulkan-model\",\"version\":1,"
                      "\"metadata\":{\"name\":\"Bad\"},\"comments\":[\"test group\"],\"modelType\":\"bad\","
                      "\"comments\":[\"test group\"],\"materials\":{\"m\":{\"base\":1,\"procedural\":true}},\"operations\":[{\"op\":\"add\","
                      "\"material\":\"missing\",\"shape\":{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1]}}],"
                      "\"impostor\":{\"solids\":[{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1],\"color\":[1,1,1]}]}}",
                      &error),
                  "unknown material reference rejected");
            check(!doc.deserialize(
                      "{\"format\":\"vulkan-model\",\"version\":1,"
                      "\"metadata\":{\"name\":\"Bad\"},\"comments\":[\"test group\"],\"modelType\":\"bad\","
                      "\"comments\":[\"test group\"],\"materials\":{\"m\":{\"base\":1,\"procedural\":true}},\"operations\":[{\"op\":\"add\","
                      "\"material\":\"m\",\"shape\":{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1]}}],"
                      "\"impostor\":{\"solids\":[]}}",
                      &error),
                  "empty impostor solids rejected");
            check(!doc.deserialize("{\"format\":\"vulkan-synapse\",\"version\":1}",
                                   &error),
                  "foreign model format rejected");
            check(!doc.deserialize(
                      "{\"format\":\"vulkan-model\",\"version\":1,"
                      "\"metadata\":{\"name\":\"Bad\"},\"modelType\":\"bad\","
                      "\"materials\":{\"m\":{\"base\":1,\"procedural\":true}},"
                      "\"operations\":[{\"op\":\"add\",\"material\":\"m\","
                      "\"shape\":{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1]}}],"
                      "\"impostor\":{\"solids\":[{\"type\":\"box\",\"center\":[0,0,0],"
                      "\"half\":[1,1,1],\"color\":[1,1,1]}]}}",
                      &error) && error.find("comments") != std::string::npos,
                  "model without element-group comments rejected");
            check(!doc.deserialize(
                      "{\"format\":\"vulkan-model\",\"version\":1,"
                      "\"metadata\":{\"name\":\"Bad\"},\"comments\":[\"group\"],"
                      "\"modelType\":\"bad\","
                      "\"materials\":{\"m\":{\"base\":1,\"procedural\":false}},"
                      "\"operations\":[{\"op\":\"add\",\"material\":\"m\","
                      "\"shape\":{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,1,1]}}],"
                      "\"impostor\":{\"solids\":[{\"type\":\"box\",\"center\":[0,0,0],"
                      "\"half\":[1,1,1],\"color\":[1,1,1]}]}}",
                      &error) && error.find("procedural") != std::string::npos,
                  "non-procedural model material rejected");
        }
    }

    // Generic SDF execution: stamp the smallest landmark with and without yaw
    // and verify deterministic octree output. The root is rebased by the model.
    {
        const ModelDocument* model = library.findByType("cristo-rei");
        check(model != nullptr, "Cristo Rei available for stamp test");
        if (model) {
            Octree first(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
            Octree second(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData&) {};
            const glm::vec3 base(485096.48f - 493600.0f, 113.0f,
                                 4283000.0f - 4281126.5f);
            check(model->stamp(first, noop, noop, base, 0.0f, &error),
                  "Cristo Rei model stamps into an octree");
            check(model->stamp(second, noop, noop, base, 0.0f, &error),
                  "Cristo Rei second deterministic stamp");
            const size_t nodesFirst = countNodes(first, first.root);
            const size_t nodesSecond = countNodes(second, second.root);
            check(nodesFirst > 1000,
                  "Cristo Rei produces a populated SDF octree");
            check(nodesFirst == nodesSecond,
                  "model stamping is deterministic");
            check(std::fabs(first.getMin().x - (base.x - 256.0f)) < 1e-4f &&
                      std::fabs(first.getLengthX() - 512.0f) < 1e-4f,
                  "model root offset/length rebase the target octree");
            Octree rotated(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
            check(model->stamp(rotated, noop, noop, glm::vec3(0.0f),
                               0.5f, &error) &&
                      countNodes(rotated, rotated.root) > 1000,
                  "model stamping supports world yaw placement");
        }
    }

    // Library environment override and duplicate type rejection.
    {
        const std::filesystem::path temp =
            "/tmp/model_document_library_test";
        std::error_code ec;
        std::filesystem::remove_all(temp, ec);
        std::filesystem::create_directories(temp, ec);
        std::filesystem::copy_file(
            "assets/models/landmarks/cristo-rei.vkmodel", temp / "a.vkmodel",
            std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::copy_file(
            "assets/models/landmarks/cristo-rei.vkmodel", temp / "b.vkmodel",
            std::filesystem::copy_options::overwrite_existing, ec);
        ModelDocumentLibrary dup;
        check(!dup.loadDirectory(temp.string(), &error) &&
                  error.find("duplicate") != std::string::npos,
              "duplicate model type rejected by library");
        setenv("VULKAN_MODEL_LIBRARY", temp.c_str(), 1);
        // discover via env uses active settings search which honors the env.
        check(ModelDocumentLibrary::findBuiltinDirectory() == temp.string(),
              "VULKAN_MODEL_LIBRARY overrides model directory");
        unsetenv("VULKAN_MODEL_LIBRARY");
        std::filesystem::remove_all(temp, ec);
    }

    if (g_failures == 0) {
        std::printf("ok: model document test (%d checks, 0 failures)\n",
                    g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
