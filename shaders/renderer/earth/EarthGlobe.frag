#version 450

// Persistent Level-A global Earth spherical representation pass.
//
// Full-screen analytic radial-graph ray march over the compact deterministic
// global map built by EarthGlobalRepresentation (R=elevation metres,
// G=surface class id, B=water depth metres, A=moisture). The complete planet
// is rendered from this representation with zero octree terrain chunks: ocean
// follows the R=6371 km sea-level sphere, land follows elevation + healthy
// normals from the map gradient, material classes are shaded procedurally and
// directional sun lighting matches the scene UBO. Local refined octree chunks
// are drawn by the existing octree raymarcher and depth-test against/over this
// global fallback; no separate water or terrain engine is introduced.

#include "../../ubo/EarthGlobeUniform.glsl"

layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform EarthGlobeFrame {
    EarthGlobeUniform eg;
};

layout(set = 0, binding = 1) uniform sampler2D earthGlobalMap;

const float PI = 3.14159265358979323846;

vec3 quatRotate(vec4 q, vec3 v) {
    // q = (x, y, z, w), unit quaternion.
    vec3 u = q.xyz;
    float w = q.w;
    return v + 2.0 * cross(u, cross(u, v) + w * v);
}

vec3 toPlanetFixed(vec3 local) {
    vec3 p = local - eg.planetCenterRadius.xyz;
    // Inverse rotation: conjugate quaternion (-xyz, w).
    return quatRotate(vec4(-eg.orientation.xyz, eg.orientation.w), p);
}

vec3 toLocal(vec3 planetFixed) {
    vec3 p = quatRotate(eg.orientation, planetFixed);
    return p + eg.planetCenterRadius.xyz;
}

vec2 directionToUv(vec3 dir) {
    float u = atan(dir.z, dir.x) / (2.0 * PI) + 0.5;
    float v = asin(clamp(dir.y, -1.0, 1.0)) / PI + 0.5;
    return vec2(u, v);
}

vec4 sampleMapDir(vec3 dir) {
    return texture(earthGlobalMap, directionToUv(dir));
}

bool classIsWater(float cls) {
    int c = int(floor(cls + 0.5));
    return c == 0 || c == 1 || c == 9 || c == 10;
}

// Visual surface radius above the reference sphere for the direction: ocean
// classes below sea level sit on the curved sea-level sphere; all other
// classes follow the elevation field (lakes/rivers stay on their land basin).
float surfaceHeight(vec3 dir, out vec4 texel) {
    texel = sampleMapDir(dir);
    const float seaLevel = eg.reliefParams.y;
    if (texel.x <= seaLevel && classIsWater(texel.y)) return seaLevel;
    return texel.x;
}

float earthField(vec3 planetFixed, out vec3 outDir, out vec4 outTexel) {
    float r = length(planetFixed);
    outDir = r > 1.0e-3 ? planetFixed / r : vec3(0.0, 1.0, 0.0);
    float h = surfaceHeight(outDir, outTexel);
    const float lip = 1.75; // conservative global-map Lipschitz divisor
    return (r - eg.planetCenterRadius.w - h) / lip;
}

bool raySphere(vec3 ro, vec3 rd, float radius, out float tNear, out float tFar) {
    float b = dot(ro, rd);
    float c = dot(ro, ro) - radius * radius;
    float h = b * b - c;
    if (h < 0.0) { tNear = 0.0; tFar = 0.0; return false; }
    float s = sqrt(max(h, 0.0));
    tNear = -b - s;
    tFar = -b + s;
    return tFar > 0.0;
}

vec3 classAlbedo(float cls, float elevation, float moisture, float waterDepth) {
    int c = int(floor(cls + 0.5));
    if (c == 0) {
        float depthMix = clamp(1.0 - waterDepth / 4200.0, 0.0, 1.0);
        return mix(vec3(0.040, 0.150, 0.340), vec3(0.060, 0.200, 0.420), depthMix);
    }
    if (c == 1) return vec3(0.080, 0.310, 0.470);
    if (c == 2) return vec3(0.700, 0.610, 0.420);
    if (c == 3) return mix(vec3(0.240, 0.380, 0.140), vec3(0.320, 0.460, 0.160), moisture);
    if (c == 4) return vec3(0.045, 0.190, 0.070);
    if (c == 5) return vec3(0.720, 0.560, 0.310);
    if (c == 6) return mix(vec3(0.300, 0.270, 0.240), vec3(0.460, 0.430, 0.390), moisture);
    if (c == 7) return vec3(0.850, 0.900, 0.950);
    if (c == 8) return mix(vec3(0.420, 0.340, 0.210), vec3(0.520, 0.450, 0.280), moisture);
    if (c == 9) return vec3(0.090, 0.310, 0.490);
    if (c == 10) return vec3(0.070, 0.270, 0.460);
    return vec3(0.3);
}

