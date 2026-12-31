#include "src/world/trees/document/TreeAssetBindingMigration.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace fs = std::filesystem;

namespace {

constexpr const char* kManifestFormat =
    "vulkan-tree-asset-migration-manifest";
constexpr const char* kRecoveryFormat =
    "vulkan-tree-asset-migration-recovery";
constexpr const char* kRecoveryRelativeDirectory =
    "logs/tree-asset-migration/recovery";
constexpr const char* kExpectedEngineVersion = "0.1.0";

struct Options {
    enum class Action { None, DryRun, Apply };
    enum class Scope { None, Canonical, ValidationLibrary, All };
    Action action = Action::None;
    Scope scope = Scope::None;
    std::string root = ".";
    std::string manifestPath;
    bool help = false;
};

struct FaultConfig {
    int saveFailAt = 0;
    int verifyFailAt = 0;
    bool manifestWriteFail = false;
    int rollbackFailAt = 0;
};

struct ErrorRecord {
    std::string code;
    std::string path;
    std::string message;
};

struct CatalogueAsset {
    std::string treePath;
    std::string provenance;
    std::string treeType;
    std::string layerName;
    std::string family;
    tree::TreeSpeciesId species = tree::TreeSpeciesId::CorkOak;
    tree::TreeAgeStage ageStage = tree::TreeAgeStage::Mature;
    tree::TreeSeason season = tree::TreeSeason::Summer;
    int seed = 0;
    float worldHeight = 0.0f;
    int trunkMaterial = 0;
    std::vector<int> placementMaterials;
    std::string foliageRef;
    std::string modelRef;
    std::string foliagePath;
    std::string modelPath;
    BotanicalMaterialBinding expectedBinding;
    std::string bindingSource;
};

struct MigrationEntry {
    CatalogueAsset asset;
    int originalVersion = -1;
    int resultVersion = -1;
    std::string status;
    std::string errorCode;
    std::string errorMessage;
    std::string treeShaBefore;
    std::string treeShaAfter;
    std::string foliageSha;
    std::string modelSha;
    uintmax_t treeSize = 0;
    uintmax_t foliageSize = 0;
    uintmax_t modelSize = 0;
    fs::perms originalPermissions = fs::perms::none;
};

struct Summary {
    int expected = 0;
    int selected = 0;
    int wouldMigrate = 0;
    int migrated = 0;
    int alreadyMigrated = 0;
    int rejected = 0;
    int sidecarsChecked = 0;
    int modelsChecked = 0;
};

struct PreflightResult {
    std::vector<MigrationEntry> entries;
    std::vector<ErrorRecord> errors;
    int extraRejected = 0;
    Summary summary;
};

struct RecoveryBackup {
    std::string treePath;
    std::string originalSha256;
    uintmax_t originalSize = 0;
    unsigned permissions = 0;
    std::string backupRelativePath;
};

// ---------------------------------------------------------------------------
// Small utilities

std::string trim(std::string_view text) {
    size_t begin = 0;
    while (begin < text.size() &&
           std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    size_t end = text.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::vector<std::string> split(std::string_view text, char delimiter) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t pos = text.find(delimiter, start);
        if (pos == std::string_view::npos) {
            out.emplace_back(text.substr(start));
            break;
        }
        out.emplace_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return out;
}

std::string jsonString(const std::string& text) {
    geojson::Value value;
    value.type = geojson::Value::Type::String;
    value.string = text;
    return documentJsonString(value);
}

std::string lowerHex(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

// ---------------------------------------------------------------------------
// SHA-256 (dependency-free, deterministic file/content checksums)

class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        state_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                  0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
        bufferSize_ = 0;
        totalBits_ = 0;
    }

    void update(const void* data, size_t size) {
        const auto* bytes = static_cast<const uint8_t*>(data);
        totalBits_ += static_cast<uint64_t>(size) * 8u;
        while (size > 0) {
            const size_t take = std::min(size, 64u - bufferSize_);
            std::memcpy(buffer_.data() + bufferSize_, bytes, take);
            bufferSize_ += take;
            bytes += take;
            size -= take;
            if (bufferSize_ == 64) {
                transform(buffer_.data());
                bufferSize_ = 0;
            }
        }
    }

    std::string finalHex() {
        const uint64_t bits = totalBits_;
        buffer_[bufferSize_++] = 0x80u;
        if (bufferSize_ > 56) {
            while (bufferSize_ < 64) buffer_[bufferSize_++] = 0;
            transform(buffer_.data());
            bufferSize_ = 0;
        }
        while (bufferSize_ < 56) buffer_[bufferSize_++] = 0;
        for (int i = 7; i >= 0; --i) {
            buffer_[bufferSize_++] =
                static_cast<uint8_t>((bits >> (i * 8)) & 0xffu);
        }
        transform(buffer_.data());
        std::array<char, 65> text{};
        for (size_t i = 0; i < 8; ++i) {
            std::snprintf(text.data() + i * 8, 9, "%08x", state_[i]);
        }
        return std::string(text.data(), 64);
    }

private:
    static uint32_t rotateRight(uint32_t value, uint32_t bits) {
        return (value >> bits) | (value << (32u - bits));
    }

    void transform(const uint8_t* block) {
        static constexpr uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
            0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
            0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
            0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
            0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
            0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
            0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
            0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
            0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        std::array<uint32_t, 64> w{};
        for (size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (size_t i = 16; i < 64; ++i) {
            const uint32_t s0 = rotateRight(w[i - 15], 7) ^
                                rotateRight(w[i - 15], 18) ^
                                (w[i - 15] >> 3);
            const uint32_t s1 = rotateRight(w[i - 2], 17) ^
                                rotateRight(w[i - 2], 19) ^
                                (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (size_t i = 0; i < 64; ++i) {
            const uint32_t s1 = rotateRight(e, 6) ^ rotateRight(e, 11) ^
                                rotateRight(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = h + s1 + ch + k[i] + w[i];
            const uint32_t s0 = rotateRight(a, 2) ^ rotateRight(a, 13) ^
                                rotateRight(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = s0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::array<uint32_t, 8> state_{};
    std::array<uint8_t, 64> buffer_{};
    size_t bufferSize_ = 0;
    uint64_t totalBits_ = 0;
};

std::string sha256Hex(std::string_view data) {
    Sha256 sha;
    sha.update(data.data(), data.size());
    return sha.finalHex();
}

bool readFileBytes(const fs::path& path, std::string& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open file: " + path.generic_string();
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (!in.good() && !in.eof()) {
        error = "failed reading file: " + path.generic_string();
        return false;
    }
    out = buffer.str();
    return true;
}

bool writeFileBytes(const fs::path& path, std::string_view data,
                    std::string& error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot open file for writing: " + path.generic_string();
        return false;
    }
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
    if (!out) {
        error = "failed writing file: " + path.generic_string();
        return false;
    }
    return true;
}

bool writeFileAtomic(const fs::path& path, std::string_view data,
                     bool createParentDirectories,
                     std::vector<fs::path>* createdDirectories,
                     std::string& error) {
    const fs::path parent = path.parent_path();
    std::vector<fs::path> missingDirs;
    if (createParentDirectories && !parent.empty()) {
        fs::path probe = parent;
        while (!probe.empty() && !fs::exists(probe)) {
            missingDirs.push_back(probe);
            const fs::path next = probe.parent_path();
            if (next == probe) break;
            probe = next;
        }
        std::error_code ec;
        fs::create_directories(parent, ec);
        if (ec) {
            error = "cannot create parent directory for " + path.generic_string() +
                    ": " + ec.message();
            return false;
        }
        if (createdDirectories) {
            for (auto it = missingDirs.rbegin(); it != missingDirs.rend(); ++it) {
                createdDirectories->push_back(*it);
            }
        }
    }
    const fs::path temp = fs::path(path.string() + ".tmp");
    std::string writeError;
    if (!writeFileBytes(temp, data, writeError)) {
        std::error_code cleanup;
        fs::remove(temp, cleanup);
        error = writeError;
        return false;
    }
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec) {
        std::error_code cleanup;
        fs::remove(temp, cleanup);
        error = "failed to replace " + path.generic_string() + ": " +
                ec.message();
        return false;
    }
    return true;
}

bool writeFileAtomicPreservingPermissions(const fs::path& path,
                                          std::string_view data,
                                          fs::perms permissions,
                                          std::string& error) {
    const fs::path temp = fs::path(path.string() + ".migration.tmp");
    std::string writeError;
    if (!writeFileBytes(temp, data, writeError)) {
        std::error_code cleanup;
        fs::remove(temp, cleanup);
        error = writeError;
        return false;
    }
    std::error_code ec;
    if (permissions != fs::perms::none) {
        fs::permissions(temp, permissions, fs::perm_options::replace, ec);
        if (ec) {
            std::error_code cleanup;
            fs::remove(temp, cleanup);
            error = "cannot restore permissions on " + path.generic_string() +
                    ": " + ec.message();
            return false;
        }
    }
    fs::rename(temp, path, ec);
    if (ec) {
        std::error_code cleanup;
        fs::remove(temp, cleanup);
        error = "failed to replace " + path.generic_string() + ": " +
                ec.message();
        return false;
    }
    return true;
}

bool sha256File(const fs::path& path, std::string& hex, uintmax_t& size,
                std::string& error) {
    std::string bytes;
    if (!readFileBytes(path, bytes, error)) return false;
    size = bytes.size();
    hex = sha256Hex(bytes);
    return true;
}

std::string normalizedRelative(const fs::path& path) {
    return path.lexically_normal().generic_string();
}

bool isWithinPath(const fs::path& child, const fs::path& parent) {
    const fs::path c = fs::absolute(child).lexically_normal();
    const fs::path p = fs::absolute(parent).lexically_normal();
    auto ci = c.begin();
    auto pi = p.begin();
    for (; pi != p.end(); ++pi) {
        if (ci == c.end() || *ci != *pi) return false;
        ++ci;
    }
    // A path equal to the directory itself counts as within for safety checks.
    return true;
}

// ---------------------------------------------------------------------------
// JSON value helpers

geojson::Value jObject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value jArray() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

geojson::Value jString(const std::string& text) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = text;
    return v;
}

geojson::Value jNumber(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value jBool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

std::string bindingSlot(const BotanicalMaterialBinding& binding, size_t index) {
    switch (index) {
        case 0: return binding.trunkBark;
        case 1: return binding.branchBark;
        case 2: return binding.rootBark;
        case 3: return binding.exposedRoot;
        case 4: return binding.deadwood;
        default: return binding.detailWood;
    }
}

const char* const kMaterialSlotNames[6] = {
    "trunkBark", "branchBark", "rootBark",
    "exposedRoot", "deadwood", "detailWood"};

geojson::Value bindingToJson(const BotanicalMaterialBinding& binding) {
    geojson::Value object = jObject();
    for (size_t i = 0; i < 6; ++i) {
        documentJsonSetMember(object, kMaterialSlotNames[i],
                              jString(bindingSlot(binding, i)));
    }
    return object;
}

bool bindingMatchesJsonObject(const geojson::Value& object,
                              const BotanicalMaterialBinding& expected,
                              std::string* error) {
    if (!object.isObject()) {
        if (error) *error = "parameters.materials is not an object";
        return false;
    }
    if (object.object.size() != 6) {
        if (error) *error = "parameters.materials does not contain exactly six slots";
        return false;
    }
    for (size_t i = 0; i < 6; ++i) {
        const geojson::Value* member =
            documentJsonMember(object, kMaterialSlotNames[i]);
        if (!member || member->type != geojson::Value::Type::String) {
            if (error) *error = std::string("parameters.materials.") +
                                kMaterialSlotNames[i] + " is missing or not a string";
            return false;
        }
        if (member->string != bindingSlot(expected, i)) {
            if (error) *error = std::string("parameters.materials.") +
                                kMaterialSlotNames[i] + " differs from authoritative binding";
            return false;
        }
    }
    return true;
}

std::string bindingDescription(const BotanicalMaterialBinding& binding) {
    std::ostringstream out;
    for (size_t i = 0; i < 6; ++i) {
        if (i > 0) out << ',';
        out << kMaterialSlotNames[i] << ':' << bindingSlot(binding, i);
    }
    return out.str();
}

// Recursively compares parsed JSON values. When `allowMigrationDelta` is true,
// only top-level `version` and `parameters.materials` are ignored.
bool jsonEqualWithMigrationDelta(const geojson::Value& a,
                                 const geojson::Value& b,
                                 bool allowMigrationDelta,
                                 const std::string& path,
                                 std::string& difference) {
    auto fail = [&](const std::string& detail) {
        difference = path.empty() ? detail : path + ": " + detail;
        return false;
    };
    if (a.type != b.type) return fail("JSON value type differs");
    switch (a.type) {
        case geojson::Value::Type::Null:
            return true;
        case geojson::Value::Type::Bool:
            return a.boolean == b.boolean ||
                   fail("boolean value differs");
        case geojson::Value::Type::Number:
            return a.number == b.number ||
                   fail("number value differs");
        case geojson::Value::Type::String:
            return a.string == b.string ||
                   fail("string value differs");
        case geojson::Value::Type::Array: {
            if (a.array.size() != b.array.size())
                return fail("array length differs");
            for (size_t i = 0; i < a.array.size(); ++i) {
                const std::string child = path + "[" + std::to_string(i) + "]";
                if (!jsonEqualWithMigrationDelta(a.array[i], b.array[i],
                                                 allowMigrationDelta,
                                                 child, difference)) {
                    return false;
                }
            }
            return true;
        }
        case geojson::Value::Type::Object: {
            auto ignored = [&](const std::string& key) {
                if (!allowMigrationDelta) return false;
                if (path.empty() && key == "version") return true;
                if (path == "parameters" && key == "materials") return true;
                return false;
            };
            for (const auto& [key, valueA] : a.object) {
                if (ignored(key)) continue;
                const std::string child =
                    path.empty() ? key : path + "." + key;
                const geojson::Value* valueB = b.find(key);
                if (!valueB) {
                    difference = child + ": missing in migrated JSON";
                    return false;
                }
                if (!jsonEqualWithMigrationDelta(valueA, *valueB,
                                                 allowMigrationDelta,
                                                 child, difference)) {
                    return false;
                }
            }
            for (const auto& [key, valueB] : b.object) {
                (void)valueB;
                if (ignored(key)) continue;
                if (!a.find(key)) {
                    const std::string child =
                        path.empty() ? key : path + "." + key;
                    difference = child + ": unexpected member in migrated JSON";
                    return false;
                }
            }
            return true;
        }
    }
    return fail("unknown JSON value type");
}

// ---------------------------------------------------------------------------
// Expected catalogue discovery and metadata validation

const char* libraryFamily(tree::TreeSpeciesId species) {
    switch (species) {
        case tree::TreeSpeciesId::MaritimePine:
        case tree::TreeSpeciesId::StonePine:
        case tree::TreeSpeciesId::Cypress:
        case tree::TreeSpeciesId::GenericConifer:
        case tree::TreeSpeciesId::MadeiraJuniper:
            return "pine";
        case tree::TreeSpeciesId::Willow:
        case tree::TreeSpeciesId::Olive:
        case tree::TreeSpeciesId::Eucalyptus:
        case tree::TreeSpeciesId::MadeiraHeather:
            return "eucalyptus";
        default:
            return "cork-oak";
    }
}

std::string relativeReference(const std::string& targetRootRelative,
                              const std::string& treeRootRelative) {
    const fs::path target(treeRootRelative);
    const fs::path treeDir = target.parent_path();
    return fs::path(targetRootRelative).lexically_relative(treeDir).generic_string();
}

bool resolveExpectedBinding(tree::TreeSpeciesId species,
                            tree::TreeAgeStage ageStage,
                            tree::TreeSeason season,
                            int seed,
                            bool canonical,
                            treebiome::Family biomeFamily,
                            size_t generation,
                            BotanicalMaterialBinding& expected,
                            std::string& bindingSource,
                            std::string& error) {
    std::string localError;
    if (!BotanicalMaterialCatalog::defaultBinding(species, expected, &localError)) {
        error = "defaultBinding failed: " + localError;
        return false;
    }
    if (expected.empty()) {
        error = "defaultBinding returned an empty authoritative binding";
        return false;
    }
    if (!BotanicalMaterialCatalog::validateBinding(expected, &localError)) {
        error = "defaultBinding failed semantic validation: " + localError;
        return false;
    }
    const tree::TreeParameters speciesParams =
        tree::treeSpeciesParameters(species, ageStage, seed);
    if (!(speciesParams.materials == expected)) {
        error = "treeSpeciesParameters materials disagree with defaultBinding";
        return false;
    }
    if (canonical) {
        const tree::TreeParameters biomeParams =
            treebiome::parameters(biomeFamily, generation);
        if (!(biomeParams.materials == expected)) {
            error = "treebiome::parameters materials disagree with defaultBinding";
            return false;
        }
        bindingSource = "BotanicalMaterialCatalog::defaultBinding(species); "
                        "cross-checked against treebiome::parameters(...) and "
                        "treeSpeciesParameters(...)";
    } else {
        const tree::TreeParameters specimenParams =
            tree::treeSpecimenParameters(species, ageStage, seed, season, 1.0f);
        if (!(specimenParams.materials == expected)) {
            error = "treeSpecimenParameters materials disagree with defaultBinding";
            return false;
        }
        bindingSource = "BotanicalMaterialCatalog::defaultBinding(species); "
                        "cross-checked against treeSpeciesParameters(...) and "
                        "treeSpecimenParameters(...)";
    }
    return true;
}

bool buildCatalogueAssets(Options::Scope scope,
                          std::vector<CatalogueAsset>& assets,
                          std::vector<ErrorRecord>& errors) {
    auto addError = [&](const std::string& code, const std::string& path,
                        const std::string& message) {
        errors.push_back({code, path, message});
    };

    if (scope == Options::Scope::Canonical || scope == Options::Scope::All) {
        for (size_t familyIndex = 0; familyIndex < treebiome::kFamilyCount;
             ++familyIndex) {
            const auto family = static_cast<treebiome::Family>(familyIndex);
            for (size_t generation = 0; generation < treebiome::kGenerations;
                 ++generation) {
                CatalogueAsset asset;
                asset.provenance = "canonical";
                asset.treeType = treebiome::treeTypeName(family, generation);
                asset.treePath = "assets/trees/" + asset.treeType + ".vktree";
                asset.layerName = treebiome::layerName(family, generation);
                asset.family = treebiome::familySlug(family);
                const tree::TreeParameters expectedParams =
                    treebiome::parameters(family, generation);
                asset.species = expectedParams.species;
                asset.ageStage = expectedParams.ageStage;
                asset.season = expectedParams.season;
                asset.seed = expectedParams.seed;
                asset.worldHeight = treebiome::worldHeight(family, generation);
                asset.trunkMaterial = treebiome::trunkMaterial(family);
                const auto placement =
                    treebiome::placementProfile(family).materials;
                asset.placementMaterials.assign(placement.begin(),
                                                placement.end());
                asset.foliagePath = "assets/trees/foliage/" +
                                    asset.treeType + ".vkfoliage";
                asset.modelPath = "assets/models/trees/" +
                                  asset.treeType + ".vkmodel";
                asset.foliageRef = relativeReference(asset.foliagePath,
                                                     asset.treePath);
                asset.modelRef = relativeReference(asset.modelPath,
                                                   asset.treePath);
                std::string error;
                if (!resolveExpectedBinding(asset.species, asset.ageStage,
                                            asset.season, asset.seed, true,
                                            family, generation,
                                            asset.expectedBinding,
                                            asset.bindingSource, error)) {
                    addError("binding-derivation-failed", asset.treePath, error);
                    continue;
                }
                assets.push_back(std::move(asset));
            }
        }
    }

    if (scope == Options::Scope::ValidationLibrary ||
        scope == Options::Scope::All) {
        std::string catalogError;
        if (!tree::TreeValidationCatalog::validate(&catalogError)) {
            addError("validation-catalogue-invalid", "TreeValidationCatalog",
                     catalogError);
            return false;
        }
        const auto entries = tree::TreeValidationCatalog::entries();
        for (const tree::TreeValidationEntry& entry : entries) {
            if (!tree::TreeSpeciesRegistry::contains(entry.species)) {
                addError("unknown-species", entry.treePath,
                         "validation entry species is not in TreeSpeciesRegistry");
                continue;
            }
            CatalogueAsset asset;
            asset.provenance = "library";
            asset.treePath = normalizedRelative(entry.treePath);
            asset.treeType = entry.treeType;
            asset.layerName = entry.layerName;
            asset.family = libraryFamily(entry.species);
            asset.species = entry.species;
            asset.ageStage = entry.ageStage;
            asset.season = entry.season;
            asset.seed = entry.seed;
            asset.worldHeight = entry.worldHeight;
            asset.trunkMaterial = 30;
            asset.placementMaterials = {3, 22};
            asset.foliagePath = normalizedRelative(entry.foliagePath);
            asset.modelPath = normalizedRelative(entry.modelPath);
            asset.foliageRef = relativeReference(asset.foliagePath,
                                                 asset.treePath);
            asset.modelRef = relativeReference(asset.modelPath,
                                               asset.treePath);
            if (entry.speciesSlug != tree::treeSpeciesSlug(entry.species)) {
                addError("species-slug-mismatch", asset.treePath,
                         "validation entry speciesSlug disagrees with "
                         "TreeSpeciesRegistry");
                continue;
            }
            if (tree::TreeValidationCatalog::validationTreeType(
                    entry.species, entry.ageStage) != entry.treeType ||
                tree::TreeValidationCatalog::validationDirectory(entry.species) +
                        "/" + entry.treeType + ".vktree" != asset.treePath) {
                addError("catalogue-path-mismatch", asset.treePath,
                         "validation entry path/type disagrees with catalogue helpers");
                continue;
            }
            std::string error;
            if (!resolveExpectedBinding(asset.species, asset.ageStage,
                                        asset.season, asset.seed, false,
                                        treebiome::Family::Cork, 0,
                                        asset.expectedBinding,
                                        asset.bindingSource, error)) {
                addError("binding-derivation-failed", asset.treePath, error);
                continue;
            }
            assets.push_back(std::move(asset));
        }
    }

    // Reject duplicate tree paths or types in the selected catalogue.
    std::sort(assets.begin(), assets.end(),
              [](const CatalogueAsset& a, const CatalogueAsset& b) {
                  return a.treePath < b.treePath;
              });
    for (size_t i = 1; i < assets.size(); ++i) {
        if (assets[i].treePath == assets[i - 1].treePath) {
            addError("duplicate-catalogue-path", assets[i].treePath,
                     "catalogue produced a duplicate tree path");
        }
    }
    std::set<std::string> seenTypes;
    for (const CatalogueAsset& asset : assets) {
        if (!seenTypes.insert(asset.treeType).second) {
            addError("duplicate-catalogue-tree-type", asset.treePath,
                     "catalogue produced duplicate treeType: " + asset.treeType);
        }
    }
    return errors.empty();
}

std::vector<std::string> scanTreeFiles(const fs::path& root,
                                       Options::Scope scope,
                                       std::string& error) {
    std::vector<std::string> found;
    auto addDirectory = [&](const fs::path& directory, bool recursive) -> bool {
        std::error_code ec;
        if (!fs::exists(directory, ec)) return true;
        if (!fs::is_directory(directory, ec)) {
            error = "not a directory: " + directory.generic_string();
            return false;
        }
        if (recursive) {
            for (fs::recursive_directory_iterator it(
                     directory,
                     fs::directory_options::skip_permission_denied, ec),
                 end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                if (it->path().extension() == TreeDocument::kExtension) {
                    found.push_back(normalizedRelative(
                        fs::relative(it->path(), root, ec)));
                    if (ec) {
                        error = "cannot relativize path under " + root.generic_string();
                        return false;
                    }
                }
            }
        } else {
            for (fs::directory_iterator it(
                     directory, fs::directory_options::skip_permission_denied,
                     ec),
                 end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                if (it->path().extension() == TreeDocument::kExtension) {
                    found.push_back(normalizedRelative(
                        fs::relative(it->path(), root, ec)));
                    if (ec) {
                        error = "cannot relativize path under " + root.generic_string();
                        return false;
                    }
                }
            }
        }
        if (ec) {
            error = "cannot enumerate " + directory.generic_string() + ": " +
                    ec.message();
            return false;
        }
        return true;
    };

    bool ok = true;
    if (scope == Options::Scope::All) {
        ok = addDirectory(root / "assets/trees", true);
    } else if (scope == Options::Scope::Canonical) {
        ok = addDirectory(root / "assets/trees", false);
    } else if (scope == Options::Scope::ValidationLibrary) {
        ok = addDirectory(root / "assets/trees/library", true);
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    (void)ok;
    return found;
}

bool checkMetadata(const TreeDocument& document,
                   const CatalogueAsset& asset,
                   std::string& code,
                   std::string& error) {
    auto mismatch = [&](const char* field, const std::string& actual,
                        const std::string& expected) {
        code = "metadata-mismatch";
        error = std::string(field) + " mismatch: actual='" + actual +
                "' expected='" + expected + "'";
        return false;
    };
    if (document.treeType != asset.treeType)
        return mismatch("treeType", document.treeType, asset.treeType);
    if (document.layerName != asset.layerName)
        return mismatch("layerName", document.layerName, asset.layerName);
    if (document.family != asset.family)
        return mismatch("family", document.family, asset.family);
    if (document.name != asset.treeType)
        return mismatch("metadata.name", document.name, asset.treeType);
    if (document.engineVersion != kExpectedEngineVersion)
        return mismatch("metadata.engineVersion", document.engineVersion,
                        kExpectedEngineVersion);
    if (static_cast<int>(document.parameters.species) !=
        static_cast<int>(asset.species))
        return mismatch("parameters.species",
                        std::to_string(static_cast<int>(
                            document.parameters.species)),
                        std::to_string(static_cast<int>(asset.species)));
    if (static_cast<int>(document.parameters.ageStage) !=
        static_cast<int>(asset.ageStage))
        return mismatch("parameters.ageStage",
                        std::to_string(static_cast<int>(
                            document.parameters.ageStage)),
                        std::to_string(static_cast<int>(asset.ageStage)));
    if (static_cast<int>(document.parameters.season) !=
        static_cast<int>(asset.season))
        return mismatch("parameters.season",
                        std::to_string(static_cast<int>(
                            document.parameters.season)),
                        std::to_string(static_cast<int>(asset.season)));
    if (document.parameters.seed != asset.seed)
        return mismatch("parameters.seed",
                        std::to_string(document.parameters.seed),
                        std::to_string(asset.seed));
    if (document.worldHeight != asset.worldHeight)
        return mismatch("worldHeight",
                        std::to_string(document.worldHeight),
                        std::to_string(asset.worldHeight));
    if (document.trunkMaterial != asset.trunkMaterial)
        return mismatch("trunkMaterial",
                        std::to_string(document.trunkMaterial),
                        std::to_string(asset.trunkMaterial));
    if (document.placementMaterials != asset.placementMaterials) {
        std::ostringstream actual;
        std::ostringstream expected;
        for (size_t i = 0; i < document.placementMaterials.size(); ++i) {
            if (i) actual << ',';
            actual << document.placementMaterials[i];
        }
        for (size_t i = 0; i < asset.placementMaterials.size(); ++i) {
            if (i) expected << ',';
            expected << asset.placementMaterials[i];
        }
        return mismatch("placementMaterials", actual.str(), expected.str());
    }
    if (document.foliagePath != asset.foliageRef)
        return mismatch("foliage", document.foliagePath, asset.foliageRef);
    if (document.modelPath != asset.modelRef)
        return mismatch("model", document.modelPath, asset.modelRef);
    return true;
}

bool validateSidecarFile(const fs::path& root,
                         const CatalogueAsset& asset,
                         std::string& sha,
                         uintmax_t& size,
                         std::string& code,
                         std::string& error) {
    const fs::path sidecarAbs = root / asset.foliagePath;
    std::error_code ec;
    if (!fs::is_regular_file(sidecarAbs, ec)) {
        code = "missing-sidecar";
        error = "referenced sidecar does not exist: " + asset.foliagePath;
        return false;
    }
    std::string bytes;
    if (!readFileBytes(sidecarAbs, bytes, error)) {
        code = "sidecar-read-failed";
        return false;
    }
    size = bytes.size();
    sha = sha256Hex(bytes);
    geojson::Value document;
    std::string parseError;
    if (!geojson::parse(bytes, document, parseError) || !document.isObject()) {
        code = "sidecar-malformed";
        error = "sidecar JSON is invalid: " + parseError;
        return false;
    }
    const geojson::Value* format = document.find("format");
    const geojson::Value* version = document.find("version");
    if (!format || format->type != geojson::Value::Type::String ||
        format->string != "vulkan-foliage") {
        code = "sidecar-format";
        error = "sidecar format is not vulkan-foliage";
        return false;
    }
    if (!version || version->type != geojson::Value::Type::Number ||
        !std::isfinite(version->number) ||
        std::floor(version->number) != version->number ||
        version->number != 2.0) {
        code = "sidecar-version";
        error = "sidecar version is not 2";
        return false;
    }
    return true;
}

bool validateModelFile(const fs::path& root,
                       const CatalogueAsset& asset,
                       std::string& sha,
                       uintmax_t& size,
                       std::string& code,
                       std::string& error) {
    const fs::path modelAbs = root / asset.modelPath;
    std::error_code ec;
    if (!fs::is_regular_file(modelAbs, ec)) {
        code = "missing-model";
        error = "referenced model does not exist: " + asset.modelPath;
        return false;
    }
    if (!sha256File(modelAbs, sha, size, error)) {
        code = "model-read-failed";
        return false;
    }
    return true;
}

bool preflightEntry(const fs::path& root,
                    MigrationEntry& entry,
                    std::vector<ErrorRecord>& errors) {
    const CatalogueAsset& asset = entry.asset;
    auto fail = [&](const std::string& code, const std::string& message) {
        entry.status = "rejected";
        entry.errorCode = code;
        entry.errorMessage = message;
        errors.push_back({code, asset.treePath, message});
        return false;
    };

    const fs::path treeAbs = root / asset.treePath;
    std::error_code ec;
    if (!fs::is_regular_file(treeAbs, ec)) {
        return fail("missing-tree", "expected catalogue tree file is missing: " +
                                         asset.treePath);
    }
    const fs::perms permissions = fs::status(treeAbs, ec).permissions();
    if (ec) {
        return fail("tree-stat-failed",
                    "cannot stat tree file: " + ec.message());
    }
    entry.originalPermissions = permissions;

    std::string originalBytes;
    std::string error;
    if (!readFileBytes(treeAbs, originalBytes, error)) {
        return fail("tree-read-failed", error);
    }
    entry.treeSize = originalBytes.size();
    entry.treeShaBefore = sha256Hex(originalBytes);

    geojson::Value originalRoot;
    std::string parseError;
    if (!geojson::parse(originalBytes, originalRoot, parseError) ||
        !originalRoot.isObject()) {
        return fail("malformed-json", "tree JSON parse failed: " + parseError);
    }
    const geojson::Value* versionValue = originalRoot.find("version");
    if (!versionValue ||
        versionValue->type != geojson::Value::Type::Number ||
        !std::isfinite(versionValue->number) ||
        std::floor(versionValue->number) != versionValue->number) {
        return fail("unsupported-version",
                    "tree must declare an explicit integer version 2 or 3");
    }
    const int rawVersion = static_cast<int>(versionValue->number);
    if (rawVersion != 2 && rawVersion != 3) {
        return fail("unsupported-version",
                    "tree version " + std::to_string(rawVersion) +
                        " is not migratable (requires explicit 2 or 3)");
    }
    entry.originalVersion = rawVersion;
    const geojson::Value* paramsValue = originalRoot.find("parameters");
    if (!paramsValue || !paramsValue->isObject()) {
        return fail("malformed-json", "tree.parameters is missing or not an object");
    }
    if (rawVersion == 2 && paramsValue->find("materials") != nullptr) {
        return fail("v2-unexpected-materials",
                    "version 2 tree unexpectedly contains parameters.materials");
    }

    std::string sidecarSha;
    uintmax_t sidecarSize = 0;
    std::string sidecarCode;
    std::string sidecarError;
    if (!validateSidecarFile(root, asset, sidecarSha, sidecarSize,
                             sidecarCode, sidecarError)) {
        return fail(sidecarCode, sidecarError);
    }
    entry.foliageSha = sidecarSha;
    entry.foliageSize = sidecarSize;

    std::string modelSha;
    uintmax_t modelSize = 0;
    std::string modelCode;
    std::string modelError;
    if (!validateModelFile(root, asset, modelSha, modelSize,
                           modelCode, modelError)) {
        return fail(modelCode, modelError);
    }
    entry.modelSha = modelSha;
    entry.modelSize = modelSize;

    TreeDocument document;
    std::string loadError;
    if (!document.loadFromFile(treeAbs.string(), &loadError)) {
        return fail(rawVersion == 3 ? "invalid-v3-document"
                                    : "document-load-failed",
                    "TreeDocument::loadFromFile failed: " + loadError);
    }
    if (!document.hasFoliage) {
        return fail("sidecar-not-loaded",
                    "TreeDocument did not load the referenced foliage sidecar");
    }
    std::string metadataCode;
    std::string metadataError;
    if (!checkMetadata(document, asset, metadataCode, metadataError)) {
        return fail(metadataCode, metadataError);
    }

    if (rawVersion == 2) {
        if (!document.parameters.materials.empty()) {
            return fail("v2-unexpected-materials",
                        "version 2 loaded document has non-empty semantic binding");
        }
        TreeDocument migrated = document;
        migrated.formatVersion = TreeDocument::kFormatVersion;
        migrated.parameters.materials = asset.expectedBinding;
        std::string validationError;
        if (!migrated.validate(&validationError)) {
            return fail("migrated-validation-failed", validationError);
        }
        const std::string serialized = migrated.serialize();
        geojson::Value migratedRoot;
        std::string migratedParseError;
        if (!geojson::parse(serialized, migratedRoot, migratedParseError) ||
            !migratedRoot.isObject()) {
            return fail("migrated-json-failed",
                        "in-memory migrated JSON failed to parse: " +
                            migratedParseError);
        }
        const geojson::Value* migratedVersion = migratedRoot.find("version");
        if (!migratedVersion ||
            migratedVersion->type != geojson::Value::Type::Number ||
            migratedVersion->number != 3.0) {
            return fail("migrated-version-failed",
                        "in-memory migrated JSON does not declare version 3");
        }
        const geojson::Value* migratedParams =
            migratedRoot.find("parameters");
        const geojson::Value* migratedMaterials =
            migratedParams && migratedParams->isObject()
                ? migratedParams->find("materials")
                : nullptr;
        std::string materialsError;
        if (!migratedMaterials ||
            !bindingMatchesJsonObject(*migratedMaterials,
                                      asset.expectedBinding,
                                      &materialsError)) {
            return fail("migrated-binding-failed", materialsError);
        }
        std::string difference;
        if (!jsonEqualWithMigrationDelta(originalRoot, migratedRoot, true, "",
                                         difference)) {
            return fail("snapshot-mismatch", difference);
        }
        entry.status = "would-migrate";
        entry.resultVersion = 3;
        return true;
    }

    // Version 3 already-migrated asset: exact authoritative binding required.
    if (document.parameters.materials != asset.expectedBinding) {
        return fail("conflict-binding",
                    "version 3 asset binding differs from authoritative "
                    "defaultBinding");
    }
    const geojson::Value* rawMaterials = paramsValue->find("materials");
    std::string materialsError;
    if (!rawMaterials ||
        !bindingMatchesJsonObject(*rawMaterials, asset.expectedBinding,
                                  &materialsError)) {
        return fail("conflict-binding", materialsError);
    }
    TreeDocument roundTrip = document;
    roundTrip.formatVersion = TreeDocument::kFormatVersion;
    roundTrip.parameters.materials = asset.expectedBinding;
    std::string validationError;
    if (!roundTrip.validate(&validationError)) {
        return fail("invalid-v3-document", validationError);
    }
    const std::string serialized = roundTrip.serialize();
    geojson::Value roundTripRoot;
    std::string parseRoundTripError;
    if (!geojson::parse(serialized, roundTripRoot, parseRoundTripError) ||
        !roundTripRoot.isObject()) {
        return fail("invalid-v3-document",
                    "round-trip JSON failed to parse: " + parseRoundTripError);
    }
    std::string difference;
    if (!jsonEqualWithMigrationDelta(originalRoot, roundTripRoot, false, "",
                                     difference)) {
        return fail("conflict-snapshot", difference);
    }
    entry.status = "already-migrated";
    entry.resultVersion = 3;
    entry.treeShaAfter = entry.treeShaBefore;
    return true;
}

void refreshSummary(PreflightResult& result) {
    Summary summary;
    summary.expected = static_cast<int>(result.entries.size());
    summary.selected = static_cast<int>(result.entries.size());
    for (const MigrationEntry& entry : result.entries) {
        if (entry.status == "would-migrate") ++summary.wouldMigrate;
        else if (entry.status == "migrated") ++summary.migrated;
        else if (entry.status == "already-migrated") ++summary.alreadyMigrated;
        else if (entry.status == "rejected") ++summary.rejected;
        if (!entry.foliageSha.empty()) ++summary.sidecarsChecked;
        if (!entry.modelSha.empty()) ++summary.modelsChecked;
    }
    summary.rejected += result.extraRejected;
    result.summary = summary;
}

PreflightResult preflight(const fs::path& root,
                          Options::Scope scope,
                          const fs::path& manifestAbs,
                          bool hasManifest) {
    PreflightResult result;
    std::vector<CatalogueAsset> catalogue;
    if (!buildCatalogueAssets(scope, catalogue, result.errors)) {
        // Catalogue-level errors are reported as extra rejected records; still
        // attempt no writes.
        result.extraRejected = static_cast<int>(result.errors.size());
        refreshSummary(result);
        return result;
    }

    for (CatalogueAsset& asset : catalogue) {
        MigrationEntry entry;
        entry.asset = std::move(asset);
        result.entries.push_back(std::move(entry));
    }

    std::string scanError;
    const std::vector<std::string> discovered =
        scanTreeFiles(root, scope, scanError);
    if (!scanError.empty()) {
        result.errors.push_back({"scan-failed", "assets/trees", scanError});
        ++result.extraRejected;
    } else {
        std::set<std::string> expectedPaths;
        for (const MigrationEntry& entry : result.entries) {
            expectedPaths.insert(entry.asset.treePath);
        }
        for (const std::string& path : discovered) {
            if (!expectedPaths.count(path)) {
                result.errors.push_back(
                    {"unexpected-asset", path,
                     "unexpected .vktree file in selected catalogue scope"});
                ++result.extraRejected;
            }
        }
        std::set<std::string> discoveredSet(discovered.begin(),
                                            discovered.end());
        for (MigrationEntry& entry : result.entries) {
            if (!discoveredSet.count(entry.asset.treePath) &&
                !fs::is_regular_file(root / entry.asset.treePath)) {
                entry.status = "rejected";
                entry.errorCode = "missing-tree";
                entry.errorMessage =
                    "expected catalogue tree file is missing: " +
                    entry.asset.treePath;
                result.errors.push_back(
                    {entry.errorCode, entry.asset.treePath,
                     entry.errorMessage});
            }
        }
    }

    if (hasManifest) {
        const fs::path assetsTrees = root / "assets/trees";
        const fs::path assetsModels = root / "assets/models/trees";
        std::error_code ec;
        if (fs::is_directory(manifestAbs, ec)) {
            result.errors.push_back(
                {"manifest-path-invalid", manifestAbs.generic_string(),
                 "manifest path is a directory"});
            ++result.extraRejected;
        } else if (isWithinPath(manifestAbs, assetsTrees) ||
                   isWithinPath(manifestAbs, assetsModels)) {
            result.errors.push_back(
                {"manifest-path-collision", manifestAbs.generic_string(),
                 "manifest path must not be inside assets/trees or "
                 "assets/models/trees"});
            ++result.extraRejected;
        }
        const fs::path recoveryAbs =
            root / kRecoveryRelativeDirectory;
        if (isWithinPath(manifestAbs, recoveryAbs)) {
            result.errors.push_back(
                {"manifest-path-collision", manifestAbs.generic_string(),
                 "manifest path must not be inside the recovery directory"});
            ++result.extraRejected;
        }
        for (const MigrationEntry& entry : result.entries) {
            const fs::path treeAbs = (root / entry.asset.treePath).lexically_normal();
            const fs::path sidecarAbs =
                (root / entry.asset.foliagePath).lexically_normal();
            const fs::path modelAbs =
                (root / entry.asset.modelPath).lexically_normal();
            auto samePath = [&](const fs::path& a, const fs::path& b) {
                return fs::absolute(a).lexically_normal() ==
                       fs::absolute(b).lexically_normal();
            };
            if (samePath(manifestAbs, treeAbs) ||
                samePath(manifestAbs, sidecarAbs) ||
                samePath(manifestAbs, modelAbs)) {
                result.errors.push_back(
                    {"manifest-path-collision", manifestAbs.generic_string(),
                     "manifest path collides with selected asset path"});
                ++result.extraRejected;
                break;
            }
        }
    }

    for (MigrationEntry& entry : result.entries) {
        if (entry.status == "rejected") continue;
        preflightEntry(root, entry, result.errors);
    }

    // Any error discovered after entry preflight (manifest safety etc.) is
    // already counted by extraRejected; sort errors deterministically.
    std::stable_sort(result.errors.begin(), result.errors.end(),
                     [](const ErrorRecord& a, const ErrorRecord& b) {
                         if (a.path != b.path) return a.path < b.path;
                         if (a.code != b.code) return a.code < b.code;
                         return a.message < b.message;
                     });
    refreshSummary(result);

    // If a preflight-level error made the batch invalid, mark otherwise valid
    // candidates as rejected only in output/summary? Entries remain valid
    // would/migrated states, but apply is refused because errors is non-empty;
    // invalid candidates are counted in rejected.
    return result;
}

// ---------------------------------------------------------------------------
// Fault injection environment seams (test-only)

FaultConfig readFaultConfig() {
    FaultConfig config;
    const char* primary = std::getenv("TREE_ASSET_MIGRATION_FAULT");
    if (primary) {
        for (const std::string& token : split(primary, ',')) {
            const std::string item = trim(token);
            if (item.empty()) continue;
            if (item == "manifest_write_fail") {
                config.manifestWriteFail = true;
                continue;
            }
            const size_t eq = item.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = item.substr(0, eq);
            const std::string value = item.substr(eq + 1);
            int number = 0;
            try {
                number = std::stoi(value);
            } catch (...) {
                continue;
            }
            if (key == "save_fail_at") config.saveFailAt = number;
            else if (key == "verify_fail_at") config.verifyFailAt = number;
        }
    }
    const char* rollback = std::getenv("TREE_ASSET_MIGRATION_ROLLBACK_FAULT");
    if (rollback) {
        for (const std::string& token : split(rollback, ',')) {
            const std::string item = trim(token);
            if (item.empty()) continue;
            const size_t eq = item.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = item.substr(0, eq);
            const std::string value = item.substr(eq + 1);
            int number = 0;
            try {
                number = std::stoi(value);
            } catch (...) {
                continue;
            }
            if (key == "fail_at") config.rollbackFailAt = number;
        }
    }
    return config;
}

// ---------------------------------------------------------------------------
// Recovery journal and rollback

geojson::Value recoveryJournalJson(
    const std::vector<RecoveryBackup>& backups) {
    geojson::Value root = jObject();
    documentJsonSetMember(root, "format", jString(kRecoveryFormat));
    documentJsonSetMember(root, "version", jNumber(1));
    geojson::Value entries = jArray();
    for (const RecoveryBackup& backup : backups) {
        geojson::Value item = jObject();
        documentJsonSetMember(item, "treePath", jString(backup.treePath));
        documentJsonSetMember(item, "originalSha256",
                              jString(backup.originalSha256));
        documentJsonSetMember(item, "originalSize",
                              jNumber(static_cast<double>(backup.originalSize)));
        documentJsonSetMember(item, "permissions",
                              jNumber(static_cast<double>(backup.permissions)));
        documentJsonSetMember(item, "backupPath",
                              jString(backup.backupRelativePath));
        entries.array.push_back(std::move(item));
    }
    documentJsonSetMember(root, "entries", std::move(entries));
    return root;
}

bool parseRecoveryJournal(const fs::path& journalPath,
                          std::vector<RecoveryBackup>& backups,
                          std::string& error) {
    std::string text;
    if (!readFileBytes(journalPath, text, error)) return false;
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(text, root, parseError) || !root.isObject()) {
        error = "recovery journal JSON is invalid: " + parseError;
        return false;
    }
    const geojson::Value* format = root.find("format");
    const geojson::Value* version = root.find("version");
    if (!format || format->type != geojson::Value::Type::String ||
        format->string != kRecoveryFormat || !version ||
        version->type != geojson::Value::Type::Number ||
        version->number != 1.0) {
        error = "recovery journal format/version is invalid";
        return false;
    }
    const geojson::Value* entries = root.find("entries");
    if (!entries || !entries->isArray()) {
        error = "recovery journal entries is missing";
        return false;
    }
    backups.clear();
    for (const geojson::Value& entry : entries->array) {
        if (!entry.isObject()) {
            error = "recovery journal entry is not an object";
            return false;
        }
        const geojson::Value* treePath = entry.find("treePath");
        const geojson::Value* sha = entry.find("originalSha256");
        const geojson::Value* size = entry.find("originalSize");
        const geojson::Value* permissions = entry.find("permissions");
        const geojson::Value* backupPath = entry.find("backupPath");
        if (!treePath || treePath->type != geojson::Value::Type::String ||
            !sha || sha->type != geojson::Value::Type::String ||
            !size || size->type != geojson::Value::Type::Number ||
            !permissions ||
            permissions->type != geojson::Value::Type::Number ||
            !backupPath ||
            backupPath->type != geojson::Value::Type::String) {
            error = "recovery journal entry has missing or invalid fields";
            return false;
        }
        RecoveryBackup backup;
        backup.treePath = treePath->string;
        backup.originalSha256 = lowerHex(sha->string);
        backup.originalSize = static_cast<uintmax_t>(size->number);
        backup.permissions = static_cast<unsigned>(permissions->number);
        backup.backupRelativePath = backupPath->string;
        if (fs::path(backup.treePath).is_absolute() ||
            backup.treePath.find("..") != std::string::npos ||
            fs::path(backup.backupRelativePath).is_absolute() ||
            backup.backupRelativePath.find("..") != std::string::npos) {
            error = "recovery journal contains unsafe path";
            return false;
        }
        backups.push_back(std::move(backup));
    }
    return true;
}

bool recoverFromJournal(const fs::path& root,
                        const fs::path& recoveryDir,
                        const fs::path& journalPath,
                        std::string& error) {
    std::vector<RecoveryBackup> backups;
    if (!parseRecoveryJournal(journalPath, backups, error)) return false;
    for (auto it = backups.rbegin(); it != backups.rend(); ++it) {
        const RecoveryBackup& backup = *it;
        const fs::path backupAbs = recoveryDir / backup.backupRelativePath;
        std::string backupBytes;
        std::string readError;
        if (!readFileBytes(backupAbs, backupBytes, readError)) {
            error = "recovery backup missing for " + backup.treePath + ": " +
                    readError;
            return false;
        }
        if (sha256Hex(backupBytes) != backup.originalSha256) {
            error = "recovery backup checksum mismatch for " +
                    backup.treePath;
            return false;
        }
        const fs::path target = root / backup.treePath;
        std::error_code ec;
        if (target.has_parent_path()) {
            fs::create_directories(target.parent_path(), ec);
            if (ec) {
                error = "cannot create recovery target directory for " +
                        backup.treePath + ": " + ec.message();
                return false;
            }
        }
        std::string writeError;
        if (!writeFileAtomicPreservingPermissions(
                target, backupBytes,
                static_cast<fs::perms>(backup.permissions), writeError)) {
            error = "cannot restore " + backup.treePath + ": " + writeError;
            return false;
        }
        std::string restoredSha;
        uintmax_t restoredSize = 0;
        std::string hashError;
        if (!sha256File(target, restoredSha, restoredSize, hashError) ||
            restoredSha != backup.originalSha256 ||
            restoredSize != backup.originalSize) {
            error = "restored checksum mismatch for " + backup.treePath;
            return false;
        }
    }
    std::error_code ec;
    fs::remove_all(recoveryDir, ec);
    if (ec) {
        error = "cannot remove recovered journal directory: " + ec.message();
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Apply, rollback and manifest

bool writeRecoveryJournal(const fs::path& recoveryDir,
                          const std::vector<RecoveryBackup>& backups,
                          std::string& error) {
    const fs::path journalPath = recoveryDir / "journal.json";
    const std::string text =
        documentJsonString(recoveryJournalJson(backups)) + "\n";
    return writeFileAtomic(journalPath, text, true, nullptr, error);
}

bool createBackups(const fs::path& root,
                   const fs::path& recoveryDir,
                   const std::vector<size_t>& toMigrate,
                   const std::vector<MigrationEntry>& entries,
                   std::vector<RecoveryBackup>& backups,
                   ErrorRecord& failure) {
    const fs::path backupRoot = recoveryDir / "backup";
    for (size_t index : toMigrate) {
        const MigrationEntry& entry = entries[index];
        const fs::path source = root / entry.asset.treePath;
        std::string bytes;
        std::string error;
        if (!readFileBytes(source, bytes, error)) {
            failure = {"backup-failed", entry.asset.treePath, error};
            return false;
        }
        if (sha256Hex(bytes) != entry.treeShaBefore ||
            bytes.size() != entry.treeSize) {
            failure = {"source-modified", entry.asset.treePath,
                       "tree bytes changed between preflight and backup"};
            return false;
        }
        const fs::path backupRelative =
            fs::path("backup") / fs::path(entry.asset.treePath);
        const fs::path backupAbs = recoveryDir / backupRelative;
        std::error_code ec;
        if (backupAbs.has_parent_path()) {
            fs::create_directories(backupAbs.parent_path(), ec);
            if (ec) {
                failure = {"backup-failed", entry.asset.treePath,
                           "cannot create backup directory: " + ec.message()};
                return false;
            }
        }
        if (!writeFileBytes(backupAbs, bytes, error)) {
            failure = {"backup-failed", entry.asset.treePath, error};
            return false;
        }
        RecoveryBackup record;
        record.treePath = entry.asset.treePath;
        record.originalSha256 = entry.treeShaBefore;
        record.originalSize = entry.treeSize;
        record.permissions = static_cast<unsigned>(entry.originalPermissions);
        record.backupRelativePath = backupRelative.generic_string();
        backups.push_back(std::move(record));
    }
    return true;
}

bool rollbackEntries(const fs::path& root,
                     const fs::path& recoveryDir,
                     const std::vector<RecoveryBackup>& backups,
                     const std::vector<MigrationEntry>& entries,
                     const FaultConfig& faults,
                     std::vector<ErrorRecord>& errors) {
    bool allRestored = true;
    int rollbackAttempt = 0;
    // Restore reverse order of the recorded backups (entries are sorted by path).
    for (auto it = backups.rbegin(); it != backups.rend(); ++it) {
        ++rollbackAttempt;
        const RecoveryBackup& backup = *it;
        if (faults.rollbackFailAt > 0 &&
            rollbackAttempt == faults.rollbackFailAt) {
            errors.push_back({"rollback-injected-failure", backup.treePath,
                              "injected rollback restore failure"});
            allRestored = false;
            continue;
        }
        const fs::path backupAbs = recoveryDir / backup.backupRelativePath;
        std::string backupBytes;
        std::string error;
        if (!readFileBytes(backupAbs, backupBytes, error)) {
            errors.push_back({"rollback-failed", backup.treePath,
                              "cannot read backup: " + error});
            allRestored = false;
            continue;
        }
        if (sha256Hex(backupBytes) != backup.originalSha256) {
            errors.push_back({"rollback-failed", backup.treePath,
                              "backup checksum mismatch"});
            allRestored = false;
            continue;
        }
        const fs::path target = root / backup.treePath;
        std::string writeError;
        if (!writeFileAtomicPreservingPermissions(
                target, backupBytes,
                static_cast<fs::perms>(backup.permissions), writeError)) {
            errors.push_back({"rollback-failed", backup.treePath,
                              "cannot restore file: " + writeError});
            allRestored = false;
            continue;
        }
        std::string restoredSha;
        uintmax_t restoredSize = 0;
        std::string hashError;
        if (!sha256File(target, restoredSha, restoredSize, hashError) ||
            restoredSha != backup.originalSha256 ||
            restoredSize != backup.originalSize) {
            errors.push_back({"rollback-failed", backup.treePath,
                              "restored file checksum mismatch"});
            allRestored = false;
            continue;
        }
    }
    for (const MigrationEntry& entry : entries) {
        std::error_code cleanup;
        fs::remove(root / (entry.asset.treePath + ".tmp"), cleanup);
        fs::remove(root / (entry.asset.treePath + ".migration.tmp"), cleanup);
    }
    if (allRestored) {
        std::error_code ec;
        fs::remove_all(recoveryDir, ec);
        if (ec) {
            errors.push_back({"rollback-cleanup-failed",
                              kRecoveryRelativeDirectory, ec.message()});
            return false;
        }
    }
    return allRestored;
}

geojson::Value manifestJson(const Options& options,
                            const PreflightResult& result) {
    geojson::Value root = jObject();
    documentJsonSetMember(root, "format", jString(kManifestFormat));
    documentJsonSetMember(root, "version", jNumber(1));
    documentJsonSetMember(root, "mode", jString("apply"));
    const char* scope = options.scope == Options::Scope::Canonical
                            ? "canonical"
                            : options.scope ==
                                      Options::Scope::ValidationLibrary
                                  ? "validation-library"
                                  : "all";
    documentJsonSetMember(root, "scope", jString(scope));
    geojson::Value summary = jObject();
    documentJsonSetMember(summary, "expected",
                          jNumber(result.summary.expected));
    documentJsonSetMember(summary, "selected",
                          jNumber(result.summary.selected));
    documentJsonSetMember(summary, "wouldMigrate",
                          jNumber(result.summary.wouldMigrate));
    documentJsonSetMember(summary, "migrated",
                          jNumber(result.summary.migrated));
    documentJsonSetMember(summary, "alreadyMigrated",
                          jNumber(result.summary.alreadyMigrated));
    documentJsonSetMember(summary, "rejected",
                          jNumber(result.summary.rejected));
    documentJsonSetMember(summary, "sidecarsChecked",
                          jNumber(result.summary.sidecarsChecked));
    documentJsonSetMember(summary, "modelsChecked",
                          jNumber(result.summary.modelsChecked));
    documentJsonSetMember(root, "summary", std::move(summary));

    geojson::Value errors = jArray();
    for (const ErrorRecord& error : result.errors) {
        geojson::Value item = jObject();
        documentJsonSetMember(item, "code", jString(error.code));
        documentJsonSetMember(item, "path", jString(error.path));
        documentJsonSetMember(item, "message", jString(error.message));
        errors.array.push_back(std::move(item));
    }
    documentJsonSetMember(root, "errors", std::move(errors));

    geojson::Value entries = jArray();
    for (const MigrationEntry& entry : result.entries) {
        geojson::Value item = jObject();
        documentJsonSetMember(item, "treePath",
                              jString(entry.asset.treePath));
        documentJsonSetMember(item, "provenance",
                              jString(entry.asset.provenance));
        documentJsonSetMember(item, "treeType",
                              jString(entry.asset.treeType));
        documentJsonSetMember(item, "layerName",
                              jString(entry.asset.layerName));
        documentJsonSetMember(item, "family", jString(entry.asset.family));
        documentJsonSetMember(
            item, "speciesId",
            jNumber(static_cast<int>(entry.asset.species)));
        documentJsonSetMember(
            item, "speciesSlug",
            jString(tree::treeSpeciesSlug(entry.asset.species)));
        documentJsonSetMember(
            item, "speciesKey",
            jString(BotanicalMaterialCatalog::speciesSlug(entry.asset.species)));
        documentJsonSetMember(
            item, "speciesName",
            jString(tree::treeSpeciesName(entry.asset.species)));
        documentJsonSetMember(
            item, "ageStage",
            jNumber(static_cast<int>(entry.asset.ageStage)));
        documentJsonSetMember(
            item, "ageStageName",
            jString(tree::treeAgeStageName(entry.asset.ageStage)));
        documentJsonSetMember(item, "originalVersion",
                              jNumber(entry.originalVersion));
        documentJsonSetMember(item, "resultVersion",
                              jNumber(entry.resultVersion));
        documentJsonSetMember(item, "status", jString(entry.status));
        documentJsonSetMember(item, "binding",
                              bindingToJson(entry.asset.expectedBinding));
        documentJsonSetMember(item, "treeSha256Before",
                              jString(entry.treeShaBefore));
        documentJsonSetMember(item, "treeSha256After",
                              jString(entry.treeShaAfter));
        documentJsonSetMember(item, "foliagePath",
                              jString(entry.asset.foliagePath));
        documentJsonSetMember(item, "foliageSha256Before",
                              jString(entry.foliageSha));
        documentJsonSetMember(item, "foliageSha256After",
                              jString(entry.foliageSha));
        documentJsonSetMember(item, "modelPath",
                              jString(entry.asset.modelPath));
        documentJsonSetMember(item, "modelSha256Before",
                              jString(entry.modelSha));
        documentJsonSetMember(item, "modelSha256After",
                              jString(entry.modelSha));
        entries.array.push_back(std::move(item));
    }
    documentJsonSetMember(root, "entries", std::move(entries));
    return root;
}

bool writeManifest(const fs::path& manifestAbs,
                   const Options& options,
                   const PreflightResult& result,
                   const FaultConfig& faults,
                   std::string& manifestSha,
                   std::vector<fs::path>* createdDirs,
                   std::string& error) {
    if (faults.manifestWriteFail) {
        error = "injected manifest write failure";
        return false;
    }
    const std::string text =
        documentJsonString(manifestJson(options, result)) + "\n";
    std::string writeError;
    if (!writeFileAtomic(manifestAbs, text, true, createdDirs, writeError)) {
        error = writeError;
        return false;
    }
    manifestSha = sha256Hex(text);
    return true;
}

bool applyPrepared(const fs::path& root,
                   const fs::path& recoveryDir,
                   const fs::path& manifestAbs,
                   bool hasManifest,
                   const Options& options,
                   const FaultConfig& faults,
                   PreflightResult& result) {
    std::vector<size_t> toMigrate;
    for (size_t i = 0; i < result.entries.size(); ++i) {
        if (result.entries[i].status == "would-migrate") {
            toMigrate.push_back(i);
        }
    }
    if (toMigrate.empty()) {
        result.summary.wouldMigrate = 0;
        result.summary.migrated = 0;
        if (hasManifest) {
            std::string manifestSha;
            std::string manifestError;
            std::vector<fs::path> createdDirs;
            if (!writeManifest(manifestAbs, options, result, faults,
                               manifestSha, &createdDirs, manifestError)) {
                for (auto it = createdDirs.rbegin();
                     it != createdDirs.rend(); ++it) {
                    std::error_code ec;
                    fs::remove(*it, ec);
                }
                result.errors.push_back(
                    {"manifest-write-failed",
                     manifestAbs.generic_string(), manifestError});
                result.summary.rejected = 1;
                result.summary.migrated = 0;
                return false;
            }
        }
        return true;
    }

    std::error_code ec;
    if (fs::exists(recoveryDir, ec)) {
        result.errors.push_back(
            {"recovery-state-invalid",
             kRecoveryRelativeDirectory,
             "recovery directory already exists before apply"});
        result.summary.rejected = 1;
        return false;
    }
    if (!fs::create_directories(recoveryDir / "backup", ec) && ec) {
        result.errors.push_back(
            {"backup-failed", kRecoveryRelativeDirectory,
             "cannot create recovery directory: " + ec.message()});
        result.summary.rejected = 1;
        return false;
    }

    std::vector<RecoveryBackup> backups;
    ErrorRecord backupFailure;
    if (!createBackups(root, recoveryDir, toMigrate, result.entries,
                       backups, backupFailure)) {
        result.errors.push_back(backupFailure);
        result.summary.rejected = 1;
        std::error_code cleanup;
        fs::remove_all(recoveryDir, cleanup);
        return false;
    }
    std::string journalError;
    if (!writeRecoveryJournal(recoveryDir, backups, journalError)) {
        result.errors.push_back({"journal-write-failed",
                                 normalizedRelative(
                                     recoveryDir / "journal.json"),
                                 journalError});
        result.summary.rejected = 1;
        std::error_code cleanup;
        fs::remove_all(recoveryDir, cleanup);
        return false;
    }

    std::vector<size_t> written;
    int attempt = 0;
    bool failed = false;
    size_t failedIndex = 0;
    std::string failedCode;
    std::string failedMessage;
    for (size_t index : toMigrate) {
        ++attempt;
        MigrationEntry& entry = result.entries[index];
        const fs::path treeAbs = root / entry.asset.treePath;
        std::string sourceBytes;
        std::string error;
        if (!readFileBytes(treeAbs, sourceBytes, error)) {
            failed = true;
            failedIndex = index;
            failedCode = "source-read-failed";
            failedMessage = error;
            break;
        }
        if (sha256Hex(sourceBytes) != entry.treeShaBefore) {
            failed = true;
            failedIndex = index;
            failedCode = "source-modified";
            failedMessage = "tree bytes changed during apply";
            break;
        }
        if (faults.saveFailAt > 0 && attempt == faults.saveFailAt) {
            failed = true;
            failedIndex = index;
            failedCode = "injected-save-failure";
            failedMessage = "injected save failure";
            break;
        }
        TreeDocument document;
        std::string loadError;
        if (!document.loadFromFile(treeAbs.string(), &loadError)) {
            failed = true;
            failedIndex = index;
            failedCode = "reload-before-save-failed";
            failedMessage = loadError;
            break;
        }
        document.formatVersion = TreeDocument::kFormatVersion;
        document.parameters.materials = entry.asset.expectedBinding;
        std::string validationError;
        if (!document.validate(&validationError)) {
            failed = true;
            failedIndex = index;
            failedCode = "migrated-validation-failed";
            failedMessage = validationError;
            break;
        }
        std::string saveError;
        if (!document.saveToFile(treeAbs.string(), &saveError)) {
            failed = true;
            failedIndex = index;
            failedCode = "save-failed";
            failedMessage = saveError;
            break;
        }
        std::error_code permEc;
        fs::permissions(treeAbs, entry.originalPermissions,
                        fs::perm_options::replace, permEc);
        if (permEc) {
            failed = true;
            failedIndex = index;
            failedCode = "permissions-failed";
            failedMessage = permEc.message();
            break;
        }
        written.push_back(index);
        if (faults.verifyFailAt > 0 && attempt == faults.verifyFailAt) {
            failed = true;
            failedIndex = index;
            failedCode = "injected-verify-failure";
            failedMessage = "injected post-save verification failure";
            break;
        }
        TreeDocument reloaded;
        std::string reloadError;
        if (!reloaded.loadFromFile(treeAbs.string(), &reloadError)) {
            failed = true;
            failedIndex = index;
            failedCode = "reload-verify-failed";
            failedMessage = reloadError;
            break;
        }
        if (reloaded.formatVersion != TreeDocument::kFormatVersion ||
            reloaded.parameters.materials != entry.asset.expectedBinding ||
            !reloaded.hasFoliage) {
            failed = true;
            failedIndex = index;
            failedCode = "binding-verify-failed";
            failedMessage = "reloaded document does not match authoritative "
                            "version/binding";
            break;
        }
        std::string verifyError;
        if (!reloaded.validate(&verifyError)) {
            failed = true;
            failedIndex = index;
            failedCode = "validation-verify-failed";
            failedMessage = verifyError;
            break;
        }
        std::string metadataCode;
        std::string metadataError;
        if (!checkMetadata(reloaded, entry.asset, metadataCode, metadataError)) {
            failed = true;
            failedIndex = index;
            failedCode = metadataCode;
            failedMessage = metadataError;
            break;
        }
        std::string savedBytes;
        if (!readFileBytes(treeAbs, savedBytes, error)) {
            failed = true;
            failedIndex = index;
            failedCode = "saved-read-failed";
            failedMessage = error;
            break;
        }
        geojson::Value savedRoot;
        std::string savedParseError;
        if (!geojson::parse(savedBytes, savedRoot, savedParseError) ||
            !savedRoot.isObject()) {
            failed = true;
            failedIndex = index;
            failedCode = "saved-json-failed";
            failedMessage = savedParseError;
            break;
        }
        const geojson::Value* savedVersion = savedRoot.find("version");
        if (!savedVersion ||
            savedVersion->type != geojson::Value::Type::Number ||
            savedVersion->number != 3.0) {
            failed = true;
            failedIndex = index;
            failedCode = "saved-version-failed";
            failedMessage = "saved document is not version 3";
            break;
        }
        const geojson::Value* savedParams = savedRoot.find("parameters");
        const geojson::Value* savedMaterials =
            savedParams && savedParams->isObject()
                ? savedParams->find("materials")
                : nullptr;
        std::string materialsError;
        if (!savedMaterials ||
            !bindingMatchesJsonObject(*savedMaterials,
                                      entry.asset.expectedBinding,
                                      &materialsError)) {
            failed = true;
            failedIndex = index;
            failedCode = "saved-binding-failed";
            failedMessage = materialsError;
            break;
        }
        const fs::path backupAbs =
            recoveryDir / "backup" / fs::path(entry.asset.treePath);
        std::string backupBytes;
        if (!readFileBytes(backupAbs, backupBytes, error)) {
            failed = true;
            failedIndex = index;
            failedCode = "backup-read-failed";
            failedMessage = error;
            break;
        }
        geojson::Value originalRoot;
        std::string originalParseError;
        if (!geojson::parse(backupBytes, originalRoot, originalParseError) ||
            !originalRoot.isObject()) {
            failed = true;
            failedIndex = index;
            failedCode = "backup-json-failed";
            failedMessage = originalParseError;
            break;
        }
        std::string difference;
        if (!jsonEqualWithMigrationDelta(originalRoot, savedRoot, true, "",
                                         difference)) {
            failed = true;
            failedIndex = index;
            failedCode = "snapshot-mismatch";
            failedMessage = difference;
            break;
        }
        entry.status = "migrated";
        entry.resultVersion = 3;
        entry.treeShaAfter = sha256Hex(savedBytes);
        entry.treeSize = savedBytes.size();
    }

    // Verify every selected sidecar and model stayed byte-identical.
    if (!failed) {
        for (size_t index = 0; index < result.entries.size(); ++index) {
            const MigrationEntry& entry = result.entries[index];
            const fs::path sidecarAbs = root / entry.asset.foliagePath;
            const fs::path modelAbs = root / entry.asset.modelPath;
            std::string sidecarSha;
            uintmax_t sidecarSize = 0;
            std::string sidecarError;
            if (!sha256File(sidecarAbs, sidecarSha, sidecarSize, sidecarError) ||
                sidecarSha != entry.foliageSha ||
                sidecarSize != entry.foliageSize) {
                failed = true;
                failedIndex = index;
                failedCode = "sidecar-modified";
                failedMessage = "sidecar checksum changed during migration: " +
                                entry.asset.foliagePath;
                break;
            }
            std::string modelSha;
            uintmax_t modelSize = 0;
            std::string modelError;
            if (!sha256File(modelAbs, modelSha, modelSize, modelError) ||
                modelSha != entry.modelSha || modelSize != entry.modelSize) {
                failed = true;
                failedIndex = index;
                failedCode = "model-modified";
                failedMessage = "model checksum changed during migration: " +
                                entry.asset.modelPath;
                break;
            }
        }
    }

    if (!failed) {
        result.summary.wouldMigrate = static_cast<int>(toMigrate.size());
        result.summary.migrated = static_cast<int>(toMigrate.size());
        result.summary.alreadyMigrated =
            static_cast<int>(result.entries.size()) -
            static_cast<int>(toMigrate.size());
        result.summary.rejected = 0;
    }
    bool manifestWriteFailed = false;
    std::string manifestError;
    if (!failed && hasManifest) {
        std::vector<fs::path> createdDirs;
        std::string manifestSha;
        if (!writeManifest(manifestAbs, options, result, faults, manifestSha,
                           &createdDirs, manifestError)) {
            for (auto it = createdDirs.rbegin(); it != createdDirs.rend();
                 ++it) {
                std::error_code cleanupEc;
                fs::remove(*it, cleanupEc);
            }
            failed = true;
            manifestWriteFailed = true;
            failedCode = "manifest-write-failed";
            failedMessage = manifestError;
        }
    }

    if (failed) {
        const bool entryFailure =
            !manifestWriteFailed &&
            failedIndex < result.entries.size() &&
            (failedCode == "save-failed" || failedCode == "source-modified" ||
             failedCode == "injected-save-failure" ||
             failedCode == "injected-verify-failure" ||
             failedCode == "source-read-failed" ||
             failedCode == "reload-before-save-failed" ||
             failedCode == "migrated-validation-failed" ||
             failedCode == "permissions-failed" ||
             failedCode == "reload-verify-failed" ||
             failedCode == "binding-verify-failed" ||
             failedCode == "validation-verify-failed" ||
             failedCode == "saved-read-failed" ||
             failedCode == "saved-json-failed" ||
             failedCode == "saved-version-failed" ||
             failedCode == "saved-binding-failed" ||
             failedCode == "backup-read-failed" ||
             failedCode == "backup-json-failed" ||
             failedCode == "snapshot-mismatch" ||
             failedCode == "sidecar-modified" ||
             failedCode == "model-modified");
        std::string failurePath;
        if (entryFailure) {
            failurePath = result.entries[failedIndex].asset.treePath;
        } else if (manifestWriteFailed) {
            const fs::path relative =
                fs::relative(manifestAbs, root, ec);
            failurePath = (!ec && !relative.empty() &&
                           relative.generic_string().rfind("..", 0) != 0)
                              ? relative.generic_string()
                              : manifestAbs.generic_string();
        } else {
            failurePath = "assets/trees";
        }
        result.errors.push_back({failedCode, failurePath, failedMessage});
        if (entryFailure) {
            result.entries[failedIndex].status = "rejected";
            result.entries[failedIndex].errorCode = failedCode;
            result.entries[failedIndex].errorMessage = failedMessage;
        }
        const bool rollbackOk = rollbackEntries(root, recoveryDir, backups,
                                                result.entries, faults,
                                                result.errors);
        if (rollbackOk) {
            for (MigrationEntry& entry : result.entries) {
                if (entry.status == "migrated")
                    entry.status = "would-migrate";
            }
        } else {
            result.errors.push_back(
                {"rollback-failed", kRecoveryRelativeDirectory,
                 "rollback incomplete; recovery data retained at " +
                     (root / kRecoveryRelativeDirectory).generic_string()});
            for (size_t index : written) {
                result.entries[index].status = "recovery-required";
            }
        }
        result.summary.migrated = 0;
        refreshSummary(result);
        result.summary.migrated = 0;
        if (manifestWriteFailed) result.summary.rejected = 1;
        if (!rollbackOk) {
            result.summary.rejected =
                std::max(1, result.summary.rejected);
            result.summary.wouldMigrate = 0;
        }
        return false;
    }

    // Success: all entries migrated or already-migrated.
    result.summary.migrated = static_cast<int>(toMigrate.size());
    result.summary.wouldMigrate = static_cast<int>(toMigrate.size());
    result.summary.alreadyMigrated = static_cast<int>(result.entries.size()) -
                                     static_cast<int>(toMigrate.size());
    result.summary.rejected = 0;
    std::error_code cleanup;
    fs::remove_all(recoveryDir, cleanup);
    if (cleanup) {
        result.errors.push_back({"recovery-cleanup-failed",
                                 kRecoveryRelativeDirectory,
                                 cleanup.message()});
        result.summary.rejected = 1;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// CLI output and orchestration

void printUsage(std::ostream& out) {
    out << "Usage: scripts/migrate_tree_asset_semantic_bindings.sh \\\n"
           "  (--dry-run | --apply) \\\n"
           "  (--canonical | --validation-library | --all) \\\n"
           "  [--root <repoRoot>] [--manifest <path>] [--help]\n"
           "\n"
           "Exactly one action (--dry-run or --apply) and one selection\n"
           "(--canonical, --validation-library or --all) are required.\n"
           "--dry-run makes no filesystem changes and rejects --manifest;\n"
           "--apply performs all-or-nothing preflight, backups, atomic file\n"
           "replacement, reload verification, deterministic manifest writing\n"
           "and rollback on failure. The default --root is the current directory.\n"
           "Relative --manifest paths are resolved against --root.\n"
           "Exit codes: 0 success/already-migrated, 1 migration failure,\n"
           "2 invalid CLI usage.\n";
}

void printError(std::ostream& out, const ErrorRecord& error) {
    out << "ERROR code=" << error.code << " path=" << error.path;
    if (!error.message.empty()) out << " message=" << error.message;
    out << '\n';
}

void printEntry(std::ostream& out, const MigrationEntry& entry,
                bool includeAfter) {
    out << "ENTRY status=" << entry.status << " path=" << entry.asset.treePath
        << " provenance=" << entry.asset.provenance
        << " treeType=" << entry.asset.treeType
        << " layerName=" << entry.asset.layerName
        << " family=" << entry.asset.family
        << " species=" << static_cast<int>(entry.asset.species)
        << " speciesSlug=" << tree::treeSpeciesSlug(entry.asset.species)
        << " ageStage=" << static_cast<int>(entry.asset.ageStage);
    if (entry.originalVersion >= 0)
        out << " originalVersion=" << entry.originalVersion;
    if (entry.resultVersion >= 0)
        out << " resultVersion=" << entry.resultVersion;
    if (!entry.treeShaBefore.empty())
        out << " treeSha256Before=" << entry.treeShaBefore;
    if (includeAfter && !entry.treeShaAfter.empty())
        out << " treeSha256After=" << entry.treeShaAfter;
    if (!entry.asset.expectedBinding.empty()) {
        out << " binding=" << bindingDescription(entry.asset.expectedBinding);
        out << " foliagePath=" << entry.asset.foliagePath
            << " foliageSha256=" << entry.foliageSha
            << " modelPath=" << entry.asset.modelPath
            << " modelSha256=" << entry.modelSha;
    }
    if (!entry.errorCode.empty())
        out << " errorCode=" << entry.errorCode
            << " message=" << entry.errorMessage;
    out << '\n';
}

void printSummary(std::ostream& out, const Summary& summary) {
    out << "SUMMARY expected=" << summary.expected
        << " selected=" << summary.selected
        << " wouldMigrate=" << summary.wouldMigrate
        << " migrated=" << summary.migrated
        << " alreadyMigrated=" << summary.alreadyMigrated
        << " rejected=" << summary.rejected
        << " sidecarsChecked=" << summary.sidecarsChecked
        << " modelsChecked=" << summary.modelsChecked << '\n';
}

bool parseArguments(std::span<const std::string> arguments,
                    Options& options, std::string& error) {
    for (size_t i = 0; i < arguments.size(); ++i) {
        const std::string& arg = arguments[i];
        if (arg == "--help") {
            options.help = true;
            continue;
        }
        if (arg == "--dry-run") {
            if (options.action != Options::Action::None) {
                error = "action option specified more than once or combined";
                return false;
            }
            options.action = Options::Action::DryRun;
            continue;
        }
        if (arg == "--apply") {
            if (options.action != Options::Action::None) {
                error = "action option specified more than once or combined";
                return false;
            }
            options.action = Options::Action::Apply;
            continue;
        }
        if (arg == "--canonical" || arg == "--validation-library" ||
            arg == "--all") {
            if (options.scope != Options::Scope::None) {
                error = "selection option specified more than once or combined";
                return false;
            }
            if (arg == "--canonical") options.scope = Options::Scope::Canonical;
            else if (arg == "--validation-library")
                options.scope = Options::Scope::ValidationLibrary;
            else options.scope = Options::Scope::All;
            continue;
        }
        if (arg == "--root" || arg == "--manifest") {
            if (i + 1 >= arguments.size() || arguments[i + 1].empty()) {
                error = arg + " requires a non-empty value";
                return false;
            }
            const std::string value = arguments[++i];
            if (arg == "--root") {
                if (options.root != ".") {
                    error = "--root specified more than once";
                    return false;
                }
                options.root = value;
            } else {
                if (!options.manifestPath.empty()) {
                    error = "--manifest specified more than once";
                    return false;
                }
                options.manifestPath = value;
            }
            continue;
        }
        error = "unknown argument: " + arg;
        return false;
    }
    if (options.help) return true;
    if (options.action == Options::Action::None) {
        error = "exactly one of --dry-run or --apply is required";
        return false;
    }
    if (options.scope == Options::Scope::None) {
        error = "exactly one of --canonical, --validation-library or --all is required";
        return false;
    }
    if (options.action == Options::Action::DryRun &&
        !options.manifestPath.empty()) {
        error = "--manifest is only supported with --apply";
        return false;
    }
    return true;
}

const char* scopeName(Options::Scope scope) {
    switch (scope) {
        case Options::Scope::Canonical: return "canonical";
        case Options::Scope::ValidationLibrary: return "validation-library";
        case Options::Scope::All: return "all";
        default: return "none";
    }
}

} // namespace

int TreeAssetBindingMigration::run(std::span<const std::string> arguments,
                                   std::ostream& out, std::ostream& err) {
    Options options;
    std::string argumentError;
    if (!parseArguments(arguments, options, argumentError)) {
        err << "error: " << argumentError << '\n';
        printUsage(err);
        return 2;
    }
    if (options.help) {
        printUsage(out);
        return 0;
    }

    std::error_code ec;
    const fs::path rootAbs =
        fs::absolute(fs::path(options.root)).lexically_normal();
    if (!fs::exists(rootAbs, ec) || !fs::is_directory(rootAbs, ec)) {
        ErrorRecord error{"root-not-found", options.root,
                          "repository root does not exist or is not a directory"};
        printError(out, error);
        Summary summary;
        printSummary(out, summary);
        return 1;
    }
    const fs::path recoveryDir = rootAbs / kRecoveryRelativeDirectory;
    const fs::path journalPath = recoveryDir / "journal.json";
    const bool pendingRecovery = fs::exists(journalPath, ec);
    if (pendingRecovery) {
        if (options.action == Options::Action::DryRun) {
            printError(out, {"pending-recovery",
                             kRecoveryRelativeDirectory,
                             "a recoverable migration journal exists; run "
                             "--apply to recover before dry-run"});
            Summary summary;
            printSummary(out, summary);
            return 1;
        }
        std::string recoveryError;
        if (!recoverFromJournal(rootAbs, recoveryDir, journalPath,
                                recoveryError)) {
            printError(out, {"recovery-failed",
                             kRecoveryRelativeDirectory, recoveryError});
            Summary summary;
            printSummary(out, summary);
            return 1;
        }
        out << "RECOVERED path=" << kRecoveryRelativeDirectory << '\n';
    } else if (fs::exists(recoveryDir, ec) &&
               options.action == Options::Action::Apply) {
        // No journal means no target write started; discard an incomplete
        // pre-journal backup directory only in apply mode.
        std::error_code cleanup;
        fs::remove_all(recoveryDir, cleanup);
    }

    fs::path manifestAbs;
    const bool hasManifest = !options.manifestPath.empty();
    if (hasManifest) {
        fs::path manifestPath(options.manifestPath);
        if (manifestPath.is_relative()) manifestPath = rootAbs / manifestPath;
        manifestAbs = manifestPath.lexically_normal();
    }

    PreflightResult result = preflight(rootAbs, options.scope, manifestAbs,
                                       hasManifest);
    const FaultConfig faults = readFaultConfig();

    if (options.action == Options::Action::DryRun) {
        for (const MigrationEntry& entry : result.entries) {
            printEntry(out, entry, false);
        }
        for (const ErrorRecord& error : result.errors) printError(out, error);
        result.summary.migrated = 0;
        printSummary(out, result.summary);
        return result.errors.empty() && result.summary.rejected == 0 ? 0 : 1;
    }

    if (!result.errors.empty() || result.summary.rejected != 0) {
        for (const MigrationEntry& entry : result.entries) {
            printEntry(out, entry, false);
        }
        for (const ErrorRecord& error : result.errors) printError(out, error);
        result.summary.migrated = 0;
        printSummary(out, result.summary);
        return 1;
    }

    bool applyOk = applyPrepared(rootAbs, recoveryDir, manifestAbs,
                                 hasManifest, options, faults, result);
    bool manifestWritten = false;
    // Manifest metadata line for successful apply with manifest.
    if (applyOk && hasManifest) {
        std::string manifestBytes;
        std::string readError;
        if (readFileBytes(manifestAbs, manifestBytes, readError)) {
            manifestWritten = true;
            out << "MANIFEST path=";
            const fs::path relative =
                fs::relative(manifestAbs, rootAbs, ec);
            if (!ec && !relative.empty() &&
                relative.generic_string().rfind("..", 0) != 0) {
                out << relative.generic_string();
            } else {
                out << manifestAbs.generic_string();
            }
            out << " sha256=" << sha256Hex(manifestBytes) << '\n';
        }
    }
    for (const MigrationEntry& entry : result.entries) {
        printEntry(out, entry, true);
    }
    for (const ErrorRecord& error : result.errors) printError(out, error);
    if (!applyOk && fs::exists(journalPath, ec)) {
        out << "RECOVERY_REQUIRED path=" << kRecoveryRelativeDirectory
            << " root=" << rootAbs.generic_string() << '\n';
    }
    if (applyOk) {
        result.summary.migrated = 0;
        result.summary.alreadyMigrated = 0;
        for (const MigrationEntry& entry : result.entries) {
            if (entry.status == "migrated") ++result.summary.migrated;
            else if (entry.status == "already-migrated")
                ++result.summary.alreadyMigrated;
        }
        result.summary.wouldMigrate =
            result.summary.migrated +
            (result.summary.migrated > 0 ? 0 : 0);
    }
    printSummary(out, result.summary);
    (void)manifestWritten;
    return applyOk ? 0 : 1;
}
