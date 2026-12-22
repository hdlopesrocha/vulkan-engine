#ifndef OCTREE_SDF_COMPRESSION_GLSL
#define OCTREE_SDF_COMPRESSION_GLSL

// GPU evaluation of compressed geometry templates and spatial instances.
// Mirrors the CPU semantics in src/geometry/octree/compression/: local
// normalized SDF values are transformed into world units by the conservative
// minimum instance scale and safe stepping subtracts the declared error bound.
// All encodings (dense, structural, Fourier, low-rank, sparse wavelet, sparse
// progressive residual layers and exact original source trees) evaluate
// natively; payload offsets come from header.payloadOffsetWords.
#include "../../types/SdfCompressionGpu.glsl"
#include "../../ssbo/SdfCompressionTable.glsl"

const float SC_INF = 1.0e30;
const float SC_PI = 3.14159265358979323846;

uint scWord(uint wordIndex) { return scWords[wordIndex]; }

float scFloatWord(uint wordIndex) {
    return uintBitsToFloat(scWords[wordIndex]);
}

int scIntWord(uint wordIndex) {
    return int(scWords[wordIndex]);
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

// A valid header is the gate for every non-header access. The dummy buffer
// bound when compression is disabled is a zeroed 64-byte header so this read
// stays in bounds and fails the magic/version/active checks.
bool scHeaderValid() {
    const SdfCompressedGpuHeader h = scReadHeader();
    return h.magic == 0x53434750u && h.version >= 2u &&
           (h.flags & 1u) != 0u && floatBitsToUint(h.reserved.x) > 0u;
}

uint scCompressedDebugView() {
    const SdfCompressedGpuHeader h = scReadHeader();
    return (h.flags >> 8u) & 0xFFu;
}

bool scCompressedFieldEnabled() {
    return scHeaderValid() && scCompressedDebugView() != 0u;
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

bool scFinite(float v) { return !(isnan(v) || isinf(v)); }

// Raw payload access once the header and template payload base are known.
uint scRawWord(uint payloadBase, uint localIndex) {
    return scWords[payloadBase + localIndex];
}

float scRawFloat(uint payloadBase, uint localIndex) {
    return uintBitsToFloat(scRawWord(payloadBase, localIndex));
}

int scRawInt(uint payloadBase, uint localIndex) {
    return int(scRawWord(payloadBase, localIndex));
}

uint scTemplatePayloadBase(SdfCompressedGpuHeader h,
                           SdfCompressedGpuTemplate t) {
    return h.payloadOffsetWords + t.payloadOffsetWords;
}

uint scPayloadWord(uint templateId, uint localIndex) {
    const SdfCompressedGpuHeader h = scReadHeader();
    if (templateId >= h.templateCount) return 0u;
    const SdfCompressedGpuTemplate t = scReadTemplate(templateId);
    return scRawWord(scTemplatePayloadBase(h, t), localIndex);
}

float scPayloadFloat(uint templateId, uint localIndex) {
    return uintBitsToFloat(scPayloadWord(templateId, localIndex));
}

// ── Dense lattice (linear or Morton index order) ──────────────────────────
uint scCompactMorton(uint value) {
    value &= 0x3FFu;
    value = (value | (value << 16u)) & 0x030000FFu;
    value = (value | (value << 8u)) & 0x0300F00Fu;
    value = (value | (value << 4u)) & 0x030C30C3u;
    value = (value | (value << 2u)) & 0x09249249u;
    return value;
}

uint scMortonIndex(ivec3 q) {
    const uint x = scCompactMorton(uint(q.x));
    const uint y = scCompactMorton(uint(q.y));
    const uint z = scCompactMorton(uint(q.z));
    return x | (y << 1u) | (z << 2u);
}

float scTrilinearGrid(float g[512], int n, vec3 local) {
    if (n < 2) return SC_INF;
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
                const ivec3 q = ivec3((i == 0) ? i0.x : i1.x,
                                      (j == 0) ? i0.y : i1.y,
                                      (k == 0) ? i0.z : i1.z);
                acc += wx[i] * wy[j] * wz[k] *
                       g[(q.z * n + q.y) * n + q.x];
            }
    return acc;
}

float scDenseAtPayload(uint payloadBase, uint resolution, vec3 local,
                       bool morton) {
    if (resolution < 2u) return SC_INF;
    const int n = int(resolution);
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * float(n - 1);
    const ivec3 i0 = clamp(ivec3(floor(c)), ivec3(0), ivec3(n - 1));
    const ivec3 i1 = min(i0 + ivec3(1), ivec3(n - 1));
    const vec3 f = c - vec3(i0);
    const float wx[2] = float[2](1.0 - f.x, f.x);
    const float wy[2] = float[2](1.0 - f.y, f.y);
    const float wz[2] = float[2](1.0 - f.z, f.z);
    float acc = 0.0;
    float wsum = 0.0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const ivec3 q = ivec3(i == 0 ? i0.x : i1.x,
                                      j == 0 ? i0.y : i1.y,
                                      k == 0 ? i0.z : i1.z);
                const uint idx = morton
                    ? scMortonIndex(q)
                    : uint((q.z * n + q.y) * n + q.x);
                const float v = scRawFloat(payloadBase, idx);
                if (!scFinite(v)) continue;
                const float w = wx[i] * wy[j] * wz[k];
                acc += w * v;
                wsum += w;
            }
    return wsum > 1.0e-8 ? acc / wsum : SC_INF;
}

float scDenseAtPayload(uint payloadBase, uint resolution, vec3 local) {
    return scDenseAtPayload(payloadBase, resolution, local, false);
}

float scDenseAt(SdfCompressedGpuTemplate t, uint templateId, vec3 local) {
    const SdfCompressedGpuHeader h = scReadHeader();
    return scDenseAtPayload(scTemplatePayloadBase(h, t), t.resolution, local,
                            (t.flags & SC_TEMPLATE_FLAG_MORTON) != 0u);
}

// ── Fourier (sparse DCT-II) ───────────────────────────────────────────────
float scEvaluateFourierAtPayload(uint payloadBase, uint wordCount,
                                 uint resolution, vec3 local) {
    const int n = int(resolution);
    if (n < 2) return SC_INF;
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * float(n - 1) + vec3(0.5);
    const float invN = 1.0 / float(n);
    const float a0 = sqrt(invN);
    const float a1 = sqrt(2.0 * invN);
    float acc = 0.0;
    const uint terms = wordCount / 2u;
    for (uint i = 0u; i < terms; ++i) {
        const uint freq = scRawWord(payloadBase, i * 2u);
        const float coeff = scRawFloat(payloadBase, i * 2u + 1u);
        const int kx = int(freq & 63u);
        const int ky = int((freq >> 6u) & 63u);
        const int kz = int((freq >> 12u) & 63u);
        if (kx >= n || ky >= n || kz >= n) continue;
        const float ax = kx == 0 ? a0 : a1;
        const float ay = ky == 0 ? a0 : a1;
        const float az = kz == 0 ? a0 : a1;
        const float bx = cos(SC_PI * float(kx) * c.x / float(n));
        const float by = cos(SC_PI * float(ky) * c.y / float(n));
        const float bz = cos(SC_PI * float(kz) * c.z / float(n));
        acc += ax * ay * az * coeff * bx * by * bz;
    }
    return acc;
}

