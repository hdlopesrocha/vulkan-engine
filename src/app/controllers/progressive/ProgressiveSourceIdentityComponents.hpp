#pragma once

#include <cstdint>
#include <vector>

#include "src/app/controllers/progressive/ProgressiveSourceComponent.hpp"

// Exact canonical component set paired with a Task D source identity so
// validation never relies on a 64-bit aggregate hash alone.
struct ProgressiveSourceIdentityComponents {
    std::uint64_t sceneBindingToken = 0;
    std::uint64_t contentEpoch = 0;
    std::uint64_t sourceSnapshotId = 0;
    std::vector<ProgressiveSourceComponent> components;

    bool operator==(const ProgressiveSourceIdentityComponents&) const = default;
    bool operator!=(const ProgressiveSourceIdentityComponents&) const = default;
};
