#version 450

// Video layer fragment shader: samples the material's slot of the dedicated
// video texture array and writes the layer color together with the material's
// blend mode. The post-process composite (Solid -> Water -> Video) decodes the
// alpha channel and applies the blend mode against the composed scene color.
//
// Vertex stage: SolidRendererNoTess.vert (same varyings/interpolants as the
// solid layer). The fragment shader ray-marches the Albedo-derived height field
// and writes the raymarched surface depth, so the video layer has geometric
// relief without a displacement mesh.
//
// Albedo (the current video frame) is the only original texture input. Its
// color is preserved for the material appearance; the additional surface relief
// is generated exclusively from Albedo by the raymarched bump/carving block
// below. Every extraction mode, transformation, contrast, offset, strength and
// world scale is a packed Material parameter edited in the Video Textures
// widget (MaterialProperties::videoBump -> Material SSBO).
//
// The second array (videoDerivedArray) is still sampled for its roughness
// channel; its normal/height channels are no longer used as a normal source.
// The bump height field is the sole source of additional normal variation.

#include "../../includes/SceneBindings.glsl"
#include "../../includes/Locations.glsl"
#include "../../includes/TextureMapping.glsl"

layout(set = 1, binding = 0) uniform sampler2DArray videoArray;
#include "../../includes/VideoBump.glsl"

layout(location = VARY_UV) in vec2 fragUV;
layout(location = VARY_NORMAL) in vec3 fragNormal;
layout(location = VARY_POSWORLD) in vec3 fragPosWorld;
layout(location = VARY_LOCALPOS) in vec3 fragPosWorldOrig;
layout(location = VARY_BRUSHPATCH) flat in ivec3 fragTexIndices;
layout(location = VARY_TEXTURETYPE) flat in ivec3 fragTextureTypes;

// Packed per-frame derived maps (RG normal XY, B bump, A roughness). Only the
// roughness channel feeds the lighting now.
layout(set = 1, binding = 1) uniform sampler2DArray videoDerivedArray;

layout(location = 0) out vec4 outColor;

