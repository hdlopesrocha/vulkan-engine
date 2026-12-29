# Weather Document (`.vkweather` v1)

A `.vkweather` file is a standalone, versioned, deterministic, Vulkan-free JSON
climate recipe. It describes complete annual/synoptic climate behaviour instead
of a single visual snapshot: twelve monthly climatology samples, custom seasonal
phases, monthly/daily meteorological cycles, seasonal weather probabilities and
event definitions, deterministic scheduling parameters, astronomical location and
daylight behaviour, climate-aware aurora suitability/appearance and complete
per-phase visual palettes compatible with `weather::State`. Generated geometry,
octree/SDF data, GPU buffers and cached render content are forbidden.

The authoritative built-in library lives in [`assets/weather/`](../../assets/weather/README.md)
(19 profiles). The format is loaded through `WeatherDocumentLibrary` and
referenced from `.vkscene` documents by path/profile ID; it is never duplicated
inside a scene document.

## Top-level schema

```json
{
  "format": "vulkan-weather",
  "version": 1,
  "metadata": {
    "id": "mediterranean",
    "name": "Mediterranean Climate",
    "description": "Hot, dry summers and mild, wetter winters.",
    "classification": {
      "system": "Koppen-Geiger",
      "codes": ["Csa"],
      "regions": ["Portugal", "Spain", "Southern France", "Italy", "Greece"]
    },
    "latitudeDeg": 39.5,
    "longitudeDeg": -8.0,
    "elevationMeters": 120.0,
    "hemisphere": "North",
    "annualTemperatureRangeC": {"min": 3.0, "max": 43.0},
    "annualPrecipitationMm": {"min": 300.0, "max": 1100.0},
    "humidityCharacteristics": "...",
    "characteristics": "..."
  },
  "climate": {"monthly": [/* exactly 12 samples, January..December */]},
  "calendar": {
    "defaultYear": 2026, "defaultMonth": 6, "defaultDay": 21, "defaultHour": 12.0,
    "seasonalPhases": [/* named custom phases with date ranges/behaviour */]
  },
  "seasonalPalettes": {
    "Spring": { /* complete weather::State JSON */ }
  },
  "weatherDistribution": { /* default preset probabilities/timing */ },
  "weatherEvents": [/* optional special event definitions */],
  "dailyCycle": [/* ordered continuous daily samples */],
  "astronomy": { /* location, refraction, twilight thresholds, artistic override */ },
  "aurora": { /* climate suitability, activity, visibility, appearance */ },
  "simulation": { /* profile fixed step/transition/default seed/profile flags */ }
}
```

- `format` is `"vulkan-weather"`; `version` is `1`. Versions newer than 1 are
  rejected with `weather version N is newer than supported (max 1)`.
- Unknown top-level fields are preserved in `WeatherDocument::extraFields` and
  re-emitted deterministically after all known keys.
- Serialization is deterministic pretty JSON with fixed key order, shortest
  round-trip numbers and a trailing newline when saved to file. `contentHash()`
  is FNV-1a over `metadata.id` and the canonical serialization.
- `saveToFile()` writes a temporary file and atomically renames it (falling
  back to remove+rename on filesystems whose rename does not replace). Failed
  writes remove the temporary file. `loadFromFile()` reports missing/unreadable
  files and validation failures with the path context added by the library.

## Metadata and classification

`metadata` requires non-empty `id`, `name`, `description`,
`classification.system`, at least one `classification.codes` entry, at least
one `classification.regions` entry, `humidityCharacteristics` and
`characteristics`. `latitudeDeg` (`-90..90`), `longitudeDeg` (`-180..180`) and
`elevationMeters` (`-500..9000`) are optional in the schema (written by all
built-ins). `hemisphere` is `North`, `South` or `Equatorial` (aliases such as
`northern`/`southern` accepted on read). Annual temperature and precipitation
ranges are validated finite with `min <= max` (precipitation `>= 0`).

Köppen–Geiger codes are representative template classifications. Representative
regions are illustrative and do not treat continents as homogeneous.

## Monthly climatology (`climate.monthly`)

Exactly twelve objects with `month` 1..12 in order:

