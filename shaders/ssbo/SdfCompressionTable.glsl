#ifndef SDF_COMPRESSION_TABLE_GLSL
#define SDF_COMPRESSION_TABLE_GLSL

// Flat word buffer for the GPU compressed SDF representation (set 2 binding 2,
// shared with the octree raymarch node table bindings 0/1). Layout:
// header (16 words), templates (24 words each), instances (24 words each),
// LODs (8 words each), payload words at header.payloadOffsetWords.
layout(std430, set = 2, binding = 2) readonly buffer SdfCompressionTable {
    uint scWords[];
};

#endif // SDF_COMPRESSION_TABLE_GLSL
