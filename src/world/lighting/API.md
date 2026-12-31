# `src/world/lighting/` API

Vulkan-free scene-light types and the per-scene collection.

## Enums

### `LightType` (`LightType.hpp`)

```cpp
enum class LightType : uint8_t { Directional = 0, Point = 1, Count };
constexpr uint32_t kLightTypeCount;
const char* lightTypeName(LightType type);
```

Stable serialization ids; new types append and never renumber.

## Classes

### `Light` (`Light.hpp`)

```cpp
Light(LightType type, uint32_t id, std::string name);
virtual ~Light() = default;

LightType type() const;
uint32_t id() const;
void setId(uint32_t id);
const std::string& name() const;
void setName(std::string name);
bool enabled() const;
void setEnabled(bool value);
bool castShadows() const;
void setCastShadows(bool value);

virtual std::unique_ptr<Light> clone(uint32_t id) const = 0;
virtual void writeProperties(std::ostream& out) const = 0;
virtual bool readProperties(std::istream& in) = 0;
```

Common identity/state only. `clone` is a deep copy with a new id; the
collection appends the copy suffix.

### `DirectionalLight` (`DirectionalLight.hpp`)

```cpp
DirectionalLight(uint32_t id, std::string name,
                 const glm::vec3& direction = glm::vec3(0.0f, -1.0f, 0.0f),
                 const glm::vec3& color = glm::vec3(1.0f),
                 float intensity = 1.0f);

glm::vec3 getDirection() const;   // FROM light toward scene, normalized
glm::vec3 getColor() const;
float getIntensity() const;
void setDirection(const glm::vec3& dir);      // zero/non-finite -> (0,-1,0)
void setColor(const glm::vec3& col);          // clamped >= 0
void setIntensity(float value);               // clamped >= 0
void setFromSpherical(float azimuthDeg, float elevationDeg);
void getSpherical(float& azimuthDeg, float& elevationDeg) const;
void setFromHorizonSpherical(float azimuthDeg, float elevationAboveHorizonDeg);
void getHorizonSpherical(float& azimuthDeg, float& elevationAboveHorizonDeg) const;
```

Direction-space spherical convention: `azimuth 0 = +Z`, `90 = +X`; elevation is
the stored direction vector's own elevation. The horizon helpers author
elevation above the horizon and negate at the boundary, matching the weather
system and the Light widget.

### `PointLight` (`PointLight.hpp`)

```cpp
PointLight(uint32_t id, std::string name,
           const glm::vec3& position = glm::vec3(0.0f),
           const glm::vec3& color = glm::vec3(1.0f),
           float intensity = 1.0f,
           const glm::vec3& attenuation = glm::vec3(1.0f, 0.09f, 0.032f),
           float range = 0.0f);

glm::vec3 getPosition() const;  void setPosition(const glm::vec3&);
glm::vec3 getColor() const;     void setColor(const glm::vec3&);
float getIntensity() const;     void setIntensity(float);
glm::vec3 getAttenuation() const; // x = kc, y = kl, z = kq
void setAttenuation(const glm::vec3&);
float getRange() const;         void setRange(float); // 0 = unlimited
float attenuationAt(float distance) const; // CPU mirror, safe at 0
glm::vec3 radiance() const;      // color * intensity
```

`A(d) = 1 / max(kc + kl*d + kq*d*d, 1e-4)`. `range > 0` cuts illumination and
shadow traversal at that distance.

### `LightCollection` (`LightCollection.hpp`)

```cpp
DirectionalLight* addDirectional(const std::string& name, const glm::vec3& direction,
                                 const glm::vec3& color = glm::vec3(1.0f),
                                 float intensity = 1.0f);
PointLight* addPoint(const std::string& name, const glm::vec3& position,
                     const glm::vec3& color = glm::vec3(1.0f), float intensity = 1.0f,
                     const glm::vec3& attenuation = glm::vec3(1.0f, 0.09f, 0.032f),
                     float range = 0.0f);
Light* add(std::unique_ptr<Light> light);
bool remove(uint32_t id);
Light* duplicate(uint32_t id);
void clear();

Light* find(uint32_t id);
const Light* find(uint32_t id) const;
size_t size() const;
bool empty() const;
uint32_t nextId() const;

DirectionalLight* firstDirectional();
const DirectionalLight* firstDirectional() const;
DirectionalLight* firstEnabledDirectional();
const DirectionalLight* firstEnabledDirectional() const;

std::vector<Light*> all();
std::vector<const Light*> all() const;

template <typename Fn> void forEach(Fn&& fn) const;
template <typename Fn> void withFirstDirectional(Fn&& fn) const;
template <typename Fn> void withFirstDirectional(Fn&& fn);

void save(std::ostream& out) const;
bool load(std::istream& in);
```

The collection is the sole owner (`vector<unique_ptr<Light>>`); returned
pointers are stable for the light's lifetime. `forEach` and
`withFirstDirectional` hold the collection mutex for the callback, so the
renderer and a background scene-file load cannot race. `load` parses into a
temporary set and swaps it in only on success.

## Free functions

### `scene::applySceneLightPreset` (`src/world/scenes/SceneLightPresets.hpp`)

```cpp
void applySceneLightPreset(lighting::LightCollection& lights,
                           const std::string& typeId);
void applySceneLightPreset(lighting::LightCollection& lights,
                           const SceneDocument& document);
```

Replaces (never appends to) the collection with the lights authored in the
scene's `.vkscene` document (the `typeId` overload resolves the built-in
document library). Called on tab creation, scene-type changes and `.vkscene`
file loads; an in-place regeneration of the same type keeps the user's edited
lights.

### `fillLightingUniform` (`src/render/gpu/ubo/LightingUpload.hpp`)

```cpp
void fillLightingUniform(UniformObject& ubo,
                         const lighting::LightCollection& lights);
```

Packs enabled lights into `UniformObject::directionalLights/pointLights`,
fills `lightCounts`, and mirrors the first enabled directional into the legacy
single-sun fields. With no enabled directional it writes zero colour and a
night-safe `(0, 1, 0)` direction.

### `DirectionalLight` spot metadata

`void setSpot(const glm::vec3& position, float beamAngleDeg, float softness)`;
`void clearSpot()`; `bool isSpot() const`;
`glm::vec3 getSpotPosition() const`;
`float getSpotBeamAngleDeg() const`;
`float getSpotSoftness() const`. `setSpot` validates finite position,
`beamAngleDeg in (0,180)` and clamps softness to `[0.01,1]`; invalid input
leaves `isSpot() == false`. Binary persistence writes a trailing `spot` byte
plus position/beam/softness block after the legacy direction/color/intensity
fields; legacy streams read as non-spot.

`fillLightingUniform(UniformObject&, const LightCollection&, extraPointPosition,
extraPointRadiance, extraPointRange, float spotLightFactor = 1.0f)` depends on
`src/render/gpu/ubo/ProceduralLighting.hpp` helpers (`outerCosineFromBeamAngleDeg`,
`encodedDirectionalEnabledW`, `directionalIsSpot`,
`directionalSpotOuterCosine`, `directionalSpotInnerCosine`,
`directionalSpotFactor`, `dielectricFresnel`, `reflectionMix`) shared with the
shader and CPU tests.
