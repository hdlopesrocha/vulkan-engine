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

    // The engine's built-in procedural scenes (empty, main, open world,
    // Lisbon, Madeira, desert, test, music, pattern/displacement/lighting
    // test). Registration is deterministic and cheap.
    static SceneTypeRegistry builtins();

private:
    std::vector<SceneType> types_;
};

} // namespace scene
