#pragma once
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// Canonical sky + volumetric-cloud + snow + aurora + atmospheric-SDF + ground
// flying-dust + moon illusion/moonlight + thunderstorm/surface-water UBO
// (std140, 1584 B), set=0 binding=6.
// Single definition shared with the GLSL twin shaders/ubo/SkyUniform.glsl —
// same names, fields and offsets; uploaded verbatim (memcpy) by SkySphere.
// Colours keep their conceptual vec3 grouping; gradient/cloud scalars are
// individual fields; flags are uint32 (GLSL bool is not a host-shareable
// block type). Member alignment is pinned with alignas to the std140 rules
// (vec3 -> 16) so the layout never depends on glm packing.
struct alignas(16) SkyUniform {
    alignas(16) glm::vec3 horizonColor{0.0f};      // offset   0
    float warmth = 0.0f;                           // offset  12
    alignas(16) glm::vec3 zenithColor{0.0f};       // offset  16
    float exponent = 0.0f;                         // offset  28
    alignas(16) glm::vec3 nightHorizonColor{0.0f}; // offset  32
    float sunFlare = 0.0f;                         // offset  44
    alignas(16) glm::vec3 nightZenithColor{0.0f};  // offset  48
    float nightIntensity = 0.0f;                   // offset  60
    float starIntensity = 0.0f;                    // offset  64
    uint32_t skyMode = 0u;                         // offset  68  0 gradient, 1 grid
    uint32_t cloudsEnabled = 0u;                   // offset  72
    uint32_t lowEnabled = 0u;                      // offset  76
    uint32_t midEnabled = 0u;                      // offset  80
    uint32_t highEnabled = 0u;                     // offset  84
    float densityScale = 0.0f;                     // offset  88
    float windResponse = 0.0f;                     // offset  92  cloud gain on the shared wind field
    float windTime = 0.0f;                         // offset  96  real shared-wind clock (seconds)
    float detailStrength = 0.0f;                   // offset 100
    float cloudTime = 0.0f;                        // offset 104  advanced on CPU
    float shadowStrength = 0.0f;                   // offset 108
    float raymarchSteps = 0.0f;                    // offset 112
    float lightSteps = 0.0f;                       // offset 116
    float lowCoverage = 0.0f;                      // offset 120
    float lowDensity = 0.0f;                       // offset 124
    float lowScale = 0.0f;                         // offset 128
    float lowWindSpeedMul = 0.0f;                  // offset 132
    float lowBaseHeight = 0.0f;                    // offset 136
    float lowThickness = 0.0f;                     // offset 140
    float midCoverage = 0.0f;                      // offset 144
    float midDensity = 0.0f;                       // offset 148
    float midScale = 0.0f;                         // offset 152
    float midWindSpeedMul = 0.0f;                  // offset 156
    float midBaseHeight = 0.0f;                    // offset 160
    float midThickness = 0.0f;                     // offset 164
    float highCoverage = 0.0f;                     // offset 168
    float highDensity = 0.0f;                      // offset 172
    float highScale = 0.0f;                        // offset 176
    float highWindSpeedMul = 0.0f;                 // offset 180
    float highBaseHeight = 0.0f;                   // offset 184
    float highThickness = 0.0f;                    // offset 188
    float silverLining = 0.0f;                     // offset 192
    float ambientBoost = 0.0f;                     // offset 196
    float sunForwardG = 0.0f;                      // offset 200
    float exposure = 0.0f;                         // offset 204
    float timeScale = 0.0f;                        // offset 208
    // Cloud ray-cast quality (Settings::raycastPixelSize): one cloud ray per
    // NxN screen-pixel block (block center). invScreenSize maps gl_FragCoord
    // -> UV and is set per frame from the swapchain size.
    float cloudRaycastPixelSize = 2.0f;            // offset 212
    alignas(8) glm::vec2 invScreenSize{0.0f};      // offset 216
    // Accumulated cloud-domain wind displacement (world metres, integrated on
    // the host from the SHARED wind field's ambient fBm velocity): the cloud
    // pattern drifts along the live wind instead of a fixed direction * time.
    alignas(8) glm::vec2 cloudWindDrift{0.0f};     // offset 224

    // ── Atmosphere: depth fog, height fog, scattering ──
    // Consumed by shaders/includes/weather/Atmosphere.glsl. See
    // src/world/weather/AtmosphereSettings.hpp for the authored defaults and units.
    alignas(16) glm::vec3 fogColor{0.0f};          // offset 240
    float fogDensity = 0.0f;                       // offset 252  1/m at ref altitude
    alignas(16) glm::vec3 scatterRayleigh{0.0f};   // offset 256  1/m
    // Homogeneous (altitude-independent) extinction, 1/m. Adds the haze that
    // lingers for kilometres without following the height profile.
    float fogDistanceDensity = 0.0f;               // offset 268  1/m
    alignas(16) glm::vec3 scatterMie{0.0f};        // offset 272  1/m
    float fogHeightFalloff = 0.0f;                 // offset 284  1/m
    float fogReferenceAltitude = 0.0f;             // offset 288  m
    float scatterMieG = 0.0f;                      // offset 292  HG g
    float atmosphereHeight = 0.0f;                 // offset 296  m
    float scatterStrength = 0.0f;                  // offset 300  0..1 blend
    float fogMaxDistance = 0.0f;                   // offset 304  m
    float sunScatterIntensity = 0.0f;              // offset 308
    float sunScatterAmbient = 0.0f;                // offset 312
    float fogNoiseStrength = 0.0f;                 // offset 316
    float volumetricShadowSteps = 0.0f;            // offset 320
    uint32_t atmosphereEnabled = 0u;               // offset 324
    uint32_t atmosphereQuality = 0u;               // offset 328
    float cloudShadowSoftness = 0.0f;              // offset 332

