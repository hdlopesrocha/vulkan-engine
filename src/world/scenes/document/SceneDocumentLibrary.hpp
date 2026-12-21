#pragma once

#include <string>
#include <vector>

#include "src/world/scenes/document/SceneDocument.hpp"

// Collection of `.vkscene` documents loaded from a directory (the built-in
// library lives in assets/scenes and is staged next to the executable).
class SceneDocumentLibrary {
public:
    bool loadDirectory(const std::string& directory, std::string* error = nullptr);
    bool loadBuiltins(std::string* error = nullptr);
    void clear() { documents_.clear(); }

    const std::vector<SceneDocument>& documents() const { return documents_; }
    const SceneDocument* findByType(const std::string& sceneType) const;

    // Resolves the staged built-in document directory. VULKAN_SCENE_LIBRARY
    // overrides the search order when set.
    static std::string findBuiltinDirectory();

private:
    std::vector<SceneDocument> documents_;
};
