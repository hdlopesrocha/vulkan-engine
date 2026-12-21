#include "src/world/scenes/document/SceneDocumentLibrary.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace {

std::string envDirectory() {
    const char* value = std::getenv("VULKAN_SCENE_LIBRARY");
    return value ? std::string(value) : std::string();
}

} // namespace

std::string SceneDocumentLibrary::findBuiltinDirectory() {
    const std::string overrideDir = envDirectory();
    if (!overrideDir.empty()) return overrideDir;
    namespace fs = std::filesystem;
    static const char* candidates[] = {
        "assets/scenes",          // CWD = repo root or staged bin/assets/scenes
        "bin/assets/scenes",      // CWD = repo root with bin staged
        "../assets/scenes",       // CWD = bin, source tree assets
        "../../assets/scenes"     // CWD = build subdirectory
    };
    for (const char* candidate : candidates) {
        std::error_code ec;
        if (fs::is_directory(candidate, ec)) return candidate;
    }
    return "assets/scenes";
}

bool SceneDocumentLibrary::loadDirectory(const std::string& directory,
                                         std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "scene document directory not found: " + directory;
        return false;
    }
    documents_.clear();
    std::vector<fs::path> paths;
    fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied,
                              ec);
    if (ec) {
        if (error) *error = "failed reading scene directory: " + ec.message();
        return false;
    }
    const fs::directory_iterator end;
    for (; it != end; it.increment(ec)) {
        if (ec) {
            if (error) *error = "failed reading scene directory: " + ec.message();
            return false;
        }
        const fs::directory_entry& entry = *it;
        std::error_code entryEc;
        if (!entry.is_regular_file(entryEc) || entryEc) continue;
        if (entry.path().extension() != ".vkscene") continue;
        paths.push_back(entry.path());
    }
    if (ec) {
        if (error) *error = "failed reading scene directory: " + ec.message();
        return false;
    }
    std::sort(paths.begin(), paths.end());
    std::vector<SceneDocument> loaded;
    loaded.reserve(paths.size());
    for (const fs::path& path : paths) {
        SceneDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) {
                *error = "scene document '" + path.string() + "': " + loadError;
            }
            return false;
        }
        for (const SceneDocument& existing : loaded) {
            if (existing.sceneType == document.sceneType) {
                if (error) {
                    *error = "duplicate scene type '" + document.sceneType +
                             "' in " + path.string();
                }
                return false;
            }
        }
        loaded.push_back(std::move(document));
    }
    documents_ = std::move(loaded);
    return true;
}

bool SceneDocumentLibrary::loadBuiltins(std::string* error) {
    const std::string directory = findBuiltinDirectory();
    if (!loadDirectory(directory, error)) return false;
    if (documents_.empty()) {
        if (error) *error = "no .vkscene documents found in " + directory;
        return false;
    }
    return true;
}

const SceneDocument* SceneDocumentLibrary::findByType(
    const std::string& sceneType) const {
    for (const SceneDocument& document : documents_) {
        if (document.sceneType == sceneType) return &document;
    }
    return nullptr;
}
