#ifndef PROCEDURAL_PREVIEW_GLSL
#define PROCEDURAL_PREVIEW_GLSL

// Shared fixed-light material preview used by both the generator's combined
// preview pass and the Test Scene material-picker thumbnail pass. Inputs are
// linear channels from the shared 3D material evaluator; the output applies
// the display gamma. Keeping the light and BRDF term here guarantees the
// 64x64 picker sample and the widget's full-resolution preview agree.

// Tangent-space slope factor shared with ProceduralTextureNormal.comp; the
// height derivative is already scaled by texture extent.
const float kProceduralPreviewNormalScale = 0.016;

vec3 procPreviewLighting(vec3 albedo, vec3 normalEncoded, float roughness,
                         float ao) {
    const vec3 nrm = normalEncoded * 2.0 - 1.0;
    const float nLen = length(nrm);
    const vec3 n = (nLen > 1.0e-5) ? nrm / nLen : vec3(0.0, 0.0, 1.0);
    const vec3 L = normalize(vec3(0.45, 0.65, 0.55));
    const vec3 V = vec3(0.0, 0.0, 1.0);
    const vec3 H = normalize(L + V);
    const float ndl = max(dot(n, L), 0.0);
    const float rough = clamp(roughness, 0.02, 1.0);
    const float occlusion = clamp(ao, 0.0, 1.0);
    const float specPower = mix(48.0, 4.0, rough);
    const float spec = pow(max(dot(n, H), 0.0), specPower) *
                       (1.0 - rough) * 0.55;
    const vec3 ambient = albedo * (0.26 * occlusion);
    const vec3 diffuse = albedo * (0.90 * ndl);
    const vec3 color = clamp(ambient + diffuse + vec3(spec), 0.0, 1.0);
    return pow(color, vec3(1.0 / 2.2));
}

#endif // PROCEDURAL_PREVIEW_GLSL
