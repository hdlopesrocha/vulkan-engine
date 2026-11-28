#pragma once

struct TextureTriple {
    const char* albedo;
    const char* normal;
    const char* bump;
    const char* roughness = nullptr;
    const char* ao = nullptr;
};
