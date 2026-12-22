#include "src/core/settings/document/SettingsDocumentLibrary.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace {
std::string envValue(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}
bool isDirectory(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::is_directory(p, ec) && !ec;
}
bool isRegular(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec) && !ec;
}
} // namespace

std::string SettingsDocumentLibrary::findBuiltinDirectory() {
    const std::string dirOverride = envValue("VULKAN_SETTINGS_DIR");
    if (!dirOverride.empty()) return dirOverride;
    const std::string libraryOverride = envValue("VULKAN_SETTINGS_LIBRARY");
    if (!libraryOverride.empty()) return libraryOverride;
    const std::string fileOverride = !envValue("VULKAN_SETTINGS").empty()
        ? envValue("VULKAN_SETTINGS") : envValue("VULKAN_SETTINGS_FILE");
    if (!fileOverride.empty()) {
        const std::filesystem::path p(fileOverride);
        if (p.has_parent_path()) return p.parent_path().string();
    }
    for (const char* candidate : {"assets/settings", "bin/assets/settings",
                                  "../assets/settings", "../../assets/settings"}) {
        if (isDirectory(candidate)) return candidate;
    }
    return "assets/settings";
}

std::string SettingsDocumentLibrary::findDefaultFile() {
    const std::string explicitFile = !envValue("VULKAN_SETTINGS").empty()
        ? envValue("VULKAN_SETTINGS") : envValue("VULKAN_SETTINGS_FILE");
    if (!explicitFile.empty()) return explicitFile;
    const std::string directory = findBuiltinDirectory();
    const std::filesystem::path preferred =
        std::filesystem::path(directory) / SettingsDocument::kDefaultFileName;
    if (isRegular(preferred)) return preferred.lexically_normal().generic_string();
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    if (isDirectory(directory)) {
        for (std::filesystem::directory_iterator it(
                     directory, std::filesystem::directory_options::skip_permission_denied, ec),
             end; !ec && it != end; it.increment(ec)) {
            std::error_code fileEc;
            if (!it->is_regular_file(fileEc) || fileEc) continue;
            if (it->path().extension() != ".vksettings") continue;
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    if (!files.empty()) return files.front().lexically_normal().generic_string();
    return {};
}

std::string SettingsDocumentLibrary::makeAbsoluteGuide() {
    return findDefaultFile();
}

void SettingsDocumentLibrary::clear() {
    documents_.clear();
    filenames_.clear();
}

bool SettingsDocumentLibrary::loadDirectory(const std::string& directory,
                                            std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "settings document directory not found: " + directory;
        return false;
    }
    clear();
    std::vector<fs::path> paths;
    fs::directory_iterator it(directory,
                              fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        if (error) *error = "failed reading settings directory: " + ec.message();
        return false;
    }
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        if (ec) {
            if (error) *error = "failed reading settings directory: " + ec.message();
            return false;
        }
        std::error_code entryEc;
        if (!it->is_regular_file(entryEc) || entryEc) continue;
        if (it->path().extension() != ".vksettings") continue;
        paths.push_back(it->path());
    }
    std::sort(paths.begin(), paths.end());
    std::vector<SettingsDocument> loaded;
    std::vector<std::string> names;
    for (const fs::path& path : paths) {
        SettingsDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) *error = "settings document '" + path.string() + "': " + loadError;
            return false;
        }
        for (const SettingsDocument& existing : loaded) {
            if (existing.metadata.name == document.metadata.name) {
                if (error) *error = "duplicate settings document name '" +
                                    document.metadata.name + "' in " +
                                    path.string();
                return false;
            }
        }
        loaded.push_back(std::move(document));
        names.push_back(path.filename().string());
    }
    documents_ = std::move(loaded);
    filenames_ = std::move(names);
    return true;
}

bool SettingsDocumentLibrary::loadDefault(std::string* error) {
    const std::string file = findDefaultFile();
    if (file.empty()) {
        if (error) *error = "no .vksettings file found in " + findBuiltinDirectory();
        return false;
    }
    SettingsDocument document;
    std::string loadError;
    if (!document.loadFromFile(file, &loadError)) {
        if (error) *error = "settings document '" + file + "': " + loadError;
        return false;
    }
    documents_.clear();
    filenames_.clear();
    documents_.push_back(std::move(document));
    filenames_.push_back(std::filesystem::path(file).filename().string());
    return true;
}

const SettingsDocument* SettingsDocumentLibrary::findByName(
        const std::string& name) const {
    for (const SettingsDocument& document : documents_)
        if (document.metadata.name == name) return &document;
    return nullptr;
}

const SettingsDocument* SettingsDocumentLibrary::findByFilename(
        const std::string& filename) const {
    const std::filesystem::path query(filename);
    const std::string base = query.filename().string();
    for (size_t i = 0; i < documents_.size() && i < filenames_.size(); ++i) {
        if (filenames_[i] == base || filenames_[i] == base + ".vksettings")
            return &documents_[i];
    }
    return nullptr;
}
