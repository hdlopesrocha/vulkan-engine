
#include "../ssbo/Material.glsl"
#include "../types/MaterialMappingNamed.glsl"
#include "../types/MaterialSurfaceNamed.glsl"
#include "../types/MaterialDisplacementNamed.glsl"
#include "../types/MaterialPatternNamed.glsl"
#include "../types/MaterialVideoBumpNamed.glsl"
#include "../ubo/SkyUniform.glsl"
#include "../ubo/UniformObject.glsl"
#include "../ssbo/WaterParams.glsl"
#include "../types/WaterParamsNamed.glsl"
#include "../ubo/WaterRenderUBO.glsl"
// UBO layout must match the CPU-side UniformObject (std140-like):
// mat4 viewProjection; vec4 viewPos; vec4 lightDir; vec4 lightColor;
// Canonical scene UBO (set=0 binding=0): the shared struct IS the block
// layout — no packed/named-view split.
layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};


layout(std430, set = 0, binding = 5) readonly buffer Materials {
    Material materials[];
};

#include "BrushMap.glsl"
// Scene-wide procedural material profile table (set 0 binding 45).
#include "../ssbo/SurfaceEffectStack.glsl"
#include "../ssbo/ProceduralMaterialTable.glsl"
// Procedural Texture Lab composition table (set 0 binding 46).
#include "../ssbo/ProceduralLabTable.glsl"


// Per-draw model matrices for indirect rendering
// Models SSBO removed — shaders use identity models

// Dedicated UBO for skysphere parameters. Bound separately so sky shaders
// can read a small, focused uniform block instead of the large scene UBO.
// The cloud block extends the same UBO (no new descriptor binding).
// Canonical sky/cloud block (set=0 binding=6): the shared struct IS the
// block layout — no packed/named-view split.
layout(std140, set = 0, binding = 6) uniform SkyUBOBlock {
    SkyUniform sky;
};

// Canonical water render block (set=0 binding=10): the shared struct IS the
// block layout — no packed/named-view split.
layout(std140, set = 0, binding = 10) uniform WaterRenderBlock {
    WaterRenderUBO waterRenderUBO;
};



layout(std430, set = 0, binding = 7) readonly buffer WaterParamsBlock {
    WaterParams waterParams[];
};

// waterParamsNamed() lives with WaterParamsNamed (src/core/types/WaterParamsNamed.glsl)
// so stages that cannot include this file can still decode the packed block.