| Field | Range | Meaning |
|---|---|---|
| `averageTemperatureC`, `minTemperatureC`, `maxTemperatureC` | finite, `min <= avg <= max` | Monthly mean and typical daily extremes |
| `precipitationMm` | `>= 0` | Typical monthly total |
| `rainyDays` | `0..31` | Typical number of precipitation days |
| `relativeHumidity` | `0..1` | Mean relative humidity fraction |
| `cloudCoverage` | `0..1` | Mean cloud fraction |
| `windSpeedMps` | `0..150` | Mean wind speed |
| `windDirectionDeg` | `0..360` | Prevailing direction (shortest-arc interpolation) |
| `stormProbability`, `snowProbability`, `frostProbability` | `0..1` | Monthly event likelihood hints |
| `visibilityKm` | `0.05..1000` | Typical atmospheric visibility |

Interpolation between adjacent months is cyclic (including December→January)
using smoothstep weights on the fractional month position, so month boundaries
are continuous. The simulation uses these values for temperature, humidity,
cloud, wind, precipitation, visibility and preset/event modulation.

## Seasonal phases and palettes (`calendar`, `seasonalPalettes`)

`calendar.seasonalPhases` is a non-empty ordered array of named phases:

- `name` (unique, non-empty), `type` (`Wet`, `Dry`, `Monsoon`, `PreMonsoon`,
  `PostMonsoon`, `Transition`, `Snow`, `Cold`, `Hot`), `startMonth`/`startDay`
  and `endMonth`/`endDay` (wrap-around ranges allowed),
- `palette` referencing a key in `seasonalPalettes`,
- `temperatureOffsetC`, `precipitationMultiplier`, `humidityOffset`,
  `cloudOffset`, `windScale`, `eventProbabilityScale`,
  `phaseTransitionDays` (0..90) and an optional per-phase
  `weatherDistribution` override.

`seasonalPalettes` maps palette names to complete `weather::State` JSON objects:
`sun`, `sky`, `night`, `stars`, `moon`, `aurora`, `clouds`, `fog`, `water`,
`wind`, `foliage`, `snow` and `dust` groups. Every field survives a document
round-trip (vectors as 3-number arrays, booleans as JSON booleans, enums as
stable strings such as `aurora.type` = `ifs`, `ridged-noise`, `plasma-curtain`,
`plasma-vortex` or `vertical-volumetric`). Invalid values (non-finite numbers,
negative densities/intensities/speeds, aurora iterations outside 8..48,
coverage/height/glow outside range, invalid type) are rejected. Phase palettes
blend across the configured transition window near the next phase boundary;
monthly and daily values blend independently, giving continuous seasonal
progression without forcing tropical profiles into European winter phases.

## Weather distribution and events

`weatherDistribution` (and each phase override) contains:

- `presets`: probabilities `0..1` for `Clear`, `Partly Cloudy`, `Overcast`,
  `Rain`, `Storm`, `Fog`, `Snow` (sum must be `> 0`),
- `minDurationMinutes`/`maxDurationMinutes` (1 minute..31 days,
  `max >= min`), `changeProbability` (0..1), `transitionSeconds` (0..120),
- `rainIntensityRange` and `snowIntensityRange` (two-element arrays,
  `0 <= min <= max <= 4`),
- `windGustStrength` (0..5), `humidityChange` (0..1),
  `temperatureVariationC` (0..30).

`weatherEvents` defines optional special events:

```json
{"type":"Heatwave","enabled":true,"probability":0.08,
 "minDurationHours":6,"maxDurationHours":48,
 "temperatureOffsetC":7.0,"humidityOffset":-0.10,
 "windScale":1.1,"precipitationScale":0.4,"cloudOffset":-0.12,
 "dustAmount":0.0,"snowScale":1.0,"lightning":false,"description":"..."}
```

Types: `Heatwave`, `ColdWave`, `Drought`, `MonsoonRainfall`, `Thunderstorm`,
`Lightning`, `DustStorm`, `Sandstorm`, `Blizzard`, `Hail`, `HeavyFog`, `Frost`,
`Sleet`. `probability` is the per-day trigger probability (0..1); durations are
hours (`min > 0`, `max >= min`), offsets/multipliers/clamps are validated.
Events schedule deterministically from seed/year/day and apply their modifiers
with smooth fade-in/out through the same weather/look blocks as the base
climate. Thunderstorm/Lightning schedule deterministic flash pulses used by the
GPU post-process lightning overlay and sunlight/sky flash modulation. Hail and
Sleet are schema-supported phase/event records that reuse the existing
rain/snow temperature transitions and precipitation intensity overlay rather
than bespoke hail meshes; built-in profiles use only the rendered effect set.

## Daily cycle

