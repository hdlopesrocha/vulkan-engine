#include "src/world/trees/document/TreeDocumentLibrary.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace {

bool directoryHasTrees(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(dir, ec) || ec) return false;
    for (fs::recursive_directory_iterator it(
             dir, fs::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == TreeDocument::kExtension) return true;
    }
    return false;
}

}  // namespace

void TreeDocumentLibrary::clear() {
    documents_.clear();
}

std::string TreeDocumentLibrary::findBuiltinDirectory() {
    if (const char* env = std::getenv("VULKAN_TREE_LIBRARY")) {
        if (*env) return std::string(env);
    }
    namespace fs = std::filesystem;
    const fs::path candidates[] = {
        fs::path("assets") / "trees",
        fs::path("bin") / "assets" / "trees",
        fs::path("..") / "assets" / "trees",
        fs::path("..") / ".." / "assets" / "trees",
    };
    for (const fs::path& candidate : candidates) {
        if (directoryHasTrees(candidate)) return candidate.generic_string();
    }
    return "assets/trees";
}

std::string TreeDocumentLibrary::resolveDocumentPath(const std::string& configured) {
    namespace fs = std::filesystem;
    if (configured.empty()) return {};
    auto exists = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_regular_file(p, ec) && !ec;
    };
    fs::path p(configured);
    if (p.extension() != TreeDocument::kExtension) p += TreeDocument::kExtension;
    if (p.is_absolute()) return p.lexically_normal().generic_string();
    if (exists(p)) return p.lexically_normal().generic_string();
    const fs::path dir = findBuiltinDirectory();
    const fs::path candidate = dir / p;
    std::error_code ec;
    if (fs::is_regular_file(candidate, ec) && !ec)
        return candidate.lexically_normal().generic_string();
    if (fs::is_directory(dir, ec) && !ec) {
        for (fs::recursive_directory_iterator it(
                 dir, fs::directory_options::skip_permission_denied, ec),
             end;
             !ec && it != end; it.increment(ec)) {
            std::error_code entryEc;
            if (!it->is_regular_file(entryEc) || entryEc) continue;
            if (it->path().extension() != TreeDocument::kExtension) continue;
            if (it->path().filename() == p.filename())
                return it->path().lexically_normal().generic_string();
        }
    }
    return candidate.lexically_normal().generic_string();
}

bool TreeDocumentLibrary::loadDirectory(const std::string& directory,
                                        std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "tree document directory not found: " + directory;
        return false;
    }
    clear();
    std::vector<fs::path> paths;
    for (fs::recursive_directory_iterator it(
             directory, fs::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (!it->is_regular_file(entryEc) || entryEc) continue;
        if (it->path().extension() != TreeDocument::kExtension) continue;
        paths.push_back(it->path());
    }
    if (ec) {
        if (error) *error = "failed reading tree directory: " + ec.message();
        return false;
    }
    std::sort(paths.begin(), paths.end());
    std::vector<TreeDocument> loaded;
    loaded.reserve(paths.size());
    for (const fs::path& path : paths) {
        TreeDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) *error = "tree document '" + path.string() + "': " + loadError;
            return false;
        }
        for (const TreeDocument& existing : loaded) {
            if (existing.treeType == document.treeType) {
                if (error) *error = "duplicate tree type '" + document.treeType +
                                    "' in " + path.string();
                return false;
            }
        }
        loaded.push_back(std::move(document));
    }
    documents_ = std::move(loaded);
    return true;
}

bool TreeDocumentLibrary::loadBuiltins(std::string* error) {
    const std::string directory = findBuiltinDirectory();
    if (!loadDirectory(directory, error)) return false;
    if (documents_.empty()) {
        if (error) *error = "no .vktree documents found in " + directory;
        return false;
    }
    return true;
}

const TreeDocument* TreeDocumentLibrary::findByType(
    const std::string& treeType) const {
    for (const TreeDocument& document : documents_)
        if (document.treeType == treeType) return &document;
    return nullptr;
}

const TreeDocument* TreeDocumentLibrary::findByLayerName(
    const std::string& layerName) const {
    for (const TreeDocument& document : documents_)
        if (document.layerName == layerName) return &document;
    return nullptr;
}
