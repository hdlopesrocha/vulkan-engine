
#include "../../types/WaterParamsNamed.glsl"
#include "../weather/SkyView.glsl"
#include "../noise/Perlin.glsl"
#include "../weather/Clouds.glsl"
#include "../weather/Snow.glsl"
#include "../weather/Foliage.glsl"
#include "../TextureMapping.glsl"
// Snow coverage computed by the raymarch hit (base-normal driven). The raster
// path leaves this at -1 and computes it from the geometry normal below.
#ifndef FRAG_SNOW_COVERAGE_DECLARED
#define FRAG_SNOW_COVERAGE_DECLARED
float fragSnowCoverage = -1.0;
#endif
// Solid (terrain) surface shading — extracted from SolidRenderer.frag so the
// fragment entry point stays a thin dispatcher (see Phase-1 water-in-main
// migration). Writes the global outColor; early returns (debug views,
// shadow fast path callers) behave exactly as before.
// Requires: ubo, textures, varyings, shadows, triplanar, hsv (as declared
// by SolidRenderer.frag before this include).
void shadeSolidSurface(vec3 geomNormalOverride) {
    // Texture indices, optionally overridden by PAINT/REMOVE mode
    ivec3 texIndices = fragTexIndices;
    vec3 hsvColor = fragHSV;
    float brushRedFade = 0.0;
    bool isPaintMode = ubo.brushMode > 1u;
    bool isRemoveMode = ubo.brushMode == 1u;
    if (isPaintMode || isRemoveMode) {
        // Direct SDF intersection: the fragment is inside the brush volume
        // when the brush field is negative at its world position. This is the
        // exact evaluation the brush preview raymarches, so preview and
        // painted result always agree (sweep + effects included).
        if (brushInsideBounds(fragPosWorld) && brushDistance(fragPosWorld) < 0.0) {
            int brushTexIndex = clamp(int(brush.xFlags.z), 0,
                                      max(textureSize(albedoArray, 0).z - 1, 0));
            texIndices = ivec3(brushTexIndex);
            // Override vertex HSV with the brush's HSV so painted areas get the brush tint
            hsvColor = brush.xHsv.xyz;
            if (isRemoveMode) {
                brushRedFade = (sin(ubo.brushPhase * 6.28318) + 1.0) * 0.5;
            }
        }
    }

    // Use the three tex indices and barycentric weights provided by the TES for blending
    vec3 w = fragTexWeights;
    vec2 uv = fragUV;
    bool usedTriplanar = false;

    // Geometry normal (world-space) and geometric face normal from derivatives.
    // A raymarched caller may either pass its analytic SDF normal or zero; zero
    // differentiates the marched hit positions exactly like the raster path
    // differentiates its displaced triangles (the raymarch uses zero for full
    // parity, including the tessellation bump).
    vec3 N = normalize(fragNormal);
    vec3 geomN = (dot(geomNormalOverride, geomNormalOverride) > 0.0)
        ? normalize(geomNormalOverride)
        : normalize(cross(dFdx(fragPosWorld), dFdy(fragPosWorld)));
    if (length(geomN) < 1e-5) geomN = N;
    vec3 worldNormal = N;

    // Precompute triplanar blend weights from geometric normal (abs^2 normalized)
    // Compute triplanar weights with a configurable dead-zone threshold and adjustable steepness
    vec3 triW = abs(geomN);

    // Subtract threshold and clamp so small components remain zero until threshold is exceeded
    float t = ubo.triplanarThreshold; // threshold (0..1)
    vec3 wt = max(vec3(0.0), triW - vec3(t));

    // Apply exponent to make transitions steeper. L13: skip the per-pixel
    // pow() at the default exponent 1.0 — uniform branch (no divergence),
    // exact for wt >= 0 (pow(x, 1) == x).
    float e = max(1.0, ubo.triplanarExponent);
    if (e > 1.0) wt = pow(wt, vec3(e));
    float triWSum = wt.x + wt.y + wt.z + 1e-6;
    triW = wt / triWSum;

    // Per-corner material views: each corner of the triangle may use a
    // different texture mapping mode (triplanar / single projection /
    // SdfGiven sphere / custom UV).
    MaterialNamed matA = materialNamed(materials[texIndices.x]);
    MaterialNamed matB = materialNamed(materials[texIndices.y]);
    MaterialNamed matC = materialNamed(materials[texIndices.z]);

    // Mix the triplanar flag across the three corners using each corner's
    // per-vertex texture type.
    ivec3 texTypes = fragTextureTypes;
    float triFlag = dot(vec3(float(mappingUsesTriplanar(texTypes.x)),
                             float(mappingUsesTriplanar(texTypes.y)),
                             float(mappingUsesTriplanar(texTypes.z))), w);
    usedTriplanar = triFlag > 0.5;

    // Compute the UVs and blend weights for each corner's own mapping mode
    // and reuse them across all map fetches below.
    vec2 uv0X = vec2(0.0), uv0Y = vec2(0.0), uv0Z = vec2(0.0);
    vec2 uv1X = vec2(0.0), uv1Y = vec2(0.0), uv1Z = vec2(0.0);
    vec2 uv2X = vec2(0.0), uv2Y = vec2(0.0), uv2Z = vec2(0.0);
    vec3 mw0 = vec3(1.0, 0.0, 0.0);
    vec3 mw1 = vec3(1.0, 0.0, 0.0);
    vec3 mw2 = vec3(1.0, 0.0, 0.0);
    if (w.x > 0.0) computeMaterialUVs(texTypes.x, texIndices.x, fragPosWorldNotDisplaced, geomN, uv, ubo.triplanarThreshold, ubo.triplanarExponent, uv0X, uv0Y, uv0Z, mw0);
    if (w.y > 0.0) computeMaterialUVs(texTypes.y, texIndices.y, fragPosWorldNotDisplaced, geomN, uv, ubo.triplanarThreshold, ubo.triplanarExponent, uv1X, uv1Y, uv1Z, mw1);
    if (w.z > 0.0) computeMaterialUVs(texTypes.z, texIndices.z, fragPosWorldNotDisplaced, geomN, uv, ubo.triplanarThreshold, ubo.triplanarExponent, uv2X, uv2Y, uv2Z, mw2);

    // Sample albedo per corner with that corner's own mapping weights. One-hot
    // weights (projection / SdfGiven / custom) collapse to a single fetch.
    vec3 a0 = w.x > 0.0 ? computeTriplanarAlbedoUVs(mw0, texIndices.x, uv0X, uv0Y, uv0Z) : vec3(0.0);
    vec3 a1 = w.y > 0.0 ? computeTriplanarAlbedoUVs(mw1, texIndices.y, uv1X, uv1Y, uv1Z) : vec3(0.0);
    vec3 a2 = w.z > 0.0 ? computeTriplanarAlbedoUVs(mw2, texIndices.z, uv2X, uv2Y, uv2Z) : vec3(0.0);
    vec3 albedoColor = a0 * w.x + a1 * w.y + a2 * w.z;

    // Compute normal mapping if enabled (per-material or global toggle).
    // Triplanar-dominant patches use each corner's mapping weights; the
    // non-triplanar path samples each corner at the UV of its dominant axis.
    float mapFlag0 = float(matA.mappingEnabled);
    float mapFlag1 = float(matB.mappingEnabled);
    float mapFlag2 = float(matC.mappingEnabled);
    if ((mapFlag0 * w.x + mapFlag1 * w.y + mapFlag2 * w.z) > 0.5 || (ubo.normalMappingEnabled != 0u)) {
        if (usedTriplanar) {
            // C3: blend texels first, transform once (same weights/texels).
            vec3 tripNormal0 = w.x > 0.0 ? computeTriplanarNormalBlended(mw0, texIndices.x, N, uv0X, uv0Y, uv0Z) : vec3(0.0);
            vec3 tripNormal1 = w.y > 0.0 ? computeTriplanarNormalBlended(mw1, texIndices.y, N, uv1X, uv1Y, uv1Z) : vec3(0.0);
            vec3 tripNormal2 = w.z > 0.0 ? computeTriplanarNormalBlended(mw2, texIndices.z, N, uv2X, uv2Y, uv2Z) : vec3(0.0);
            vec3 blended = tripNormal0 * w.x + tripNormal1 * w.y + tripNormal2 * w.z;
            worldNormal = normalize(blended);
        } else {
            // Sample the normal map per corner at its dominant mapped UV and
            // blend in tangent space (C3: dead slots skipped).
            vec2 nuv0 = dominantMappingUV(mw0, uv0X, uv0Y, uv0Z);
            vec2 nuv1 = dominantMappingUV(mw1, uv1X, uv1Y, uv1Z);
            vec2 nuv2 = dominantMappingUV(mw2, uv2X, uv2Y, uv2Z);
            vec3 n0 = w.x > 0.0 ? texture(normalArray, vec3(nuv0, float(brushLayer(texIndices.x)))).rgb * 2.0 - 1.0 : vec3(0.0);
            vec3 n1 = w.y > 0.0 ? texture(normalArray, vec3(nuv1, float(brushLayer(texIndices.y)))).rgb * 2.0 - 1.0 : vec3(0.0);
            vec3 n2 = w.z > 0.0 ? texture(normalArray, vec3(nuv2, float(brushLayer(texIndices.z)))).rgb * 2.0 - 1.0 : vec3(0.0);
            vec3 nmap = normalize(n0 * w.x + n1 * w.y + n2 * w.z);
            // Build TBN matrix from geometry for UV-space normal mapping
            vec3 T = normalize(dFdx(fragPosWorld));
            vec3 B = normalize(cross(N, T));
            T = normalize(cross(B, N)); // re-orthogonalize
            mat3 TBN = mat3(T, B, N);
            worldNormal = normalize(TBN * nmap);
        }

        // Diagnostic: detect invalid/degenerate normals and show red so we can find broken pixels.
        // L14: gated on any debug view (uniform branch). Skipped in the
        // normal view, where it never fires on valid assets — a degenerate
        // normal there would render black instead of red, equally visible
        // if assets ever regress.
        if (ubo.debugMode != 0 && (isnan(worldNormal.x) || isnan(worldNormal.y) || isnan(worldNormal.z) || length(worldNormal) < 1e-6)) {
            outColor = vec4(1.0, 0.0, 0.0, 1.0);
            return;
        }
    }

    // Sample roughness map (R channel). One fetch on the dominant projection
    // of each corner's own mapping (triplanar or single projected UV).
    float r0 = w.x > 0.0 ? computeTriplanarRoughnessDominant(mw0, texIndices.x, uv0X, uv0Y, uv0Z) : 0.0;
    float r1 = w.y > 0.0 ? computeTriplanarRoughnessDominant(mw1, texIndices.y, uv1X, uv1Y, uv1Z) : 0.0;
    float r2 = w.z > 0.0 ? computeTriplanarRoughnessDominant(mw2, texIndices.z, uv2X, uv2Y, uv2Z) : 0.0;
    float roughnessValue = clamp(r0 * w.x + r1 * w.y + r2 * w.z, 0.0, 1.0);
    if (!roughnessEnabled) roughnessValue = 0.0;

    // Sample ambient occlusion map (R channel), same dominant-projection
    // fetch per corner as roughness above.
    float ao0 = w.x > 0.0 ? computeTriplanarAODominant(mw0, texIndices.x, uv0X, uv0Y, uv0Z) : 0.0;
    float ao1 = w.y > 0.0 ? computeTriplanarAODominant(mw1, texIndices.y, uv1X, uv1Y, uv1Z) : 0.0;
    float ao2 = w.z > 0.0 ? computeTriplanarAODominant(mw2, texIndices.z, uv2X, uv2Y, uv2Z) : 0.0;
    float ambientOcclusion = clamp(ao0 * w.x + ao1 * w.y + ao2 * w.z, 0.0, 1.0);
    // Displacement-aware SDF occlusion supplied by the octree raymarch
    // (fragSdfAO is declared by OctreeRaymarch.frag; the raster path leaves it
    // at 1). It only affects the ambient term through the material AO gate
    // below, exactly like the texture channel.
    ambientOcclusion *= clamp(fragSdfAO, 0.0, 1.0);

    // ── Seasonal foliage tint (weather) ──
    // Only Foliage-kind materials (grass biome layers/tree leaves) receive the
    // season colour; rock/soil/snow keep their authored albedo.
    {
        float foliageWeight =
            (matA.kind == 3 ? w.x : 0.0) +
            (matB.kind == 3 ? w.y : 0.0) +
            (matC.kind == 3 ? w.z : 0.0);
        if (foliageWeight > 0.0) {
            albedoColor = applyFoliageTint(albedoColor, foliageWeight);
        }
    }

    // ── Dynamic snow layer ──
    // The raymarch already evaluated the exact snow coverage from the base
    // normal; the raster path derives it from the geometry normal and bends
    // the shading normal by the same snow-height gradient.
    float snowCoverage = fragSnowCoverage;
    if (snowCoverage < 0.0) {
        snowCoverage = snowPresence(fragPosWorld, geomN);
        if (snowCoverage > 0.001) {
            worldNormal = snowAdjustNormal(fragPosWorld, geomN, worldNormal);
        }
    }
    if (snowCoverage > 0.001) {
        // Amount controls accumulation, not a linear 25%-white wash: even a
        // thin snow layer should read as the authored snow material rather
        // than letting the underlying rock/grass patches dominate. The
        // smoothstep keeps the coverage edge organic while making the
        // interior snow opaque.
        float snowOpacity = smoothstep(0.005, 0.15, snowCoverage);
        // Use the authored Snow_001 material for the visible snow surface.
        // The dynamic layer owns the depth/silhouette; the texture supplies
        // albedo detail, normal breakup, roughness and AO. World-space
        // triplanar mapping keeps the snow readable on every slope without a
        // UV seam, and the user's snowColor remains the tint/brightness.
        vec3 snowWeights = computeMappingTriplanarWeights(
            geomN, ubo.triplanarThreshold, ubo.triplanarExponent);
        vec2 snowScale = max(fragUV, vec2(1.0e-4));
        vec2 snowUVX = textureMappingUV(TEXTURE_AXIS_X, fragPosWorld,
                                              geomN, snowScale);
        vec2 snowUVY = textureMappingUV(TEXTURE_AXIS_Y, fragPosWorld,
                                              geomN, snowScale);
        vec2 snowUVZ = textureMappingUV(TEXTURE_AXIS_Z, fragPosWorld,
                                              geomN, snowScale);
        vec3 snowAlbedo = computeTriplanarAlbedoUVs(
            snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
        float snowRough = computeTriplanarRoughnessDominant(
            snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
        float snowAO = computeTriplanarAODominant(
            snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
        vec3 snowNormal = computeTriplanarNormalBlended(
            snowWeights, SNOW_MATERIAL_INDEX, geomN, snowUVX, snowUVY, snowUVZ);

        // Snow_001 is a grey detail map; keep the authored color as the base
        // and use the texel luminance as ±25% break-up so the snow stays
        // white rather than taking the texture's raw mid-grey value.
        float snowLuma = clamp(
            dot(snowAlbedo, vec3(0.299, 0.587, 0.114)) / 0.45, 0.0, 1.0);
        vec3 snowTint = sky.snowColor * mix(0.78, 1.22, snowLuma);
        albedoColor = mix(albedoColor, snowTint, snowOpacity);
        roughnessValue = mix(
            roughnessValue,
            clamp(sky.snowRoughness * (0.75 + 0.5 * snowRough), 0.0, 1.0),
            snowOpacity);
        // Snow bridges fine crevices; retain the texture AO only as a light
        // break-up on top of the lifted procedural floor.
        ambientOcclusion = mix(
            ambientOcclusion,
            max(ambientOcclusion, mix(0.85, snowAO, 0.5)),
            snowOpacity);
        worldNormal = normalize(mix(worldNormal, snowNormal,
                                    snowOpacity * 0.6));
    }

    // Lighting calculation
    vec3 toLight = -normalize(ubo.lightDirection);
    float NdotL = max(dot(worldNormal, toLight), 0.0);

    // Shadow calculation. SDF-raymarched surfaces evaluate direct sun
    // visibility against the SAME octree representation that produced the hit
    // (solidShadowTrace, defined by OctreeRaymarch.frag). The raster solid
    // shader has no SDF primary ray / inherited LOD, so it keeps ambient and
    // cloud shadowing but does not fabricate a sun-shadow approximation.
    float shadow = 0.0;
    if (ubo.shadowsEnabled != 0u) {
        if (NdotL > 0.01) {
#ifdef SOLID_SHADOW_TRACE
            int solidShadowHint = 0;
            shadow = solidShadowTrace(fragPosWorld, worldNormal, toLight, solidShadowHint);
#else
            shadow = 0.0;
#endif
        } else {
            shadow = 1.0;
        }
    }
    float totalShadow = shadow;
    // Volumetric cloud shadows: project the fragment along the sun direction
    // onto the three cloud slabs and attenuate direct light. Independent from
    // the SDF sun visibility (clouds never brighten the shadow term).
    // When the surface faces away (NdotL == 0) full shadow = 1.0 is kept.
    float cloudShadow = 0.0;
    if ((sky.cloudsEnabled != 0u) && NdotL > 0.01) {
        cloudShadow = cloudShadowAt(fragPosWorld);
        totalShadow = 1.0 - (1.0 - totalShadow) * (1.0 - cloudShadow);
    }

    // Blend material parameters (ambient/specular) by barycentric weights
    vec4 matFlags0 = materials[texIndices.x].materialFlags;
    vec4 matFlags1 = materials[texIndices.y].materialFlags;
    vec4 matFlags2 = materials[texIndices.z].materialFlags;
    vec4 blendedMatFlags = matFlags0 * w.x + matFlags1 * w.y + matFlags2 * w.z;
    // Ambient occlusion: sample texture value, blend with useAO flag and aoFactor
    // Blend roughnessAOParams across materials
    vec4 ra0 = materials[texIndices.x].roughnessAOParams;
    vec4 ra1 = materials[texIndices.y].roughnessAOParams;
    vec4 ra2 = materials[texIndices.z].roughnessAOParams;
    vec4 blendedRA = ra0 * w.x + ra1 * w.y + ra2 * w.z;
    
    float useAOf = blendedRA.z;
    float aoFactor = blendedRA.y;
    float roughnessFactor = blendedRA.x;
    
    float aoBlend = (useAOf > 0.5 && aoEnabled) ? ambientOcclusion : 1.0;
    aoBlend = mix(1.0, aoBlend, aoFactor);
    vec3 ambient = albedoColor * blendedMatFlags.z * aoBlend;
    vec3 diffuse = albedoColor * ubo.lightColor * NdotL * (1.0 - totalShadow);

    // Publish the inputs of the one-bounce diffuse GI term. The octree entry
    // point adds the bounce once after this function returns (see
    // RaymarchShadeBody), so the GI march is not cloned into every
    // shadeSolidSurface() call site. The raster path compiles this out.
#ifdef SOLID_INDIRECT_DIFFUSE
    fragIndirectAlbedo = albedoColor;
    fragIndirectNormal = normalize(worldNormal);
    fragIndirectAO = aoBlend;
#endif

    // Specular
    vec3 viewDir = normalize(ubo.viewPosition - fragPosWorld);
    vec3 reflectDir = reflect(-toLight, worldNormal);
    vec4 spec0 = materials[texIndices.x].specularParams;
    vec4 spec1 = materials[texIndices.y].specularParams;
    vec4 spec2 = materials[texIndices.z].specularParams;
    vec4 blendedSpec = spec0 * w.x + spec1 * w.y + spec2 * w.z;
    // Gate specular on NdotL to prevent non-physical specular on dark-side surfaces
    // (normal-mapped worldNormal can make NdotL == 0 while still reflecting toward viewer).
    // Clamp shininess to >= 1.0 so pow(x, 0) == 1 never fires.
    float shininess = max(blendedSpec.y, 1.0);
    // Roughness modulates specular exponent: 0 = smooth (glossy), 1 = rough (diffuse)
    float specPower = mix(shininess, 1.0, roughnessValue * roughnessFactor);
    specPower = max(specPower, 1.0);
    float spec = (NdotL > 0.0) ? pow(max(dot(viewDir, reflectDir), 0.0), specPower) : 0.0;
    vec3 specular = ubo.lightColor * spec * (1.0 - totalShadow) * blendedSpec.x;

    // Environment reflection: procedural sky gradient plus the cheap
    // single-sample cloud approximation, evaluated along the mirror direction.
    // Terrain is SDF raymarched, so there is no rasterized scene color to
    // trace against; the sky is the environment for every reflective surface.
    vec3 envReflection = vec3(0.0);
    float blendedRefStrength = 0.0;
    float envFresnelFactor = 0.0;
    if (ubo.cubemapCapture == 0u && ubo.reflectionsEnabled != 0u) {
        float refStrength0 = materialNamed(materials[texIndices.x]).reflectionStrength;
        float refStrength1 = materialNamed(materials[texIndices.y]).reflectionStrength;
        float refStrength2 = materialNamed(materials[texIndices.z]).reflectionStrength;
        blendedRefStrength = refStrength0 * w.x + refStrength1 * w.y + refStrength2 * w.z;
        // Skip non-reflective surfaces (the mix factor below collapses to zero).
        if (blendedRefStrength > 1e-4) {
            vec3 reflN = normalize(fragNormal);
            vec3 reflV = normalize(viewDir);
            float cosTheta = clamp(dot(reflN, reflV), 0.0, 1.0);
            float fresnel = 0.04 + 0.96 * pow(1.0 - cosTheta, 5.0);
            float rough = clamp(roughnessValue * roughnessFactor, 0.0, 1.0);
            vec3 reflDir = reflect(-reflV, reflN);
            vec3 skyApprox = proceduralSkyGradient(normalize(reflDir), sky.horizonColor,
                                             sky.zenithColor, sky.exponent);
            skyApprox *= aoBlend * (1.0 - rough * 0.5);
            if (sky.cloudsEnabled != 0u) {
                float reflDay = smoothstep(-0.2, 0.2, -ubo.lightElevation);
                skyApprox += cloudApproxForReflection(normalize(reflDir),
                    normalize(-ubo.lightDirection), reflDay) * aoBlend;
            }
            envReflection = skyApprox;
            // Reflectivity: the material's reflectionStrength lerps between a
            // physical Fresnel mirror (0) and a full mirror at every angle
            // (1) — same convention as the water reflectionStrength — shaped
            // by the Schlick Fresnel term, then faded by the rasterized
            // material roughness (smooth ≈ full mirror, rough ≈ matte lit
            // color only).
            envFresnelFactor = mix(fresnel, 1.0, clamp(blendedRefStrength, 0.0, 1.0))
                * (1.0 - clamp(rough, 0.0, 1.0));
        }
    }

    // ── Unified debug views (IDs shared with the water path) ──
    // Canonical IDs live in includes/DebugModes.glsl (mirror of
    // vulkan/includes/debug/DebugModes.hpp). Water-only views (sky/refraction/
    // noise/displacement/thickness/absorption/caustics/depth/compose) fall
    // through to normal shading here; 0 = normal render.
    int debugMode = ubo.debugMode;
    if (debugMode == DEBUG_MODE_SCENE_DEPTH) {
        // Linear eye-space depth / far (white = far/clear). Shows whether the
        // opaque pass actually writes the terrain (e.g. the lake bed) behind
        // the water.
        float nearP = max(ubo.nearPlane, 1e-4);
        float farP = max(ubo.farPlane, nearP + 1.0);
        float zEye = (nearP * farP) / (farP - gl_FragCoord.z * (farP - nearP));
        outColor = vec4(vec3(clamp(zEye / farP, 0.0, 1.0)), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_SHADING_NORMAL) {
        // Final material-perturbed normal actually used for lighting.
        vec3 nm = normalize(worldNormal);
        outColor = vec4(nm * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_GEOMETRIC_NORMAL) {
        // Interpolated base-surface normal before material perturbation.
        outColor = vec4(normalize(N) * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_FACE_NORMAL) {
        // Rasterizer-visible facet normal from screen-space derivatives.
        vec3 fn = normalize(cross(dFdy(fragPosWorld), dFdx(fragPosWorld)));
        outColor = vec4(fn * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_ALBEDO) {
        outColor = vec4(albedoColor, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_NORMAL_MAP) {
        // Raw normal-map samples at each corner's dominant mapped UV, blended
        // by barycentric weights.
        vec2 nuv0 = dominantMappingUV(mw0, uv0X, uv0Y, uv0Z);
        vec2 nuv1 = dominantMappingUV(mw1, uv1X, uv1Y, uv1Z);
        vec2 nuv2 = dominantMappingUV(mw2, uv2X, uv2Y, uv2Z);
        vec3 rn0 = texture(normalArray, vec3(nuv0, float(brushLayer(texIndices.x)))).rgb;
        vec3 rn1 = texture(normalArray, vec3(nuv1, float(brushLayer(texIndices.y)))).rgb;
        vec3 rn2 = texture(normalArray, vec3(nuv2, float(brushLayer(texIndices.z)))).rgb;
        outColor = vec4(rn0 * w.x + rn1 * w.y + rn2 * w.z, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_HEIGHT_MAP) {
        // Final height/bump sample driving displacement. Triplanar materials
        // keep the world-space triplanar fetch; every other mapping mode
        // samples at its dominant mapped UV.
        float h0 = 0.0;
        float h1 = 0.0;
        float h2 = 0.0;
        if (w.x > 0.0) {
            h0 = mappingUsesTriplanar(texTypes.x)
                ? sampleHeightTriplanar(fragPosWorld, worldNormal, texIndices.x, uv)
                : texture(heightArray, vec3(dominantMappingUV(mw0, uv0X, uv0Y, uv0Z), float(brushLayer(texIndices.x)))).r;
        }
        if (w.y > 0.0) {
            h1 = mappingUsesTriplanar(texTypes.y)
                ? sampleHeightTriplanar(fragPosWorld, worldNormal, texIndices.y, uv)
                : texture(heightArray, vec3(dominantMappingUV(mw1, uv1X, uv1Y, uv1Z), float(brushLayer(texIndices.y)))).r;
        }
        if (w.z > 0.0) {
            h2 = mappingUsesTriplanar(texTypes.z)
                ? sampleHeightTriplanar(fragPosWorld, worldNormal, texIndices.z, uv)
                : texture(heightArray, vec3(dominantMappingUV(mw2, uv2X, uv2Y, uv2Z), float(brushLayer(texIndices.z)))).r;
        }
        float h = h0 * w.x + h1 * w.y + h2 * w.z;
        outColor = vec4(vec3(h), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_ROUGHNESS) {
        // Roughness that actually drives the specular/mirror mix.
        outColor = vec4(vec3(clamp(roughnessValue * roughnessFactor, 0.0, 1.0)), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_AMBIENT_OCCLUSION) {
        outColor = vec4(vec3(ambientOcclusion), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_TRIPLANAR_WEIGHTS) {
        // Triplanar blend weights RGB (X/Y/Z projections).
        outColor = vec4(triW, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_MATERIAL_INDEX) {
        // Palette-blended brush/texture index: each corner's index selects a
        // color, barycentric weights blend them.
        const int PALETTE_SIZE = 16;
        const vec3 palette[PALETTE_SIZE] = vec3[](
            vec3(0.90, 0.10, 0.10), // red
            vec3(0.10, 0.90, 0.10), // green
            vec3(0.10, 0.10, 0.90), // blue
            vec3(0.90, 0.90, 0.10), // yellow
            vec3(0.90, 0.10, 0.90), // magenta
            vec3(0.10, 0.90, 0.90), // cyan
            vec3(1.00, 0.55, 0.10), // orange
            vec3(0.55, 0.35, 0.15), // brown
            vec3(0.60, 0.20, 0.80), // purple
            vec3(1.00, 0.50, 0.70), // pink
            vec3(0.70, 1.00, 0.30), // lime
            vec3(0.00, 0.45, 0.55), // teal
            vec3(0.05, 0.10, 0.35), // navy
            vec3(0.45, 0.50, 0.10), // olive
            vec3(0.60, 0.60, 0.60), // gray
            vec3(1.00, 1.00, 1.00)  // white
        );
        vec3 c0 = palette[int(mod(float(brushLayer(texIndices.x)), float(PALETTE_SIZE)) + 0.5)];
        vec3 c1 = palette[int(mod(float(brushLayer(texIndices.y)), float(PALETTE_SIZE)) + 0.5)];
        vec3 c2 = palette[int(mod(float(brushLayer(texIndices.z)), float(PALETTE_SIZE)) + 0.5)];
        outColor = vec4(c0 * w.x + c1 * w.y + c2 * w.z, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_UV) {
        outColor = vec4(uv.x, uv.y, 0.0, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_N_DOT_L) {
        outColor = vec4(vec3(NdotL), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_LIGHT_VECTOR) {
        vec3 tl = normalize(toLight);
        outColor = vec4(tl * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_SHADOW) {
        // R = SDF sun visibility, G = unused (channel stability), B = combined
        // term actually shaded (sun + clouds).
        outColor = vec4(shadow, shadow, totalShadow, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_REFLECTION_COLOR) {
        // Environment reflection contribution mixed into the final color.
        outColor = vec4(envReflection * envFresnelFactor, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_REFLECTION_VECTOR) {
        vec3 rv = normalize(reflect(-viewDir, worldNormal));
        outColor = vec4(rv * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_FRESNEL) {
        outColor = vec4(vec3(envFresnelFactor), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_TESS_HEAT) {
        // Tessellation-level heatmap (tess levels / 16: black = 1 inactive,
        // blue→green→red = increasing subdivision). Proves per-fragment which
        // materials/distances actually subdivide.
        float t = clamp(fragTessLevel.x, 0.0, 4.0);
        vec3 heat = mix(vec3(0.0), vec3(0.0, 0.0, 1.0), clamp(t * 4.0, 0.0, 1.0));
        heat = mix(heat, vec3(0.0, 1.0, 0.0), clamp((t - 0.25) * 4.0, 0.0, 1.0));
        heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp((t - 0.5) * 2.0, 0.0, 1.0));
        outColor = vec4(heat, 1.0);
        return;
    }

    // (legacy per-corner/per-projection material debug views removed — the
    // canonical MaterialIndex / NormalMap / HeightMap / TriplanarWeights
    // views above cover them)

    // Energy-conserving blend between lit color and environment reflection.
    // reflectionStrength=0 → lit color only; =1 → physical Fresnel mirror
    // (~4% at normal incidence, full mirror at grazing angles).
    vec3 litColor = ambient + diffuse + specular;
    vec3 finalColor = mix(litColor, envReflection, envFresnelFactor);

    // REMOVE mode: smoothly fade between red tint and brush texture at 1Hz
    if (brushRedFade > 0.0) {
        vec3 redTint = vec3(finalColor.r, 0.0, 0.0);
        finalColor = mix(redTint, finalColor, brushRedFade);
    }
    
    // DEBUG: Visualize lighting components
    // Uncomment to debug:
    // if (length(albedoColor) < 0.01) { outColor = vec4(1.0, 0.0, 0.0, 1.0); return; } // Red if no albedo
    // if (length(finalColor) < 0.01) { outColor = vec4(0.0, 1.0, 0.0, 1.0); return; } // Green if no lighting
    // outColor = vec4(albedoColor, 1.0); return; // Show raw albedo
    // outColor = vec4(vec3(NdotL), 1.0); return; // Show N·L term
    
    // Apply per-vertex HSV: rotate hue, offset saturation, scale value
    // In paint mode, hsvColor is overridden with the brush's HSV from the UBO.
    // H5: skip the round-trip for the identity tint (0, 0.5, 0.5), which the
    // conversion pair leaves unchanged. Baked non-identity tints
    // (Simple/NormalBrush paintHSV) and brush-tint pixels still convert; the
    // compare is uniform wherever the tint is uniform, and inexact
    // interpolation safely falls into the conversion path.
    if (hsvColor.x != 0.0 || hsvColor.y != 0.5 || hsvColor.z != 0.5) {
        vec3 texHSV = rgbToHsv(finalColor);
        texHSV.x = mod(texHSV.x + hsvColor.x, 360.0);
        texHSV.y = clamp(texHSV.y * (hsvColor.y * 2.0), 0.0, 1.0);
        texHSV.z *= hsvColor.z * 2.0;
        finalColor = hsvToRgb(texHSV);
    }
    
    // Final output (single color target)
    outColor = vec4(finalColor, 1.0);
}
