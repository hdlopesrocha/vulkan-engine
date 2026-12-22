// CPU contract test for `.vktree`, `.vkfoliage`, authored tree assets and the
// generated `.vkmodel` documents. `--generate-assets [root]` (re)writes the
// nine canonical biome tree assets from the tree generator snapshot.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/document/FoliageDocument.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/document/TreeDocumentLibrary.hpp"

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

bool generateAssets(const std::filesystem::path& root) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(root / "assets" / "trees" / "foliage", ec);
    fs::create_directories(root / "assets" / "models" / "trees", ec);
    if (ec) {
        std::fprintf(stderr, "cannot create tree asset folders: %s\n",
                     ec.message().c_str());
        return false;
    }
    for (size_t familyIndex = 0; familyIndex < treebiome::kFamilyCount;
         ++familyIndex) {
        const auto family = static_cast<treebiome::Family>(familyIndex);
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            tree::TreeHandler handler;
            handler.params = treebiome::parameters(family, generation);
            handler.generate();
            const std::string type = treebiome::treeTypeName(family, generation);
            const std::string layer = treebiome::layerName(family, generation);
            const std::string familySlug = treebiome::familySlug(family);
            const std::string foliageRelative = "foliage/" + type + ".vkfoliage";
            const std::string modelRelative = "../models/trees/" + type + ".vkmodel";
            const auto placementArray = treebiome::placementProfile(family).materials;
            std::vector<int> placementMaterials(placementArray.begin(),
                                                placementArray.end());
            TreeDocument document = TreeDocument::fromHandler(
                handler, type, layer, familySlug,
                treebiome::worldHeight(family, generation),
                treebiome::trunkMaterial(family),
                placementMaterials,
                foliageRelative);
            document.description =
                "Authored " + layer + " tree asset for the scene biome forest. "
                "Its skeleton and foliage clusters are stored as an editor "
                "snapshot; runtime loads it without re-running space colonization.";
            document.modelPath = modelRelative;
            document.foliage.name = type + " Foliage";
            document.foliage.description =
                "Foliage parameter set referenced by " + type + ".vktree.";
            std::string error;
            if (!document.foliage.saveToFile(
                    (root / "assets" / "trees" / foliageRelative).string(),
                    &error)) {
                std::fprintf(stderr, "foliage save failed: %s\n", error.c_str());
                return false;
            }
            if (!document.saveToFile(
                    (root / "assets" / "trees" / (type + ".vktree")).string(),
                    &error)) {
                std::fprintf(stderr, "tree save failed: %s\n", error.c_str());
                return false;
            }
            ModelDocument model = document.toModel();
            model.description =
                "Procedural SDF model generated from " + type +
                ".vktree: tapered-capsule branches and leaf-cluster proxy volumes "
                "with procedural bark/foliage materials and impostor solids.";
            if (!model.saveToFile(
                    (root / "assets" / "models" / "trees" / (type + ".vkmodel"))
                        .string(),
                    &error)) {
                std::fprintf(stderr, "model save failed: %s\n", error.c_str());
                return false;
            }
            std::printf("generated %s (%d nodes, %d clusters)\n", type.c_str(),
                        handler.stats.nodes, handler.stats.foliageClusters);
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc >= 2 && std::string(argv[1]) == "--generate-assets") {
        const fs::path root = argc >= 3 ? fs::path(argv[2]) : fs::path(".");
        return generateAssets(root) ? 0 : 1;
    }

    TreeDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error),
          "built-in .vktree library loads: " + error);
    check(library.documents().size() == treebiome::kFamilyCount *
                                            treebiome::kGenerations,
          "nine authored biome .vktree documents discovered");
    check(library.findByType("cork-oak-young") != nullptr,
          "cork-oak-young tree asset found");
    check(library.findByLayerName("Pine - Old") != nullptr,
          "Pine - Old layer maps to an authored tree asset");

    ModelDocumentLibrary modelLibrary;
    std::string modelError;
    check(modelLibrary.loadBuiltins(&modelError),
          "recursive model library loads: " + modelError);
    for (const TreeDocument& document : library.documents()) {
        check(document.validate(&error),
              "tree validates: " + document.treeType + " " + error);
        check(document.hasFoliage && document.foliage.validate(&error),
              "tree foliage loads/validates: " + document.treeType + " " + error);
        check(document.nodes.size() > 1,
              "tree has an authored skeleton: " + document.treeType);
        check(!document.foliagePath.empty() &&
                  document.foliagePath.find(".vkfoliage") != std::string::npos,
              "tree references a .vkfoliage: " + document.treeType);
        check(document.modelPath.find(".vkmodel") != std::string::npos,
              "tree references a generated .vkmodel: " + document.treeType);

        tree::TreeHandler handler = document.buildHandler();
        check(static_cast<size_t>(handler.stats.nodes) == document.nodes.size() &&
                  static_cast<size_t>(handler.stats.foliageClusters) ==
                      document.clusters.size(),
              "author handler restores skeleton stats: " + document.treeType);

        const std::string serialized = document.serialize();
        TreeDocument round;
        check(round.deserialize(serialized, &error) &&
                  round.serialize() == serialized,
              "tree canonical serialization round-trips: " + document.treeType);

        const ModelDocument* model = modelLibrary.findByType(document.treeType);
        check(model != nullptr,
              "generated tree model discovered: " + document.treeType);
        if (model) {
            check(model->validate(&error),
                  "generated tree model validates: " + document.treeType + " " +
                      error);
            check(!model->comments.empty(),
                  "generated tree model has element-group comments: " +
                      document.treeType);
            check(model->hasProgram() || !model->operations.empty(),
                  "generated tree model has operations: " + document.treeType);
            bool allProcedural = true;
            for (const auto& [name, material] : model->materials.object) {
                bool procedural = false;
                if (!documentJsonReadBool(material, "procedural", procedural) ||
                    !procedural)
                    allProcedural = false;
            }
            check(allProcedural,
                  "generated tree model materials are procedural: " +
                      document.treeType);
        }
    }

    // Foliage document round-trip.
    {
        FoliageDocument foliage;
        foliage.name = "Roundtrip";
        foliage.parameters.density = 0.42f;
        foliage.parameters.seed = 99;
        foliage.parameters.shape = tree::FoliageShape::Lobed;
        const std::string json = foliage.serialize();
        FoliageDocument parsed;
        check(parsed.deserialize(json, &error), "foliage round-trips: " + error);
        check(parsed.parameters == foliage.parameters,
              "foliage parameters preserved");
        check(!parsed.deserialize("{\"format\":\"other\",\"version\":1}", &error),
              "foreign foliage format rejected");
    }

    // Export/import through the filesystem: a .vktree writes its .vkfoliage
    // sidecar and reloads with the skeleton intact.
    {
        const fs::path temp = "/tmp/tree_document_test";
        std::error_code ec;
        fs::remove_all(temp, ec);
        fs::create_directories(temp / "foliage", ec);
        const TreeDocument* source = library.findByType("cork-oak-young");
        if (source) {
            TreeDocument copy = *source;
            copy.foliagePath = "foliage/roundtrip.vkfoliage";
            check(copy.foliage.saveToFile(
                      (temp / copy.foliagePath).string(), &error),
                  "export foliage sidecar: " + error);
            check(copy.saveToFile((temp / "roundtrip.vktree").string(), &error),
                  "export .vktree: " + error);
            TreeDocument loaded;
            check(loaded.loadFromFile((temp / "roundtrip.vktree").string(),
                                      &error),
                  "import .vktree: " + error);
            check(loaded.nodes.size() == source->nodes.size() &&
                      loaded.clusters.size() == source->clusters.size(),
                  "imported .vktree keeps authored skeleton/clusters");
            check(loaded.foliage.parameters == source->foliage.parameters,
                  "imported .vktree resolves referenced .vkfoliage");
        }
        fs::remove_all(temp, ec);
    }

    if (g_failures == 0) {
        std::printf("ok: tree document test (%d checks, 0 failures)\n", g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
