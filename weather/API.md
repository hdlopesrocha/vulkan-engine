# `weather/` API

Season, weather and time-of-day model plus the system that applies/blends it
into the live renderer settings.

## Enums

| Type | Values | Notes |
|---|---|---|
| `weather::Season` | `Spring = 0`, `Summer`, `Autumn`, `Winter`, `Count` | Base palette index. |
| `weather::Preset` | `Clear = 0`, `PartlyCloudy`, `Overcast`, `Rain`, `Storm`, `Fog`, `Snow`, `Count` | Weather modifiers applied on top of the season. |
| `weather::TimeOfDay` | `Dawn = 0`, `Morning`, `Noon`, `Afternoon`, `Sunset`, `Night`, `Count` | Sun position/tint profiles. |

Name tables (UI labels, same order as the enums):

```cpp
inline constexpr const char* kSeasonNames[];
inline constexpr const char* kPresetNames[];
inline constexpr const char* kTimeOfDayNames[];
inline constexpr int kSeasonCount;    // 4
inline constexpr int kPresetCount;    // 7
inline constexpr int kTimeOfDayCount; // 6
```

## Structs

### `weather::State`

Flat, GPU-independent look. Every field is copied into a settings block by
`WeatherSystem::write()`; the defaults reproduce the engine's original
environment. The celestial and snow values reuse the authored POD blocks
(`NightSettings`, `StarSettings`, `MoonSettings`, `SnowSettings`), so capture
and write are one copy per group. The water fields are **multipliers** over
each layer's authored look (`waterTint`, `causticTint`,
`waterReflectionScale`), not absolute colours, so extra demo/special water
layers keep their identity.

| Group | Fields (types) |
|---|---|
| Sun | `sunColor` (`glm::vec3`), `sunIntensity` (`float`), `sunAzimuthDeg`, `sunElevationDeg` (`float`, elevation **above** the horizon) |
| Day sky | `skyHorizon`, `skyZenith` (`glm::vec3`), `skyWarmth`, `skyExponent`, `sunFlare` (`float`) |
| Night sky | `night` (`NightSettings`): `horizon`, `zenith` (`glm::vec3`), `intensity` |
| Stars | `stars` (`StarSettings`): `intensity`, `mapEnabled` (`bool`), `mapIntensity`, `mapTiltDeg`, `mapYawDeg` |
| Moon | `moon` (`MoonSettings`): `enabled` (`bool`), `azimuthDeg`, `elevationDeg` (base position), `distanceKm`, `distanceVariationKm`, `autoOrbit` (`bool`), `orbitPhaseDeg` (live, copied for bookkeeping only), `orbitInclinationDeg`, `orbitSpeed`, `brightness`, `earthshine`, `tint` (`glm::vec3`) |
| Clouds | `cloudTint` (`glm::vec3`), `cloudExposure`, `cloudDensityScale`, `lowCoverage`, `midCoverage`, `highCoverage`, `lowDensity`, `midDensity`, `highDensity`, `cloudShadowStrength`, `cloudSilverLining`, `cloudAmbientBoost`, `cloudSunForwardG` |
| Atmosphere | `fogColor` (`glm::vec3`), `fogDensity`, `fogDistanceDensity`, `scatteringScale`, `sunScattering`, `ambientTinting` |
| Water | `waterTint`, `causticTint` (`glm::vec3`), `waterReflectionScale` |
| Wind | `windAmplitude` (peak m/s), `windSpeed` (evolution) |
| Foliage | `foliageTint` (`glm::vec3`), `foliageTintStrength` |
| Snow | `snow` (`weather::SnowSettings`) |

### Settings blocks

The authored settings blocks are declared in this folder and included by the
renderers and editor tabs by path (`weather/SkySettings.hpp`, ...):

| Type | Header | Summary |
|---|---|---|
| `SkySettings` | `SkySettings.hpp` | Sky mode, day gradient, sun flare, plus the nested `NightSettings night`, `StarSettings stars` and `MoonSettings moon` blocks. |
| `NightSettings` | `NightSettings.hpp` | Night gradient: `horizon`, `zenith` (`glm::vec3`), `intensity`. |
| `StarSettings` | `StarSettings.hpp` | `intensity` (procedural field), `mapEnabled`, `mapIntensity`, `mapTiltDeg`, `mapYawDeg` (Milky Way photo). |
| `MoonSettings` | `MoonSettings.hpp` | `enabled`, `azimuthDeg`, `elevationDeg`, `distanceKm`, `distanceVariationKm`, `autoOrbit`, `orbitPhaseDeg`, `orbitInclinationDeg`, `orbitSpeed`, `brightness`, `earthshine`, `tint`; `inline constexpr float kMoonRadiusKm = 1737.4f`. |
| `CloudSettings` | `CloudSettings.hpp` | Three altitude tiers (height/thickness/coverage/density/scale/wind speed multiplier), global wind response, time scale, detail/lighting terms, tint, exposure and step budgets. |
| `AtmosphereQuality` | `AtmosphereSettings.hpp` | `Low = 0`, `Medium = 1`, `High = 2`; mirrored into `SkyUniform.atmosphereQuality`. |
| `AtmosphereSettings` | `AtmosphereSettings.hpp` | Fog colour/density/height falloff, Rayleigh/Mie terms, cloud-shadow softness, quality tier and volumetric budget. Single authored source for `SkySphere::fillSkyUniform`. |
| `WindSettings` | `WindSettings.hpp` | Shared ambient wind block; see below. |

