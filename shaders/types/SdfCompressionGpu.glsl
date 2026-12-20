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
    uint encoding; // SdfCompressedGpuEncoding 0..12
    uint payloadOffsetWords;
    uint payloadWordCount;
    uint lodOffset;
    uint lodCount;
    uint resolution;
    uint flags; // bit0 = Morton dense order, bit1 = predecoded dense
    vec4 errorBounds;
    vec4 evalInfo;
    vec4 extra;       // xyz = localMax, w = reserved
    vec4 localBounds; // xyz = localMin, w = reserved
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
    vec4 position;     // xyz world min, w = sourceNode
    vec4 scale;        // xyz edge lengths, w = hasMaterialOverride
    vec4 rotation;     // w,x,y,z normalized quaternion
    vec4 materialData; // data.xy, shapeScale.xy
    vec4 hsv;          // rgb, w = shapeScale.z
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
const uint SC_ENCODING_WAVELET = 5u;
const uint SC_ENCODING_PROGRESSIVE = 6u;
const uint SC_ENCODING_ORIGINAL_TREE = 7u;
const uint SC_ENCODING_LORENZO = 8u;
const uint SC_ENCODING_BLOCK_FLOAT = 9u;
const uint SC_ENCODING_ADAPTIVE_QUANT = 10u;
const uint SC_ENCODING_COMPACT_STRUCTURAL = 11u;
const uint SC_ENCODING_PREDECODED_DENSE = 12u;
const uint SC_TEMPLATE_FLAG_MORTON = 1u;
const uint SC_TEMPLATE_FLAG_PREDECODED = 2u;

#endif // SDF_COMPRESSION_GPU_GLSL
