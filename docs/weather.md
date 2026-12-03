# Weather, seasons and time of day

The weather system (`weather/`) turns a single authored look into every sky,
light, cloud, fog, water and wind parameter. It never renders anything itself:
it writes the `Light`, `SkySettings`, `CloudSettings`, `AtmosphereSettings`,
per-layer `WaterSettings` and the shared wind scalars that the existing
renderers already consume. This keeps the weather path validation-identical to
the hand-authored path.

## Look = season × time of day × weather

| Layer | What it changes |
|---|---|
| **Season** | The colour identity: sun tint/intensity, horizon/zenith day and night colours, star and Milky-Way radiance, moon brightness, cloud tint, fog tint/density, water tint/caustics, wind strength. |
| **Time of day** | Sun azimuth/elevation, sun tint and intensity multiplier, additive sky warmth, star visibility. |
| **Weather** | Cloud coverage/density/exposure/tint, sunlight dimming, sky desaturation/darkening, fog scale, wind scale, star visibility, water/caustic dimming. |

The default selection (Summer / Partly Cloudy / Afternoon) reproduces the
engine's original values exactly, so a scene does not change until the user
picks something else. The editable season palettes live in
`WeatherSystem::seasonState()`; built-in values are in
`WeatherSystem::builtInSeason()` and `resetSeason()` restores them.

## Transitions

Changing season, weather or time of day captures the current live values,
computes the new `State`, and blends every field with smoothstep over
`transitionSeconds` (default 1.5 s, 0 = instant). Once the transition ends the
system stops writing, so hand edits in the Light/Sky/Stars/Clouds/Atmosphere/
Water/Wind tabs persist until the next weather selection.

`State` is a flat POD independent of the settings headers. `capture()` samples
the live values, `lerpState()` blends two states and `write()` pushes the result
back. Water is global but multi-layer: the system records each layer's
authored look at configure time and applies `waterTint`/`causticTint`/
`waterReflectionScale` as multipliers, so demo/special layers keep their colour
identity while the whole sea changes with the season. Every layer's GPU block is
re-uploaded through the application-owned callback.

## Sun colour

`MyApp` uploads `light.getColor() * light.getIntensity()` as
`UniformObject::lightColor`. That single value is the direct-light colour for
terrain, water, vegetation, video and SDF volumes, and the sky passes use it for
the sun disc, so the disc and the lit scene can never disagree. Seasons author
the base colour, time of day tints it (warm at dawn/sunset, cold at night) and
weather dims it. The Light tab edits the same values directly.

The `Light` class stores the direction *from* the light toward the scene, so a
sun above the horizon has a negative direction-space elevation. The weather
model and the Light tab both use the intuitive "elevation above the horizon"
and negate at the boundary; the headless `VULKAN_SUN` override keeps the
direction-space convention used by the test scripts.

## Cloud colour

`CloudSettings::cloudTint` multiplies the final cloud radiance (sun-lit plus
ambient) in `raymarchClouds()`, and the reflection approximation applies it too.
It is the single artist "what colour are the clouds" control: warm white for a
sunny summer, grey-blue for rain/storm, cold blue for winter. Weather presets
multiply it; the Clouds tab and the Season tab expose it directly.

## Sky, Milky Way and moon

All celestial parameters stay in `SkySettings` and are driven by the season and
time of day:

- Day/night gradients and the sunset warmth (`SkySettings` day/night colours,
  `warmth`, `exponent`, `sunFlare`).
- The real Milky Way panorama: enable, radiance multiplier, galactic tilt and
  yaw.
- The physically lit moon: enable, azimuth, elevation, angular diameter,
  brightness and earthshine. Its phase still follows the light direction, so
  moving the sun through time of day changes the phase.

Weather desaturates/darkens the day gradient, dims stars and the moon and can
hide the night sky behind an overcast deck.

## Editor

`widgets/WeatherWidget` is one window with tabs:

| Tab | Contents |
|---|---|
| Weather | enabled toggle, season / time-of-day / weather buttons, transition time, progress, re-apply, summary. |
| Season | editable palette for the selected season (sun, day/night sky, Milky Way, moon, clouds, fog, water, wind) with live preview and reset. |
| Light | sun direction (elevation above the horizon), colour, intensity and presets. |
| Sky | day gradient, warmth/exponent/flare, night colours and star intensity. |
| Stars | Milky Way photo controls and moon. |
| Clouds | all three tiers, wind response, detail, cloud tint and lighting. |
| Atmosphere | fog, scattering and cloud-shadow quality. |
| Water | per-layer water look, waves, foam, refraction, reflection and caustics. |
| Wind | shared fBm field, tornado slots, per-blade sway and optional wind isosurface. |

The former standalone Light/Sky/Clouds/Atmosphere/Water/Vegetation-Wind windows
are no longer registered; their content is composed in these tabs.

## Headless overrides

The weather system applies its default look before the UI exists. `MyApp`
re-asserts the `VULKAN_SUN`, `VULKAN_CLOUDS`/`VULKAN_CLOUD_*`,
`VULKAN_ATMOSPHERE`/`VULKAN_FOG_*` and `VULKAN_SKY_MAP`/`VULKAN_MOON` overrides
afterwards, so existing capture scripts keep their exact framing and time of
day.
