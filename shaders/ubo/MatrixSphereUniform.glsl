#ifndef MATRIX_SPHERE_UNIFORM_GLSL
#define MATRIX_SPHERE_UNIFORM_GLSL

// Canonical Matrix Digital Rain Sphere frame block (std140, 672 B). Single
// definition shared with src/render/gpu/ubo/MatrixSphereUniform.hpp.
struct MatrixSphereUniform {
    mat4 viewProjection;          // offset   0
    mat4 invViewProjection;       // offset  64
    vec4 cameraPosTime;           // offset 128  xyz camera, w animation time
    vec4 viewportSize;            // offset 144  xy pixels, zw inverse pixels
    vec4 sphereCenterRadius;      // offset 160  xyz centre, w radius
    vec4 sphereBaseParams;        // offset 176  rgb shell colour, w transparency
    vec4 emissionParams;          // offset 192  rgb emission colour, w intensity
    vec4 internalParams;          // offset 208  x internal light, y rim, z local light, w rain brightness
    vec4 rainParams;              // offset 224  x trail, y glyph size, z chars/stream, w stream count
    vec4 shadowParams0;           // offset 240  x enabled, y intensity, z softness, w bias
    vec4 shadowParams1;           // offset 256  x opacity, y distance, z receiver strength, w on shell
    vec4 shadowFlags;             // offset 272  x between symbols, y shadow far, z resolution, w reserved
    mat4 faceViewProjection[6];   // offset 288  cube face view-projections
};

#endif // MATRIX_SPHERE_UNIFORM_GLSL