    // ── Celestial sphere: real star photo + moon ──
    // Consumed by shaders/includes/weather/CelestialSphere.glsl. The moon is a
    // lit sphere whose direction is authored here; its phase follows the
    // scene light direction, and its colour is extinguished per channel by
    // the atmosphere block above (Rayleigh/Mie + airmass).
    alignas(16) glm::vec3 moonDirection{0.0f, 0.0f, 1.0f}; // offset 336 unit dir toward the moon
    float moonAngularRadius = 0.0f;                // offset 348 radians (authored diameter / 2)
    alignas(16) glm::vec3 moonTint{1.0f};          // offset 352 surface albedo tint
    float moonBrightness = 0.0f;                   // offset 364 lit-surface multiplier
    float moonEarthshine = 0.0f;                   // offset 368 dark-side glow
    float starMapIntensity = 0.0f;                 // offset 372 photo radiance multiplier
    float starMapTilt = 0.0f;                      // offset 376 galactic-plane tilt (radians)
    float starMapYaw = 0.0f;                       // offset 380 spin around the zenith (radians)
    uint32_t moonEnabled = 0u;                     // offset 384
    uint32_t starMapEnabled = 0u;                  // offset 388 texture present and enabled

    // ── Cloud colour ──
    // Multiplies the final cloud radiance (weather/season "cloud colour":
    // warm white, storm grey, cold blue). Padding keeps the block 16-byte
    // aligned and every byte explicitly authored.
    alignas(16) glm::vec3 cloudTint{1.0f};          // offset 400
    float cloudTintPadding = 0.0f;                  // offset 412

    // ── Dynamic ground snow (src/world/weather/SnowSettings) ──
    // Procedural snow SDF + shading layer. Not stored in the octree; the
    // terrain raymarch folds it into the field and the solid shader blends its
    // albedo. Temperature drops with altitude; coverage fades between
    // meltTempC and freezeTempC and is gated by the upward surface normal.
    uint32_t snowEnabled = 0u;                     // offset 416
    float snowAmount = 0.0f;                       // offset 420
    float snowTemperatureC = 20.0f;                // offset 424
    float snowLapseRateCPerKm = 6.5f;              // offset 428
    float snowMaxHeight = 1.5f;                    // offset 432
    float snowMeltTempC = 2.0f;                    // offset 436
    float snowFreezeTempC = -2.0f;                 // offset 440
    float snowSlopeStart = 0.55f;                  // offset 444
    float snowSlopeFull = 0.78f;                   // offset 448
    float snowNoiseScale = 0.008f;                 // offset 452
    float snowTemperatureJitterC = 3.0f;           // offset 456
    float snowReferenceAltitude = 0.0f;            // offset 460
    alignas(16) glm::vec3 snowColor{0.93f, 0.95f, 1.0f}; // offset 464
    float snowRoughness = 0.90f;                   // offset 476

    // 1 when the real lunar albedo/normal/surface maps are loaded and bound
    // at 30/31/32; 0 uses the procedural moon disc.
    uint32_t moonTexturesEnabled = 0u;             // offset 480
    // Aurora pattern selector (src/world/weather/AuroraType.hpp), 0..4. This occupies the
    // first 4 bytes of the former 12-byte std140 pad; the next vec3 still
    // starts on its 16-byte boundary at offset 496.
    float auroraType = 0.0f;                       // offset 484
    // 8 B std140 pad (offsets 488..495).

    // ── Aurora (src/world/weather/AuroraSettings) ──
    // IFS "flame" density accumulated by the GPU chaos-game compute passes
    // (shaders/computation/weather/) and sampled by
    // shaders/includes/weather/Aurora.glsl through binding 33; types 1..4 are
    // evaluated procedurally in that shader from the same block. auroraCoverage,
    // auroraTwist, auroraIterations and auroraGlow drive the IFS compute passes;
    // auroraTime is the global sky clock scaled by auroraSpeed. Enabled == 0
    // makes the sky shader early-out to black. auroraFrame selects the
    // per-frame layer of the 3-layer aurora texture array.
    alignas(16) glm::vec3 auroraColorLow{0.16f, 1.0f, 0.45f};   // offset 496
    float auroraIntensity = 0.0f;                  // offset 508
    alignas(16) glm::vec3 auroraColorHigh{0.45f, 0.25f, 0.95f}; // offset 512
    float auroraCoverage = 0.0f;                   // offset 524
    float auroraHeight = 0.75f;                    // offset 528  dir.y of the top fade
    float auroraSpeed = 0.0f;                      // offset 532
    float auroraTwist = 0.0f;                      // offset 536  IFS twist radians
    float auroraIterations = 0.0f;                 // offset 540  chaos-game steps (8..48)
    float auroraGlow = 0.0f;                       // offset 544
    float auroraTime = 0.0f;                       // offset 548  global sky clock (s)
    uint32_t auroraEnabled = 0u;                   // offset 552
    float auroraFrame = 0.0f;                      // offset 556  aurora texture layer (0..2)

