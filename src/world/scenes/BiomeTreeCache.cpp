#include "src/world/scenes/BiomeTreeCache.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <semaphore>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <thread>
#if defined(__linux__) || defined(__APPLE__)
#include <dirent.h>
#endif
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/document/TreeDocumentLibrary.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

namespace sceneforest {

struct BiomeTreeCache::AuthoredLibrarySnapshot {
    std::string directory;          // canonical resolved library directory
    std::string metadataSignature;  // exact metadata freshness signature
    std::vector<std::string> sidecarPaths;  // resolved .vkfoliage dependencies
    TreeDocumentLibrary library;
    std::uint64_t revision = 0u;
    std::uint64_t invalidationSerial = 0u;
    std::uint64_t estimatedBytes = 0u;
};

namespace {

constexpr std::uint64_t kGeometryGenDomain = 0x42494f47454f4d31ull;
constexpr std::uint64_t kGeometryDocDomain = 0x42494f47454f4d32ull;
constexpr std::uint64_t kAtlasDomain = 0x42494f41544c4153ull;
constexpr std::uint64_t kMaterialGenDomain = 0x42494f4d41544731ull;
constexpr std::uint64_t kMaterialDocDomain = 0x42494f4d41544432ull;
constexpr std::uint64_t kViewDomain = 0x42494f5649455731ull;
constexpr std::uint32_t kAtlasSchemaRevision = 1u;

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_acquire);
}

constexpr int kMaxAuthoredSnapshotAttempts = 4;

struct FreshnessFile {
    std::string path;
    std::uint64_t size = 0u;
    std::int64_t writeTime = 0;
    bool exists = false;

    bool operator==(const FreshnessFile& other) const {
        return path == other.path && size == other.size &&
               writeTime == other.writeTime && exists == other.exists;
    }
};

void appendSignatureField(std::string& signature, std::string_view value) {
    signature += std::to_string(value.size());
    signature += ':';
    signature.append(value.data(), value.size());
    signature += ';';
}

std::string canonicalDirectoryFor(const std::string& rawDirectory) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path canonical = fs::weakly_canonical(fs::path(rawDirectory), ec);
    if (ec) {
        ec.clear();
        canonical = fs::absolute(fs::path(rawDirectory), ec);
        if (ec) canonical = fs::path(rawDirectory);
    }
    return canonical.lexically_normal().generic_string();
}

bool statFreshnessFile(const char* nativePath, std::uint64_t& size,
                       std::int64_t& writeTime) {
#if defined(__linux__) || defined(__APPLE__)
    struct stat info {};
    if (::stat(nativePath, &info) != 0 || !S_ISREG(info.st_mode))
        return false;
    size = static_cast<std::uint64_t>(info.st_size);
#if defined(__APPLE__)
    const std::int64_t seconds = info.st_mtimespec.tv_sec;
    const std::int64_t nanoseconds = info.st_mtimespec.tv_nsec;
#else
    const std::int64_t seconds = info.st_mtim.tv_sec;
    const std::int64_t nanoseconds = info.st_mtim.tv_nsec;
#endif
    writeTime = seconds * 1000000000ll + nanoseconds;
    return true;
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p(nativePath);
    if (!fs::is_regular_file(p, ec) || ec) return false;
    const std::uintmax_t fileSize = fs::file_size(p, ec);
    if (ec) return false;
    const fs::file_time_type mtime = fs::last_write_time(p, ec);
    if (ec) return false;
    size = static_cast<std::uint64_t>(fileSize);
    writeTime =
        static_cast<std::int64_t>(mtime.time_since_epoch().count());
    return true;
#endif
}

bool readFreshnessFile(const std::string& path, FreshnessFile& out,
                       std::string* error = nullptr) {
    out = FreshnessFile{};
    out.path = path;
    if (!statFreshnessFile(path.c_str(), out.size, out.writeTime)) {
        if (error) *error = "missing or unreadable file: " + path;
        return false;
    }
    out.exists = true;
    return true;
}

#if defined(__linux__) || defined(__APPLE__)
void collectTreeFilesPosix(DIR* dir, const std::string& nativeDirectory,
                           const std::string& relativeDirectory,
                           std::vector<FreshnessFile>& trees) {
    if (!dir) return;
    while (const dirent* entry = readdir(dir)) {
        const char* rawName = entry->d_name;
        if (rawName[0] == '.' &&
            (rawName[1] == '\0' ||
             (rawName[1] == '.' && rawName[2] == '\0'))) {
            continue;
        }
        const std::string name(rawName);
        const std::string fullPath = nativeDirectory + "/" + name;
        bool isDirectory = entry->d_type == DT_DIR;
        if (!isDirectory && entry->d_type == DT_UNKNOWN) {
            struct stat info {};
            if (::stat(fullPath.c_str(), &info) == 0)
                isDirectory = S_ISDIR(info.st_mode);
        }
        const std::string relativePath =
            relativeDirectory.empty() ? name : relativeDirectory + "/" + name;
        if (isDirectory) {
            DIR* child = opendir(fullPath.c_str());
            if (child) {
                collectTreeFilesPosix(child, fullPath, relativePath, trees);
                closedir(child);
            }
            continue;
        }
        if (name.size() <= 7u ||
            name.compare(name.size() - 7u, 7u,
                         TreeDocument::kExtension) != 0) {
            continue;
        }
        FreshnessFile file;
        if (!statFreshnessFile(fullPath.c_str(), file.size,
                               file.writeTime)) {
            continue;
        }
        file.path = relativePath;
        file.exists = true;
        trees.push_back(std::move(file));
    }
}
#endif

bool scanTreeMetadata(const std::string& rawDirectory, std::string& canonical,
                      std::vector<FreshnessFile>& trees, std::string& signature,
                      std::string* error) {
    namespace fs = std::filesystem;
    trees.clear();
    signature.clear();
    canonical = canonicalDirectoryFor(rawDirectory);
    const fs::path directory(rawDirectory);
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "tree document directory not found: " + rawDirectory;
        return false;
    }
#if defined(__linux__) || defined(__APPLE__)
    DIR* rootDir = opendir(directory.native().c_str());
    if (!rootDir) {
        if (error) *error = "failed reading tree directory: " + rawDirectory;
        return false;
    }
    collectTreeFilesPosix(rootDir, directory.native(), "", trees);
    closedir(rootDir);
#else
    for (fs::recursive_directory_iterator it(
             directory, fs::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != TreeDocument::kExtension) continue;
        FreshnessFile file;
        if (!statFreshnessFile(it->path().native().c_str(), file.size,
                               file.writeTime)) {
            continue;
        }
        const fs::path relative = it->path().lexically_relative(directory);
        if (!relative.empty() && relative.native().rfind("..", 0) != 0)
            file.path = relative.lexically_normal().generic_string();
        else
            file.path = it->path().lexically_normal().generic_string();
        file.exists = true;
        trees.push_back(std::move(file));
    }
    if (ec) {
        if (error) *error = "failed reading tree directory: " + ec.message();
        return false;
    }
#endif
    std::sort(trees.begin(), trees.end(),
              [](const FreshnessFile& a, const FreshnessFile& b) {
                  return a.path < b.path;
              });
    signature = "biome-tree-library-snapshot-v1";
    signature.reserve(64u + trees.size() * 96u);
    appendSignatureField(signature, canonical);
    appendSignatureField(signature, std::to_string(trees.size()));
    for (const FreshnessFile& file : trees) {
        appendSignatureField(signature, file.path);
        appendSignatureField(signature, std::to_string(file.size));
        appendSignatureField(signature, std::to_string(file.writeTime));
    }
    appendSignatureField(signature, "0"); // no sidecar dependencies (core)
    return true;
}

std::string metadataSignatureWithSidecars(
    const std::string& canonical,
    const std::vector<FreshnessFile>& trees,
    const std::vector<FreshnessFile>& sidecars) {
    std::string signature = "biome-tree-library-snapshot-v1";
    signature.reserve(64u + trees.size() * 96u + sidecars.size() * 128u);
    appendSignatureField(signature, canonical);
    appendSignatureField(signature, std::to_string(trees.size()));
    for (const FreshnessFile& file : trees) {
        appendSignatureField(signature, file.path);
        appendSignatureField(signature, std::to_string(file.size));
        appendSignatureField(signature, std::to_string(file.writeTime));
    }
    appendSignatureField(signature, std::to_string(sidecars.size()));
    for (const FreshnessFile& file : sidecars) {
        appendSignatureField(signature, file.path);
        appendSignatureField(signature, file.exists ? "1" : "0");
        if (file.exists) {
            appendSignatureField(signature, std::to_string(file.size));
            appendSignatureField(signature, std::to_string(file.writeTime));
        }
    }
    return signature;
}

