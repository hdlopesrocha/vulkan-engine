#pragma once

// Captured frame returned by a WebServer render handler for GET /render.

#include <cstdint>
#include <string>
#include <vector>

struct AgentRenderResult {
    std::vector<uint8_t> bytes;
    std::string contentType = "image/png";
    uint32_t width = 0;
    uint32_t height = 0;
};