`dailyCycle` holds 2..24 ordered samples with strictly increasing `hour` in
`[0,24)`. Built-ins provide the eight named phases `Night`, `Dawn`,
`Early Morning`, `Morning`, `Noon`, `Afternoon`, `Sunset`, `Evening` at hours
0, 5.5, 7, 9.5, 12.5, 15.5, 19 and 21.5. Each sample defines
`temperatureOffsetC` (-40..40), `humidityOffset` (-1..1),
`windSpeedScale` (0..10), `cloudOffset` (-1..1) and
`precipitationScale` (0..10). Interpolation is cyclic across midnight and
independent of wall-clock time.

## Astronomy and aurora

`astronomy` defines `latitudeDeg`, `longitudeDeg`, `elevationMeters`,
`hemisphere`, `atmosphericRefractionDeg` (0..5, default `0.833`),
`civilTwilightDeg`/`nauticalTwilightDeg`/`astronomicalTwilightDeg` (ordered
`0 >= civil >= nautical >= astronomical >= -40`), and optional
`artisticOverride: {enabled, daylightHours}` (`(0,24]`).

`aurora` defines:

```json
{
  "enabled": true, "propensity": 0.85, "geomagneticLatitudeDeg": 67.0,
  "minimumSunElevationDeg": -8.0,
  "activity": {"baseLevel":0.35,"maximumLevel":1.0,"eventProbability":0.45,
               "minimumDurationMinutes":5,"maximumDurationMinutes":90},
  "visibility": {"cloudAttenuation":true,"atmosphericAttenuation":true,
                 "minimumDarkness":0.7},
  "appearance": {"type":"ifs","intensity":1.0,"speed":0.5,"coverage":0.5,
                 "height":0.75,"twist":0.4,"iterations":32,"glow":0.7,
                 "colorLow":[0.16,1.0,0.45],"colorHigh":[0.45,0.25,0.95]}
}
```

Validation enforces propensity/levels/probability/darkness `0..1`,
`maximumLevel >= baseLevel`, positive duration bounds <=24h,
`0.05 <= height <= 1`, `0 <= coverage/glow <= 1`, `0 <= twist <= 4`,
`iterations` 8..48, finite non-negative colours and a valid `AuroraType`.
Climate profiles encode regional suitability; runtime geomagnetic activity and
night/cloud/atmospheric attenuation determine rendered visibility.

## Simulation profile and scene-owned clock

`simulation` contains `fixedStepSeconds` (1..3600, default 60),
`transitionSeconds` (0..120, default 2), `defaultSeed` (decimal string or
non-negative number), `weatherAuto` and `astronomyAuto` defaults.

Day duration and simulation speed are deliberately **not** profile-owned. They
live in the scene's `WeatherSimulationConfig` (`weatherSimulation` in
`.vkscene`, and the scene's `WeatherSystem`/`SceneEnvironment` binary state):
`dayDurationMinutes = 24.0` (range 1..1440, default exactly 24), independent
`simulationSpeed` (0..1000, default 1), `seed`, and optional start date/time
(year/month/day/hour). Changing climate never resets these values or the civil
simulated date/time/pause/event state.

## Library resolution

`WeatherDocumentLibrary` discovers `*.vkweather` in sorted filename order,
validates every file, rejects duplicate metadata IDs, exposes lookup by ID,
filename, stem or path, and reports actionable load/duplicate errors.
`findBuiltinDirectory()` honours `VULKAN_WEATHER_LIBRARY`, then searches
`assets/weather`, `bin/assets/weather`, `../assets/weather` and
`../../assets/weather`. `resolveReference(reference, sceneDirectory, ...)`
resolves a scene reference relative to the scene file, repository root, staged
assets or profile ID and validates the referenced profile ID matches the
document ID.

## Scene integration and portability

`SceneDocument` adds:

```json
"weatherProfile": {
  "path": "../weather/mediterranean.vkweather",
  "profileId": "mediterranean",
  "enabled": true,
  "autoAdvance": true
},
"weatherSimulation": {
  "dayDurationMinutes": 24.0, "simulationSpeed": 1.0, "seed": "12345",
  "startYear": 2026, "startMonth": 6, "startDay": 21, "startHour": 12.0
}
```

