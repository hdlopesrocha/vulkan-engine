// CPU contract test for `.vktree`, `.vkfoliage`, authored tree assets and the
// generated `.vkmodel` documents. `--generate-assets [root]` (re)writes the
// nine canonical biome tree assets from the tree generator snapshot.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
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
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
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

constexpr std::array<const char*, 6> kMaterialSlots = {
    "trunkBark", "branchBark", "rootBark",
    "exposedRoot", "deadwood", "detailWood"};

const std::string& materialSlot(const BotanicalMaterialBinding& b, size_t i) {
    switch (i) {
        case 0: return b.trunkBark;
        case 1: return b.branchBark;
        case 2: return b.rootBark;
        case 3: return b.exposedRoot;
        case 4: return b.deadwood;
        default: return b.detailWood;
    }
}

void setMaterialSlot(BotanicalMaterialBinding& b, size_t i,
                     const std::string& value) {
    switch (i) {
        case 0: b.trunkBark = value; break;
        case 1: b.branchBark = value; break;
        case 2: b.rootBark = value; break;
        case 3: b.exposedRoot = value; break;
        case 4: b.deadwood = value; break;
        default: b.detailWood = value; break;
    }
}

BotanicalMaterialBinding canonicalBinding() {
    BotanicalMaterialBinding b;
    b.trunkBark = "bark.quercus-suber";
    b.branchBark = "bark.quercus-suber";
    b.rootBark = "root-bark.quercus-suber";
    b.exposedRoot = "wood.quercus-suber";
    b.deadwood = "wood.quercus-suber";
    b.detailWood = "wood.quercus-suber";
    return b;
}

BotanicalMaterialBinding knownUnavailableBinding() {
    BotanicalMaterialBinding b = canonicalBinding();
    b.trunkBark = "bark.fagus-sylvatica";
    b.branchBark = "bark.fagus-sylvatica";
    b.rootBark = "root-bark.fagus-sylvatica";
    b.deadwood = "wood.fagus-sylvatica";
    return b;
}

bool parseJson(const std::string& text, geojson::Value& out) {
    std::string error;
    return geojson::parse(text, out, error);
}

