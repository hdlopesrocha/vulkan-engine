#include "src/world/vehicles/VehiclePartLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace {

std::string lowerCopy(const std::string& text) {
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) {
                       return static_cast<char>(std::tolower(c));
                   });
    return out;
}

std::string safeFileStem(const std::string& id) {
    std::string out;
    for (unsigned char c : id) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.')
            out.push_back(static_cast<char>(c));
        else
            out.push_back('_');
    }
    if (out.empty()) out = "part";
    return out;
}

} // namespace

std::string VehiclePartLibrary::defaultBuiltinDirectory() {
    namespace fs = std::filesystem;
    for (const char* candidate : {"assets/models/vehicles/parts",
                                  "../assets/models/vehicles/parts"}) {
        std::error_code ec;
        if (fs::is_directory(candidate, ec)) return candidate;
    }
    return "assets/models/vehicles/parts";
}

std::string VehiclePartLibrary::defaultUserDirectory() {
    if (const char* overrideDir = std::getenv("VULKAN_VEHICLE_PART_USER_DIR");
        overrideDir && *overrideDir)
        return overrideDir;
    return defaultBuiltinDirectory() + "/user";
}

bool VehiclePartLibrary::loadDefault(std::string* error) {
    return loadDirectories(defaultBuiltinDirectory(), defaultUserDirectory(),
                           error);
}

bool VehiclePartLibrary::loadDirectory(const std::string& directory,
                                       bool builtIn, std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (directory.empty() || !fs::is_directory(directory, ec) || ec) {
        if (error) *error = "part directory not found: " + directory;
        return false;
    }
    std::vector<fs::path> paths;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end;
         it.increment(ec)) {
        if (it->is_regular_file(ec) &&
            it->path().extension() == VehiclePartDefinition::kExtension)
            paths.push_back(it->path());
    }
    if (ec) {
        if (error) *error = "failed reading part directory: " + ec.message();
        return false;
    }
    std::sort(paths.begin(), paths.end());
    for (const fs::path& path : paths) {
        VehiclePartDefinition part;
        std::string loadError;
        if (!part.loadFromFile(path.string(), &loadError)) {
            if (error) *error = path.string() + ": " + loadError;
            return false;
        }
        bool duplicate = false;
        for (const VehiclePartDefinition& existing : parts_)
            if (existing.id == part.id) duplicate = true;
        if (duplicate) {
            if (error) *error = "duplicate part id '" + part.id + "'";
            return false;
        }
        part.builtIn = builtIn;
        parts_.push_back(std::move(part));
    }
    return true;
}

bool VehiclePartLibrary::loadDirectories(const std::string& builtinDirectory,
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
    sortParts();
    return true;
}

void VehiclePartLibrary::clear() {
    parts_.clear();
    error_.clear();
}

void VehiclePartLibrary::sortParts() {
    std::sort(parts_.begin(), parts_.end(),
              [](const VehiclePartDefinition& a, const VehiclePartDefinition& b) {
                  if (a.category != b.category) return a.category < b.category;
                  if (a.subcategory != b.subcategory)
                      return a.subcategory < b.subcategory;
                  return a.name < b.name;
              });
}

const VehiclePartDefinition* VehiclePartLibrary::find(
    const std::string& id) const {
    for (const VehiclePartDefinition& part : parts_)
        if (part.id == id) return &part;
    return nullptr;
}

bool VehiclePartLibrary::isBuiltIn(const std::string& id) const {
    const VehiclePartDefinition* part = find(id);
    return part && part->builtIn;
}

std::vector<std::string> VehiclePartLibrary::categories() const {
    std::vector<std::string> result;
    for (const VehiclePartDefinition& part : parts_) {
        if (std::find(result.begin(), result.end(), part.category) ==
            result.end())
            result.push_back(part.category);
    }
    return result;
}

std::vector<const VehiclePartDefinition*> VehiclePartLibrary::browse(
    const std::string& query, const std::string& category,
    const VehicleAssembly* compatibilityVehicle, bool compatibleOnly) const {
    std::vector<const VehiclePartDefinition*> result;
    const std::string needle = lowerCopy(query);
    for (const VehiclePartDefinition& part : parts_) {
        if (!category.empty() && part.category != category) continue;
        if (!needle.empty()) {
            const std::string haystack =
                lowerCopy(part.id + " " + part.name + " " + part.description +
                          " " + part.category + " " + part.subcategory);
            if (haystack.find(needle) == std::string::npos) continue;
        }
        if (compatibleOnly && compatibilityVehicle &&
            !VehicleCompatibility::check(part, *compatibilityVehicle).compatible)
            continue;
        result.push_back(&part);
    }
    return result;
}

bool VehiclePartLibrary::saveUserPart(VehiclePartDefinition part,
                                      std::string* savedPath,
                                      std::string* error) {
    if (part.id.empty()) {
        if (error) *error = "part id is missing";
        return false;
    }
    if (isBuiltIn(part.id)) {
        if (error) *error = "built-in part '" + part.id + "' is protected";
        return false;
    }
    if (userDirectory_.empty()) userDirectory_ = defaultUserDirectory();
    namespace fs = std::filesystem;
    const std::string path =
        (fs::path(userDirectory_) /
         (safeFileStem(part.id) + VehiclePartDefinition::kExtension)).string();
    part.builtIn = false;
    if (!part.saveToFile(path, error)) return false;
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

bool VehiclePartLibrary::deleteUserPart(const std::string& id,
                                        std::string* error) {
    const VehiclePartDefinition* part = find(id);
    if (!part) {
        if (error) *error = "part not found: " + id;
        return false;
    }
    if (part->builtIn) {
        if (error) *error = "built-in part '" + id + "' is protected";
        return false;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!part->sourcePath.empty()) fs::remove(part->sourcePath, ec);
    if (ec) {
        if (error) *error = "cannot delete part file: " + ec.message();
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
