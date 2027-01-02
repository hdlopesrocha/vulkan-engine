#ifndef EARTH_GLOBE_UNIFORM_GLSL
#define EARTH_GLOBE_UNIFORM_GLSL

// Canonical persistent global Earth representation + atmosphere + cloud frame
// block (std140, 960 B). Single definition shared with
// src/render/gpu/ubo/EarthGlobeUniform.hpp.
struct EarthGlobeUniform {
    mat4 viewProjection;       // offset   0
    mat4 invViewProjection;    // offset  64
    vec4 cameraPosTime;        // offset 128  xyz camera, w time seconds
    vec4 viewportSize;         // offset 144  xy pixels, zw inverse pixels
    vec4 planetCenterRadius;   // offset 160  xyz centre (local), w R_earth
    vec4 reliefParams;         // offset 176  x maxRelief, y seaLevel, z mapWidth, w mapHeight
    vec4 sunDirectionIntensity;// offset 192  xyz unit direction toward sun, w intensity
    vec4 sunColor;             // offset 208  rgb colour, w ambient strength
    vec4 orientation;          // offset 224  planet-fixed -> local quaternion (x, y, z, w)
    vec4 renderParams;         // offset 240  x enabled, y max steps, z debug, w refined terrain sphere count
    vec4 cameraForwardTanY;    // offset 256  xyz forward (local), w tan(verticalFov/2)
    vec4 cameraRightTanX;      // offset 272  xyz right (local), w tan(horizontalFov/2)
    vec4 cameraUp;             // offset 288  xyz up (local), w reserved
    // Active refined terrain spheres (xyz centre planet-fixed, w radius).
    vec4 refinedTerrainRegions[8]; // offset 304 .. 431

    // ── Earth atmosphere / volumetric clouds (append; prefix-compatible) ──
    vec4 cameraPlanetHi;       // offset 432 xyz camera planet-fixed hi, w altitude m
    vec4 cameraPlanetLo;       // offset 448 xyz camera planet-fixed residual lo
    vec4 atmosphereShape;      // offset 464 planetRadius, topAltitude, scaleHR, scaleHM
    vec4 atmosphereShape2;     // offset 480 ozoneCenter, ozoneHalfWidth, mieG, multiScatter
    vec4 atmosphereBetaR;      // offset 496 rgb rayleigh coeff, w skyExposure
    vec4 atmosphereBetaM;      // offset 512 rgb mie coeff, w absorptionScale
    vec4 atmosphereBetaO;      // offset 528 rgb ozone coeff, w visibilityKm
    vec4 atmosphereHaze;       // offset 544 rgb haze coeff, w cloudAttenuation
    vec4 atmosphereDensity;    // offset 560 densityScale, ambientScale, sunIntensity
    vec4 earthCloudTime;       // offset 576 time, timeScale, windResponse, detail
    vec4 earthCloudLightA;     // offset 592 densityScale, exposure, shadow, ambientBoost
    vec4 earthCloudLightB;     // offset 608 silver, sunG, multiScatter, internalAtten
    vec4 earthCloudLightC;     // offset 624 densityLighting, ambientSky, moon, shadowDepth
    vec4 earthCloudShadow;     // offset 640 overlapFloor, storminess, precipitation, weatherState
    vec4 earthCloudWeather;    // offset 656 storminess, precipitation, windScale
    vec4 cloudLayerLowA;       // offset 672 base, thickness, coverage, density
    vec4 cloudLayerLowB;       // offset 688 scale, windMul, verticalDev, extinction
    vec4 cloudLayerMidA;       // offset 704
    vec4 cloudLayerMidB;       // offset 720
    vec4 cloudLayerHighA;      // offset 736
    vec4 cloudLayerHighB;      // offset 752
    vec4 cloudDynamicsA;       // offset 768 enabled, time, humidity, temperatureC
    vec4 cloudDynamicsB;       // offset 784 pressure, stability, verticalMotion, convection
    vec4 cloudDynamicsC;       // offset 800 development, water, stormIntensity, precipPotential
    vec4 cloudDynamicsD;       // offset 816 precipRate, windShear, windX, windZ
    vec4 cloudDynamicsE;       // offset 832 frontDirX, frontDirZ, frontPosition, frontWidth
    vec4 cloudDynamicsF;       // offset 848 frontStrength, stormX, stormZ, stormRadius
    vec4 cloudDynamicsG;       // offset 864 stage, visibility, wetness, evaporation
    vec4 moonDirectionRadius;  // offset 880 planet-fixed direction toward moon, w angular radius
    vec4 moonTintBrightness;   // offset 896 moon tint rgb, w brightness
    vec4 renderDiagnostics;    // offset 912 cloud steps low/mid/high, light steps
    vec4 renderDiagnostics2;   // offset 928 atmosphere view/sun steps, octaves far/near
    vec4 cloudTint;            // offset 944 cloud tint rgb, w cloudsEnabled
};

#endif // EARTH_GLOBE_UNIFORM_GLSL
