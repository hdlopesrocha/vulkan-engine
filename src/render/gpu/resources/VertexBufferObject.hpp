#pragma once

#include "src/render/gpu/resources/Buffer.hpp"

struct VertexBufferObject {
    Buffer vertexBuffer;
    Buffer indexBuffer;
    uint32_t indexCount = 0;
};