    // ── Atmospheric SDF (src/world/weather/AtmosphericSdfSettings) ──
    // Repeated brush-style SDFs ray marched in the post-process pass before
    // the atmosphere so fog applies to them. Packed independently of
    // atmosphereEnabled: atmSdfMode.x is the master gate.
    alignas(16) glm::vec4 atmSdfMode{0.0f};        // offset 560  x enabled, y infiniteRepetition, z sdfType, w steps
    alignas(16) glm::vec4 atmSdfLayout{0.0f};      // offset 576  x spacing, y jitter, z maxDistance, w fadeStart
    alignas(16) glm::vec4 atmSdfMaterial{0.0f};    // offset 592  x fadeEnd, y opacity, z emission, w roughness
    alignas(16) glm::vec4 atmSdfColor{0.0f};       // offset 608  rgb colour, w boundRadius
    alignas(16) glm::vec4 atmSdfScale{0.0f};       // offset 624  xyz shapeScale, w rotationSpeed
    alignas(16) glm::vec4 atmSdfRotation{0.0f};    // offset 640  quaternion xyzw from Rotation yaw/pitch/roll
    alignas(16) glm::vec4 atmSdfPrimitive0{0.0f};  // offset 656  brush params0 packed by sdfType
    alignas(16) glm::vec4 atmSdfPrimitive1{0.0f};  // offset 672  brush params1 packed by sdfType
    alignas(16) glm::vec4 atmSdfExtras{0.0f};      // offset 688  x seed, y positionMode (0 Fibonacci, 1 blue noise, 2 Perlin FBM), z fbmFrequency, w fbmOctaves

    // ── Ground flying dust (src/world/weather/DustSettings) ──
    // Procedural volumetric dust layer ray marched in the post-process before
    // the atmosphere and driven by the shared wind field. dustMode.x is the
    // master gate; dustWind.xy is the host-integrated shared-wind drift (m).
    alignas(16) glm::vec4 dustMode{0.0f};          // offset 704  x enabled 0/1, y steps (8..64), z maxDistance (m), w baseHeight (m)
    alignas(16) glm::vec4 dustShape{0.0f};         // offset 720  x height (m), y coverage (0..1), z noiseScale (1/m), w fbmOctaves (1..6)
    alignas(16) glm::vec4 dustWarp{0.0f};          // offset 736  x domainWarp (0..4), y turbulence (0..1), z windResponse (0..4), w speed (0..5)
    alignas(16) glm::vec4 dustMaterial{0.0f};      // offset 752  x density (0..2), y brightness (0..3), zw reserved 0
    alignas(16) glm::vec4 dustColor{0.0f};         // offset 768  rgb color, w reserved 0
    alignas(16) glm::vec4 dustWind{0.0f};          // offset 784  xy host-integrated shared-wind drift (m), zw reserved 0
    // Motion / surface packing: x = windDrivenPositions (cell offsets follow
    // the local shared wind-field direction), y = organicRotation (per-cell
    // noise-driven tumbling rotation), z = surfaceMode (0 solid, 1 water),
    // w = brush/material index (clamped 0..255).
    alignas(16) glm::vec4 atmSdfMotion{0.0f};      // offset 800
    // Repetition mask: x maskMode (0 disabled, 1 Perlin FBM, 2 ridged Perlin),
    // y maskFrequency (cell units), z maskOctaves, w maskThreshold (0..1).
    alignas(16) glm::vec4 atmSdfMask{0.0f};        // offset 816
    // x maskMinScale (0.05..1), yzw reserved 0.
    alignas(16) glm::vec4 atmSdfMaskParams{0.0f};  // offset 832

    // ── Moon appearance, artistic illusion, refraction and Moonlight ──
    // Derived once per frame by weather::computeMoonRuntime() and packed by
    // SkySphere::fillSkyUniform. moonDirection above is the authoritative
    // physical direction (used by Moonlight/shadows); moonApparentDirection is
    // the refraction-lifted visual direction used only by the sky disc/halo.
    alignas(16) glm::vec3 moonApparentDirection{0.0f, 0.0f, 1.0f}; // offset 848
    float moonApparentMagnification = 1.0f;                       // offset 860
    // x enabled, y maxMagnification (1..1.6), z horizonInfluence, w curve.
    alignas(16) glm::vec4 moonIllusionParams{0.0f};               // offset 864
    // x refractionEnabled, y refractionLiftRad, z verticalCompression, w haze01.
    alignas(16) glm::vec4 moonAtmosphereParams{0.0f};             // offset 880
    // x haloEnabled, y haloIntensity, z haloRadiusRad, w elevationDeg.
    alignas(16) glm::vec4 moonHaloParams{0.0f};                   // offset 896
    // rgb final linear Moonlight radiance, w Moonlight active (0/1).
    alignas(16) glm::vec4 moonLightColor{0.0f};                   // offset 912
    // x illuminatedFraction, y phaseAngleRad, z phaseFactor, w lightIntensity.
    alignas(16) glm::vec4 moonPhaseParams{0.0f};                  // offset 928
    // x castShadows, y shadowSoftness, z physicalDiameterDeg, w apparentDiameterDeg.
    alignas(16) glm::vec4 moonShadowParams{0.0f};                 // offset 944
    // rgb atmospheric transmittance along the Moon path, w atmosphereEnabled.
    alignas(16) glm::vec4 moonTransmittance{1.0f};                // offset 960

