#ifndef GARMENT_FABRIC_GLSL
#define GARMENT_FABRIC_GLSL

// Shared garment fabric material evaluator. Mirrors
// src/core/clothing/GarmentFabricGpuRecord.hpp (6 vec4 = 96 B, std430) and
// GarmentTextilePatternEvaluator.cpp. One shared shader path evaluates every
// fabric profile/pattern from parameters; there is no per-fabric shader.
// Bind one of these records per garment material slot through the existing
// material/descriptor infrastructure (no separate pipeline is introduced).

struct GarmentFabricParams {
    vec4 colorRoughness;  // rgb base colour, w roughness
    vec4 surfaceParams;   // metallic, specular, normalStrength, bumpStrength
    vec4 patternParams;   // weaveScale, orientationDeg, contrast, variation
    vec4 detailParams;    // aoStrength, roughnessVariation, wear, fade
    vec4 lodParams;       // detailScale, fuzz, pattern id, fabric family id
    vec4 reserved;
};

const uint GARMENT_FABRIC_PATTERN_PLAIN = 0u;
const uint GARMENT_FABRIC_PATTERN_TWILL = 1u;
const uint GARMENT_FABRIC_PATTERN_KNIT = 2u;
const uint GARMENT_FABRIC_PATTERN_RIB = 3u;
const uint GARMENT_FABRIC_PATTERN_SYNTHETIC = 4u;
const uint GARMENT_FABRIC_PATTERN_LEATHER = 5u;
const uint GARMENT_FABRIC_PATTERN_FIBRE = 6u;

const uint GARMENT_FABRIC_FAMILY_COTTON = 0u;
const uint GARMENT_FABRIC_FAMILY_DENIM = 1u;
const uint GARMENT_FABRIC_FAMILY_WOOL = 2u;
const uint GARMENT_FABRIC_FAMILY_LEATHER = 3u;
const uint GARMENT_FABRIC_FAMILY_LINEN = 4u;
const uint GARMENT_FABRIC_FAMILY_POLYESTER = 5u;
const uint GARMENT_FABRIC_FAMILY_KNITTED = 6u;
const uint GARMENT_FABRIC_FAMILY_RUBBER = 7u;

float gfHash(int x, int y, uint seed) {
    uint h = uint(x) * 374761393u ^ uint(y) * 668265263u ^ seed;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h ^= h >> 16u;
    return float(h & 0x00FFFFFFu) / 16777215.0;
}

float gfValueNoise(vec2 p, uint seed) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 s = f * f * (3.0 - 2.0 * f);
    float a = gfHash(int(i.x), int(i.y), seed);
    float b = gfHash(int(i.x) + 1, int(i.y), seed);
    float c = gfHash(int(i.x), int(i.y) + 1, seed);
    float d = gfHash(int(i.x) + 1, int(i.y) + 1, seed);
    return mix(mix(a, b, s.x), mix(c, d, s.x), s.y);
}

float gfCellularGrain(vec2 p) {
    vec2 cell = floor(p);
    float nearest = 1.0e9;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            vec2 c = cell + vec2(float(ox), float(oy));
            vec2 jitter = vec2(gfHash(int(c.x), int(c.y), 0x1234567u),
                               gfHash(int(c.x), int(c.y), 0x89abcdefu));
            vec2 d = c + jitter - p;
            nearest = min(nearest, dot(d, d));
        }
    }
    return sqrt(nearest);
}

float gfPatternHeight(uint pattern, vec2 uv, float scale) {
    vec2 p = uv * scale;
    if (pattern == GARMENT_FABRIC_PATTERN_PLAIN) {
        vec2 cell = floor(p);
        vec2 f = fract(p) - 0.5;
        float checker = mod(cell.x + cell.y + 1000.0, 2.0) < 1.0 ? 1.0 : -1.0;
        float warp = cos(3.14159265 * f.x);
        float weft = cos(3.14159265 * f.y);
        return 0.5 + 0.28 * checker * warp * weft + 0.06 * (warp + weft);
    } else if (pattern == GARMENT_FABRIC_PATTERN_TWILL) {
        float diag = 0.5 + 0.5 * sin(3.14159265 * (p.x + p.y));
        float ribs = 0.5 + 0.5 * cos(6.2831853 * (p.x - p.y));
        return 0.45 + 0.35 * diag + 0.20 * ribs;
    } else if (pattern == GARMENT_FABRIC_PATTERN_KNIT) {
        float row = floor(p.y);
        vec2 f = vec2(fract(p.x + 0.5 * mod(row, 2.0)) - 0.5,
                      fract(p.y) - 0.5);
        float loopX = 1.0 - min(1.0, abs(f.x) * 2.0);
        float loopY = cos(3.14159265 * f.y);
        return 0.45 + 0.40 * loopX * (0.55 + 0.45 * loopY) +
               0.08 * sin(3.14159265 * f.x);
    } else if (pattern == GARMENT_FABRIC_PATTERN_RIB) {
        float rib = 0.5 + 0.5 * cos(6.2831853 * p.x);
        float stitch = 0.5 + 0.5 * sin(6.2831853 * p.y * 0.35 + 0.3 * rib);
        return 0.35 + 0.45 * rib + 0.12 * stitch;
    } else if (pattern == GARMENT_FABRIC_PATTERN_SYNTHETIC) {
        float weave = sin(6.2831853 * p.x) * sin(6.2831853 * p.y);
        float fine = 0.5 + 0.5 * sin(6.2831853 * (p.x + p.y) * 2.0);
        return 0.5 + 0.16 * weave + 0.10 * fine;
    } else if (pattern == GARMENT_FABRIC_PATTERN_LEATHER) {
        float grain = gfCellularGrain(uv * scale);
        float crease = 1.0 - min(1.0, grain * 2.2);
        float n = gfValueNoise(uv * scale * 3.0, 0x51ed270bu);
        return clamp(0.25 + 0.45 * (1.0 - crease) + 0.25 * n, 0.0, 1.0);
    }
    float large = gfValueNoise(vec2(uv.x * scale * 0.4, uv.y * scale * 1.8),
                               0x27d4eb2fu);
    float fine = gfValueNoise(vec2(uv.x * scale * 2.4, uv.y * scale * 0.8),
                              0x165667b1u);
    float fuzz = gfValueNoise(uv * scale * 7.0, 0x9e3779b9u);
    return clamp(0.35 + 0.30 * large + 0.22 * fine + 0.13 * fuzz, 0.0, 1.0);
}

