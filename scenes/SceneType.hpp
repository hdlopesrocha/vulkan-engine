#pragma once

#include <functional>
#include <memory>
#include <string>

#include "LoadOptions.hpp"
#include "SceneCameraPose.hpp"

class SceneLoaderCallback;

namespace scene {

// Stable built-in type ids. The UI and tests use these keys; new scene types
// can be added to SceneTypeRegistry without touching SceneManager.
inline constexpr const char* kEmptyType = "empty";
inline constexpr const char* kMainType = "main";
inline constexpr const char* kOpenWorldType = "open-world";
inline constexpr const char* kLisbonType = "lisbon";
inline constexpr const char* kMadeiraType = "madeira";
inline constexpr const char* kTestType = "test";
inline constexpr const char* kMusicType = "music";
inline constexpr const char* kPatternTestType = "pattern-test";
inline constexpr const char* kBlendTestType = "blend-test";
inline constexpr const char* kDisplacementTestType = "displacement-test";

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

} // namespace scene
