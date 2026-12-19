#pragma once

// Shared UI/controller render job state (used by AnimationStudioDiagnostics).
enum class AnimationStudioRenderState {
    Idle = 0,
    Rendering,
    Draining,
    Mp4Stage2
};
