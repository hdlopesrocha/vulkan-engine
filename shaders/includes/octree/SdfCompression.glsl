#ifndef OCTREE_SDF_COMPRESSION_GLSL
#define OCTREE_SDF_COMPRESSION_GLSL

// GPU evaluation of compressed geometry templates and spatial instances.
// Mirrors the CPU semantics in src/geometry/octree/compression/: local
// normalized SDF values are transformed into world units by the conservative
// minimum instance scale and safe stepping subtracts the declared error bound.
#include "../../types/SdfCompressionGpu.glsl"
#include "../../ssbo/SdfCompressionTable.glsl"

uint scWord(uint wordIndex) { return scWords[wordIndex]; }

float scFloatWord(uint wordIndex) {
    return uintBitsToFloat(scWords[wordIndex]);
}

vec4 scVec4At(uint wordIndex) {
    return vec4(scFloatWord(wordIndex), scFloatWord(wordIndex + 1u),
                scFloatWord(wordIndex + 2u), scFloatWord(wordIndex + 3u));
}

SdfCompressedGpuHeader scReadHeader() {
    SdfCompressedGpuHeader h;
    h.magic = scWord(0u); h.version = scWord(1u);
    h.templateCount = scWord(2u); h.instanceCount = scWord(3u);
    h.lodCount = scWord(4u); h.payloadWordCount = scWord(5u);
    h.payloadOffsetWords = scWord(6u); h.flags = scWord(7u);
    h.errorBounds = scVec4At(8u);
    h.reserved = scVec4At(12u);
    return h;
}

SdfCompressedGpuTemplate scReadTemplate(uint templateId) {
    SdfCompressedGpuTemplate t;
    const uint base = uint(SC_HEADER_WORDS) + templateId * uint(SC_TEMPLATE_WORDS);
    t.kind = scWord(base); t.encoding = scWord(base + 1u);
    t.payloadOffsetWords = scWord(base + 2u);
    t.payloadWordCount = scWord(base + 3u);
    t.lodOffset = scWord(base + 4u); t.lodCount = scWord(base + 5u);
    t.resolution = scWord(base + 6u); t.flags = scWord(base + 7u);
    t.errorBounds = scVec4At(base + 8u);
    t.evalInfo = scVec4At(base + 12u);
    t.extra = scVec4At(base + 16u);
    t.localBounds = scVec4At(base + 20u);
    return t;
}

SdfCompressedGpuInstance scReadInstance(uint instanceId) {
    SdfCompressedGpuInstance inst;
    const SdfCompressedGpuHeader h = scReadHeader();
    const uint base = uint(SC_HEADER_WORDS) +
        h.templateCount * uint(SC_TEMPLATE_WORDS) +
        instanceId * uint(SC_INSTANCE_WORDS);
    inst.templateId = scWord(base); inst.lodLevel = scWord(base + 1u);
    inst.brushIndex = int(scWord(base + 2u));
    inst.textureType = int(scWord(base + 3u));
    inst.position = scVec4At(base + 4u);
    inst.scale = scVec4At(base + 8u);
    inst.rotation = scVec4At(base + 12u);
    inst.materialData = scVec4At(base + 16u);
    inst.hsv = scVec4At(base + 20u);
    return inst;
}

uint scPayloadWord(uint templateId, uint localIndex) {
    const SdfCompressedGpuHeader h = scReadHeader();
    const uint headerWords = h.payloadOffsetWords;
    const uint base = uint(SC_HEADER_WORDS) +
        h.templateCount * uint(SC_TEMPLATE_WORDS) +
        h.instanceCount * uint(SC_INSTANCE_WORDS) +
        h.lodCount * uint(SC_LOD_WORDS);
    const SdfCompressedGpuTemplate t = scReadTemplate(templateId);
    return scWords[base + t.payloadOffsetWords + localIndex];
}

float scPayloadFloat(uint templateId, uint localIndex) {
    return uintBitsToFloat(scPayloadWord(templateId, localIndex));
}

bool scFinite(float v) { return !(isnan(v) || isinf(v)); }

