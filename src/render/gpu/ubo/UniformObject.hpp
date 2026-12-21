#pragma once
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/render/gpu/ubo/DirectionalLightUniform.hpp"
#include "src/render/gpu/ubo/PointLightUniform.hpp"

// Canonical scene UBO (std140, 2256 B). Single definition shared with the GLSL
// twin shaders/ubo/UniformObject.glsl — same names, fields and offsets;
// uploaded verbatim (memcpy) by MyApp/ImpostorCapture.
// Matrices and position/light/colour vectors keep their conceptual grouping;
// independent scalars and flags are individual fields. Flags are uint32
// (GLSL bool is not a host-shareable block type).
// Member alignment is pinned with alignas to the std140 vector rules
// (vec3/vec4/mat4 -> 16) so the layout never depends on glm packing.
//
// Directional shadows are evaluated by SDF raymarching in the octree path;
// there are no per-cascade light-space matrices or shadow-map parameters in
// this block anymore.
struct alignas(16) UniformObject {
    glm::mat4 viewProjection{1.0f};      // offset   0
    glm::mat4 invViewProjection{1.0f};   // offset  64  inverse of viewProjection (camera-constant)

    alignas(16) glm::vec3 viewPosition{0.0f}; // offset 128  camera world position
    float lightElevation = 0.0f;         // offset 140  lightDirection.y (cheap shader sign test)
    alignas(16) glm::vec3 lightDirection{0.0f}; // offset 144  FROM the light source toward the scene
    uint32_t cubemapCapture = 0u;        // offset 156  1 = cubemap capture pass
    alignas(16) glm::vec3 lightColor{0.0f}; // offset 160  directional light colour
    float triplanarThreshold = 0.0f;     // offset 172
    float triplanarExponent = 0.0f;      // offset 176
    uint32_t normalMappingEnabled = 0u;  // offset 180
    uint32_t shadowsEnabled = 0u;        // offset 184  global shadow toggle
    int32_t debugMode = 0;               // offset 188  see includes/DebugModes.glsl
    uint32_t roughnessEnabled = 0u;      // offset 192
    uint32_t ambientOcclusionEnabled = 0u; // offset 196
    float tessNearDist = 0.0f;           // offset 200
    float tessFarDist = 0.0f;            // offset 204
    float tessellationFactor = 0.0f;     // offset 208
    uint32_t tessellationEnabled = 0u;   // offset 212
    float nearPlane = 0.0f;              // offset 216
    float farPlane = 0.0f;               // offset 220
    uint32_t brushTextureIndex = 0u;     // offset 224  selected brush material index
    uint32_t brushMode = 0u;             // offset 228  0 = overlay, 1 = remove, 2 = PAINT
    float brushPhase = 0.0f;             // offset 232  brush animation phase (s)
    alignas(16) glm::vec3 brushHsv{0.0f, 0.5f, 0.5f}; // offset 240
    // Screen-space octree raymarch hit tolerance in pixels (0 = off).
    float raymarchScreenEps = 0.0f;      // offset 252
    // True raymarched displacement master switches. The material-level
    // strength/amplitude still gates each material; these only let the
    // renderer A/B the new path and its SDF ambient occlusion.
    uint32_t displacementEnabled = 0u;       // offset 256
    uint32_t displacementAOEnabled = 0u;     // offset 260
    // Largest |displacement| among the uploaded materials (world units). The
    // raymarch expands each layer's conservative surface AABB by this bound
    // instead of falling back to the whole root cube.
    float displacementMaxBound = 0.0f;       // offset 264
    // SDF shadow raymarch controls (octree path). The shadow ray is locked to
    // the primary hit's effective LOD; these only bound cost and penumbra.
    float shadowSoftness = 0.0f;          // offset 268  0 = hard, k in min(v, k*d/t)
    float shadowMaxDistance = 0.0f;       // offset 272  0 = far plane / scene default
    uint32_t shadowMaxSteps = 256u;       // offset 276  early-out budget (<= shader cap)
    // Global secondary-ray gates. Shadows are controlled by shadowsEnabled
    // above (SolidSurface.solidShadowTrace / water surface shadow). These
    // master switches suppress the matching ray-marched effect entirely:
    //   reflectionsEnabled: water mirror lobe + solid environment reflection
    //   refractionsEnabled: water Snell/bed lobe
    uint32_t reflectionsEnabled = 1u;     // offset 280  1 = trace/mix reflections
    uint32_t refractionsEnabled = 1u;     // offset 284  1 = trace water refraction
    // One-bounce diffuse GI (light bounced from other surfaces), evaluated by
    // tracing cosine-weighted hemisphere rays through the same octree. The
    // secondary hit is shaded cheaply (albedo x sun/ambient, no shadow ray) so
    // a GI ray never recurses. samples is clamped 1..16 and steps 8..128 in
    // the shader. `steps` is a UBO value (not a shader constant) on purpose:
    // the driver must keep the trace loop dynamic instead of unrolling the
    // nested samples x steps body into the already-large octree fragment.
    uint32_t diffuseGIEnabled = 0u;       // offset 288  1 = trace bounce rays
    uint32_t diffuseGISamples = 4u;       // offset 292  hemisphere rays per pixel
    float diffuseGIDistance = 128.0f;     // offset 296  max bounce-ray length (m)
    float diffuseGIIntensity = 1.0f;      // offset 300  bounce light multiplier
    uint32_t diffuseGISteps = 48u;        // offset 304  steps per bounce ray
    // Distance-adaptive octree raymarch LOD (see RaymarchWidget's terrain
    // section). `raymarchLodPixels` is the screen-space cell target: the march
    // stops descending into children once a cell covers at most that many
    // pixels, so it is the distance at which LOD coarsening starts (8 px
    // default; <= 0 keeps the shader default). The two distances shape the
    // per-root primary step-budget ramp: roots entered before `LodFullDist`
    // keep the full budget, roots entered past `LodFarDist` get the half
    // budget floor, linear in between (300 m / 3000 m default; an invalid
    // pair falls back to the shader constants).
    float raymarchLodPixels = 8.0f;       // offset 308  LOD cell target (px)
    float raymarchLodFullDist = 300.0f;   // offset 312  full primary budget (m)
    float raymarchLodFarDist = 3000.0f;   // offset 316  half budget floor (m)
    // Seasonal foliage tint (src/world/weather/). Applied by the shared Foliage.glsl to
    // grass blades, grass/foliage material-kind surfaces and tree impostors.
    // The target colour replaces the albedo hue by `strength`; 0 leaves the
    // authored vegetation colour untouched.
    alignas(16) glm::vec3 foliageTint{1.0f}; // offset 320
    float foliageTintStrength = 0.0f;        // offset 332
    // Scene-owned lighting packed from the rendered scene's LightCollection.
    // x = directional count (<= kMaxDirectionalLights),
    // y = point count (<= kMaxPointLights), zw reserved.
    // The first enabled directional also fills lightDirection/lightColor above
    // for every legacy single-sun consumer (sky, raster, water, GI).
    alignas(16) glm::uvec4 lightCounts{0u, 0u, 0u, 0u}; // offset 336
    alignas(16) DirectionalLightUniform
        directionalLights[kMaxDirectionalLights]{}; // offset 352
    alignas(16) PointLightUniform
        pointLights[kMaxPointLights]{}; // offset 544
    // Per-material surface texture mapping tables (appended after the
    // lighting block; all earlier offsets are unchanged).
    alignas(16) glm::uvec4 mappingFlags{0u};      // offset 2080 x=reserved, y=stats, z=seedCount, w=chartCount
    alignas(16) glm::vec4 mappingSeedGridMin{0.0f}; // offset 2096 xyz=min, w=cellSize
    alignas(16) glm::uvec4 mappingSeedGridDim{0u};  // offset 2112 x=gridWordOffset, yzw=dim
    alignas(16) glm::uvec4 mappingSeedMeta{0u};     // offset 2128 x=seedDataWordOffset, y=maxConnections, z=steps, w=curvatureAware
    alignas(16) glm::vec4 mappingChartGridMin{0.0f}; // offset 2144 xyz=min, w=cellSize
    alignas(16) glm::uvec4 mappingChartGridDim{0u};  // offset 2160 x=gridWordOffset, yzw=dim
    alignas(16) glm::uvec4 mappingChartMeta{0u};     // offset 2176 x=chartHeaderWordOffset
    alignas(16) glm::vec4 mappingParams{0.0f};       // offset 2192 x=seedBlend, y=overlapBlend, z=invIters, w=invTol
    // Appended after all existing fields so offsets above are unchanged.
    // Directional lunar light derived once per frame from the active scene's
    // MoonRuntime: directionEnabled.xyz follows the existing light convention
    // (FROM the Moon toward the scene), colorShadow.rgb is the final linear
    // lunar radiance, colorShadow.w = castShadows, params.x = intensity,
    // params.y = lunar shadow softness override, params.zw reserved.
    alignas(16) DirectionalLightUniform moonLight{}; // offset 2208
    // Unified ray transport runtime A/B controls (appended; earlier offsets
    // unchanged). rayTransport.x = bit flags (1 unified traversal, 2 adaptive
    // medium, 4 interval merging, 8 contribution termination), .y = bounded
    // medium segment budget [2,16], .zw reserved. rayTransportParams.x =
    // contribution epsilon clamped [0,0.05].
    alignas(16) glm::uvec4 rayTransport{0u, 8u, 0u, 0u}; // offset 2256
    alignas(16) glm::vec4 rayTransportParams{0.0f};      // offset 2272
    // Unified procedural surface runtime controls (appended; earlier offsets
    // unchanged). x = geometric Surface Effects enabled, y = reserved runtime
    // flags, z/w reserved.
    alignas(16) glm::uvec4 surfaceRuntime{1u, 0u, 0u, 0u}; // offset 2288
};
static_assert(sizeof(UniformObject) == 2304,
              "UniformObject must be 2304 bytes (std140)");
