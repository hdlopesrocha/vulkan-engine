#pragma once

#include <map>
#include <string>
#include <vector>

#include "src/core/character/ReferenceDataset.hpp"

// Explicitly owned collection of validated reference datasets. Loading is
// deterministic (sorted JSON paths, all-or-nothing swap on success); there is
// no mutable global registry or cache. Instances are immutable after loading
// and can be shared read-only across threads.
class ReferenceDatasetLibrary {
public:
    bool loadDirectory(const std::string& directory,
                       std::string* error = nullptr);
    bool loadBuiltIn(std::string* error = nullptr);

    const ReferenceDataset* find(const std::string& id) const;
    std::vector<std::string> datasetIds() const;
    size_t size() const { return datasets_.size(); }

private:
    std::map<std::string, ReferenceDataset> datasets_;
};