float scDenseAt(SdfCompressedGpuTemplate t, uint templateId, vec3 local) {
    if (t.resolution < 2u) return 1.0e30;
    const int n = int(t.resolution);
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * float(n - 1);
    const ivec3 i0 = clamp(ivec3(floor(c)), ivec3(0), ivec3(n - 1));
    const ivec3 i1 = min(i0 + ivec3(1), ivec3(n - 1));
    const vec3 f = c - vec3(i0);
    const float wx[2] = float[2](1.0 - f.x, f.x);
    const float wy[2] = float[2](1.0 - f.y, f.y);
    const float wz[2] = float[2](1.0 - f.z, f.z);
    float acc = 0.0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const ivec3 q = ivec3(i == 0 ? i0.x : i1.x,
                                      j == 0 ? i0.y : i1.y,
                                      k == 0 ? i0.z : i1.z);
                const uint idx = uint((q.z * n + q.y) * n + q.x);
                acc += wx[i] * wy[j] * wz[k] * scPayloadFloat(templateId, idx);
            }
    return acc;
}

float scEvaluateFourier(SdfCompressedGpuTemplate t, uint templateId, vec3 local) {
    const int n = int(t.resolution);
    if (n < 2) return 1.0e30;
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * float(n - 1) + vec3(0.5);
    float acc = 0.0;
    const uint terms = t.payloadWordCount / 2u;
    for (uint i = 0u; i < terms; ++i) {
        const uint freq = scPayloadWord(templateId, i * 2u);
        const float coeff = scPayloadFloat(templateId, i * 2u + 1u);
        const int kx = int(freq & 63u);
        const int ky = int((freq >> 6u) & 63u);
        const int kz = int((freq >> 12u) & 63u);
        if (kx >= n || ky >= n || kz >= n) continue;
        const float ax = kx == 0 ? sqrt(1.0 / float(n)) : sqrt(2.0 / float(n));
        const float ay = ky == 0 ? sqrt(1.0 / float(n)) : sqrt(2.0 / float(n));
        const float az = kz == 0 ? sqrt(1.0 / float(n)) : sqrt(2.0 / float(n));
        const float bx = cos(3.14159265358979323846 * float(kx) * c.x / float(n));
        const float by = cos(3.14159265358979323846 * float(ky) * c.y / float(n));
        const float bz = cos(3.14159265358979323846 * float(kz) * c.z / float(n));
        acc += ax * ay * az * coeff * bx * by * bz;
    }
    return acc;
}

float scEvaluateLowRank(SdfCompressedGpuTemplate t, uint templateId, vec3 local) {
    const uint rank = scPayloadWord(templateId, 0u);
    const uint rows = scPayloadWord(templateId, 1u);
    const uint cols = scPayloadWord(templateId, 2u);
    if (rank == 0u || rows < 2u) return 1.0e30;
    const uint leftBase = 3u;
    const uint rightBase = leftBase + rows * rank;
    const float n = float(rows);
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * (n - 1.0);
    const ivec3 i0 = clamp(ivec3(floor(c)), ivec3(0), ivec3(int(rows) - 1));
    const ivec3 i1 = min(i0 + ivec3(1), ivec3(int(rows) - 1));
    const vec3 f = c - vec3(i0);
    const float wx[2] = float[2](1.0 - f.x, f.x);
    const float wy[2] = float[2](1.0 - f.y, f.y);
    const float wz[2] = float[2](1.0 - f.z, f.z);
    float acc = 0.0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const uint row = uint(i == 0 ? i0.x : i1.x);
                const uint col = uint((j == 0 ? i0.y : i1.y) * int(rows) +
                                      (k == 0 ? i0.z : i1.z));
                float value = 0.0;
                for (uint r = 0u; r < rank; ++r) {
                    const float lv = scPayloadFloat(templateId, leftBase + row * rank + r);
                    const float rv = scPayloadFloat(templateId, rightBase + r * cols + col);
                    value += lv * rv;
                }
                acc += wx[i] * wy[j] * wz[k] * value;
            }
    return acc;
}