bool scanLibraryMetadata(const std::string& rawDirectory,
                         const std::vector<std::string>& sidecarPaths,
                         std::string& canonical,
                         std::vector<FreshnessFile>& trees,
                         std::vector<FreshnessFile>& sidecars,
                         std::string& signature, std::string* error) {
    std::string coreSignature;
    if (!scanTreeMetadata(rawDirectory, canonical, trees, coreSignature,
                          error)) {
        return false;
    }
    sidecars.clear();
    sidecars.reserve(sidecarPaths.size());
    for (const std::string& path : sidecarPaths) {
        FreshnessFile file;
        std::string statError;
        if (readFreshnessFile(path, file, &statError)) {
            sidecars.push_back(std::move(file));
        } else {
            FreshnessFile missing;
            missing.path = path;
            missing.exists = false;
            sidecars.push_back(std::move(missing));
        }
    }
    signature = metadataSignatureWithSidecars(canonical, trees, sidecars);
    return true;
}

std::uint64_t estimateStringBytes(const std::string& text) {
    return static_cast<std::uint64_t>(text.capacity());
}

std::uint64_t estimateBindingBytes(const BotanicalMaterialBinding& binding) {
    return estimateStringBytes(binding.trunkBark) +
           estimateStringBytes(binding.branchBark) +
           estimateStringBytes(binding.rootBark) +
           estimateStringBytes(binding.exposedRoot) +
           estimateStringBytes(binding.deadwood) +
           estimateStringBytes(binding.detailWood);
}

std::uint64_t estimateAuthoredLibraryBytes(
    const TreeDocumentLibrary& library, const std::string& directory,
    const std::string& signature, const std::vector<std::string>& sidecars) {
    std::uint64_t bytes = 0;
    bytes += estimateStringBytes(directory) + estimateStringBytes(signature);
    bytes += static_cast<std::uint64_t>(sidecars.capacity()) *
             sizeof(std::string);
    for (const std::string& path : sidecars) bytes += estimateStringBytes(path);
    bytes += static_cast<std::uint64_t>(library.documents().capacity()) *
             sizeof(TreeDocument);
    for (const TreeDocument& document : library.documents()) {
        bytes += estimateStringBytes(document.name) +
                 estimateStringBytes(document.description) +
                 estimateStringBytes(document.engineVersion) +
                 estimateStringBytes(document.treeType) +
                 estimateStringBytes(document.layerName) +
                 estimateStringBytes(document.family) +
                 estimateStringBytes(document.foliagePath) +
                 estimateStringBytes(document.modelPath) +
                 estimateStringBytes(document.sourcePath) +
                 estimateStringBytes(document.resolvedFoliagePath) +
                 estimateStringBytes(document.foliage.name) +
                 estimateStringBytes(document.foliage.description) +
                 estimateStringBytes(document.foliage.engineVersion) +
                 estimateStringBytes(document.foliage.sourcePath) +
                 estimateBindingBytes(document.parameters.materials);
        bytes += static_cast<std::uint64_t>(
                     document.placementMaterials.capacity()) * sizeof(int);
        bytes += static_cast<std::uint64_t>(document.nodes.capacity()) *
                 sizeof(tree::TreeNode);
        bytes += static_cast<std::uint64_t>(document.clusters.capacity()) *
                 sizeof(tree::FoliageCluster);
        bytes += static_cast<std::uint64_t>(document.roots.capacity()) *
                 sizeof(tree::RootNode);
        bytes += static_cast<std::uint64_t>(document.features.capacity()) *
                 sizeof(tree::BotanicalFeature);
        bytes += static_cast<std::uint64_t>(document.cavities.capacity()) *
                 sizeof(tree::TreeCavity);
        bytes += static_cast<std::uint64_t>(
                     document.detailSegments.capacity()) *
                 sizeof(tree::TreeSegment);
    }
    return bytes;
}

void mix64(std::uint64_t& hash, std::uint64_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
}

void mixFloat(std::uint64_t& hash, float value) {
    mix64(hash, static_cast<std::uint64_t>(
                    std::bit_cast<std::uint32_t>(value)));
}

void mixInt(std::uint64_t& hash, int value) {
    mix64(hash, static_cast<std::uint64_t>(
                    static_cast<std::uint32_t>(value)));
}

void mixBool(std::uint64_t& hash, bool value) {
    mix64(hash, value ? 1ull : 0ull);
}

void mixString(std::uint64_t& hash, const std::string& text) {
    mix64(hash, static_cast<std::uint64_t>(text.size()));
    for (unsigned char c : text) mix64(hash, static_cast<std::uint64_t>(c));
}

void mixVec3(std::uint64_t& hash, const glm::vec3& value) {
    mixFloat(hash, value.x);
    mixFloat(hash, value.y);
    mixFloat(hash, value.z);
}

void mixBinding(std::uint64_t& hash,
                const BotanicalMaterialBinding& binding) {
    mixString(hash, binding.trunkBark);
    mixString(hash, binding.branchBark);
    mixString(hash, binding.rootBark);
    mixString(hash, binding.exposedRoot);
    mixString(hash, binding.deadwood);
    mixString(hash, binding.detailWood);
}

std::uint64_t geometryKeyForParameters(const tree::TreeParameters& params) {
    std::uint64_t key = kGeometryGenDomain;
    mix64(key, tree::treeGeometryConfig(params).hash);
    return key;
}

std::uint64_t geometryKeyForDocument(const TreeDocument& document) {
    std::uint64_t key = kGeometryDocDomain;
    mixString(key, document.treeType);
    mix64(key, tree::treeGeometryConfig(document.parameters).hash);
    mix64(key, static_cast<std::uint64_t>(document.impostorSeed));
    mix64(key, static_cast<std::uint64_t>(document.nodes.size()));
    for (const tree::TreeNode& node : document.nodes) {
        mixVec3(key, node.position);
        mixFloat(key, node.radius);
        mixInt(key, node.parent);
        mixInt(key, node.depth);
        mixInt(key, node.branchOrder);
        mixBool(key, node.dead);
        mixBool(key, node.broken);
        mixBool(key, node.trunk);
    }
    mix64(key, static_cast<std::uint64_t>(document.clusters.size()));
    for (const tree::FoliageCluster& cluster : document.clusters) {
        mixVec3(key, cluster.center);
        mixVec3(key, cluster.axisX);
        mixVec3(key, cluster.axisY);
        mixVec3(key, cluster.axisZ);
        mixFloat(key, cluster.halfX);
        mixFloat(key, cluster.halfY);
        mixFloat(key, cluster.halfZ);
        mixFloat(key, cluster.tint);
        mixFloat(key, cluster.ageTint);
        mixFloat(key, cluster.sunTint);
        mixInt(key, cluster.season);
        mixInt(key, cluster.leafShape);
        mixVec3(key, cluster.color);
    }
    mix64(key, static_cast<std::uint64_t>(document.roots.size()));
    for (const tree::RootNode& root : document.roots) {
        mixVec3(key, root.position);
        mixFloat(key, root.radius);
        mixInt(key, root.parent);
        mixInt(key, root.depth);
        mixInt(key, root.branchOrder);
        mixBool(key, root.exposed);
    }
    mix64(key, static_cast<std::uint64_t>(document.features.size()));
    for (const tree::BotanicalFeature& feature : document.features) {
        mixInt(key, static_cast<int>(feature.type));
        mixVec3(key, feature.center);
        mixVec3(key, feature.axisX);
        mixVec3(key, feature.axisY);
        mixVec3(key, feature.axisZ);
        mixFloat(key, feature.halfX);
        mixFloat(key, feature.halfY);
        mixFloat(key, feature.halfZ);
        mixVec3(key, feature.color);
        mixInt(key, static_cast<int>(feature.season));
        mixBool(key, feature.mature);
        mixBool(key, feature.isFlower);
    }
    mix64(key, static_cast<std::uint64_t>(document.cavities.size()));
    for (const tree::TreeCavity& cavity : document.cavities) {
        mixVec3(key, cavity.center);
        mixVec3(key, cavity.radii);
        mixBool(key, cavity.hollow);
        mixInt(key, cavity.trunkNode);
    }
    mix64(key, static_cast<std::uint64_t>(document.detailSegments.size()));
    for (const tree::TreeSegment& detail : document.detailSegments) {
        mixVec3(key, detail.start);
        mixVec3(key, detail.end);
        mixFloat(key, detail.r1);
        mixFloat(key, detail.r2);
        mixInt(key, detail.depth);
        mixInt(key, detail.branchOrder);
        mixInt(key, static_cast<int>(detail.kind));
        mixBool(key, detail.dead);
        mixBool(key, detail.exposed);
    }
    return key;
}