    // ── Thunderstorm / GPU rain / dynamic surface water ──
    alignas(16) glm::vec4 lightningColorFlash{0.0f};              // offset 976
    alignas(16) glm::vec4 lightningDirectionDistance{0.0f, 1.0f, 0.0f, 1000.0f}; // offset 992
    alignas(16) glm::vec4 lightningParams{0.0f};                  // offset 1008
    alignas(16) glm::vec4 precipitationFx{0.0f};                  // offset 1024
    alignas(16) glm::vec4 surfaceWaterGrid{0.0f};                 // offset 1040
    alignas(16) glm::vec4 surfaceWaterLayout{0.0f};               // offset 1056
    alignas(16) glm::vec4 surfaceWaterVisual{0.0f};               // offset 1072
    alignas(16) glm::vec4 surfaceWaterWeather{0.0f};              // offset 1088

    // ── Phase 8 spatial climate shading/SDF modulation (ClimateRenderSettings) ──
    // climateSnow: x enabled 0/1, yz prevailing wind direction (toward, XZ),
    // w snow accumulation scale.
    alignas(16) glm::vec4 climateSnow{0.0f};                       // offset 1104
    // climateAtmosphere: x precipitation scale, y orographic strength,
    // z rain-shadow strength, w solar aspect/melt strength.
    alignas(16) glm::vec4 climateAtmosphere{0.0f};                 // offset 1120
    // climateSnowMelt: x snow melt scale, y snowline offset metres,
    // z ambient wetness [0,1], w relative humidity [0,1].
    alignas(16) glm::vec4 climateSnowMelt{0.0f};                   // offset 1136
    // climateSolar: xyz direction toward the sun for aspect melt, w moisture.
    alignas(16) glm::vec4 climateSolar{0.0f};                      // offset 1152

    // ── Phase 9 physically based atmosphere / fog / precipitation ──
    // atmosphereModel: x physical sky 0/1, y ozone absorption strength,
    // z multiple-scattering approximation, w sky LUT exposure.
    alignas(16) glm::vec4 atmosphereModel{0.0f};                   // offset 1168
    // atmosphereLighting: x direct sun LUT attenuation strength,
    // y ambient sky tint strength, zw reserved.
    alignas(16) glm::vec4 atmosphereLighting{0.0f};                // offset 1184
    // atmosphereQualityParams: x quality tier (0..3), y local fog taps,
    // z precipitation density scale, w reserved.
    alignas(16) glm::vec4 atmosphereQualityParams{0.0f};           // offset 1200
    // atmosphereFog: x local fog density 1/m, y local fog scale height m,
    // z local fog max range m, w wind drift response.
    alignas(16) glm::vec4 atmosphereFog{0.0f};                     // offset 1216
    // atmosphereFogMap: x enabled 0/1, y origin X, z origin Z, w inv size X.
    alignas(16) glm::vec4 atmosphereFogMap{0.0f};                  // offset 1232
    // atmosphereFogMapRect: x inv size Z, y climate cloud coverage (-1 off),
    // z climate mean temperature C, w reserved.
    alignas(16) glm::vec4 atmosphereFogMapRect{0.0f};              // offset 1248
    // precipitationParams: x drop size scale, y wind strength,
    // z visibility scale, w manual wind direction radians.
    alignas(16) glm::vec4 precipitationParams{0.0f};               // offset 1264

    // ── Phase 1 cloud morphology (src/world/weather/CloudMorphologySettings) ──
    // Appended after the Phase 9 tail. Per tier: A = (profile, formationScale,
    // verticalDevelopment, lobeScale); B = (structuralComplexity,
    // anvilDevelopment, edgeErosion, internalDensityVariation). Profile is
    // stored as a float enum id (CloudMorphologyProfile). Consumed by
    // shaders/includes/weather/Clouds.glsl.
    alignas(16) glm::vec4 lowMorphology{0.0f};                     // offset 1280
    alignas(16) glm::vec4 lowMorphologyDetail{0.0f};               // offset 1296
    alignas(16) glm::vec4 midMorphology{0.0f};                     // offset 1312
    alignas(16) glm::vec4 midMorphologyDetail{0.0f};               // offset 1328
    alignas(16) glm::vec4 highMorphology{0.0f};                    // offset 1344
    alignas(16) glm::vec4 highMorphologyDetail{0.0f};              // offset 1360

