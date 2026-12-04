#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "SceneCameraPose.hpp"
#include "../utils/TestShape.hpp"
#include "tree/TreeParameters.hpp"

class SceneLoaderCallback;
class Settings;

namespace scene {

// Stable built-in type ids. The UI and tests use these keys; new scene types
// can be added to SceneTypeRegistry without touching SceneManager.
inline constexpr const char* kEmptyType = "empty";
inline constexpr const char* kMainType = "main";
inline constexpr const char* kOpenWorldType = "open-world";
inline constexpr const char* kLisbonType = "lisbon";
inline constexpr const char* kChristRedeemerType = "christ-redeemer";
inline constexpr const char* kTestType = "test";
inline constexpr const char* kMusicType = "music";
inline constexpr const char* kPatternTestType = "pattern-test";
inline constexpr const char* kBlendTestType = "blend-test";
inline constexpr const char* kDisplacementTestType = "displacement-test";

// Parameters a scene loader may need from the app (material slots resolved on
// the main thread). The manager fills `testShape` from the tab and asks the
// host to fill the material indices before creating the loader.
struct LoadOptions {
    TestShape testShape = TestShape::Octrahedron;
    int videoBrushIndex = -1;
    int sdfGivenBrushIndex = -1;
    size_t patternMaterialBase = 0;
    // Live application settings. Loaders that install persistent listeners
    // keep this pointer and read it on the main thread (never from the build
    // thread); the host owns the Settings object for the app lifetime.
    Settings* settings = nullptr;
    // Procedural-tree inputs, copied from the tab/UI before the build thread
    // starts. Ignored unless the Test scene stamps TestShape::GeneratedTree.
    tree::TreeParameters treeParams;
    // Keep the live camera instead of applying the loader's framing pose.
    // Used by live TestShape edits (the user may already have orbited).
    bool keepCamera = false;
};

// One registered procedural scene type. A type is a factory + presentation
// metadata, not a class hierarchy: new scenes are added by registering a
// SceneType (see SceneTypeRegistry::builtins).
struct SceneType {
    std::string id;
    std::string displayName;
    std::function<std::unique_ptr<SceneLoaderCallback>(const LoadOptions&)> makeLoader;
    std::function<SceneCameraPose(const LoadOptions&)> cameraPose;
    bool testShapePicker = false; // exposes the TestShape dropdown
    bool musicReactive = false;   // secondary-SDF materials follow music
    bool editable = true;         // brushes/save are allowed
};

class SceneTypeRegistry {
public:
    void add(SceneType type);
    const SceneType* find(const std::string& id) const;

    const std::vector<SceneType>& all() const { return types_; }
    bool empty() const { return types_.empty(); }

    // The engine's built-in procedural scenes (empty, main, open world, test,
    // music, pattern/displacement test). Registration is deterministic and
    // cheap.
    static SceneTypeRegistry builtins();

private:
    std::vector<SceneType> types_;
};

} // namespace scene
