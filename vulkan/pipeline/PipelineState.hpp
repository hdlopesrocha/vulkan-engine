#pragma once

// Lifecycle of one canonical pipeline request.
enum class PipelineState {
    NotRequested,
    Queued,
    Compiling,
    Ready,
    Failed,
};
