#ifndef AUTOMOTIVE_BRDF_GLSL
#define AUTOMOTIVE_BRDF_GLSL

// Energy-conscious automotive BRDF shared by the SDF raymarch solid shading
// path. Base lobe: microfacet Cook-Torrance (GGX distribution, Smith
// masking-shadowing, Schlick Fresnel). Clearcoat: a second dielectric GGX
// lobe whose Fresnel reflection attenuates the base lobe so the coat cannot
// add an unattenuated highlight on top. Non-vehicle surfaces never enter this
// path (guarded by isAutomotiveMaterialBase on the material slot).

const float AUTO_PI = 3.141592653589793;

float autoD_GGX(float NoH, float alpha) {
    const float a2 = max(alpha * alpha, 1.0e-4);
    const float denom = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (AUTO_PI * denom * denom + 1.0e-5);
}

// Height-correlated Smith visibility term (already divided by 4*NoL*NoV).
float autoV_SmithGGX(float NoV, float NoL, float alpha) {
    const float a2 = max(alpha * alpha, 1.0e-4);
    const float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    const float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1.0e-5);
}

vec3 autoF_Schlick(vec3 f0, float cosTheta) {
    const float f = pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
    return f0 + (vec3(1.0) - f0) * f;
}

float autoF_SchlickScalar(float f0, float cosTheta) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Subtle high-frequency metallic/flake variation, evaluated at world scale
// with a screen-space footprint fade so it never aliases into noise at the
// active SDF tile resolution.
float autoMicroVariation(vec3 p, float amount, float pixelWorld) {
    if (amount <= 0.001) return 0.0;
    const vec3 q = p * 92.0;
    const float n = sin(q.x * 1.7 + q.y * 2.3) * sin(q.z * 2.9 - q.y * 1.1) *
                    sin((q.x + q.z) * 3.1);
    const float footprintFade = clamp(0.012 / max(pixelWorld, 1.0e-5), 0.0, 1.0);
    return clamp(n * amount * footprintFade, -0.6, 0.6);
}

// Direct light contribution of one automotive surface point. Returns the
// combined diffuse+specular radiance (not yet multiplied by shadow/lit/NoL;
// callers add radiance * lit * NoL). The PI factor converts the microfacet
// BRDF's 1/PI normalization to the engine's legacy radiance convention.
vec3 autoEvaluateDirect(AutomotiveMaterial a, vec3 N, vec3 V, vec3 L,
                        vec3 albedo, float micro) {
    const float NoL = max(dot(N, L), 0.0);
    if (NoL <= 0.0) return vec3(0.0);
    const float NoV = max(dot(N, V), 1.0e-4);
    const vec3 H = normalize(L + V);
    const float NoH = max(dot(N, H), 0.0);
    const float VoH = max(dot(V, H), 0.0);
    const float rough = clamp(a.roughness + micro * 0.06, 0.03, 1.0);
    const float alpha = rough * rough;
    vec3 baseAlb = clamp(albedo * (1.0 + micro * 0.12), 0.0, 1.0);
    const vec3 f0 = mix(vec3(a.f0), baseAlb, a.metallic);
    const vec3 F = autoF_Schlick(f0, VoH);
    const float D = autoD_GGX(NoH, alpha);
    const float Vis = autoV_SmithGGX(NoV, NoL, alpha);
    const vec3 baseSpec = D * Vis * F;
    const vec3 diffuse = baseAlb * ((1.0 - a.metallic) / AUTO_PI) * (1.0 - a.transmission);

    // Clearcoat: dielectric GGX lobe with fixed IOR 1.5 F0 (0.04). Its
    // view-angle Fresnel reflection attenuates the base diffuse and specular.
    float ccWeight = a.clearcoat;
    vec3 ccSpec = vec3(0.0);
    float ccAtten = 1.0;
    if (ccWeight > 0.001) {
        const float ccRough = clamp(a.clearcoatRoughness + abs(micro) * 0.015, 0.02, 1.0);
        const float ccAlpha = ccRough * ccRough;
        const float Dcc = autoD_GGX(NoH, ccAlpha);
        const float Vcc = autoV_SmithGGX(NoV, NoL, ccAlpha);
        const float Fcc = autoF_SchlickScalar(0.04, VoH);
        ccSpec = vec3(Dcc * Vcc * Fcc * ccWeight);
        const float FccView = autoF_SchlickScalar(0.04, NoV);
        ccAtten = 1.0 - ccWeight * FccView;
    }
    const vec3 spec = baseSpec * ccAtten + ccSpec;
    // Clamp extreme grazing/firefly peaks (stable at roughness extremes).
    return clamp((diffuse + spec) * AUTO_PI, vec3(0.0), vec3(40.0));
}

// Environment reflection colour for the automotive surface. `sky` is the
// procedural sky sample along the mirror direction, `skyAverage` the rough
// prefiltered average. Returns the final reflected radiance (base + coat).
vec3 autoEvaluateEnvironment(AutomotiveMaterial a, vec3 N, vec3 V, vec3 sky,
                             vec3 skyAverage, vec3 albedo, float micro) {
    const float NoV = max(dot(N, V), 1.0e-4);
    const float rough = clamp(a.roughness + micro * 0.06, 0.03, 1.0);
    vec3 baseAlb = clamp(albedo * (1.0 + micro * 0.12), 0.0, 1.0);
    const vec3 f0 = mix(vec3(a.f0), baseAlb, a.metallic);
    const vec3 Fbase = autoF_Schlick(f0, NoV);
    const vec3 basePrefilter = mix(sky, skyAverage, clamp(rough * rough, 0.0, 0.85));
    vec3 result = basePrefilter * Fbase * (1.0 - a.metallic * 0.0);
    if (a.clearcoat > 0.001) {
        const float ccRough = clamp(a.clearcoatRoughness + abs(micro) * 0.015, 0.02, 1.0);
        const float Fcc = autoF_SchlickScalar(0.04, NoV);
        const vec3 coatPrefilter = mix(sky, skyAverage, clamp(ccRough * ccRough, 0.0, 0.8));
        result = result * (1.0 - a.clearcoat * Fcc) +
                 coatPrefilter * (Fcc * a.clearcoat);
    }
    if (a.transmission > 0.001) {
        // Glass reflects a stronger grazing Fresnel while transmitting the
        // tint through its alpha layer in the transparent continuation path.
        result *= mix(1.0, 1.35, a.transmission);
    }
    // Metallic base albedo darkening compensation keeps painted metals from
    // collapsing to black when the studio sky is dim.
    result *= mix(1.0, 0.75 + 0.5 * max(dot(baseAlb, vec3(0.333)), 0.0), a.metallic);
    return clamp(result, vec3(0.0), vec3(16.0));
}

#endif // AUTOMOTIVE_BRDF_GLSL
