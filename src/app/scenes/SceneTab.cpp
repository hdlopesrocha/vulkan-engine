#include "src/app/scenes/SceneTab.hpp"

#include "src/world/scenes/SceneContentBuilder.hpp"

namespace scene {

SceneTab::SceneTab(std::string typeId, std::string name,
                   std::unique_ptr<World> world, const Camera& camera)
    : typeId_(std::move(typeId)),
      name_(std::move(name)),
      world_(std::move(world)),
      camera_(camera),
      initialCamera_(camera) {
    if (!world_) {
        world_ = std::make_unique<World>();
    }
}

SceneTab::~SceneTab() = default;

void SceneTab::setBuilder(std::unique_ptr<SceneContentBuilder> loader) {
    builder_ = std::move(loader);
}

} // namespace scene
