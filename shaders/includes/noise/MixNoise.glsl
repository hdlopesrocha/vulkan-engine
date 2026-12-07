#ifndef MIX_NOISE_GLSL
#define MIX_NOISE_GLSL

// Precomputed seamless noise sampled by the two material mixing levels.
// One R8 slice per field, uploaded once by services/NoiseTextureLibrary.
layout(set = 0, binding = 14) uniform sampler2DArray mixNoiseArray;

// Pick the 2D projection that matches the surface orientation, so a cliff does
// not stretch the blend pattern and the mask stays consistent with the
// triplanar texture mapping (world-space, chunk-independent).
vec2 mixNoiseProject(vec3 worldPos, vec3 geomN) {
    vec3 a = abs(geomN);
    if (a.y >= a.x && a.y >= a.z) return worldPos.xz;
    if (a.x >= a.z) return worldPos.zy;
    return worldPos.xy;
}

// One shaped fBm mask in [0,1].
//   noise  = {layer, scale, offsetX, offsetY}
//   blend  = {intensity, contrast, width, octaves}
//   height = {influence, min, max, persistence} (height gate is applied by the
//            caller; persistence is reused here as the octave falloff)
// `coordIndex` decorrelates the second partition coordinate used by >2-way
// mixes without uploading a second texture.
float mixNoiseShaped(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend,
                     vec4 height, float coordIndex) {
    vec2 p = mixNoiseProject(worldPos, geomN) * max(noise.y, 1.0e-5) +
             noise.zw;
    p += vec2(coordIndex * 37.17, coordIndex * -19.31);

    float layer = clamp(noise.x, 0.0,
                        float(max(textureSize(mixNoiseArray, 0).z - 1, 1)));
    int octaves = clamp(int(blend.w + 0.5), 1, 4);
    float sum = 0.0;
    float norm = 0.0;
    float amplitude = 1.0;
    float frequency = 1.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= octaves) break;
        sum += amplitude *
               texture(mixNoiseArray, vec3(p * frequency, layer)).r;
        norm += amplitude;
        frequency *= 2.03;
        amplitude *= clamp(height.w, 0.0, 1.0);
    }
    float n = sum / max(norm, 1.0e-5);

    // Contrast around the 0.5 midpoint, then width controls the transition
    // band (small width = crisp seam, large width = soft interpenetration).
    n = clamp((n - 0.5) * max(blend.y, 0.0) + 0.5, 0.0, 1.0);
    float halfWidth = clamp(blend.z, 0.001, 1.0) * 0.5;
    n = smoothstep(0.5 - halfWidth, 0.5 + halfWidth, n);

    // Intensity 0 collapses the mask to the first entry, which makes both
    // levels fall back to the assigned material without a shader branch.
    return clamp(n * clamp(blend.x, 0.0, 1.0), 0.0, 1.0);
}

#endif // MIX_NOISE_GLSL