    // ── Phase 2 cloud lighting (src/world/weather/CloudSettings) ──
    // A = (directLightIntensity, multipleScattering, internalLightAttenuation,
    // densityLightingResponse); B = (ambientSkyContribution,
    // moonlightContribution, lightningIllumination, reserved 0).
    alignas(16) glm::vec4 cloudLightingA{0.0f};                    // offset 1376
    alignas(16) glm::vec4 cloudLightingB{0.0f};                    // offset 1392

    // ── Phase 3 dynamic weather/evolution snapshot (CloudDynamicsSettings) ──
    // A = (enabled 0/1, simTime s, humidity 0..1, temperatureC)
    // B = (pressureHpa, stability 0..1, verticalMotion -1..1, convection 0..1)
    // C = (cloudDevelopment, precipitationPotential, stormIntensity, windShear)
    // D = (frontDirX, frontDirZ, frontPositionKm, frontWidthKm)
    // E = (frontStrength, stormCenterXKm, stormCenterZKm, stormRadiusKm)
    // F = (windX m/s, windZ m/s, cloudWater 0..1, visibilityKm)
    alignas(16) glm::vec4 cloudDynamicsA{0.0f};                    // offset 1408
    alignas(16) glm::vec4 cloudDynamicsB{0.0f};                    // offset 1424
    alignas(16) glm::vec4 cloudDynamicsC{0.0f};                    // offset 1440
    alignas(16) glm::vec4 cloudDynamicsD{0.0f};                    // offset 1456
    alignas(16) glm::vec4 cloudDynamicsE{0.0f};                    // offset 1472
    alignas(16) glm::vec4 cloudDynamicsF{0.0f};                    // offset 1488

    // ── Phase 4 planetary atmosphere / sky geometry ──
    // atmospherePlanet: x scaleMode (0 local, 1 planet), y planetRadiusMeters,
    // z topAltitudeMeters (thickness above surface), w cloudAtmosphereAttenuation.
    // atmosphereOptics: x aerosolDensity, y visibilityKm, zw reserved 0.
    alignas(16) glm::vec4 atmospherePlanet{0.0f};                  // offset 1504
    alignas(16) glm::vec4 atmosphereOptics{0.0f};                  // offset 1520

    // ── Phase 5 multi-scale cloud LOD ──
    // cloudLodA: x lodFeaturePixels, y lodTransitionWidth, z lodCloseDetail,
    //            w lodMediumDetail.
    // cloudLodB: x lodDistantQuality, y shadowDetail, zw reserved 0.
    alignas(16) glm::vec4 cloudLodA{0.0f};                         // offset 1536
    alignas(16) glm::vec4 cloudLodB{0.0f};                         // offset 1552

