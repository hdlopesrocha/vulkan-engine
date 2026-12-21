# `src/world/weather/document/`

Vulkan-free `.vkweather` v1 climate document format, validation, deterministic
JSON codec, content hash, atomic persistence, scene references/simulation
configuration and the deterministic sorted document library. The built-in
19-profile library lives in [`assets/weather/`](../../../../assets/weather/README.md).

**API reference:** [API.md](API.md) · **Format specification:** [docs/specs/weather-document.md](../../../../docs/specs/weather-document.md)

## Contents

| File | Purpose |
|---|---|
| `WeatherDocument.hpp/.cpp` | Top-level `.vkweather` document: metadata, 12 monthly samples, calendar/seasonal phases, named `weather::State` palettes, weather distribution/events, daily cycle, astronomy, aurora, simulation profile, validation, canonical serialize/deserialize, atomic save/load and FNV-1a content hash. |
| `WeatherDocumentJson` helpers live in `WeatherStateJson.hpp/.cpp` | Complete `weather::State` JSON codec (`weatherStateToJson`, `weatherStateFromJson`, `weatherStateValidate`) preserving every sun/sky/night/star/moon/aurora/cloud/fog/water/wind/foliage/snow/dust field, plus aurora type slug conversion. |
| `WeatherDocumentMetadata.hpp/.cpp` | ID/name/description, Köppen–Geiger classification system/codes/regions, optional coordinates/elevation, hemisphere, annual temperature/precip ranges, humidity/characteristics and preserved metadata extras. |
| `ClimateHemisphere.hpp/.cpp` | `ClimateHemisphere { Northern, Southern, Equatorial }` names/parser. |
| `MonthlyClimateSample.hpp/.cpp` | One month sample: temperatures, precipitation/rainy days, humidity, cloud, wind speed/direction, storm/snow/frost probabilities, visibility; validation and JSON. |
| `DailyCyclePhase.hpp/.cpp`, `DailyCycleSample.hpp/.cpp` | Ordered day-cycle phase enum (Night, Dawn, Early Morning, Morning, Noon, Afternoon, Sunset, Evening) and sample offsets/scales; validation/JSON. |
| `WeatherDistribution.hpp/.cpp` | Per-phase/global preset probabilities, duration/change/transition bounds, rain/snow intensity ranges, gust/humidity/temperature variation; validation/JSON. |
| `WeatherEventType.hpp/.cpp`, `WeatherEventDefinition.hpp/.cpp` | Special-event enum (Heatwave..Sleet) and definition with daily probability, duration bounds, environmental modifiers, lightning flag and description. |
| `WeatherSeasonPhaseType.hpp/.cpp`, `WeatherSeasonalPhase.hpp/.cpp` | Custom seasonal phase type (Wet/Dry/Monsoon/Pre/Post/Transition/Snow/Cold/Hot), date range (wrap allowed), palette reference, meteorology modifiers, transition window and optional per-phase distribution. |
| `WeatherAstronomyConfig.hpp/.cpp` | Latitude/longitude/elevation/hemisphere, refraction, civil/nautical/astronomical twilight thresholds and artistic daylight override; `effectiveLatitudeDeg()`. |
| `WeatherAuroraConfig.hpp/.cpp` | Aurora suitability/propensity, geomagnetic latitude, night threshold, activity levels/probability/duration, cloud/atmospheric/minimum-darkness visibility and appearance (existing `AuroraType` plus tuning/colours). |
| `WeatherSimulationProfile.hpp/.cpp` | Profile fixed step/transition/default seed and automatic weather/astronomy defaults. |
| `WeatherSimulationConfig.hpp/.cpp` | Scene-owned simulation clock configuration: `dayDurationMinutes` (default 24, range 1..1440), independent `simulationSpeed`, seed and start date/time; leap-year/day helpers and JSON. |
| `WeatherProfileReference.hpp/.cpp` | Typed `.vkscene` reference (`path`, `profileId`, `enabled`, `autoAdvance`) with Mediterranean default and JSON codec. |
| `WeatherDocumentLibrary.hpp/.cpp` | Sorted `*.vkweather` discovery, validation, duplicate-ID rejection, lookup by ID/filename/stem/path, `VULKAN_WEATHER_LIBRARY` override, staged fallbacks and reference resolution. |

## Validation and persistence

`WeatherDocument::validate()` checks metadata completeness/ranges, exactly 12
ordered months, non-empty unique seasonal phases with resolvable palettes,
valid State palettes, positive preset probabilities, event bounds, ordered
daily cycle, astronomy twilight ordering, aurora bounds/type and profile
simulation fields; forbidden generated octree/GPU/cache keys are rejected.
Serialization is canonical pretty JSON; unknown top-level fields preserve on
round-trip; `saveToFile()` uses temp+rename; `loadFromFile()` returns
descriptive errors. `WeatherDocumentLibrary::loadDirectory()` loads sorted
`*.vkweather`, validates, rejects duplicate IDs and returns first error with
path.
