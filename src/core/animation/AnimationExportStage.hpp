#pragma once

// Work remaining for a detected interrupted animation export.
enum class AnimationExportStage {
    None = 0,
    RenderFrames = 1,
    EncodeMp4 = 2
};
