#include "src/core/character/ReferenceDatasetLibrary.hpp"

#include <algorithm>
#include <filesystem>

#include "src/core/io/GeoJsonValue.hpp"

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

}  // namespace

bool ReferenceDatasetLibrary::loadDirectory(const std::string& directory,
                                            std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec))
        return fail(error, "reference dataset directory not found: " + directory);
    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        if (ec) return fail(error, "cannot scan reference dataset directory");
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        paths.push_back(entry.path());
    }
    if (ec) return fail(error, "cannot scan reference dataset directory");
    std::sort(paths.begin(), paths.end());
    if (paths.empty())
        return fail(error, "no reference dataset JSON files in " + directory);
    std::map<std::string, ReferenceDataset> loaded;
    for (const fs::path& path : paths) {
        geojson::Value root;
        std::string parseError;
        if (!geojson::parseFile(path.string(), root, parseError))
            return fail(error, "cannot parse " + path.filename().string() + ": " +
                                   parseError);
        ReferenceDataset dataset;
        if (!dataset.fromJson(root, &parseError))
            return fail(error, "invalid reference dataset " +
                                   path.filename().string() + ": " + parseError);
        const std::string id = dataset.metadata.id;
        if (loaded.count(id))
            return fail(error, "duplicate reference dataset id: " + id);
        loaded.emplace(id, std::move(dataset));
    }
    datasets_ = std::move(loaded);
    return true;
}

bool ReferenceDatasetLibrary::loadBuiltIn(std::string* error) {
    return loadDirectory("assets/anatomy/reference", error);
}

const ReferenceDataset* ReferenceDatasetLibrary::find(
    const std::string& id) const {
    const auto it = datasets_.find(id);
    return it == datasets_.end() ? nullptr : &it->second;
}

std::vector<std::string> ReferenceDatasetLibrary::datasetIds() const {
    std::vector<std::string> ids;
    ids.reserve(datasets_.size());
    for (const auto& [id, dataset] : datasets_) {
        (void)dataset;
        ids.push_back(id);
    }
    return ids;
}