std::uint32_t seedBaseForParameters(const tree::TreeParameters& params) {
    return static_cast<std::uint32_t>(params.seed) * 2654435761u;
}

std::uint32_t seedBaseForDocument(const TreeDocument& document) {
    return document.impostorSeed != 0u
               ? document.impostorSeed
               : static_cast<std::uint32_t>(
                     std::max(1, document.parameters.seed)) *
                     2654435761u;
}

std::uint64_t atlasKeyFor(std::uint64_t geometryKey,
                          treebiome::Family family,
                          std::uint32_t seedBase,
                          const glm::vec3& settingsTint) {
    std::uint64_t key = kAtlasDomain;
    mix64(key, kAtlasSchemaRevision);
    mix64(key, geometryKey);
    mix64(key, static_cast<std::uint64_t>(family));
    mix64(key, static_cast<std::uint64_t>(seedBase));
    const glm::vec3 familyTint = foliage::defaultFamilyTint(
        static_cast<foliage::TreeFamily>(family));
    const glm::vec3 effectiveTint = settingsTint * familyTint;
    mixVec3(key, effectiveTint);
    mixVec3(key, treebiome::trunkBarkColor(family));
    return key;
}

std::uint64_t materialKeyForParameters(const tree::TreeParameters& params) {
    std::uint64_t key = kMaterialGenDomain;
    mix64(key, tree::treeMaterialConfig(params).hash);
    return key;
}

std::uint64_t materialKeyForDocument(const TreeDocument& document) {
    std::uint64_t key = kMaterialDocDomain;
    mix64(key, tree::treeMaterialConfig(document.parameters).hash);
    mixInt(key, document.trunkMaterial);
    mixBinding(key, document.parameters.materials);
    return key;
}

std::uint64_t viewKeyFor(std::uint64_t geometryKey,
                         std::uint64_t atlasKey,
                         std::uint64_t materialKey,
                         float worldHeight,
                         std::uint32_t seedBase,
                         int legacyTrunkMaterial,
                         const BotanicalMaterialBinding& materials) {
    std::uint64_t key = kViewDomain;
    mix64(key, geometryKey);
    mix64(key, atlasKey);
    mix64(key, materialKey);
    mixFloat(key, worldHeight);
    mix64(key, static_cast<std::uint64_t>(seedBase));
    mixInt(key, legacyTrunkMaterial);
    mixBinding(key, materials);
    return key;
}

std::uint64_t authoredModelKey(const TreeDocument& document,
                               treebiome::Family family,
                               const BuildSettings& settings) {
    const std::uint64_t geometryKey = geometryKeyForDocument(document);
    const std::uint32_t seedBase = seedBaseForDocument(document);
    const std::uint64_t atlasKey =
        atlasKeyFor(geometryKey, family, seedBase, settings.foliage.tint);
    const std::uint64_t materialKey = materialKeyForDocument(document);
    return viewKeyFor(geometryKey, atlasKey, materialKey,
                      document.worldHeight, seedBase,
                      document.trunkMaterial, document.parameters.materials);
}

std::uint64_t modelKeyFor(const tree::TreeParameters& params,
                          float worldHeight,
                          treebiome::Family family,
                          const BuildSettings& settings) {
    const std::uint64_t geometryKey = geometryKeyForParameters(params);
    const std::uint32_t seedBase = seedBaseForParameters(params);
    const std::uint64_t atlasKey =
        atlasKeyFor(geometryKey, family, seedBase, settings.foliage.tint);
    const std::uint64_t materialKey = materialKeyForParameters(params);
    return viewKeyFor(geometryKey, atlasKey, materialKey, worldHeight,
                      seedBase, -1, params.materials);
}

tree::TreeParameters parametersForUnit(const BuildSettings& settings,
                                       treebiome::Family family,
                                       size_t generation) {
    tree::TreeParameters p;
    if (settings.useSpeciesProfiles) {
        const size_t f = std::min(static_cast<size_t>(family),
                                  settings.familySpecies.size() - 1);
        const size_t g = std::min(generation,
                                  settings.familyAges[f].size() - 1);
        const int seed = 7100 + static_cast<int>(f) * 1000 +
                         static_cast<int>(g) * 37;
        p = tree::treeSpeciesParameters(settings.familySpecies[f],
                                        settings.familyAges[f][g], seed);
        // Forest generation LOD for the species path: keep silhouettes while
        // bounding per-model node/cluster memory like the legacy LOD.
        p.generationLod = tree::TreeGenerationLod::Medium;
        p.meshMinSize = treebiome::forestMeshMinSize(family, generation);
        p.maxNodes = std::min(p.maxNodes, 220);
        p.foliage.maxClusters = std::min(p.foliage.maxClusters, 180);
    } else {
        p = treebiome::parameters(family, generation);
    }
    if (settings.treeLeafSize > 0.0f) p.meshMinSize = settings.treeLeafSize;
    if (settings.treeNodeCap > 0) p.maxNodes = settings.treeNodeCap;
    if (settings.treeClusterCap > 0)
        p.foliage.maxClusters = settings.treeClusterCap;
    if (settings.treeFoliageSize > 0.0f)
        p.foliage.size = settings.treeFoliageSize;
    return p;
}

bool explicitTreeOverrides(const BuildSettings& settings) {
    return settings.treeLeafSize > 0.0f || settings.treeNodeCap > 0 ||
           settings.treeClusterCap > 0 || settings.treeFoliageSize > 0.0f;
}

std::uint64_t generatedViewKeyForUnit(const BuildSettings& settings,
                                      treebiome::Family family,
                                      size_t generation) {
    const tree::TreeParameters params =
        parametersForUnit(settings, family, generation);
    return modelKeyFor(params, treebiome::worldHeight(family, generation),
                       family, settings);
}

std::uint64_t authoredViewKeyForUnit(const TreeDocument& document,
                                     treebiome::Family family,
                                     const BuildSettings& settings) {
    return authoredModelKey(document, family, settings);
}

} // namespace

void BiomeTreeCache::noteAuthoredMetadataScan() const {
#ifdef BIOME_TREE_CACHE_TEST_SEAM
    std::lock_guard<std::mutex> lock(authoredMutex_);
    ++authoredMetadataScans_;
#endif
}

void BiomeTreeCache::notifyAuthoredTestHook(const char* phase,
                                             const std::string& directory,
                                             int attempt) const {
#ifdef BIOME_TREE_CACHE_TEST_SEAM
    AuthoredSnapshotTestHook hook;
    {
        std::lock_guard<std::mutex> lock(authoredMutex_);
        hook = authoredTestHook_;
    }
    if (hook) hook(phase, directory, attempt);
#else
    (void)phase;
    (void)directory;
    (void)attempt;
#endif
}

void BiomeTreeCache::invalidateAuthoredLibrarySnapshot(
    ) {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    ++authoredInvalidationSerial_;
    authoredCv_.notify_all();
}

#ifdef BIOME_TREE_CACHE_TEST_SEAM
void BiomeTreeCache::setAuthoredSnapshotTestHook(
    AuthoredSnapshotTestHook hook) {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    authoredTestHook_ = std::move(hook);
}

void BiomeTreeCache::resetAuthoredSnapshotTestState() {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    authoredTestHook_ = {};
    authoredLoadAttempts_ = 0u;
    authoredMetadataScans_ = 0u;
    authoredPublishCount_ = 0u;
}

std::uint64_t BiomeTreeCache::authoredSnapshotLoadAttemptsForTest() const {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    return authoredLoadAttempts_;
}

std::uint64_t BiomeTreeCache::authoredSnapshotMetadataScansForTest() const {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    return authoredMetadataScans_;
}

std::uint64_t BiomeTreeCache::authoredSnapshotPublishCountForTest() const {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    return authoredPublishCount_;
}

std::shared_ptr<const void>
BiomeTreeCache::authoredSnapshotHandleForTest() const {
    std::lock_guard<std::mutex> lock(authoredMutex_);
    if (!authoredSnapshot_) return {};
    return std::static_pointer_cast<const void>(authoredSnapshot_);
}

