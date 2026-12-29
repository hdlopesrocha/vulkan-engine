#ifndef SKY_UNIFORM_GLSL
#define SKY_UNIFORM_GLSL

// Canonical sky + volumetric-cloud + snow + aurora + atmospheric-SDF + ground
// flying-dust + moon illusion/moonlight + thunderstorm/rain/surface-water UBO
// (std140, 1584 B), set=0 binding=6.
// Single definition shared with the CPU: src/render/gpu/ubo/SkyUniform.hpp — same
// names, fields and offsets.
// Offset table (verified against the C++ static_asserts):
//   horizonColor 0, warmth 12, zenithColor 16, exponent 28,
//   nightHorizonColor 32, sunFlare 44, nightZenithColor 48, nightIntensity 60,
//   starIntensity 64, skyMode 68, cloudsEnabled 72, lowEnabled 76,
//   midEnabled 80, highEnabled 84, densityScale 88, windResponse 92,
//   windTime 96, detailStrength 100, cloudTime 104, shadowStrength 108,
//   raymarchSteps 112, lightSteps 116, lowCoverage 120, lowDensity 124,
//   lowScale 128, lowWindSpeedMul 132, lowBaseHeight 136, lowThickness 140,
//   midCoverage 144, midDensity 148, midScale 152, midWindSpeedMul 156,
//   midBaseHeight 160, midThickness 164, highCoverage 168, highDensity 172,
//   highScale 176, highWindSpeedMul 180, highBaseHeight 184, highThickness 188,
//   silverLining 192, ambientBoost 196, sunForwardG 200, exposure 204,
//   timeScale 208, cloudRaycastPixelSize 212, invScreenSize 216,
//   cloudWindDrift 224, then the atmosphere block:
//   fogColor 240, fogDensity 252, scatterRayleigh 256, fogDistanceDensity 268,
//   scatterMie 272, fogHeightFalloff 284, fogReferenceAltitude 288,
//   scatterMieG 292, atmosphereHeight 296, scatterStrength 300,
//   fogMaxDistance 304, sunScatterIntensity 308, sunScatterAmbient 312,
//   fogNoiseStrength 316, volumetricShadowSteps 320, atmosphereEnabled 324,
//   atmosphereQuality 328, cloudShadowSoftness 332, then the celestial block:
//   moonDirection 336, moonAngularRadius 348, moonTint 352, moonBrightness 364,
//   moonEarthshine 368, starMapIntensity 372, starMapTilt 376, starMapYaw 380,
//   moonEnabled 384, starMapEnabled 388.
//   cloudTint 400, cloudTintPadding 412, then the dynamic-snow block:
//   snowEnabled 416, snowAmount 420, snowTemperatureC 424,
//   snowLapseRateCPerKm 428, snowMaxHeight 432, snowMeltTempC 436,
//   snowFreezeTempC 440, snowSlopeStart 444, snowSlopeFull 448,
//   snowNoiseScale 452, snowTemperatureJitterC 456,
//   snowReferenceAltitude 460, snowColor 464, snowRoughness 476,
//   moonTexturesEnabled 480, auroraType 484, then the aurora block
//   (src/world/weather/AuroraSettings): auroraColorLow 496, auroraIntensity 508,
//   auroraColorHigh 512, auroraCoverage 524, auroraHeight 528, auroraSpeed
//   532, auroraTwist 536, auroraIterations 540, auroraGlow 544, auroraTime
//   548, auroraEnabled 552, auroraFrame 556 (488..495 is std140 padding
//   before the first vec3),
//   then the atmospheric-SDF block (src/world/weather/AtmosphericSdfSettings):
//   atmSdfMode 560, atmSdfLayout 576, atmSdfMaterial 592, atmSdfColor 608,
//   atmSdfScale 624, atmSdfRotation 640, atmSdfPrimitive0 656,
//   atmSdfPrimitive1 672, atmSdfExtras 688, then the ground flying-dust block
//   (src/world/weather/DustSettings): dustMode 704, dustShape 720, dustWarp 736,
//   dustMaterial 752, dustColor 768, dustWind 784, atmSdfMotion 800,
//   atmSdfMask 816, atmSdfMaskParams 832, then the moon block:
//   moonApparentDirection 848, moonApparentMagnification 860,
//   moonIllusionParams 864, moonAtmosphereParams 880, moonHaloParams 896,
//   moonLightColor 912, moonPhaseParams 928, moonShadowParams 944,
//   moonTransmittance 960.
// Phase 1 cloud morphology appended after the precipitation block:
//   lowMorphology 1280, lowMorphologyDetail 1296, midMorphology 1312,
//   midMorphologyDetail 1328, highMorphology 1344, highMorphologyDetail 1360.
// Phase 2 cloud lighting tail: cloudLightingA 1376, cloudLightingB 1392.
// Phase 3 weather-evolution tail: cloudDynamicsA 1408 .. cloudDynamicsF 1488.
// Phase 4 planetary atmosphere tail: atmospherePlanet 1504, atmosphereOptics
//   1520.
// Phase 5 LOD tail: cloudLodA 1536, cloudLodB 1552.
// Phase 6 cloud shadow tail: cloudShadowParams 1568
//   (1584 B = 99 x vec4, std140 block size).
// Flags are uint (compare with == 0u / != 0u).
struct SkyUniform {
    vec3 horizonColor;      // offset   0
    float warmth;           // offset  12
    vec3 zenithColor;       // offset  16
    float exponent;         // offset  28
    vec3 nightHorizonColor; // offset  32
    float sunFlare;         // offset  44
    vec3 nightZenithColor;  // offset  48
    float nightIntensity;   // offset  60
    float starIntensity;    // offset  64
    uint skyMode;           // offset  68  0 gradient, 1 grid
    uint cloudsEnabled;     // offset  72
    uint lowEnabled;        // offset  76
    uint midEnabled;        // offset  80
    uint highEnabled;       // offset  84
    float densityScale;     // offset  88
    float windResponse;     // offset  92  cloud gain on the shared wind field
    float windTime;         // offset  96  real shared-wind clock (seconds)
    float detailStrength;   // offset 100
    float cloudTime;        // offset 104  advanced on CPU
    float shadowStrength;   // offset 108
    float raymarchSteps;    // offset 112
    float lightSteps;       // offset 116
    float lowCoverage;      // offset 120
    float lowDensity;       // offset 124
    float lowScale;         // offset 128
    float lowWindSpeedMul;  // offset 132
    float lowBaseHeight;    // offset 136
    float lowThickness;     // offset 140
    float midCoverage;      // offset 144
    float midDensity;       // offset 148
    float midScale;         // offset 152
    float midWindSpeedMul;  // offset 156
    float midBaseHeight;    // offset 160
    float midThickness;     // offset 164
    float highCoverage;     // offset 168
    float highDensity;      // offset 172
    float highScale;        // offset 176
    float highWindSpeedMul; // offset 180
    float highBaseHeight;   // offset 184
    float highThickness;    // offset 188
    float silverLining;     // offset 192
    float ambientBoost;     // offset 196
    float sunForwardG;      // offset 200
    float exposure;         // offset 204
    float timeScale;        // offset 208
    float cloudRaycastPixelSize; // offset 212  one cloud ray per NxN px block
    vec2 invScreenSize;     // offset 216  swapchain inverse size (ray UV)
    // Accumulated cloud wind displacement (world metres): integrated on the
    // host from the shared wind field's ambient fBm velocity, so the cloud
    // pattern drifts with the live wind instead of a fixed direction * time.
    vec2 cloudWindDrift;    // offset 224

