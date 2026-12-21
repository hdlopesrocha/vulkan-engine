#ifndef UNIFORM_OBJECT_GLSL
#define UNIFORM_OBJECT_GLSL

// Canonical scene UBO (std140, 2256 B). Single definition shared with the CPU:
// src/render/gpu/ubo/UniformObject.hpp — same names, fields and offsets.
// Offset table (verified against the C++ static_asserts):
//   viewProjection 0, invViewProjection 64, viewPosition 128,
//   lightElevation 140, lightDirection 144, cubemapCapture 156,
//   lightColor 160, triplanarThreshold 172, triplanarExponent 176,
//   normalMappingEnabled 180, shadowsEnabled 184, debugMode 188,
//   roughnessEnabled 192, ambientOcclusionEnabled 196, tessNearDist 200,
//   tessFarDist 204, tessellationFactor 208, tessellationEnabled 212,
//   nearPlane 216, farPlane 220, brushTextureIndex 224, brushMode 228,
//   brushPhase 232, brushHsv 240, raymarchScreenEps 252,
//   displacementEnabled 256, displacementAOEnabled 260,
//   displacementMaxBound 264, shadowSoftness 268,
//   shadowMaxDistance 272, shadowMaxSteps 276, reflectionsEnabled 280,
//   refractionsEnabled 284, diffuseGIEnabled 288, diffuseGISamples 292,
//   diffuseGIDistance 296, diffuseGIIntensity 300, diffuseGISteps 304,
//   raymarchLodPixels 308, raymarchLodFullDist 312, raymarchLodFarDist 316,
//   foliageTint 320, foliageTintStrength 332, lightCounts 336,
//   directionalLights 352, pointLights 544, mappingFlags 2080,
//   mappingSeedGridMin 2096, mappingSeedGridDim 2112, mappingSeedMeta 2128,
//   mappingChartGridMin 2144, mappingChartGridDim 2160, mappingChartMeta 2176,
//   mappingParams 2192, moonLight 2208, rayTransport 2256,
//   rayTransportParams 2272, surfaceRuntime 2288 (total 2304 B).
// Flags are uint (compare with == 0u / != 0u); debugMode is int.
const uint LIGHT_MAX_DIRECTIONAL = 4u;
const uint LIGHT_MAX_POINT = 32u;

struct DirectionalLightData {
    vec4 directionEnabled; // xyz FROM light toward scene, w enabled
    vec4 colorShadow;      // rgb colour*intensity, w castShadows
    vec4 params;           // x intensity, yzw reserved
};

struct PointLightData {
    vec4 positionRange;    // xyz world position, w range (0 = unlimited)
    vec4 colorShadow;      // rgb colour*intensity, w castShadows
    vec4 attenuation;      // x constant, y linear, z quadratic, w enabled
};

