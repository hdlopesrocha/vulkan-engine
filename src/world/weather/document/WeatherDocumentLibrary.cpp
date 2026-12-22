#include "src/world/weather/document/WeatherDocumentLibrary.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <system_error>

#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

namespace {
bool isRegular(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec) && !ec;
}
} // namespace

std::string WeatherDocumentLibrary::findBuiltinDirectory() {
    const SettingsDocument settings = SettingsDocument::loadActive();
    return settings.resolveDirectory(SettingsDocumentKind::Weather);
}

void WeatherDocumentLibrary::clear() {
    documents_.clear();
    filenames_.clear();
}

bool WeatherDocumentLibrary::loadDirectory(const std::string& directory,
                                           std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "weather document directory not found: " + directory;
        return false;
    }
    clear();
    std::vector<fs::path> paths;
    fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied,
                              ec);
    if (ec) {
        if (error) *error = "failed reading weather directory: " + ec.message();
        return false;
    }
    for (const auto& entry : it) {
        std::error_code entryEc;
        if (!entry.is_regular_file(entryEc) || entryEc) continue;
        if (entry.path().extension() !=
            settingsDocumentKindExtension(SettingsDocumentKind::Weather))
            continue;
        paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    std::vector<WeatherDocument> loaded;
    std::vector<std::string> names;
    for (const fs::path& path : paths) {
        WeatherDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) *error = "weather document '" + path.string() + "': " +
                                loadError;
            return false;
        }
        for (const WeatherDocument& existing : loaded) {
            if (existing.metadata.id == document.metadata.id) {
                if (error) *error = "duplicate weather document id '" +
                                    document.metadata.id + "' in " +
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

bool WeatherDocumentLibrary::loadBuiltins(std::string* error) {
    const std::string directory = findBuiltinDirectory();
    if (!loadDirectory(directory, error)) return false;
    if (documents_.empty()) {
        if (error) *error = "no .vkweather documents found in " + directory;
        return false;
    }
    return true;
}

const WeatherDocument* WeatherDocumentLibrary::findById(
    const std::string& id) const {
    for (const WeatherDocument& document : documents_)
        if (document.metadata.id == id) return &document;
    return nullptr;
}

const WeatherDocument* WeatherDocumentLibrary::findByFilename(
    const std::string& filename) const {
    const std::filesystem::path query(filename);
    const std::string base = query.filename().string();
    const std::string stem = query.stem().string();
    for (size_t i = 0; i < documents_.size() && i < filenames_.size(); ++i) {
        if (filenames_[i] == base || filenames_[i] == base + ".vkweather") {
            return &documents_[i];
        }
        if (std::filesystem::path(filenames_[i]).stem().string() == stem) {
            return &documents_[i];
        }
    }
    const WeatherDocument* byId = findById(stem);
    if (byId) return byId;
    return findById(filename);
}

const WeatherDocument* WeatherDocumentLibrary::findByPath(
    const std::string& path) const {
    const std::filesystem::path p(path);
    const std::string stem = p.stem().string();
    for (size_t i = 0; i < documents_.size() && i < filenames_.size(); ++i) {
        if (filenames_[i] == p.filename().string()) return &documents_[i];
    }
    const WeatherDocument* byId = findById(stem);
    if (byId) return byId;
    return findById(path);
}

const std::string* WeatherDocumentLibrary::filenameFor(
    const WeatherDocument* document) const {
    for (size_t i = 0; i < documents_.size() && i < filenames_.size(); ++i) {
        if (&documents_[i] == document) return &filenames_[i];
    }
    return nullptr;
}

std::string WeatherDocumentLibrary::resolveReferencePath(
    const WeatherProfileReference& reference, const std::string& sceneDirectory) {
    namespace fs = std::filesystem;
    const SettingsDocument settings = SettingsDocument::loadActive();
    const std::string extension = settingsDocumentKindExtension(
        SettingsDocumentKind::Weather);
    std::vector<fs::path> candidates;
    const fs::path raw(reference.path);
    if (raw.is_absolute()) {
        candidates.push_back(raw);
    } else {
        if (!sceneDirectory.empty()) {
            candidates.push_back(fs::path(sceneDirectory) / raw);
            candidates.push_back(fs::path(sceneDirectory).parent_path() / raw);
        }
        candidates.push_back(raw);
        candidates.push_back(fs::path("assets") / raw);
    }
    const std::string weatherDir = settings.directory(SettingsDocumentKind::Weather);
    if (!reference.profileId.empty()) {
        const std::string file = reference.profileId + extension;
        std::vector<std::string> extraFiles{file};
        if (reference.path.empty())
            extraFiles.push_back(settings.defaultDocumentName(
                SettingsDocumentKind::Weather));
        for (const std::string& fileName : extraFiles) {
            for (const std::string& dir : settings.searchDirectories(
                     SettingsDocumentKind::Weather))
                candidates.push_back(fs::path(dir) / fileName);
            if (!sceneDirectory.empty()) {
                candidates.push_back(fs::path(sceneDirectory) /
                                     fs::path("..") / weatherDir / fileName);
                candidates.push_back(fs::path(sceneDirectory) / "weather" / fileName);
            }
        }
    }
    for (const fs::path& candidate : candidates) {
        if (!candidate.empty() && isRegular(candidate))
            return candidate.lexically_normal().generic_string();
    }
    return {};
}

bool WeatherDocumentLibrary::resolveReference(
    const WeatherProfileReference& reference,
    const std::string& sceneDirectory,
    WeatherDocument& out,
    std::string* resolvedPath,
    std::string* error) const {
    if (!reference.validate(error)) return false;
    if (!reference.enabled) {
        if (error) *error = "weather profile reference is disabled";
        return false;
    }
    const std::string path =
        resolveReferencePath(reference, sceneDirectory);
    if (!path.empty()) {
        WeatherDocument loaded;
        std::string loadError;
        if (!loaded.loadFromFile(path, &loadError)) {
            if (error) *error = "weather profile '" + path + "': " + loadError;
            return false;
        }
        if (!reference.profileId.empty() &&
            loaded.metadata.id != reference.profileId) {
            if (error) *error = "weather profile id mismatch at '" + path +
                                "': expected '" + reference.profileId +
                                "', got '" + loaded.metadata.id + "'";
            return false;
        }
        out = std::move(loaded);
        if (resolvedPath) *resolvedPath = path;
        return true;
    }
    const SettingsDocument settings = SettingsDocument::loadActive();
    auto resolvedDocumentPath = [&](const WeatherDocument* found) {
        if (!resolvedPath) return;
        const std::string* name = filenameFor(found);
        if (name) {
            *resolvedPath = settings.documentPath(
                SettingsDocumentKind::Weather, *name);
        } else {
            resolvedPath->clear();
        }
    };
    if (const WeatherDocument* found = findById(reference.profileId)) {
        out = *found;
        resolvedDocumentPath(found);
        return true;
    }
    if (const WeatherDocument* found = findByFilename(reference.path)) {
        out = *found;
        resolvedDocumentPath(found);
        return true;
    }
    if (error) {
        *error = "weather profile not found: path='" + reference.path +
                 "' id='" + reference.profileId +
                 "' (searched scene directory, " +
                 settings.directory(SettingsDocumentKind::Weather) +
                 " and VULKAN_WEATHER_LIBRARY)";
    }
    return false;
}
