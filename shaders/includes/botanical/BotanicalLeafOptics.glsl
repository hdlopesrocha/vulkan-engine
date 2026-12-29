#ifndef BOTANICAL_LEAF_OPTICS_GLSL
#define BOTANICAL_LEAF_OPTICS_GLSL

// Species-aware procedural leaf transmission and canopy light helpers.
// Thin broad leaves transmit more than thick leathery evergreens/needles;
// backlighting, diffuse transmission, specular and wetness are bounded and
// cheap to evaluate (no volumetric path tracing).

float botanicalLeafTransmission(float leafThickness, float translucency,
                                float wetness, float seasonalFactor) {
    float t = clamp(leafThickness, 0.0, 1.0);
    return clamp(translucency * exp(-t * 2.2) *
                 (1.0 - clamp(wetness, 0.0, 1.0) * 0.22) *
                 clamp(seasonalFactor, 0.0, 1.0), 0.0, 1.0);
}

vec3 botanicalLeafTransmissionColor(vec3 frontColor, vec3 backColor,
                                    vec3 transmissionColor, vec3 autumnColor,
                                    float deciduous, float seasonProgress) {
    float y = fract(seasonProgress);
    vec3 trans = transmissionColor;
    trans = mix(trans, autumnColor, clamp(deciduous * (y - 0.68) / 0.22,
                                          0.0, 0.85));
    float seasonal = 1.0 - clamp(deciduous * max(0.0, (y - 0.72) / 0.24),
                                 0.0, 1.0) * 0.72;
    return clamp(trans * seasonal + backColor * 0.12, vec3(0.0), vec3(1.0));
}

vec3 botanicalLeafShade(vec3 frontColor, vec3 transmittedColor,
                        vec3 lightColor, vec3 lightDir, vec3 viewDir,
                        vec3 normal, float transmission, float specular) {
    vec3 L = normalize(lightDir);
    vec3 V = normalize(viewDir);
    vec3 N = normalize(normal);
    float ndl = max(dot(N, L), 0.0);
    float back = max(dot(-V, L), 0.0);
    float backLit = clamp(dot(-N, L) * 0.5 + 0.5, 0.0, 1.0);
    float through = pow(clamp(dot(-V, L), 0.0, 1.0), 3.0) * backLit;
    vec3 diffuse = frontColor * max(ndl, 0.06);
    vec3 trans = transmittedColor * transmission *
                 (back * 0.75 + through * 0.45 + 0.08);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 24.0) * specular;
    return lightColor * (diffuse + trans + vec3(spec));
}

// Layered canopy interception/understory/ground light approximation.
// Returns x = interception, y = understory light, z = ground light,
// w = shadow factor.
vec4 botanicalCanopyLight(float canopyCoverage, float canopyDensity,
                          float leafThickness, float sunElevationDeg,
                          float cloudCover, float seasonalDensity,
                          float shadeTolerance) {
    float cover = clamp(canopyCoverage, 0.0, 1.0);
    float density = clamp(canopyDensity, 0.0, 1.0);
    float depth = cover * density * clamp(seasonalDensity, 0.0, 1.2) *
                  (0.9 + 0.7 * clamp(leafThickness, 0.0, 1.0));
    float directT = exp(-depth * 2.5);
    float diffuseT = exp(-depth * 1.35);
    float sun = max(0.0, sin(radians(clamp(sunElevationDeg, 0.0, 90.0))));
    float clear = 1.0 - clamp(cloudCover, 0.0, 1.0) * 0.80;
    float direct = sun * clear;
    float ambient = (0.30 + 0.45 * sun) * (1.0 - cloudCover * 0.35);
    float gaps = clamp(0.10 + (1.0 - cover) * 0.55, 0.02, 0.95);
    float inter = clamp(1.0 - directT * 0.7 - diffuseT * 0.3, 0.0, 1.0);
    float under = clamp(direct * directT * 0.55 + ambient * diffuseT +
                        0.10 * gaps + 0.20 * clamp(shadeTolerance, 0.0, 1.0) *
                                          (1.0 - directT),
                        0.0, 1.5);
    float ground = clamp(under * (0.55 + 0.30 * gaps) + 0.08 * (1.0 - cover),
                         0.0, 1.5);
    float shadow = clamp(inter * (0.65 + 0.35 * (1.0 - cloudCover)), 0.0, 1.0);
    return vec4(inter, under, ground, shadow);
}

#endif // BOTANICAL_LEAF_OPTICS_GLSL