std::string BiomeTreeCache::authoredSnapshotMetadataSignatureForTest(
    std::string* error) const {
    std::shared_ptr<const AuthoredLibrarySnapshot> cached;
    {
        std::lock_guard<std::mutex> lock(authoredMutex_);
        cached = authoredSnapshot_;
    }
    const std::string rawDirectory =
        TreeDocumentLibrary::findBuiltinDirectory();
    const std::vector<std::string> noSidecars;
    const std::vector<std::string>* sidecarPaths = &noSidecars;
    if (cached &&
        cached->directory == canonicalDirectoryFor(rawDirectory))
        sidecarPaths = &cached->sidecarPaths;
    std::string canonical;
    std::vector<FreshnessFile> trees;
    std::vector<FreshnessFile> sidecars;
    std::string signature;
    std::string scanError;
    if (!scanLibraryMetadata(rawDirectory, *sidecarPaths, canonical, trees,
                             sidecars, signature, &scanError)) {
        if (error) *error = scanError;
        return {};
    }
    return signature;
}

std::shared_ptr<const void>
BiomeTreeCache::acquireAuthoredSnapshotForTest(std::atomic<bool>* cancel,
                                               std::string* error) {
    std::shared_ptr<const AuthoredLibrarySnapshot> snapshot;
    std::string acquireError;
    acquireAuthoredLibrarySnapshot(cancel, snapshot, acquireError);
    if (error) *error = acquireError;
    return std::static_pointer_cast<const void>(snapshot);
}

std::uint64_t BiomeTreeCache::composeModelSetKeyForTest(
    const BuildSettings& settings,
    const std::shared_ptr<const void>& snapshotHandle,
    std::string* error) const {
    (void)error;
    const auto* snapshot =
        static_cast<const AuthoredLibrarySnapshot*>(snapshotHandle.get());
    const TreeDocumentLibrary* authoredLibrary =
        snapshot ? &snapshot->library : nullptr;
    const bool useAuthored =
        authoredLibrary != nullptr && !explicitTreeOverrides(settings);
    std::uint64_t composedKey = modelSetKey(settings);
    for (size_t familyIndex = 0; familyIndex < treebiome::kFamilyCount;
         ++familyIndex) {
        const auto family = static_cast<treebiome::Family>(familyIndex);
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const TreeDocument* authored = nullptr;
            if (useAuthored) {
                authored = authoredLibrary->findByType(
                    treebiome::treeTypeName(family, generation));
            }
            const std::uint64_t unitKey =
                authored ? authoredViewKeyForUnit(*authored, family, settings)
                         : generatedViewKeyForUnit(settings, family,
                                                   generation);
            mix64(composedKey, unitKey);
        }
    }
    return composedKey;
}
#endif

void BiomeTreeCache::acquireAuthoredLibrarySnapshot(
    std::atomic<bool>* cancel,
    std::shared_ptr<const AuthoredLibrarySnapshot>& outSnapshot,
    std::string& outError) {
    outSnapshot.reset();
    outError.clear();
    for (;;) {
        std::shared_ptr<const AuthoredLibrarySnapshot> cached;
        {
            std::lock_guard<std::mutex> lock(authoredMutex_);
            cached = authoredSnapshot_;
        }
        const std::string rawDirectory =
            TreeDocumentLibrary::findBuiltinDirectory();
        const std::vector<std::string> noSidecars;
        const std::vector<std::string>* sidecarPaths = &noSidecars;
        if (cached &&
            cached->directory == canonicalDirectoryFor(rawDirectory))
            sidecarPaths = &cached->sidecarPaths;
        std::string scannedCanonical;
        std::vector<FreshnessFile> trees;
        std::vector<FreshnessFile> sidecars;
        std::string signature;
        std::string scanError;
        noteAuthoredMetadataScan();
        const bool scanned = scanLibraryMetadata(
            rawDirectory, *sidecarPaths, scannedCanonical, trees, sidecars,
            signature, &scanError);
        {
            std::unique_lock<std::mutex> lock(authoredMutex_);
            const std::uint64_t invalidationSerial =
                authoredInvalidationSerial_;
            if (scanned && cached &&
                authoredSnapshot_.get() == cached.get() &&
                cached->invalidationSerial == invalidationSerial &&
                cached->directory == scannedCanonical &&
                cached->metadataSignature == signature) {
                outSnapshot = cached;
                return;
            }
            if (authoredRefreshing_) {
                // Observe waiters deterministically in tests without holding
                // the cache lock across the hook callback.
                lock.unlock();
                notifyAuthoredTestHook("before_refresh_wait",
                                       scannedCanonical, 0);
                lock.lock();
                authoredCv_.wait(lock, [this]() {
                    return !authoredRefreshing_;
                });
                continue;
            }
            authoredRefreshing_ = true;
        }

        std::shared_ptr<AuthoredLibrarySnapshot> candidate;
        std::string loadError;
        bool refreshCancelled = false;
        for (int attempt = 1; attempt <= kMaxAuthoredSnapshotAttempts;
             ++attempt) {
            loadError.clear();
            if (cancelled(cancel)) {
                refreshCancelled = true;
                loadError = "authored tree library refresh cancelled";
                break;
            }
            std::uint64_t attemptSerial = 0u;
            {
                std::lock_guard<std::mutex> lock(authoredMutex_);
                attemptSerial = authoredInvalidationSerial_;
            }
            const std::string attemptRawDirectory =
                TreeDocumentLibrary::findBuiltinDirectory();
            const std::string attemptCanonical =
                canonicalDirectoryFor(attemptRawDirectory);
            std::vector<FreshnessFile> beforeTrees;
            std::vector<FreshnessFile> beforeSidecars;
            std::string beforeCanonical;
            std::string beforeSignature;
            std::string beforeScanError;
            noteAuthoredMetadataScan();
            const bool beforeOk = scanLibraryMetadata(
                attemptRawDirectory, {}, beforeCanonical, beforeTrees,
                beforeSidecars, beforeSignature, &beforeScanError);
            notifyAuthoredTestHook("before_load", attemptCanonical, attempt);
            if (cancelled(cancel)) {
                refreshCancelled = true;
                loadError = "authored tree library refresh cancelled";
                break;
            }
#ifdef BIOME_TREE_CACHE_TEST_SEAM
            {
                std::lock_guard<std::mutex> lock(authoredMutex_);
                ++authoredLoadAttempts_;
            }
#endif
            TreeDocumentLibrary loaded;
            std::string candidateError;
            bool loadedOk = loaded.loadDirectory(attemptRawDirectory,
                                                 &candidateError);
            if (loadedOk && loaded.documents().empty()) {
                loadedOk = false;
                candidateError = "no .vktree documents found in " +
                                 attemptRawDirectory;
            }
            notifyAuthoredTestHook("after_load", attemptCanonical, attempt);
            if (cancelled(cancel)) {
                refreshCancelled = true;
                loadError = "authored tree library refresh cancelled";
                break;
            }
            const std::string postRawDirectory =
                TreeDocumentLibrary::findBuiltinDirectory();
            std::string postCanonical =
                canonicalDirectoryFor(postRawDirectory);
            std::vector<FreshnessFile> postTrees;
            std::vector<FreshnessFile> postSidecars;
            std::string postSignature;
            std::string postScanError;
            noteAuthoredMetadataScan();
            const bool postOk = scanLibraryMetadata(
                postRawDirectory, {}, postCanonical, postTrees, postSidecars,
                postSignature, &postScanError);
            const bool directoryChanged =
                !postOk || postCanonical != attemptCanonical;
            const bool coreChanged =
                !beforeOk || !postOk || postSignature != beforeSignature;
            if (!loadedOk) {
                if (beforeOk && postOk && !directoryChanged && !coreChanged) {
                    loadError = candidateError;
                    break;
                }
                if (beforeOk && postOk && (directoryChanged || coreChanged))
                    continue;
                loadError = candidateError.empty()
                    ? (beforeOk ? postScanError : beforeScanError)
                    : candidateError;
                break;
            }
            if (!beforeOk || !postOk || directoryChanged || coreChanged)
                continue;

            struct ExpectedSidecar {
                std::string path;
                std::uint64_t size = 0u;
                std::int64_t writeTime = 0;
            };
            std::vector<ExpectedSidecar> expectedSidecars;
            std::unordered_set<std::string> seenSidecars;
            bool sidecarsConsistent = true;
            for (const TreeDocument& document : loaded.documents()) {
                if (document.resolvedFoliagePath.empty() ||
                    !document.hasResolvedFoliageMetadata) {
                    sidecarsConsistent = false;
                    break;
                }
                FreshnessFile current;
                if (!readFreshnessFile(document.resolvedFoliagePath, current) ||
                    !current.exists ||
                    current.size != document.resolvedFoliageSize ||
                    current.writeTime !=
                        document.resolvedFoliageWriteTimeTicks) {
                    sidecarsConsistent = false;
                    break;
                }
                if (seenSidecars.insert(document.resolvedFoliagePath).second) {
                    expectedSidecars.push_back(
                        {document.resolvedFoliagePath,
                         document.resolvedFoliageSize,
                         document.resolvedFoliageWriteTimeTicks});
                }
            }
            if (!sidecarsConsistent) continue;
            std::sort(expectedSidecars.begin(), expectedSidecars.end(),
                      [](const ExpectedSidecar& a, const ExpectedSidecar& b) {
                          return a.path < b.path;
                      });
            std::vector<std::string> candidateSidecars;
            candidateSidecars.reserve(expectedSidecars.size());
            for (const ExpectedSidecar& expected : expectedSidecars)
                candidateSidecars.push_back(expected.path);

            std::vector<FreshnessFile> finalTrees;
            std::vector<FreshnessFile> finalSidecars;
            std::string finalCanonical;
            std::string finalSignature;
            std::string finalScanError;
            noteAuthoredMetadataScan();
            const bool finalOk = scanLibraryMetadata(
                postRawDirectory, candidateSidecars, finalCanonical, finalTrees,
                finalSidecars, finalSignature, &finalScanError);
            if (!finalOk || finalCanonical != postCanonical ||
                finalTrees != postTrees) {
                continue;
            }
            bool sidecarsStillMatch =
                finalSidecars.size() == expectedSidecars.size();
            for (size_t i = 0; sidecarsStillMatch &&
                               i < finalSidecars.size(); ++i) {
                const FreshnessFile& file = finalSidecars[i];
                const ExpectedSidecar& expected = expectedSidecars[i];
                if (!file.exists || file.path != expected.path ||
                    file.size != expected.size ||
                    file.writeTime != expected.writeTime) {
                    sidecarsStillMatch = false;
                }
            }
            if (!sidecarsStillMatch) continue;
            if (cancelled(cancel)) {
                refreshCancelled = true;
                loadError = "authored tree library refresh cancelled";
                break;
            }
            bool serialStable = false;
            {
                std::lock_guard<std::mutex> lock(authoredMutex_);
                serialStable = authoredInvalidationSerial_ == attemptSerial;
            }
            if (!serialStable) {
                loadError = "authored tree library invalidated during refresh";
                continue;
            }
            candidate = std::make_shared<AuthoredLibrarySnapshot>();
            candidate->directory = finalCanonical;
            candidate->metadataSignature = finalSignature;
            candidate->sidecarPaths = std::move(candidateSidecars);
            candidate->library = std::move(loaded);
            candidate->invalidationSerial = attemptSerial;
            candidate->estimatedBytes =
                sizeof(AuthoredLibrarySnapshot) +
                estimateAuthoredLibraryBytes(candidate->library,
                                             candidate->directory,
                                             candidate->metadataSignature,
                                             candidate->sidecarPaths);
            loadError.clear();
            break;
        }
        if (!candidate && !refreshCancelled && loadError.empty()) {
            loadError =
                "authored tree library changed while loading (retry limit "
                "exceeded)";
        }
        bool retryRefresh = false;
        {
            std::lock_guard<std::mutex> lock(authoredMutex_);
            if (candidate && !refreshCancelled &&
                authoredInvalidationSerial_ ==
                    candidate->invalidationSerial) {
                candidate->revision = ++authoredRevisionCounter_;
                std::shared_ptr<const AuthoredLibrarySnapshot> tracked =
                    trackSnapshot(std::move(candidate));
                authoredSnapshot_ = tracked;
#ifdef BIOME_TREE_CACHE_TEST_SEAM
                ++authoredPublishCount_;
#else
                (void)tracked;
#endif
                outSnapshot = std::move(tracked);
            } else if (candidate && !refreshCancelled) {
                retryRefresh = true;
            } else {
                outSnapshot.reset();
                outError = refreshCancelled
                    ? "authored tree library refresh cancelled"
                    : (loadError.empty() ? "authored tree library refresh failed"
                                         : loadError);
            }
            authoredRefreshing_ = false;
            authoredCv_.notify_all();
        }
        if (retryRefresh) continue;
        return;
    }
}

