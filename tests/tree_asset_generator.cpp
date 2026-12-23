// Headless Tree Lab asset generator. Writes authored v2 .vktree + .vkfoliage
// documents and, when requested, precomputed .vkmodel exports through the
// normal TreeDocument -> ModelDocument pipeline (no manual JSON authoring).
//
// Actions:
//   --canonical                       nine canonical biome tree documents
//   --species-library <dir>           species x development-stage documents
//   --validation-library <assetRoot>  species x five stages at catalogue paths
//   --validation-manifest <path>      validation catalogue manifest JSON
// Options:
//   --write-models                    also export .vkmodel for generated trees
//   --root <repoRoot>                 root for canonical asset paths (default .)
//   --species <slug[,slug...]>        filter species by slug
//   --stages <mature|all|name,...>    development stages (default mature)
//   --seasons <summer|all|name,...>   seasonal variants (default summer)
//   --help
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeExportStats.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

struct Options {
    bool canonical = false;
    bool writeModels = false;
    std::filesystem::path root = ".";
    std::filesystem::path speciesLibraryDir;
    std::filesystem::path validationLibraryRoot;
    std::filesystem::path validationManifest;
    std::vector<std::string> speciesFilter;
    std::vector<std::string> stageFilter;
    std::vector<std::string> seasonFilter;
};

