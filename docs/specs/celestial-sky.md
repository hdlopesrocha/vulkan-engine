# Celestial sky: real stars and the Moon

The sky renderer (`src/render/passes/sky/`) draws the night sky from a real
equirectangular photograph and a physically lit Moon. Both the on-screen sky
(`shaders/renderer/sky/SkyRenderer.frag`) and the 2048×1024 reflection probe
(`SkyRendererEquirect.frag`) include the same
`shaders/includes/weather/CelestialSphere.glsl` and `MoonAtmosphere.glsl`, so
reflections and the image behind the geometry agree. Moonlight is derived once
per frame on the CPU (`weather/MoonRuntime.*`) from the same physical Moon
direction and Sun geometry and drives the scene lighting/shadows; the artistic
Moon Illusion never changes lighting intensity.

## Star photograph

`assets/textures/sky/milkyway.jpg` is ESO's *The Milky Way panorama* (ESO/S. Brunier,
CC BY 4.0 — see `assets/textures/sky/README.md`). It is a 6000×3000 all-sky
equirectangular image: the Milky Way is the bright band, the south celestial
pole is at the bottom edge.

* The shader converts the view direction back to equirectangular UVs, so the
  stars are anchored to the celestial sphere: camera rotation translates the
  pattern (no screen-space shimmer or streaking) and there is no pole/seam
  artefact.
* The source panorama presents the galactic plane horizontally. The shader's
  `starMapTilt` (from `StarSettings::mapTiltDeg`, default 62.6°) re-inclines it
  to the real galactic-plane angle for a mid-latitude observer;
  `starMapYaw` (from `mapYawDeg`) spins the sphere around the zenith.
* The image is uploaded as `VK_FORMAT_R8G8B8A8_SRGB` with a full mip chain, so
  hardware linearises the values and minification does not sparkle.
* If the file is missing, a 1×1 black fallback is bound (the descriptor is
  statically used, so it must stay valid) and the shader falls back to the
  procedural direction-space star lattice in `shaders/includes/weather/Stars.glsl`.
* Stars, constellations and the Milky Way use only the physical view direction.
  The old haze-dependent star/photo magnification was removed: Moon Illusion
  affects only the Moon disc and its halo.

Stars fade out below the horizon and are extinguished near it by the same
air-mass model as the Moon.

## Physical Moon

The Moon is a sphere at the authored azimuth/elevation with the real physical
angular radius `asin(1737.4 km / distance)` (default 384400 km → ~0.52°
diameter; eccentricity moves it between ~0.49° and ~0.56°). `MoonRuntime` also
keeps the physical direction, current distance, physical angular diameter,
apparent refraction-lifted direction, apparent diameter and atmospheric
transmission as separate fields.

* **Physical body state for planetary navigation** — `MoonRuntime` now also
  carries double-precision `physicalDistanceMeters` and
  `relativeEarthCentredMeters`, computed from the same sanitized
  `MoonSettings` azimuth/elevation/orbit-phase/distance/eccentricity equations
  as the float appearance fields; the legacy float sky/Moonlight values are
  unchanged. This is consumed by the planetary coordinate/navigation layer
  (`src/world/planetary/`, `docs/specs/planetary-coordinate-navigation.md`) so
  the Moon has one physical position source and no independent ephemeris. It
  does not make the current sky disc a navigable lunar surface.
* **Direction** — `SkySphere::fillSkyUniform` consumes the CPU `MoonRuntime`
  built from the active scene's `MoonSettings`, live Sun direction and
  `AtmosphereSettings`. `moonDirection` is the authoritative physical unit
  direction (scene → Moon) used by Moon phase, Moonlight and shadows;
  `moonApparentDirection` is the refraction-lifted visual direction used only by
  the sky disc and halo. Main sky and equirect reflection share the same values.
* **Phase** — the shader computes the visible near-hemisphere normal per pixel
  from the apparent disc basis and normal map and lights it from the live sun
  direction with Lambert + Lommel—Seeliger; moving the Sun walks through New,
  Waxing/Waning Crescent, Quarters, Gibbous and Full. `MoonRuntime` computes the
  phase angle, illuminated fraction and a radiometric Lambert phase factor for
  Moonlight. Earthshine remains a separate faint blue dark-side display term
  and never contributes to ground illumination.
* **Surface** — real lunar maps: LROC albedo, tangent-space normal map from
  LOLA elevation and packed roughness/AO/height (bindings 30/31/32) with a
  procedural highland/maria fallback. Texture coordinates and phase shading use
  the normalized apparent disc coordinates and stay stable when the apparent
  size changes. `moon.tint` is an optional surface tint.
* **Moon Illusion (artistic, Moon only)** — `illusionEnabled` (default true),
  `illusionMaxMagnification` (1.0..1.6, default 1.35), `illusionHorizonInfluence`
  (0..1, default 0.5 → 41° horizon band) and `illusionCurve` (default 2.2)
  define a smooth nonlinear elevation curve:
  `h = 1 - smoothstep(0, 1, elevation / span)`, `mag = 1 + (max-1) * h^curve`.
  The final apparent diameter is `physicalDiameter * mag`; the physical radius
  is never changed and the curve is disabled cleanly at max=1.0. The old
  fog-density/haze magnification of the whole sky is gone, so the effect works
  in clear air and never distorts stars, constellations, the Milky Way or Sun.