float scEvaluateFourier(SdfCompressedGpuTemplate t, uint templateId, vec3 local) {
    const SdfCompressedGpuHeader h = scReadHeader();
    return scEvaluateFourierAtPayload(scTemplatePayloadBase(h, t),
                                      t.payloadWordCount, t.resolution, local);
}

// ── Low-rank (trilinear interpolation of factorized nodes) ────────────────
float scEvaluateLowRankAtPayload(uint payloadBase, vec3 local) {
    const uint rank = scRawWord(payloadBase, 0u);
    const uint rows = scRawWord(payloadBase, 1u);
    const uint cols = scRawWord(payloadBase, 2u);
    const uint axis = min(scRawWord(payloadBase, 3u), 2u);
    if (rank == 0u || rows < 2u || cols != rows * rows) return SC_INF;
    const uint leftBase = payloadBase + 4u;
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
                const int qx = (i == 0) ? i0.x : i1.x;
                const int qy = (j == 0) ? i0.y : i1.y;
                const int qz = (k == 0) ? i0.z : i1.z;
                uint row, col;
                if (axis == 0u) {
                    row = uint(qx);
                    col = uint(qy * int(rows) + qz);
                } else if (axis == 1u) {
                    row = uint(qy);
                    col = uint(qx * int(rows) + qz);
                } else {
                    row = uint(qz);
                    col = uint(qy * int(rows) + qx);
                }
                float value = 0.0;
                for (uint r = 0u; r < rank; ++r) {
                    const float lv = scRawFloat(leftBase, row * rank + r);
                    const float rv = scRawFloat(rightBase, r * cols + col);
                    value += lv * rv;
                }
                acc += wx[i] * wy[j] * wz[k] * value;
            }
    return acc;
}

float scEvaluateLowRank(SdfCompressedGpuTemplate t, uint templateId, vec3 local) {
    const SdfCompressedGpuHeader h = scReadHeader();
    return scEvaluateLowRankAtPayload(scTemplatePayloadBase(h, t), local);
}

// ── 3D Lorenzo predictive lattice ─────────────────────────────────────────
float scLorenzoPredict(float g[512], int n, int x, int y, int z) {
    // Out-of-bounds terms are defined as zero (zero-extended lattice), matching
    // SdfLorenzoCompressor::decodeLattice.
    float s = 0.0;
    if (x > 0) s += g[(z * n + y) * n + (x - 1)];
    if (y > 0) s += g[(z * n + (y - 1)) * n + x];
    if (z > 0) s += g[((z - 1) * n + y) * n + x];
    if (x > 0 && y > 0) s -= g[(z * n + (y - 1)) * n + (x - 1)];
    if (x > 0 && z > 0) s -= g[((z - 1) * n + y) * n + (x - 1)];
    if (y > 0 && z > 0) s -= g[((z - 1) * n + (y - 1)) * n + x];
    if (x > 0 && y > 0 && z > 0)
        s += g[((z - 1) * n + (y - 1)) * n + (x - 1)];
    return s;
}

float scEvaluateLorenzoAtPayload(uint payloadBase, vec3 local) {
    const float base = scRawFloat(payloadBase, 0u);
    const float quantum = scRawFloat(payloadBase, 1u);
    const int n = int(scRawWord(payloadBase, 2u));
    if (n < 2 || n > 8) return SC_INF;
    float g[512];
    const uint residualBase = payloadBase + 4u;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int idx = (z * n + y) * n + x;
                if (idx == 0) {
                    g[0] = base;
                    continue;
                }
                const uint packed = scRawWord(residualBase, uint(idx >> 1));
                const uint shift = (uint(idx) & 1u) * 16u;
                int q = int((packed >> shift) & 0xFFFFu);
                if (q >= 32768) q -= 65536;
                g[idx] = scLorenzoPredict(g, n, x, y, z) + float(q) * quantum;
            }
    return scTrilinearGrid(g, n, local);
}

// ── Block Floating Point lattice ──────────────────────────────────────────
float scBfpCell(uint payloadBase, int n, int bs, int bits, ivec3 q) {
    const int nb = (n + bs - 1) / bs;
    const int block = ((q.z / bs) * nb + (q.y / bs)) * nb + (q.x / bs);
    const uint blockCount = uint(nb * nb * nb);
    const float scale = scRawFloat(payloadBase + 4u, uint(block));
    const int cell = (q.z * n + q.y) * n + q.x;
    int mantissa = 0;
    if (bits == 8) {
        const uint word = scRawWord(payloadBase + 4u + blockCount,
                                    uint(cell >> 2));
        mantissa = int((word >> ((uint(cell) & 3u) * 8u)) & 0xFFu);
        if (mantissa >= 128) mantissa -= 256;
    } else {
        const uint word = scRawWord(payloadBase + 4u + blockCount,
                                    uint(cell >> 1));
        const uint shift = (uint(cell) & 1u) * 16u;
        mantissa = int((word >> shift) & 0xFFFFu);
        if (mantissa >= 32768) mantissa -= 65536;
    }
    return float(mantissa) * scale;
}

float scEvaluateBfpAtPayload(uint payloadBase, vec3 local) {
    const int n = int(scRawWord(payloadBase, 0u));
    const int bs = int(scRawWord(payloadBase, 1u));
    const int bits = int(scRawWord(payloadBase, 2u));
    if (n < 2 || bs < 1 || (bits != 8 && bits != 16)) return SC_INF;
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * float(n - 1);
    const ivec3 i0 = clamp(ivec3(floor(c)), ivec3(0), ivec3(n - 1));
    const ivec3 i1 = min(i0 + ivec3(1), ivec3(n - 1));
    const vec3 f = c - vec3(i0);
    float acc = 0.0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const ivec3 q = ivec3((i == 0) ? i0.x : i1.x,
                                      (j == 0) ? i0.y : i1.y,
                                      (k == 0) ? i0.z : i1.z);
                const float w = ((i == 0) ? 1.0 - f.x : f.x) *
                                ((j == 0) ? 1.0 - f.y : f.y) *
                                ((k == 0) ? 1.0 - f.z : f.z);
                acc += w * scBfpCell(payloadBase, n, bs, bits, q);
            }
    return acc;
}

// ── Adaptive uniform quantization ─────────────────────────────────────────
float scAdaptiveCell(uint payloadBase, int n, int bits, vec3 params,
                     ivec3 q) {
    const uint cell = uint((q.z * n + q.y) * n + q.x);
    const uint bitPos = cell * uint(bits);
    const uint wordIndex = bitPos >> 5u;
    const uint offset = bitPos & 31u;
    const uint packedBase = payloadBase + 4u;
    const uint mask = (1u << uint(bits)) - 1u;
    const uint w0 = scRawWord(packedBase, wordIndex);
    uint code = (w0 >> offset) & mask;
    if (offset + uint(bits) > 32u) {
        const uint w1 = scRawWord(packedBase, wordIndex + 1u);
        code = ((w0 >> offset) | (w1 << (32u - offset))) & mask;
    }
    return params.x + float(code) * params.y;
}