std::vector<std::string> splitCsv(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    for (char c : text) {
        if (c == ',') {
            if (!current.empty()) out.push_back(current);
            current.clear();
        } else if (c != ' ') {
            current.push_back(c);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

bool contains(const std::vector<std::string>& list, const std::string& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

std::string stageArg(tree::TreeAgeStage stage) {
    switch (stage) {
        case tree::TreeAgeStage::Sapling: return "sapling";
        case tree::TreeAgeStage::Young: return "young";
        case tree::TreeAgeStage::Mature: return "mature";
        case tree::TreeAgeStage::Old: return "old";
        case tree::TreeAgeStage::Ancient: return "ancient";
        default: return "mature";
    }
}

std::string seasonArg(tree::TreeSeason season) {
    switch (season) {
        case tree::TreeSeason::Spring: return "spring";
        case tree::TreeSeason::Summer: return "summer";
        case tree::TreeSeason::Autumn: return "autumn";
        case tree::TreeSeason::Winter: return "winter";
        default: return "summer";
    }
}

bool stageSelected(const Options& options, tree::TreeAgeStage stage) {
    if (options.stageFilter.empty()) return stage == tree::TreeAgeStage::Mature;
    if (contains(options.stageFilter, "all")) return true;
    return contains(options.stageFilter, stageArg(stage));
}

bool seasonSelected(const Options& options, tree::TreeSeason season) {
    if (options.seasonFilter.empty()) return season == tree::TreeSeason::Summer;
    if (contains(options.seasonFilter, "all")) return true;
    return contains(options.seasonFilter, seasonArg(season));
}

bool speciesSelected(const Options& options, tree::TreeSpeciesId id) {
    if (options.speciesFilter.empty()) return true;
    return contains(options.speciesFilter, treeSpeciesSlug(id));
}

tree::TreeParameters boundedForAsset(tree::TreeParameters p) {
    p.attractorCount = std::min(p.attractorCount, 520);
    p.maxIterations = std::min(p.maxIterations, 260);
    p.maxNodes = std::min(p.maxNodes, 340);
    p.foliage.maxClusters = std::min(p.foliage.maxClusters, 190);
    p.maxFeatures = std::min(p.maxFeatures, 24);
    return p;
}

bool writeTreeAndModel(const std::filesystem::path& treeFile,
                       const std::filesystem::path& foliageFile,
                       const std::filesystem::path& modelFile,
                       const TreeDocument& baseDocument,
                       bool writeModel, std::string* error) {
    TreeDocument document = baseDocument;
    std::error_code ec;
    const auto treeDir = treeFile.parent_path();
    const auto relFoliage = std::filesystem::relative(foliageFile, treeDir, ec);
    if (!ec && !relFoliage.empty()) document.foliagePath = relFoliage.generic_string();
    if (writeModel) {
        const auto relModel = std::filesystem::relative(modelFile, treeDir, ec);
        if (!ec && !relModel.empty()) document.modelPath = relModel.generic_string();
    }
    if (!document.foliage.saveToFile(foliageFile.string(), error)) return false;
    if (!document.saveToFile(treeFile.string(), error)) return false;
    if (writeModel) {
        ModelDocument model = document.toModel();
        if (!model.saveToFile(modelFile.string(), error)) return false;
        tree::TreeExportStats stats = tree::TreeExportStats::compute(document, model);
        std::printf("model %s: %d primitives, %d branches, %d roots, %d foliage, %d features, %d cavities, hash %016llx\n",
                    modelFile.string().c_str(), stats.sdfPrimitives,
                    stats.branches, stats.roots, stats.foliageClusters,
                    stats.botanicalFeatures, stats.cavities,
                    static_cast<unsigned long long>(stats.contentHash));
    }
    return true;
}

bool generateCanonical(const Options& options, std::string* error) {
    const auto root = std::filesystem::absolute(options.root);
    for (size_t familyIndex = 0; familyIndex < treebiome::kFamilyCount; ++familyIndex) {
        const auto family = static_cast<treebiome::Family>(familyIndex);
        for (size_t generation = 0; generation < treebiome::kGenerations; ++generation) {
            tree::TreeHandler handler;
            handler.params = treebiome::parameters(family, generation);
            handler.generate();
            const std::string type = treebiome::treeTypeName(family, generation);
            const std::string layer = treebiome::layerName(family, generation);
            const std::string familySlug = treebiome::familySlug(family);
            const std::string foliageRelative = "foliage/" + type + ".vkfoliage";
            const std::string modelRelative = "../models/trees/" + type + ".vkmodel";
            const auto placementArray = treebiome::placementProfile(family).materials;
            std::vector<int> placement(placementArray.begin(), placementArray.end());
            TreeDocument document = TreeDocument::fromHandler(
                handler, type, layer, familySlug,
                treebiome::worldHeight(family, generation),
                treebiome::trunkMaterial(family), placement, foliageRelative);
            document.description =
                "Authored " + layer + " tree asset for the scene biome forest. "
                "v2 snapshot with botanical trunk/roots/foliage metadata; runtime "
                "loads it without re-running growth or botanical placement.";
            document.modelPath = modelRelative;
            document.foliage.name = type + " Foliage";
            document.foliage.description =
                "Foliage parameter set referenced by " + type + ".vktree.";
            const auto treeFile = root / "assets" / "trees" / (type + ".vktree");
            const auto foliageFile = root / "assets" / "trees" / foliageRelative;
            const auto modelFile = root / "assets" / "models" / "trees" / (type + ".vkmodel");
            std::error_code ec;
            std::filesystem::create_directories(foliageFile.parent_path(), ec);
            if (options.writeModels)
                std::filesystem::create_directories(modelFile.parent_path(), ec);
            if (!writeTreeAndModel(treeFile, foliageFile, modelFile, document,
                                   options.writeModels, error))
                return false;
            std::printf("tree %s: %d nodes, %d roots, %d clusters, %d features%s\n",
                        type.c_str(), handler.stats.nodes, handler.stats.rootNodes,
                        handler.stats.foliageClusters, handler.stats.features,
                        options.writeModels ? " (+ model)" : "");
        }
    }
    return true;
}

bool writeSpeciesAsset(const Options& options, tree::TreeSpeciesId id,
                       tree::TreeAgeStage stage, tree::TreeSeason season, int seed,
                       const std::filesystem::path& treeDir,
                       const std::filesystem::path& foliageDir,
                       const std::filesystem::path& modelDir,
                       const std::string& treeType,
                       const std::string& layerName,
                       const std::string& familySlug,
                       float worldHeight,
                       std::string* error) {
    tree::TreeParameters params = boundedForAsset(tree::treeSpecimenParameters(
        id, stage, seed, season, 1.0f));
    tree::TreeHandler handler;
    handler.params = params;
    handler.generate();
    TreeDocument document = TreeDocument::fromHandler(
        handler, treeType, layerName, familySlug, worldHeight, 30, {3, 22},
        "foliage/" + treeType + ".vkfoliage");
    document.description =
        "Authored Tree Lab botanical asset: " +
        std::string(tree::treeSpeciesName(id)) + " (" +
        tree::treeSpeciesLatinName(id) + "), " +
        tree::treeAgeStageName(stage) + ", " +
        tree::treeSeasonName(season) + ".";
    document.foliage.name = treeType + " Foliage";
    document.foliage.description =
        "Foliage parameter set referenced by " + treeType + ".vktree.";
    const auto treeFile = treeDir / (treeType + ".vktree");
    const auto foliageFile = foliageDir / (treeType + ".vkfoliage");
    const auto modelFile = modelDir / (treeType + ".vkmodel");
    std::error_code ec;
    std::filesystem::create_directories(foliageFile.parent_path(), ec);
    if (options.writeModels)
        std::filesystem::create_directories(modelFile.parent_path(), ec);
    if (!writeTreeAndModel(treeFile, foliageFile, modelFile, document,
                           options.writeModels, error))
        return false;
    std::printf("tree %s: %d nodes, %d roots, %d clusters, %d features%s\n",
                treeType.c_str(), handler.stats.nodes, handler.stats.rootNodes,
                handler.stats.foliageClusters, handler.stats.features,
                options.writeModels ? " (+ model)" : "");
    return true;
}

bool generateSpeciesLibrary(const Options& options, std::string* error) {
    const auto base = std::filesystem::absolute(options.speciesLibraryDir);
    // When generating the canonical validation library under
    // assets/trees/library, place .vkmodel files beside the matching
    // assets/models/trees/library tree rather than inside the source folder.
    std::filesystem::path modelRoot = base / "models";
    if (base.filename() == "library" &&
        base.parent_path().filename() == "trees" &&
        base.parent_path().parent_path().filename() == "assets") {
        modelRoot = base.parent_path().parent_path() / "models" / "trees" / "library";
    }
    int written = 0;
    for (const tree::TreeSpeciesProfile& profile : tree::TreeSpeciesRegistry::profiles()) {
        if (!speciesSelected(options, profile.id)) continue;
        const std::string slug = tree::treeSpeciesSlug(profile.id);
        for (size_t s = 0; s < tree::kTreeAgeStageCount; ++s) {
            const auto stage = static_cast<tree::TreeAgeStage>(s);
            if (!stageSelected(options, stage)) continue;
            for (size_t q = 0; q < tree::kTreeSeasonCount; ++q) {
                const auto season = static_cast<tree::TreeSeason>(q);
                if (!seasonSelected(options, season)) continue;
                std::string type = std::string("tree-lab-") + slug + "-" +
                                   stageArg(stage);
                if (season != tree::TreeSeason::Summer)
                    type += "-" + seasonArg(season);
                const auto treeDir = base / slug;
                const auto foliageDir = treeDir / "foliage";
                const auto modelDir = modelRoot / slug;
                const float height = tree::TreeValidationCatalog::validationWorldHeight(
                    profile.id, stage);
                const std::string family = [&]() {
                    switch (profile.id) {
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
                        default: return std::string("cork-oak");
                    }
                }();
                const std::string layer = "Tree Lab - " +
                    std::string(tree::treeSpeciesName(profile.id)) + " - " +
                    tree::treeAgeStageName(stage);
                if (!writeSpeciesAsset(options, profile.id, stage, season,
                                       2026 + static_cast<int>(profile.id) * 101 +
                                           static_cast<int>(s) * 13,
                                       treeDir, foliageDir, modelDir, type, layer,
                                       family, height, error))
                    return false;
                ++written;
            }
        }
    }
    std::printf("species library: %d tree document(s) under %s%s\n", written,
                base.string().c_str(),
                options.writeModels ? " (+ models)" : " (documents only)");
    return written > 0;
}

bool generateValidationLibrary(const Options& options, std::string* error) {
    const auto assetRoot = std::filesystem::absolute(options.validationLibraryRoot);
    int written = 0;
    for (const tree::TreeValidationEntry& entry : tree::TreeValidationCatalog::entries()) {
        if (!speciesSelected(options, entry.species)) continue;
        if (!stageSelected(options, entry.ageStage)) continue;
        if (!seasonSelected(options, entry.season)) continue;
        const auto treeFile = assetRoot / entry.treePath;
        const auto foliageFile = assetRoot / entry.foliagePath;
        const auto modelFile = assetRoot / entry.modelPath;
        const std::string family = [&]() {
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
                default: return std::string("cork-oak");
            }
        }();
        if (!writeSpeciesAsset(options, entry.species, entry.ageStage,
                               entry.season, entry.seed,
                               treeFile.parent_path(),
                               foliageFile.parent_path(),
                               modelFile.parent_path(),
                               entry.treeType, entry.layerName, family,
                               entry.worldHeight, error))
            return false;
        ++written;
    }
    std::printf("validation library: %d tree document(s) under %s%s\n",
                written, assetRoot.string().c_str(),
                options.writeModels ? " (+ models)" : " (documents only)");
    return written > 0;
}

void printHelp() {
    std::printf(
        "tree_asset_generator actions/options:\n"
        "  --canonical                       write nine canonical biome .vktree/.vkfoliage\n"
        "  --species-library <dir>           write species x stage/season tree assets\n"
        "  --validation-library <assetRoot>  write TreeValidationCatalog entries at their paths\n"
        "  --validation-manifest <path>      write validation catalogue manifest JSON\n"
        "  --write-models                    also export .vkmodel through TreeDocument::toModel\n"
        "  --root <repoRoot>                 canonical root (default .)\n"
        "  --species <slug[,slug]>           filter by treeSpeciesSlug\n"
        "  --stages <mature|all|name,...>    default mature\n"
        "  --seasons <summer|all|name,...>   default summer\n"
        "  --help\n");
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto value = [&](const char* flag) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", flag);
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--canonical") options.canonical = true;
        else if (arg == "--write-models") options.writeModels = true;
        else if (arg == "--root") options.root = value("--root");
        else if (arg == "--species-library")
            options.speciesLibraryDir = value("--species-library");
        else if (arg == "--validation-library")
            options.validationLibraryRoot = value("--validation-library");
        else if (arg == "--validation-manifest")
            options.validationManifest = value("--validation-manifest");
        else if (arg == "--species")
            options.speciesFilter = splitCsv(value("--species"));
        else if (arg == "--stages")
            options.stageFilter = splitCsv(value("--stages"));
        else if (arg == "--seasons")
            options.seasonFilter = splitCsv(value("--seasons"));
        else if (arg == "--help" || arg == "-h") {
            printHelp();
            return 0;
        } else {
            std::fprintf(stderr, "unknown option: %s\n", arg.c_str());
            printHelp();
            return 2;
        }
    }
    if (!options.canonical && options.speciesLibraryDir.empty() &&
        options.validationLibraryRoot.empty() && options.validationManifest.empty()) {
        printHelp();
        return 2;
    }
    std::string error;
    if (!options.validationManifest.empty()) {
        if (!tree::TreeValidationCatalog::writeManifest(
                options.validationManifest.string(), &error)) {
            std::fprintf(stderr, "validation manifest failed: %s\n", error.c_str());
            return 1;
        }
        std::printf("wrote validation manifest %s\n",
                    options.validationManifest.string().c_str());
    }
    if (options.canonical && !generateCanonical(options, &error)) {
        std::fprintf(stderr, "canonical generation failed: %s\n", error.c_str());
        return 1;
    }
    if (!options.speciesLibraryDir.empty() &&
        !generateSpeciesLibrary(options, &error)) {
        std::fprintf(stderr, "species library generation failed: %s\n", error.c_str());
        return 1;
    }
    if (!options.validationLibraryRoot.empty() &&
        !generateValidationLibrary(options, &error)) {
        std::fprintf(stderr, "validation library generation failed: %s\n",
                     error.c_str());
        return 1;
    }
    return 0;
}
