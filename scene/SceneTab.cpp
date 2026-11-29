#include "SceneTab.hpp"

namespace scene {

SceneTab::SceneTab(std::string typeId, std::string name,
                   std::unique_ptr<World> world, const Camera& camera)
    : typeId_(std::move(typeId)),
      name_(std::move(name)),
      world_(std::move(world)),
      camera_(camera) {
    if (!world_) {
        world_ = std::make_unique<World>();
    }
}

} // namespace scene