static_assert(offsetof(UniformObject, viewProjection) == 0, "viewProjection offset");
static_assert(offsetof(UniformObject, invViewProjection) == 64, "invViewProjection offset");
static_assert(offsetof(UniformObject, viewPosition) == 128, "viewPosition offset");
static_assert(offsetof(UniformObject, lightElevation) == 140, "lightElevation offset");
static_assert(offsetof(UniformObject, lightDirection) == 144, "lightDirection offset");
static_assert(offsetof(UniformObject, cubemapCapture) == 156, "cubemapCapture offset");
static_assert(offsetof(UniformObject, lightColor) == 160, "lightColor offset");
static_assert(offsetof(UniformObject, triplanarThreshold) == 172, "triplanarThreshold offset");
static_assert(offsetof(UniformObject, triplanarExponent) == 176, "triplanarExponent offset");
static_assert(offsetof(UniformObject, normalMappingEnabled) == 180, "normalMappingEnabled offset");
static_assert(offsetof(UniformObject, shadowsEnabled) == 184, "shadowsEnabled offset");
static_assert(offsetof(UniformObject, debugMode) == 188, "debugMode offset");
static_assert(offsetof(UniformObject, roughnessEnabled) == 192, "roughnessEnabled offset");
static_assert(offsetof(UniformObject, ambientOcclusionEnabled) == 196, "ambientOcclusionEnabled offset");
static_assert(offsetof(UniformObject, tessNearDist) == 200, "tessNearDist offset");
static_assert(offsetof(UniformObject, tessFarDist) == 204, "tessFarDist offset");
static_assert(offsetof(UniformObject, tessellationFactor) == 208, "tessellationFactor offset");
static_assert(offsetof(UniformObject, tessellationEnabled) == 212, "tessellationEnabled offset");
static_assert(offsetof(UniformObject, nearPlane) == 216, "nearPlane offset");
static_assert(offsetof(UniformObject, farPlane) == 220, "farPlane offset");
static_assert(offsetof(UniformObject, brushTextureIndex) == 224, "brushTextureIndex offset");
static_assert(offsetof(UniformObject, brushMode) == 228, "brushMode offset");
static_assert(offsetof(UniformObject, brushPhase) == 232, "brushPhase offset");
static_assert(offsetof(UniformObject, brushHsv) == 240, "brushHsv offset");
static_assert(offsetof(UniformObject, raymarchScreenEps) == 252, "raymarchScreenEps offset");
static_assert(offsetof(UniformObject, displacementEnabled) == 256, "displacementEnabled offset");
static_assert(offsetof(UniformObject, displacementAOEnabled) == 260, "displacementAOEnabled offset");
static_assert(offsetof(UniformObject, displacementMaxBound) == 264, "displacementMaxBound offset");
static_assert(offsetof(UniformObject, shadowSoftness) == 268, "shadowSoftness offset");
static_assert(offsetof(UniformObject, shadowMaxDistance) == 272, "shadowMaxDistance offset");
static_assert(offsetof(UniformObject, shadowMaxSteps) == 276, "shadowMaxSteps offset");
static_assert(offsetof(UniformObject, reflectionsEnabled) == 280, "reflectionsEnabled offset");
static_assert(offsetof(UniformObject, refractionsEnabled) == 284, "refractionsEnabled offset");
static_assert(offsetof(UniformObject, diffuseGIEnabled) == 288, "diffuseGIEnabled offset");
static_assert(offsetof(UniformObject, diffuseGISamples) == 292, "diffuseGISamples offset");
static_assert(offsetof(UniformObject, diffuseGIDistance) == 296, "diffuseGIDistance offset");
static_assert(offsetof(UniformObject, diffuseGIIntensity) == 300, "diffuseGIIntensity offset");
static_assert(offsetof(UniformObject, diffuseGISteps) == 304, "diffuseGISteps offset");
static_assert(offsetof(UniformObject, raymarchLodPixels) == 308, "raymarchLodPixels offset");
static_assert(offsetof(UniformObject, raymarchLodFullDist) == 312, "raymarchLodFullDist offset");
static_assert(offsetof(UniformObject, raymarchLodFarDist) == 316, "raymarchLodFarDist offset");
static_assert(offsetof(UniformObject, foliageTint) == 320, "foliageTint offset");
static_assert(offsetof(UniformObject, foliageTintStrength) == 332, "foliageTintStrength offset");
static_assert(offsetof(UniformObject, lightCounts) == 336, "lightCounts offset");
static_assert(offsetof(UniformObject, directionalLights) == 352,
              "directionalLights offset");