    // ── Atmosphere: depth fog, height fog, scattering (Atmosphere.glsl) ──
    // Artist fog tint. Blended into the ambient (sky-dome) in-scatter; the
    // sun-driven part is derived from the Rayleigh/Mie model.
    vec3 fogColor;               // offset 240
    // Extinction at the reference altitude (1/m). 0 disables all fog.
    float fogDensity;            // offset 252
    // Rayleigh coefficient (1/m): strongly wavelength dependent, drives the
    // blue of the sky-scattered light and the red of a low sun.
    vec3 scatterRayleigh;        // offset 256
    // Homogeneous (altitude-independent) extinction, 1/m: the haze that
    // lingers for kilometres without following the height profile.
    float fogDistanceDensity;    // offset 268
    // Mie coefficient (1/m): broad, near-white aerosol scattering.
    vec3 scatterMie;             // offset 272
    // Height falloff (1/m): density halves every ln(2)/falloff metres above
    // the reference altitude. 0 = homogeneous (no height dependence).
    float fogHeightFalloff;      // offset 284
    // Altitude (m) at which fogDensity applies (sea level / valley floor).
    float fogReferenceAltitude;  // offset 288
    // Henyey-Greenstein anisotropy for the Mie lobe (-0.95..0.95).
    float scatterMieG;           // offset 292
    // Scale height (m) of the exponential scattering layer.
    float atmosphereHeight;      // offset 296
    // Artistic blend 0..1 between sky-coloured and physically tinted
    // in-scatter (0 = fog invisible against the sky).
    float scatterStrength;       // offset 300
    // Longest distance (m) the atmosphere is integrated over; rays that miss
    // geometry use this (and the sky probe's far plane).
    float fogMaxDistance;        // offset 304
    // Sun single-scatter strength relative to the local sky luminance.
    float sunScatterIntensity;   // offset 308
    // How much the fog tint replaces the pure sky radiance in the ambient
    // term (0 = pure sky, 1 = pure fog tint).
    float sunScatterAmbient;     // offset 312
    // Optional low-frequency 3D noise on the fog density (0 = smooth).
    float fogNoiseStrength;      // offset 316
    // Cloud-shadow taps along the fog ray used by the volumetric probe
    // (1 = single midpoint sample, 2..8 = stratified quadrature).
    float volumetricShadowSteps; // offset 320
    // Master gate for depth/height fog + aerial perspective.
    uint atmosphereEnabled;      // offset 324
    // 0 = low, 1 = medium, 2 = high (drives the volumetric probe budget).
    uint atmosphereQuality;      // offset 328
    // Cloud penumbra width (world metres): widens the coverage remap
    // symmetrically, so moving shadows never have hard edges. 0 = crisp.
    float cloudShadowSoftness;   // offset 332

