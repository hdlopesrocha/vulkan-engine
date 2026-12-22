#pragma once

#include <string>
#include <vector>

#include "src/world/landmarks/document/ModelDocument.hpp"

// Sorted filesystem discovery of `.vkmodel` landmark model documents. The
// default directory comes from the active `.vksettings` (assets/models); the
// VULKAN_MODEL_LIBRARY environment variable overrides it.
class ModelDocumentLibrary {
public:
    bool loadDirectory(const std::string& directory,
                       std::string* error = nullptr);
    bool loadBuiltins(std::string* error = nullptr);
    void clear();
    bool empty() const { return documents_.empty(); }
    const std::vector<ModelDocument>& documents() const { return documents_; }
    const ModelDocument* findByType(const std::string& modelType) const;
    const ModelDocument* findByName(const std::string& name) const;

    static std::string findBuiltinDirectory();
    static std::string resolveDocumentPath(const std::string& configured);

private:
    std::vector<ModelDocument> documents_;
};