float scEvaluateStructural(uint templateId, vec3 local, out float outLipschitz) {
    outLipschitz = 1.0;
    uint id = templateId;
    vec3 p = clamp(local, vec3(0.0), vec3(1.0));
    const uint maxDepth = 16u;
    for (uint depth = 0u; depth < maxDepth; ++depth) {
        const SdfCompressedGpuTemplate t = scReadTemplate(id);
        if (t.encoding != SC_ENCODING_STRUCTURAL) return 1.0e30;
        const int slot = (p.x >= 0.5 ? 4 : 0) + (p.y >= 0.5 ? 2 : 0) +
                         (p.z >= 0.5 ? 1 : 0);
        const int child = int(scPayloadWord(id, 8u + uint(slot)));
        if (child >= 0) {
            p = clamp(p * 2.0 - vec3((slot & 4) != 0 ? 1.0 : 0.0,
                                     (slot & 2) != 0 ? 1.0 : 0.0,
                                     (slot & 1) != 0 ? 1.0 : 0.0), vec3(0.0), vec3(1.0));
            id = uint(child);
            continue;
        }
        const float s0 = scPayloadFloat(id, 0u), s1 = scPayloadFloat(id, 1u);
        const float s2 = scPayloadFloat(id, 2u), s3 = scPayloadFloat(id, 3u);
        const float s4 = scPayloadFloat(id, 4u), s5 = scPayloadFloat(id, 5u);
        const float s6 = scPayloadFloat(id, 6u), s7 = scPayloadFloat(id, 7u);
        const float x = p.x, y = p.y, z = p.z;
        const float x0 = 1.0 - x, y0 = 1.0 - y, z0 = 1.0 - z;
        return s0 * x0 * y0 * z0 + s1 * x0 * y0 * z +
               s2 * x0 * y * z0 + s3 * x0 * y * z +
               s4 * x * y0 * z0 + s5 * x * y0 * z +
               s6 * x * y * z0 + s7 * x * y * z;
    }
    return 1.0e30;
}

float scEvaluateTemplate(uint templateId, vec3 local) {
    const SdfCompressedGpuHeader h = scReadHeader();
    if (templateId >= h.templateCount) return 1.0e30;
    const SdfCompressedGpuTemplate t = scReadTemplate(templateId);
    if (t.encoding == SC_ENCODING_DENSE || t.encoding == SC_ENCODING_DECODED_DENSE)
        return scDenseAt(t, templateId, local);
    if (t.encoding == SC_ENCODING_FOURIER)
        return scEvaluateFourier(t, templateId, local);
    if (t.encoding == SC_ENCODING_LOWRANK)
        return scEvaluateLowRank(t, templateId, local);
    if (t.encoding == SC_ENCODING_STRUCTURAL) {
        float lip = 1.0;
        return scEvaluateStructural(templateId, local, lip);
    }
    return 1.0e30;
}

vec3 scRotateByQuat(vec4 qwxyz, vec3 v) {
    const vec3 q = qwxyz.yzw;
    const vec3 t = 2.0 * cross(q, v);
    return v + qwxyz.x * t + cross(q, t);
}

vec3 scWorldToLocal(SdfCompressedGpuInstance inst, vec3 world) {
    const vec4 q = vec4(inst.rotation.x, -inst.rotation.y,
                        -inst.rotation.z, -inst.rotation.w);
    const vec3 rotated = scRotateByQuat(q, world - inst.position.xyz);
    return rotated / max(abs(inst.scale.xyz), vec3(1.0e-6));
}

vec3 scLocalToWorld(SdfCompressedGpuInstance inst, vec3 local) {
    return inst.position.xyz + scRotateByQuat(inst.rotation, local * inst.scale.xyz);
}

float scConservativeWorldDistance(SdfCompressedGpuInstance inst,
                                  float localDistance) {
    const vec3 s = abs(inst.scale.xyz);
    return localDistance * max(min(s.x, min(s.y, s.z)), 1.0e-6);
}

vec3 scWorldNormalFromLocal(SdfCompressedGpuInstance inst, vec3 localNormal) {
    const vec3 s = max(abs(inst.scale.xyz), vec3(1.0e-6));
    const vec3 n = scRotateByQuat(inst.rotation, localNormal / s);
    const float len = length(n);
    return len > 1.0e-8 ? n / len : vec3(0.0, 1.0, 0.0);
}

float scEvaluateInstance(uint instanceId, vec3 world) {
    const SdfCompressedGpuHeader h = scReadHeader();
    if (instanceId >= h.instanceCount) return 1.0e30;
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    const vec3 local = scWorldToLocal(inst, world);
    if (any(lessThan(local, vec3(-1.0e-4))) || any(greaterThan(local, vec3(1.0001))))
        return 1.0e30;
    const float value = scEvaluateTemplate(inst.templateId, clamp(local, vec3(0.0), vec3(1.0)));
    if (!scFinite(value)) return 1.0e30;
    return scConservativeWorldDistance(inst, value);
}

// Conservative stepping for a reconstructed approximate field: if |f - f_exact|
// <= errorBound and f is L-Lipschitz, the zero set cannot lie closer than
// (|f| - errorBound) / L along the ray while the sign is unchanged.
float scConservativeStep(float approximateDistance, float errorBound,
                         float lipschitzBound) {
    return max(0.0, abs(approximateDistance) - max(errorBound, 0.0)) /
           max(lipschitzBound, 1.0e-4);
}

#endif // OCTREE_SDF_COMPRESSION_GLSL