void main() {
    const int brushIndex = fragTexIndices.x;
    const MaterialNamed mat = materialNamed(materials[brushIndex]);
    // The video slot comes from the per-brush image map when the brush is a
    // Video source; otherwise fall back to the material's textureIndex (-1 keeps
    // the one-material-per-layer behaviour, material index == slot).
    const int slot = brushIsVideo(brushIndex)
        ? brushVideoSlot(brushIndex)
        : (mat.textureIndex >= 0 ? mat.textureIndex : brushIndex);

    // Same coordinate techniques as the solid layer (Triplanar, Projection
    // X/Y/Z, Angular, Custom UV), selected per vertex like the solid path. The
    // albedo colour keeps the material's colour mapping unchanged.
    vec2 uvX, uvY, uvZ;
    vec3 weights;
    computeMaterialUVs(fragTextureTypes.x, brushIndex, fragPosWorldOrig, normalize(fragNormal), fragUV,
                       ubo.triplanarThreshold, ubo.triplanarExponent,
                       uvX, uvY, uvZ, weights);
    const vec2 baseUV = dominantMappingUV(weights, uvX, uvY, uvZ);

    vec2 shadingUV = baseUV;
    vec3 shadingBasePos = fragPosWorldOrig;
    vec3 shadingPos = fragPosWorld;
    const vec3 geomN = normalize(fragNormal);
    vec3 shadingN = geomN;
    float heightTerm = 1.0;
    gl_FragDepth = gl_FragCoord.z;

    // Master switch: when disabled, or the relief is zero, keep the original
    // geometric normal and skip every raymarch/normal sample.
    if (mat.videoBumpEnabled && clamp(mat.videoBumpStrength, 0.0, 4.0) > 0.0 &&
        abs(clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0)) > 1e-6) {
        // Orthonormal world-space surface frame, built from the geometric normal
        // rather than screen-space UV derivatives, so the pattern is stable
        // while the camera moves and free of projection seams.
        const vec3 axis = abs(geomN.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        const vec3 tangent = normalize(cross(axis, geomN));
        const vec3 bitangent = cross(geomN, tangent);
        const int dominantAxis = videoBumpDominantAxis(weights);
        const float heightScale = clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0);
        const float strength = clamp(mat.videoBumpStrength, 0.0, 4.0);

        // ── Ray-marched geometric displacement ─────────────────────────────
        // The video layer has no displacement geometry/tessellation. March the
        // view ray through the generated height field instead: start above the
        // maximum height, step down towards (and through) the base surface, and
        // take the first crossing. The hit base position drives the colour UV,
        // the hit point drives lighting/depth, and the height derivatives at
        // the hit reconstruct the shading normal. Custom UV cannot be
        // re-projected from world space, so it keeps the base surface.
        const bool canRaymarch = fragTextureTypes.x != TEXTURE_MAPPING_CUSTOM;
        const vec3 viewToCamera = normalize(ubo.viewPosition - fragPosWorldOrig);
        const float viewNormal = dot(viewToCamera, geomN);
        if (canRaymarch && viewNormal > 0.15) {
            const float maxHeight = max(2.0 * abs(heightScale * strength), 0.01);
            const float rayStart = maxHeight / viewNormal;
            const float rayEnd = -maxHeight / viewNormal;
            const int kRaySteps = 32;
            const int kRefineSteps = 5;
            const vec3 viewTangent = viewToCamera - geomN * viewNormal;

            float sPrev = rayStart;
            float hPrev = videoBumpHeightForRay(
                videoArray, slot, fragTextureTypes.x, dominantAxis,
                fragPosWorldOrig + sPrev * viewTangent, geomN, mat);
            bool hit = false;
            float sHit = 0.0;
            for (int i = 1; i <= kRaySteps; ++i) {
                const float s = mix(rayStart, rayEnd, float(i) / float(kRaySteps));
                const vec3 samplePos = fragPosWorldOrig + s * viewTangent;
                const float h = videoBumpHeightForRay(
                    videoArray, slot, fragTextureTypes.x, dominantAxis,
                    samplePos, geomN, mat);
                const float diff = s * viewNormal - h;
                if (diff <= 0.0) {
                    // Bisect the crossing between the previous and current
                    // samples; the height field can be discontinuous, so a
                    // fixed number of bisections is used.
                    float a = sPrev;
                    float b = s;
                    for (int k = 0; k < kRefineSteps; ++k) {
                        const float m = 0.5 * (a + b);
                        const float hm = videoBumpHeightForRay(
                            videoArray, slot, fragTextureTypes.x, dominantAxis,
                            fragPosWorldOrig + m * viewTangent, geomN, mat);
                        const float dm = m * viewNormal - hm;
                        if (dm > 0.0) a = m; else b = m;
                    }
                    sHit = 0.5 * (a + b);
                    hit = true;
                    break;
                }
                sPrev = s;
            }
            if (hit) {
                shadingBasePos = fragPosWorldOrig + sHit * viewTangent;
                const float hitHeight = videoBumpHeightForRay(
                    videoArray, slot, fragTextureTypes.x, dominantAxis,
                    shadingBasePos, geomN, mat);
                // The ray point and the height-field surface agree at the hit.
                shadingPos = shadingBasePos + geomN * hitHeight;
                shadingUV = videoBumpColorUVAt(
                    fragTextureTypes.x, dominantAxis, shadingBasePos, geomN, fragUV, mat);
            }
        }

        // Shading derivatives of the same height field at the ray-march hit (or
        // the base surface when no crossing was found).
        const float eps = clamp(mat.videoBumpSpatialScale, 0.1, 1000.0) * 0.10;
        const float hTp = videoBumpHeightForRay(
            videoArray, slot, fragTextureTypes.x, dominantAxis,
            shadingBasePos + tangent * eps, geomN, mat);
        const float hTm = videoBumpHeightForRay(
            videoArray, slot, fragTextureTypes.x, dominantAxis,
            shadingBasePos - tangent * eps, geomN, mat);
        const float hBp = videoBumpHeightForRay(
            videoArray, slot, fragTextureTypes.x, dominantAxis,
            shadingBasePos + bitangent * eps, geomN, mat);
        const float hBm = videoBumpHeightForRay(
            videoArray, slot, fragTextureTypes.x, dominantAxis,
            shadingBasePos - bitangent * eps, geomN, mat);
        const float dHdu = (hTp - hTm) / (2.0 * eps);
        const float dHdv = (hBp - hBm) / (2.0 * eps);

        // Normalized height at the fragment for the ambient term. The mean of
        // the four central taps reuses the neighbour samples already fetched.
        const float hCenter = 0.25 * (hTp + hTm + hBp + hBm);
        const float normalizedHeight = hCenter / (heightScale * strength);
        heightTerm = mix(0.85, 1.0, clamp(normalizedHeight, 0.0, 1.0));

        // Positive heights raise along geomN; a negative world scale carves.
        shadingN = normalize(geomN - tangent * dHdu - bitangent * dHdv);
    }

    // The conversion compute shader stores linear-space RGBA8, matching the
    // albedo arrays and the linear scene color the composite blends against.
    const vec3 albedo = texture(videoArray, vec3(shadingUV, float(slot))).rgb;
    const float roughness = clamp(
        textureLod(videoDerivedArray, vec3(shadingUV, float(slot)), 0.0).a, 0.0, 1.0);

    // Default material lighting. The raymarched position feeds the view vector
    // and depth; the reconstructed normal feeds every normal-dependent term.
    const vec3 toLight = normalize(-ubo.lightDirection);
    const float ndl = max(dot(shadingN, toLight), 0.0);
    const vec3 viewDir = normalize(ubo.viewPosition - shadingPos);
    const vec3 halfDir = normalize(toLight + viewDir);
    const float specPower = mix(max(mat.shininess, 1.0), 1.0, roughness * mat.roughnessFactor);
    const float specular = pow(max(dot(shadingN, halfDir), 0.0), specPower) * mat.specularStrength;
    const vec3 lit = albedo * (mat.ambientFactor * heightTerm + ubo.lightColor * ndl) +
                     ubo.lightColor * specular;

    // Match the video layer depth to the raymarched surface so the composite
    // and the in-layer depth test see the geometric relief.
    const vec4 clip = ubo.viewProjection * vec4(shadingPos, 1.0);
    gl_FragDepth = clip.z / clip.w;

    // Alpha encodes the blend mode: (mode + 1) / 32, 0 means "no video" (the
    // attachment is cleared to 0 and untouched pixels stay transparent to the
    // composite).
    outColor = vec4(lit, (float(mat.blendMode) + 1.0) / 32.0);
}
