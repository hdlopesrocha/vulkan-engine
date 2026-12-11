# Celestial sky: real stars and the moon

The sky renderer (`vulkan/renderer/sky/`) draws the night sky from a real
equirectangular photograph and a physically lit moon. Both the on-screen sky
(`shaders/renderer/sky/SkyRenderer.frag`) and the 2048×1024 reflection probe
(`SkyRendererEquirect.frag`) include the same
`shaders/includes/weather/CelestialSphere.glsl`, so reflections and the image behind
the geometry agree.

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

Stars fade out below the horizon and are extinguished near it by the same
air-mass model as the moon.

## Moon

The moon is a sphere at the authored azimuth/elevation, with the real mean
apparent diameter (0.52°) at the real mean distance. It has no separate phase
uniform: the phase is
computed per pixel from the scene light direction.

* **Direction** — `moonDirection` in the Sky UBO, built from the authored
  `MoonSettings::azimuthDeg`/`elevationDeg` base position plus the live orbit
  phase (`moon.orbitPhaseDeg`) and inclination wobble. `WeatherSystem` advances
  the phase at the real sidereal rate scaled by `moon.orbitSpeed`, so the moon
  moves across the sky as the clock runs; the SDF weather system also owns the
  season's moon distance/eccentricity and brightness.
* **Phase** — a local tangent basis across the disc gives the visible near-side
  normal `n` (pointing back at the observer), perturbed by the lunar normal
  map. The shading blends Lambert with a Lommel-Seeliger term
  `mu0/(mu0+mu)`; a full moon has the sun opposite the moon and a new moon has
  it behind. Moving the sun through the Light widget therefore walks through
  the correct waxing/waning shapes.
* **Surface** — real lunar maps: LROC albedo, a tangent-space normal map
  generated from the LOLA elevation, and a packed roughness/AO/height map.
  The shader maps the visible near-side normal to the lunar equirectangular
  frame and samples all three (bindings 30/31/32), then lights the
  normal-mapped surface with a Lambert + Lommel-Seeliger blend. The fallback
  path keeps the procedural highlands/maria. A faint blue earth-shine lights
  the dark side; `MoonSettings::tint` (neutral by default) is an optional
  art tint.
* **Atmospheric colour** — moonlight is attenuated per channel along the
  observer's path: Kasten & Young relative airmass × the authored Rayleigh/Mie
  coefficients and scale height. At 22° the moon is only slightly warm; at 2°
  the blue channel is almost gone, so the disc turns deep orange-red and is
  strongly dimmed. Overhead it is neutral white.
* **Atmospheric lens** — the same airmass/fog path that extinguishes the moon
  also magnifies the apparent sky. `celestialMagnification()` rises with the
  airmass and the authored fog density, and `celestialMagnifiedDirection()`
  samples the Milky Way/star photo at a smaller altitude so its features grow
  toward the horizon. The moon disc uses the same factor on its angular radius:
  at the default 22° it is only a few percent larger, while a low moon in dense
  haze can look up to roughly 1.35x closer. The effect is disabled with the
  atmosphere gate, and the sun's angular size is intentionally untouched.
* **Daytime** — there is no day/night gate. A moon above the horizon is lit and
  added to the sky at full radiance, so it stays visible against the bright
  daytime sky exactly like the real one.
* **Clouds and terrain** — the moon is added before the cloud raymarch (clouds
  occlude it) and the sky pass depth-tests against the terrain depth.

The `moon.tint` defaults to neutral white; the visible colour comes from the
LROC albedo and atmospheric extinction on top of it. The real-map assets and
their licences are documented in [`assets/textures/sky/README.md`](../assets/textures/sky/README.md);
the normal/surface maps are regenerated from the LOLA elevation with
`scripts/generate_moon_maps.py`.

## Settings and headless overrides

The sky authoring block lives in `weather/SkySettings.hpp`; the celestial values
are the nested `StarSettings stars` block (`weather/StarSettings.hpp`) and the
`MoonSettings moon` block (`weather/MoonSettings.hpp`), with the night dome in
`weather/NightSettings.hpp` (Night widget).