    // ── Celestial sphere: real star photo + moon (CelestialSphere.glsl) ──
    // Unit direction toward the moon; the phase is derived from the scene
    // light direction, so this only positions the moon on the sphere.
    vec3 moonDirection;          // offset 336
    // Half the authored apparent diameter in radians (0.26° for the real moon).
    float moonAngularRadius;     // offset 348
    // Surface albedo tint (neutral grey, slightly warm).
    vec3 moonTint;               // offset 352
    // Multiplier on the lit lunar surface radiance.
    float moonBrightness;        // offset 364
    // Faint blue earth-shine on the unlit hemisphere.
    float moonEarthshine;        // offset 368
    // Radiance multiplier on the equirectangular all-sky photo.
    float starMapIntensity;      // offset 372
    // Galactic-plane tilt / spin of the star photo (radians).
    float starMapTilt;           // offset 376
    float starMapYaw;            // offset 380
    // Gates (0 = off). starMapEnabled is cleared when the photo is missing.
    uint moonEnabled;            // offset 384
    uint starMapEnabled;         // offset 388

    // ── Cloud colour ──
    // Final cloud radiance multiplier driven by the src/world/weather/season system.
    vec3 cloudTint;              // offset 400
    float cloudTintPadding;      // offset 412

    // ── Dynamic ground snow (src/world/weather/SnowSettings) ──
    uint snowEnabled;            // offset 416
    float snowAmount;            // offset 420
    float snowTemperatureC;      // offset 424
    float snowLapseRateCPerKm;   // offset 428
    float snowMaxHeight;         // offset 432
    float snowMeltTempC;         // offset 436
    float snowFreezeTempC;       // offset 440
    float snowSlopeStart;        // offset 444
    float snowSlopeFull;         // offset 448
    float snowNoiseScale;        // offset 452
    float snowTemperatureJitterC; // offset 456
    float snowReferenceAltitude; // offset 460
    vec3 snowColor;              // offset 464
    float snowRoughness;         // offset 476

