#include "src/world/vehicles/VehicleLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace {

std::string safeFileStem(const std::string& id) {
    std::string out;
    for (unsigned char c : id) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.')
            out.push_back(static_cast<char>(c));
        else
            out.push_back('_');
    }
    if (out.empty()) out = "vehicle";
    return out;
}

} // namespace

std::string VehicleLibrary::defaultBuiltinDirectory() {
    namespace fs = std::filesystem;
    for (const char* candidate : {"assets/models/vehicles/builtin",
                                  "../assets/models/vehicles/builtin"}) {
        std::error_code ec;
        if (fs::is_directory(candidate, ec)) return candidate;
    }
    return "assets/models/vehicles/builtin";
}

std::string VehicleLibrary::defaultUserDirectory() {
    if (const char* overrideDir = std::getenv("VULKAN_VEHICLE_USER_DIR");
        overrideDir && *overrideDir)
        return overrideDir;
    namespace fs = std::filesystem;
    for (const char* candidate : {"assets/models/vehicles/user",
                                  "../assets/models/vehicles/user"}) {
        std::error_code ec;
        if (fs::is_directory(candidate, ec)) return candidate;
    }
    return "assets/models/vehicles/user";
}

bool VehicleLibrary::loadDefault(std::string* error) {
    return loadDirectories(defaultBuiltinDirectory(), defaultUserDirectory(),
                           error);
}

bool VehicleLibrary::loadDirectory(const std::string& directory, bool builtIn,
                                   std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (directory.empty() || !fs::is_directory(directory, ec) || ec) {
        if (error) *error = "vehicle directory not found: " + directory;
        return false;
    }
    std::vector<fs::path> paths;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end;
         it.increment(ec)) {
        if (it->is_regular_file(ec) &&
            it->path().extension() == VehicleDocument::kExtension)
            paths.push_back(it->path());
    }
    if (ec) {
        if (error) *error = "failed reading vehicle directory: " + ec.message();
        return false;
    }
    std::sort(paths.begin(), paths.end());
    for (const fs::path& path : paths) {
        VehicleDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) *error = path.string() + ": " + loadError;
            return false;
        }
        bool duplicate = false;
        for (const auto& existing : definitions_) {
            if (existing->id == document.id) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            if (error) *error = "duplicate vehicle id '" + document.id + "'";
            return false;
        }
        document.builtIn = builtIn;
        definitions_.push_back(
            std::make_shared<const VehicleDocument>(std::move(document)));
    }
    return true;
}

bool VehicleLibrary::loadDirectories(const std::string& builtinDirectory,
                                     const std::string& userDirectory,
                                     std::string* error) {
    clear();
    builtinDirectory_ = builtinDirectory;
    userDirectory_ = userDirectory;
    if (!builtinDirectory_.empty()) {
        if (!loadDirectory(builtinDirectory_, true, error)) {
            if (error) error_ = *error;
            return false;
        }
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!userDirectory_.empty() && fs::is_directory(userDirectory_, ec)) {
        if (!loadDirectory(userDirectory_, false, error)) {
            if (error) error_ = *error;
            return false;
        }
    }
    rebuildIndex();
    return true;
}

void VehicleLibrary::clear() {
    definitions_.clear();
    error_.clear();
}

void VehicleLibrary::rebuildIndex() {
    std::sort(definitions_.begin(), definitions_.end(),
              [](const std::shared_ptr<const VehicleDocument>& a,
                 const std::shared_ptr<const VehicleDocument>& b) {
                  if (a->builtIn != b->builtIn) return a->builtIn > b->builtIn;
                  return a->name < b->name;
              });
}

std::vector<std::shared_ptr<const VehicleDocument>>
VehicleLibrary::builtinDefinitions() const {
    std::vector<std::shared_ptr<const VehicleDocument>> result;
    for (const auto& document : definitions_)
        if (document->builtIn) result.push_back(document);
    return result;
}

std::vector<std::shared_ptr<const VehicleDocument>>
VehicleLibrary::userDefinitions() const {
    std::vector<std::shared_ptr<const VehicleDocument>> result;
    for (const auto& document : definitions_)
        if (!document->builtIn) result.push_back(document);
    return result;
}

std::shared_ptr<const VehicleDocument> VehicleLibrary::find(
    const std::string& id) const {
    for (const auto& document : definitions_)
        if (document->id == id) return document;
    return nullptr;
}

bool VehicleLibrary::isBuiltIn(const std::string& id) const {
    auto document = find(id);
    return document && document->builtIn;
}

bool VehicleLibrary::saveUserDocument(VehicleDocument document,
                                      std::string* savedPath,
                                      std::string* error) {
    if (userDirectory_.empty()) userDirectory_ = defaultUserDirectory();
    if (isBuiltIn(document.id)) {
        if (error) *error = "cannot overwrite built-in vehicle '" + document.id + "'";
        return false;
    }
    for (const auto& existing : definitions_) {
        if (!existing->builtIn && existing->id == document.id &&
            existing->sourcePath.empty())
            break;
        if (!existing->builtIn && existing->id == document.id) {
            // Overwrite only the same user definition path.
            break;
        }
        if (existing->builtIn && existing->id == document.id) {
            if (error) *error = "built-in vehicle id is protected";
            return false;
        }
    }
    namespace fs = std::filesystem;
    const std::string path =
        (fs::path(userDirectory_) / (safeFileStem(document.id) +
                                     VehicleDocument::kExtension)).string();
    document.builtIn = false;
    if (!document.saveToFile(path, error)) return false;
    // Refresh definitions from disk so ids and paths stay consistent.
    std::string reloadError;
    if (!loadDirectories(builtinDirectory_.empty() ? defaultBuiltinDirectory()
                                                   : builtinDirectory_,
                         userDirectory_, &reloadError)) {
        if (error) *error = reloadError;
        return false;
    }
    if (savedPath) *savedPath = path;
    return true;
}

bool VehicleLibrary::deleteUserDocument(const std::string& id,
                                        std::string* error) {
    auto document = find(id);
    if (!document) {
        if (error) *error = "vehicle not found: " + id;
        return false;
    }
    if (document->builtIn) {
        if (error) *error = "built-in vehicle '" + id + "' is protected";
        return false;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!document->sourcePath.empty())
        fs::remove(document->sourcePath, ec);
    if (ec) {
        if (error) *error = "cannot delete vehicle file: " + ec.message();
        return false;
    }
    std::string reloadError;
    if (!loadDirectories(builtinDirectory_.empty() ? defaultBuiltinDirectory()
                                                   : builtinDirectory_,
                         userDirectory_, &reloadError)) {
        if (error) *error = reloadError;
        return false;
    }
    return true;
}