float scEvaluateAdaptiveAtPayload(uint payloadBase, vec3 local) {
    const int n = int(scRawWord(payloadBase, 0u));
    const int bits = int(scRawWord(payloadBase, 1u));
    if (n < 2 || bits < 4 || bits > 16) return SC_INF;
    const vec3 params = vec3(scRawFloat(payloadBase, 2u),
                             scRawFloat(payloadBase, 3u), 0.0);
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * float(n - 1);
    const ivec3 i0 = clamp(ivec3(floor(c)), ivec3(0), ivec3(n - 1));
    const ivec3 i1 = min(i0 + ivec3(1), ivec3(n - 1));
    const vec3 f = c - vec3(i0);
    float acc = 0.0;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const ivec3 q = ivec3((i == 0) ? i0.x : i1.x,
                                      (j == 0) ? i0.y : i1.y,
                                      (k == 0) ? i0.z : i1.z);
                const float w = ((i == 0) ? 1.0 - f.x : f.x) *
                                ((j == 0) ? 1.0 - f.y : f.y) *
                                ((k == 0) ? 1.0 - f.z : f.z);
                acc += w * scAdaptiveCell(payloadBase, n, bits, params, q);
            }
    return acc;
}

// ── Structural DAG (raw source SDF units) ─────────────────────────────────
float scLerpSdf(float a, float b, float t) {
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    if (a == uintBitsToFloat(0x7F800000u) ||
        b == uintBitsToFloat(0x7F800000u)) return uintBitsToFloat(0x7F800000u);
    return a + (b - a) * t;
}

float scInterpolateCorners(uint payloadBase, vec3 u) {
    const float x = u.x, y = u.y, z = u.z;
    const float s0 = scRawFloat(payloadBase, 0u);
    const float s1 = scRawFloat(payloadBase, 1u);
    const float s2 = scRawFloat(payloadBase, 2u);
    const float s3 = scRawFloat(payloadBase, 3u);
    const float s4 = scRawFloat(payloadBase, 4u);
    const float s5 = scRawFloat(payloadBase, 5u);
    const float s6 = scRawFloat(payloadBase, 6u);
    const float s7 = scRawFloat(payloadBase, 7u);
    const float v000 = scLerpSdf(s0, s1, z);
    const float v010 = scLerpSdf(s2, s3, z);
    const float v100 = scLerpSdf(s4, s5, z);
    const float v110 = scLerpSdf(s6, s7, z);
    const float v00 = scLerpSdf(v000, v010, y);
    const float v10 = scLerpSdf(v100, v110, y);
    return scLerpSdf(v00, v10, x);
}

float scEvaluateStructural(uint templateId, vec3 local, out float outLipschitz) {
    outLipschitz = 1.0;
    const SdfCompressedGpuHeader h = scReadHeader();
    uint id = templateId;
    vec3 p = local;
    for (uint depth = 0u; depth < 64u; ++depth) {
        if (id >= h.templateCount) return SC_INF;
        const SdfCompressedGpuTemplate t = scReadTemplate(id);
        if (t.encoding != SC_ENCODING_STRUCTURAL) return SC_INF;
        const uint base = scTemplatePayloadBase(h, t);
        // CPU SdfCompressedOctree::evaluateInstance clamps every descent step
        // to [0,1]^3; keep bilinear interpolation inside the leaf cube.
        p = clamp(p, vec3(0.0), vec3(1.0));
        const int slot = (p.x >= 0.5 ? 4 : 0) + (p.y >= 0.5 ? 2 : 0) +
                         (p.z >= 0.5 ? 1 : 0);
        const int child = scRawInt(base, 8u + uint(slot));
        if (child >= 0) {
            p = p * 2.0 - vec3((slot & 4) != 0 ? 1.0 : 0.0,
                               (slot & 2) != 0 ? 1.0 : 0.0,
                               (slot & 1) != 0 ? 1.0 : 0.0);
            id = uint(child);
            continue;
        }
        return scInterpolateCorners(base, p);
    }
    return SC_INF;
}

int scCompactStructuralChild(uint base, int slot) {
    const uint mask = scRawWord(base, 8u);
    if (((mask >> uint(slot)) & 1u) == 0u) return -1;
    uint rank = 0u;
    for (int s = 0; s < slot; ++s)
        if (((mask >> uint(s)) & 1u) != 0u) ++rank;
    const uint word = scRawWord(base, 9u + (rank >> 1u));
    const uint child = (word >> ((rank & 1u) * 16u)) & 0xFFFFu;
    return int(child);
}

float scEvaluateCompactStructural(uint templateId, vec3 local,
                                  out float outLipschitz) {
    outLipschitz = 1.0;
    const SdfCompressedGpuHeader h = scReadHeader();
    uint id = templateId;
    vec3 p = local;
    for (uint depth = 0u; depth < 64u; ++depth) {
        if (id >= h.templateCount) return SC_INF;
        const SdfCompressedGpuTemplate t = scReadTemplate(id);
        if (t.encoding != SC_ENCODING_COMPACT_STRUCTURAL) return SC_INF;
        const uint base = scTemplatePayloadBase(h, t);
        p = clamp(p, vec3(0.0), vec3(1.0));
        const int slot = (p.x >= 0.5 ? 4 : 0) + (p.y >= 0.5 ? 2 : 0) +
                         (p.z >= 0.5 ? 1 : 0);
        const int child = scCompactStructuralChild(base, slot);
        if (child >= 0) {
            p = p * 2.0 - vec3((slot & 4) != 0 ? 1.0 : 0.0,
                               (slot & 2) != 0 ? 1.0 : 0.0,
                               (slot & 1) != 0 ? 1.0 : 0.0);
            id = uint(child);
            continue;
        }
        return scInterpolateCorners(base, p);
    }
    return SC_INF;
}

// ── Sparse Wavelet (Haar multiresolution) ─────────────────────────────────
// The CPU transform recursively splits the top-left m cube with half-stride
// butterflies. Its separable basis has a closed form: a coefficient at detail
// level l, coordinate p in the m=n>>l cube contributes along an axis to grid
// nodes q = base + t*h, h=m/2, base = (p>=h ? p-h : p), with sign (-1)^t for
// the high branch and +1 for the low branch, magnitude 2^(-(l+1)/2).
float scWaveletAxisWeight(float localCoord, int n, int l, int p) {
    const int m = n >> l;
    if (m < 2 || p < 0 || p >= m) return 0.0;
    const int hstep = m >> 1;
    const bool high = p >= hstep;
    const int base = high ? p - hstep : p;
    if (base < 0 || base >= hstep) return 0.0;
    const float g = clamp(localCoord, 0.0, 1.0) * float(n - 1);
    const int q0 = clamp(int(floor(g)), 0, n - 1);
    const int q1 = min(q0 + 1, n - 1);
    const float f = clamp(g - float(q0), 0.0, 1.0);
    const int count = n / hstep;
    float sum = 0.0;
    for (int k = 0; k < 2; ++k) {
        const int q = (k == 0) ? q0 : q1;
        const float w = (k == 0) ? (1.0 - f) : f;
        const int diff = q - base;
        if (diff < 0 || (diff % hstep) != 0) continue;
        const int t = diff / hstep;
        if (t < 0 || t >= count) continue;
        const float sign = (high && (t & 1) == 1) ? -1.0 : 1.0;
        sum += w * sign;
    }
    return sum * exp2(-0.5 * float(l + 1));
}

