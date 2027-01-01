#include "src/render/scene/world/World.hpp"

World::World(MemoryBudgetController* memoryBudget)
    : scene_(std::make_unique<LocalScene>(memoryBudget))
{
}

World::~World() = default;

void World::stopPools() {
    if (scene_) scene_->stopPools();
}