struct UniformObject {
    mat4 viewProjection;        // offset   0
    mat4 invViewProjection;     // offset  64
    vec3 viewPosition;          // offset 128
    float lightElevation;       // offset 140  lightDirection.y
    vec3 lightDirection;        // offset 144  FROM the light source toward the scene
    uint cubemapCapture;        // offset 156
    vec3 lightColor;            // offset 160
    float triplanarThreshold;   // offset 172
    float triplanarExponent;    // offset 176
    uint normalMappingEnabled;  // offset 180
    uint shadowsEnabled;        // offset 184
    int debugMode;              // offset 188
    uint roughnessEnabled;      // offset 192
    uint ambientOcclusionEnabled; // offset 196
    float tessNearDist;         // offset 200
    float tessFarDist;          // offset 204
    float tessellationFactor;   // offset 208
    uint tessellationEnabled;   // offset 212
    float nearPlane;            // offset 216
    float farPlane;             // offset 220
    uint brushTextureIndex;     // offset 224
    uint brushMode;             // offset 228
    float brushPhase;           // offset 232
    vec3 brushHsv;              // offset 240
    float raymarchScreenEps;    // offset 252  octree raymarch SS hit tolerance (px, 0 = off)
    uint displacementEnabled;      // offset 256  master gate for the new path
    uint displacementAOEnabled;    // offset 260  SDF ambient occlusion
    float displacementMaxBound;    // offset 264  max |h| over uploaded materials
    float shadowSoftness;          // offset 268  0 = hard, else penumbra k
    float shadowMaxDistance;       // offset 272  0 = far plane
    uint shadowMaxSteps;           // offset 276  shadow-ray step budget
    // Global secondary-ray gates (see the C++ twin for the full contract).
    uint reflectionsEnabled;       // offset 280  1 = water mirror + solid env reflection
    uint refractionsEnabled;       // offset 284  1 = water Snell/bed lobe
    uint diffuseGIEnabled;         // offset 288  1 = trace diffuse bounce rays
    uint diffuseGISamples;         // offset 292  hemisphere rays per pixel (1..16)
    float diffuseGIDistance;       // offset 296  max bounce-ray length (m)
    float diffuseGIIntensity;      // offset 300  bounce light multiplier
    uint diffuseGISteps;           // offset 304  trace steps per bounce ray (8..128)
    // Octree raymarch LOD: screen-space cell target in pixels and the primary
    // step-budget ramp distances (see the C++ twin).
    float raymarchLodPixels;       // offset 308  LOD cell target (px, <= 0 = shader default)
    float raymarchLodFullDist;     // offset 312  full primary budget (m)
    float raymarchLodFarDist;      // offset 316  half budget floor (m)
    // Seasonal foliage tint (src/world/weather/Foliage.glsl).
    vec3 foliageTint;              // offset 320  target seasonal colour
    float foliageTintStrength;     // offset 332  0 = authored vegetation colour
    // Scene-owned lighting (packed from the rendered scene's LightCollection).
    uvec4 lightCounts;             // offset 336  x directional, y point
    DirectionalLightData directionalLights[LIGHT_MAX_DIRECTIONAL]; // offset 352
    PointLightData pointLights[LIGHT_MAX_POINT];                   // offset 544
    // Per-material surface texture mapping tables.
    uvec4 mappingFlags;        // offset 2080 x=reserved, y=statsEnabled, z=seedCount, w=chartCount
    vec4 mappingSeedGridMin;   // offset 2096 xyz=min, w=cellSize
    uvec4 mappingSeedGridDim;  // offset 2112 x=gridWordOffset, yzw=dim
    uvec4 mappingSeedMeta;     // offset 2128 x=seedDataWordOffset, y=maxConnections, z=steps, w=curvatureAware
    vec4 mappingChartGridMin;  // offset 2144 xyz=min, w=cellSize
    uvec4 mappingChartGridDim; // offset 2160 x=gridWordOffset, yzw=dim
    uvec4 mappingChartMeta;    // offset 2176 x=chartHeaderWordOffset
    vec4 mappingParams;        // offset 2192 x=seedBlend, y=overlapBlend, z=invIters, w=invTol
    // Dedicated derived Moonlight directional record (offsets unchanged above).
    // directionEnabled.xyz = FROM Moon toward scene, colorShadow.rgb = final
    // linear lunar radiance, colorShadow.w = castShadows, params.x = intensity,
    // params.y = lunar shadow softness, params.zw reserved.
    DirectionalLightData moonLight; // offset 2208
    // Unified ray transport runtime A/B controls (appended; earlier offsets
    // unchanged). x = flags (1 unified traversal, 2 adaptive medium, 4 interval
    // merging, 8 contribution termination), y = medium segment budget [2,16].
    uvec4 rayTransport;             // offset 2256
    vec4 rayTransportParams;        // offset 2272 x = contribution epsilon [0,0.05]
    uvec4 surfaceRuntime;           // offset 2288 x = geometric Surface Effects enabled
};

#endif // UNIFORM_OBJECT_GLSL
