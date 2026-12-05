#pragma once

// One on-demand frame capture requested by GET /render. Camera fields are
// optional overrides; when none are set, the current live camera is captured.
// `width`/`height` are hints (0 = native swapchain size); the handler reports
// the real captured size back in AgentRenderResult.

#include <cstdint>
#include <string>

struct AgentRenderRequest {
    std::string format = "png"; // "png" (default) or "jpg"/"jpeg"
    bool includeUi = false;     // include ImGui in the captured image
    bool hasPosition = false;
    float position[3] = {0.0f, 0.0f, 0.0f};
    bool hasOrientation = false;
    float orientation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bool hasTarget = false;
    float target[3] = {0.0f, 0.0f, 0.0f};
    bool hasUp = false;
    float up[3] = {0.0f, 1.0f, 0.0f};
    bool hasFov = false;
    float fov = 60.0f;
    uint32_t width = 0;
    uint32_t height = 0;
};