std::shared_ptr<const BiomeTreeCache::ModelSet> BiomeTreeCache::getOrBuild(
    const BuildSettings& settings, std::atomic<bool>* cancel,
    const char* logName) {
    const bool explicitOverrides = explicitTreeOverrides(settings);
    std::shared_ptr<const AuthoredLibrarySnapshot> authoredSnapshot;
    std::string authoredError;
    bool hasAuthoredLibrary = false;
    if (!settings.useSpeciesProfiles) {
        acquireAuthoredLibrarySnapshot(cancel, authoredSnapshot, authoredError);
        if (cancelled(cancel)) return {};
        hasAuthoredLibrary = authoredSnapshot != nullptr;
    }
    notifyAuthoredTestHook(
        "after_snapshot_acquired",
        authoredSnapshot ? authoredSnapshot->directory : std::string(), 0);
    if (authoredSnapshot) {
        std::lock_guard<std::mutex> lock(mutex_);
        authoredLastUse_ = ++useTick_;
    }
    const TreeDocumentLibrary* authoredLibrary =
        authoredSnapshot ? &authoredSnapshot->library : nullptr;
    const bool useAuthored = hasAuthoredLibrary && !explicitOverrides;

    std::uint64_t composedKey = modelSetKey(settings);
    for (size_t familyIndex = 0; familyIndex < treebiome::kFamilyCount;
         ++familyIndex) {
        const auto family = static_cast<treebiome::Family>(familyIndex);
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const TreeDocument* authored = nullptr;
            if (useAuthored && authoredLibrary != nullptr) {
                authored = authoredLibrary->findByType(
                    treebiome::treeTypeName(family, generation));
            }
            const std::uint64_t unitKey =
                authored ? authoredViewKeyForUnit(*authored, family, settings)
                         : generatedViewKeyForUnit(settings, family,
                                                   generation);
            mix64(composedKey, unitKey);
        }
    }

    const bool hasSnapshotRevision = authoredSnapshot != nullptr;
    const std::uint64_t snapshotRevision =
        hasSnapshotRevision ? authoredSnapshot->revision : 0u;

    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (models_ && hasModelsKey_ && modelsKey_ == composedKey)
            return models_;
        if (building_) {
            cv_.wait(lock, [this]() { return !building_; });
            continue;
        }
        building_ = true;
        lock.unlock();
        notifyAuthoredTestHook(
            "before_model_build",
            authoredSnapshot ? authoredSnapshot->directory : std::string(),
            0);
        std::shared_ptr<const ModelSet> built =
            build(settings, authoredLibrary, useAuthored, authoredError,
                  cancel, logName);
        lock.lock();
        if (built) {
            const bool accept =
                !hasModelsSnapshotRevision_ || !hasSnapshotRevision ||
                snapshotRevision >= modelsSnapshotRevision_;
            if (accept) {
                models_ = built;
                modelsKey_ = composedKey;
                hasModelsKey_ = true;
                modelsSnapshotRevision_ = snapshotRevision;
                hasModelsSnapshotRevision_ = hasSnapshotRevision;
            }
        }
        building_ = false;
        cv_.notify_all();
        return built;
    }
}

std::uint64_t BiomeTreeCache::modelSetKey(
    const BuildSettings& settings) const {
    std::uint64_t key = 1469598103934665603ull;
    mix64(key, settings.useSpeciesProfiles ? 1ull : 0ull);
    for (tree::TreeSpeciesId id : settings.familySpecies)
        mix64(key, static_cast<std::uint64_t>(id));
    for (const auto& ages : settings.familyAges)
        for (tree::TreeAgeStage stage : ages)
            mix64(key, static_cast<std::uint64_t>(stage));
    mixFloat(key, settings.treeLeafSize);
    mix64(key, static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(settings.treeNodeCap)));
    mix64(key, static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(settings.treeClusterCap)));
    mixFloat(key, settings.treeFoliageSize);
    mixFloat(key, settings.foliage.tint.x);
    mixFloat(key, settings.foliage.tint.y);
    mixFloat(key, settings.foliage.tint.z);
    return key;
}

BiomeTreeCache::~BiomeTreeCache() {
    if (memoryBudgetController_)
        memoryBudgetController_->unregisterReclaimProvider(this);
}

