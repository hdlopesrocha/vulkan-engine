#pragma once

// Interactive playback uses wall-clock pacing for the preview only; the
// deterministic offline path derives simulation time exclusively from the
// frame index. The two modes never share a time accumulator.
enum class AnimationClockMode {
    Realtime = 0,
    Deterministic = 1
};
