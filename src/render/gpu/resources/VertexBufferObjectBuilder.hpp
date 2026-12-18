#pragma once

#include "src/render/gpu/core/vulkan.hpp"
#include "src/core/math/geometry/Geometry.hpp"

class VertexBufferObjectBuilder {
public:
    // Create VBO from Model3D using VulkanApp; returns VertexBufferObject
    static VertexBufferObject create(VulkanApp* app, const Geometry& model);
};
