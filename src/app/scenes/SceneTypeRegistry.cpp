#include "src/app/scenes/SceneTypeRegistry.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneLoaderFactory.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentCamera.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"

namespace scene {
namespace {

SceneCameraPose poseFromDocument(const SceneDocumentCamera& camera) {
    if (!camera.valid) return {};
    SceneCameraPose pose = makeSceneCameraPose(
        camera.position, camera.yawDeg, camera.pitchDeg, camera.rollDeg);
    pose.farPlane = camera.farPlane;
    return pose;
}

} // namespace

void SceneTypeRegistry::add(SceneType type) {
    if (type.id.empty()) {
        throw std::invalid_argument("SceneType::id must not be empty");
    }
    for (const SceneType& existing : types_) {
        if (existing.id == type.id) {
            throw std::invalid_argument("duplicate scene type id: " + type.id);
        }
    }
    types_.push_back(std::move(type));
}

const SceneType* SceneTypeRegistry::find(const std::string& id) const {
    for (const SceneType& type : types_) {
        if (type.id == id) return &type;
    }
    return nullptr;
}

SceneTypeRegistry SceneTypeRegistry::builtins() {
    SceneDocumentLibrary library;
    std::string error;
    if (!library.loadBuiltins(&error)) {
        throw std::runtime_error("SceneTypeRegistry: " + error);
    }

    SceneTypeRegistry registry;
    for (const SceneDocument& source : library.documents()) {
        const std::string typeId = source.sceneType;
        if (!SceneLoaderFactory::isKnownType(typeId)) {
            throw std::runtime_error(
                "SceneTypeRegistry: unknown scene builder '" + typeId + "'");
        }
        SceneType type;
        type.id = typeId;
        type.displayName = source.displayName.empty()
                               ? source.sceneName
                               : source.displayName;
        type.category = source.category;
        type.testShapePicker = source.testShapePicker;
        type.musicReactive = source.musicReactive;
        type.editable = source.editable;
        type.globalForest = source.globalForest;
        type.sceneForest = source.sceneForest;
        type.document = std::make_shared<const SceneDocument>(source);

        if (typeId != kEmptyType) {
            type.makeLoader = [typeId](const LoadOptions& options) {
                return SceneLoaderFactory::create(typeId, options);
            };
        }
        if (SceneLoaderFactory::hasDynamicCamera(typeId)) {
            type.cameraPose = [typeId](const LoadOptions& options) {
                auto loader = SceneLoaderFactory::create(typeId, options);
                return loader ? loader->cameraPose() : SceneCameraPose{};
            };
        } else if (source.camera.valid) {
            const SceneDocumentCamera camera = source.camera;
            type.cameraPose = [camera](const LoadOptions&) {
                return poseFromDocument(camera);
            };
        }
        registry.add(std::move(type));
    }
    return registry;
}

} // namespace scene