void BiomeTreeCache::setMemoryBudgetController(
    MemoryBudgetController* controller) {
    if (memoryBudgetController_ == controller) return;
    if (memoryBudgetController_)
        memoryBudgetController_->unregisterReclaimProvider(this);
    memoryBudgetController_ = controller;
    if (memoryBudgetController_)
        memoryBudgetController_->registerReclaimProvider(this);
}

const char* BiomeTreeCache::memoryReclaimName() const {
    return "BiomeTreeCache models";
}

MemorySubsystem BiomeTreeCache::memoryReclaimSubsystem() const {
    return MemorySubsystem::Vegetation;
}

std::uint64_t BiomeTreeCache::estimateGeometryBytes(
    const BiomeTreeGeometryArtifact& geometry) {
    std::uint64_t bytes = sizeof(BiomeTreeGeometryArtifact);
    if (geometry.tree) {
        bytes += geometry.tree->stats.nodes * 96ull +
                 geometry.tree->stats.segments * 96ull +
                 geometry.tree->stats.foliageClusters * 128ull;
    }
    return bytes;
}

std::uint64_t BiomeTreeCache::estimateAtlasBytes(
    const BiomeTreeAtlasArtifact& atlas) {
    std::uint64_t bytes = sizeof(BiomeTreeAtlasArtifact);
    if (atlas.atlas) {
        bytes += atlas.atlas->atlas.capacity() +
                 atlas.atlas->normalAtlas.capacity();
        for (const auto& mip : atlas.atlas->mips) bytes += mip.capacity();
        bytes += sizeof(LayerImpostorAtlas);
    }
    return bytes;
}

std::uint64_t BiomeTreeCache::estimateViewBytes(
    const BiomeTreeModel& model) {
    (void)model;
    return sizeof(BiomeTreeModel);
}

std::shared_ptr<const BiomeTreeGeometryArtifact>
BiomeTreeCache::trackGeometry(
    std::shared_ptr<BiomeTreeGeometryArtifact> artifact) {
    if (!artifact) return {};
    if (!memoryBudgetController_) return artifact;
    const std::uint64_t bytes = estimateGeometryBytes(*artifact);
    MemoryBudgetController* controller = memoryBudgetController_;
    controller->accounting().recordAllocation(
        bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
        MemorySubsystem::Vegetation, kMemoryRegionGlobal);
    std::shared_ptr<BiomeTreeGeometryArtifact> owner = std::move(artifact);
    return std::shared_ptr<const BiomeTreeGeometryArtifact>(
        owner.get(), [controller, bytes, owner](
                         const BiomeTreeGeometryArtifact*) mutable {
            controller->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Vegetation, kMemoryRegionGlobal);
            owner.reset();
        });
}

std::shared_ptr<const BiomeTreeAtlasArtifact> BiomeTreeCache::trackAtlas(
    std::shared_ptr<BiomeTreeAtlasArtifact> artifact) {
    if (!artifact) return {};
    if (!memoryBudgetController_) return artifact;
    const std::uint64_t bytes = estimateAtlasBytes(*artifact);
    MemoryBudgetController* controller = memoryBudgetController_;
    controller->accounting().recordAllocation(
        bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
        MemorySubsystem::Vegetation, kMemoryRegionGlobal);
    std::shared_ptr<BiomeTreeAtlasArtifact> owner = std::move(artifact);
    return std::shared_ptr<const BiomeTreeAtlasArtifact>(
        owner.get(), [controller, bytes, owner](
                         const BiomeTreeAtlasArtifact*) mutable {
            controller->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Vegetation, kMemoryRegionGlobal);
            owner.reset();
        });
}

std::shared_ptr<const BiomeTreeModel> BiomeTreeCache::trackModel(
    std::shared_ptr<BiomeTreeModel> model) {
    if (!model) return {};
    if (!memoryBudgetController_) return model;
    const std::uint64_t bytes = estimateViewBytes(*model);
    MemoryBudgetController* controller = memoryBudgetController_;
    controller->accounting().recordAllocation(
        bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
        MemorySubsystem::Vegetation, kMemoryRegionGlobal);
    std::shared_ptr<BiomeTreeModel> owner = std::move(model);
    return std::shared_ptr<const BiomeTreeModel>(
        owner.get(), [controller, bytes, owner](
                         const BiomeTreeModel*) mutable {
            controller->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Vegetation, kMemoryRegionGlobal);
            owner.reset();
        });
}

std::shared_ptr<const BiomeTreeCache::AuthoredLibrarySnapshot>
BiomeTreeCache::trackSnapshot(
    std::shared_ptr<AuthoredLibrarySnapshot> snapshot) {
    if (!snapshot) return {};
    if (!memoryBudgetController_) return snapshot;
    const std::uint64_t bytes = snapshot->estimatedBytes;
    MemoryBudgetController* controller = memoryBudgetController_;
    controller->accounting().recordAllocation(
        bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
        MemorySubsystem::Vegetation, kMemoryRegionGlobal);
    std::shared_ptr<AuthoredLibrarySnapshot> owner = std::move(snapshot);
    return std::shared_ptr<const AuthoredLibrarySnapshot>(
        owner.get(), [controller, bytes, owner](
                         const AuthoredLibrarySnapshot*) mutable {
            controller->accounting().recordDeallocation(
                bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
                MemorySubsystem::Vegetation, kMemoryRegionGlobal);
            owner.reset();
        });
}

std::uint64_t BiomeTreeCache::memoryCacheBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::uint64_t total = 0;
    for (const auto& [key, artifact] : geometryCache_) {
        (void)key;
        if (artifact) total += estimateGeometryBytes(*artifact);
    }
    for (const auto& [key, artifact] : atlasCache_) {
        (void)key;
        if (artifact) total += estimateAtlasBytes(*artifact);
    }
    for (const auto& [key, model] : modelCache_) {
        (void)key;
        if (model) total += estimateViewBytes(*model);
    }
    {
        std::lock_guard<std::mutex> snapshotLock(authoredMutex_);
        if (authoredSnapshot_)
            total += authoredSnapshot_->estimatedBytes;
    }
    return total;
}

std::uint64_t BiomeTreeCache::memoryCacheEntries() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::uint64_t entries =
        geometryCache_.size() + atlasCache_.size() + modelCache_.size();
    {
        std::lock_guard<std::mutex> snapshotLock(authoredMutex_);
        if (authoredSnapshot_) ++entries;
    }
    return entries;
}

std::uint64_t BiomeTreeCache::memoryReclaimableBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::uint64_t total = 0;
    for (const auto& [key, model] : modelCache_) {
        if (!model || buildingModels_.count(key) != 0u) continue;
        if (model.use_count() == 1) total += estimateViewBytes(*model);
    }
    for (const auto& [key, atlas] : atlasCache_) {
        if (!atlas || buildingAtlases_.count(key) != 0u) continue;
        if (atlas.use_count() == 1) total += estimateAtlasBytes(*atlas);
    }
    for (const auto& [key, geometry] : geometryCache_) {
        if (!geometry || buildingGeometry_.count(key) != 0u) continue;
        if (geometry.use_count() == 1) total += estimateGeometryBytes(*geometry);
    }
    {
        std::lock_guard<std::mutex> snapshotLock(authoredMutex_);
        if (authoredSnapshot_ && !authoredRefreshing_ &&
            authoredSnapshot_.use_count() == 1) {
            total += authoredSnapshot_->estimatedBytes;
        }
    }
    return total;
}