Missing fields default to the Mediterranean profile and a 24-minute day, so
legacy `.vkscene` files load unchanged. `SceneDocument::loadFromFile()`
validates that an enabled weather profile reference resolves and matches its
ID; missing references fail with `weather profile dependency not found`.
`exportPortable(directory, assetBaseDirectory)` copies the referenced
`.vkweather` into `directory/assets/weather/<filename>`, rewrites
`weatherProfile.path` to `assets/weather/<filename>`, preserves the profile ID
and all weather simulation settings, and writes `scene.vkscene`; importing the
exported package validates the copied dependency. Profile import never replaces
or modifies scene geometry, camera, materials, lights or dynamic layers.

## Built-in climate library

The 19 installed profiles are:

| ID | Classification | Representative character |
|---|---|---|
| `mediterranean` | Csa | Default; hot dry summer, wet autumn/winter |
| `mediterranean-mild` | Csb | Warm dry summer, cool wet winter |
| `western-europe-oceanic` | Cfb | Mild, cloudy, distributed rainfall |
| `central-europe-continental` | Dfb/Dfa | Strong seasonal contrast, storms, snow |
| `nordic-subarctic` | Dfc | Long cold snowy winter, short summer, high aurora |
| `tropical-rainforest` | Af | Hot humid, frequent rain, small annual range |
| `tropical-monsoon` | Am | Strong wet/dry monsoon seasonality |
| `tropical-savanna` | Aw | Wet/dry seasons, hot, dry-season drought |
| `indian-monsoon` | Am/Aw | Very hot pre-monsoon, heavy SW monsoon, dry winter |
| `indian-semiarid` | BSh | Hot dry pre-monsoon, short monsoon, dust/heat |
| `east-asian-monsoon` | Cwa | Cold dry winter, humid summer, Meiyu/typhoon rain |
| `east-asian-humid-subtropical` | Cfa | Hot humid summer, mild winter, abundant rain |
| `congo-equatorial` | Af | Equatorial rainforest, high humidity, strong clouds |
| `african-sahel` | BSh | Short summer rains, drought, Harmattan dust |
| `saharan-desert` | BWh | Very low rain, extreme heat, huge diurnal range, dust |
| `east-african-highlands` | Cwb | Mild highland, bimodal rains, fog |
| `cold-steppe` | BSk | Cold snowy winter, warm dry summer, blizzards |
| `alpine-highland` | H/ET | High-elevation snow/frost, moderate aurora |
| `polar-tundra` | ET | Freezing, polar day/night, snow/blizzard, high aurora |

Every built-in profile is complete and independently validates: 12 monthly
samples, custom phases with own weather distributions and full State palettes,
special events, 8-sample daily cycle, astronomy, aurora suitability and
simulation profile.

## Tests and documentation

- `scripts/test_weather_documents.sh` / `tests/weather_document_test.cpp`:
  library discovery/duplicates/env override, all 19 profiles validation,
  metadata/monthly/phases/probabilities/daily checks, canonical round-trip and
  hash stability, palette State round-trip, invalid/future/malformed rejection,
  unknown-field preservation, atomic save/load, `.vkscene` default/reference
  serialization, portable export with weather dependency and missing-reference
  errors.
- `scripts/test_climate_simulation.sh` / `tests/climate_simulation_test.cpp`:
  day duration and speed math, runtime continuity/pause/reset/date-time/leap
  rollover, delta-time slicing determinism, seamless daily/monthly/annual
  cycles, synthetic events/lightning/dust, solar daylight/hemisphere/equator/
  polar/twilight/artistic override/moon, aurora suitability/night/attenuation/
  fade/seed/manual override, per-scene WeatherSystem isolation, WeatherSystem
  profile/simulation save-load version 6, legacy weather v5 and environment v8
  migration, current environment v9 round-trip.


## Relationship to Phase 8 spatial climate

`.vkweather` documents remain the temporal/seasonal weather look and
climatology simulation layer. The Phase 8 `ClimateField`
(`climate-weather-seasonal-systems.md`) is an independent optional Open World
spatial terrain-derived climate overlay (temperature/orographic precipitation/
rain shadow/wind/snow/moisture) with six procedural presets and nine mapped
weather states. `MyApp::syncActiveClimate()` applies an Open World climate
config once per applied field to the active `WeatherSystem` (existing preset,
season, precipitation kind/intensity and scalar cloud/wind/temperature
overrides) while preserving the `.vkweather` document/Weather widget for
manual weather editing; the climate shading tail is packed into `SkyUniform`
(1168 B after the four appended Phase 8 climate vec4s; extended to 1280 B by the Phase 9 atmosphere/fog/precipitation tail).
