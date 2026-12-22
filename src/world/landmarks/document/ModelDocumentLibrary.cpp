#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

void ModelDocumentLibrary::clear() {
    documents_.clear();
}

std::string ModelDocumentLibrary::findBuiltinDirectory() {
    return SettingsDocument::loadActive().resolveDirectory(
        SettingsDocumentKind::Model);
}

std::string ModelDocumentLibrary::resolveDocumentPath(
    const std::string& configured) {
    namespace fs = std::filesystem;
    if (configured.empty()) return {};
    fs::path p(configured);
    if (p.is_absolute()) return p.lexically_normal().generic_string();
    if (p.has_parent_path()) {
        std::error_code ec;
        if (fs::is_regular_file(p, ec) && !ec)
            return p.lexically_normal().generic_string();
    }
    const SettingsDocument settings = SettingsDocument::loadActive();
    const std::string dir = settings.resolveDirectory(SettingsDocumentKind::Model);
    if (p.extension() != ModelDocument::kExtension) p += ModelDocument::kExtension;
    const fs::path candidate = fs::path(dir) / p;
    std::error_code ec;
    if (fs::is_regular_file(candidate, ec) && !ec)
        return candidate.lexically_normal().generic_string();
    // Models are organised in category folders; accept a bare type/file name
    // by searching the model root recursively for a matching filename.
    if (fs::is_directory(dir, ec) && !ec) {
        for (fs::recursive_directory_iterator it(
                 dir, fs::directory_options::skip_permission_denied, ec),
             end;
             !ec && it != end; it.increment(ec)) {
            std::error_code entryEc;
            if (!it->is_regular_file(entryEc) || entryEc) continue;
            if (it->path().extension() != ModelDocument::kExtension) continue;
            if (it->path().filename() == p.filename())
                return it->path().lexically_normal().generic_string();
        }
    }
    return (fs::path(settings.directory(SettingsDocumentKind::Model)) / p)
        .lexically_normal()
        .generic_string();
}

bool ModelDocumentLibrary::loadDirectory(const std::string& directory,
                                         std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "model document directory not found: " + directory;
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
        if (it->path().extension() != ModelDocument::kExtension) continue;
        paths.push_back(it->path());
    }
    if (ec) {
        if (error) *error = "failed reading model directory: " + ec.message();
        return false;
    }
    std::sort(paths.begin(), paths.end());
    std::vector<ModelDocument> loaded;
    loaded.reserve(paths.size());
    for (const fs::path& path : paths) {
        ModelDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) *error = "model document '" + path.string() +
                                "': " + loadError;
            return false;
        }
        for (const ModelDocument& existing : loaded) {
            if (existing.modelType == document.modelType) {
                if (error) *error = "duplicate model type '" +
                                    document.modelType + "' in " +
                                    path.string();
                return false;
            }
        }
        loaded.push_back(std::move(document));
    }
    documents_ = std::move(loaded);
    return true;
}

bool ModelDocumentLibrary::loadBuiltins(std::string* error) {
    const std::string directory = findBuiltinDirectory();
    if (!loadDirectory(directory, error)) return false;
    if (documents_.empty()) {
        if (error) *error = "no .vkmodel documents found in " + directory;
        return false;
    }
    return true;
}

const ModelDocument* ModelDocumentLibrary::findByType(
    const std::string& modelType) const {
    for (const ModelDocument& document : documents_)
        if (document.modelType == modelType) return &document;
    return nullptr;
}

const ModelDocument* ModelDocumentLibrary::findByName(
    const std::string& name) const {
    for (const ModelDocument& document : documents_)
        if (document.name == name) return &document;
    return nullptr;
}