    // 1 when the lunar albedo/normal/surface maps are bound at 30/31/32.
    uint moonTexturesEnabled;    // offset 480
    // Aurora pattern selector (src/world/weather/AuroraType.hpp): 0 IFS, 1 ridged noise,
    // 2 plasma curtain, 3 plasma vortex, 4 vertical volumetric.
    float auroraType;            // offset 484
    // 8 B std140 pad (488..495) before the next vec3.

    // ── Aurora (src/world/weather/AuroraSettings) ──
    // Read by includes/weather/Aurora.glsl; the IFS compute passes also use
    // the block. auroraEnabled == 0u early-outs to black; auroraTime is the
    // global sky clock (auroraSpeed scales it); auroraFrame selects the
    // per-frame layer of the 3-layer IFS aurora texture array.
    vec3 auroraColorLow;         // offset 496
    float auroraIntensity;       // offset 508
    vec3 auroraColorHigh;        // offset 512
    float auroraCoverage;        // offset 524
    float auroraHeight;          // offset 528  dir.y of the top fade
    float auroraSpeed;           // offset 532
    float auroraTwist;           // offset 536  IFS twist radians
    float auroraIterations;      // offset 540  chaos-game steps (8..48)
    float auroraGlow;            // offset 544
    float auroraTime;            // offset 548  global sky clock (s)
    uint auroraEnabled;          // offset 552
    float auroraFrame;           // offset 556  aurora texture layer (0..2)

    // ── Atmospheric SDF (src/world/weather/AtmosphericSdfSettings) ──
    // Repeated brush-style SDFs ray marched in the post-process pass before
    // the atmosphere so fog applies. Packed independently of
    // atmosphereEnabled; atmSdfMode.x is the master gate.
    vec4 atmSdfMode;             // offset 560  x enabled, y infiniteRepetition, z sdfType, w steps
    vec4 atmSdfLayout;           // offset 576  x spacing, y jitter, z maxDistance, w fadeStart
    vec4 atmSdfMaterial;         // offset 592  x fadeEnd, y opacity, z emission, w roughness
    vec4 atmSdfColor;            // offset 608  rgb colour, w boundRadius
    vec4 atmSdfScale;            // offset 624  xyz shapeScale, w rotationSpeed
    vec4 atmSdfRotation;         // offset 640  quaternion xyzw from Rotation yaw/pitch/roll
    vec4 atmSdfPrimitive0;       // offset 656  brush params0 packed by sdfType
    vec4 atmSdfPrimitive1;       // offset 672  brush params1 packed by sdfType
    vec4 atmSdfExtras;           // offset 688  x seed, y positionMode (0 Fibonacci, 1 blue noise, 2 Perlin FBM), z fbmFrequency, w fbmOctaves

