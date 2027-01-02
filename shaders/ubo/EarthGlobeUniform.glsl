#ifndef EARTH_GLOBE_UNIFORM_GLSL
#define EARTH_GLOBE_UNIFORM_GLSL

// Canonical persistent global Earth representation frame block (std140,
// 432 B). Single definition shared with
// src/render/gpu/ubo/EarthGlobeUniform.hpp.
struct EarthGlobeUniform {
    mat4 viewProjection;       // offset   0
    mat4 invViewProjection;    // offset  64
    vec4 cameraPosTime;        // offset 128  xyz camera, w time seconds
    vec4 viewportSize;         // offset 144  xy pixels, zw inverse pixels
    vec4 planetCenterRadius;   // offset 160  xyz centre (local), w R_earth
    vec4 reliefParams;         // offset 176  x maxRelief, y seaLevel, z mapWidth, w mapHeight
    vec4 sunDirectionIntensity;// offset 192  xyz unit direction toward sun, w intensity
    vec4 sunColor;             // offset 208  rgb colour, w ambient strength
    vec4 orientation;          // offset 224  planet-fixed -> local quaternion (x, y, z, w)
    vec4 renderParams;         // offset 240  x enabled, y max steps, z debug, w refined terrain sphere count
    vec4 cameraForwardTanY;    // offset 256  xyz forward (local), w tan(verticalFov/2)
    vec4 cameraRightTanX;      // offset 272  xyz right (local), w tan(horizontalFov/2)
    vec4 cameraUp;             // offset 288  xyz up (local), w reserved
    // Active refined terrain spheres (xyz centre planet-fixed, w radius).
    // Global land fragments inside these spheres are suppressed so exact local
    // octree terrain owns the refined area; global ocean still renders there.
    vec4 refinedTerrainRegions[8]; // offset 304 .. 431 (432 B total)
};

#endif // EARTH_GLOBE_UNIFORM_GLSL