float scEvaluateWaveletAtPayload(uint payloadBase, vec3 local,
                                 int maxDetailLevel) {
    const int n = int(scRawWord(payloadBase, 0u));
    const int levels = int(scRawWord(payloadBase, 1u));
    if (n < 2 || levels <= 0) return SC_INF;
    const float coarse = scRawFloat(payloadBase, 2u);
    const int requested = maxDetailLevel < 0 ? levels
                                             : clamp(maxDetailLevel, 0, levels);
    const int minLevel = levels - requested;
    const vec3 c = clamp(local, vec3(0.0), vec3(1.0));
    float value = coarse * exp2(-1.5 * float(levels));
    const uint countsBase = payloadBase + 4u;
    uint entryCursor = payloadBase + 4u + uint(levels);
    for (int l = 0; l < levels; ++l) {
        const uint count = scRawWord(countsBase, uint(l));
        if (l >= minLevel) {
            for (uint i = 0u; i < count; ++i) {
                const uint pos = scRawWord(entryCursor, i * 2u);
                const float coeff = scRawFloat(entryCursor, i * 2u + 1u);
                const int px = int(pos % uint(n));
                const int py = int((pos / uint(n)) % uint(n));
                const int pz = int(pos / uint(n * n));
                const float wx = scWaveletAxisWeight(c.x, n, l, px);
                if (wx == 0.0) continue;
                const float wy = scWaveletAxisWeight(c.y, n, l, py);
                if (wy == 0.0) continue;
                const float wz = scWaveletAxisWeight(c.z, n, l, pz);
                value += coeff * wx * wy * wz;
            }
        }
        entryCursor += count * 2u;
    }
    return value;
}

// ── Progressive base + sparse residual layers ─────────────────────────────
float scProgressiveLookup(uint indicesBase, uint valuesBase, int count,
                          uint index) {
    int lo = 0;
    int hi = count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) >> 1;
        const uint v = scRawWord(indicesBase, uint(mid));
        if (v == index) {
            const uint packed = scRawWord(valuesBase, uint(mid) >> 1);
            const uint shift = (uint(mid) & 1u) * 16u;
            int q = int((packed >> shift) & 0xFFFFu);
            if (q >= 32768) q -= 65536;
            return float(q);
        }
        if (v < index) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0.0;
}

float scEvaluateProgressiveAtPayload(uint payloadBase, vec3 local,
                                     int maxLevel) {
    const uint baseRes = scRawWord(payloadBase, 0u);
    const uint targetRes = scRawWord(payloadBase, 1u);
    const uint levels = scRawWord(payloadBase, 2u);
    if (baseRes < 2u || targetRes < 2u) return SC_INF;
    const int selectedLevel = maxLevel < 0 ? int(levels)
                                           : clamp(maxLevel, 0, int(levels));
    float value = scDenseAtPayload(payloadBase + 4u, baseRes, local);
    if (!scFinite(value)) return SC_INF;
    uint cursor = payloadBase + 4u + baseRes * baseRes * baseRes;
    for (uint layer = 0u; layer < levels; ++layer) {
        const uint count = scRawWord(cursor, 0u);
        const uint res = scRawWord(cursor, 1u);
        const float quantum = scRawFloat(cursor, 2u);
        const uint level = scRawWord(cursor, 3u);
        cursor += 4u;
        const uint indicesBase = cursor;
        cursor += count;
        const uint valuesBase = cursor;
        cursor += (count + 1u) / 2u;
        if (count == 0u || res < 2u || int(level) > selectedLevel) continue;
        const float n = float(res);
        const vec3 c = clamp(local, vec3(0.0), vec3(1.0)) * (n - 1.0);
        const ivec3 i0 = clamp(ivec3(floor(c)), ivec3(0), ivec3(int(res) - 1));
        const ivec3 i1 = min(i0 + ivec3(1), ivec3(int(res) - 1));
        const vec3 f = c - vec3(i0);
        const float wx[2] = float[2](1.0 - f.x, f.x);
        const float wy[2] = float[2](1.0 - f.y, f.y);
        const float wz[2] = float[2](1.0 - f.z, f.z);
        float residual = 0.0;
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i) {
                    const ivec3 q = ivec3(i == 0 ? i0.x : i1.x,
                                          j == 0 ? i0.y : i1.y,
                                          k == 0 ? i0.z : i1.z);
                    const uint index = uint((q.z * int(res) + q.y) *
                                            int(res) + q.x);
                    const float w = wx[i] * wy[j] * wz[k];
                    residual += w * scProgressiveLookup(
                        indicesBase, valuesBase, int(count), index);
                }
        value += residual * quantum;
    }
    return value;
}

// ── Exact original source tree ────────────────────────────────────────────
float scEvaluateOriginalTreeAtPayload(uint payloadBase, vec3 local) {
    if (any(lessThan(local, vec3(0.0))) ||
        any(greaterThan(local, vec3(1.0)))) return SC_INF;
    const uint nodeCount = scRawWord(payloadBase, 0u);
    uint id = scRawWord(payloadBase, 1u);
    vec3 p = local;
    for (uint depth = 0u; depth < 64u; ++depth) {
        if (id >= nodeCount) return SC_INF;
        const uint nodeBase = payloadBase + 2u + id * 16u;
        const int slot = (p.x >= 0.5 ? 4 : 0) + (p.y >= 0.5 ? 2 : 0) +
                         (p.z >= 0.5 ? 1 : 0);
        const int child = scRawInt(nodeBase, 8u + uint(slot));
        if (child >= 0) {
            p = p * 2.0 - vec3((slot & 4) != 0 ? 1.0 : 0.0,
                               (slot & 2) != 0 ? 1.0 : 0.0,
                               (slot & 1) != 0 ? 1.0 : 0.0);
            id = uint(child);
            continue;
        }
        return scInterpolateCorners(nodeBase, p);
    }
    return SC_INF;
}