MemoryReclaimProvider::Result BiomeTreeCache::memoryReclaim(
    std::uint64_t targetBytes, bool urgent) {
    (void)urgent;
    MemoryReclaimProvider::Result result;
    std::lock_guard<std::mutex> lock(mutex_);
    struct Candidate {
        enum class Kind { Model, Atlas, Geometry, Snapshot } kind;
        std::uint64_t key;
        std::uint64_t lastUse;
        std::uint64_t bytes;
    };
    for (;;) {
        if (targetBytes != 0 && result.bytesFreed >= targetBytes) break;
        Candidate best{};
        bool found = false;
        auto consider = [&](Candidate candidate) {
            if (!found || candidate.lastUse < best.lastUse ||
                (candidate.lastUse == best.lastUse &&
                 static_cast<int>(candidate.kind) <
                     static_cast<int>(best.kind))) {
                best = candidate;
                found = true;
            }
        };
        for (const auto& [key, model] : modelCache_) {
            if (!model || buildingModels_.count(key) != 0u) continue;
            if (model.use_count() != 1) continue;
            const auto it = modelLastUse_.find(key);
            consider({Candidate::Kind::Model, key,
                      it == modelLastUse_.end() ? 0u : it->second,
                      estimateViewBytes(*model)});
        }
        for (const auto& [key, atlas] : atlasCache_) {
            if (!atlas || buildingAtlases_.count(key) != 0u) continue;
            if (atlas.use_count() != 1) continue;
            const auto it = atlasLastUse_.find(key);
            consider({Candidate::Kind::Atlas, key,
                      it == atlasLastUse_.end() ? 0u : it->second,
                      estimateAtlasBytes(*atlas)});
        }
        for (const auto& [key, geometry] : geometryCache_) {
            if (!geometry || buildingGeometry_.count(key) != 0u) continue;
            if (geometry.use_count() != 1) continue;
            const auto it = geometryLastUse_.find(key);
            consider({Candidate::Kind::Geometry, key,
                      it == geometryLastUse_.end() ? 0u : it->second,
                      estimateGeometryBytes(*geometry)});
        }
        {
            std::lock_guard<std::mutex> snapshotLock(authoredMutex_);
            if (authoredSnapshot_ && !authoredRefreshing_ &&
                authoredSnapshot_.use_count() == 1) {
                consider({Candidate::Kind::Snapshot, 0u, authoredLastUse_,
                          authoredSnapshot_->estimatedBytes});
            }
        }
        if (!found) break;
        bool evicted = true;
        if (best.kind == Candidate::Kind::Model) {
            modelCache_.erase(best.key);
            modelLastUse_.erase(best.key);
        } else if (best.kind == Candidate::Kind::Atlas) {
            atlasCache_.erase(best.key);
            atlasLastUse_.erase(best.key);
        } else if (best.kind == Candidate::Kind::Geometry) {
            geometryCache_.erase(best.key);
            geometryLastUse_.erase(best.key);
        } else {
            std::lock_guard<std::mutex> snapshotLock(authoredMutex_);
            if (authoredSnapshot_ && !authoredRefreshing_ &&
                authoredSnapshot_.use_count() == 1) {
                authoredSnapshot_.reset();
                authoredLastUse_ = 0u;
            } else {
                evicted = false;
            }
        }
        if (!evicted) continue;
        result.bytesFreed += best.bytes;
        ++result.entriesEvicted;
    }
    return result;
}

std::shared_ptr<const BiomeTreeGeometryArtifact>
BiomeTreeCache::acquireGeometry(
    std::uint64_t geometryKey, std::uint32_t seedBase,
    std::atomic<bool>* cancel, const char* logName,
    const std::function<std::shared_ptr<tree::TreeHandler>()>& builder) {
    const char* name = logName ? logName : "BiomeTreeCache";
    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (const auto it = geometryCache_.find(geometryKey);
            it != geometryCache_.end()) {
            geometryLastUse_[geometryKey] = ++useTick_;
            return it->second;
        }
        if (buildingGeometry_.count(geometryKey) != 0u) {
            cv_.wait(lock, [this, geometryKey]() {
                return geometryCache_.count(geometryKey) != 0u ||
                       buildingGeometry_.count(geometryKey) == 0u;
            });
            continue;
        }
        buildingGeometry_.insert(geometryKey);
        lock.unlock();

        std::shared_ptr<tree::TreeHandler> handler;
        try {
            handler = builder();
        } catch (const std::exception& e) {
            std::cerr << "[" << name << "] geometry build failed: "
                      << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[" << name << "] geometry build failed (unknown error)"
                      << std::endl;
        }

        std::shared_ptr<const BiomeTreeGeometryArtifact> tracked;
        if (handler && !cancelled(cancel)) {
            auto artifact = std::make_shared<BiomeTreeGeometryArtifact>();
            artifact->tree = std::move(handler);
            artifact->seedBase = seedBase;
            artifact->geometryKey = geometryKey;
            tracked = trackGeometry(std::move(artifact));
        }
        lock.lock();
        if (tracked) {
            geometryCache_[geometryKey] = tracked;
            geometryLastUse_[geometryKey] = ++useTick_;
        }
        buildingGeometry_.erase(geometryKey);
        cv_.notify_all();
        return tracked;
    }
}

std::shared_ptr<const BiomeTreeAtlasArtifact> BiomeTreeCache::acquireAtlas(
    std::uint64_t atlasKey, std::uint64_t geometryKey,
    std::atomic<bool>* cancel, const char* logName,
    const BiomeTreeGeometryArtifact& geometry, treebiome::Family family,
    const BuildSettings& settings) {
    (void)geometryKey;
    const char* name = logName ? logName : "BiomeTreeCache";
    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (const auto it = atlasCache_.find(atlasKey);
            it != atlasCache_.end()) {
            atlasLastUse_[atlasKey] = ++useTick_;
            return it->second;
        }
        if (buildingAtlases_.count(atlasKey) != 0u) {
            cv_.wait(lock, [this, atlasKey]() {
                return atlasCache_.count(atlasKey) != 0u ||
                       buildingAtlases_.count(atlasKey) == 0u;
            });
            continue;
        }
        buildingAtlases_.insert(atlasKey);
        lock.unlock();

        std::shared_ptr<const LayerImpostorAtlas> atlas;
        try {
            if (geometry.tree) {
                atlas = treeimpostor::bakeAtlas(
                    *geometry.tree, geometry.seedBase,
                    treebiome::trunkBarkColor(family),
                    settings.foliage.tint *
                        foliage::defaultFamilyTint(
                            static_cast<foliage::TreeFamily>(family)),
                    family);
            }
        } catch (const std::exception& e) {
            std::cerr << "[" << name << "] atlas build failed: " << e.what()
                      << std::endl;
        } catch (...) {
            std::cerr << "[" << name << "] atlas build failed (unknown error)"
                      << std::endl;
        }

        std::shared_ptr<const BiomeTreeAtlasArtifact> tracked;
        if (atlas && !cancelled(cancel)) {
            auto artifact = std::make_shared<BiomeTreeAtlasArtifact>();
            artifact->atlas = std::move(atlas);
            artifact->atlasKey = atlasKey;
            tracked = trackAtlas(std::move(artifact));
        }
        lock.lock();
        if (tracked) {
            atlasCache_[atlasKey] = tracked;
            atlasLastUse_[atlasKey] = ++useTick_;
        }
        buildingAtlases_.erase(atlasKey);
        cv_.notify_all();
        return tracked;
    }
}

std::shared_ptr<const BiomeTreeModel> BiomeTreeCache::acquireView(
    std::uint64_t viewKey,
    std::shared_ptr<const BiomeTreeGeometryArtifact> geometry,
    std::shared_ptr<const BiomeTreeAtlasArtifact> atlas,
    const BotanicalMaterialBinding& materials,
    std::uint64_t geometryKey, std::uint64_t atlasKey,
    std::uint64_t materialKey, float worldHeight,
    int legacyTrunkMaterial, float foliageWindResponse,
    std::atomic<bool>* cancel, const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    for (;;) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (const auto it = modelCache_.find(viewKey);
            it != modelCache_.end()) {
            modelLastUse_[viewKey] = ++useTick_;
            return it->second;
        }
        if (buildingModels_.count(viewKey) != 0u) {
            cv_.wait(lock, [this, viewKey]() {
                return modelCache_.count(viewKey) != 0u ||
                       buildingModels_.count(viewKey) == 0u;
            });
            continue;
        }
        buildingModels_.insert(viewKey);
        lock.unlock();

        std::shared_ptr<const BiomeTreeModel> tracked;
        try {
            if (!cancelled(cancel) && geometry && geometry->tree && atlas &&
                atlas->atlas) {
                auto view = std::make_shared<BiomeTreeModel>();
                view->tree = geometry->tree;
                view->atlas = atlas->atlas;
                view->seedBase = geometry->seedBase;
                view->worldHeight = worldHeight;
                view->trunkMaterial = legacyTrunkMaterial;
                view->materials = materials;
                view->foliageWindResponse = foliageWindResponse;
                view->geometry = geometry;
                view->atlasArtifact = atlas;
                view->geometryKey = geometryKey;
                view->atlasKey = atlasKey;
                view->materialKey = materialKey;
                view->viewKey = viewKey;
                tracked = trackModel(std::move(view));
            }
        } catch (const std::exception& e) {
            std::cerr << "[" << name << "] material view build failed: "
                      << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[" << name
                      << "] material view build failed (unknown error)"
                      << std::endl;
        }

        lock.lock();
        if (tracked) {
            modelCache_[viewKey] = tracked;
            modelLastUse_[viewKey] = ++useTick_;
        }
        buildingModels_.erase(viewKey);
        cv_.notify_all();
        return tracked;
    }
}