### `weather::WindSettings` (`WindSettings.hpp`)

Single source for the ambient wind look. `VegetationRenderer` owns the live
instance (`getWindSettings()`) and re-exports the name with a class-scope
`using WindSettings = weather::WindSettings;`, so `VegetationRenderer::WindSettings`
keeps working.

| Group | Fields (types) |
|---|---|
| Field | `enabled` (`bool`), `speed` (clock multiplier), `fbmFrequency` (1/m), `fbmOctaves` (`int`, 1..`kWindFbmMaxOctaves`), `fbmLacunarity`, `fbmGain`, `fbmAmplitude` (peak m/s), `fbmVertical`, `fbmSeed` |
| Blade sway | `strength` (m), `leanVelocity` (m/s), `swirlVelocity` (m/s), `baseFrequency`, `gustFrequency`, `gustStrength`, `skewAmount`, `trunkStiffness`, `noiseScale`, `verticalFlutter`, `turbulence` |

Weather only drives `fbmAmplitude` and `speed`; everything else stays authored
in the Wind tab.

### `weather::SnowSettings` (`SnowSettings.hpp`)

Dynamic ground-snow block. Snow is never stored in the octree: the raymarch
adds a procedural SDF offset on top of the surface and the solid shader blends
the albedo. `lerpSnow()` provides the transition blend.

| Group | Fields (types) |
|---|---|
| Temperature | `enabled` (`bool`), `amount`, `temperatureC`, `lapseRateCPerKm`, `referenceAltitude`, `meltTempC`, `freezeTempC`, `temperatureJitterC` |
| Shape | `maxHeight` (m), `slopeStart`, `slopeFull` (cos-angle thresholds), `noiseScale` (1/m) |
| Appearance | `color` (`glm::vec3`), `roughness` |

### `weather::WeatherSystem::Targets`

Live objects the system writes. Every pointer is borrowed and may be null;
water may be null/empty.

```cpp
struct Targets {
    Light* light;
    SkySettings* sky;
    CloudSettings* clouds;
    AtmosphereSettings* atmosphere;
    std::vector<WaterSettings>* water;
    WindSettings* wind;                  // peak fBm speed + evolution only
    std::function<void()> onWaterChanged; // re-upload water layer params
};
```

## Free functions

```cpp
weather::State weather::lerpState(const State& from, const State& to, float t);
```

Field-wise blend in `[0,1]`. The `night`, `stars` and `moon` groups go through
their own helpers (`lerpNight`, `lerpStars`, `lerpMoon`, internal to
`WeatherSystem.cpp`). Enum-like flags (`stars.mapEnabled`, `moon.enabled`,
`moon.autoOrbit`, `snow.enabled`) switch at `t >= 0.5`; the snow amount fades
continuously so the layer shrinks/expands instead of popping.

## `WeatherSystem`

```cpp
class weather::WeatherSystem {
public:
    WeatherSystem() = default;
    explicit WeatherSystem(Targets targets);

    void configure(Targets targets); // binds targets + rebuilds built-in palettes

    bool enabled() const;
    void setEnabled(bool value);     // enabling applies the active look at once

    bool transitioning() const;
    float transitionProgress() const;

    Season season() const;
    Preset preset() const;
    TimeOfDay timeOfDay() const;
    void setSeason(Season value);        // starts a blend when enabled
    void setPreset(Preset value);
    void setTimeOfDay(TimeOfDay value);

    void setTransitionSeconds(float seconds); // clamped to [0,30]
    float transitionSeconds() const;

    void applyEnvOverrides(); // VULKAN_SEASON/WEATHER/TIME/SNOW* at boot

    void apply();             // capture current -> compute target -> blend
    void applyImmediately();  // write the target now, no blend
    void update(float deltaTime); // advances transitions + the moon orbit

    State computeTarget() const; // active Season + Preset + TimeOfDay product

    State& seasonState(Season value);
    const State& seasonState(Season value) const;
    State& activeSeasonState();
    void notifySeasonEdited(); // write the active season palette now
    void resetSeason(Season value); // restore the built-in palette

    SnowSettings& snowSettings();
    const SnowSettings& snowSettings() const;
};
```

### Behaviour

- `configure()` copies the built-in palettes into the editable per-season
  states and binds the targets. It does **not** write to the scene.
- `apply()` captures the live target values into `from_`, computes `to_`, and
  blends with smoothstep over `transitionSeconds`; a value of 0 goes straight
  to `applyImmediately()`.
- `update()` writes every driven field while a transition is active and then
  stops; manual edits in the individual tabs are preserved afterwards. It also
  advances the live moon orbital phase while enabled.
- `update()` advances an active transition and, while enabled, the live moon
  orbital phase (real sidereal month scaled by `moon.orbitSpeed`). Snow is
  uploaded as the live `snowSettings()` block; `write()` copies `State::snow`
  into it and sanitises the melt/freeze and slope thresholds.
- `write()` copies `State::night`, `State::stars` and `State::moon` wholesale,
  but saves and restores `SkySettings::moon.orbitPhaseDeg` around the copy: the
  phase is live state advanced by `update()`, never a palette value, so a
  season/preset/time change cannot reset a running orbit.
- Water tint/caustic/reflection are multipliers over every layer's authored
  look (captured by `configure()`), so a weather change keeps per-layer
  identities; `onWaterChanged` is called after the write.
- Wind targets the shared `WindSettings` block but only reads/writes
  `fbmAmplitude` and `speed`; a null pointer leaves the look untouched, so the
  system still has no dependency on the Vulkan renderer.