// ── Template dispatch and LOD selection ───────────────────────────────────
float scEvaluateTemplateAtLod(uint templateId, vec3 local, int lodLevel) {
    const SdfCompressedGpuHeader h = scReadHeader();
    if (templateId >= h.templateCount) return SC_INF;
    const SdfCompressedGpuTemplate t = scReadTemplate(templateId);
    const uint base = scTemplatePayloadBase(h, t);
    if (t.encoding == SC_ENCODING_STRUCTURAL) {
        float lip = 1.0;
        return scEvaluateStructural(templateId, local, lip);
    }
    if (t.encoding == SC_ENCODING_COMPACT_STRUCTURAL) {
        float lip = 1.0;
        return scEvaluateCompactStructural(templateId, local, lip);
    }
    const vec3 range = t.extra.xyz - t.localBounds.xyz;
    const vec3 u = (local - t.localBounds.xyz) /
                   max(range, vec3(1.0e-8));
    if (t.encoding == SC_ENCODING_DENSE ||
        t.encoding == SC_ENCODING_DECODED_DENSE ||
        t.encoding == SC_ENCODING_PREDECODED_DENSE) {
        return scDenseAtPayload(base, t.resolution, u,
                                (t.flags & SC_TEMPLATE_FLAG_MORTON) != 0u);
    }
    if (t.encoding == SC_ENCODING_FOURIER) {
        return scEvaluateFourierAtPayload(base, t.payloadWordCount,
                                          t.resolution, u);
    }
    if (t.encoding == SC_ENCODING_LOWRANK) {
        return scEvaluateLowRankAtPayload(base, u);
    }
    if (t.encoding == SC_ENCODING_WAVELET) {
        return scEvaluateWaveletAtPayload(base, u, lodLevel);
    }
    if (t.encoding == SC_ENCODING_PROGRESSIVE) {
        return scEvaluateProgressiveAtPayload(base, u, lodLevel);
    }
    if (t.encoding == SC_ENCODING_ORIGINAL_TREE) {
        return scEvaluateOriginalTreeAtPayload(base, u);
    }
    if (t.encoding == SC_ENCODING_LORENZO) {
        return scEvaluateLorenzoAtPayload(base, u);
    }
    if (t.encoding == SC_ENCODING_BLOCK_FLOAT) {
        return scEvaluateBfpAtPayload(base, u);
    }
    if (t.encoding == SC_ENCODING_ADAPTIVE_QUANT) {
        return scEvaluateAdaptiveAtPayload(base, u);
    }
    return SC_INF;
}

float scEvaluateTemplate(uint templateId, vec3 local) {
    return scEvaluateTemplateAtLod(templateId, local, -1);
}

// ── Instance transforms and evaluation ────────────────────────────────────
vec3 scRotateByQuat(vec4 qwxyz, vec3 v) {
    const vec3 q = qwxyz.yzw;
    const vec3 t = 2.0 * cross(q, v);
    return v + qwxyz.x * t + cross(q, t);
}

vec4 scNormalizedRotation(vec4 rotation) {
    const float len = length(rotation);
    if (!(scFinite(len) && len > 1.0e-6)) return vec4(1.0, 0.0, 0.0, 0.0);
    return rotation / len;
}

vec3 scWorldToLocal(SdfCompressedGpuInstance inst, vec3 world) {
    const vec4 q = scNormalizedRotation(inst.rotation);
    const vec4 qinv = vec4(q.x, -q.y, -q.z, -q.w);
    const vec3 rotated = scRotateByQuat(qinv, world - inst.position.xyz);
    return rotated / max(abs(inst.scale.xyz), vec3(1.0e-6));
}

vec3 scLocalToWorld(SdfCompressedGpuInstance inst, vec3 local) {
    const vec4 q = scNormalizedRotation(inst.rotation);
    return inst.position.xyz + scRotateByQuat(q, local * inst.scale.xyz);
}

float scConservativeWorldDistance(SdfCompressedGpuInstance inst,
                                  float localDistance) {
    const vec3 s = abs(inst.scale.xyz);
    return localDistance * max(min(s.x, min(s.y, s.z)), 1.0e-6);
}

float scInstanceErrorBound(SdfCompressedGpuInstance inst,
                           SdfCompressedGpuTemplate t) {
    const vec3 s = abs(inst.scale.xyz);
    const float minScale = max(min(s.x, min(s.y, s.z)), 1.0e-6);
    return t.errorBounds.w * minScale;
}

float scInstanceLipschitz(SdfCompressedGpuInstance inst,
                          SdfCompressedGpuTemplate t) {
    const vec3 s = abs(inst.scale.xyz);
    const float maxScale = max(s.x, max(s.y, s.z));
    const float minScale = max(min(s.x, min(s.y, s.z)), 1.0e-6);
    return t.evalInfo.y * max(maxScale / minScale, 1.0);
}

vec3 scWorldNormalFromLocal(SdfCompressedGpuInstance inst, vec3 localNormal) {
    const vec3 s = max(abs(inst.scale.xyz), vec3(1.0e-6));
    const vec4 q = scNormalizedRotation(inst.rotation);
    const vec3 n = scRotateByQuat(q, localNormal / s);
    const float len = length(n);
    return len > 1.0e-8 ? n / len : vec3(0.0, 1.0, 0.0);
}

float scEvaluateInstanceAtLod(uint instanceId, vec3 world, int lodLevel) {
    const SdfCompressedGpuHeader h = scReadHeader();
    if (instanceId >= h.instanceCount) return SC_INF;
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return SC_INF;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const vec3 local = scWorldToLocal(inst, world);
    const bool structural = t.encoding == SC_ENCODING_STRUCTURAL ||
                            t.encoding == SC_ENCODING_COMPACT_STRUCTURAL;
    if (!structural &&
        (any(lessThan(local, vec3(-1.0e-4))) ||
         any(greaterThan(local, vec3(1.0001))))) {
        return SC_INF;
    }
    const float value = scEvaluateTemplateAtLod(inst.templateId, local, lodLevel);
    if (!scFinite(value)) return SC_INF;
    if (structural) return value;
    return scConservativeWorldDistance(inst, value);
}

float scEvaluateInstance(uint instanceId, vec3 world) {
    return scEvaluateInstanceAtLod(instanceId, world, -1);
}

// Evaluate adjacent template LOD levels N and N+1 and blend them. The blend
// weight is conservative: both levels are sampled only when both are valid and
// the weight is strictly between 0 and 1; otherwise the single selected level
// is evaluated. `scLerpSdf` keeps infinity handling consistent with the rest of
// the template evaluators.
float scEvaluateTemplateAtLodBlend(uint templateId, vec3 local,
                                   int coarseLevel, int fineLevel,
                                   float coarseWeight) {
    if (coarseLevel == fineLevel || coarseWeight <= 1.0e-5) {
        return scEvaluateTemplateAtLod(templateId, local,
                                       coarseLevel == fineLevel ? fineLevel
                                                                : fineLevel);
    }
    if (coarseWeight >= 1.0 - 1.0e-5)
        return scEvaluateTemplateAtLod(templateId, local, coarseLevel);
    const float a = scEvaluateTemplateAtLod(templateId, local, coarseLevel);
    const float b = scEvaluateTemplateAtLod(templateId, local, fineLevel);
    if (!scFinite(a) && !scFinite(b)) return SC_INF;
    if (!scFinite(a)) return b;
    if (!scFinite(b)) return a;
    return mix(b, a, coarseWeight);
}

float scEvaluateInstanceAtLodBlend(uint instanceId, vec3 world,
                                   int coarseLevel, int fineLevel,
                                   float coarseWeight) {
    if (coarseLevel == fineLevel || coarseWeight <= 1.0e-5)
        return scEvaluateInstanceAtLod(instanceId, world, fineLevel);
    if (coarseWeight >= 1.0 - 1.0e-5)
        return scEvaluateInstanceAtLod(instanceId, world, coarseLevel);
    const SdfCompressedGpuHeader h = scReadHeader();
    if (instanceId >= h.instanceCount) return SC_INF;
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return SC_INF;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const vec3 local = scWorldToLocal(inst, world);
    const bool structural = t.encoding == SC_ENCODING_STRUCTURAL ||
                            t.encoding == SC_ENCODING_COMPACT_STRUCTURAL;
    if (!structural &&
        (any(lessThan(local, vec3(-1.0e-4))) ||
         any(greaterThan(local, vec3(1.0001))))) {
        return SC_INF;
    }
    const float value = scEvaluateTemplateAtLodBlend(
        inst.templateId, local, coarseLevel, fineLevel, coarseWeight);
    if (!scFinite(value)) return SC_INF;
    if (structural) return value;
    return scConservativeWorldDistance(inst, value);
}