std::shared_ptr<const BiomeTreeModel> BiomeTreeCache::getOrBuildModel(
    const tree::TreeParameters& params, float worldHeight,
    treebiome::Family family, const BuildSettings& settings,
    std::atomic<bool>* cancel, const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    const std::uint64_t geometryKey = geometryKeyForParameters(params);
    const std::uint32_t seedBase = seedBaseForParameters(params);
    const std::uint64_t atlasKey =
        atlasKeyFor(geometryKey, family, seedBase, settings.foliage.tint);
    const std::uint64_t materialKey = materialKeyForParameters(params);
    const std::uint64_t viewKey = viewKeyFor(
        geometryKey, atlasKey, materialKey, worldHeight, seedBase, -1,
        params.materials);

    std::shared_ptr<const BiomeTreeGeometryArtifact> geometry =
        acquireGeometry(geometryKey, seedBase, cancel, name,
                        [&]() -> std::shared_ptr<tree::TreeHandler> {
                            auto handler =
                                std::make_shared<tree::TreeHandler>();
                            handler->params = params;
                            handler->generate();
                            return handler;
                        });
    if (!geometry || cancelled(cancel)) return {};
    std::shared_ptr<const BiomeTreeAtlasArtifact> atlas = acquireAtlas(
        atlasKey, geometryKey, cancel, name, *geometry, family, settings);
    if (!atlas || cancelled(cancel)) return {};
    return acquireView(viewKey, geometry, atlas, params.materials,
                       geometryKey, atlasKey, materialKey, worldHeight, -1,
                       params.foliage.windResponse, cancel, name);
}

std::shared_ptr<const BiomeTreeModel>
BiomeTreeCache::getOrBuildAuthoredModel(
    const TreeDocument& document, treebiome::Family family,
    const BuildSettings& settings, std::atomic<bool>* cancel,
    const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    const std::uint64_t geometryKey = geometryKeyForDocument(document);
    const std::uint32_t seedBase = seedBaseForDocument(document);
    const std::uint64_t atlasKey =
        atlasKeyFor(geometryKey, family, seedBase, settings.foliage.tint);
    const std::uint64_t materialKey = materialKeyForDocument(document);
    const std::uint64_t viewKey = viewKeyFor(
        geometryKey, atlasKey, materialKey, document.worldHeight, seedBase,
        document.trunkMaterial, document.parameters.materials);

    std::shared_ptr<const BiomeTreeGeometryArtifact> geometry =
        acquireGeometry(geometryKey, seedBase, cancel, name,
                        [&]() -> std::shared_ptr<tree::TreeHandler> {
                            auto handler =
                                std::make_shared<tree::TreeHandler>();
                            document.applyToHandler(*handler);
                            return handler;
                        });
    if (!geometry || cancelled(cancel)) return {};
    std::shared_ptr<const BiomeTreeAtlasArtifact> atlas = acquireAtlas(
        atlasKey, geometryKey, cancel, name, *geometry, family, settings);
    if (!atlas || cancelled(cancel)) return {};
    return acquireView(viewKey, geometry, atlas, document.parameters.materials,
                       geometryKey, atlasKey, materialKey, document.worldHeight,
                       document.trunkMaterial,
                       document.parameters.foliage.windResponse, cancel, name);
}

bool BiomeTreeCache::ready() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return models_ != nullptr;
}

void BiomeTreeCache::setMaterialActivationCallback(
    std::function<void(int)> callback) {
    std::lock_guard<std::mutex> lock(activationMutex_);
    materialActivationCallback_ = std::move(callback);
}

void BiomeTreeCache::requestMaterialActivation(
    const tree::TreeMaterialStampPlan& plan) {
    if (!plan.valid()) return;
    std::function<void(int)> callback;
    {
        std::lock_guard<std::mutex> lock(activationMutex_);
        callback = materialActivationCallback_;
    }
    if (!callback) return;
    std::vector<int> distinctProcedural;
    for (int brush : plan.brushes()) {
        if (!isProceduralBrush(brush)) continue;
        if (std::find(distinctProcedural.begin(), distinctProcedural.end(),
                      brush) == distinctProcedural.end()) {
            distinctProcedural.push_back(brush);
        }
    }
    for (int brush : distinctProcedural) callback(brush);
}

std::shared_ptr<const BiomeTreeCache::ModelSet> BiomeTreeCache::build(
    const BuildSettings& settings,
    const TreeDocumentLibrary* authoredLibrary, bool hasAuthoredLibrary,
    const std::string& authoredError, std::atomic<bool>* cancel,
    const char* logName) {
    const char* name = logName ? logName : "BiomeTreeCache";
    auto models = std::make_shared<ModelSet>();
    const auto start = std::chrono::steady_clock::now();

    auto workerLimit = [](const char* envName, size_t fallback) {
        if (const char* env = std::getenv(envName)) {
            const long value = std::atol(env);
            if (value >= 1 && value <= static_cast<long>(kLayerCount))
                return static_cast<size_t>(value);
        }
        return fallback;
    };
    const size_t buildUnits = workerLimit("VULKAN_TREE_BAKE_UNITS", 4);
    std::counting_semaphore<kLayerCount> slots(
        static_cast<std::ptrdiff_t>(buildUnits));
    struct SlotGuard {
        std::counting_semaphore<kLayerCount>& slots;
        explicit SlotGuard(std::counting_semaphore<kLayerCount>& s)
            : slots(s) { slots.acquire(); }
        ~SlotGuard() { slots.release(); }
    };

    std::cout << "[" << name << "] tree model cache build ("
              << buildUnits << " units"
              << (settings.useSpeciesProfiles ? ", species profiles" : "")
              << ")" << std::endl;

    const bool explicitOverrides = explicitTreeOverrides(settings);
    const bool useAuthored =
        hasAuthoredLibrary && !explicitOverrides && authoredLibrary != nullptr;
    if (useAuthored) {
        std::cout << "[" << name << "] authored trees: "
                  << authoredLibrary->documents().size()
                  << " .vktree asset(s)" << std::endl;
    } else if (!settings.useSpeciesProfiles && !authoredError.empty()) {
        std::cout << "[" << name << "] authored tree library unavailable ("
                  << authoredError << "); using generator fallback"
                  << std::endl;
    }

    std::vector<std::thread> workers;
    workers.reserve(kLayerCount);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const size_t index = family * treebiome::kGenerations + generation;
            workers.emplace_back([this, &models, &settings, &slots, cancel,
                                  authoredLibrary, useAuthored, index, family,
                                  generation, name]() {
                SlotGuard slot(slots);
                if (cancelled(cancel)) return;
                const auto familyId =
                    static_cast<treebiome::Family>(family);
                const auto unitStart = std::chrono::steady_clock::now();
                const TreeDocument* authored = nullptr;
                if (useAuthored) {
                    authored = authoredLibrary->findByType(
                        treebiome::treeTypeName(familyId, generation));
                }
                std::shared_ptr<const BiomeTreeModel> model;
                if (authored) {
                    model = getOrBuildAuthoredModel(
                        *authored, familyId, settings, cancel, name);
                } else {
                    const tree::TreeParameters params =
                        parametersForUnit(settings, familyId, generation);
                    model = getOrBuildModel(
                        params, treebiome::worldHeight(familyId, generation),
                        familyId, settings, cancel, name);
                }
                if (!model || cancelled(cancel)) return;

                (*models)[index] = *model;
                const double seconds = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - unitStart).count();
                std::cout << "\t[" << name << "] "
                          << treebiome::layerName(familyId, generation)
                          << ": " << model->tree->stats.nodes
                          << " nodes, " << model->tree->stats.foliageClusters
                          << " clusters, "
                          << (authored ? "authored .vktree" : "generated")
                          << ", material view " << model->materialKey
                          << ", model+atlas " << seconds << " s"
                          << std::endl;
            });
        }
    }
    for (std::thread& worker : workers) worker.join();

    if (cancelled(cancel)) return nullptr;
    for (const BiomeTreeModel& model : *models) {
        if (!model.tree || !model.atlas) {
            std::cerr << "[" << name << "] cache build incomplete"
                      << std::endl;
            return nullptr;
        }
    }

    const double seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    std::cout << "[" << name << "] nine tree models cached in " << seconds
              << " s" << std::endl;
    return models;
}

} // namespace sceneforest
