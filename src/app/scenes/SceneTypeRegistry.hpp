#pragma once

#include <string>
#include <vector>

#include "src/world/scenes/SceneType.hpp"

namespace scene {

// Registry of procedural scene factories and presentation metadata. New scenes
// are added by registering a SceneType (see builtins).
class SceneTypeRegistry {
public:
    void add(SceneType type);
    const SceneType* find(const std::string& id) const;

    const std::vector<SceneType>& all() const { return types_; }
    bool empty() const { return types_.empty(); }

    // Loads the built-in `.vkscene` library (`assets/scenes/*.vkscene`),
    // derives each SceneType record from its document and maps its sceneType
    // through the generic document builder. Performs filesystem/document I/O and throws
    // std::runtime_error when the library is missing or invalid.
    static SceneTypeRegistry builtins();

private:
    std::vector<SceneType> types_;
};

} // namespace scene