float gfPatternHeightRotated(uint pattern, vec2 uv, float scale,
                             float orientationDeg) {
    float a = radians(orientationDeg);
    float c = cos(a);
    float s = sin(a);
    vec2 r = vec2(c * uv.x - s * uv.y, s * uv.x + c * uv.y);
    return clamp(gfPatternHeight(pattern, r, scale), 0.0, 1.0);
}

float garmentFabricDetailLod(float distanceMeters, float detailScale) {
    float scale = clamp(detailScale, 0.25, 3.0);
    float d = max(0.0, distanceMeters);
    float nearD = 0.8 * scale;
    float farD = 14.0 * scale;
    float t = clamp((d - nearD) / max(0.01, farD - nearD), 0.0, 1.0);
    float smoothT = t * t * (3.0 - 2.0 * t);
    return 1.0 - 0.75 * smoothT;
}

// Evaluates pattern height/normal/roughness/colour/AO/wear modulation for the
// shared garment fabric parameters. The caller applies the returned values to
// its PBR shading (base colour, roughness, normal perturbation, AO).
void garmentFabricEvaluate(GarmentFabricParams p, vec2 uv,
                           float distanceMeters, out vec3 outBaseColor,
                           out float outRoughness, out float outMetallic,
                           out float outSpecular, out vec3 outNormalOffset,
                           out float outAo, out float outHeight) {
    uint pattern = uint(p.lodParams.z + 0.5);
    float scale = max(0.01, p.patternParams.x);
    float orientation = p.patternParams.y;
    float contrast = p.patternParams.z;
    float h = gfPatternHeightRotated(pattern, uv, scale, orientation);
    float eps = 0.25 / scale;
    float hx0 = gfPatternHeightRotated(pattern, uv - vec2(eps, 0.0), scale,
                                       orientation);
    float hx1 = gfPatternHeightRotated(pattern, uv + vec2(eps, 0.0), scale,
                                       orientation);
    float hy0 = gfPatternHeightRotated(pattern, uv - vec2(0.0, eps), scale,
                                       orientation);
    float hy1 = gfPatternHeightRotated(pattern, uv + vec2(0.0, eps), scale,
                                       orientation);
    float norm = max(1.0e-4, scale * 0.03);
    vec2 n = clamp(-vec2(hx1 - hx0, hy1 - hy0) / (2.0 * eps) * norm * contrast,
                   vec2(-1.0), vec2(1.0));
    float lod = distanceMeters >= 0.0
        ? garmentFabricDetailLod(distanceMeters, p.lodParams.x) : 1.0;
    float smoothHeight = 0.5;
    outHeight = mix(smoothHeight, h, lod);
    outBaseColor = p.colorRoughness.rgb;
    outRoughness = clamp(p.colorRoughness.w +
        (h - 0.5) * 1.5 * p.detailParams.y * contrast * lod, 0.02, 1.0);
    outMetallic = p.surfaceParams.x;
    outSpecular = p.surfaceParams.y;
    outNormalOffset = vec3(n.x * p.surfaceParams.z,
                           n.y * p.surfaceParams.z, 0.0) * lod;
    outAo = clamp(1.0 - (1.0 - mix(1.0, 1.0 - (1.0 - h) * 0.35 * contrast, lod)) *
        p.detailParams.x, 0.0, 1.0);
    float wearNoise = gfValueNoise(uv * scale * 0.15, 0x6a09e667u);
    float wear = clamp(p.detailParams.z * max(0.0, wearNoise - 0.35) * 1.6, 0.0, 1.0) * lod;
    float fade = clamp(p.detailParams.w *
        (0.35 + 0.65 * gfValueNoise(uv * scale * 0.8, 0xbb67ae85u)), 0.0, 1.0) * lod;
    outBaseColor = mix(outBaseColor, outBaseColor * 1.25 + 0.05, fade * 0.35);
    outBaseColor = mix(outBaseColor, outBaseColor * 0.82, wear * 0.25);
    outHeight = clamp(outHeight + wear * 0.08 - fade * 0.03, 0.0, 1.0);
}

#endif