bool scEvaluateInstanceNormalAtLodBlend(uint instanceId, vec3 world,
                                        int coarseLevel, int fineLevel,
                                        float coarseWeight, out vec3 normal) {
    normal = vec3(0.0, 1.0, 0.0);
    const SdfCompressedGpuHeader h = scReadHeader();
    if (instanceId >= h.instanceCount) return false;
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return false;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const vec3 local = clamp(scWorldToLocal(inst, world), vec3(0.0), vec3(1.0));
    const float eps = 1.0e-3;
    const float f0 = scEvaluateTemplateAtLodBlend(
        inst.templateId, local, coarseLevel, fineLevel, coarseWeight);
    const float fx = scEvaluateTemplateAtLodBlend(
        inst.templateId, local + vec3(eps, 0.0, 0.0),
        coarseLevel, fineLevel, coarseWeight);
    const float fy = scEvaluateTemplateAtLodBlend(
        inst.templateId, local + vec3(0.0, eps, 0.0),
        coarseLevel, fineLevel, coarseWeight);
    const float fz = scEvaluateTemplateAtLodBlend(
        inst.templateId, local + vec3(0.0, 0.0, eps),
        coarseLevel, fineLevel, coarseWeight);
    if (!scFinite(f0) || !scFinite(fx) || !scFinite(fy) || !scFinite(fz))
        return false;
    const vec3 gradient = vec3(fx - f0, fy - f0, fz - f0) / eps;
    const float len = length(gradient);
    if (!(len > 1.0e-8)) return false;
    normal = scWorldNormalFromLocal(inst, gradient / len);
    return true;
}

// World-space normal from finite differences of the reconstructed template.
bool scEvaluateInstanceNormalAtLod(uint instanceId, vec3 world, int lodLevel,
                                   out vec3 normal) {
    normal = vec3(0.0, 1.0, 0.0);
    const SdfCompressedGpuHeader h = scReadHeader();
    if (instanceId >= h.instanceCount) return false;
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return false;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const vec3 local = clamp(scWorldToLocal(inst, world), vec3(0.0), vec3(1.0));
    const float eps = 1.0e-3;
    const float f0 = scEvaluateTemplateAtLod(inst.templateId, local, lodLevel);
    const float fx = scEvaluateTemplateAtLod(inst.templateId,
                                            local + vec3(eps, 0.0, 0.0), lodLevel);
    const float fy = scEvaluateTemplateAtLod(inst.templateId,
                                            local + vec3(0.0, eps, 0.0), lodLevel);
    const float fz = scEvaluateTemplateAtLod(inst.templateId,
                                            local + vec3(0.0, 0.0, eps), lodLevel);
    if (!scFinite(f0) || !scFinite(fx) || !scFinite(fy) || !scFinite(fz))
        return false;
    const vec3 gradient = vec3(fx - f0, fy - f0, fz - f0) / eps;
    const float len = length(gradient);
    if (!(len > 1.0e-8)) return false;
    normal = scWorldNormalFromLocal(inst, gradient / len);
    return true;
}

bool scEvaluateInstanceNormal(uint instanceId, vec3 world, out vec3 normal) {
    return scEvaluateInstanceNormalAtLod(instanceId, world, -1, normal);
}

// ── Combined scene root dispatch and LOD selection ────────────────────────
SdfCompressedGpuLod scReadLod(uint lodIndex) {
    SdfCompressedGpuLod l;
    const SdfCompressedGpuHeader h = scReadHeader();
    const uint base = uint(SC_HEADER_WORDS) +
        h.templateCount * uint(SC_TEMPLATE_WORDS) +
        h.instanceCount * uint(SC_INSTANCE_WORDS) +
        lodIndex * uint(SC_LOD_WORDS);
    l.level = scWord(base);
    l.kind = scWord(base + 1u);
    l.payloadOffsetWords = scWord(base + 2u);
    l.payloadWordCount = scWord(base + 3u);
    l.maxSdfError = scFloatWord(base + 4u);
    l.rmsSdfError = scFloatWord(base + 5u);
    l.surfaceErrorEstimate = scFloatWord(base + 6u);
    l.gpuEvalCost = scFloatWord(base + 7u);
    return l;
}

uint scSceneRootCount(SdfCompressedGpuHeader h) {
    return floatBitsToUint(h.reserved.x);
}

uint scSceneRootWordBase(SdfCompressedGpuHeader h) {
    return uint(SC_HEADER_WORDS) +
           h.templateCount * uint(SC_TEMPLATE_WORDS) +
           h.instanceCount * uint(SC_INSTANCE_WORDS) +
           h.lodCount * uint(SC_LOD_WORDS);
}

int scExplicitLodLevel(SdfCompressedGpuHeader h) {
    return int(floatBitsToUint(h.reserved.y));
}

// Returns the per-instance LOD level (0..template levels, -1 = full detail).
int scSelectInstanceLod(uint templateId, uint instanceId, float pixelWorldSize) {
    const SdfCompressedGpuHeader h = scReadHeader();
    if ((h.flags & 2u) != 0u) return scExplicitLodLevel(h);
    if ((h.flags & 4u) == 0u || templateId >= h.templateCount) return -1;
    const SdfCompressedGpuTemplate t = scReadTemplate(templateId);
    if (t.lodCount <= 1u) return -1;
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    const vec3 s = abs(inst.scale.xyz);
    const float maxScale = max(s.x, max(s.y, s.z));
    const float maxPixelError = max(h.reserved.z, 0.0);
    const float allowedError = max(maxPixelError * max(pixelWorldSize, 1.0e-6),
                                   0.0);
    int selected = int(scReadLod(t.lodOffset + t.lodCount - 1u).level);
    for (uint i = 0u; i < t.lodCount; ++i) {
        const SdfCompressedGpuLod lod = scReadLod(t.lodOffset + i);
        if (lod.maxSdfError * maxScale <= allowedError) {
            selected = int(lod.level);
            break;
        }
    }
    return selected;
}

