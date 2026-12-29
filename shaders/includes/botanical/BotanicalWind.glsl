#ifndef BOTANICAL_WIND_GLSL
#define BOTANICAL_WIND_GLSL

// Spatially coherent procedural wind field shared by vegetation shaders.
// Pure functions of world XZ/time: no per-chunk state, so neighbouring chunks
// and LOD levels evaluate identical wind conditions.

float botanicalWindSmooth(float x, float z, float seed) {
    return 0.55 * sin(x * 0.31 + z * 0.17 + seed) +
           0.30 * sin(x * 0.83 - z * 0.61 + seed * 2.1) +
           0.15 * cos(x * 1.71 + z * 1.13 - seed * 0.7);
}

// Returns xyz = world-space wind velocity, w = normalized gust proximity.
vec4 botanicalWindField(vec2 xz, float time, vec2 direction, float speed,
                        float gustStrength, float gustFrequency,
                        float gustWavelength, float turbulence,
                        float shelter, float stormFactor) {
    vec2 dir = dot(direction, direction) > 1e-8 ? normalize(direction)
                                                : vec2(1.0, 0.0);
    float frontPhase = time * gustFrequency * 6.2831853 -
                       dot(xz, dir) / max(gustWavelength, 0.1) * 6.2831853;
    float front = 0.5 + 0.5 * sin(frontPhase +
        botanicalWindSmooth(xz.x * 0.05, xz.y * 0.05, 1.3) * 0.65);
    float pulse = front * front;
    float gust = 0.55 + gustStrength * pulse + stormFactor * 0.35 * pulse;
    float t1 = botanicalWindSmooth(xz.x * 0.08 + 2.0, xz.y * 0.08 - 1.0,
                                   time * 1.7 + 2.1);
    float t2 = botanicalWindSmooth(xz.x * 0.19 - 5.0, xz.y * 0.19 + 4.0,
                                   time * 2.9 + 5.7);
    float turb = (t1 * 0.65 + t2 * 0.35) * turbulence;
    float attenuation = (1.0 - clamp(shelter, 0.0, 0.92) * 0.72);
    float windSpeed = max(0.0, speed * gust) * attenuation;
    float wobble = turb * 0.22;
    vec2 wd = vec2(dir.x * cos(wobble) - dir.y * sin(wobble),
                   dir.x * sin(wobble) + dir.y * cos(wobble));
    vec2 lateral = vec2(-wd.y, wd.x);
    vec3 vel = vec3(wd.x, 0.0, wd.y) * windSpeed +
               vec3(lateral.x, 0.0, lateral.y) *
                   (turb * speed * 0.45 * (1.0 - clamp(shelter, 0.0, 1.0)));
    return vec4(vel, pulse);
}

// Hierarchical branch local sway amplitude for level stiffness:
// 0 trunk, 1 primary, 2 secondary, 3 tertiary, 4 fine.
float botanicalBranchSway(float length, float radius, float stiffness,
                          float flexibility, float damping, float speed,
                          float exposure) {
    float geom = clamp(length * 2.2, 0.15, 2.5) /
                 clamp(radius * 16.0, 0.35, 4.0);
    float amp = speed * flexibility * (1.0 - clamp(stiffness, 0.0, 1.0)) *
                damping * geom * clamp(exposure, 0.25, 1.0) * 0.45;
    return min(amp, 0.6);
}

// Local leaf/cluster flutter phase coherent with branch phase and wind.
float botanicalLeafFlutter(float phase, float time, float frequency,
                           float amplitude, float windSpeed) {
    return sin(time * frequency * 6.2831853 + phase) * amplitude * windSpeed;
}

#endif // BOTANICAL_WIND_GLSL