static_assert(offsetof(UniformObject, pointLights) == 544,
              "pointLights offset");
static_assert(offsetof(UniformObject, mappingFlags) == 2080, "mappingFlags offset");
static_assert(offsetof(UniformObject, mappingSeedGridMin) == 2096, "mappingSeedGridMin offset");
static_assert(offsetof(UniformObject, mappingSeedGridDim) == 2112, "mappingSeedGridDim offset");
static_assert(offsetof(UniformObject, mappingSeedMeta) == 2128, "mappingSeedMeta offset");
static_assert(offsetof(UniformObject, mappingChartGridMin) == 2144, "mappingChartGridMin offset");
static_assert(offsetof(UniformObject, mappingChartGridDim) == 2160, "mappingChartGridDim offset");
static_assert(offsetof(UniformObject, mappingChartMeta) == 2176, "mappingChartMeta offset");
static_assert(offsetof(UniformObject, mappingParams) == 2192, "mappingParams offset");
static_assert(offsetof(UniformObject, moonLight) == 2208, "moonLight offset");
static_assert(offsetof(UniformObject, rayTransport) == 2256, "rayTransport offset");
static_assert(offsetof(UniformObject, rayTransportParams) == 2272, "rayTransportParams offset");
static_assert(offsetof(UniformObject, surfaceRuntime) == 2288, "surfaceRuntime offset");
