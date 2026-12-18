#ifndef BRUSH_MAP_GLSL
#define BRUSH_MAP_GLSL

// Per-brush image source table (src/core/types/ImageType.hpp), uploaded as one uvec2 per
// brush: x = ImageType (0 = Image, 1 = TextureMixer, 2 = Video), y = the index
// inside that source (a texture-array layer for Image/TextureMixer, a video slot
// for Video). It decouples the per-vertex brush index (material index) from the
// texture layer it samples, so a brush can point at a base image, a
// TextureMixer output, or a video clip.
//
// Included via SceneBindings.glsl so every material-sampling shader sees the
// binding and the resolve helper.
#include "BrushIndex.glsl"

layout(std430, set = 0, binding = 28) readonly buffer BrushMapBuffer {
    uvec2 brushMap[];
};

const uint IMAGE_TYPE_IMAGE = 0u;
const uint IMAGE_TYPE_TEXTURE_MIXER = 1u;
const uint IMAGE_TYPE_VIDEO = 2u;

uint brushMapClamp(uint idx) {
    return min(idx, brushMap.length() - 1u);
}

// The sampled texture-array layer for a brush. MSB-set brushes resolve through
// BrushMap[BRUSH_MAP_PROCEDURAL_OFFSET + baseMaterial] to the generator's
// cache layer (falling back to the loaded source layer if no slot is mapped).
int brushLayer(in int brush) {
    if (brushIsProcedural(brush)) {
        const uint base = uint(brushBaseIndex(brush));
        const uint procIndex = BRUSH_MAP_PROCEDURAL_OFFSET + base;
        if (procIndex < brushMap.length()) {
            const uvec2 image = brushMap[procIndex];
            if (image.x != IMAGE_TYPE_VIDEO) return int(image.y);
        }
        const uvec2 fallback = brushMap[brushMapClamp(base)];
        return (fallback.x == IMAGE_TYPE_VIDEO) ? 0 : int(fallback.y);
    }
    const uvec2 image = brushMap[brushMapClamp(uint(max(brush, 0)))];
    return (image.x == IMAGE_TYPE_VIDEO) ? 0 : int(image.y);
}

// True when the brush samples a decoded video clip.
bool brushIsVideo(in int brush) {
    if (brushIsProcedural(brush)) return false;
    return brushMap[brushMapClamp(uint(max(brush, 0)))].x == IMAGE_TYPE_VIDEO;
}

// The video slot a Video brush samples (0 for non-video brushes).
int brushVideoSlot(in int brush) {
    if (brushIsProcedural(brush)) return 0;
    return int(brushMap[brushMapClamp(uint(max(brush, 0)))].y);
}

#endif // BRUSH_MAP_GLSL