float classRoughness(float cls) {
    int c = int(floor(cls + 0.5));
    if (c <= 1 || c == 9 || c == 10) return 0.18;
    if (c == 2) return 0.85;
    if (c == 4) return 0.90;
    if (c == 7) return 0.55;
    return 0.80;
}

void main() {
    // Reconstruct the camera ray from the explicit camera basis/tan-half-FOV
    // instead of inverting the very-far-space view-projection matrix: with
    // near=0.1 m and a 32,000 km far plane the float32 inverse w term loses
    // all precision near the horizon/limb. The basis form is exact at every
    // distance (space globe and near-surface local views).
    vec2 extent = max(eg.viewportSize.xy, vec2(1.0));
    vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;
    vec3 roLocal = eg.cameraPosTime.xyz;
    // Vulkan projection Y flip: positive ndc.y maps to -camera up.
    vec3 rdLocal = normalize(
        eg.cameraForwardTanY.xyz +
        eg.cameraRightTanX.xyz * (ndc.x * eg.cameraRightTanX.w) -
        eg.cameraUp.xyz * (ndc.y * eg.cameraForwardTanY.w));
    vec3 ro = toPlanetFixed(roLocal);
    vec3 rd = normalize(quatRotate(vec4(-eg.orientation.xyz, eg.orientation.w), rdLocal));

    const float R = eg.planetCenterRadius.w;
    const float maxRelief = eg.reliefParams.x;
    const float boundRadius = R + maxRelief + 64.0;
    float rCam = length(ro);
    vec3 camDir = rCam > 1.0e-3 ? ro / rCam : vec3(0.0, 0.0, 1.0);
    vec3 camDummyDir;
    vec4 camDummyTexel;
    // Inside or below the global surface (underwater/underground camera):
    // skip the global fallback so local octree/water geometry owns the view.
    if (earthField(ro, camDummyDir, camDummyTexel) < 0.0) discard;

    float tNear = 0.0;
    float tFar = 0.0;
    float t = 0.0;
    if (rCam > boundRadius) {
        if (!raySphere(ro, rd, boundRadius, tNear, tFar)) discard;
        t = max(tNear, 0.0);
    } else {
        t = 0.0;
        tFar = rCam + boundRadius + 128.0;
    }

    const int maxSteps = int(clamp(eg.renderParams.y, 16.0, 256.0));
    bool hit = false;
    vec3 hitPos = vec3(0.0);
    vec3 hitDir = vec3(0.0);
    vec4 hitTexel = vec4(0.0);
    for (int i = 0; i < 192; ++i) {
        if (i >= maxSteps) break;
        vec3 p = ro + rd * t;
        vec3 dir = vec3(0.0, 1.0, 0.0);
        vec4 texel = vec4(0.0);
        float d = earthField(p, dir, texel);
        float eps = max(2.0, t * 3.0e-7);
        if (d <= eps) {
            hit = true;
            hitPos = p;
            hitDir = dir;
            hitTexel = texel;
            break;
        }
        t += max(d * 0.72, eps * 0.5);
        if (t > tFar) break;
    }
    if (!hit) discard;

    // Surface classification and stable planet-fixed normal.
    float elevation = hitTexel.x;
    float classId = hitTexel.y;
    float waterDepth = hitTexel.z;
    float moisture = hitTexel.w;
    const float seaLevel = eg.reliefParams.y;
    bool oceanWater = elevation <= seaLevel && classIsWater(classId);
    // Refined local octree terrain owns land inside active refinement spheres
    // (exact procedural SDF vs compact map); suppress the compact global land
    // surface there so it never z-fights or double-covers local detail.
    // Global ocean (curved sea-level sphere) is never suppressed and still
    // covers local ocean-floor terrain cleanly.
    if (!oceanWater) {
        const int refinedCount = int(eg.renderParams.w + 0.5);
        for (int ri = 0; ri < 8; ++ri) {
            if (ri >= refinedCount) break;
            vec4 sphere = eg.refinedTerrainRegions[ri];
            if (sphere.w > 0.0 && distance(hitPos, sphere.xyz) <
                    sphere.w * 0.995) discard;
        }
    }
    vec3 normal = hitDir;
    if (!oceanWater) {
        vec3 east = normalize(cross(hitDir,
            abs(hitDir.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
        vec3 north = normalize(cross(hitDir, east));
        float du = 1.0 / max(eg.reliefParams.z, 1.0);
        float dv = 1.0 / max(eg.reliefParams.w, 1.0);
        float lon = atan(hitDir.z, hitDir.x);
        float lat = asin(clamp(hitDir.y, -1.0, 1.0));
        // Sample neighbour directions ~1.5 texels away for a stable gradient.
        vec2 uv = vec2(lon / (2.0 * PI) + 0.5, lat / PI + 0.5);
        vec2 uvE = uv + vec2(du * 1.5, 0.0);
        vec2 uvN = uv + vec2(0.0, dv * 1.5);
        vec3 dirE = vec3(cos(lat) * cos((uvE.x - 0.5) * 2.0 * PI),
                         sin(lat),
                         cos(lat) * sin((uvE.x - 0.5) * 2.0 * PI));
        vec3 dirN = vec3(cos((uvN.y - 0.5) * PI) * cos(lon),
                         sin((uvN.y - 0.5) * PI),
                         cos((uvN.y - 0.5) * PI) * sin(lon));
        vec4 eTex;
        vec4 nTex;
        float hBase = surfaceHeight(hitDir, hitTexel);
        float hE = surfaceHeight(dirE, eTex);
        float hN = surfaceHeight(dirN, nTex);
        float stepE = acos(clamp(dot(hitDir, dirE), -1.0, 1.0)) * R;
        float stepN = acos(clamp(dot(hitDir, dirN), -1.0, 1.0)) * R;
        float slopeE = (hE - hBase) / max(stepE, 1.0);
        float slopeN = (hN - hBase) / max(stepN, 1.0);
        normal = normalize(hitDir - east * slopeE - north * slopeN);
    }

    vec3 localHit = toLocal(hitPos);
    vec4 clip = eg.viewProjection * vec4(localHit, 1.0);
    if (clip.w <= 1.0e-6) discard;
    // Clamp strictly below the cleared 1.0 miss sentinel: the existing trace
    // pass contract keeps far/global hits depth-testable against cleared
    // depth even with a very small near plane and astronomical far plane.
    gl_FragDepth = clamp(clip.z / clip.w, 0.0, 0.999999);

    vec3 sunDir = normalize(eg.sunDirectionIntensity.xyz +
                            (length(eg.sunDirectionIntensity.xyz) < 1.0e-4
                                 ? vec3(0.0, 1.0, 0.0)
                                 : vec3(0.0)));
    float sunIntensity = max(eg.sunDirectionIntensity.w, 0.0);
    vec3 sunRadiance = eg.sunColor.rgb * sunIntensity;
    float ambientStrength = max(eg.sunColor.w, 0.0);
    vec3 viewDir = normalize(ro - hitPos);
    vec3 albedo = classAlbedo(classId, elevation, moisture, waterDepth);
    float roughness = classRoughness(classId);

    // Subtle deterministic large-scale variation so procedural continents do
    // not read as flat colour bands.
    float variation = 0.92 + 0.08 * sin(hitDir.x * 23.0 + hitDir.y * 17.0) *
                                  sin(hitDir.z * 29.0);
    albedo *= variation;

    float ndl = max(dot(normal, sunDir), 0.0);
    vec3 lit = albedo * (ambientStrength * vec3(0.35, 0.42, 0.55) +
                         sunRadiance * ndl);

    if (oceanWater) {
        vec3 halfVec = normalize(sunDir + viewDir);
        float ndh = max(dot(normal, halfVec), 0.0);
        float shininess = mix(24.0, 220.0, 1.0 - roughness);
        float spec = pow(ndh, shininess) * (0.35 + 0.65 * (1.0 - roughness));
        float fresnel = pow(1.0 - max(dot(normal, viewDir), 0.0), 5.0);
        vec3 skyTint = vec3(0.20, 0.34, 0.52) * (0.20 + 0.80 * ndl);
        // Subsurface/ambient ocean scatter keeps the curved sea readable even
        // on the shadowed side; a simple optical stand-in, not atmosphere.
        lit += albedo * (0.35 + 0.35 * ndl);
        lit += skyTint * fresnel * 0.55 + sunRadiance * spec * 0.9;
    } else {
        float snowGlint = classId > 6.5 && classId < 7.5 ? 0.15 : 0.0;
        lit += sunRadiance * snowGlint * pow(max(dot(normal, sunDir), 0.0), 2.0) *
               vec3(0.9, 0.95, 1.0);
    }

    // Gentle limb brightening on the lit side for a clear planetary
    // silhouette against space (not an atmospheric scattering simulation).
    float limb = pow(1.0 - max(dot(hitDir, viewDir), 0.0), 3.0);
    lit += sunRadiance * limb * ndl * vec3(0.05, 0.10, 0.18);

    outColor = vec4(max(lit, vec3(0.0)), 1.0);
}
