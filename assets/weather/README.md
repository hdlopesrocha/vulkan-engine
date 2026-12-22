# Built-in `.vkweather` climate library

Authoritative library of climate profiles imported by `.vkscene` documents via
`weatherProfile` references. The runtime stage copies this directory into
`bin/assets/weather/`; `WeatherDocumentLibrary` loads every `*.vkweather` in
sorted filename order, validates each document, rejects duplicate metadata IDs
and resolves references relative to the scene file or through
`assets/weather` / `VULKAN_WEATHER_LIBRARY`.

The format is specified in
[`docs/specs/weather-document.md`](../../docs/specs/weather-document.md). Every
profile is a standalone, version-1 UTF-8 JSON `vulkan-weather` document with:

- metadata (ID, name, description, Köppen–Geiger classification, regions,
  representative coordinates/elevation/hemisphere, annual temperature and
  precipitation ranges, humidity and character summaries);
- 12 monthly climatology samples (temperatures, precipitation, rainy days,
  humidity, cloud, wind speed/direction, storm/snow/frost probabilities,
  visibility);
- custom seasonal phases (wet/dry/monsoon/pre/post/transition/snow/cold/hot)
  with date ranges, own weather probabilities/durations, transitions and full
  `weather::State` visual palettes;
- daily cycle samples for Night, Dawn, Early Morning, Morning, Noon, Afternoon,
  Sunset and Evening;
- weather event definitions (heatwaves, cold waves, droughts, monsoon
  rainfall, thunderstorms/lightning, dust/sandstorms, blizzards, fog, frost);
- astronomy (latitude/longitude/elevation/hemisphere/refraction/twilight,
  optional artistic daylight override) and climate-aware aurora suitability/
  activity/visibility/appearance;
- simulation profile defaults (fixed step, transition, seed).

Day duration and simulation speed are scene-owned, not profile-owned. Every
scene defaults to the Mediterranean profile and a 24-real-minute simulated day;
the duration is adjustable per scene at runtime without resetting the clock.

## Profiles

| File | ID | Köppen–Geiger | Climate summary |
|---|---|---|---|
| `mediterranean.vkweather` | `mediterranean` | Csa | Default. Hot dry summers, mild wetter winters, concentrated autumn/winter rain. |
| `mediterranean-mild.vkweather` | `mediterranean-mild` | Csb | Warm dry summers, cool wet winters, maritime fog. |
| `western-europe-oceanic.vkweather` | `western-europe-oceanic` | Cfb | Mild temperatures, frequent cloud/rain, changeable frontal weather. |
| `central-europe-continental.vkweather` | `central-europe-continental` | Dfb/Dfa | Warm summers, cold winters, convective storms, snow/frost. |
| `nordic-subarctic.vkweather` | `nordic-subarctic` | Dfc | Long cold snowy winters, short cool summers, frequent aurora suitability. |
| `tropical-rainforest.vkweather` | `tropical-rainforest` | Af | Equatorial hot/humid, frequent rain, small annual temperature range. |
| `tropical-monsoon.vkweather` | `tropical-monsoon` | Am | Hot wet monsoon summer, marked dry season, high humidity. |
| `tropical-savanna.vkweather` | `tropical-savanna` | Aw | Distinct wet/dry seasons, hot, dry-season drought/dust. |
| `indian-monsoon.vkweather` | `indian-monsoon` | Am/Aw | Very hot pre-monsoon, strong southwest monsoon, heavy rain, cool dry winter. |
| `indian-semiarid.vkweather` | `indian-semiarid` | BSh | Hot dry pre-monsoon, short monsoon, heat/dust/drought. |
| `east-asian-monsoon.vkweather` | `east-asian-monsoon` | Cwa | Cold dry winter, hot humid summer, Meiyu/typhoon rain. |
| `east-asian-humid-subtropical.vkweather` | `east-asian-humid-subtropical` | Cfa | Hot humid summers, mild winters, abundant rain/storms. |
| `congo-equatorial.vkweather` | `congo-equatorial` | Af | Central African equatorial rainforest; frequent rain, strong cloud, high humidity. |
| `african-sahel.vkweather` | `african-sahel` | BSh | Short summer rainy season, prolonged dry heat, Harmattan dust storms. |
| `saharan-desert.vkweather` | `saharan-desert` | BWh | Very low precipitation, extreme heat, huge diurnal range, dry dusty air, minimal cloud. |
| `east-african-highlands.vkweather` | `east-african-highlands` | Cwb | Mild tropical highlands, two rainy seasons, morning fog. |
| `cold-steppe.vkweather` | `cold-steppe` | BSk | Cold snowy winters, warm dry summers, blizzards and dust storms. |
| `alpine-highland.vkweather` | `alpine-highland` | H/ET | High elevation, long snow season, cool summers, fog, moderate aurora suitability. |
| `polar-tundra.vkweather` | `polar-tundra` | ET | Long freezing winter, short cool summer, snow/blizzard/frost, polar day/night, high aurora suitability. |

## Editing and exporting

Manual edits in the WeatherWidget edit only the active scene's live weather
state; they never modify built-in files. Use the **Export Current Climate**
operation to save a new `.vkweather` under a new ID and path (the UI refuses to
overwrite a built-in library filename). Imported/exported documents are
validated with the same rules as built-ins. To add a library profile, drop a
new validated `.vkweather` file here; no C++ registration is required.

Runtime audio assets: `thunder.wav` is a short procedural low-frequency thunder one-shot played by `MusicWidget::playOneShot()` for distance-delayed lightning events (skipped in deterministic offline renders).
