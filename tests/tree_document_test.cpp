// CPU contract test for `.vktree`, `.vkfoliage`, authored tree assets and the
// generated `.vkmodel` documents. `--generate-assets [root]` (re)writes the
// nine canonical biome tree assets from the tree generator snapshot.
#include <algorithm>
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
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"
#include "src/world/trees/TreeExportStats.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include <chrono>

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
                "Its botanical skeleton, roots, foliage clusters, damage and "
                "features are stored as a precomputed editor snapshot; runtime "
                "loads it without re-running generation or botanical passes.";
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
                ".vktree: tapered-capsule trunk/branches/roots, trunk detail and "
                "leaf/feature proxy volumes with procedural bark/foliage "
                "materials, LOD metadata and impostor solids.";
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


bool generateLibrary(const std::filesystem::path& root) {
    namespace fs = std::filesystem;
    const auto entries = tree::TreeValidationCatalog::entries();
    std::error_code ec;
    fs::create_directories(root / "assets" / "trees" / "library", ec);
    fs::create_directories(root / "assets" / "models" / "trees" / "library", ec);
    double totalGenerationMs = 0.0;
    double totalExportMs = 0.0;
    size_t totalModelBytes = 0;
    size_t totalTreeBytes = 0;
    int generated = 0;
    for (const tree::TreeValidationEntry& entry : entries) {
        const auto startGen = std::chrono::steady_clock::now();
        tree::TreeParameters params = tree::treeSpecimenParameters(
            entry.species, entry.ageStage, entry.seed, entry.season, 1.0f);
        params.attractorCount = std::min(params.attractorCount, 520);
        params.maxIterations = std::min(params.maxIterations, 260);
        params.maxNodes = std::min(params.maxNodes, 340);
        params.foliage.maxClusters = std::min(params.foliage.maxClusters, 190);
        params.maxFeatures = std::min(params.maxFeatures, 24);
        tree::TreeHandler handler;
        handler.params = params;
        handler.generate();
        const double genMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - startGen).count();
        totalGenerationMs += genMs;
        const int trunkMaterial = std::clamp(params.barkMaterialBase, 0,
            static_cast<int>(kProceduralTextureBaseCount) - 1);
        const auto placementArray =
            treebiome::placementProfile(treebiome::Family::Cork).materials;
        std::vector<int> placementMaterials(placementArray.begin(),
                                            placementArray.end());
        const fs::path treePath(entry.treePath);
        const fs::path treeDir = treePath.parent_path();
        const fs::path foliageRelative = fs::path("foliage") /
            (entry.treeType + ".vkfoliage");
        const std::string modelRelative = "../../../models/trees/library/" +
            entry.speciesSlug + "/" + entry.treeType + ".vkmodel";
        const std::string familySlug = [&]() {
            switch (entry.species) {
                case tree::TreeSpeciesId::MaritimePine:
                case tree::TreeSpeciesId::StonePine:
                case tree::TreeSpeciesId::Cypress:
                case tree::TreeSpeciesId::GenericConifer:
                case tree::TreeSpeciesId::MadeiraJuniper:
                    return std::string("pine");
                case tree::TreeSpeciesId::Willow:
                case tree::TreeSpeciesId::Olive:
                case tree::TreeSpeciesId::Eucalyptus:
                case tree::TreeSpeciesId::MadeiraHeather:
                    return std::string("eucalyptus");
                default:
                    return std::string("cork-oak");
            }
        }();
        TreeDocument document = TreeDocument::fromHandler(
            handler, entry.treeType, entry.layerName, familySlug,
            entry.worldHeight, trunkMaterial, placementMaterials,
            foliageRelative.generic_string());
        document.description =
            "Tree Lab validation asset for " + std::string(tree::treeSpeciesName(entry.species)) +
            " (" + tree::treeSpeciesLatinName(entry.species) + ") at the " +
            treeAgeStageName(entry.ageStage) + " stage. Precomputed skeleton, "
            "roots, foliage, botanical features and cavities; no runtime growth.";
        document.modelPath = modelRelative;
        document.foliage.name = entry.treeType + " Foliage";
        document.foliage.description =
            "Botanical foliage profile for " + entry.treeType + ".";
        std::string error;
        const fs::path foliagePath = root / entry.foliagePath;
        if (!document.foliage.saveToFile(foliagePath.string(), &error)) {
            std::fprintf(stderr, "library foliage save failed (%s): %s\n",
                         entry.foliagePath.c_str(), error.c_str());
            return false;
        }
        const fs::path treeFile = root / entry.treePath;
        if (!document.saveToFile(treeFile.string(), &error)) {
            std::fprintf(stderr, "library tree save failed (%s): %s\n",
                         entry.treePath.c_str(), error.c_str());
            return false;
        }
        const auto exportStart = std::chrono::steady_clock::now();
        ModelDocument model = document.toModel();
        model.description =
            "Precomputed botanical SDF model for " + entry.treeType + ": "
            "trunk, branches, roots, foliage clusters, flowers/fruits, cavities, "
            "LOD metadata and impostor solids.";
        const fs::path modelFile = root / entry.modelPath;
        if (!model.saveToFile(modelFile.string(), &error)) {
            std::fprintf(stderr, "library model save failed (%s): %s\n",
                         entry.modelPath.c_str(), error.c_str());
            return false;
        }
        const double exportMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - exportStart).count();
        totalExportMs += exportMs;
        std::error_code sizeEc;
        const auto treeBytes = fs::file_size(treeFile, sizeEc);
        const auto modelBytes = fs::file_size(modelFile, sizeEc);
        totalTreeBytes += static_cast<size_t>(treeBytes);
        totalModelBytes += static_cast<size_t>(modelBytes);
        const tree::TreeExportStats stats =
            tree::TreeExportStats::compute(document, model, exportMs);
        std::printf("library %-36s gen=%6.1fms export=%5.1fms nodes=%4d "
                    "roots=%3d foliage=%3d features=%2d cavities=%d "
                    "ops=%4d tree=%6zuB model=%7zuB hash=%016llx\n",
                    entry.treeType.c_str(), genMs, exportMs, handler.stats.nodes,
                    handler.stats.rootNodes, handler.stats.foliageClusters,
                    handler.stats.features, handler.stats.cavities,
                    static_cast<int>(model.operations.size()),
                    static_cast<size_t>(treeBytes),
                    static_cast<size_t>(modelBytes),
                    static_cast<unsigned long long>(stats.contentHash));
        ++generated;
    }
    std::string error;
    const fs::path manifestPath = root / "assets" / "trees" / "library" /
        "validation-catalogue.json";
    if (!tree::TreeValidationCatalog::writeManifest(manifestPath.string(),
                                                    &error)) {
        std::fprintf(stderr, "validation manifest failed: %s\n", error.c_str());
        return false;
    }
    std::printf("library generated %d trees: generation %.1f ms, export %.1f ms, "
                "tree bytes %zu, model bytes %zu, manifest %s\n",
                generated, totalGenerationMs, totalExportMs,
                totalTreeBytes, totalModelBytes,
                manifestPath.generic_string().c_str());
    return true;
}
}  // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc >= 2 && std::string(argv[1]) == "--generate-assets") {
        const fs::path root = argc >= 3 ? fs::path(argv[2]) : fs::path(".");
        return generateAssets(root) ? 0 : 1;
    }
    if (argc >= 2 && std::string(argv[1]) == "--generate-library") {
        const fs::path root = argc >= 3 ? fs::path(argv[2]) : fs::path(".");
        return generateLibrary(root) ? 0 : 1;
    }
    if (argc >= 2 && std::string(argv[1]) == "--generate-all") {
        const fs::path root = argc >= 3 ? fs::path(argv[2]) : fs::path(".");
        return (generateAssets(root) && generateLibrary(root)) ? 0 : 1;
    }

    TreeDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error),
          "built-in .vktree library loads: " + error);
    check(library.documents().size() == treebiome::kFamilyCount *
                                            treebiome::kGenerations +
                                            tree::TreeValidationCatalog::entries().size(),
          "nine canonical biome assets plus the 30x5 validation library are discovered");
    for (const tree::TreeValidationEntry& entry :
         tree::TreeValidationCatalog::entries()) {
        check(library.findByType(entry.treeType) != nullptr,
              "validation library tree asset present: " + entry.treeType);
    }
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
                      document.clusters.size() &&
                  static_cast<size_t>(handler.stats.rootNodes) ==
                      document.roots.size() &&
                  static_cast<size_t>(handler.stats.features) ==
                      document.features.size() &&
                  static_cast<size_t>(handler.stats.cavities) ==
                      document.cavities.size(),
              "author handler restores skeleton/root/feature stats: " +
                  document.treeType);

        check(document.parameters.materials.empty(),
              "loaded v1/v2 tree leaves semantic binding empty: " +
                  document.treeType);
        const std::string serialized = document.serialize();
        TreeDocument round;
        check(round.deserialize(serialized, &error) &&
                  round.serialize() == serialized,
              "tree canonical serialization round-trips: " + document.treeType);
        check(round.parameters.materials.empty(),
              "v2 round-trip leaves semantic binding empty: " + document.treeType);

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

    // In-memory species default binding is intentionally not persisted by v2
    // document formats (deferred to the document v3 task).
    {
        tree::TreeHandler handler;
        handler.params = tree::treeSpeciesParameters(
            tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
        handler.generate();
        TreeDocument document = TreeDocument::fromHandler(
            handler, "binding-roundtrip", "Binding Roundtrip", "cork-oak",
            12.0f, 30, {30}, "foliage/binding-roundtrip.vkfoliage");
        check(!document.parameters.materials.empty(),
              "in-memory species snapshot has semantic binding before export");
        const std::string serialized = document.serialize();
        TreeDocument parsed;
        check(parsed.deserialize(serialized, &error) &&
                  parsed.serialize() == serialized,
              "v2 canonical serialization unchanged with semantic binding: " + error);
        check(parsed.parameters.materials.empty(),
              "v2 serialization does not persist in-memory semantic binding");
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
