#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/document/TreeAssetBindingMigration.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace fs = std::filesystem;

namespace {

struct TestState {
    fs::path repoRoot;
    fs::path workRoot;
    int failures = 0;
    int checks = 0;

    void check(bool condition, const std::string& label,
               const std::string& detail = {}) {
        ++checks;
        if (condition) {
            std::cout << "PASS " << label << '\n';
        } else {
            ++failures;
            std::cout << "FAIL " << label;
            if (!detail.empty()) std::cout << ": " << detail;
            std::cout << '\n';
        }
    }
};

bool readBytes(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return true;
}

bool writeBytes(const fs::path& path, std::string_view data) {
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

uint64_t fnv1a64(std::string_view data) {
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

using FileMap = std::map<std::string, std::pair<uintmax_t, uint64_t>>;

FileMap snapshotFiles(const fs::path& root,
                      const std::vector<std::string>& extensions = {}) {
    FileMap result;
    std::error_code ec;
    if (!fs::exists(root, ec)) return result;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end;
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string ext = it->path().extension().string();
        if (!extensions.empty() &&
            std::find(extensions.begin(), extensions.end(), ext) ==
                extensions.end()) {
            continue;
        }
        std::string bytes;
        if (!readBytes(it->path(), bytes)) continue;
        const std::string rel =
            fs::relative(it->path(), root, ec).generic_string();
        result[rel] = {bytes.size(), fnv1a64(bytes)};
    }
    return result;
}

bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

int summaryCount(const std::string& output, const std::string& key) {
    const size_t line = output.find("SUMMARY ");
    if (line == std::string::npos) return -9999;
    const size_t end = output.find('\n', line);
    const std::string summary = output.substr(
        line, end == std::string::npos ? std::string::npos : end - line);
    const std::string token = " " + key + "=";
    const size_t pos = summary.find(token);
    if (pos == std::string::npos) return -9998;
    size_t start = pos + token.size();
    size_t finish = start;
    while (finish < summary.size() && summary[finish] >= '0' &&
           summary[finish] <= '9') {
        ++finish;
    }
    if (finish == start) return -9997;
    try {
        return std::stoi(summary.substr(start, finish - start));
    } catch (...) {
        return -9996;
    }
}

int runTool(const std::vector<std::string>& args, std::string& out,
            std::string& err) {
    std::ostringstream outStream;
    std::ostringstream errStream;
    const int code = TreeAssetBindingMigration::run(args, outStream, errStream);
    out = outStream.str();
    err = errStream.str();
    return code;
}

bool downgradeV3ToV2(std::string& bytes, std::string& error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(bytes, root, parseError) || !root.isObject()) {
        error = "parse fixture source: " + parseError;
        return false;
    }
    const geojson::Value* version = root.find("version");
    if (!version || version->type != geojson::Value::Type::Number) {
        error = "fixture source has no numeric version";
        return false;
    }
    if (version->number == 3.0) {
        geojson::Value* mutableVersion = documentJsonMutableMember(root, "version");
        mutableVersion->number = 2.0;
        geojson::Value* parameters =
            documentJsonMutableMember(root, "parameters");
        if (parameters && parameters->isObject()) {
            auto& object = parameters->object;
            object.erase(std::remove_if(object.begin(), object.end(),
                                        [](const auto& member) {
                                            return member.first == "materials";
                                        }),
                         object.end());
        }
        bytes = documentJsonString(root) + "\n";
    }
    return true;
}

bool prepareFixture(const TestState& state, const fs::path& fixtureRoot,
                    const fs::path& originalTreesRoot, bool full) {
    std::error_code ec;
    fs::remove_all(fixtureRoot, ec);
    fs::remove_all(originalTreesRoot, ec);
    fs::create_directories(fixtureRoot, ec);
    fs::create_directories(originalTreesRoot, ec);

    auto copyFile = [&](const fs::path& source, const fs::path& dest) {
        std::string bytes;
        if (!readBytes(source, bytes)) return false;
        if (!writeBytes(dest, bytes)) return false;
        return true;
    };
    auto processTree = [&](const fs::path& source) {
        const fs::path rel = fs::relative(source, state.repoRoot, ec);
        if (ec) return false;
        std::string bytes;
        if (!readBytes(source, bytes)) return false;
        std::string error;
        if (!downgradeV3ToV2(bytes, error)) {
            std::cerr << "fixture downgrade failed for " << rel.generic_string()
                      << ": " << error << '\n';
            return false;
        }
        if (!writeBytes(fixtureRoot / rel, bytes)) return false;
        return writeBytes(originalTreesRoot / rel, bytes);
    };

    if (full) {
        for (fs::recursive_directory_iterator it(state.repoRoot / "assets/trees",
                                                 ec),
             end;
             !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string ext = it->path().extension().string();
            if (ext == ".vktree") {
                if (!processTree(it->path())) return false;
            } else if (ext == ".vkfoliage") {
                const fs::path rel = fs::relative(it->path(), state.repoRoot, ec);
                if (!copyFile(it->path(), fixtureRoot / rel)) return false;
            }
        }
        for (fs::recursive_directory_iterator it(
                 state.repoRoot / "assets/models/trees", ec),
             end;
             !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            if (it->path().extension() != ".vkmodel") continue;
            const fs::path rel = fs::relative(it->path(), state.repoRoot, ec);
            if (!copyFile(it->path(), fixtureRoot / rel)) return false;
        }
    } else {
        for (fs::directory_iterator it(state.repoRoot / "assets/trees", ec), end;
             !ec && it != end; it.increment(ec)) {
            if (it->is_regular_file(ec) &&
                it->path().extension() == ".vktree") {
                if (!processTree(it->path())) return false;
            }
        }
        for (fs::directory_iterator it(state.repoRoot / "assets/trees/foliage",
                                       ec),
             end;
             !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec) ||
                it->path().extension() != ".vkfoliage")
                continue;
            const fs::path rel = fs::relative(it->path(), state.repoRoot, ec);
            if (!copyFile(it->path(), fixtureRoot / rel)) return false;
        }
        for (fs::directory_iterator it(state.repoRoot / "assets/models/trees",
                                       ec),
             end;
             !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec) ||
                it->path().extension() != ".vkmodel")
                continue;
            const fs::path rel = fs::relative(it->path(), state.repoRoot, ec);
            if (!copyFile(it->path(), fixtureRoot / rel)) return false;
        }
    }
    return true;
}

