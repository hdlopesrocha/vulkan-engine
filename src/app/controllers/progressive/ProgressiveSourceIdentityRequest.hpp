#pragma once

#include <cstdint>
#include <vector>

#include "src/app/controllers/progressive/ProgressiveSourceComponent.hpp"

// Explicit value request for deterministic Task D source identity construction.
// Components are sorted canonically by ChunkKey before aggregation; insertion
// order is irrelevant and duplicate keys are rejected by the provider.
struct ProgressiveSourceIdentityRequest {
    std::uint64_t sceneBindingToken = 0;
    std::uint64_t contentEpoch = 0;
    std::uint64_t sourceSnapshotId = 0;
    std::vector<ProgressiveSourceComponent> components;
};