* **Atmospheric refraction and distortion** — when enabled and the atmosphere
  is active, `MoonRuntime` computes a smooth Bennett-style horizon lift
  (strongest near the horizon, fading smoothly below it, scaled by existing
  scattering/haze fields) and applies it only to the apparent sky direction.
  Differential refraction compresses the disc vertically near the horizon
  (`verticalCompression` in `[0.75, 1]`), independently of artistic
  magnification. Moonlight and shadows use the physical direction.
* **Extinction and haze** — `celestialTransmittance()` reuses the existing
  Kasten–Young airmass with the scene's Rayleigh/Mie coefficients and scale
  height and adds the existing homogeneous distance-haze density. The Moon
  dims and reddens near the horizon; overhead it is nearly neutral. Haze also
  increases halo prominence and atmospheric scattering but never drives the
  artistic magnification.
* **Atmospheric halo** — `celestialMoonHalo()` adds a subtle analytic
  forward-scattering halo around the apparent Moon in both sky shaders before
  the cloud march: brightness-, elevation-, haze- and transmittance-dependent,
  with configurable enable/intensity/radius (`haloIntensity` default 0.25,
  `haloRadiusDeg` default 4°). It uses no render pass, texture fetch or
  descriptor.
* **Atmospheric lunar scattering** — `Atmosphere.glsl::atmosphereLunarScatter()`
  contributes a small lunar single-scatter term using the existing Rayleigh/Mie
  phase mixture and lunar radiance, to fog/aerial-perspective in-scatter and
  night sky background; zero at New Moon, when Moonlight is disabled or below
  the horizon, and not a constant night-sky lift.
* **Clouds and terrain** — Moon disc, halo and lunar scattering are added before
  the cloud march so clouds occlude them; the sky pass depth-tests against
  terrain. Clouds receive a separate directional Moonlight term and water gets
  a wave-perturbed Moon BRDF highlight; reflection probes use the same sky
  shaders.
* **Daytime** — no day/night gate hides the Moon above the horizon; moving the
  Sun/weather changes the phase and relative daylight contrast naturally.

The real-map assets and their licences are documented in
[`assets/textures/sky/README.md`](../../assets/textures/sky/README.md); the
normal/surface maps are regenerated from the LOLA elevation with
`scripts/generate_moon_maps.py`.

## Settings and headless overrides

The sky authoring block lives in `src/world/weather/SkySettings.hpp`; the celestial values
are the nested `StarSettings stars` block (`src/world/weather/StarSettings.hpp`) and the
`MoonSettings moon` block (`src/world/weather/MoonSettings.hpp`), with the night dome in
`src/world/weather/NightSettings.hpp` (Night widget).

| Field | Default | Meaning |
|-------|---------|---------|
| `stars.mapEnabled` | true | use the photograph (fallback is the procedural field) |
| `stars.mapIntensity` | 1.0 | photo radiance multiplier |
| `stars.mapTiltDeg` | 62.6 | galactic-plane inclination |
| `stars.mapYawDeg` | 0 | spin around the zenith |
| `moon.enabled` | true | draw the Moon / allow Moonlight |
| `moon.azimuthDeg` | 135 | same azimuth convention as Light |
| `moon.elevationDeg` | 22 | base elevation above the horizon |
| `moon.distanceKm` | 384400 | mean distance; physical angular size = 2·asin(R/d) |
| `moon.distanceVariationKm` | 0 | orbital eccentricity (0..30000) |
| `moon.autoOrbit` | true | advance the orbit phase with the sidereal month |
| `moon.orbitPhaseDeg` | 0 | live orbital phase (base azimuth + phase) |
| `moon.orbitInclinationDeg` | 5.145 | elevation wobble of the orbit |
| `moon.orbitSpeed` | 1.0 | real-time multiplier (1 = real rate) |
| `moon.brightness` | 1.1 | lit-surface / Moonlight multiplier |
| `moon.earthshine` | 0.02 | dark-side display glow (never a light source) |
| `moon.tint` | (1.0, 1.0, 1.0) | surface albedo tint |
| `moon.illusionEnabled` | true | enable the artistic Moon Illusion |
| `moon.illusionMaxMagnification` | 1.35 | horizon apparent-size magnification (1.0..1.6) |
| `moon.illusionHorizonInfluence` | 0.5 | horizon curve band width (0..1) |
| `moon.illusionCurve` | 2.2 | smooth falloff exponent |
| `moon.atmosphericRefraction` | true | gravitational/refractive apparent lift |
| `moon.atmosphericCompression` | 0.6 | vertical flattening near horizon (0..1) |
| `moon.haloEnabled` | true | analytic atmospheric halo |
| `moon.haloIntensity` | 0.25 | halo strength (0..2) |
| `moon.haloRadiusDeg` | 4.0 | halo angular radius (0.5..15°) |
| `moon.moonlightEnabled` | true | directional Moonlight source |
| `moon.moonlightIntensity` | 1.0 | user Moonlight multiplier (0..4) |
| `moon.moonlightColor` | (0.88, 0.92, 1.0) | subtle cool-white Moonlight colour |
| `moon.moonlightPhaseIntensity` | true | Lambert radiometric curve vs linear fraction |
| `moon.moonlightAtmosphericAttenuation` | true | attenuate Moonlight by atmospheric transmittance |
| `moon.moonlightShadows` | true | optional night/twilight SDF Moonlight shadows |
| `moon.moonlightShadowSoftness` | 16.0 | penumbra scale (0 = hard) |