bool jsonEqual(const geojson::Value& a, const geojson::Value& b,
               bool ignoreMigrationDelta, const std::string& path,
               std::string& difference) {
    if (a.type != b.type) {
        difference = path + ": type differs";
        return false;
    }
    switch (a.type) {
        case geojson::Value::Type::Null: return true;
        case geojson::Value::Type::Bool:
            if (a.boolean != b.boolean) {
                difference = path + ": bool differs";
                return false;
            }
            return true;
        case geojson::Value::Type::Number:
            if (a.number != b.number) {
                difference = path + ": number differs";
                return false;
            }
            return true;
        case geojson::Value::Type::String:
            if (a.string != b.string) {
                difference = path + ": string differs";
                return false;
            }
            return true;
        case geojson::Value::Type::Array:
            if (a.array.size() != b.array.size()) {
                difference = path + ": array size differs";
                return false;
            }
            for (size_t i = 0; i < a.array.size(); ++i) {
                if (!jsonEqual(a.array[i], b.array[i], ignoreMigrationDelta,
                               path + "[" + std::to_string(i) + "]",
                               difference)) {
                    return false;
                }
            }
            return true;
        case geojson::Value::Type::Object: {
            auto ignored = [&](const std::string& key) {
                if (!ignoreMigrationDelta) return false;
                if (path.empty() && key == "version") return true;
                if (path == "parameters" && key == "materials") return true;
                return false;
            };
            for (const auto& [key, value] : a.object) {
                if (ignored(key)) continue;
                const std::string child = path.empty() ? key : path + "." + key;
                const geojson::Value* other = b.find(key);
                if (!other) {
                    difference = child + ": missing";
                    return false;
                }
                if (!jsonEqual(value, *other, ignoreMigrationDelta, child,
                               difference)) {
                    return false;
                }
            }
            for (const auto& [key, value] : b.object) {
                (void)value;
                if (ignored(key)) continue;
                if (!a.find(key)) {
                    difference = (path.empty() ? key : path + "." + key) +
                                 ": unexpected";
                    return false;
                }
            }
            return true;
        }
    }
    return false;
}

bool parseJsonFile(const fs::path& path, geojson::Value& root,
                   std::string& error) {
    std::string bytes;
    if (!readBytes(path, bytes)) {
        error = "cannot read " + path.generic_string();
        return false;
    }
    if (!geojson::parse(bytes, root, error)) return false;
    if (!root.isObject()) {
        error = "root is not an object: " + path.generic_string();
        return false;
    }
    return true;
}

const geojson::Value* objectMember(const geojson::Value& object,
                                   const char* key) {
    return documentJsonMember(object, key);
}

bool manifestBindingMatches(const geojson::Value& binding,
                            const BotanicalMaterialBinding& expected) {
    if (!binding.isObject()) return false;
    static const char* const slots[6] = {
        "trunkBark", "branchBark", "rootBark",
        "exposedRoot", "deadwood", "detailWood"};
    const std::string values[6] = {
        expected.trunkBark, expected.branchBark, expected.rootBark,
        expected.exposedRoot, expected.deadwood, expected.detailWood};
    if (binding.object.size() != 6) return false;
    for (size_t i = 0; i < 6; ++i) {
        const geojson::Value* slot = objectMember(binding, slots[i]);
        if (!slot || slot->type != geojson::Value::Type::String ||
            slot->string != values[i]) {
            return false;
        }
    }
    return true;
}

bool verifyMigratedTree(const fs::path& path,
                        const BotanicalMaterialBinding& expected,
                        std::string& error) {
    TreeDocument document;
    if (!document.loadFromFile(path.string(), &error)) return false;
    if (document.formatVersion != TreeDocument::kFormatVersion) {
        error = "formatVersion is not 3";
        return false;
    }
    if (document.parameters.materials != expected) {
        error = "binding differs from defaultBinding";
        return false;
    }
    if (!document.hasFoliage) {
        error = "foliage sidecar not loaded";
        return false;
    }
    if (!document.validate(&error)) return false;
    return true;
}

void restoreFile(const fs::path& path, const std::string& bytes) {
    writeBytes(path, bytes);
}