| Field | Default | Meaning |
|-------|---------|---------|
| `stars.mapEnabled` | true | use the photograph (fallback is the procedural field) |
| `stars.mapIntensity` | 1.0 | photo radiance multiplier |
| `stars.mapTiltDeg` | 62.6 | galactic-plane inclination |
| `stars.mapYawDeg` | 0 | spin around the zenith |
| `moon.enabled` | true | draw the moon |
| `moon.azimuthDeg` | 135 | same azimuth convention as Light |
| `moon.elevationDeg` | 22 | base elevation above the horizon |
| `moon.distanceKm` | 384400 | mean distance; angular size = 2·asin(R/d) |
| `moon.distanceVariationKm` | 0 | orbital eccentricity (0..30000) |
| `moon.autoOrbit` | true | advance the orbit phase with the sidereal month |
| `moon.orbitPhaseDeg` | 0 | live orbital phase (base azimuth + phase) |
| `moon.orbitInclinationDeg` | 5.145 | elevation wobble of the orbit |
| `moon.orbitSpeed` | 1.0 | real-time multiplier (1 = real rate) |
| `moon.brightness` | 1.1 | lit-surface multiplier |
| `moon.earthshine` | 0.02 | dark-side glow |
| `moon.tint` | (1.0, 1.0, 1.0) | surface albedo tint |

Headless capture overrides (`MyApp::applySkyEnvOverrides`):

```
VULKAN_SKY_MAP=0|1              photo off/on (0 = procedural fallback)
VULKAN_SKY_MAP_INTENSITY=<x>
VULKAN_SKY_MAP_TILT=<deg>
VULKAN_SKY_MAP_YAW=<deg>
VULKAN_MOON="azimuth,elevation"
VULKAN_MOON_DIAMETER=<deg>   (maps to the physical distance R/sin(d/2))
VULKAN_MOON_DISTANCE=<km>    (direct physical distance override)
VULKAN_MOON_BRIGHTNESS=<x>
VULKAN_MOON_EARTHSHINE=<x>
VULKAN_MOON_OFF=1
```

The equirect probe is cached by a 96-float input signature that includes the
night colours, star-photo orientation/intensity, moon position/phase inputs,
sun colour/intensity and cloud parameters, so changing any of them re-renders
the environment map.

The weather/season system (`weather/`) drives these same `SkySettings` fields:
the season palette owns star/Milky-Way radiance and moon brightness, the live
sun elevation (whether set by a time-of-day preset, the Lights tab or
`VULKAN_SUN`) drives the day factor that reveals them, and the weather preset
dims them under cloud. See [weather.md](weather.md).

## Tests

`scripts/test_sky_celestial.sh` captures day and night frames and asserts:

* the photo is loaded (6000×3000) and a night frame has ≥3× the lit-pixel count
  of the procedural fallback, with >0.5% coverage (the Milky Way),
* the daylight moon raises the centre peak from ~158 to ~223 (visible),
* the daytime disc is neutral white (`r/g ≈ 1`, `b/g ≈ 1`),
* the 22° moon has `r/b ≈ 1.9` (allowed 1.05–2.0), the 2° moon has
  `r/b > 2.5` and is substantially dimmer — the atmospheric-colour contract.
  Both are measured on the moon-minus-moon-off difference, because the now
  visible night dome would otherwise dilute the tiny low-altitude disc,
* no validation errors or device loss in any capture.

`scripts/test_sky_stars.sh` still covers the procedural fallback with
`VULKAN_SKY_MAP=0` (round stars, no streaks, yaw-stable count). Both sky tests
run with `VULKAN_NO_TREES=1` as an explicit control; the isolated TestScene also
sets `SceneType::globalForest = false` and `sceneForest = false`, so its
raymarch table stays at 2 roots / ~900 nodes instead of 11 roots / ~220k nodes
(which can trip the GPU watchdog). The celestial test asserts that 2-layer table.

Captures land in `logs/celestial/` and `logs/stars/` (ignored by git, per the
repository capture conventions).
