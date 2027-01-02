#ifndef SOLID_ENERGY_SPECULAR_GLSL
#define SOLID_ENERGY_SPECULAR_GLSL

// Shared physically based direct specular lobe for dielectric and metallic
// surfaces. Replaces the historical unnormalised white pow(N.R, specPower)
// lobe (amplitude 0.50 independent of roughness) with:
//  * dielectric F0 from the material specularStrength (~0.04 for matte
//    architectural materials) or albedo-tinted F0 for metals;
//  * Schlick Fresnel grazing response;
//  * a cosine-power half-vector lobe normalised so its hemisphere integral is
//    bounded by F0, with roughness widening the lobe and N.L energy coupling;
//  * a bounded peak normalization for very smooth metal/glass lobes so delta
//    lights do not produce extreme highlight spikes under ACES.
vec3 energyConservingDirectSpecular(vec3 N, vec3 V, vec3 L, vec3 albedo,
                                    float roughness, float shininess,
                                    float specularStrength, float metallic) {
    const float PI = 3.14159265359;
    float ndl = max(dot(N, L), 0.0);
    if (ndl <= 0.0) return vec3(0.0);
    vec3 H = normalize(V + L);
    float ndh = max(dot(N, H), 0.0);
    float vdh = max(dot(V, H), 0.0);
    float rough = clamp(roughness, 0.02, 1.0);
    float n = max(mix(max(shininess, 1.0), 2.0, rough), 1.0);
    float norm = min((n + 2.0) / (2.0 * PI), 8.0);
    float lobe = pow(ndh, n) * norm;
    vec3 f0 = mix(vec3(clamp(specularStrength, 0.0, 1.0)),
                  clamp(albedo, 0.0, 1.0), clamp(metallic, 0.0, 1.0));
    vec3 fresnel = f0 + (vec3(1.0) - f0) * pow(1.0 - vdh, 5.0);
    return fresnel * lobe * ndl;
}

#endif
