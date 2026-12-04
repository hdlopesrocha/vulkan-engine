#ifndef FOLIAGE_LEAF_ATLAS_GLSL
#define FOLIAGE_LEAF_ATLAS_GLSL

// Leaf-card atlas layout shared by the foliage shaders. The source PNG is a
// 4x2 grid of 512 px cells (2048x1024); cells 0-5 carry the three leaf sets
// (base/variant pairs) and cells 6-7 are padding. FoliageRenderer uploads each
// populated cell as one layer of a 2D array, so the shader uses the cell index
// directly as the array layer.
#define FOLIAGE_ATLAS_COLUMNS 4
#define FOLIAGE_ATLAS_ROWS 2
#define FOLIAGE_ATLAS_CELL_SIZE 512
#define FOLIAGE_LEAF_TYPE_COUNT 6

// 1.5 texels of inset. The array layers have clamp-to-edge sampling, so the
// inset only keeps the transparent cell border out of the filtered sample.
const vec2 FOLIAGE_UV_INSET = vec2(1.5 / float(FOLIAGE_ATLAS_CELL_SIZE));

int foliageClampCell(int cell) {
    return clamp(cell, 0, FOLIAGE_LEAF_TYPE_COUNT - 1);
}

vec2 foliageCardUV(vec2 uv) {
    return clamp(uv, FOLIAGE_UV_INSET, vec2(1.0) - FOLIAGE_UV_INSET);
}

// UV for the array sampler: xy = card UV, z = layer (atlas cell).
vec3 foliageLayerUV(vec2 cardUV, int cell) {
    return vec3(foliageCardUV(cardUV), float(foliageClampCell(cell)));
}

// Equivalent atlas coordinate for consumers that keep the packed 2D atlas
// instead of splitting it into array layers. Not used by FoliageRenderer, but
// keeps the cell convention in one place for tools and tests.
vec3 foliagePackedAtlasUV(vec2 cardUV, int cell) {
    const int clamped = foliageClampCell(cell);
    const vec2 origin = vec2(float(clamped % FOLIAGE_ATLAS_COLUMNS),
                             float(clamped / FOLIAGE_ATLAS_COLUMNS));
    const vec2 grid = vec2(float(FOLIAGE_ATLAS_COLUMNS),
                           float(FOLIAGE_ATLAS_ROWS));
    return vec3((origin + foliageCardUV(cardUV)) / grid, 0.0);
}

#endif // FOLIAGE_LEAF_ATLAS_GLSL
