#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"

#include <algorithm>

WildlifeRenderSnapshot WildlifeRenderSnapshot::createDiagnostic(
    std::vector<WildlifeRenderAnimal> animals, int renderQuality,
    float nearLodDistanceMeters, float farLodDistanceMeters,
    int maxRenderBodies) {
    WildlifeRenderSnapshot snapshot;
    snapshot.valid_ = true;
    snapshot.revision_ = 1u;
    snapshot.seed_ = 0u;
    snapshot.worldTimeYears_ = 0.0;
    snapshot.bounds_ =
        BoundingBox(glm::vec3(-1024.0f), glm::vec3(1024.0f));
    snapshot.regionSize_ = 64.0f;
    snapshot.regionCols_ = 1;
    snapshot.regionRows_ = 1;
    snapshot.nearLodDistance_ = std::max(0.0f, nearLodDistanceMeters);
    snapshot.farLodDistance_ =
        std::max(snapshot.nearLodDistance_, farLodDistanceMeters);
    snapshot.renderQuality_ = std::clamp(renderQuality, 0, 2);
    snapshot.maxRenderBodies_ = std::max(1, maxRenderBodies);
    snapshot.animals_ = std::move(animals);
    snapshot.enabledSpecies_.clear();
    for (const WildlifeRenderAnimal& animal : snapshot.animals_)
        snapshot.enabledSpecies_.push_back(animal.speciesIndex);
    std::sort(snapshot.enabledSpecies_.begin(),
              snapshot.enabledSpecies_.end());
    snapshot.enabledSpecies_.erase(
        std::unique(snapshot.enabledSpecies_.begin(),
                    snapshot.enabledSpecies_.end()),
        snapshot.enabledSpecies_.end());
    return snapshot;
}

std::size_t WildlifeRenderSnapshot::memoryBytes() const {
    return sizeof(*this) +
           animals_.capacity() * sizeof(WildlifeRenderAnimal) +
           enabledSpecies_.capacity() * sizeof(std::uint32_t);
}
