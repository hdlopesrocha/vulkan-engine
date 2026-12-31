#include "src/geometry/octree/traversal/SchedulerConfig.hpp"

SchedulerStatus validateSchedulerConfig(const SchedulerConfig& config) {
    if (config.fairnessBucketPerDeferredFrame == 0u ||
        config.fairnessBucketCap == 0u)
        return SchedulerStatus::InvalidConfiguration;
    return SchedulerStatus::Ok;
}
