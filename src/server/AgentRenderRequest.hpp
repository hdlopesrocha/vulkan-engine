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
    // Diagnostic-only Task 04 wildlife capture override query parameters
    // (wphase/wspeed/waltitude/wbehavior). Ignored by non-diagnostic scenes.
    bool hasWildlifePhase = false;
    float wildlifePhase = 0.0f;
    bool hasWildlifeSpeed = false;
    float wildlifeSpeed = 0.0f;
    bool hasWildlifeAltitude = false;
    float wildlifeAltitude = 0.0f;
    bool hasWildlifeBehavior = false;
    std::string wildlifeBehavior;
    // Diagnostic-only Task 05 terrain validation override (wterrain, wposx,
    // wposz). Ignored by non-diagnostic scenes.
    bool hasWildlifeTerrain = false;
    std::string wildlifeTerrain;
    bool hasWildlifePosX = false;
    float wildlifePosX = 0.0f;
    bool hasWildlifePosZ = false;
    float wildlifePosZ = 0.0f;
};
