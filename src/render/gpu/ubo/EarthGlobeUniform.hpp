#pragma once

#include <array>
#include <cstddef>

#include <glm/glm.hpp>

// Per-frame UBO for the persistent global Earth planetary pass (std140,
// 960 B): surface representation, spherical atmosphere, volumetric cloud
// layers, weather dynamics and space background. Single definition shared with
// shaders/ubo/EarthGlobeUniform.glsl; offsets are pinned by static_assert and
// uploaded verbatim by EarthGlobeRenderer::prepareFrame().
struct alignas(16) EarthGlobeUniform {
    glm::mat4 viewProjection{1.0f};                 // offset   0
    glm::mat4 invViewProjection{1.0f};              // offset  64
    glm::vec4 cameraPosTime{0.0f};                  // offset 128 xyz camera, w time
    glm::vec4 viewportSize{0.0f};                   // offset 144 xy pixels, zw inv
    glm::vec4 planetCenterRadius{0.0f, 0.0f, 0.0f, 6371000.0f}; // 160
    glm::vec4 reliefParams{10000.0f, 0.0f, 512.0f, 256.0f};     // 176
    glm::vec4 sunDirectionIntensity{0.0f, -1.0f, 0.0f, 1.0f};   // 192
    glm::vec4 sunColor{1.0f, 1.0f, 1.0f, 0.08f};                // 208
    glm::vec4 orientation{0.0f, 0.0f, 0.0f, 1.0f};              // 224 x,y,z,w
    glm::vec4 renderParams{1.0f, 96.0f, 0.0f, 0.0f};            // 240 x enabled y steps z debug w refined count
    glm::vec4 cameraForwardTanY{0.0f, 0.0f, -1.0f, 0.577f};     // 256 xyz forward, w tanY
    glm::vec4 cameraRightTanX{1.0f, 0.0f, 0.0f, 1.026f};        // 272 xyz right, w tanX
    glm::vec4 cameraUp{0.0f, 1.0f, 0.0f, 0.0f};                 // 288 xyz up
    std::array<glm::vec4, 8> refinedTerrainRegions{};           // 304 .. 431

    // ── Earth atmosphere / volumetric clouds (append; prefix-compatible) ──
    glm::vec4 cameraPlanetHi{0.0f};  // 432 xyz camera planet-fixed hi, w camera altitude m
    glm::vec4 cameraPlanetLo{0.0f};  // 448 xyz camera planet-fixed residual lo, w 0
    glm::vec4 atmosphereShape{6371000.0f, 100000.0f, 8000.0f, 1200.0f}; // 464
    glm::vec4 atmosphereShape2{25000.0f, 15000.0f, 0.76f, 0.35f};       // 480
    glm::vec4 atmosphereBetaR{5.8e-6f, 13.5e-6f, 33.1e-6f, 1.0f};      // 496 rgb,w skyExposure
    glm::vec4 atmosphereBetaM{4.0e-6f, 4.0e-6f, 4.0e-6f, 1.0f};        // 512 rgb,w absorptionScale
    glm::vec4 atmosphereBetaO{0.0f};                                    // 528 rgb,w visibilityKm
    glm::vec4 atmosphereHaze{0.0f};                                     // 544 rgb,w cloudAttenuation
    glm::vec4 atmosphereDensity{1.0f, 0.08f, 1.0f, 0.0f};               // 560 x densityScale y ambient z sunIntensity
    glm::vec4 earthCloudTime{0.0f, 0.02f, 3.0f, 0.35f};                 // 576 time, timeScale, windResponse, detail
    glm::vec4 earthCloudLightA{1.0f, 1.0f, 0.75f, 0.35f};               // 592 densityScale, exposure, shadow, ambientBoost
    glm::vec4 earthCloudLightB{0.6f, 0.55f, 0.55f, 1.0f};               // 608 silver, sunG, multiScatter, internalAtten
    glm::vec4 earthCloudLightC{0.5f, 0.65f, 1.0f, 1.0f};                // 624 densityLighting, ambientSky, moon, shadowDepth
    glm::vec4 earthCloudShadow{0.10f, 0.0f, 0.0f, 0.0f};                // 640 overlapFloor, storminess, precipitation, weatherState
    glm::vec4 earthCloudWeather{0.0f, 0.0f, 1.0f, 0.0f};                // 656 storminess, precipitation, windScale, reserved
    glm::vec4 cloudLayerLowA{2000.0f, 400.0f, 0.45f, 1.0f};             // 672 base, thickness, coverage, density
    glm::vec4 cloudLayerLowB{0.00045f, 1.0f, 0.45f, 0.018f};            // 688 scale, windMul, verticalDev, extinction
    glm::vec4 cloudLayerMidA{4500.0f, 800.0f, 0.35f, 0.8f};             // 704
    glm::vec4 cloudLayerMidB{0.00028f, 1.6f, 0.25f, 0.012f};            // 720
    glm::vec4 cloudLayerHighA{9000.0f, 1000.0f, 0.30f, 0.5f};           // 736
    glm::vec4 cloudLayerHighB{0.00016f, 2.5f, 0.10f, 0.006f};           // 752
    glm::vec4 cloudDynamicsA{0.0f};  // 768  enabled, time, humidity, temperatureC
    glm::vec4 cloudDynamicsB{0.0f};  // 784  pressure, stability, verticalMotion, convection
    glm::vec4 cloudDynamicsC{0.0f};  // 800  development, water, stormIntensity, precipPotential
    glm::vec4 cloudDynamicsD{0.0f};  // 816  precipRate, windShear, windX, windZ
    glm::vec4 cloudDynamicsE{1.0f, 0.0f, 0.0f, 90.0f}; // 832 frontDirX/Z, frontPos, frontWidth
    glm::vec4 cloudDynamicsF{0.0f};  // 848  frontStrength, stormX, stormZ, stormRadius
    glm::vec4 cloudDynamicsG{0.0f};  // 864  stage, visibility, wetness, evaporation
    glm::vec4 moonDirectionRadius{0.0f, 0.0f, 1.0f, 0.0f}; // 880 xyz planet-fixed dir, w angular radius
    glm::vec4 moonTintBrightness{1.0f, 1.0f, 1.0f, 1.0f};  // 896 rgb tint, w brightness
    glm::vec4 renderDiagnostics{12.0f, 10.0f, 8.0f, 2.0f}; // 912 cloud steps low/mid/high, light steps
    glm::vec4 renderDiagnostics2{10.0f, 5.0f, 3.0f, 4.0f}; // 928 atmosphere view/sun steps, octaves far/near
    glm::vec4 cloudTint{1.0f, 1.0f, 1.0f, 1.0f};            // 944 rgb cloud tint, w cloudsEnabled
};
static_assert(sizeof(EarthGlobeUniform) == 960,
              "EarthGlobeUniform must be 960 bytes (std140)");
