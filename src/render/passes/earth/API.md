# Earth globe pass API

```cpp
struct EarthGlobeUniform { // 432 B std140, shared with shaders/ubo/EarthGlobeUniform.glsl
    glm::mat4 viewProjection; glm::mat4 invViewProjection;
    glm::vec4 cameraPosTime; glm::vec4 viewportSize;
    glm::vec4 planetCenterRadius; glm::vec4 reliefParams;
    glm::vec4 sunDirectionIntensity; glm::vec4 sunColor;
    glm::vec4 orientation; // planet-fixed -> local quaternion (x,y,z,w)
    glm::vec4 renderParams; // x enabled, y max steps, z debug, w refinedRegionCount
    glm::vec4 cameraForwardTanY; glm::vec4 cameraRightTanX; glm::vec4 cameraUp;
    std::array<glm::vec4, 8> refinedTerrainRegions;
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