    // ── Phase 6 cloud/shadow environmental interaction ──
    // cloudShadowParams: x cloudShadowOpticalDepth (0..2),
    // y cloudShadowOverlapFloor (0..0.5), zw reserved 0.
    alignas(16) glm::vec4 cloudShadowParams{0.0f};                 // offset 1568
};
static_assert(sizeof(SkyUniform) == 1584, "SkyUniform must be 1584 bytes (std140 padding)");
static_assert(offsetof(SkyUniform, horizonColor) == 0, "horizonColor offset");
static_assert(offsetof(SkyUniform, warmth) == 12, "warmth offset");
static_assert(offsetof(SkyUniform, zenithColor) == 16, "zenithColor offset");
static_assert(offsetof(SkyUniform, exponent) == 28, "exponent offset");
static_assert(offsetof(SkyUniform, nightHorizonColor) == 32, "nightHorizonColor offset");
static_assert(offsetof(SkyUniform, sunFlare) == 44, "sunFlare offset");
static_assert(offsetof(SkyUniform, nightZenithColor) == 48, "nightZenithColor offset");
static_assert(offsetof(SkyUniform, nightIntensity) == 60, "nightIntensity offset");
static_assert(offsetof(SkyUniform, starIntensity) == 64, "starIntensity offset");
static_assert(offsetof(SkyUniform, skyMode) == 68, "skyMode offset");
static_assert(offsetof(SkyUniform, cloudsEnabled) == 72, "cloudsEnabled offset");
static_assert(offsetof(SkyUniform, lowEnabled) == 76, "lowEnabled offset");
static_assert(offsetof(SkyUniform, midEnabled) == 80, "midEnabled offset");
static_assert(offsetof(SkyUniform, highEnabled) == 84, "highEnabled offset");
static_assert(offsetof(SkyUniform, densityScale) == 88, "densityScale offset");
static_assert(offsetof(SkyUniform, windResponse) == 92, "windResponse offset");
static_assert(offsetof(SkyUniform, windTime) == 96, "windTime offset");
static_assert(offsetof(SkyUniform, detailStrength) == 100, "detailStrength offset");
static_assert(offsetof(SkyUniform, cloudTime) == 104, "cloudTime offset");
static_assert(offsetof(SkyUniform, shadowStrength) == 108, "shadowStrength offset");
static_assert(offsetof(SkyUniform, raymarchSteps) == 112, "raymarchSteps offset");
static_assert(offsetof(SkyUniform, lightSteps) == 116, "lightSteps offset");
static_assert(offsetof(SkyUniform, lowCoverage) == 120, "lowCoverage offset");
static_assert(offsetof(SkyUniform, lowDensity) == 124, "lowDensity offset");
static_assert(offsetof(SkyUniform, lowScale) == 128, "lowScale offset");
static_assert(offsetof(SkyUniform, lowWindSpeedMul) == 132, "lowWindSpeedMul offset");
static_assert(offsetof(SkyUniform, lowBaseHeight) == 136, "lowBaseHeight offset");
static_assert(offsetof(SkyUniform, lowThickness) == 140, "lowThickness offset");
static_assert(offsetof(SkyUniform, midCoverage) == 144, "midCoverage offset");
static_assert(offsetof(SkyUniform, midDensity) == 148, "midDensity offset");
static_assert(offsetof(SkyUniform, midScale) == 152, "midScale offset");
static_assert(offsetof(SkyUniform, midWindSpeedMul) == 156, "midWindSpeedMul offset");
static_assert(offsetof(SkyUniform, midBaseHeight) == 160, "midBaseHeight offset");
static_assert(offsetof(SkyUniform, midThickness) == 164, "midThickness offset");
static_assert(offsetof(SkyUniform, highCoverage) == 168, "highCoverage offset");
static_assert(offsetof(SkyUniform, highDensity) == 172, "highDensity offset");
static_assert(offsetof(SkyUniform, highScale) == 176, "highScale offset");
static_assert(offsetof(SkyUniform, highWindSpeedMul) == 180, "highWindSpeedMul offset");
static_assert(offsetof(SkyUniform, highBaseHeight) == 184, "highBaseHeight offset");
static_assert(offsetof(SkyUniform, highThickness) == 188, "highThickness offset");
static_assert(offsetof(SkyUniform, silverLining) == 192, "silverLining offset");
static_assert(offsetof(SkyUniform, ambientBoost) == 196, "ambientBoost offset");
static_assert(offsetof(SkyUniform, sunForwardG) == 200, "sunForwardG offset");
static_assert(offsetof(SkyUniform, exposure) == 204, "exposure offset");
static_assert(offsetof(SkyUniform, timeScale) == 208, "timeScale offset");
static_assert(offsetof(SkyUniform, cloudRaycastPixelSize) == 212, "cloudRaycastPixelSize offset");
static_assert(offsetof(SkyUniform, invScreenSize) == 216, "invScreenSize offset");
static_assert(offsetof(SkyUniform, cloudWindDrift) == 224, "cloudWindDrift offset");
static_assert(offsetof(SkyUniform, fogColor) == 240, "fogColor offset");
static_assert(offsetof(SkyUniform, fogDensity) == 252, "fogDensity offset");
static_assert(offsetof(SkyUniform, scatterRayleigh) == 256, "scatterRayleigh offset");
static_assert(offsetof(SkyUniform, fogDistanceDensity) == 268, "fogDistanceDensity offset");
static_assert(offsetof(SkyUniform, scatterMie) == 272, "scatterMie offset");
static_assert(offsetof(SkyUniform, fogHeightFalloff) == 284, "fogHeightFalloff offset");
static_assert(offsetof(SkyUniform, fogReferenceAltitude) == 288, "fogReferenceAltitude offset");
static_assert(offsetof(SkyUniform, scatterMieG) == 292, "scatterMieG offset");
static_assert(offsetof(SkyUniform, atmosphereHeight) == 296, "atmosphereHeight offset");
static_assert(offsetof(SkyUniform, scatterStrength) == 300, "scatterStrength offset");
static_assert(offsetof(SkyUniform, fogMaxDistance) == 304, "fogMaxDistance offset");
static_assert(offsetof(SkyUniform, sunScatterIntensity) == 308, "sunScatterIntensity offset");
static_assert(offsetof(SkyUniform, sunScatterAmbient) == 312, "sunScatterAmbient offset");
static_assert(offsetof(SkyUniform, fogNoiseStrength) == 316, "fogNoiseStrength offset");
static_assert(offsetof(SkyUniform, volumetricShadowSteps) == 320, "volumetricShadowSteps offset");
static_assert(offsetof(SkyUniform, atmosphereEnabled) == 324, "atmosphereEnabled offset");
static_assert(offsetof(SkyUniform, atmosphereQuality) == 328, "atmosphereQuality offset");
static_assert(offsetof(SkyUniform, cloudShadowSoftness) == 332, "cloudShadowSoftness offset");
static_assert(offsetof(SkyUniform, moonDirection) == 336, "moonDirection offset");
static_assert(offsetof(SkyUniform, moonAngularRadius) == 348, "moonAngularRadius offset");
static_assert(offsetof(SkyUniform, moonTint) == 352, "moonTint offset");
static_assert(offsetof(SkyUniform, moonBrightness) == 364, "moonBrightness offset");
static_assert(offsetof(SkyUniform, moonEarthshine) == 368, "moonEarthshine offset");
static_assert(offsetof(SkyUniform, starMapIntensity) == 372, "starMapIntensity offset");
static_assert(offsetof(SkyUniform, starMapTilt) == 376, "starMapTilt offset");
static_assert(offsetof(SkyUniform, starMapYaw) == 380, "starMapYaw offset");
static_assert(offsetof(SkyUniform, moonEnabled) == 384, "moonEnabled offset");
static_assert(offsetof(SkyUniform, starMapEnabled) == 388, "starMapEnabled offset");
static_assert(offsetof(SkyUniform, cloudTint) == 400, "cloudTint offset");
static_assert(offsetof(SkyUniform, cloudTintPadding) == 412, "cloudTintPadding offset");
static_assert(offsetof(SkyUniform, snowEnabled) == 416, "snowEnabled offset");
static_assert(offsetof(SkyUniform, snowAmount) == 420, "snowAmount offset");
static_assert(offsetof(SkyUniform, snowTemperatureC) == 424, "snowTemperatureC offset");
static_assert(offsetof(SkyUniform, snowLapseRateCPerKm) == 428, "snowLapseRateCPerKm offset");
static_assert(offsetof(SkyUniform, snowMaxHeight) == 432, "snowMaxHeight offset");
static_assert(offsetof(SkyUniform, snowMeltTempC) == 436, "snowMeltTempC offset");
static_assert(offsetof(SkyUniform, snowFreezeTempC) == 440, "snowFreezeTempC offset");
static_assert(offsetof(SkyUniform, snowSlopeStart) == 444, "snowSlopeStart offset");
static_assert(offsetof(SkyUniform, snowSlopeFull) == 448, "snowSlopeFull offset");
static_assert(offsetof(SkyUniform, snowNoiseScale) == 452, "snowNoiseScale offset");
static_assert(offsetof(SkyUniform, snowTemperatureJitterC) == 456, "snowTemperatureJitterC offset");
static_assert(offsetof(SkyUniform, snowReferenceAltitude) == 460, "snowReferenceAltitude offset");
static_assert(offsetof(SkyUniform, snowColor) == 464, "snowColor offset");
static_assert(offsetof(SkyUniform, snowRoughness) == 476, "snowRoughness offset");
static_assert(offsetof(SkyUniform, moonTexturesEnabled) == 480, "moonTexturesEnabled offset");
static_assert(offsetof(SkyUniform, auroraType) == 484, "auroraType offset");
static_assert(offsetof(SkyUniform, auroraColorLow) == 496, "auroraColorLow offset");
static_assert(offsetof(SkyUniform, auroraIntensity) == 508, "auroraIntensity offset");
static_assert(offsetof(SkyUniform, auroraColorHigh) == 512, "auroraColorHigh offset");
static_assert(offsetof(SkyUniform, auroraCoverage) == 524, "auroraCoverage offset");
static_assert(offsetof(SkyUniform, auroraHeight) == 528, "auroraHeight offset");
static_assert(offsetof(SkyUniform, auroraSpeed) == 532, "auroraSpeed offset");
static_assert(offsetof(SkyUniform, auroraTwist) == 536, "auroraTwist offset");
static_assert(offsetof(SkyUniform, auroraIterations) == 540, "auroraIterations offset");
static_assert(offsetof(SkyUniform, auroraGlow) == 544, "auroraGlow offset");
static_assert(offsetof(SkyUniform, auroraTime) == 548, "auroraTime offset");
static_assert(offsetof(SkyUniform, auroraEnabled) == 552, "auroraEnabled offset");
static_assert(offsetof(SkyUniform, auroraFrame) == 556, "auroraFrame offset");
static_assert(offsetof(SkyUniform, atmSdfMode) == 560, "atmSdfMode offset");
static_assert(offsetof(SkyUniform, atmSdfLayout) == 576, "atmSdfLayout offset");
static_assert(offsetof(SkyUniform, atmSdfMaterial) == 592, "atmSdfMaterial offset");
static_assert(offsetof(SkyUniform, atmSdfColor) == 608, "atmSdfColor offset");
static_assert(offsetof(SkyUniform, atmSdfScale) == 624, "atmSdfScale offset");
static_assert(offsetof(SkyUniform, atmSdfRotation) == 640, "atmSdfRotation offset");
static_assert(offsetof(SkyUniform, atmSdfPrimitive0) == 656, "atmSdfPrimitive0 offset");
static_assert(offsetof(SkyUniform, atmSdfPrimitive1) == 672, "atmSdfPrimitive1 offset");
static_assert(offsetof(SkyUniform, atmSdfExtras) == 688, "atmSdfExtras offset");
static_assert(offsetof(SkyUniform, dustMode) == 704, "dustMode offset");
static_assert(offsetof(SkyUniform, dustShape) == 720, "dustShape offset");
static_assert(offsetof(SkyUniform, dustWarp) == 736, "dustWarp offset");
static_assert(offsetof(SkyUniform, dustMaterial) == 752, "dustMaterial offset");
static_assert(offsetof(SkyUniform, dustColor) == 768, "dustColor offset");
static_assert(offsetof(SkyUniform, dustWind) == 784, "dustWind offset");
static_assert(offsetof(SkyUniform, atmSdfMotion) == 800, "atmSdfMotion offset");
static_assert(offsetof(SkyUniform, atmSdfMask) == 816, "atmSdfMask offset");
static_assert(offsetof(SkyUniform, atmSdfMaskParams) == 832, "atmSdfMaskParams offset");
static_assert(offsetof(SkyUniform, moonApparentDirection) == 848, "moonApparentDirection offset");
static_assert(offsetof(SkyUniform, moonApparentMagnification) == 860, "moonApparentMagnification offset");
static_assert(offsetof(SkyUniform, moonIllusionParams) == 864, "moonIllusionParams offset");
static_assert(offsetof(SkyUniform, moonAtmosphereParams) == 880, "moonAtmosphereParams offset");
static_assert(offsetof(SkyUniform, moonHaloParams) == 896, "moonHaloParams offset");
static_assert(offsetof(SkyUniform, moonLightColor) == 912, "moonLightColor offset");
static_assert(offsetof(SkyUniform, moonPhaseParams) == 928, "moonPhaseParams offset");
static_assert(offsetof(SkyUniform, moonShadowParams) == 944, "moonShadowParams offset");
static_assert(offsetof(SkyUniform, moonTransmittance) == 960, "moonTransmittance offset");
static_assert(offsetof(SkyUniform, lightningColorFlash) == 976, "lightningColorFlash offset");
static_assert(offsetof(SkyUniform, lightningDirectionDistance) == 992, "lightningDirectionDistance offset");
static_assert(offsetof(SkyUniform, lightningParams) == 1008, "lightningParams offset");
static_assert(offsetof(SkyUniform, precipitationFx) == 1024, "precipitationFx offset");
static_assert(offsetof(SkyUniform, surfaceWaterGrid) == 1040, "surfaceWaterGrid offset");
static_assert(offsetof(SkyUniform, surfaceWaterLayout) == 1056, "surfaceWaterLayout offset");
static_assert(offsetof(SkyUniform, surfaceWaterVisual) == 1072, "surfaceWaterVisual offset");
static_assert(offsetof(SkyUniform, surfaceWaterWeather) == 1088, "surfaceWaterWeather offset");
static_assert(offsetof(SkyUniform, climateSnow) == 1104, "climateSnow offset");
static_assert(offsetof(SkyUniform, climateAtmosphere) == 1120, "climateAtmosphere offset");
static_assert(offsetof(SkyUniform, climateSnowMelt) == 1136, "climateSnowMelt offset");
static_assert(offsetof(SkyUniform, climateSolar) == 1152, "climateSolar offset");
static_assert(offsetof(SkyUniform, atmosphereModel) == 1168, "atmosphereModel offset");
static_assert(offsetof(SkyUniform, atmosphereLighting) == 1184, "atmosphereLighting offset");
static_assert(offsetof(SkyUniform, atmosphereQualityParams) == 1200, "atmosphereQualityParams offset");
static_assert(offsetof(SkyUniform, atmosphereFog) == 1216, "atmosphereFog offset");
static_assert(offsetof(SkyUniform, atmosphereFogMap) == 1232, "atmosphereFogMap offset");
static_assert(offsetof(SkyUniform, atmosphereFogMapRect) == 1248, "atmosphereFogMapRect offset");
static_assert(offsetof(SkyUniform, precipitationParams) == 1264, "precipitationParams offset");
static_assert(offsetof(SkyUniform, lowMorphology) == 1280, "lowMorphology offset");
static_assert(offsetof(SkyUniform, lowMorphologyDetail) == 1296, "lowMorphologyDetail offset");
static_assert(offsetof(SkyUniform, midMorphology) == 1312, "midMorphology offset");
static_assert(offsetof(SkyUniform, midMorphologyDetail) == 1328, "midMorphologyDetail offset");
static_assert(offsetof(SkyUniform, highMorphology) == 1344, "highMorphology offset");
static_assert(offsetof(SkyUniform, highMorphologyDetail) == 1360, "highMorphologyDetail offset");
static_assert(offsetof(SkyUniform, cloudLightingA) == 1376, "cloudLightingA offset");
static_assert(offsetof(SkyUniform, cloudLightingB) == 1392, "cloudLightingB offset");
static_assert(offsetof(SkyUniform, cloudDynamicsA) == 1408, "cloudDynamicsA offset");
static_assert(offsetof(SkyUniform, cloudDynamicsB) == 1424, "cloudDynamicsB offset");
static_assert(offsetof(SkyUniform, cloudDynamicsC) == 1440, "cloudDynamicsC offset");
static_assert(offsetof(SkyUniform, cloudDynamicsD) == 1456, "cloudDynamicsD offset");
static_assert(offsetof(SkyUniform, cloudDynamicsE) == 1472, "cloudDynamicsE offset");
static_assert(offsetof(SkyUniform, cloudDynamicsF) == 1488, "cloudDynamicsF offset");
static_assert(offsetof(SkyUniform, atmospherePlanet) == 1504, "atmospherePlanet offset");
static_assert(offsetof(SkyUniform, atmosphereOptics) == 1520, "atmosphereOptics offset");
static_assert(offsetof(SkyUniform, cloudLodA) == 1536, "cloudLodA offset");
static_assert(offsetof(SkyUniform, cloudLodB) == 1552, "cloudLodB offset");
static_assert(offsetof(SkyUniform, cloudShadowParams) == 1568, "cloudShadowParams offset");
