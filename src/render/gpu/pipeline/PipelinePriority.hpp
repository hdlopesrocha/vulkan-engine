#pragma once

// Compilation priority. High runs first (essential scene pipelines), then
// medium (src/world/vegetation/secondary effects/reflections), then low (debug/optional).
enum class PipelinePriority {
    High = 0,
    Medium = 1,
    Low = 2,
};
