#ifndef PROC3_APPEARANCE_GLSL
#define PROC3_APPEARANCE_GLSL

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY

// Profile-driven appearance refinement shared by the legacy 3D evaluator and
// the live Graph interpreter sample path. It keeps the graph's structural
// material variation while making the editable profile roles (colours,
// roughness, metallic, AO, wetness, emission, subtype detail) effective live:
// albedo role palette with multi-scale spatial variation, spatially varying
// roughness, cavity AO from the subtype detail field, wet film/puddle response,
// and lava/crystal emission. All terms use bounded periodic waves and fade
// with the pixel footprint through procNoiseOctaveBudget.
Proc3Sample proc3ApplyProfileAppearanceAt(const ProceduralTextureParamsGpu p,
                                          Proc3Sample s, vec3 q,
                                          float qPixel, vec3 worldPos,
                                          vec3 worldNormal,
                                          Proc3WeatherControls wc,
                                          bool hasWorld) {
    const int fam = int(p.header.y + 0.5);
    const int sub = int(p.header.z + 0.5);
    const float seed = float(p.header.w % 100000u);
    const float micro = clamp(p.surfaceB.y, 0.0, 1.0);
    const float colorVar = clamp(p.colorA.w, 0.0, 1.0);
    const float microRoughVar = clamp(p.surfaceB.z, 0.0, 1.0);
    const float porosity = clamp(p.shapeC.y, 0.0, 1.0);
    const float crack = clamp(p.shapeC.z, 0.0, 1.0);

    const float macroF = max(2.0, floor(p.extraA.x * 1.5 + 0.5));
    const float detailF = max(2.0, floor(p.shapeB.x + 0.5));
    const float grainF = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
    const float fadeM = clamp(procNoiseOctaveBudget(macroF, qPixel), 0.0, 1.0);
    const float fadeD = clamp(procNoiseOctaveBudget(detailF, qPixel), 0.0, 1.0);
    const float fadeG = clamp(procNoiseOctaveBudget(grainF, qPixel), 0.0, 1.0);
    const float nMacro = proc3Wave1(q, macroF, seed + 301.0) * fadeM;
    const float nDetail = proc3Wave1(q, detailF, seed + 303.0) * fadeD;
    const float nGrain = proc3Wave1(q, grainF, seed + 305.0) * fadeG;
    const float feat = proc3SubtypeDetailHeight(p, q, 17.0) * fadeD;

    vec4 w = max(vec4(s.primaryWeight, s.secondaryWeight, s.jointWeight,
                      s.accentWeight), vec4(0.0));
    const float wsum = w.x + w.y + w.z + w.w;
    w = (wsum > 1.0e-4) ? (w / wsum) : proc3NormalizedPct(p);

    vec3 c0 = p.colorA.rgb * (1.0 + nMacro * 0.10 +
                              nDetail * 0.08 * (0.35 + 0.65 * micro));
    vec3 c1 = p.colorB.rgb * (1.0 + nDetail * 0.09 - nMacro * 0.05);
    vec3 c2 = p.colorC.rgb * (0.90 + 0.18 * (0.5 + 0.5 * nDetail));
    vec3 c3 = p.colorD.rgb * (0.88 + 0.24 * (0.5 + 0.5 * nMacro));
    c0 = mix(c0, c1, clamp(max(nMacro, 0.0) * colorVar * 0.22, 0.0, 0.22));
    vec3 profileAlbedo = c0 * w.x + c1 * w.y + c2 * w.z + c3 * w.w;
    profileAlbedo *= 1.0 + nDetail * 0.09 * (0.3 + 0.7 * micro) +
                     nGrain * 0.06 * micro +
                     feat * 0.10 * (0.4 + 0.6 * colorVar);
    const float cavity = clamp(max(feat, 0.0) * 0.55 +
                               max(-nDetail, 0.0) * 0.25, 0.0, 1.0);
    profileAlbedo *= 1.0 - cavity * crack * 0.24;
    profileAlbedo *= 1.0 - max(nGrain, 0.0) * porosity * 0.14;
    s.albedo = clamp(mix(s.albedo, profileAlbedo, 0.62), 0.0, 1.0);

    // Spatially varying roughness/specular: base profile value plus
    // macro/detail breakup, shininess/glaze/metallic lowering, wetness later.
    float rough = p.surfaceA.x +
                  (nMacro * 0.05 + nDetail * 0.05 + nGrain * 0.03 +
                   feat * 0.06) * microRoughVar;
    rough -= clamp(p.surfaceA.y, 0.0, 1.0) * 0.18 +
             clamp(p.surfaceB.w, 0.0, 1.0) * 0.22 +
             clamp(p.surfaceA.z, 0.0, 1.0) * 0.20;
    s.roughness = mix(s.roughness, clamp(rough, 0.02, 1.0), 0.64);
    s.metallic = mix(s.metallic,
                     clamp(p.surfaceA.z, 0.0, 1.0) *
                         (1.0 - clamp(p.surfaceA.w, 0.0, 1.0) * 0.35),
                     1.0);

    const float aoStrength = clamp(p.surfaceB.x, 0.0, 1.0);
    const float aoProfile = clamp(
        1.0 - aoStrength * (cavity * 0.55 + max(-feat, 0.0) * 0.35 +
                            porosity * max(nGrain, 0.0) * 0.25),
        0.15, 1.0);
    s.ao = clamp(mix(s.ao, s.ao * aoProfile, 0.62), 0.10, 1.0);

    // Wetness: porous/ground families hold standing puddles in basins and
    // joints; glazed/metal/crystal/organic surfaces keep a thin wet film.
    const float wetAmt = clamp(p.surfaceA.w, 0.0, 1.0);
    if (wetAmt > 0.04) {
        const float basinFreq = max(2.0, floor(p.extraA.x + 0.5));
        const float basin = proc3Wave1(q, basinFreq, seed + 71.0) * 0.55 +
                            proc3Wave(q, vec3(3.0, 2.0, 2.0), seed + 73.0) * 0.45;
        const float recess = clamp(0.55 + 0.25 * max(feat, 0.0) +
                                   0.20 * clamp(0.5 + 0.5 * basin, 0.0, 1.0),
                                   0.0, 1.0);
        const float porous = (fam <= 5 || fam == 8 || fam == 9) ? 1.0 : 0.0;
        const float threshold = 0.66 - 0.60 * wetAmt;
        const float pool = smoothstep(threshold, threshold + 0.16,
                                      basin * 0.72 + recess * 0.46 - 0.10);
        const float water = clamp(pool * smoothstep(0.34, 0.80, wetAmt) *
                                  porous, 0.0, 1.0);
        const float film = clamp(smoothstep(0.04, 0.55, wetAmt) *
                                 (0.52 + 0.48 * recess), 0.0, 1.0);
        s.water = max(s.water, water);
        s.wet = max(s.wet, film);
    }
    if (s.water > 0.001) {
        s.albedo = mix(s.albedo, mix(s.albedo * 0.55,
                                     vec3(0.025, 0.045, 0.050), 0.45),
                       s.water);
        s.roughness = mix(s.roughness, 0.035, s.water);
        s.ao = mix(s.ao, 1.0, s.water * 0.85);
        s.metallic *= 1.0 - s.water * 0.65;
    }
    if (s.wet > 0.001) {
        s.albedo *= 1.0 - s.wet * 0.14;
        s.roughness = mix(s.roughness, min(s.roughness, 0.22), s.wet * 0.55);
    }
    s.albedo = clamp(s.albedo, 0.0, 1.0);
    s.roughness = clamp(s.roughness, 0.02, 1.0);
    s.metallic = clamp(s.metallic, 0.0, 1.0);
    s.ao = clamp(s.ao, 0.0, 1.0);

    // Emission where physically motivated by the material identity (lava
    // fissures and crystal/glaze highlights use the authored accent colour).
    vec3 emissive = vec3(0.0);
    if (fam == 12 && sub == 4) {
        const float glow = clamp(s.accentWeight * 1.2 + max(feat, 0.0) * 0.4 +
                                 max(nDetail, 0.0) * 0.35 * fadeD, 0.0, 1.0);
        emissive = p.colorD.rgb * glow * 1.8;
    } else if (fam == 12 && (sub == 5 || sub == 6)) {
        emissive = p.colorD.rgb * max(feat, 0.0) * 0.22 *
                   clamp(p.surfaceB.w, 0.0, 1.0);
    }
    s.emissive = max(s.emissive, emissive);

    // Dedicated appended Football Stadium profiles: material-specific
    // microgeometry, optical response, emissive LED structure and geometry-
    // aware environmental weathering. Existing source profiles 0..112 are
    // completely unaffected.
    if (proc3StadiumSlot(p)) {
        const int id = proc3StadiumId(p);
        const float micro = proc3StadiumMicroHeight(p, id, q, qPixel);
        const float microAmp = 0.018 + 0.022 * clamp(p.surfaceB.y, 0.0, 1.0);
        s.height = clamp(s.height + micro * microAmp, 0.0, 1.0);
        s.relief = clamp(s.relief + micro * microAmp * 0.45, -1.0, 1.0);
        s.albedo *= 1.0 + micro * 0.055 *
                    (0.4 + 0.6 * clamp(p.surfaceB.z, 0.0, 1.0));
        s.roughness = clamp(s.roughness + micro * 0.035 *
                            clamp(p.surfaceB.z, 0.0, 1.0), 0.02, 1.0);
        s.ao = clamp(s.ao * (1.0 - max(-micro, 0.0) * 0.08 *
                             clamp(p.surfaceB.x, 0.0, 1.0)), 0.10, 1.0);
        if (!proc3StadiumIsMetal(id)) {
            s.metallic = 0.0;
        } else {
            s.metallic = clamp(p.surfaceA.z, 0.0, 1.0) *
                         (1.0 - clamp(p.surfaceA.w, 0.0, 1.0) * 0.35);
        }
        if (proc3StadiumIsOptical(id)) {
            s.metallic = 0.0;
            s.roughness = clamp(min(s.roughness, 0.22), 0.02, 1.0);
        }
        if (proc3StadiumIsLed(id)) {
            s.metallic = 0.0;
            s.roughness = clamp(s.roughness, 0.08, 0.45);
            // Keep baked albedo dark/housing-like; the flat compatibility path
            // adds the emissive pixel signal from the dedicated helper.
            s.albedo = mix(s.albedo, vec3(0.018, 0.020, 0.023), 0.78);
        }
        proc3StadiumApplyWeathering(p, id, q, worldPos, worldNormal, hasWorld,
                                    wc, qPixel, s);
        if (proc3StadiumIsLed(id)) {
            const float dim = 1.0 - 0.10 * clamp(wc.intensity * wc.dust, 0.0, 1.0);
            s.emissive = max(s.emissive,
                             proc3StadiumLedEmission(p, id, q, qPixel) * dim);
        }
        s.albedo = clamp(s.albedo, 0.0, 1.0);
        s.roughness = clamp(s.roughness, 0.02, 1.0);
        s.metallic = clamp(s.metallic, 0.0, 1.0);
        s.ao = clamp(s.ao, 0.08, 1.0);
        s.height = clamp(s.height, 0.0, 1.0);
    }
    return s;
}

Proc3Sample proc3ApplyProfileAppearance(const ProceduralTextureParamsGpu p,
                                        Proc3Sample s, vec3 q,
                                        float qPixel) {
    return proc3ApplyProfileAppearanceAt(
        p, s, q, qPixel, vec3(0.0), vec3(0.0, 1.0, 0.0),
        proc3StadiumWeatherDisabled(), false);
}

Proc3Sample proc3ApplyProfileAppearanceScene(const ProceduralTextureParamsGpu p,
                                             Proc3Sample s, vec3 q,
                                             float qPixel, vec3 worldPos,
                                             vec3 worldNormal,
                                             uvec4 surfaceRuntime) {
    return proc3ApplyProfileAppearanceAt(
        p, s, q, qPixel, worldPos, worldNormal,
        proc3StadiumDecodeWeather(surfaceRuntime), true);
}

#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY
#endif // PROC3_APPEARANCE_GLSL
