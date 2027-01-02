# Earth globe / atmosphere / cloud pass API

```cpp
struct EarthGlobeUniform { // 960 B std140, shared with shaders/ubo/EarthGlobeUniform.glsl
    glm::mat4 viewProjection; glm::mat4 invViewProjection;
    glm::vec4 cameraPosTime; glm::vec4 viewportSize;
    glm::vec4 planetCenterRadius; glm::vec4 reliefParams;
    glm::vec4 sunDirectionIntensity; glm::vec4 sunColor;
    glm::vec4 orientation; // planet-fixed -> local quaternion (x,y,z,w)
    glm::vec4 renderParams; // x enabled, y max surface steps, z debug, w refinedRegionCount
    glm::vec4 cameraForwardTanY; glm::vec4 cameraRightTanX; glm::vec4 cameraUp;
    std::array<glm::vec4, 8> refinedTerrainRegions; // offsets 304..431
    // TASK 04 atmosphere/cloud append (prefix layout unchanged):
    glm::vec4 cameraPlanetHi;       // xyz camera planet-fixed hi, w altitude m
    glm::vec4 cameraPlanetLo;       // xyz camera planet-fixed residual lo
    glm::vec4 atmosphereShape;      // planetRadius, top, scaleHR, scaleHM
    glm::vec4 atmosphereShape2;     // ozoneCenter, ozoneHalfWidth, mieG, multiScatter
    glm::vec4 atmosphereBetaR;      // rgb Rayleigh coeff, w skyExposure
    glm::vec4 atmosphereBetaM;      // rgb Mie coeff, w absorptionScale
    glm::vec4 atmosphereBetaO;      // rgb ozone coeff, w visibilityKm
    glm::vec4 atmosphereHaze;       // rgb haze coeff, w cloudAttenuation
    glm::vec4 atmosphereDensity;    // densityScale, ambientScale, sunIntensity, reserved
    glm::vec4 earthCloudTime;       // time, timeScale, windResponse, detailStrength
    glm::vec4 earthCloudLightA;     // densityScale, exposure, shadowStrength, ambientBoost
    glm::vec4 earthCloudLightB;     // silverLining, sunForwardG, multipleScattering, internalLightAttenuation
    glm::vec4 earthCloudLightC;     // densityLighting, ambientSky, moonlight, shadowDepth
    glm::vec4 earthCloudShadow;     // overlapFloor, storminess, precipitation, weatherState
    glm::vec4 earthCloudWeather;    // storminess, precipitation, windScale, reserved
    glm::vec4 cloudLayerLowA / LowB;   // base/thickness/coverage/density; scale/wind/vertDev/extinction
    glm::vec4 cloudLayerMidA / MidB;
    glm::vec4 cloudLayerHighA / HighB;
    glm::vec4 cloudDynamicsA..G;    // packed CloudDynamicsSettings snapshot
    glm::vec4 moonDirectionRadius;  // local inertial moon dir, w angular radius
    glm::vec4 moonTintBrightness;   // rgb tint, w brightness
    glm::vec4 renderDiagnostics;    // cloud steps low/mid/high, light steps
    glm::vec4 renderDiagnostics2;   // atmosphere view/sun steps, octave caps
    glm::vec4 cloudTint;            // rgb cloud tint, w cloudsEnabled
};

class EarthGlobeRenderer {
public:
    static constexpr uint32_t FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    struct FrameParams {
        const std::vector<glm::vec4>* mapPixels;
        int mapWidth, mapHeight; uint64_t dataRevision;
        glm::vec3 planetCentreLocal; float referenceRadiusMeters;
        float maxReliefMeters, seaLevelMeters;
        glm::quat planetFixedToLocal;
        glm::vec3 sunDirectionTowardSun, sunColor;
        float sunIntensity, ambientStrength;
        glm::mat4 viewProjection, invViewProjection;
        glm::vec3 cameraPosition, cameraForward, cameraRight, cameraUp;
        float tanHalfFovY, tanHalfFovX;
        std::array<glm::vec4, 8> refinedTerrainRegions; int refinedRegionCount;
        float timeSeconds;
        uint32_t width, height;
        EarthAtmosphereFrame atmosphere{}; // built from live weather + overrides
        bool hasCameraPlanetFixedDouble = false;
        glm::dvec3 cameraPlanetFixedDouble{0.0};
        glm::vec3 moonDirectionLocal{0.0f, 0.0f, 1.0f};
        float moonAngularRadiusRad = 0.0f;
        glm::vec3 moonTint{1.0f};
        float moonBrightness = 0.0f;
    };
    EarthGlobeRenderer();
    ~EarthGlobeRenderer();
    void init(VulkanApp* app);
    void cleanup(VulkanApp* app);
    bool ready() const;
    void prepareFrame(VulkanApp* app, uint32_t frameIndex, const FrameParams&);
    void draw(VkCommandBuffer cmd, uint32_t frameIndex, uint32_t width, uint32_t height);
    std::uint64_t gpuMapBytes() const;
    int uploadCount() const;
};
```

Shader entry points (`shaders/renderer/earth/EarthGlobe.frag`,
`shaders/includes/weather/EarthAtmosphere.glsl`,
`shaders/includes/weather/EarthClouds.glsl`) are documented in
`shaders/includes/weather/API.md`. `prepareFrame` logs one
`[EarthGlobeRenderer] atmosphere: ...` state line (radius, camera altitude,
sun direction/intensity, scattering coefficients, visibility, weather state,
layer coverage, deterministic step budgets, 960 B UBO, 2,097,152 B map) for
evidence and reproducibility.
