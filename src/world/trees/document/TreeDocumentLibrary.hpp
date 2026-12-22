#pragma once

#include <string>
#include <vector>

#include "src/world/trees/document/TreeDocument.hpp"

// Sorted recursive discovery of `.vktree` authored tree documents. Each tree
// resolves and loads its referenced `.vkfoliage`. The default directory is
// `assets/trees` (or `bin/assets/trees` from the bin run directory);
// `VULKAN_TREE_LIBRARY` overrides it.
class TreeDocumentLibrary {
public:
    bool loadDirectory(const std::string& directory, std::string* error = nullptr);
    bool loadBuiltins(std::string* error = nullptr);
    void clear();
    bool empty() const { return documents_.empty(); }
    const std::vector<TreeDocument>& documents() const { return documents_; }
    const TreeDocument* findByType(const std::string& treeType) const;
    const TreeDocument* findByLayerName(const std::string& layerName) const;

    static std::string findBuiltinDirectory();
    static std::string resolveDocumentPath(const std::string& configured);

private:
    std::vector<TreeDocument> documents_;
};