geojson::Value* mutableMember(geojson::Value& object, std::string_view key) {
    if (!object.isObject()) return nullptr;
    for (auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

const geojson::Value* constMember(const geojson::Value& object,
                                  std::string_view key) {
    if (!object.isObject()) return nullptr;
    for (const auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

void eraseMember(geojson::Value& object, std::string_view key) {
    if (!object.isObject()) return;
    auto& entries = object.object;
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [&](const auto& entry) {
                                     return entry.first == key;
                                 }),
                  entries.end());
}

geojson::Value jstrValue(const std::string& text) {
    geojson::Value value;
    value.type = geojson::Value::Type::String;
    value.string = text;
    return value;
}

geojson::Value jnumValue(double number) {
    geojson::Value value;
    value.type = geojson::Value::Type::Number;
    value.number = number;
    return value;
}

geojson::Value jboolValue(bool boolean) {
    geojson::Value value;
    value.type = geojson::Value::Type::Bool;
    value.boolean = boolean;
    return value;
}

geojson::Value jnullValue() { return geojson::Value{}; }

geojson::Value jarrayValue() {
    geojson::Value value;
    value.type = geojson::Value::Type::Array;
    return value;
}

geojson::Value jobjectValue() {
    geojson::Value value;
    value.type = geojson::Value::Type::Object;
    return value;
}

void setVersion(geojson::Value& root, double version) {
    if (geojson::Value* member = mutableMember(root, "version"))
        *member = jnumValue(version);
}

geojson::Value* parametersOf(geojson::Value& root) {
    return mutableMember(root, "parameters");
}

geojson::Value* materialsOf(geojson::Value& root) {
    geojson::Value* params = parametersOf(root);
    return params ? mutableMember(*params, "materials") : nullptr;
}

std::string writeTempFile(const std::filesystem::path& path,
                          const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return "cannot open " + path.string();
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) return "failed writing " + path.string();
    return {};
}

std::string readTempFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::string foliageV1Json(const FoliageDocument& document) {
    geojson::Value root;
    if (!parseJson(document.serialize(), root)) return {};
    setVersion(root, 1);
    if (geojson::Value* foliage = mutableMember(root, "foliage")) {
        for (const char* key : {
                 "marginSerration", "tipPointedness", "leafCurvature",
                 "midribDepth", "veinDensity", "compoundLeaflets",
                 "innerDensity", "outerDensity", "sunDensity",
                 "shadowDensity", "orientationTilt", "clusterOverlap",
                 "leafAttachAngleDeg", "youngColor", "oldColor",
                 "sunColor", "shadowColor", "springColor", "winterColor",
                 "springDensityScale", "autumnDensityScale",
                 "winterDensityScale", "evergreen"}) {
            eraseMember(*foliage, key);
        }
    }
    return documentJsonString(root);
}

void testV3MaterialPersistence(const TreeDocument& source) {
    check(source.hasFoliage, "v3 fixture source has loaded foliage");
    const BotanicalMaterialBinding validBinding = canonicalBinding();
    check(BotanicalMaterialCatalog::validateBinding(validBinding, nullptr),
          "test canonical binding is valid");
    const BotanicalMaterialBinding unavailable = knownUnavailableBinding();
    check(BotanicalMaterialCatalog::validateBinding(unavailable, nullptr),
          "test known-unavailable binding is valid");
    {
        BotanicalMaterialResolution resolution;
        check(BotanicalMaterialCatalog::resolve(unavailable.trunkBark,
                                                resolution, nullptr) &&
                  !resolution.available(),
              "test known-unavailable identity resolves unavailable");
    }

    TreeDocument populated = source;
    populated.parameters.materials = validBinding;
    const std::string populatedJson = populated.serialize();
    check(populated.formatVersion == TreeDocument::kFormatVersion &&
              TreeDocument::kFormatVersion == 3,
          "TreeDocument canonical format version is 3");

    // Exact writer ordering and values.
    {
        geojson::Value root;
        check(parseJson(populatedJson, root), "v3 output parses as JSON");
        const geojson::Value* version = constMember(root, "version");
        check(version && version->type == geojson::Value::Type::Number &&
                  version->number == 3.0,
              "v3 writer emits version 3");
        const geojson::Value* params = constMember(root, "parameters");
        check(params && params->isObject(), "v3 output has parameters object");
        const geojson::Value* materials =
            params ? constMember(*params, "materials") : nullptr;
        check(materials && materials->isObject(),
              "v3 writer emits parameters.materials object");
        if (materials) {
            check(materials->object.size() == kMaterialSlots.size(),
                  "v3 materials has exactly six properties");
            for (size_t i = 0;
                 i < std::min(materials->object.size(), kMaterialSlots.size());
                 ++i) {
                check(materials->object[i].first == kMaterialSlots[i],
                      "v3 materials property order: " +
                          std::to_string(i));
                check(materials->object[i].second.type ==
                              geojson::Value::Type::String &&
                          materials->object[i].second.string ==
                              materialSlot(validBinding, i),
                      "v3 materials property value exact: " +
                          std::string(kMaterialSlots[i]));
            }
        }
        check(params && !constMember(*params, "foliage"),
              "v3 does not inline the external foliage parameters");
    }

    // Populated round-trip, slot independence and empty v3 object.
    {
        TreeDocument parsed;
        std::string error;
        check(parsed.deserialize(populatedJson, &error) &&
                  parsed.parameters.materials == validBinding &&
                  parsed.formatVersion == TreeDocument::kFormatVersion,
              "v3 populated six-slot binding round-trips: " + error);
        check(parsed.serialize() == populatedJson,
              "v3 populated canonical serialization stable");
        check(parsed.parameters.species == populated.parameters.species &&
                  parsed.parameters.seed == populated.parameters.seed &&
                  parsed.treeType == populated.treeType,
              "v3 round-trip preserves legacy fields");

        const std::array<std::string, 6> alternates = {
            "bark.quercus-ilex", "bark.quercus-ilex",
            "root-bark.quercus-ilex", "wood.quercus-ilex",
            "wood.quercus-ilex", "wood.quercus-ilex"};
        for (size_t slot = 0; slot < kMaterialSlots.size(); ++slot) {
            TreeDocument mutated = populated;
            setMaterialSlot(mutated.parameters.materials, slot,
                            alternates[slot]);
            TreeDocument loaded;
            check(loaded.deserialize(mutated.serialize(), &error),
                  "v3 slot independence deserializes: " +
                      std::string(kMaterialSlots[slot]) + " " + error);
            check(loaded.parameters.materials ==
                      mutated.parameters.materials,
                  "v3 slot independence exact: " +
                      std::string(kMaterialSlots[slot]));
            for (size_t other = 0; other < kMaterialSlots.size(); ++other) {
                if (other == slot) continue;
                check(materialSlot(loaded.parameters.materials, other) ==
                          materialSlot(validBinding, other),
                      "v3 slot independence preserves other slot: " +
                          std::string(kMaterialSlots[other]));
            }
        }

        TreeDocument allEmpty = source;
        allEmpty.parameters.materials = BotanicalMaterialBinding{};
        const std::string emptyJson = allEmpty.serialize();
        geojson::Value emptyRoot;
        check(parseJson(emptyJson, emptyRoot),
              "empty-binding v3 output parses");
        const geojson::Value* materials = materialsOf(emptyRoot);
        check(materials && materials->isObject() &&
                  materials->object.size() == 6,
              "empty binding still writes six material properties");
        if (materials) {
            for (const auto& [key, value] : materials->object) {
                (void)key;
                check(value.type == geojson::Value::Type::String &&
                          value.string.empty(),
                      "empty binding writes empty string slot");
            }
        }
        TreeDocument emptyParsed;
        check(emptyParsed.deserialize(emptyJson, &error) &&
                  emptyParsed.parameters.materials.empty(),
              "all-empty v3 binding round-trips empty without defaults: " +
                  error);
        check(emptyParsed.formatVersion == TreeDocument::kFormatVersion,
              "all-empty v3 round-trip canonical version");
        check(emptyJson == allEmpty.serialize() &&
                  emptyParsed.serialize() == emptyJson,
              "all-empty v3 canonical serialization stable");
    }

    // Known-but-unavailable canonical identities persist verbatim.
    {
        TreeDocument unavailableDoc = source;
        unavailableDoc.parameters.materials = unavailable;
        const std::string json = unavailableDoc.serialize();
        TreeDocument loaded;
        std::string error;
        check(loaded.deserialize(json, &error) &&
                  loaded.parameters.materials == unavailable,
              "known-unavailable binding round-trips verbatim: " + error);
        loaded.hasFoliage = true;
        loaded.foliage = populated.foliage;
        loaded.parameters.foliage = populated.foliage.parameters;
        check(loaded.validate(&error),
              "known-unavailable binding validates: " + error);
        check(!loaded.parameters.materials.trunkBark.empty() &&
                  loaded.parameters.materials.trunkBark ==
                      "bark.fagus-sylvatica" &&
                  loaded.parameters.materials.rootBark ==
                      "root-bark.fagus-sylvatica",
              "known-unavailable strings not normalized or replaced");
    }

    // Legacy fixtures: explicit v1, explicit v2, versionless, with injected
    // materials data ignored and canonical upgrade to v3 empty binding.
    geojson::Value validRoot;
    check(parseJson(populatedJson, validRoot), "populated JSON fixture parses");
    auto legacyJson = [&](auto mutate) {
        geojson::Value root = validRoot;
        mutate(root);
        return documentJsonString(root);
    };
    TreeDocument expectedEmpty = populated;
    expectedEmpty.parameters.materials = BotanicalMaterialBinding{};
    const std::string expectedEmptyJson = expectedEmpty.serialize();
    auto checkLegacyLoad = [&](const std::string& label,
                               const std::string& json) {
        TreeDocument loaded;
        std::string error;
        check(loaded.deserialize(json, &error),
              label + " loads: " + error);
        check(loaded.parameters.materials.empty(),
              label + " leaves all six material slots empty");
        check(loaded.formatVersion == TreeDocument::kFormatVersion,
              label + " canonicalizes in-memory version to 3");
        check(loaded.serialize() == expectedEmptyJson,
              label + " preserves legacy fields/skeleton and upgrades to v3");
        check(loaded.parameters.species == populated.parameters.species &&
                  loaded.parameters.seed == populated.parameters.seed &&
                  loaded.parameters.barkMaterialBase ==
                      populated.parameters.barkMaterialBase &&
                  loaded.treeType == populated.treeType &&
                  loaded.nodes.size() == populated.nodes.size() &&
                  loaded.roots.size() == populated.roots.size(),
              label + " legacy values and skeleton unchanged");
        TreeDocument again;
        check(again.deserialize(loaded.serialize(), &error) &&
                  again.serialize() == loaded.serialize() &&
                  again.parameters.materials.empty(),
              label + " second v3 round-trip stable");
    };
    checkLegacyLoad("explicit v1 with injected populated materials",
                    legacyJson([](geojson::Value& root) {
                        setVersion(root, 1);
                    }));
    checkLegacyLoad("explicit v2 with injected populated materials",
                    legacyJson([](geojson::Value& root) {
                        setVersion(root, 2);
                    }));
    checkLegacyLoad("versionless legacy document with injected materials",
                    legacyJson([](geojson::Value& root) {
                        eraseMember(root, "version");
                    }));
    checkLegacyLoad("versionless legacy document without materials",
                    legacyJson([](geojson::Value& root) {
                        eraseMember(root, "version");
                        if (geojson::Value* params = parametersOf(root))
                            eraseMember(*params, "materials");
                    }));
    checkLegacyLoad("explicit v2 with malformed materials ignored",
                    legacyJson([](geojson::Value& root) {
                        setVersion(root, 2);
                        if (geojson::Value* params = parametersOf(root))
                            documentJsonSetMember(*params, "materials",
                                                  jstrValue("ignored"));
                    }));
    checkLegacyLoad("versionless with non-object materials ignored",
                    legacyJson([](geojson::Value& root) {
                        eraseMember(root, "version");
                        if (geojson::Value* params = parametersOf(root))
                            documentJsonSetMember(*params, "materials",
                                                  jarrayValue());
                    }));

    // Invalid v3 material objects, path-qualified errors and atomic target.
    TreeDocument target = populated;
    target.parameters.materials = validBinding;
    const std::string targetBefore = target.serialize();
    auto expectInvalid = [&](const std::string& label,
                             const std::string& json,
                             const std::string& expectedPath,
                             const std::string& expectedDetail = {}) {
        std::string error;
        const bool ok = target.deserialize(json, &error);
        check(!ok, label + " rejected");
        check(error.find(expectedPath) != std::string::npos,
              label + " error contains path '" + expectedPath + "': " +
                  error);
        if (!expectedDetail.empty()) {
            check(error.find(expectedDetail) != std::string::npos,
                  label + " error contains detail '" + expectedDetail +
                      "': " + error);
        }
        check(target.serialize() == targetBefore,
              label + " leaves existing target unchanged");
    };

    expectInvalid("v3 missing materials object",
                  legacyJson([&](geojson::Value& root) {
                      if (geojson::Value* params = parametersOf(root))
                          eraseMember(*params, "materials");
                  }),
                  "tree.parameters.materials",
                  "missing required object for v3");
    const std::array<geojson::Value, 5> wrongMaterialTypes = {
        jstrValue("not-an-object"), jnumValue(7.0), jboolValue(true),
        jnullValue(), jarrayValue()};
    const std::array<const char*, 5> wrongTypeNames = {
        "string", "number", "bool", "null", "array"};
    for (size_t i = 0; i < wrongMaterialTypes.size(); ++i) {
        expectInvalid(std::string("v3 materials wrong type ") +
                          wrongTypeNames[i],
                      legacyJson([&](geojson::Value& root) {
                          if (geojson::Value* params = parametersOf(root))
                              documentJsonSetMember(*params, "materials",
                                                    wrongMaterialTypes[i]);
                      }),
                      "tree.parameters.materials", "must be an object");
    }
    const std::array<geojson::Value, 5> wrongSlotTypes = {
        jnumValue(7.0), jboolValue(true), jnullValue(), jarrayValue(),
        jobjectValue()};
    const std::array<const char*, 5> wrongSlotTypeNames = {
        "number", "bool", "null", "array", "object"};
    for (size_t slot = 0; slot < kMaterialSlots.size(); ++slot) {
        const std::string slotName = kMaterialSlots[slot];
        expectInvalid("v3 missing slot " + slotName,
                      legacyJson([&](geojson::Value& root) {
                          if (geojson::Value* mats = materialsOf(root))
                              eraseMember(*mats, slotName);
                      }),
                      "tree.parameters.materials." + slotName,
                      "missing required string property");
        for (size_t type = 0; type < wrongSlotTypes.size(); ++type) {
            expectInvalid("v3 slot " + slotName + " wrong type " +
                              wrongSlotTypeNames[type],
                          legacyJson([&](geojson::Value& root) {
                              if (geojson::Value* mats = materialsOf(root))
                                  documentJsonSetMember(
                                      *mats, slotName,
                                      wrongSlotTypes[type]);
                          }),
                          "tree.parameters.materials." + slotName,
                          "must be a string");
        }
        expectInvalid("v3 extra property after slot " + slotName,
                      legacyJson([](geojson::Value& root) {
                          if (geojson::Value* mats = materialsOf(root))
                              documentJsonSetMember(*mats, "extra",
                                                    jstrValue("x"));
                      }),
                      "tree.parameters.materials.extra",
                      "unknown material slot property");
        expectInvalid("v3 duplicate slot " + slotName,
                      legacyJson([&](geojson::Value& root) {
                          if (geojson::Value* mats = materialsOf(root)) {
                              mats->object.emplace_back(
                                  slotName,
                                  jstrValue(materialSlot(validBinding, slot)));
                          }
                      }),
                      "tree.parameters.materials." + slotName,
                      "duplicate material slot property");
        expectInvalid("v3 partial binding first empty " + slotName,
                      legacyJson([&](geojson::Value& root) {
                          if (geojson::Value* mats = materialsOf(root))
                              documentJsonSetMember(*mats, slotName,
                                                    jstrValue(""));
                      }),
                      "tree.parameters.materials." + slotName,
                      "binding must populate all six slots or be entirely empty");
        const std::string wrongOrgan = slot < 2 ? "root-bark.quercus-suber"
                                      : slot == 2 ? "bark.quercus-suber"
                                                  : "bark.quercus-suber";
        expectInvalid("v3 wrong organ " + slotName,
                      legacyJson([&](geojson::Value& root) {
                          if (geojson::Value* mats = materialsOf(root))
                              documentJsonSetMember(*mats, slotName,
                                                    jstrValue(wrongOrgan));
                      }),
                      "tree.parameters.materials." + slotName,
                      "must use organ");
    }
    const std::array<std::pair<const char*, const char*>, 6>
        invalidGrammars = {{
            {"unknown species slug", "bark.unknown-species"},
            {"uppercase character", "bark.Quercus-suber"},
            {"invalid character", "bark.quercus_suber"},
            {"missing dot", "barkquercus-suber"},
            {"extra dot/variant suffix", "bark.quercus-suber.alt"},
            {"malformed leading hyphen", "bark.-quercus"},
        }};
    for (const auto& [label, badId] : invalidGrammars) {
        expectInvalid(std::string("v3 invalid grammar ") + label,
                      legacyJson([&](geojson::Value& root) {
                          if (geojson::Value* mats = materialsOf(root))
                              documentJsonSetMember(*mats, "trunkBark",
                                                    jstrValue(badId));
                      }),
                      "tree.parameters.materials.trunkBark");
    }
    expectInvalid("v3 malformed trailing hyphen",
                  legacyJson([](geojson::Value& root) {
                      if (geojson::Value* mats = materialsOf(root))
                          documentJsonSetMember(*mats, "branchBark",
                                                jstrValue("bark.quercus-"));
                  }),
                  "tree.parameters.materials.branchBark");
    expectInvalid("v3 malformed double hyphen",
                  legacyJson([](geojson::Value& root) {
                      if (geojson::Value* mats = materialsOf(root))
                          documentJsonSetMember(*mats, "branchBark",
                                                jstrValue("bark.quercus--suber"));
                  }),
                  "tree.parameters.materials.branchBark");

    // Malformed JSON, version parsing/range and atomic target preservation.
    auto expectVersionFailure = [&](const std::string& label,
                                    const std::string& json,
                                    const std::string& expectedDetail) {
        std::string error;
        check(!target.deserialize(json, &error),
              label + " rejected");
        check(error.find(expectedDetail) != std::string::npos,
              label + " error detail: " + error);
        check(target.serialize() == targetBefore,
              label + " leaves existing target unchanged");
    };
    expectVersionFailure("malformed JSON", "{", "JSON parse error");
    expectVersionFailure("foreign format",
                          legacyJson([](geojson::Value& root) {
                              if (geojson::Value* format =
                                      mutableMember(root, "format"))
                                  *format = jstrValue("other");
                          }),
                          "unrecognized tree format");
    expectVersionFailure("future v4",
                          legacyJson([](geojson::Value& root) {
                              setVersion(root, 4);
                          }),
                          "newer than supported (max 3)");
    expectVersionFailure("huge future finite version",
                          legacyJson([](geojson::Value& root) {
                              setVersion(root, 1.0e300);
                          }),
                          "newer than supported (max 3)");
    expectVersionFailure("max finite version",
                          legacyJson([](geojson::Value& root) {
                              setVersion(root, std::numeric_limits<double>::max());
                          }),
                          "newer than supported (max 3)");
    expectVersionFailure("negative huge version",
                          legacyJson([](geojson::Value& root) {
                              setVersion(root, -1.0e300);
                          }),
                          "tree version is invalid");
    for (double badVersion : {0.0, -1.0, 1.5, 0.5}) {
        expectVersionFailure("invalid version value",
                              legacyJson([&](geojson::Value& root) {
                                  setVersion(root, badVersion);
                              }),
                              "tree version is invalid");
    }
    const std::array<geojson::Value, 4> badVersionTypes = {
        jstrValue("3"), jboolValue(true), jnullValue(), jarrayValue()};
    for (size_t i = 0; i < badVersionTypes.size(); ++i) {
        expectVersionFailure("invalid version type " + std::to_string(i),
                              legacyJson([&](geojson::Value& root) {
                                  if (geojson::Value* version =
                                          mutableMember(root, "version"))
                                      *version = badVersionTypes[i];
                              }),
                              "tree version is invalid");
    }
    expectVersionFailure("missing parameters object",
                          legacyJson([](geojson::Value& root) {
                              eraseMember(root, "parameters");
                          }),
                          "tree.parameters must be an object");

    // validate() and saveToFile() semantic guards.
    {
        TreeDocument validDoc = populated;
        std::string error;
        check(validDoc.validate(&error),
              "valid populated binding passes document validate: " + error);
        TreeDocument emptyDoc = source;
        emptyDoc.parameters.materials = BotanicalMaterialBinding{};
        check(emptyDoc.validate(&error),
              "empty binding passes document validate: " + error);
        TreeDocument invalidDoc = source;
        invalidDoc.parameters.materials = validBinding;
        invalidDoc.parameters.materials.deadwood.clear();
        check(!invalidDoc.validate(&error),
              "partial semantic binding fails document validate");
        check(error.find("tree.parameters.materials.deadwood") !=
                  std::string::npos,
              "document validate partial error has material path: " + error);
        TreeDocument invalidGrammar = source;
        invalidGrammar.parameters.materials = validBinding;
        invalidGrammar.parameters.materials.trunkBark = "wood.quercus-suber";
        check(!invalidGrammar.validate(&error),
              "wrong-organ semantic binding fails document validate");
        check(error.find("tree.parameters.materials.trunkBark") !=
                  std::string::npos,
              "document validate slot error has material path: " + error);

        const std::filesystem::path temp =
            "/tmp/tree_document_v3_save_guard";
        std::error_code ec;
        std::filesystem::remove_all(temp, ec);
        std::filesystem::create_directories(temp, ec);
        const std::filesystem::path existing = temp / "existing.vktree";
        check(writeTempFile(existing, "KEEP-DESTINATION").empty(),
              "save guard sentinel written");
        error.clear();
        check(!invalidDoc.saveToFile(existing.string(), &error),
              "saveToFile rejects invalid semantic binding");
        check(error.find("tree.parameters.materials.deadwood") !=
                  std::string::npos,
              "saveToFile validation error has material path: " + error);
        check(readTempFile(existing) == "KEEP-DESTINATION",
              "saveToFile validation failure preserves existing destination");
        check(!std::filesystem::exists(existing.string() + ".tmp", ec),
              "saveToFile validation failure leaves no temporary file");
        const std::filesystem::path newDir = temp / "never-created";
        const std::filesystem::path newFile = newDir / "invalid.vktree";
        error.clear();
        check(!invalidDoc.saveToFile(newFile.string(), &error),
              "saveToFile rejects invalid binding at new path");
        check(!std::filesystem::exists(newDir, ec) &&
                  !std::filesystem::exists(newFile, ec) &&
                  !std::filesystem::exists(newFile.string() + ".tmp", ec),
              "saveToFile validation failure creates no directory/temp/file");

        TreeDocument saved = populated;
        saved.foliagePath = "foliage/saved.vkfoliage";
        saved.foliage.parameters.density = 0.37f;
        saved.foliage.parameters.materialIndex = 19;
        saved.foliage.parameters.primaryColor = glm::vec3(0.2f, 0.5f, 0.1f);
        check(saved.foliage.saveToFile(
                  (temp / saved.foliagePath).string(), &error),
              "valid saved sidecar writes: " + error);
        check(saved.saveToFile((temp / "saved.vktree").string(), &error),
              "valid v3 document saves: " + error);
        TreeDocument reloaded;
        check(reloaded.loadFromFile((temp / "saved.vktree").string(), &error),
              "saved v3 document reloads with sidecar: " + error);
        check(reloaded.formatVersion == TreeDocument::kFormatVersion &&
                  reloaded.parameters.materials == validBinding &&
                  reloaded.parameters.foliage == saved.foliage.parameters &&
                  reloaded.foliage.parameters == saved.foliage.parameters,
              "sidecar reload preserves binding and foliage independently");
        check(reloaded.validate(&error),
              "reloaded v3 document validates: " + error);
        check(reloaded.serialize().find("\"version\": 3") !=
                      std::string::npos ||
                  reloaded.serialize().find("\"version\":3") !=
                      std::string::npos,
              "saved tree serialization remains version 3");

        TreeDocument unavailableSaved = source;
        unavailableSaved.parameters.materials = unavailable;
        unavailableSaved.foliagePath = "foliage/unavailable.vkfoliage";
        check(unavailableSaved.foliage.saveToFile(
                  (temp / unavailableSaved.foliagePath).string(), &error),
              "known-unavailable sidecar saves: " + error);
        check(unavailableSaved.saveToFile(
                  (temp / "unavailable.vktree").string(), &error),
              "known-unavailable v3 document saves: " + error);
        TreeDocument unavailableReloaded;
        check(unavailableReloaded.loadFromFile(
                  (temp / "unavailable.vktree").string(), &error) &&
                  unavailableReloaded.parameters.materials == unavailable &&
                  unavailableReloaded.validate(&error),
              "known-unavailable binding survives save/load/validate: " +
                  error);
        std::filesystem::remove_all(temp, ec);
    }

    // Handler capture/restore and sidecar failure atomicity.
    {
        tree::TreeHandler populatedHandler = populated.buildHandler();
        check(populatedHandler.params.materials == validBinding,
              "buildHandler preserves populated semantic binding");
        tree::TreeHandler targetHandler;
        targetHandler.params.materials = validBinding;
        targetHandler.params.materials.trunkBark = "bark.quercus-ilex";
        populated.applyToHandler(targetHandler);
        check(targetHandler.params.materials == validBinding &&
                  targetHandler.params.foliage == populated.foliage.parameters,
              "applyToHandler restores exact binding and foliage");
        TreeDocument captured = TreeDocument::fromHandler(
            populatedHandler, "captured-v3", "Captured V3", "cork-oak",
            12.0f, 30, {3, 22}, "foliage/captured.vkfoliage");
        check(captured.parameters.materials == validBinding &&
                  captured.foliage.parameters ==
                      populated.foliage.parameters &&
                  captured.hasFoliage,
              "fromHandler retains populated binding and foliage");
        TreeDocument capturedRound;
        std::string error;
        check(capturedRound.deserialize(captured.serialize(), &error) &&
                  capturedRound.parameters.materials == validBinding,
              "fromHandler binding serializes/deserializes: " + error);

        TreeDocument emptySource = source;
        emptySource.parameters.materials = BotanicalMaterialBinding{};
        tree::TreeHandler emptyHandler = emptySource.buildHandler();
        check(emptyHandler.params.materials.empty(),
              "buildHandler preserves empty binding");
        TreeDocument emptyCaptured = TreeDocument::fromHandler(
            emptyHandler, "captured-empty", "Captured Empty", "cork-oak",
            12.0f, 30, {3, 22}, "foliage/captured-empty.vkfoliage");
        check(emptyCaptured.parameters.materials.empty(),
              "fromHandler does not infer binding for empty handler");
        geojson::Value emptyCapturedRoot;
        check(parseJson(emptyCaptured.serialize(), emptyCapturedRoot),
              "empty captured tree serializes valid JSON");
        const geojson::Value* emptyMats =
            materialsOf(emptyCapturedRoot);
        bool allEmptyStrings = emptyMats && emptyMats->isObject() &&
                               emptyMats->object.size() == 6;
        if (allEmptyStrings) {
            for (const auto& [key, value] : emptyMats->object) {
                (void)key;
                if (value.type != geojson::Value::Type::String ||
                    !value.string.empty())
                    allEmptyStrings = false;
            }
        }
        check(allEmptyStrings,
              "empty captured handler emits six empty material strings");

        const std::filesystem::path temp =
            "/tmp/tree_document_v3_sidecar";
        std::error_code ec;
        std::filesystem::remove_all(temp, ec);
        std::filesystem::create_directories(temp / "foliage", ec);

        TreeDocument sidecarDoc = populated;
        sidecarDoc.foliagePath = "foliage/sidecar.vkfoliage";
        sidecarDoc.foliage.parameters.density = 0.33f;
        sidecarDoc.foliage.parameters.primaryColor =
            glm::vec3(0.31f, 0.52f, 0.13f);
        sidecarDoc.foliage.parameters.materialIndex = 17;
        check(sidecarDoc.foliage.saveToFile(
                  (temp / sidecarDoc.foliagePath).string(), &error),
              "sidecar v2 save: " + error);
        check(sidecarDoc.saveToFile((temp / "sidecar.vktree").string(),
                                    &error),
              "tree save for sidecar: " + error);
        TreeDocument sidecarLoaded;
        check(sidecarLoaded.loadFromFile(
                  (temp / "sidecar.vktree").string(), &error),
              "tree+sidecar load: " + error);
        check(sidecarLoaded.parameters.materials == validBinding &&
                  sidecarLoaded.parameters.foliage ==
                      sidecarDoc.foliage.parameters &&
                  sidecarLoaded.parameters.barkMaterialBase ==
                      sidecarDoc.parameters.barkMaterialBase,
              "sidecar populates foliage only and preserves all material slots");

        // v1 sidecar still loads and does not overwrite the v3 binding.
        TreeDocument v1SidecarDoc = populated;
        v1SidecarDoc.foliagePath = "foliage/v1.vkfoliage";
        const std::string v1FoliageText = foliageV1Json(v1SidecarDoc.foliage);
        check(!v1FoliageText.empty(), "v1 foliage fixture generated");
        check(writeTempFile(temp / v1SidecarDoc.foliagePath,
                            v1FoliageText).empty(),
              "v1 foliage fixture written");
        check(v1SidecarDoc.saveToFile((temp / "v1sidecar.vktree").string(),
                                      &error),
              "tree with v1 sidecar saves: " + error);
        TreeDocument v1SidecarLoaded;
        check(v1SidecarLoaded.loadFromFile(
                  (temp / "v1sidecar.vktree").string(), &error),
              "tree with v1 sidecar loads: " + error);
        check(v1SidecarLoaded.parameters.materials == validBinding &&
                  v1SidecarLoaded.foliage.formatVersion ==
                      FoliageDocument::kFormatVersion &&
                  v1SidecarLoaded.foliage.parameters.tipPointedness ==
                      tree::FoliageParameters{}.tipPointedness &&
                  v1SidecarLoaded.parameters.foliage ==
                      v1SidecarLoaded.foliage.parameters,
              "v1 sidecar keeps v2 compatibility and v3 tree binding");

        TreeDocument missingSidecarDoc = populated;
        missingSidecarDoc.foliagePath = "foliage/missing.vkfoliage";
        check(missingSidecarDoc.saveToFile(
                  (temp / "missing.vktree").string(), &error),
              "tree with missing sidecar reference saves: " + error);
        TreeDocument unchangedTarget = populated;
        unchangedTarget.parameters.materials = unavailable;
        const std::string targetText = unchangedTarget.serialize();
        error.clear();
        check(!unchangedTarget.loadFromFile(
                  (temp / "missing.vktree").string(), &error),
              "missing sidecar fails loadFromFile");
        check(unchangedTarget.serialize() == targetText,
              "missing sidecar failure is atomic");

        check(writeTempFile(temp / "foliage/bad.vkfoliage", "{").empty(),
              "malformed sidecar written");
        TreeDocument badSidecarDoc = populated;
        badSidecarDoc.foliagePath = "foliage/bad.vkfoliage";
        check(badSidecarDoc.saveToFile(
                  (temp / "badsidecar.vktree").string(), &error),
              "tree with malformed sidecar reference saves: " + error);
        error.clear();
        check(!unchangedTarget.loadFromFile(
                  (temp / "badsidecar.vktree").string(), &error),
              "malformed sidecar fails loadFromFile");
        check(unchangedTarget.serialize() == targetText,
              "malformed sidecar failure is atomic");
        std::filesystem::remove_all(temp, ec);
    }

    // Mixed-version library directory with focused fixtures.
    {
        const std::filesystem::path temp =
            "/tmp/tree_document_v3_library";
        std::error_code ec;
        std::filesystem::remove_all(temp, ec);
        std::filesystem::create_directories(temp / "foliage", ec);

        auto writeLibraryTree = [&](const char* name, double version,
                                    bool versionless,
                                    const std::string& materialsRep,
                                    const std::string& layer,
                                    const BotanicalMaterialBinding* binding) {
            TreeDocument doc = source;
            doc.treeType = name;
            doc.layerName = layer;
            doc.foliagePath = std::string("foliage/") + name + ".vkfoliage";
            doc.foliage.name = std::string(name) + " Foliage";
            if (binding) doc.parameters.materials = *binding;
            std::string error;
            check(doc.foliage.saveToFile(
                      (temp / doc.foliagePath).string(), &error),
                  std::string("mixed library foliage save: ") + name + " " +
                      error);
            geojson::Value root;
            check(parseJson(doc.serialize(), root),
                  std::string("mixed library fixture parse: ") + name);
            if (versionless) {
                eraseMember(root, "version");
            } else {
                setVersion(root, version);
            }
            if (!materialsRep.empty()) {
                geojson::Value* params = parametersOf(root);
                if (params) {
                    if (materialsRep == "string")
                        documentJsonSetMember(*params, "materials",
                                              jstrValue("ignored"));
                    else if (materialsRep == "array")
                        documentJsonSetMember(*params, "materials",
                                              jarrayValue());
                    else if (materialsRep == "remove")
                        eraseMember(*params, "materials");
                }
            }
            check(writeTempFile(temp / (std::string(name) + ".vktree"),
                                documentJsonString(root)).empty(),
                  std::string("mixed library tree write: ") + name);
        };
        writeLibraryTree("lib-v1", 1.0, false, "string", "Layer V1", nullptr);
        writeLibraryTree("lib-v2", 2.0, false, "array", "Layer V2", nullptr);
        writeLibraryTree("lib-v3", 3.0, false, "", "Layer V3", &validBinding);
        writeLibraryTree("lib-versionless", 2.0, true, "remove",
                         "Layer Versionless", nullptr);

        TreeDocumentLibrary mixed;
        std::string error;
        check(mixed.loadDirectory(temp.string(), &error),
              "mixed v1/v2/v3/versionless library loads: " + error);
        check(mixed.documents().size() == 4,
              "mixed library contains all fixtures");
        const TreeDocument* v1 = mixed.findByType("lib-v1");
        const TreeDocument* v2 = mixed.findByType("lib-v2");
        const TreeDocument* v3 = mixed.findByType("lib-v3");
        const TreeDocument* versionless = mixed.findByType("lib-versionless");
        check(v1 && v2 && v3 && versionless,
              "mixed library lookup by tree type");
        check(mixed.findByLayerName("Layer V3") == v3 &&
                  mixed.findByLayerName("Layer V1") == v1,
              "mixed library lookup by layer name");
        check(v1 && v2 && versionless &&
                  v1->parameters.materials.empty() &&
                  v2->parameters.materials.empty() &&
                  versionless->parameters.materials.empty(),
              "mixed library legacy fixtures have empty bindings");
        check(v3 && v3->parameters.materials == validBinding,
              "mixed library v3 fixture preserves exact binding");
        if (v3) {
            check(v3->validate(&error),
                  "mixed library v3 fixture validates: " + error);
        }

        // Duplicate treeType remains rejected. Write a second file whose
        // treeType collides with lib-v1 without overwriting the fixture.
        geojson::Value dupRoot;
        check(parseJson(([&] {
                  TreeDocument d = source;
                  d.treeType = "lib-v1";
                  d.foliagePath = "foliage/lib-v1.vkfoliage";
                  return d.serialize();
              })(), dupRoot),
              "duplicate fixture parse");
        check(writeTempFile(temp / "zz-duplicate.vktree",
                            documentJsonString(dupRoot)).empty(),
              "duplicate fixture written");
        TreeDocumentLibrary duplicateLibrary;
        error.clear();
        check(!duplicateLibrary.loadDirectory(temp.string(), &error) &&
                  error.find("duplicate tree type 'lib-v1'") !=
                      std::string::npos,
              "mixed library duplicate treeType rejected: " + error);
        std::filesystem::remove(temp / "zz-duplicate.vktree", ec);

        // Invalid document still fails with existing load behavior.
        check(writeTempFile(temp / "zz-invalid.vktree", "{").empty(),
              "invalid mixed library fixture written");
        TreeDocumentLibrary invalidLibrary;
        error.clear();
        check(!invalidLibrary.loadDirectory(temp.string(), &error) &&
                  error.find("JSON parse error") != std::string::npos,
              "mixed library invalid document rejected: " + error);
        std::filesystem::remove_all(temp, ec);
    }

    // toModel() stays independent of semantic binding.
    {
        TreeDocument emptyModelDoc = source;
        emptyModelDoc.parameters.materials = BotanicalMaterialBinding{};
        TreeDocument boundModelDoc = source;
        boundModelDoc.parameters.materials = validBinding;
        emptyModelDoc.hasFoliage = true;
        boundModelDoc.hasFoliage = true;
        emptyModelDoc.foliage = populated.foliage;
        boundModelDoc.foliage = populated.foliage;
        emptyModelDoc.foliage.parameters = populated.foliage.parameters;
        boundModelDoc.foliage.parameters = populated.foliage.parameters;
        const ModelDocument emptyModel = emptyModelDoc.toModel();
        const ModelDocument boundModel = boundModelDoc.toModel();
        check(emptyModel.serialize() == boundModel.serialize() &&
                  emptyModel.contentHash() == boundModel.contentHash(),
              "toModel output independent of semantic binding");
        const tree::TreeExportStats emptyStats =
            tree::TreeExportStats::compute(emptyModelDoc, emptyModel);
        const tree::TreeExportStats boundStats =
            tree::TreeExportStats::compute(boundModelDoc, boundModel);
        check(emptyStats.contentHash == boundStats.contentHash &&
                  emptyStats.serializedBytes == boundStats.serializedBytes,
              "toModel statistics/hash independent of semantic binding");
    }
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

        if (!document.parameters.materials.empty()) {
            check(document.parameters.materials ==
                      BotanicalMaterialCatalog::defaultBinding(
                          document.parameters.species),
                  "migrated v3 tree binding matches authoritative defaultBinding: " +
                      document.treeType);
        } else {
            check(document.formatVersion == TreeDocument::kFormatVersion,
                  "legacy loaded tree reports canonical format version: " +
                      document.treeType);
        }
        const std::string serialized = document.serialize();
        TreeDocument round;
        check(round.deserialize(serialized, &error) &&
                  round.serialize() == serialized,
              "tree canonical serialization round-trips: " + document.treeType);
        check(round.parameters.materials == document.parameters.materials,
              "v3 canonical round-trip preserves asset binding state: " +
                  document.treeType);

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

    // In-memory species default binding persists in v3.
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
              "v3 canonical serialization preserves semantic binding: " + error);
        check(parsed.parameters.materials == document.parameters.materials &&
                  !parsed.parameters.materials.empty(),
              "v3 serialization persists in-memory semantic binding");
    }

    // v3 semantic material binding persistence matrix.
    if (const TreeDocument* source = library.findByType("cork-oak-young")) {
        testV3MaterialPersistence(*source);
    } else {
        check(false, "cork-oak-young source available for v3 tests");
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