static_assert(offsetof(EarthGlobeUniform, cameraPosTime) == 128,
              "cameraPosTime offset");
static_assert(offsetof(EarthGlobeUniform, viewportSize) == 144,
              "viewportSize offset");
static_assert(offsetof(EarthGlobeUniform, planetCenterRadius) == 160,
              "planetCenterRadius offset");
static_assert(offsetof(EarthGlobeUniform, reliefParams) == 176,
              "reliefParams offset");
static_assert(offsetof(EarthGlobeUniform, sunDirectionIntensity) == 192,
              "sunDirectionIntensity offset");
static_assert(offsetof(EarthGlobeUniform, sunColor) == 208,
              "sunColor offset");
static_assert(offsetof(EarthGlobeUniform, orientation) == 224,
              "orientation offset");
static_assert(offsetof(EarthGlobeUniform, renderParams) == 240,
              "renderParams offset");
static_assert(offsetof(EarthGlobeUniform, cameraForwardTanY) == 256,
              "cameraForwardTanY offset");
static_assert(offsetof(EarthGlobeUniform, cameraRightTanX) == 272,
              "cameraRightTanX offset");
static_assert(offsetof(EarthGlobeUniform, cameraUp) == 288,
              "cameraUp offset");
static_assert(offsetof(EarthGlobeUniform, refinedTerrainRegions) == 304,
              "refinedTerrainRegions offset");
static_assert(offsetof(EarthGlobeUniform, cameraPlanetHi) == 432,
              "cameraPlanetHi offset");
static_assert(offsetof(EarthGlobeUniform, atmosphereShape) == 464,
              "atmosphereShape offset");
static_assert(offsetof(EarthGlobeUniform, cloudLayerLowA) == 672,
              "cloudLayerLowA offset");
static_assert(offsetof(EarthGlobeUniform, cloudDynamicsA) == 768,
              "cloudDynamicsA offset");
static_assert(offsetof(EarthGlobeUniform, renderDiagnostics) == 912,
              "renderDiagnostics offset");
static_assert(offsetof(EarthGlobeUniform, cloudTint) == 944,
              "cloudTint offset");