// Smooth LOD transition: returns adjacent levels N (coarse) and N+1 (fine)
// plus coarseWeight in [0,1]. The weight spans the projected-error gap between
// neighboring thresholds so the field blends continuously instead of popping.
bool scSelectInstanceLodBlend(uint templateId, uint instanceId,
                              float pixelWorldSize,
                              out int coarseLevel, out int fineLevel,
                              out float coarseWeight) {
    coarseLevel = -1;
    fineLevel = -1;
    coarseWeight = 0.0;
    const SdfCompressedGpuHeader h = scReadHeader();
    if ((h.flags & 2u) != 0u) {
        coarseLevel = fineLevel = scExplicitLodLevel(h);
        return true;
    }
    if ((h.flags & 4u) == 0u || templateId >= h.templateCount) return false;
    const SdfCompressedGpuTemplate t = scReadTemplate(templateId);
    if (t.lodCount <= 1u) {
        if (t.lodCount == 1u)
            coarseLevel = fineLevel = int(scReadLod(t.lodOffset).level);
        return t.lodCount > 0u;
    }
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    const vec3 s = abs(inst.scale.xyz);
    const float maxScale = max(s.x, max(s.y, s.z));
    const float maxPixelError = max(h.reserved.z, 0.0);
    const float allowedError = max(maxPixelError * max(pixelWorldSize, 1.0e-6),
                                   0.0);
    // Coarse levels are stored first with descending maxSdfError. Find the
    // first level whose error fits the allowed screen-space budget, then blend
    // it with the immediately coarser neighbor across their error gap.
    const SdfCompressedGpuLod first = scReadLod(t.lodOffset);
    if (first.maxSdfError * maxScale <= allowedError) {
        coarseLevel = fineLevel = int(first.level);
        return true;
    }
    int selectedIndex = -1;
    for (uint i = 1u; i < t.lodCount; ++i) {
        const SdfCompressedGpuLod lod = scReadLod(t.lodOffset + i);
        if (lod.maxSdfError * maxScale <= allowedError) {
            selectedIndex = int(i);
            break;
        }
    }
    if (selectedIndex < 0) {
        const SdfCompressedGpuLod last =
            scReadLod(t.lodOffset + t.lodCount - 1u);
        coarseLevel = fineLevel = int(last.level);
        return true;
    }
    const SdfCompressedGpuLod coarse =
        scReadLod(t.lodOffset + uint(selectedIndex - 1));
    const SdfCompressedGpuLod fine =
        scReadLod(t.lodOffset + uint(selectedIndex));
    coarseLevel = int(coarse.level);
    fineLevel = int(fine.level);
    const float coarseError = coarse.maxSdfError * maxScale;
    const float fineError = fine.maxSdfError * maxScale;
    const float span = coarseError - fineError;
    float w = span > 1.0e-8 ? (allowedError - fineError) / span : 0.0;
    w = clamp(w, 0.0, 1.0);
    w = w * w * (3.0 - 2.0 * w);
    if (w <= 1.0e-5) { w = 0.0; coarseLevel = fineLevel; }
    if (w >= 1.0 - 1.0e-5) { w = 1.0; fineLevel = coarseLevel; }
    coarseWeight = w;
    return true;
}

// Finds the compressed root instance covering `world`. Returns false when the
// root has no compressed document (exact original-node fallback) or the point
// falls outside every region cube.
bool scFindSceneRootInstance(uint rootIndex, vec3 world,
                             out uint instanceId) {
    instanceId = 0u;
    if (!scHeaderValid()) return false;
    const SdfCompressedGpuHeader h = scReadHeader();
    if (rootIndex >= scSceneRootCount(h)) return false;
    const uint rootBase = scSceneRootWordBase(h) + rootIndex * 4u;
    const uint flags = scWord(rootBase + 3u);
    if ((flags & 1u) == 0u) return false;
    if ((flags & 2u) != 0u) {
        instanceId = scWord(rootBase + 2u);
        if (instanceId >= h.instanceCount) return false;
        const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
        const vec3 local = scWorldToLocal(inst, world);
        if (any(lessThan(local, vec3(-1.0e-4))) ||
            any(greaterThan(local, vec3(1.0001)))) return false;
        return true;
    }
    const uint base = scWord(rootBase);
    const uint count = scWord(rootBase + 1u);
    float bestVolume = 3.402823466e+38;
    bool found = false;
    for (uint k = 0u; k < count; ++k) {
        const uint id = base + k;
        if (id >= h.instanceCount) break;
        const SdfCompressedGpuInstance inst = scReadInstance(id);
        const vec3 local = scWorldToLocal(inst, world);
        if (any(lessThan(local, vec3(-1.0e-4))) ||
            any(greaterThan(local, vec3(1.0001)))) continue;
        const vec3 s = abs(inst.scale.xyz);
        const float volume = s.x * s.y * s.z;
        if (!found || volume < bestVolume) {
            found = true;
            bestVolume = volume;
            instanceId = id;
        }
    }
    return found;
}

// Evaluates a renderer root's compressed field at world position. Returns
// false when the root has no compressed table or no region covers the point so
// the caller falls back to the exact original node field.
bool scEvaluateSceneRoot(uint rootIndex, vec3 world, float pixelWorldSize,
                         out float value, out float lipBound,
                         out float errorBound, out uint instanceId) {
    value = SC_INF;
    lipBound = 1.0;
    errorBound = 0.0;
    if (!scHeaderValid() || !scFindSceneRootInstance(rootIndex, world, instanceId))
        return false;
    const SdfCompressedGpuHeader h = scReadHeader();
    const uint rootBase = scSceneRootWordBase(h) + rootIndex * 4u;
    const uint rootFlags = scWord(rootBase + 3u);
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return false;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const bool structural = (rootFlags & 2u) != 0u ||
                            t.encoding == SC_ENCODING_STRUCTURAL ||
                            t.encoding == SC_ENCODING_COMPACT_STRUCTURAL;
    int coarseLevel = -1, fineLevel = -1;
    float coarseWeight = 0.0;
    bool hasBlend = false;
    if (!structural)
        hasBlend = scSelectInstanceLodBlend(
            inst.templateId, instanceId, pixelWorldSize,
            coarseLevel, fineLevel, coarseWeight);
    if (!structural && hasBlend) {
        value = scEvaluateInstanceAtLodBlend(
            instanceId, world, coarseLevel, fineLevel, coarseWeight);
    } else {
        value = scEvaluateInstanceAtLod(instanceId, world, -1);
    }
    if (!scFinite(value)) return false;
    if (structural) {
        lipBound = 1.0;
        errorBound = 0.0;
    } else {
        lipBound = scInstanceLipschitz(inst, t);
        // The LOD weight varies with camera distance; keep a conservative
        // margin while a two-level mix is active.
        if (hasBlend && coarseLevel != fineLevel) lipBound *= 1.5;
        errorBound = scInstanceErrorBound(inst, t);
    }
    return true;
}

// World-space gradient normal of the compressed field at `world` (finite
// differences in the instance's normalized local space, LOD-consistent with
// the scalar evaluator). Returns false when the root/point falls back to the
// original node table.
bool scEvaluateSceneRootNormal(uint rootIndex, vec3 world, float pixelWorldSize,
                               out vec3 normal) {
    normal = vec3(0.0, 1.0, 0.0);
    uint instanceId = 0u;
    if (!scHeaderValid() || !scFindSceneRootInstance(rootIndex, world, instanceId))
        return false;
    const SdfCompressedGpuHeader h = scReadHeader();
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return false;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const bool structural = t.encoding == SC_ENCODING_STRUCTURAL ||
                            t.encoding == SC_ENCODING_COMPACT_STRUCTURAL;
    if (structural)
        return scEvaluateInstanceNormalAtLod(instanceId, world, -1, normal);
    int coarseLevel = -1, fineLevel = -1;
    float coarseWeight = 0.0;
    if (scSelectInstanceLodBlend(inst.templateId, instanceId, pixelWorldSize,
                                 coarseLevel, fineLevel, coarseWeight)) {
        return scEvaluateInstanceNormalAtLodBlend(
            instanceId, world, coarseLevel, fineLevel, coarseWeight, normal);
    }
    return scEvaluateInstanceNormalAtLod(instanceId, world, -1, normal);
}