bool verifyFixtureSnapshots(const TestState& state,
                            const fs::path& fixtureRoot,
                            const fs::path& originalTreesRoot,
                            const std::vector<fs::path>& trees,
                            std::string& error) {
    for (const fs::path& rel : trees) {
        std::string originalBytes;
        std::string migratedBytes;
        if (!readBytes(originalTreesRoot / rel, originalBytes) ||
            !readBytes(fixtureRoot / rel, migratedBytes)) {
            error = "cannot read " + rel.generic_string();
            return false;
        }
        geojson::Value originalJson;
        geojson::Value migratedJson;
        std::string parseError;
        if (!geojson::parse(originalBytes, originalJson, parseError) ||
            !geojson::parse(migratedBytes, migratedJson, parseError)) {
            error = "parse failed for " + rel.generic_string() + ": " +
                    parseError;
            return false;
        }
        std::string difference;
        if (!jsonEqual(originalJson, migratedJson, true, "", difference)) {
            error = rel.generic_string() + ": " + difference;
            return false;
        }
        const geojson::Value* version = migratedJson.find("version");
        if (!version || version->type != geojson::Value::Type::Number ||
            version->number != 3.0) {
            error = rel.generic_string() + ": migrated version is not 3";
            return false;
        }
        const geojson::Value* params = migratedJson.find("parameters");
        const geojson::Value* species = params ? params->find("species") : nullptr;
        const geojson::Value* materials =
            params ? params->find("materials") : nullptr;
        if (!species || species->type != geojson::Value::Type::Number ||
            !materials) {
            error = rel.generic_string() + ": missing species/materials";
            return false;
        }
        const auto speciesId =
            static_cast<tree::TreeSpeciesId>(static_cast<int>(species->number));
        const BotanicalMaterialBinding expected =
            BotanicalMaterialCatalog::defaultBinding(speciesId);
        if (!manifestBindingMatches(*materials, expected)) {
            error = rel.generic_string() + ": binding mismatch";
            return false;
        }
        if (!verifyMigratedTree(fixtureRoot / rel, expected, error)) {
            error = rel.generic_string() + ": " + error;
            return false;
        }
    }
    (void)state;
    return true;
}

bool setMode(const fs::path& path, fs::perms perms) {
    std::error_code ec;
    fs::permissions(path, perms, fs::perm_options::replace, ec);
    return !ec;
}

