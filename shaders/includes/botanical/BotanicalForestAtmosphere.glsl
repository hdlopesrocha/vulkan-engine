#ifndef BOTANICAL_FOREST_ATMOSPHERE_GLSL
#define BOTANICAL_FOREST_ATMOSPHERE_GLSL

// Procedural forest fog, volumetric scattering and sunlight shaft helpers.
// Evaluated in world space (chunk-order independent); intended for a
// depth-aware froxel or bounded ray-march pass over existing scene lighting
// and shadow/visibility inputs.

float botanicalFogNoise2(vec2 xz, float time) {
    return 0.5 + 0.5 * (0.55 * sin(xz.x * 0.7 + xz.y * 0.31 + time * 0.21) +
                        0.30 * cos(xz.x * 0.37 - xz.y * 0.63 - time * 0.13) +
                        0.15 * sin(xz.x * 1.3 + xz.y * 1.1 + time * 0.31));
}

float botanicalFogNoise3(vec3 p, float time) {
    return 0.5 + 0.5 * (0.50 * sin(p.x * 0.13 + p.y * 0.09 + time * 0.07) *
                                    cos(p.z * 0.11 - time * 0.05) +
                        0.30 * sin(p.z * 0.27 + p.y * 0.21 + time * 0.11) +
                        0.20 * cos(p.x * 0.41 - p.z * 0.37 + p.y * 0.17));
}

// x = density (1/m), y = mist fraction, z = canopy influence, w = particles.
vec4 botanicalForestFogDensity(vec3 worldPos, float terrainHeight,
                               float canopyCoverage, float canopyDensity,
                               float waterProximity, float time,
                               float baseDensity, float heightFalloff,
                               float groundMist, float valleyFog,
                               float valleyHeight, float spatialScale,
                               float temporalScale, float humidity, float rain,
                               float canopyAttenuation, float forestEdgeBoost,
                               float moistureBoost) {
    float cover = clamp(canopyCoverage, 0.0, 1.0) * clamp(canopyDensity, 0.0, 1.0);
    float h = max(0.0, worldPos.y - terrainHeight);
    float expH = exp(-h * max(heightFalloff, 0.001));
    float valley = exp(-h / max(valleyHeight, 0.1));
    float lateral = botanicalFogNoise2(worldPos.xz * spatialScale,
                                       time * temporalScale * 10.0);
    float vertical = botanicalFogNoise3(worldPos, time * temporalScale);
    float pockets = 0.35 + 0.65 * lateral * (0.65 + 0.35 * vertical);
    float canopyEffect = 1.0 - canopyAttenuation * cover * 0.55;
    float edge = 1.0 + forestEdgeBoost * cover * (1.0 - cover) * 2.0;
    float water = 1.0 + moistureBoost * clamp(waterProximity, 0.0, 1.0) * 0.65;
    float mist = groundMist * expH * (0.4 + 0.6 * pockets);
    float low = valleyFog * valley * (0.5 + 0.5 * pockets);
    float base = baseDensity * (0.35 * expH + 0.65 * pockets) *
                 (0.55 + 0.45 * clamp(humidity, 0.0, 1.0)) *
                 (1.0 + 0.45 * clamp(rain, 0.0, 1.0));
    float density = (base + mist * baseDensity * 0.7 + low * baseDensity * 0.6) *
                    canopyEffect * edge * water;
    return vec4(max(density, 0.0), clamp(groundMist * expH +
               valleyFog * valley, 0.0, 1.0), cover,
               clamp(0.12 + 0.3 * humidity + 0.35 * rain, 0.0, 1.0) *
                   (0.4 + 0.6 * clamp(groundMist * expH + valleyFog * valley, 0.0, 1.0)));
}

float botanicalHenyeyGreenstein(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 *
                         pow(max(1.0 + g2 - 2.0 * g * cosTheta, 0.05), 1.5));
}

// Single-scattering in-scatter for one march sample. Shadow visibility is
// supplied by the existing shadow/march query; shafts modulate it with the
// canopy gap field so light shafts follow actual openings.
vec3 botanicalFogInScatter(vec3 fogColor, vec3 sunColor, float density,
                           float sunVisibility, float cosTheta,
                           float anisotropy, float scatteringStrength,
                           float shaftVisibility) {
    float phase = botanicalHenyeyGreenstein(cosTheta, clamp(anisotropy, -0.9, 0.9));
    float shaft = 1.0 + shaftVisibility * 1.6;
    return (fogColor * 0.35 + sunColor * (sunVisibility * phase *
            scatteringStrength * 4.0 * 3.14159265 + shaftVisibility * 0.25)) *
           density * clamp(shaft, 0.0, 3.0);
}

float botanicalFogTransmittance(float opticalDepth) {
    return exp(-max(opticalDepth, 0.0));
}

float botanicalShaftVisibility(float canopyCoverage, float canopyDensity,
                               float sunVisibility, vec3 worldPos,
                               float time, float shaftStrength) {
    float c = clamp(canopyCoverage, 0.0, 1.0) * clamp(canopyDensity, 0.0, 1.0);
    float openings = 1.0 - c * 0.72;
    float edge = 0.55 + 0.95 * c * (1.0 - c) * 2.0;
    float noise = 0.55 + 0.45 * botanicalFogNoise2(
        worldPos.xz * 0.11 + vec2(time * 0.05, -time * 0.03), 4.2);
    return clamp(shaftStrength * clamp(sunVisibility, 0.0, 1.0) *
                 openings * edge * noise, 0.0, 2.0);
}

#endif // BOTANICAL_FOREST_ATMOSPHERE_GLSL