vec3 scDebugHashColor(uint value) {
    uint x = value * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 16u; x *= 0x7FEB352Du;
    x ^= x >> 15u; x *= 0x846CA68Bu;
    x ^= x >> 16u;
    const vec3 c = vec3(float(x & 255u), float((x >> 8u) & 255u),
                        float((x >> 16u) & 255u)) / 255.0;
    return mix(c, vec3(1.0), 0.15) * 0.85 + 0.10;
}

// Compressed diagnostic debug views (SdfCompressionDebugView 2..10). View 0
// keeps the original node-table field (handled by scCompressedFieldEnabled),
// view 1 shades the normal compressed reconstruction. Returns false for views
// 0/1 or roots without a compressed document so regular shading runs.
bool scShadeCompressionDebug(uint rootIndex, vec3 world, float pixelWorldSize,
                             out vec4 color) {
    color = vec4(1.0, 0.0, 1.0, 1.0);
    if (!scHeaderValid()) return false;
    const uint view = scCompressedDebugView();
    if (view < 2u) return false;
    const SdfCompressedGpuHeader h = scReadHeader();
    if (rootIndex >= scSceneRootCount(h)) return false;
    const uint rootBase = scSceneRootWordBase(h) + rootIndex * 4u;
    if ((scWord(rootBase + 3u) & 1u) == 0u) return false;
    uint instanceId = 0u;
    if (!scFindSceneRootInstance(rootIndex, world, instanceId)) {
        // Root has a compressed document but this point is outside every
        // region cube: exact original-node fallback.
        color = vec4(0.16, 0.16, 0.16, 1.0);
        return true;
    }
    const SdfCompressedGpuInstance inst = scReadInstance(instanceId);
    if (inst.templateId >= h.templateCount) return false;
    const SdfCompressedGpuTemplate t = scReadTemplate(inst.templateId);
    const bool structural = t.encoding == SC_ENCODING_STRUCTURAL ||
                            t.encoding == SC_ENCODING_COMPACT_STRUCTURAL;
    const int lod = structural ? -1
        : scSelectInstanceLod(inst.templateId, instanceId, pixelWorldSize);
    const float localErr = t.errorBounds.w;
    const float globalErr = max(h.errorBounds.x, 1.0e-5);
    const float err01 = clamp(localErr / globalErr, 0.0, 1.0);
    if (view == 2u) { // SharedTemplates
        const vec3 c = scDebugHashColor(inst.templateId + t.encoding * 131u);
        color = vec4(c, 1.0);
    } else if (view == 3u) { // SpatialInstances
        vec3 c = scDebugHashColor(instanceId + 17u);
        const vec3 l = clamp(scWorldToLocal(inst, world), vec3(0.0), vec3(1.0));
        const vec3 cell = abs(fract(l * 4.0) - 0.5);
        const float edge = smoothstep(0.44, 0.50, max(cell.x, max(cell.y, cell.z)));
        color = vec4(c * (1.0 - 0.55 * edge), 1.0);
    } else if (view == 4u) { // SymbolDictionary
        const bool dense = t.encoding == SC_ENCODING_DENSE ||
                           t.encoding == SC_ENCODING_DECODED_DENSE;
        const vec3 c = dense ? vec3(0.15, 0.85, 0.25)
            : (structural ? vec3(0.20, 0.45, 0.95) : vec3(0.55));
        color = vec4(c, 1.0);
    } else if (view == 5u) { // FourierReconstruction
        color = vec4(t.encoding == SC_ENCODING_FOURIER
            ? mix(vec3(0.0, 0.8, 1.0), vec3(1.0, 0.15, 0.1), err01)
            : vec3(0.08, 0.10, 0.14), 1.0);
    } else if (view == 6u) { // WaveletReconstruction
        color = vec4(t.encoding == SC_ENCODING_WAVELET
            ? mix(vec3(0.1, 0.9, 0.35), vec3(0.95, 0.9, 0.1), err01)
            : vec3(0.08, 0.12, 0.10), 1.0);
    } else if (view == 7u) { // LowRankReconstruction
        color = vec4(t.encoding == SC_ENCODING_LOWRANK
            ? mix(vec3(0.95, 0.8, 0.15), vec3(0.95, 0.3, 0.1), err01)
            : vec3(0.12, 0.10, 0.08), 1.0);
    } else if (view == 8u) { // ResidualLayers
        if (lod < 0) {
            color = vec4(0.25, 0.45, 0.95, 1.0);
        } else {
            const float f = t.lodCount > 1u
                ? clamp(float(lod) / float(t.lodCount - 1u), 0.0, 1.0) : 0.0;
            color = vec4(mix(vec3(0.15, 0.35, 0.9), vec3(0.95, 0.25, 0.15), f), 1.0);
        }
    } else if (view == 9u) { // LodLevel
        if (lod < 0) {
            color = vec4(0.85, 0.85, 0.85, 1.0);
        } else {
            const float f = t.lodCount > 1u
                ? clamp(float(lod) / float(t.lodCount - 1u), 0.0, 1.0) : 0.0;
            color = vec4(mix(vec3(0.1, 0.8, 0.3), vec3(0.95, 0.2, 0.15), f), 1.0);
        }
    } else if (view == 10u) { // ApproximationError
        if (structural) color = vec4(0.15, 0.35, 0.95, 1.0);
        else color = vec4(mix(vec3(0.1, 0.85, 0.25), vec3(0.95, 0.1, 0.08),
                              err01), 1.0);
    } else if (view == 11u) { // RuntimeStrategy
        const bool predecoded = t.encoding == SC_ENCODING_PREDECODED_DENSE ||
                                t.encoding == SC_ENCODING_DECODED_DENSE;
        vec3 c = predecoded ? vec3(0.95, 0.55, 0.10)
                            : vec3(0.15, 0.65, 0.95);
        if (t.encoding == SC_ENCODING_LORENZO ||
            t.encoding == SC_ENCODING_BLOCK_FLOAT ||
            t.encoding == SC_ENCODING_ADAPTIVE_QUANT)
            c = predecoded ? vec3(0.95, 0.40, 0.55) : vec3(0.25, 0.85, 0.65);
        if (structural) c = vec3(0.55, 0.55, 0.95);
        color = vec4(c * (0.65 + 0.35 * (1.0 - err01)), 1.0);
    } else { // 12 QuantizationResidual
        if (t.encoding == SC_ENCODING_LORENZO)
            color = vec4(0.20, 0.85, 0.90, 1.0);
        else if (t.encoding == SC_ENCODING_BLOCK_FLOAT)
            color = vec4(0.85, 0.80, 0.20, 1.0);
        else if (t.encoding == SC_ENCODING_ADAPTIVE_QUANT)
            color = vec4(0.90, 0.35, 0.70, 1.0);
        else
            color = vec4(0.25, 0.25, 0.25, 1.0);
    }
    return true;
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
