#ifndef BRUSH_INDEX_GLSL
#define BRUSH_INDEX_GLSL

// Brush-index bit encoding (mirror of src/core/types/BrushIndex.hpp). The octree stores
// one int per vertex; the most significant bit marks a procedural texture
// lookup and the low 31 bits are the base/brush index. BrushMap reserves
// BRUSH_MAP_PROCEDURAL_OFFSET + baseMaterial for the procedural cache layer
// mapping.
const uint BRUSH_PROCEDURAL_BIT = 0x80000000u;
const uint BRUSH_BASE_MASK = 0x7fffffffu;
const int BRUSH_INDEX_DISCARD = -1;
const uint BRUSH_MAP_PROCEDURAL_OFFSET = 4096u;
const int BRUSH_LAB_BASE = 253;

bool brushIsProcedural(int brush) {
    return brush != BRUSH_INDEX_DISCARD &&
           (uint(brush) & BRUSH_PROCEDURAL_BIT) != 0u;
}

int brushBaseIndex(int brush) {
    return int(uint(brush) & BRUSH_BASE_MASK);
}

int brushMakeProcedural(int base) {
    return int(uint(base) | BRUSH_PROCEDURAL_BIT);
}

bool brushIsLab(int brush) {
    return brushIsProcedural(brush) && brushBaseIndex(brush) == BRUSH_LAB_BASE;
}

bool brushIsValid(int brush) {
    return brush != BRUSH_INDEX_DISCARD &&
           (brush >= 0 || brushIsProcedural(brush));
}

#endif // BRUSH_INDEX_GLSL