    // ── Ground flying dust (src/world/weather/DustSettings) ──
    // Procedural volumetric dust layer ray marched in the post-process before
    // the atmosphere and driven by the shared wind field. dustMode.x is the
    // master gate; dustWind.xy is the host-integrated shared-wind drift (m).
    vec4 dustMode;               // offset 704  x enabled 0/1, y steps (8..64), z maxDistance (m), w baseHeight (m)
    vec4 dustShape;              // offset 720  x height (m), y coverage (0..1), z noiseScale (1/m), w fbmOctaves (1..6)
    vec4 dustWarp;               // offset 736  x domainWarp (0..4), y turbulence (0..1), z windResponse (0..4), w speed (0..5)
    vec4 dustMaterial;           // offset 752  x density (0..2), y brightness (0..3), zw reserved 0
    vec4 dustColor;              // offset 768  rgb color, w reserved 0
    vec4 dustWind;               // offset 784  xy host-integrated shared-wind drift (m), zw reserved 0
    // Motion / surface packing: x = windDrivenPositions (cell offsets follow
    // the local shared wind-field direction), y = organicRotation (per-cell
    // noise-driven tumbling rotation), z = surfaceMode (0 solid, 1 water),
    // w = brush/material index (0..255).
    vec4 atmSdfMotion;           // offset 800
    // Repetition mask: x maskMode (0 disabled, 1 Perlin FBM, 2 ridged Perlin),
    // y maskFrequency (cell units), z maskOctaves, w maskThreshold (0..1).
    vec4 atmSdfMask;             // offset 816
    // x maskMinScale (0.05..1), yzw reserved 0.
    vec4 atmSdfMaskParams;       // offset 832

    // ── Moon appearance, illusion, refraction and Moonlight ──
    vec3 moonApparentDirection;  // offset 848  refraction-lifted visual direction
    float moonApparentMagnification; // offset 860  artistic scale (physical radius unchanged)
    vec4 moonIllusionParams;     // offset 864  x enabled, y maxMag, z horizonInfluence, w curve
    vec4 moonAtmosphereParams;   // offset 880  x refractionEnabled, y liftRad, z compression, w haze01
    vec4 moonHaloParams;         // offset 896  x haloEnabled, y intensity, z radiusRad, w elevationDeg
    vec4 moonLightColor;         // offset 912  rgb Moonlight radiance, w active
    vec4 moonPhaseParams;        // offset 928  x illuminatedFraction, y phaseAngleRad, z phaseFactor, w intensity
    vec4 moonShadowParams;       // offset 944  x castShadows, y softness, z physicalDeg, w apparentDeg
    vec4 moonTransmittance;      // offset 960  rgb transmittance, w atmosphereEnabled
    // ── Thunderstorm / GPU rain / dynamic surface water ──
    vec4 lightningColorFlash;      // offset 976  rgb flash colour, w flash intensity (0..4)
    vec4 lightningDirectionDistance; // offset 992  xyz normalized sky direction, w distance (m)
    vec4 lightningParams;          // offset 1008  x seed 0..1, y age 0..1, z duration s, w visible gate
    vec4 precipitationFx;          // offset 1024  x rain 0..4, y density, z fall velocity m/s, w wind turbulence
    vec4 surfaceWaterGrid;         // offset 1040  x origin X, y origin Z, z cell size m, w inv cell size
    vec4 surfaceWaterLayout;       // offset 1056  x poolTilesX, y poolTilesZ, z tileCells, w enabled gate
    vec4 surfaceWaterVisual;       // offset 1072  x puddle threshold, y sensitivity, z ripple, w wetness response
    vec4 surfaceWaterWeather;      // offset 1088  x accumulation, y evaporation, z retention, w runoff
    // ── Phase 8 spatial climate shading/SDF modulation ──
    vec4 climateSnow;              // offset 1104  x enabled, yz wind dir XZ, w accumulation scale
    vec4 climateAtmosphere;        // offset 1120  x precip scale, y orographic, z rain shadow, w solar
    vec4 climateSnowMelt;          // offset 1136  x snow melt, y snowline offset m, z wetness, w humidity
    vec4 climateSolar;             // offset 1152  xyz to-sun, w moisture availability
    // ── Phase 9 physically based atmosphere / fog / precipitation ──
    // atmosphereModel: x physical sky 0/1, y ozone absorption strength,
    // z multiple-scattering approximation, w sky LUT exposure.
    vec4 atmosphereModel;          // offset 1168
    // atmosphereLighting: x direct sun LUT attenuation strength,
    // y ambient sky tint strength, zw reserved.
    vec4 atmosphereLighting;       // offset 1184
    // atmosphereQualityParams: x quality tier (0..3), y local fog taps,
    // z precipitation density scale, w reserved.
    vec4 atmosphereQualityParams;  // offset 1200
    // atmosphereFog: x local fog density 1/m, y local fog scale height m,
    // z local fog max range m, w wind drift response.
    vec4 atmosphereFog;            // offset 1216
    // atmosphereFogMap: x enabled 0/1, y origin X, z origin Z, w inv size X.
    vec4 atmosphereFogMap;         // offset 1232
    // atmosphereFogMapRect: x inv size Z, y climate cloud coverage (-1 off),
    // z climate mean temperature C, w reserved.
    vec4 atmosphereFogMapRect;     // offset 1248
    // precipitationParams: x drop size scale, y wind strength,
    // z visibility scale, w manual wind direction radians.
    vec4 precipitationParams;      // offset 1264

