#ifndef SDF_COMPRESSION_GPU_GLSL
#define SDF_COMPRESSION_GPU_GLSL

// Pure binding-free mirrors of the flat GPU compressed-SDF table
// (src/geometry/octree/compression/gpu_types/*.hpp). The table buffer is a
// flat uint word array; these structs document field semantics and sizes.
struct SdfCompressedGpuHeader {
    uint magic;
    uint version;
    uint templateCount;
    uint instanceCount;
    uint lodCount;
    uint payloadWordCount;
    uint payloadOffsetWords;
    uint flags;
    vec4 errorBounds;
    vec4 reserved;
};

struct SdfCompressedGpuTemplate {
    uint kind;
    uint encoding; // 0 dense, 1 structural, 2 Fourier, 3 low-rank, 4 decoded dense
    uint payloadOffsetWords;
    uint payloadWordCount;
    uint lodOffset;
    uint lodCount;
    uint resolution;
    uint flags;
    vec4 errorBounds;
    vec4 evalInfo;
    vec4 extra;
    vec4 localBounds;
};

struct SdfCompressedGpuLod {
    uint level;
    uint kind;
    uint payloadOffsetWords;
    uint payloadWordCount;
    float maxSdfError;
    float rmsSdfError;
    float surfaceErrorEstimate;
    float gpuEvalCost;
};

struct SdfCompressedGpuInstance {
    uint templateId;
    uint lodLevel;
    int brushIndex;
    int textureType;
    vec4 position;
    vec4 scale;
    vec4 rotation; // w, x, y, z
    vec4 materialData;
    vec4 hsv;
};

const int SC_HEADER_WORDS = 16;
const int SC_TEMPLATE_WORDS = 24;
const int SC_LOD_WORDS = 8;
const int SC_INSTANCE_WORDS = 24;
const uint SC_ENCODING_DENSE = 0u;
const uint SC_ENCODING_STRUCTURAL = 1u;
const uint SC_ENCODING_FOURIER = 2u;
const uint SC_ENCODING_LOWRANK = 3u;
const uint SC_ENCODING_DECODED_DENSE = 4u;

#endif // SDF_COMPRESSION_GPU_GLSL