Presets in the Moon tab (`MoonPreset.hpp`) are **Realistic**
(maxMag 1.0, subtle halo/Moonlight), **Cinematic** (1.35x, moderate halo and
Moonlight) and **Exaggerated** (1.6x, stronger horizon influence/halo/
Moonlight). They only change Moon controls; physical/orbit fields and all
other weather/light/scene settings are untouched.

Headless capture overrides (`MyApp::applySkyEnvOverrides` and `applySunEnvOverride`):

```
VULKAN_SKY_MAP=0|1
VULKAN_SKY_MAP_INTENSITY=<x>
VULKAN_SKY_MAP_TILT=<deg>
VULKAN_SKY_MAP_YAW=<deg>
VULKAN_SUN="azimuth,elevation[,intensity]"  (optional intensity; 0 disables the residual sun for Moonlight isolation)
VULKAN_MOON="azimuth,elevation"
VULKAN_MOON_DIAMETER=<deg>       (physical distance R/sin(d/2))
VULKAN_MOON_DISTANCE=<km>
VULKAN_MOON_BRIGHTNESS=<x>
VULKAN_MOON_EARTHSHINE=<x>
VULKAN_MOON_OFF=1
VULKAN_MOON_PRESET=realistic|cinematic|exaggerated
VULKAN_MOON_ILLUSION=0|1
VULKAN_MOON_ILLUSION_MAX=<1..1.6>
VULKAN_MOON_ILLUSION_HORIZON=<0..1>
VULKAN_MOON_ILLUSION_CURVE=<x>
VULKAN_MOON_REFRACTION=0|1
VULKAN_MOON_COMPRESSION=<0..1>
VULKAN_MOON_HALO=0|1
VULKAN_MOON_HALO_INTENSITY=<x>
VULKAN_MOON_HALO_RADIUS=<deg>
VULKAN_MOONLIGHT=0|1
VULKAN_MOONLIGHT_INTENSITY=<x>
VULKAN_MOONLIGHT_COLOR="r,g,b"
VULKAN_MOONLIGHT_PHASE=0|1
VULKAN_MOONLIGHT_ATMO=0|1
VULKAN_MOONLIGHT_SHADOWS=0|1
VULKAN_MOONLIGHT_SHADOW_SOFTNESS=<x>
VULKAN_MOON_ORBIT_PHASE=<deg>   (disables autoOrbit)
```

The equirect probe is cached by the `SKY_SIG_SIZE` input signature (now 192
floats) that includes the Moon appearance/illusion/refraction/halo/Moonlight
fields, atmosphere scattering/haze fields, Sun and cloud inputs, so changing any
of them re-renders the environment map. Because the probe is a ring of
`MAX_FRAMES_IN_FLIGHT` targets, a signature change refreshes every ring slot
over the next frames (never just one slot), so post-process fog and reflections
always sample a map that matches the current frame's sky state.

The probe records asynchronously on the sky queue while the main pass shades the
same frame. It reads the frame's scene `UniformObject` (set 0 binding 0)
read-only and must not upload a sky-specific copy into the shared per-frame
main UBO: doing so races the main pass and can zero `farPlane`, `nearPlane` and
`tessellationEnabled` mid-frame (collapsing the SDF shadow range and terrain
displacement).

## Tests

* `scripts/test_sky_celestial.sh` captures day/night frames and asserts the
  Milky Way photo vs procedural fallback, daylight Moon visibility, neutral
  high-Moon colour and low-Moon reddening/dimming.
* `scripts/test_moon_system.sh` runs the CPU Moon model/preset/serialization
  tests and headless captures for zenith/45°/20°/10°/3°/1° appearance,
  Illusion on/off and physical-vs-apparent boundary debug, refraction/halo/haze
  A/B, star-map invariance with Illusion enabled, sunlit/moonlit clouds,
  daytime Sun+Moon, full/gibbous/quarter/crescent/new Moonlight ordering on the
  Realism Test scene using paired Moonlight-off baselines at the same Sun/Moon
  geometry, Moonlight shadows, terrain Moonlight independence from
  Illusion and grass Moonlight, with validation-clean log checks.
* `scripts/bench_moon.sh` measures the AMD Radeon 680M cost of Moon off/new/
  quarter/full, Moon shadows off, atmospheric attenuation off, maximum Illusion
  and halo off on the Realism Test scene.