    // ── Phase 1 cloud morphology (src/world/weather/CloudMorphologySettings) ──
    // Per tier: A = (profile id, formationScale, verticalDevelopment,
    // lobeScale); B = (structuralComplexity, anvilDevelopment, edgeErosion,
    // internalDensityVariation). Consumed by includes/weather/Clouds.glsl.
    vec4 lowMorphology;            // offset 1280
    vec4 lowMorphologyDetail;      // offset 1296
    vec4 midMorphology;            // offset 1312
    vec4 midMorphologyDetail;      // offset 1328
    vec4 highMorphology;           // offset 1344
    vec4 highMorphologyDetail;     // offset 1360

    // ── Phase 2 cloud lighting (src/world/weather/CloudSettings) ──
    // A = (directLightIntensity, multipleScattering, internalLightAttenuation,
    // densityLightingResponse); B = (ambientSkyContribution,
    // moonlightContribution, lightningIllumination, reserved 0).
    vec4 cloudLightingA;           // offset 1376
    vec4 cloudLightingB;           // offset 1392

    // ── Phase 3 dynamic weather/evolution snapshot (CloudDynamicsSettings) ──
    // A = (enabled, simTime, humidity, temperatureC)
    // B = (pressureHpa, stability, verticalMotion, convection)
    // C = (cloudDevelopment, precipitationPotential, stormIntensity, windShear)
    // D = (frontDirX, frontDirZ, frontPositionKm, frontWidthKm)
    // E = (frontStrength, stormCenterXKm, stormCenterZKm, stormRadiusKm)
    // F = (windX, windZ, cloudWater, visibilityKm)
    vec4 cloudDynamicsA;           // offset 1408
    vec4 cloudDynamicsB;           // offset 1424
    vec4 cloudDynamicsC;           // offset 1440
    vec4 cloudDynamicsD;           // offset 1456
    vec4 cloudDynamicsE;           // offset 1472
    vec4 cloudDynamicsF;           // offset 1488

    // ── Phase 4 planetary atmosphere / sky geometry ──
    // atmospherePlanet: x scaleMode (0 local, 1 planet), y planetRadiusMeters,
    // z topAltitudeMeters, w cloudAtmosphereAttenuation.
    // atmosphereOptics: x aerosolDensity, y visibilityKm, zw reserved 0.
    vec4 atmospherePlanet;         // offset 1504
    vec4 atmosphereOptics;         // offset 1520

    // ── Phase 5 multi-scale cloud LOD ──
    // cloudLodA: x lodFeaturePixels, y lodTransitionWidth, z lodCloseDetail,
    //            w lodMediumDetail.
    // cloudLodB: x lodDistantQuality, y shadowDetail, zw reserved 0.
    vec4 cloudLodA;                // offset 1536
    vec4 cloudLodB;                // offset 1552

    // ── Phase 6 cloud/shadow environmental interaction ──
    // cloudShadowParams: x cloudShadowOpticalDepth, y cloudShadowOverlapFloor,
    // zw reserved 0.
    vec4 cloudShadowParams;        // offset 1568
};

#endif // SKY_UNIFORM_GLSL