std::string unexpectedFaultsOff() {
    unsetenv("TREE_ASSET_MIGRATION_FAULT");
    unsetenv("TREE_ASSET_MIGRATION_ROLLBACK_FAULT");
    return {};
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: tree_asset_migration_test <repoRoot> <workRoot>\n";
        return 2;
    }
    TestState state;
    state.repoRoot = fs::absolute(argv[1]).lexically_normal();
    state.workRoot = fs::absolute(argv[2]).lexically_normal();
    std::error_code ec;
    fs::remove_all(state.workRoot, ec);
    fs::create_directories(state.workRoot, ec);
    unexpectedFaultsOff();

    // 1. Authoritative catalogues and bindings.
    {
        std::string error;
        state.check(tree::TreeValidationCatalog::validate(&error),
                    "validation catalogue valid", error);
        const auto entries = tree::TreeValidationCatalog::entries();
        state.check(entries.size() == 150,
                    "catalogue has 150 validation entries",
                    std::to_string(entries.size()));
        std::set<std::string> treeTypes;
        std::set<std::string> treePaths;
        for (const auto& entry : entries) {
            treeTypes.insert(entry.treeType);
            treePaths.insert(entry.treePath);
        }
        state.check(treeTypes.size() == 150 && treePaths.size() == 150,
                    "validation catalogue identities unique");
        state.check(treebiome::kFamilyCount * treebiome::kGenerations == 9,
                    "canonical catalogue has 9 entries");
        bool allBindingsValid = true;
        bool allNonEmpty = true;
        std::set<std::string> bindingRepresentations;
        for (size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
            const auto species = static_cast<tree::TreeSpeciesId>(i);
            const BotanicalMaterialBinding binding =
                BotanicalMaterialCatalog::defaultBinding(species);
            allNonEmpty = allNonEmpty && !binding.empty();
            std::string bindingError;
            const bool valid =
                BotanicalMaterialCatalog::validateBinding(binding, &bindingError);
            if (!valid) {
                allBindingsValid = false;
                state.check(false, "defaultBinding valid for species " +
                                       std::to_string(i), bindingError);
            }
            bindingRepresentations.insert(
                binding.trunkBark + "|" + binding.branchBark + "|" +
                binding.rootBark + "|" + binding.exposedRoot + "|" +
                binding.deadwood + "|" + binding.detailWood);
        }
        state.check(allBindingsValid, "all 30 default bindings validate");
        state.check(allNonEmpty, "all 30 default bindings are non-empty");
        state.check(bindingRepresentations.size() == 30,
                    "all 30 species have distinct canonical bindings");
    }

    // 2. Full 159-asset fixture: dry-run, scoped apply, snapshot/byte checks,
    // idempotence and known-but-unavailable preservation.
    {
        const fs::path fixture = state.workRoot / "full_fixture";
        const fs::path originalTrees = state.workRoot / "full_original_trees";
        state.check(prepareFixture(state, fixture, originalTrees, true),
                    "prepare full 159-asset v2 fixture");
        FileMap fullBefore = snapshotFiles(fixture);
        FileMap sidecarsBefore = snapshotFiles(fixture, {".vkfoliage"});
        FileMap modelsBefore = snapshotFiles(fixture, {".vkmodel"});

        std::string out1, err1, out2, err2;
        const int dryRcReal = runTool({"--dry-run", "--all", "--root",
                                       fixture.generic_string()},
                                       out1, err1);
        const int dryRcAgain = runTool({"--dry-run", "--all", "--root",
                                        fixture.generic_string()},
                                        out2, err2);
        state.check(dryRcReal == 0, "full fixture dry-run exits 0", err1);
        state.check(dryRcAgain == 0 && out1 == out2,
                    "full fixture dry-run deterministic");
        state.check(summaryCount(out1, "expected") == 159 &&
                        summaryCount(out1, "selected") == 159 &&
                        summaryCount(out1, "wouldMigrate") == 159 &&
                        summaryCount(out1, "migrated") == 0 &&
                        summaryCount(out1, "alreadyMigrated") == 0 &&
                        summaryCount(out1, "rejected") == 0 &&
                        summaryCount(out1, "sidecarsChecked") == 159 &&
                        summaryCount(out1, "modelsChecked") == 159,
                    "full fixture dry-run summary counts", out1);
        state.check(snapshotFiles(fixture) == fullBefore,
                    "full fixture dry-run writes nothing");
        state.check(!fs::exists(fixture / "logs"),
                    "full fixture dry-run creates no logs directory");

        std::string outLib, errLib, outDryLib, errDryLib;
        const int libRc = runTool(
            {"--apply", "--validation-library", "--root",
             fixture.generic_string(), "--manifest",
             "logs/tree-asset-migration/validation-library-manifest.json"},
            outLib, errLib);
        state.check(libRc == 0, "validation-library apply exits 0", errLib + outLib);
        state.check(summaryCount(outLib, "expected") == 150 &&
                        summaryCount(outLib, "selected") == 150 &&
                        summaryCount(outLib, "wouldMigrate") == 150 &&
                        summaryCount(outLib, "migrated") == 150 &&
                        summaryCount(outLib, "alreadyMigrated") == 0 &&
                        summaryCount(outLib, "rejected") == 0 &&
                        summaryCount(outLib, "sidecarsChecked") == 150 &&
                        summaryCount(outLib, "modelsChecked") == 150,
                    "validation-library apply summary counts", outLib);
        const fs::path libManifest =
            fixture / "logs/tree-asset-migration/validation-library-manifest.json";
        state.check(fs::exists(libManifest),
                    "validation-library manifest written");
        geojson::Value libManifestJson;
        std::string manifestError;
        const bool libManifestParsed =
            parseJsonFile(libManifest, libManifestJson, manifestError);
        state.check(libManifestParsed, "validation-library manifest valid JSON",
                    manifestError);
        if (libManifestParsed) {
            const geojson::Value* entries =
                libManifestJson.find("entries");
            const geojson::Value* summary =
                libManifestJson.find("summary");
            state.check(entries && entries->isArray() &&
                            entries->array.size() == 150,
                        "validation-library manifest has 150 entries");
            state.check(summary &&
                            objectMember(*summary, "migrated") &&
                            objectMember(*summary, "migrated")->number == 150 &&
                            objectMember(*summary, "rejected") &&
                            objectMember(*summary, "rejected")->number == 0,
                        "validation-library manifest summary correct");
            bool entriesValid = true;
            bool sorted = true;
            std::string previousPath;
            for (const auto& item : entries ? entries->array
                                            : std::vector<geojson::Value>{}) {
                const geojson::Value* path = objectMember(item, "treePath");
                const geojson::Value* provenance =
                    objectMember(item, "provenance");
                const geojson::Value* status = objectMember(item, "status");
                const geojson::Value* speciesId =
                    objectMember(item, "speciesId");
                const geojson::Value* binding = objectMember(item, "binding");
                const geojson::Value* before =
                    objectMember(item, "originalVersion");
                const geojson::Value* after =
                    objectMember(item, "resultVersion");
                const geojson::Value* treeBefore =
                    objectMember(item, "treeSha256Before");
                const geojson::Value* treeAfter =
                    objectMember(item, "treeSha256After");
                const geojson::Value* folBefore =
                    objectMember(item, "foliageSha256Before");
                const geojson::Value* folAfter =
                    objectMember(item, "foliageSha256After");
                const geojson::Value* modelBefore =
                    objectMember(item, "modelSha256Before");
                const geojson::Value* modelAfter =
                    objectMember(item, "modelSha256After");
                if (!path || !provenance || !status || !speciesId || !binding ||
                    !before || !after || !treeBefore || !treeAfter ||
                    !folBefore || !folAfter || !modelBefore || !modelAfter) {
                    entriesValid = false;
                    break;
                }
                if (!previousPath.empty() && path->string < previousPath) {
                    sorted = false;
                }
                previousPath = path->string;
                if (provenance->string != "library" ||
                    status->string != "migrated" ||
                    before->number != 2 || after->number != 3 ||
                    treeBefore->string == treeAfter->string ||
                    folBefore->string != folAfter->string ||
                    modelBefore->string != modelAfter->string) {
                    entriesValid = false;
                    break;
                }
                const BotanicalMaterialBinding expected =
                    BotanicalMaterialCatalog::defaultBinding(
                        static_cast<tree::TreeSpeciesId>(
                            static_cast<int>(speciesId->number)));
                if (!manifestBindingMatches(*binding, expected)) {
                    entriesValid = false;
                    break;
                }
            }
            state.check(entriesValid, "validation-library manifest entries valid");
            state.check(sorted, "manifest entries sorted by treePath");
        }
        state.check(snapshotFiles(fixture, {".vkfoliage"}) == sidecarsBefore &&
                        snapshotFiles(fixture, {".vkmodel"}) == modelsBefore,
                    "validation-library apply leaves sidecars/models unchanged");

        const int dryLibRc = runTool(
            {"--dry-run", "--validation-library", "--root",
             fixture.generic_string()},
            outDryLib, errDryLib);
        state.check(dryLibRc == 0 &&
                        summaryCount(outDryLib, "wouldMigrate") == 0 &&
                        summaryCount(outDryLib, "alreadyMigrated") == 150 &&
                        summaryCount(outDryLib, "rejected") == 0,
                    "validation-library dry-run reports 150 already migrated",
                    outDryLib);

        // Canonical apply with permission preservation and canonical
        // description preservation.
        const fs::path permTarget =
            fixture / "assets/trees/cork-oak-young.vktree";
        const fs::perms permMode = fs::perms::owner_read |
                                   fs::perms::owner_write |
                                   fs::perms::group_read;
        state.check(setMode(permTarget, permMode),
                    "set canonical fixture permission mode");
        std::string outCanon, errCanon;
        const int canonRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string(),
             "--manifest", "logs/tree-asset-migration/canonical-manifest.json"},
            outCanon, errCanon);
        state.check(canonRc == 0, "canonical apply exits 0",
                    errCanon + outCanon);
        state.check(summaryCount(outCanon, "expected") == 9 &&
                        summaryCount(outCanon, "selected") == 9 &&
                        summaryCount(outCanon, "wouldMigrate") == 9 &&
                        summaryCount(outCanon, "migrated") == 9 &&
                        summaryCount(outCanon, "alreadyMigrated") == 0 &&
                        summaryCount(outCanon, "rejected") == 0 &&
                        summaryCount(outCanon, "sidecarsChecked") == 9 &&
                        summaryCount(outCanon, "modelsChecked") == 9,
                    "canonical apply summary counts", outCanon);
        std::error_code permEc;
        state.check(fs::status(permTarget, permEc).permissions() == permMode,
                    "canonical apply preserves original file permissions");

        const int dryAllRc = runTool(
            {"--dry-run", "--all", "--root", fixture.generic_string()},
            out2, err2);
        state.check(dryAllRc == 0 &&
                        summaryCount(out2, "expected") == 159 &&
                        summaryCount(out2, "selected") == 159 &&
                        summaryCount(out2, "wouldMigrate") == 0 &&
                        summaryCount(out2, "migrated") == 0 &&
                        summaryCount(out2, "alreadyMigrated") == 159 &&
                        summaryCount(out2, "rejected") == 0 &&
                        summaryCount(out2, "sidecarsChecked") == 159 &&
                        summaryCount(out2, "modelsChecked") == 159,
                    "full fixture dry-run reports 159 already migrated",
                    out2 + err2);
        state.check(snapshotFiles(fixture, {".vkfoliage"}) == sidecarsBefore &&
                        snapshotFiles(fixture, {".vkmodel"}) == modelsBefore,
                    "all scoped applies leave sidecars/models byte-identical");

        // Snapshot preservation + TreeDocument reload validation on all 159.
        std::vector<fs::path> allTrees;
        for (fs::recursive_directory_iterator it(fixture / "assets/trees", ec),
             end;
             !ec && it != end; it.increment(ec)) {
            if (it->is_regular_file(ec) &&
                it->path().extension() == ".vktree") {
                allTrees.push_back(fs::relative(it->path(), fixture, ec));
            }
        }
        std::sort(allTrees.begin(), allTrees.end());
        state.check(allTrees.size() == 159,
                    "full fixture contains 159 migrated trees");
        std::string snapshotError;
        const bool snapshotsOk = verifyFixtureSnapshots(
            state, fixture, originalTrees, allTrees, snapshotError);
        state.check(snapshotsOk,
                    "all 159 snapshots preserve every JSON field except version/materials",
                    snapshotError);

        bool canonicalDescriptionsPreserved = true;
        for (size_t familyIndex = 0; familyIndex < treebiome::kFamilyCount;
             ++familyIndex) {
            for (size_t generation = 0; generation < treebiome::kGenerations;
                 ++generation) {
                const std::string type = treebiome::treeTypeName(
                    static_cast<treebiome::Family>(familyIndex), generation);
                geojson::Value before;
                geojson::Value after;
                std::string parseError;
                if (!geojson::parse(
                        [&] {
                            std::string bytes;
                            readBytes(originalTrees / "assets/trees" /
                                          (type + ".vktree"),
                                      bytes);
                            return std::string(bytes);
                        }(),
                        before, parseError) ||
                    !parseJsonFile(fixture / "assets/trees" /
                                       (type + ".vktree"),
                                   after, parseError)) {
                    canonicalDescriptionsPreserved = false;
                    break;
                }
                const geojson::Value* beforeMeta = before.find("metadata");
                const geojson::Value* afterMeta = after.find("metadata");
                const geojson::Value* beforeDesc =
                    beforeMeta ? beforeMeta->find("description") : nullptr;
                const geojson::Value* afterDesc =
                    afterMeta ? afterMeta->find("description") : nullptr;
                if (!beforeDesc || !afterDesc ||
                    beforeDesc->string != afterDesc->string ||
                    !contains(afterDesc->string, "v2 snapshot")) {
                    canonicalDescriptionsPreserved = false;
                    break;
                }
            }
        }
        state.check(canonicalDescriptionsPreserved,
                    "9 canonical v2 snapshot descriptions preserved verbatim");

        // Known-but-unavailable species identities: all 22 species' 110
        // library assets keep exact defaultBinding/validateBinding identities.
        static const std::set<int> knownUnavailableSpecies = {
            2, 5, 6, 7, 8, 10, 11, 12, 14, 15, 16, 17,
            18, 20, 21, 22, 23, 24, 25, 26, 27, 29};
        int unavailableAssets = 0;
        bool unavailableValid = true;
        for (const auto& entry : tree::TreeValidationCatalog::entries()) {
            if (!knownUnavailableSpecies.count(
                    static_cast<int>(entry.species))) {
                continue;
            }
            ++unavailableAssets;
            const BotanicalMaterialBinding expected =
                BotanicalMaterialCatalog::defaultBinding(entry.species);
            std::string bindingError;
            if (expected.empty() ||
                !BotanicalMaterialCatalog::validateBinding(expected,
                                                          &bindingError)) {
                unavailableValid = false;
                break;
            }
            std::string verifyError;
            if (!verifyMigratedTree(fixture / entry.treePath, expected,
                                    verifyError)) {
                unavailableValid = false;
                state.check(false, "known-unavailable asset valid: " +
                                       entry.treePath,
                            verifyError);
                break;
            }
        }
        state.check(unavailableAssets == 110,
                    "22 known-unavailable species cover 110 library assets",
                    std::to_string(unavailableAssets));
        state.check(unavailableValid,
                    "known-but-unavailable identities preserved verbatim");

        // Idempotent apply on the already-migrated full fixture.
        FileMap migratedTreeSnapshot = snapshotFiles(fixture, {".vktree"});
        std::string outIdem, errIdem;
        const int idemRc = runTool(
            {"--apply", "--all", "--root", fixture.generic_string(),
             "--manifest", "logs/tree-asset-migration/idempotent-manifest.json"},
            outIdem, errIdem);
        state.check(idemRc == 0 &&
                        summaryCount(outIdem, "wouldMigrate") == 0 &&
                        summaryCount(outIdem, "migrated") == 0 &&
                        summaryCount(outIdem, "alreadyMigrated") == 159 &&
                        summaryCount(outIdem, "rejected") == 0,
                    "idempotent apply reports 159 already migrated",
                    outIdem + errIdem);
        state.check(snapshotFiles(fixture, {".vktree"}) ==
                        migratedTreeSnapshot,
                    "idempotent apply rewrites no tree");
        state.check(!fs::exists(fixture / "logs/tree-asset-migration/recovery"),
                    "successful apply leaves no recovery directory");

        // Deterministic manifest across two identical canonical fixtures.
        const fs::path detA = state.workRoot / "det_a";
        const fs::path detB = state.workRoot / "det_b";
        const fs::path detOrigA = state.workRoot / "det_orig_a";
        const fs::path detOrigB = state.workRoot / "det_orig_b";
        prepareFixture(state, detA, detOrigA, false);
        prepareFixture(state, detB, detOrigB, false);
        std::string outA, errA, outB, errB;
        const int detRcA = runTool(
            {"--apply", "--canonical", "--root", detA.generic_string(),
             "--manifest", "manifest.json"},
            outA, errA);
        const int detRcB = runTool(
            {"--apply", "--canonical", "--root", detB.generic_string(),
             "--manifest", "manifest.json"},
            outB, errB);
        std::string manifestA;
        std::string manifestB;
        state.check(detRcA == 0 && detRcB == 0 && outA == outB &&
                        readBytes(detA / "manifest.json", manifestA) &&
                        readBytes(detB / "manifest.json", manifestB) &&
                        manifestA == manifestB,
                    "manifest and output deterministic across identical fixtures",
                    errA + errB + outA + outB);
    }

    // 3. Conflict rejection and unexpected-v2-data rejection.
    {
        const fs::path fixture = state.workRoot / "conflict_fixture";
        const fs::path originalTrees = state.workRoot / "conflict_original";
        prepareFixture(state, fixture, originalTrees, false);
        std::string out, err;
        const int applyRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            out, err);
        state.check(applyRc == 0, "conflict fixture initial canonical apply");

        const fs::path target =
            fixture / "assets/trees/cork-oak-young.vktree";
        std::string migratedBytes;
        readBytes(target, migratedBytes);
        geojson::Value treeJson;
        std::string parseError;
        geojson::parse(migratedBytes, treeJson, parseError);
        geojson::Value* params = documentJsonMutableMember(treeJson, "parameters");
        geojson::Value* materials =
            params ? documentJsonMutableMember(*params, "materials") : nullptr;
        geojson::Value* trunkBark =
            materials ? documentJsonMutableMember(*materials, "trunkBark")
                      : nullptr;
        const std::string originalTrunk = trunkBark ? trunkBark->string : "";
        if (trunkBark) trunkBark->string = "bark.quercus-ilex";
        std::string corruptBytes = documentJsonString(treeJson) + "\n";
        writeBytes(target, corruptBytes);
        FileMap beforeConflict = snapshotFiles(fixture, {".vktree"});
        std::string outConflict, errConflict;
        const int conflictRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            outConflict, errConflict);
        state.check(conflictRc == 1 &&
                        contains(outConflict, "code=conflict-binding") &&
                        contains(outConflict, "rejected=1") &&
                        snapshotFiles(fixture, {".vktree"}) == beforeConflict,
                    "wrong v3 binding conflict rejected without overwrite",
                    outConflict + errConflict);
        state.check(!fs::exists(fixture / "logs/tree-asset-migration/recovery"),
                    "conflict rejection leaves no recovery directory");

        // Partial v3 binding must be rejected without rewriting.
        restoreFile(target, migratedBytes);
        geojson::Value partialJson;
        geojson::parse(migratedBytes, partialJson, parseError);
        geojson::Value* partialParams =
            documentJsonMutableMember(partialJson, "parameters");
        geojson::Value* partialMaterials =
            partialParams
                ? documentJsonMutableMember(*partialParams, "materials")
                : nullptr;
        if (partialMaterials) {
            auto& object = partialMaterials->object;
            object.erase(std::remove_if(object.begin(), object.end(),
                                        [](const auto& item) {
                                            return item.first == "deadwood";
                                        }),
                         object.end());
        }
        writeBytes(target, documentJsonString(partialJson) + "\n");
        FileMap beforePartial = snapshotFiles(fixture, {".vktree"});
        std::string outPartial, errPartial;
        const int partialRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            outPartial, errPartial);
        state.check(partialRc == 1 &&
                        summaryCount(outPartial, "rejected") >= 1 &&
                        snapshotFiles(fixture, {".vktree"}) == beforePartial,
                    "partial v3 binding rejected without overwrite",
                    outPartial + errPartial);
        restoreFile(target, migratedBytes);
        state.check(!originalTrunk.empty(),
                    "conflict fixture test has original trunk identity");

        // Unexpected metadata on a v3 asset must be rejected.
        geojson::parse(migratedBytes, treeJson, parseError);
        if (geojson::Value* layer =
                documentJsonMutableMember(treeJson, "layerName")) {
            layer->string = "Unexpected Layer";
        }
        writeBytes(target, documentJsonString(treeJson) + "\n");
        FileMap beforeMetadata = snapshotFiles(fixture, {".vktree"});
        std::string outMeta, errMeta;
        const int metaRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            outMeta, errMeta);
        state.check(metaRc == 1 &&
                        contains(outMeta, "code=metadata-mismatch") &&
                        snapshotFiles(fixture, {".vktree"}) == beforeMetadata,
                    "v3 metadata mismatch rejected without overwrite",
                    outMeta + errMeta);
        restoreFile(target, migratedBytes);
    }

    // 4. v2 with unexpected parameters.materials, missing sidecar and extra
    // asset are all-or-nothing preflight rejections.
    {
        const fs::path fixture = state.workRoot / "invalid_fixture";
        const fs::path originalTrees = state.workRoot / "invalid_original";
        prepareFixture(state, fixture, originalTrees, false);
        const fs::path target =
            fixture / "assets/trees/cork-oak-young.vktree";
        std::string v2Bytes;
        readBytes(target, v2Bytes);
        geojson::Value json;
        std::string parseError;
        geojson::parse(v2Bytes, json, parseError);
        geojson::Value* params = documentJsonMutableMember(json, "parameters");
        geojson::Value materials = [&] {
            geojson::Value object;
            object.type = geojson::Value::Type::Object;
            static const char* const slots[6] = {
                "trunkBark", "branchBark", "rootBark",
                "exposedRoot", "deadwood", "detailWood"};
            for (const char* slot : slots) {
                geojson::Value empty;
                empty.type = geojson::Value::Type::String;
                documentJsonSetMember(object, slot, empty);
            }
            return object;
        }();
        if (params) documentJsonSetMember(*params, "materials", materials);
        writeBytes(target, documentJsonString(json) + "\n");
        FileMap before = snapshotFiles(fixture, {".vktree"});
        std::string out, err;
        const int rc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            out, err);
        state.check(rc == 1 &&
                        contains(out, "code=v2-unexpected-materials") &&
                        snapshotFiles(fixture, {".vktree"}) == before,
                    "v2 unexpected parameters.materials rejected atomically",
                    out + err);
        state.check(!fs::exists(fixture / "logs/tree-asset-migration/recovery"),
                    "preflight rejection creates no recovery backup");
        restoreFile(target, v2Bytes);

        // Missing sidecar.
        const fs::path sidecar =
            fixture / "assets/trees/foliage/cork-oak-young.vkfoliage";
        std::string sidecarBytes;
        readBytes(sidecar, sidecarBytes);
        fs::remove(sidecar);
        FileMap beforeMissing = snapshotFiles(fixture, {".vktree"});
        std::string outMissing, errMissing;
        const int missingRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            outMissing, errMissing);
        state.check(missingRc == 1 &&
                        contains(outMissing, "code=missing-sidecar") &&
                        snapshotFiles(fixture, {".vktree"}) == beforeMissing,
                    "missing sidecar rejected atomically",
                    outMissing + errMissing);
        writeBytes(sidecar, sidecarBytes);

        // Extra .vktree in selected catalogue scope.
        std::string treeBytes;
        readBytes(target, treeBytes);
        writeBytes(fixture / "assets/trees/extra-unexpected.vktree",
                   treeBytes);
        FileMap beforeExtra = snapshotFiles(fixture, {".vktree"});
        std::string outExtra, errExtra;
        const int extraRc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string()},
            outExtra, errExtra);
        state.check(extraRc == 1 &&
                        contains(outExtra, "code=unexpected-asset") &&
                        snapshotFiles(fixture, {".vktree"}) == beforeExtra,
                    "unexpected extra asset rejected atomically",
                    outExtra + errExtra);
        fs::remove(fixture / "assets/trees/extra-unexpected.vktree");
    }

    // 5. Write-failure rollback, manifest write failure rollback and
    // rollback-failure recovery through the persisted journal.
    {
        // Injected verify failure after the third write rollback.
        const fs::path fixture = state.workRoot / "rollback_fixture";
        const fs::path originalTrees = state.workRoot / "rollback_original";
        prepareFixture(state, fixture, originalTrees, false);
        FileMap original = snapshotFiles(fixture, {".vktree"});
        setenv("TREE_ASSET_MIGRATION_FAULT", "verify_fail_at=3", 1);
        std::string out, err;
        const int rc = runTool(
            {"--apply", "--canonical", "--root", fixture.generic_string(),
             "--manifest", "logs/tree-asset-migration/rollback-manifest.json"},
            out, err);
        unexpectedFaultsOff();
        state.check(rc == 1 &&
                        contains(out, "code=injected-verify-failure") &&
                        summaryCount(out, "migrated") == 0 &&
                        snapshotFiles(fixture, {".vktree"}) == original,
                    "post-write verification failure rolls back all trees",
                    out + err);
        state.check(!fs::exists(fixture / "logs/tree-asset-migration/recovery") &&
                        !fs::exists(fixture / "logs/tree-asset-migration/rollback-manifest.json"),
                    "successful rollback removes recovery data and manifest");

        // Manifest write failure must roll back migrated assets.
        const fs::path manifestFixture =
            state.workRoot / "manifest_failure_fixture";
        const fs::path manifestOriginal =
            state.workRoot / "manifest_failure_original";
        prepareFixture(state, manifestFixture, manifestOriginal, false);
        FileMap manifestBefore =
            snapshotFiles(manifestFixture, {".vktree"});
        setenv("TREE_ASSET_MIGRATION_FAULT", "manifest_write_fail", 1);
        std::string outManifest, errManifest;
        const int manifestRc = runTool(
            {"--apply", "--canonical", "--root",
             manifestFixture.generic_string(), "--manifest",
             "logs/tree-asset-migration/manifest.json"},
            outManifest, errManifest);
        unexpectedFaultsOff();
        state.check(manifestRc == 1 &&
                        contains(outManifest, "code=manifest-write-failed") &&
                        summaryCount(outManifest, "migrated") == 0 &&
                        snapshotFiles(manifestFixture, {".vktree"}) ==
                            manifestBefore,
                    "manifest write failure rolls back all trees",
                    outManifest + errManifest);
        state.check(!fs::exists(manifestFixture /
                                "logs/tree-asset-migration/manifest.json") &&
                        !fs::exists(manifestFixture /
                                    "logs/tree-asset-migration/recovery"),
                    "manifest write failure leaves no manifest/recovery data");

        // Rollback failure keeps journal+backup and subsequent apply recovers
        // before migrating successfully.
        const fs::path recoveryFixture = state.workRoot / "recovery_fixture";
        const fs::path recoveryOriginal =
            state.workRoot / "recovery_original";
        prepareFixture(state, recoveryFixture, recoveryOriginal, false);
        FileMap recoveryBefore =
            snapshotFiles(recoveryFixture, {".vktree"});
        setenv("TREE_ASSET_MIGRATION_FAULT", "verify_fail_at=2", 1);
        // Reverse-order rollback attempts backups 9..1; backup 8 is the
        // second written canonical tree (index 1), so fail that restore and
        // leave one migrated file in place.
        setenv("TREE_ASSET_MIGRATION_ROLLBACK_FAULT", "fail_at=8", 1);
        std::string outRecovery, errRecovery;
        const int recoveryFailRc = runTool(
            {"--apply", "--canonical", "--root",
             recoveryFixture.generic_string()},
            outRecovery, errRecovery);
        unexpectedFaultsOff();
        const fs::path recoveryDir =
            recoveryFixture / "logs/tree-asset-migration/recovery";
        state.check(recoveryFailRc == 1 &&
                        contains(outRecovery, "RECOVERY_REQUIRED") &&
                        contains(outRecovery, "code=rollback-failed") &&
                        fs::exists(recoveryDir / "journal.json") &&
                        fs::exists(recoveryDir / "backup"),
                    "rollback failure retains recovery journal and backups",
                    outRecovery + errRecovery);
        state.check(snapshotFiles(recoveryFixture, {".vktree"}) !=
                        recoveryBefore,
                    "injected rollback failure leaves at least one migrated tree");

        std::string outPending, errPending;
        FileMap pendingBefore =
            snapshotFiles(recoveryFixture);
        const int pendingRc = runTool(
            {"--dry-run", "--canonical", "--root",
             recoveryFixture.generic_string()},
            outPending, errPending);
        state.check(pendingRc == 1 &&
                        contains(outPending, "code=pending-recovery") &&
                        snapshotFiles(recoveryFixture) == pendingBefore,
                    "dry-run reports pending recovery without writing",
                    outPending + errPending);

        std::string outRecovered, errRecovered;
        const int recoveredRc = runTool(
            {"--apply", "--canonical", "--root",
             recoveryFixture.generic_string()},
            outRecovered, errRecovered);
        state.check(recoveredRc == 0 &&
                        contains(outRecovered, "RECOVERED path=") &&
                        summaryCount(outRecovered, "migrated") == 9 &&
                        summaryCount(outRecovered, "rejected") == 0 &&
                        !fs::exists(recoveryDir),
                    "apply recovers interrupted journal then migrates all 9",
                    outRecovered + errRecovered);
        bool allRecoveredMigrated = true;
        for (fs::recursive_directory_iterator it(
                 recoveryFixture / "assets/trees", ec),
             end;
             !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec) ||
                it->path().extension() != ".vktree")
                continue;
            geojson::Value json;
            std::string parseError;
            if (!geojson::parse(
                    [&] {
                        std::string bytes;
                        readBytes(it->path(), bytes);
                        return std::string(bytes);
                    }(),
                    json, parseError)) {
                allRecoveredMigrated = false;
                break;
            }
            const geojson::Value* version = json.find("version");
            const geojson::Value* params = json.find("parameters");
            const geojson::Value* species =
                params ? params->find("species") : nullptr;
            const geojson::Value* materials =
                params ? params->find("materials") : nullptr;
            if (!version || version->number != 3.0 || !species ||
                !materials ||
                !manifestBindingMatches(
                    *materials,
                    BotanicalMaterialCatalog::defaultBinding(
                        static_cast<tree::TreeSpeciesId>(
                            static_cast<int>(species->number))))) {
                allRecoveredMigrated = false;
                break;
            }
        }
        state.check(allRecoveredMigrated,
                    "recovered fixture ends with all 9 migrated v3 assets");
    }

    // 6. Production read-only dry-run (no writes to committed assets).
    {
        FileMap productionBefore = snapshotFiles(state.repoRoot / "assets/trees");
        FileMap productionModelsBefore =
            snapshotFiles(state.repoRoot / "assets/models/trees");
        std::string out, err;
        const int rc = runTool({"--dry-run", "--all", "--root",
                                state.repoRoot.generic_string()},
                               out, err);
        state.check(rc == 0 &&
                        summaryCount(out, "expected") == 159 &&
                        summaryCount(out, "selected") == 159 &&
                        summaryCount(out, "wouldMigrate") == 0 &&
                        summaryCount(out, "migrated") == 0 &&
                        summaryCount(out, "alreadyMigrated") == 159 &&
                        summaryCount(out, "rejected") == 0 &&
                        summaryCount(out, "sidecarsChecked") == 159 &&
                        summaryCount(out, "modelsChecked") == 159,
                    "production read-only dry-run reports 159 already migrated",
                    out + err);
        state.check(snapshotFiles(state.repoRoot / "assets/trees") ==
                        productionBefore &&
                        snapshotFiles(state.repoRoot / "assets/models/trees") ==
                            productionModelsBefore,
                    "production dry-run writes nothing");
    }

    std::cout << "TREE_ASSET_MIGRATION_TEST checks=" << state.checks
              << " failures=" << state.failures << '\n';
    return state.failures == 0 ? 0 : 1;
}
